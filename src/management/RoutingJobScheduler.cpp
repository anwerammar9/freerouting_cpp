#include "management/RoutingJobScheduler.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <variant>

#include "board/RoutingBoard.h"
#include "core/RandomUuid.h"
#include "core/RoutingJob.h"
#include "core/Session.h"
#include "datastructures/Stoppable.h"
#include "designforms/specctra/DsnReader.h"
#include "designforms/specctra/RulesReader.h"
#include "designforms/specctra/SesReader.h"
#include "logger/FRLogger.h"
#include "management/HeadlessBoardManager.h"
#include "management/RoutingJobSchedulerActionThread.h"
#include "management/SessionManager.h"
#include "management/TextManager.h"
#include "settings/GlobalSettings.h"
#include "settings/SettingsMerger.h"
#include "settings/sources/DefaultSettings.h"
#include "settings/sources/SettingsSources.h"

namespace freerouting::management {

namespace {

namespace fs = std::filesystem;
using core::RoutingJobState;

std::optional<std::string> read_file(const fs::path& p_path)
{
    std::ifstream in(p_path, std::ios::binary);
    if (!in)
    {
        return std::nullopt;
    }
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool is_finished_state(RoutingJobState p_state)
{
    return p_state == RoutingJobState::COMPLETED || p_state == RoutingJobState::CANCELLED
        || p_state == RoutingJobState::INVALID || p_state == RoutingJobState::TIMED_OUT
        || p_state == RoutingJobState::TERMINATED;
}

} // namespace

RoutingJobScheduler& RoutingJobScheduler::instance()
{
    static RoutingJobScheduler scheduler;
    return scheduler;
}

RoutingJobScheduler::RoutingJobScheduler()
{
    // Java: the constructor starts the (daemon) loop thread.
    loop_thread_ = std::thread([this] { loop(); });
}

RoutingJobScheduler::~RoutingJobScheduler()
{
    {
        std::lock_guard<std::mutex> guard(loop_mutex_);
        loop_stop_ = true;
    }
    loop_wake_.notify_all();
    if (loop_thread_.joinable())
    {
        loop_thread_.join();
    }
    join_job_threads();
}

settings::GlobalSettings* RoutingJobScheduler::get_global_settings() const
{
    std::lock_guard<std::mutex> guard(jobs_mutex_);
    return global_settings_;
}

void RoutingJobScheduler::set_global_settings(settings::GlobalSettings* p_settings)
{
    std::lock_guard<std::mutex> guard(jobs_mutex_);
    global_settings_ = p_settings;
}

void RoutingJobScheduler::loop()
{
    std::unique_lock<std::mutex> lock(loop_mutex_);
    while (!loop_stop_)
    {
        lock.unlock();
        try
        {
            process_queue();
        }
        catch (const std::exception& e)
        {
            logger::FRLogger::instance().error(
                std::string("RoutingJobScheduler thread encountered an unexpected error and will continue: ") + e.what());
        }
        lock.lock();
        // Java: Thread.sleep(250) before checking the queue again.
        loop_wake_.wait_for(lock, std::chrono::milliseconds(LOOP_INTERVAL_MS), [this] { return loop_stop_; });
    }
}

int RoutingJobScheduler::running_job_count() const
{
    std::lock_guard<std::mutex> guard(jobs_mutex_);
    return static_cast<int>(std::count_if(jobs_.begin(), jobs_.end(), [](const JobPtr& p_job) {
        return p_job->get_state() == RoutingJobState::RUNNING;
    }));
}

int RoutingJobScheduler::process_queue()
{
    std::lock_guard<std::mutex> process_guard(process_mutex_);
    reap_finished_threads();
    int started = 0;
    while (true)
    {
        std::vector<JobPtr> jobs_array;
        {
            std::lock_guard<std::mutex> guard(jobs_mutex_);
            if (jobs_.empty())
            {
                break;
            }
            jobs_.erase(std::remove(jobs_.begin(), jobs_.end(), nullptr), jobs_.end());
            // Java Collections.sort(jobs): stable, ascending by the priority ordinal.
            std::stable_sort(jobs_.begin(), jobs_.end(),
                             [](const JobPtr& p_a, const JobPtr& p_b) { return *p_a < *p_b; });
            jobs_array = jobs_;
        }

        bool started_any = false;
        for (const JobPtr& job : jobs_array)
        {
            if (job->get_state() != RoutingJobState::READY_TO_START)
            {
                continue;
            }
            if (running_job_count() >= MAX_PARALLEL_JOBS)
            {
                break;
            }
            if (start_job(job))
            {
                started_any = true;
                ++started;
            }
        }
        if (!started_any)
        {
            break;
        }
    }
    return started;
}

bool RoutingJobScheduler::start_job(const JobPtr& p_job)
{
    auto& frlogger = logger::FRLogger::instance();
    if (!p_job->input.has_value() || !p_job->input->data.has_value())
    {
        frlogger.warn("RoutingJob input is null, it is skipped.");
        p_job->set_state(RoutingJobState::INVALID);
        return false;
    }
    const core::FileFormat format = p_job->input->format;
    if (format != core::FileFormat::DSN && format != core::FileFormat::KICAD_DESIGN_JSON)
    {
        frlogger.warn("Only DSN and JSON formats are supported as an input.");
        p_job->set_state(RoutingJobState::INVALID);
        return false;
    }

    try
    {
        prepare_job(*p_job);

        // All pre-checks look fine, start the routing process on a new thread.
        p_job->thread = std::make_shared<datastructures::Stoppable>();
        p_job->set_state(RoutingJobState::RUNNING);
        auto done = std::make_shared<std::atomic<bool>>(false);
        JobPtr job = p_job;
        std::thread job_thread([job, done] {
            try
            {
                RoutingJobSchedulerActionThread action(*job, *job->thread);
                action.thread_action();
            }
            catch (const std::exception& e)
            {
                // Java's thread would die with the job left RUNNING (and the CLI waiting forever).
                logger::FRLogger::instance().error("Routing job '" + job->id + "' failed: " + e.what());
                job->set_state(RoutingJobState::TERMINATED);
            }
            done->store(true);
        });
        std::lock_guard<std::mutex> guard(threads_mutex_);
        job_threads_.push_back(JobThread{std::move(job_thread), std::move(done)});
        return true;
    }
    catch (const std::exception& e)
    {
        frlogger.error("Failed to set up routing job '" + p_job->id + "', it will be terminated: " + e.what());
        p_job->set_state(RoutingJobState::TERMINATED);
        return false;
    }
}

void RoutingJobScheduler::prepare_job(core::RoutingJob& p_job) const
{
    auto& frlogger = logger::FRLogger::instance();
    settings::GlobalSettings* global_settings = nullptr;
    {
        std::lock_guard<std::mutex> guard(jobs_mutex_);
        global_settings = global_settings_;
    }
    const bool is_dsn = p_job.input->format == core::FileFormat::DSN;

    // Load the board from the input into a RoutingBoard object.
    HeadlessBoardManager board_manager(&p_job);
    if (!is_dsn)
    {
        throw std::runtime_error("the KiCad design JSON reader is not ported");
    }
    {
        std::istringstream dsn_stream(*p_job.input->data);
        board_manager.load_from_specctra_dsn(dsn_stream, p_job.input->filename);
    }
    p_job.board = board_manager.get_shared_routing_board();

    settings::SettingsMerger settings_merger = global_settings != nullptr && global_settings->settings_merger_prototype
        ? global_settings->settings_merger_prototype->clone()
        : settings::SettingsMerger(std::vector<std::shared_ptr<settings::SettingsSource>>{
              std::make_shared<settings::sources::DefaultSettings>()});
    settings_merger.add_or_replace_source(dsn_file_settings(*p_job.input->data, p_job.input->filename));

    // Rules file from job.rules, the CLI initial rules file, or the adjacent <design name>.rules.
    std::optional<std::string> rules_data;
    std::string rules_filename;
    if (p_job.rules.has_value() && p_job.rules->data.has_value())
    {
        rules_data = p_job.rules->data;
        rules_filename = p_job.rules->filename;
    }
    else if (global_settings != nullptr && !global_settings->initial_rules_file.empty())
    {
        const fs::path rules_file(global_settings->initial_rules_file);
        std::error_code ec;
        if (fs::exists(rules_file, ec))
        {
            rules_data = read_file(rules_file);
            if (rules_data.has_value())
            {
                rules_filename = rules_file.filename().string();
            }
            else
            {
                frlogger.warn("Failed to read rules file: " + rules_file.string());
            }
        }
    }
    else if (!p_job.input->directory_path.empty())
    {
        std::string base_name = p_job.input->filename;
        if (const std::size_t dot = base_name.find_last_of('.'); dot != std::string::npos && dot > 0)
        {
            base_name = base_name.substr(0, dot);
        }
        const fs::path auto_rules = fs::path(p_job.input->directory_path) / (base_name + ".rules");
        std::error_code ec;
        if (fs::exists(auto_rules, ec))
        {
            rules_data = read_file(auto_rules);
            if (rules_data.has_value())
            {
                rules_filename = auto_rules.filename().string();
            }
            else
            {
                frlogger.warn("Failed to read adjacent rules file: " + auto_rules.string());
            }
        }
    }
    if (rules_data.has_value())
    {
        settings_merger.add_or_replace_source(rules_file_settings(*rules_data, rules_filename));
    }

    // Keep the job's own settings as the highest-priority source (Java ApiSettings).
    settings_merger.add_or_replace_source(std::make_shared<settings::sources::ApiSettings>(
        std::make_shared<settings::RouterSettings>(p_job.router_settings)));
    p_job.router_settings = settings_merger.merge();

    if (rules_data.has_value() && p_job.board != nullptr)
    {
        try
        {
            std::istringstream rules_stream(*rules_data);
            designforms::specctra::RulesReader::read(rules_stream, p_job.get_name().empty() ? "board" : p_job.get_name(),
                                                     *p_job.board, &p_job.router_settings);
        }
        catch (const std::exception& e)
        {
            frlogger.error(std::string("Failed to apply rules from rules file: ") + e.what());
        }
    }
    if (p_job.board == nullptr)
    {
        // Java calls job.routerSettings.applyBoardSpecificOptimizations(job.board) unguarded: a design that did not
        // load (the parse error is already logged) throws a NullPointerException, and the scheduler terminates the job.
        throw std::runtime_error("Cannot read field \"boundingBox\" because \"board\" is null");
    }
    p_job.router_settings.apply_board_specific_optimizations(*p_job.board);

    // Load the session file of the job, or the global one.
    std::optional<std::string> session_bytes;
    std::string session_filename;
    if (p_job.initial_session.has_value() && p_job.initial_session->data.has_value())
    {
        session_bytes = p_job.initial_session->data;
        session_filename = p_job.initial_session->filename;
    }
    else if (global_settings != nullptr && !global_settings->design_session_filename.empty())
    {
        const fs::path session_file(global_settings->design_session_filename);
        std::error_code ec;
        if (fs::exists(session_file, ec))
        {
            session_bytes = read_file(session_file);
            if (session_bytes.has_value())
            {
                session_filename = session_file.filename().string();
            }
            else
            {
                frlogger.warn("Failed to read session file: " + session_file.string());
            }
        }
        else
        {
            frlogger.warn("Session file not found: " + global_settings->design_session_filename);
        }
    }
    if (session_bytes.has_value() && p_job.board != nullptr)
    {
        try
        {
            std::string lower = session_filename;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            const bool is_json_session = lower.ends_with(".json")
                || core::RoutingJob::get_file_format(*session_bytes) == core::FileFormat::KICAD_DESIGN_JSON;
            if (is_json_session)
            {
                frlogger.info("Loading KiCad JSON session data: " + session_filename);
                frlogger.error("Failed to load session data: the KiCad JSON session reader is not ported");
            }
            else
            {
                frlogger.info("Loading SES session data: " + session_filename);
                std::istringstream ses_stream(*session_bytes);
                const designforms::specctra::SesImportSummary summary =
                    designforms::specctra::SesReader::read(ses_stream, *p_job.board);
                frlogger.info("SES session loaded: " + std::to_string(summary.wires_imported) + " wires, "
                              + std::to_string(summary.vias_imported) + " vias imported"
                              + (summary.errors_encountered > 0
                                     ? " (" + std::to_string(summary.errors_encountered) + " errors)"
                                     : std::string()));
            }
        }
        catch (const std::exception& e)
        {
            frlogger.error(std::string("Failed to load session data: ") + e.what());
        }
    }
}

void RoutingJobScheduler::reap_finished_threads()
{
    std::lock_guard<std::mutex> guard(threads_mutex_);
    for (auto it = job_threads_.begin(); it != job_threads_.end();)
    {
        if (it->done->load())
        {
            it->thread.join();
            it = job_threads_.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void RoutingJobScheduler::join_job_threads()
{
    std::vector<JobThread> threads;
    {
        std::lock_guard<std::mutex> guard(threads_mutex_);
        threads.swap(job_threads_);
    }
    for (JobThread& job_thread : threads)
    {
        if (job_thread.thread.joinable())
        {
            job_thread.thread.join();
        }
    }
}

RoutingJobScheduler::JobPtr RoutingJobScheduler::enqueue_job(JobPtr p_job)
{
    if (p_job == nullptr || p_job->session_id.empty())
    {
        throw std::invalid_argument("The job must have a session ID.");
    }
    const std::shared_ptr<core::Session> session = SessionManager::instance().get_session(p_job->session_id);
    if (session == nullptr)
    {
        throw std::invalid_argument("The session does not exist.");
    }
    if (session->get_user_id().empty())
    {
        throw std::invalid_argument("The session must have a user ID.");
    }

    p_job->set_state(RoutingJobState::QUEUED);

    settings::GlobalSettings* global_settings = nullptr;
    {
        std::lock_guard<std::mutex> guard(jobs_mutex_);
        if (jobs_.size() >= MAX_QUEUED_JOBS)
        {
            // Evict finished/terminal jobs first.
            jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(),
                                       [](const JobPtr& p_queued) { return is_finished_state(p_queued->get_state()); }),
                        jobs_.end());
        }
        if (jobs_.size() >= MAX_QUEUED_JOBS)
        {
            throw std::logic_error("Maximum job queue capacity reached (" + std::to_string(MAX_QUEUED_JOBS) + ").");
        }
        jobs_.push_back(p_job);
        global_settings = global_settings_;
    }

    if (global_settings != nullptr)
    {
        global_settings->get_statistics().increment_jobs_started();
    }
    return p_job;
}

void RoutingJobScheduler::save_job(const core::RoutingJob& p_job)
{
    settings::GlobalSettings* global_settings = nullptr;
    {
        std::lock_guard<std::mutex> guard(jobs_mutex_);
        global_settings = global_settings_;
    }
    if (global_settings == nullptr || !global_settings->get_feature_flags().save_jobs)
    {
        return;
    }
    auto& frlogger = logger::FRLogger::instance();
    const std::shared_ptr<core::Session> session = SessionManager::instance().get_session(p_job.session_id);
    if (session == nullptr)
    {
        frlogger.error("Failed to save job in session '" + p_job.session_id
                       + "' to disk, because the session does not exist.");
        return;
    }
    try
    {
        const fs::path user_folder = fs::path(settings::GlobalSettings::get_user_data_path()) / "data"
            / ("U-" + core::uuid_short_code(session->get_user_id()));
        fs::create_directories(user_folder);
        const std::string session_folder = "S-" + core::uuid_short_code(session->get_id());

        // An existing folder ending with the session's code, else the next numbered "<NNNN>_S-XXXXXX".
        fs::path session_folder_path;
        int job_folder_count = 0;
        const std::regex numeric("\\d+");
        for (const fs::directory_entry& entry : fs::directory_iterator(user_folder))
        {
            if (!entry.is_directory())
            {
                continue;
            }
            const std::string name = entry.path().filename().string();
            if (session_folder_path.empty() && name.ends_with(session_folder))
            {
                session_folder_path = entry.path();
            }
            const std::string prefix = name.substr(0, name.find('_'));
            if (std::regex_match(prefix, numeric))
            {
                job_folder_count = std::max(job_folder_count, std::stoi(prefix));
            }
        }
        if (session_folder_path.empty())
        {
            char number[16];
            std::snprintf(number, sizeof(number), "%04d", job_folder_count + 1);
            session_folder_path = user_folder / (std::string(number) + "_" + session_folder);
        }
        fs::create_directories(session_folder_path);

        // Java writes the job itself as "FRJ_<created>__J-<ID6>.json" through Gson; the C++ job has no JSON
        // serializer, so only the input and output files are saved.
        frlogger.debug("Job JSON 'FRJ_" + TextManager::convert_instant_to_string(p_job.get_created_at()) + "__J-"
                       + core::uuid_short_code(p_job.id) + ".json' is not written (no RoutingJob serializer).");
        const auto write_file = [&session_folder_path](const std::optional<core::JobFile>& p_file) {
            if (p_file.has_value() && !p_file->filename.empty() && p_file->data.has_value())
            {
                std::ofstream out(session_folder_path / p_file->filename, std::ios::binary);
                out << *p_file->data;
            }
        };
        write_file(p_job.input);
        write_file(p_job.output);
    }
    catch (const std::exception& e)
    {
        frlogger.error("Failed to save job for user '" + session->get_user_id() + "' in session '" + session->get_id()
                       + "' to disk: " + e.what());
    }
}

int RoutingJobScheduler::get_queue_position(const core::RoutingJob& p_job) const
{
    std::lock_guard<std::mutex> guard(jobs_mutex_);
    for (std::size_t i = 0; i < jobs_.size(); ++i)
    {
        if (jobs_[i].get() == &p_job)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::vector<RoutingJobScheduler::JobPtr> RoutingJobScheduler::list_jobs() const
{
    std::lock_guard<std::mutex> guard(jobs_mutex_);
    return jobs_;
}

std::vector<RoutingJobScheduler::JobPtr> RoutingJobScheduler::list_jobs(const std::string& p_session_id) const
{
    std::lock_guard<std::mutex> guard(jobs_mutex_);
    std::vector<JobPtr> result;
    std::copy_if(jobs_.begin(), jobs_.end(), std::back_inserter(result),
                 [&p_session_id](const JobPtr& p_job) { return p_job->session_id == p_session_id; });
    return result;
}

std::vector<RoutingJobScheduler::JobPtr> RoutingJobScheduler::list_jobs(const std::optional<std::string>& p_session_id,
                                                                        const std::string& p_user_id) const
{
    SessionManager& session_manager = SessionManager::instance();
    if (!p_session_id.has_value())
    {
        std::vector<JobPtr> result;
        for (const std::shared_ptr<core::Session>& session : session_manager.get_sessions("", p_user_id))
        {
            const std::vector<JobPtr> session_jobs = list_jobs(session->get_id());
            result.insert(result.end(), session_jobs.begin(), session_jobs.end());
        }
        return result;
    }
    const std::shared_ptr<core::Session> session = session_manager.get_session(*p_session_id, p_user_id);
    if (session != nullptr)
    {
        return list_jobs(session->get_id());
    }
    return {};
}

RoutingJobScheduler::JobPtr RoutingJobScheduler::get_job(const std::string& p_job_id) const
{
    std::lock_guard<std::mutex> guard(jobs_mutex_);
    const auto it = std::find_if(jobs_.begin(), jobs_.end(), [&p_job_id](const JobPtr& p_job) { return p_job->id == p_job_id; });
    return it == jobs_.end() ? nullptr : *it;
}

void RoutingJobScheduler::clear_jobs(const std::string& p_session_id)
{
    std::lock_guard<std::mutex> guard(jobs_mutex_);
    jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(),
                               [&p_session_id](const JobPtr& p_job) { return p_job->session_id == p_session_id; }),
                jobs_.end());
}

void RoutingJobScheduler::cancel_job(const JobPtr& p_job)
{
    if (p_job == nullptr)
    {
        return;
    }
    bool save = false;
    {
        std::lock_guard<std::mutex> guard(jobs_mutex_);
        const RoutingJobState state = p_job->get_state();
        if (state == RoutingJobState::QUEUED || state == RoutingJobState::READY_TO_START)
        {
            p_job->set_state(RoutingJobState::CANCELLED);
            p_job->set_cancelled_by_user(true);
            save = true;
        }
        else if (state == RoutingJobState::RUNNING)
        {
            p_job->set_state(RoutingJobState::STOPPING);
            p_job->set_cancelled_by_user(true);
            if (p_job->thread != nullptr)
            {
                p_job->thread->request_stop();
            }
            save = true;
        }
        else if (!p_job->is_cancelled_by_user() && state != RoutingJobState::COMPLETED
                 && state != RoutingJobState::TIMED_OUT && state != RoutingJobState::TERMINATED)
        {
            // A job in another state (e.g. PAUSED) can still be cancelled.
            p_job->set_state(RoutingJobState::CANCELLED);
            p_job->set_cancelled_by_user(true);
            save = true;
        }
    }
    if (save)
    {
        save_job(*p_job);
    }
}

std::shared_ptr<settings::sources::DsnFileSettings> RoutingJobScheduler::dsn_file_settings(const std::string& p_dsn_data,
                                                                                           const std::string& p_filename)
{
    std::istringstream metadata_stream(p_dsn_data);
    const designforms::specctra::BoardReadResult metadata_result =
        designforms::specctra::DsnReader::read_metadata(metadata_stream);
    std::shared_ptr<settings::RouterSettings> extracted;
    int layer_count = 0;
    if (const auto* success = std::get_if<designforms::specctra::board_read_result::Success>(&metadata_result);
        success != nullptr && success->metadata.has_value())
    {
        extracted = success->metadata->router_settings;
        layer_count = success->metadata->layer_count;
    }
    return std::make_shared<settings::sources::DsnFileSettings>(extracted, layer_count, p_filename);
}

std::shared_ptr<settings::sources::RulesFileSettings>
RoutingJobScheduler::rules_file_settings(const std::string& p_rules_data, const std::string& p_filename)
{
    std::istringstream in(p_rules_data);
    std::shared_ptr<settings::RouterSettings> extracted = designforms::specctra::RulesReader::read_router_settings(in);
    if (extracted != nullptr)
    {
        logger::FRLogger::instance().debug("Loaded router settings from RULES file: " + p_filename);
    }
    return std::make_shared<settings::sources::RulesFileSettings>(extracted, p_filename);
}

} // namespace freerouting::management

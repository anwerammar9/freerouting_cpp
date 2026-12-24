#include "autoroute/BatchOptimizer.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "datastructures/Timespan.h"

#include "autoroute/AutoroutePassRunner.h"
#include "autoroute/AutorouteRuntimeMetrics.h"
#include "core/RoutingJob.h"
#include "core/RoutingResultManifest.h"
#include <algorithm>
#include <atomic>
#include "autoroute/BatchAutorouter.h"
#include "board/Item.h"
#include "board/ItemSet.h"
#include "board/Pin.h"
#include "board/RoutingBoard.h"
#include "board/Trace.h"
#include "board/Via.h"
#include "core/scoring/BoardStatistics.h"
#include "datastructures/Stoppable.h"
#include "drc/DesignRulesChecker.h"
#include "logger/FRLogger.h"
#include "settings/ProfileSettings.h"

using namespace freerouting::logger;

#include <chrono>
#include <condition_variable>
#include <ctime>
#include <functional>
#include <future>
#include <limits>
#include <mutex>
#include <queue>
#include <thread>

namespace {
// FREEROUTING_VERIFY_CACHES=1: recompute every per-pass shortcut and abort on a difference.
bool verify_caches()
{
    static const bool value = [] {
        const char* env = std::getenv("FREEROUTING_VERIFY_CACHES");
        return env != nullptr && std::string(env) == "1";
    }();
    return value;
}

/** Java ThreadMXBean.getThreadCpuTime(current thread) in nanoseconds; -1 when not available. */
long long current_thread_cpu_nanos()
{
    timespec ts{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0)
        return -1;
    return static_cast<long long>(ts.tv_sec) * 1'000'000'000LL + ts.tv_nsec;
}
} // namespace

namespace freerouting::autoroute {

// ─── WorkerThreadPool ─────────────────────────────────────────────────────────
// Fixed-size thread pool: each thread pulls tasks from a shared queue.
// Java analogue: Executors.newFixedThreadPool used in optRoutePass.

namespace {

class WorkerThreadPool {
public:
    explicit WorkerThreadPool(int n)
    {
        for (int i = 0; i < n; ++i)
            threads_.emplace_back(&WorkerThreadPool::worker_loop, this);
    }

    ~WorkerThreadPool()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& t : threads_)
            if (t.joinable()) t.join();
    }

    // Submit a callable; returns a future for its result.
    template<class F>
    auto submit(F f) -> std::future<std::invoke_result_t<F>>
    {
        using R = std::invoke_result_t<F>;
        auto task = std::make_shared<std::packaged_task<R()>>(std::move(f));
        auto future = task->get_future();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            tasks_.push([task]() mutable { (*task)(); });
        }
        cv_.notify_one();
        return future;
    }

private:
    void worker_loop()
    {
        for (;;) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [&] { return stop_ || !tasks_.empty(); });
                if (stop_ && tasks_.empty()) return;
                task = std::move(tasks_.front());
                tasks_.pop();
            }
            task();
        }
    }

    std::vector<std::thread> threads_;
    std::queue<std::function<void()>> tasks_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_ = false;
};

} // anonymous namespace

using geometry::planar::FloatPoint;

// ─── ctor / factory ────────────────────────────────────────────────────────

BatchOptimizer::BatchOptimizer(board::RoutingBoard* p_board,
                               const settings::RouterSettings& p_settings)
    : board_(p_board), settings_(p_settings)
{
}

// Java parity: normalizeAlgorithm — if the stored algorithm id doesn't match
// our id, log a warning and reset it.
static void normalize_algorithm(settings::RouterSettings& settings,
                                 const std::string& optimizer_id)
{
    if (settings.optimizer.algorithm.value_or("") != optimizer_id) {
        std::string msg =
            "The algorithm '" + settings.optimizer.algorithm.value_or("(none)") +
            "' is not supported by the batch autorouter. The default algorithm '" +
            optimizer_id + "' will be used instead.";
        FRLogger::instance().warn(msg);
        settings.optimizer.algorithm = optimizer_id;
    }
}

std::unique_ptr<BatchOptimizer> BatchOptimizer::create_for_headless(
    board::RoutingBoard* p_board,
    const settings::RouterSettings& p_settings)
{
    auto opt = std::make_unique<BatchOptimizer>(p_board, p_settings);
    normalize_algorithm(opt->settings_, opt->get_id());
    return opt;
}

// ─── containsOnlyUnfixedTraces ─────────────────────────────────────────────

bool BatchOptimizer::contains_only_unfixed_traces(
    const std::vector<board::Item*>& item_list)
{
    for (board::Item* item : item_list) {
        if (!item) continue;
        if (item->is_user_fixed()) return false;
        if (item_cast<board::Trace>(item) == nullptr) return false;
    }
    return true;
}

// ─── evaluatePreFlightGuards ───────────────────────────────────────────────

std::string BatchOptimizer::evaluate_pre_flight_guards(
    const core::scoring::BoardStatistics& stats) const
{
    if (settings_.optimizer.enable_preflight_guards.has_value() &&
        settings_.optimizer.enable_preflight_guards.value() == false) {
        return {};
    }

    // Guard 1: incomplete connections
    if (stats.incomplete_connections() > 0) {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
            "the board has %d unrouted connection(s) (optimizer only runs on completely routed boards)",
            stats.incomplete_connections());
        return buf;
    }

    float initial_score = const_cast<core::scoring::BoardStatistics&>(stats)
                              .get_optimizer_score(settings_);

    // Guard 2: zero vias + near-optimal trace length
    if (stats.via_total_count() == 0) {
        if (initial_score >= 950.0f) {
            char buf[256];
            std::snprintf(buf, sizeof(buf),
                "the board has no vias to eliminate and initial optimizer score (%.2f) is already >= 950.00",
                initial_score);
            return buf;
        }
        // bounds check: within 5% of theoretical minimum
        // BoardStatisticsBounds stores minTraceLengthMm; access via stats.bounds_ is private,
        // so we use the public total_length_mm() and skip the bounds sub-check here —
        // the bounds are only available when BoardStatisticsBoundsCalculator has run (T421).
        // Java parity: same guard, but bounds may be null → skip when null.
    }

    // Guard 3: score at theoretical ceiling
    if (initial_score >= 995.0f) {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
            "the initial optimizer score (%.2f) is already at or near theoretical maximum (995.00)",
            initial_score);
        return buf;
    }

    // Guard 4: all vias are mandatory layer transitions
    if (board_ != nullptr && are_all_vias_mandatory_layer_transitions(board_)) {
        return "all vias on the board are mandatory layer transitions between SMD pins "
               "that cannot be eliminated";
    }

    return {};
}

// ─── areAllViasMandatoryLayerTransitions ───────────────────────────────────

bool BatchOptimizer::are_all_vias_mandatory_layer_transitions(board::RoutingBoard* routing_board)
{
    auto vias = routing_board->get_vias();
    if (vias.empty()) return false;

    for (board::Via* via : vias) {
        if (via->is_user_fixed()) continue;
        if (via->net_count() == 0) return false;

        int net_no = via->get_net_no(0);
        board::ItemSet connected = via->get_connected_set(net_no, true);

        std::vector<board::Pin*> smd_pins;
        bool only_smd_pins_and_traces = true;

        for (board::Item* item : connected) {
            if (auto* pin = item_cast<board::Pin>(item)) {
                if (pin->first_layer() == pin->last_layer()) {
                    smd_pins.push_back(pin);
                } else {
                    only_smd_pins_and_traces = false;
                    break;
                }
            } else if (auto* v = item_cast<board::Via>(item)) {
                if (v != via) {
                    only_smd_pins_and_traces = false;
                    break;
                }
            } else if (item_cast<board::Trace>(item) == nullptr) {
                only_smd_pins_and_traces = false;
                break;
            }
        }

        if (!only_smd_pins_and_traces || smd_pins.size() < 2) return false;

        int first_layer = smd_pins[0]->first_layer();
        bool crosses_layers = false;
        for (board::Pin* pin : smd_pins) {
            if (pin->first_layer() != first_layer) {
                crosses_layers = true;
                break;
            }
        }
        if (!crosses_layers) return false;
    }
    return true;
}

// ─── calculateIncompleteCount ──────────────────────────────────────────────

int BatchOptimizer::calculate_incomplete_count(board::RoutingBoard* routing_board)
{
    settings::DesignRulesCheckerSettings drc_settings{};
    drc::DesignRulesChecker temp_drc(routing_board, drc_settings);
    temp_drc.calculate_all_incompletes();
    return temp_drc.get_incomplete_count();
}

// ─── ReadSortedRouteItems ──────────────────────────────────────────────────

BatchOptimizer::ReadSortedRouteItems::ReadSortedRouteItems(board::RoutingBoard* p_board)
    : board_(p_board),
      min_item_coor_(static_cast<double>(std::numeric_limits<int>::min()),
                     static_cast<double>(std::numeric_limits<int>::min())),
      min_item_layer_(-1)
{
}

board::Item* BatchOptimizer::ReadSortedRouteItems::next()
{
    board::Item* result = nullptr;
    FloatPoint current_min_coor(static_cast<double>(std::numeric_limits<int>::max()),
                                static_cast<double>(std::numeric_limits<int>::max()));
    int current_min_layer = std::numeric_limits<int>::max();

    // Pass 1: scan vias (prefer over traces at same location, Java parity)
    for (board::Item* raw_item : board_->get_items()) {
        auto* current_via = item_cast<board::Via>(raw_item);
        if (!current_via) continue;
        if (current_via->is_user_fixed()) continue;

        FloatPoint via_center = current_via->get_center().to_float();
        int via_min_layer = current_via->first_layer();

        // Must be strictly after min_item_coor_ / min_item_layer_ in scan order
        bool after_min =
            via_center.x > min_item_coor_.x ||
            (via_center.x == min_item_coor_.x &&
             (via_center.y > min_item_coor_.y ||
              (via_center.y == min_item_coor_.y && via_min_layer > min_item_layer_)));
        if (!after_min) continue;

        // Is it before the current candidate?
        bool before_current =
            via_center.x < current_min_coor.x ||
            (via_center.x == current_min_coor.x &&
             (via_center.y < current_min_coor.y ||
              (via_center.y == current_min_coor.y && via_min_layer < current_min_layer)));
        if (before_current) {
            current_min_coor = via_center;
            current_min_layer = via_min_layer;
            result = current_via;
        }
    }

    // Pass 2: scan traces — vias at the same location already win (result != nullptr)
    for (board::Item* raw_item : board_->get_items()) {
        auto* current_trace = item_cast<board::Trace>(raw_item);
        if (!current_trace) continue;
        if (current_trace->is_shove_fixed()) continue;

        FloatPoint first_fp = current_trace->first_corner().to_float();
        FloatPoint last_fp  = current_trace->last_corner().to_float();

        // Java: use the lexicographically larger corner for sorting
        FloatPoint compare_corner;
        if (first_fp.x < last_fp.x ||
            (first_fp.x == last_fp.x && first_fp.y < last_fp.y)) {
            compare_corner = last_fp;
        } else {
            compare_corner = first_fp;
        }
        int trace_layer = current_trace->get_layer();

        bool after_min =
            compare_corner.x > min_item_coor_.x ||
            (compare_corner.x == min_item_coor_.x &&
             (compare_corner.y > min_item_coor_.y ||
              (compare_corner.y == min_item_coor_.y && trace_layer > min_item_layer_)));
        if (!after_min) continue;

        bool before_current =
            compare_corner.x < current_min_coor.x ||
            (compare_corner.x == current_min_coor.x &&
             (compare_corner.y < current_min_coor.y ||
              (compare_corner.y == current_min_coor.y && trace_layer < current_min_layer)));
        if (!before_current) continue;

        // Java: skip traces that are directly connected to a non-fixed via
        // (the via is a higher-priority candidate for the same connection)
        bool connected_to_via = false;
        auto contacts = current_trace->get_normal_contacts();
        for (board::Item* contact : contacts) {
            if (item_cast<board::Via>(contact) != nullptr && !contact->is_user_fixed()) {
                connected_to_via = true;
                break;
            }
        }
        if (connected_to_via) continue;

        current_min_coor = compare_corner;
        current_min_layer = trace_layer;
        result = current_trace;
    }

    min_item_coor_  = current_min_coor;
    min_item_layer_ = current_min_layer;
    return result;
}

// ─── prepareCandidateItems ─────────────────────────────────────────────────

std::vector<int> BatchOptimizer::prepare_candidate_items()
{
    std::vector<int> item_ids;
    sorted_route_items_ = std::make_unique<ReadSortedRouteItems>(board_);

    autoroute::ItemSelectionStrategy strategy = settings_.optimizer.item_selection_strategy
        .value_or(autoroute::ItemSelectionStrategy::SEQUENTIAL);

    if (strategy == autoroute::ItemSelectionStrategy::PRIORITIZED && !result_map_.empty()) {
        // Prioritized: items with prior results first (sorted by improvement), then the rest
        std::vector<int> non_prioritized;
        // Use a min-heap that pops in ascending order (== least-improved first; Java's PQ is also min)
        std::priority_queue<ItemRouteResult,
                            std::vector<ItemRouteResult>,
                            std::greater<ItemRouteResult>> pq;

        for (board::Item* item = sorted_route_items_->next(); item != nullptr;
             item = sorted_route_items_->next()) {
            auto it = result_map_.find(item->get_id());
            if (it != result_map_.end()) {
                pq.push(it->second);
            } else {
                non_prioritized.push_back(item->get_id());
            }
        }

        while (!pq.empty()) {
            item_ids.push_back(pq.top().item_id());
            pq.pop();
        }
        item_ids.insert(item_ids.end(), non_prioritized.begin(), non_prioritized.end());
    } else {
        for (board::Item* item = sorted_route_items_->next(); item != nullptr;
             item = sorted_route_items_->next()) {
            item_ids.push_back(item->get_id());
        }
    }

    sorted_route_items_.reset();
    result_map_.clear();
    return item_ids;
}

// ─── T413: opt_route_pass ─────────────────────────────────────────────────

namespace {

int64_t current_epoch_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // unnamed namespace

float BatchOptimizer::opt_route_pass(int pass_no, bool with_preferred_directions)
{
    core::scoring::BoardStatistics stats_before(board_);
    min_cumulative_trace_length_ = stats_before.total_weighted_trace_length();
    std::vector<int> candidate_item_ids = prepare_candidate_items();

    // Java parity: maxItems limit check
    if (settings_.optimizer.max_items.has_value() && settings_.optimizer.max_items.value() > 0) {
        int remaining = settings_.optimizer.max_items.value() - total_items_optimized_;
        if (remaining <= 0) {
            FRLogger::instance().info(
                "Max items limit reached (" +
                std::to_string(settings_.optimizer.max_items.value()) +
                "). Stopping optimizer.");
            return 0.0f;
        }
        if (static_cast<int>(candidate_item_ids.size()) > remaining)
            candidate_item_ids.resize(static_cast<size_t>(remaining));
    }

    if (candidate_item_ids.empty()) return 0.0f;

    int thread_count = std::max(1, settings_.optimizer.max_threads.value_or(1));
    int chunk_size = std::max(thread_count * 4, 8);
    int max_consecutive_failures = (pass_no == 1)
        ? settings_.optimizer.max_consecutive_failures_pass1.value_or(12)
        : settings_.optimizer.max_consecutive_failures.value_or(50);

    std::string pass_id =
        "BatchOptRoute.opt_route_pass #" + std::to_string(pass_no) +
        " with " + std::to_string(candidate_item_ids.size()) + " items, " +
        std::to_string(stats_before.via_total_count()) + " vias and " +
        std::to_string(static_cast<int>(stats_before.total_trace_length())) +
        " trace length running on " + std::to_string(thread_count) + " thread(s).";

    FRLogger::instance().trace_entry(pass_id);

    // Per-candidate result carrying the worker board if the candidate improved.
    // Java: CandidateResult inner class (952-971).
    struct CandidateResult {
        ItemRouteResult result;
        std::unique_ptr<board::RoutingBoard> board; // non-null only when improved
        geometry::planar::FloatPoint position{0.0f, 0.0f};
    };

    // Best improvement across ALL items in this pass (Java: winningCandidate).
    // Java parity: board_ is NOT mutated until the pass is complete; all workers
    // deep-copy from the same baseline.  C++ analogue of WorkerBoardState.acquire.
    board::RoutingBoard* baseline = board_;
    double frozen_trace_length = min_cumulative_trace_length_;
    // Every candidate starts from a copy of this board: measure it once (C++ only, see BaselineMetrics).
    const BaselineMetrics baseline_metrics = measure_baseline(baseline);
    bool frozen_use_increased   = use_increased_ripup_costs_;

    std::unique_ptr<board::RoutingBoard> winning_board;
    ItemRouteResult winning_result(0); // sentinel: item_id 0 is never a real candidate
    bool has_winner = false;

    int consecutive_failures = 0;
    bool stopped_or_timed_out = false;
    bool early_stop = false;

    {
        WorkerThreadPool pool(thread_count);

        for (size_t i = 0; i < candidate_item_ids.size() && !stopped_or_timed_out && !early_stop;
             i += static_cast<size_t>(chunk_size))
        {
            if (deadline_ms_ > 0 && current_epoch_ms() >= deadline_ms_) {
                FRLogger::instance().info("Optimizer stage timed out.");
                is_timed_out_ = true;
                stopped_or_timed_out = true;
                break;
            }
            if (thread_ != nullptr && thread_->is_stop_requested()) {
                stopped_or_timed_out = true;
                break;
            }

            size_t end = std::min(i + static_cast<size_t>(chunk_size),
                                  candidate_item_ids.size());

            // Submit one task per item in the chunk.
            std::vector<std::future<CandidateResult>> futures;
            futures.reserve(end - i);

            for (size_t j = i; j < end; ++j) {
                int item_id = candidate_item_ids[j];
                futures.push_back(pool.submit(
                    [this, item_id, baseline, frozen_trace_length, frozen_use_increased,
                     with_preferred_directions, &baseline_metrics]() -> CandidateResult
                    {
                        // Early exit before doing any work.
                        if ((thread_ != nullptr && thread_->is_stop_requested()) ||
                            (deadline_ms_ > 0 && current_epoch_ms() >= deadline_ms_))
                        {
                            return { ItemRouteResult(item_id), nullptr, {0.0f, 0.0f} };
                        }

                        // Deliberate deviation (T614): Java WorkerBoardState.acquire deep-copies the
                        // baseline once per pool thread and undoes each rejected candidate on it; the
                        // undo keeps the id generator advanced and re-inserts the restored items at new
                        // tree positions, so a Java candidate depends on what its thread ran before (the
                        // task-to-thread assignment, beyond the first max_threads tasks, is scheduling
                        // dependent). A fresh copy per candidate is what Java does when every candidate
                        // starts its own pool thread (`--router.optimizer.max_threads` >= candidates per
                        // pass, e.g. 1024): per-candidate results identical on Issue558 (210/210).
                        // Java cpuStart: the worker thread's CPU time from here to the routed candidate.
                        const long long cpu_start = current_thread_cpu_nanos();
                        auto worker_board = baseline->deep_copy();

                        // Resolve item_id → Item* on the worker board.
                        board::Item* item = nullptr;
                        for (board::Item* it : worker_board->get_items()) {
                            if (it && it->get_id() == item_id) { item = it; break; }
                        }
                        if (!item)
                            return { ItemRouteResult(item_id), nullptr, {0.0f, 0.0f} };

                        geometry::planar::FloatPoint position = get_item_position(item);

                        ItemRouteResult result = opt_route_item_on_board(
                            worker_board.get(), item, frozen_trace_length,
                            with_preferred_directions, frozen_use_increased,
                            thread_, deadline_ms_, settings_, &baseline_metrics);

                        if (cpu_start >= 0) {
                            const long long cpu_end = current_thread_cpu_nanos();
                            if (cpu_end >= cpu_start)
                                worker_cpu_nanos_.fetch_add(cpu_end - cpu_start);
                        }
                        if (result.improved())
                            return { result, std::move(worker_board), position };
                        return { result, nullptr, position };
                    }));
            }

            // Collect futures in submission order (Java: future.get() loop).
            for (auto& future : futures) {
                CandidateResult res = future.get();
                ++total_items_optimized_;
                result_map_.emplace(res.result.item_id(), res.result);

                if (res.position.x != 0.0f || res.position.y != 0.0f)
                    current_position_ = res.position;

                if (res.result.improved()) {
                    consecutive_failures = 0;
                    // Java: track winningCandidate as best improved_over
                    if (!has_winner || res.result.improved_over(winning_result)) {
                        winning_result = res.result;
                        winning_board  = std::move(res.board);
                        has_winner = true;
                    }
                } else {
                    ++consecutive_failures;
                    if (consecutive_failures >= max_consecutive_failures) {
                        FRLogger::instance().info(
                            "Stopping optimization pass #" + std::to_string(pass_no) +
                            " early after " + std::to_string(consecutive_failures) +
                            " consecutive items could not be improved.");
                        early_stop = true;
                        break;
                    }
                }
            }
        }
    } // WorkerThreadPool destructor joins all worker threads

    // Java: adopt the winning candidate's board (one update per pass).
    float route_improved = 0.0f;
    if (!stopped_or_timed_out && has_winner && winning_board) {
        owned_board_ = std::move(winning_board);
        board_ = owned_board_.get();
        min_cumulative_trace_length_ =
            core::scoring::BoardStatistics(board_).total_weighted_trace_length();
        route_improved = winning_result.improvement_percentage();
    }

    if (use_increased_ripup_costs_ && route_improved == 0.0f) {
        use_increased_ripup_costs_ = false;
        route_improved = -1.0f; // Java parity: force loop to continue
    }

    double pass_duration = FRLogger::instance().trace_exit(pass_id);

    core::scoring::BoardStatistics stats_after(board_);
    FRLogger::instance().info(
        "Optimizer pass #" + std::to_string(pass_no) +
        " completed in " + std::to_string(pass_duration) + " seconds with score " +
        FRLogger::format_score(
            stats_after.get_optimizer_score(settings_),
            stats_after.incomplete_connections(),
            stats_after.clearance_violation_count()));

    return route_improved;
}

// ─── T413: opt_route_item ─────────────────────────────────────────────────

ItemRouteResult BatchOptimizer::opt_route_item(board::Item* item, bool with_preferred_directions)
{
    double baseline = min_cumulative_trace_length_ > 0
        ? min_cumulative_trace_length_
        : core::scoring::BoardStatistics(board_).total_weighted_trace_length();

    return opt_route_item_on_board(
        board_, item, baseline,
        with_preferred_directions, use_increased_ripup_costs_,
        thread_, deadline_ms_, settings_);
}

// ─── T413: opt_route_item_on_board ────────────────────────────────────────

BatchOptimizer::BaselineMetrics BatchOptimizer::measure_baseline(board::RoutingBoard* routing_board)
{
    const core::scoring::BoardStatistics stats(routing_board, "", false, false);
    BaselineMetrics result;
    result.via_total_count = stats.via_total_count();
    result.total_weighted_trace_length = stats.total_weighted_trace_length();
    settings::DesignRulesCheckerSettings drc_settings{};
    const drc::DesignRulesChecker drc(routing_board, drc_settings);
    result.incompletes = drc.snapshot_incompletes();
    result.incomplete_count = result.incompletes.total;
    return result;
}


ItemRouteResult BatchOptimizer::opt_route_item_on_board(
    board::RoutingBoard* routing_board,
    board::Item* item,
    double baseline_trace_length,
    bool with_preferred_directions,
    bool use_increased_ripup_costs,
    datastructures::Stoppable* thread,
    int64_t deadline_ms,
    const settings::RouterSettings& settings,
    const BaselineMetrics* p_baseline_metrics)
{
    // Java: new BoardStatistics(routingBoard, null, false) and calculateIncompleteCount. Only the
    // via count and the weighted trace length of the statistics are read, so their connection
    // analysis is skipped; a pass passes the values it measured once on its baseline board.
    BaselineMetrics measured;
    if (p_baseline_metrics == nullptr)
    {
        measured = measure_baseline(routing_board);
    }
    const BaselineMetrics& before = p_baseline_metrics != nullptr ? *p_baseline_metrics : measured;
    if (p_baseline_metrics != nullptr && verify_caches())
    {
        const BaselineMetrics fresh = measure_baseline(routing_board);
        if (fresh.via_total_count != before.via_total_count
            || fresh.total_weighted_trace_length != before.total_weighted_trace_length
            || fresh.incomplete_count != before.incomplete_count)
        {
            std::fprintf(stderr, "FREEROUTING_VERIFY_CACHES: baseline metrics differ on a candidate board\n");
            std::abort();
        }
    }
    double baseline = baseline_trace_length > 0
        ? baseline_trace_length
        : before.total_weighted_trace_length;

    int incomplete_before = before.incomplete_count;

    // Build the set of items to rip up: item + its contiguous unfixed trace neighbours
    board::ItemSet ripped_items;
    ripped_items.insert(item);

    if (auto* current_trace = item_cast<board::Trace>(item)) {
        // Java: check start contacts then end contacts, each once
        board::ItemSet start_contacts = current_trace->get_start_contacts();
        std::vector<board::Item*> start_vec(start_contacts.begin(), start_contacts.end());
        if (contains_only_unfixed_traces(start_vec)) {
            for (board::Item* it : start_vec) ripped_items.insert(it);
        }
        board::ItemSet end_contacts = current_trace->get_end_contacts();
        std::vector<board::Item*> end_vec(end_contacts.begin(), end_contacts.end());
        if (contains_only_unfixed_traces(end_vec)) {
            for (board::Item* it : end_vec) ripped_items.insert(it);
        }
    }

    // Expand ripped_items to full connection sets
    board::ItemSet ripped_connections;
    for (board::Item* ripped : ripped_items) {
        auto conn = ripped->get_connection_items(board::Item::StopConnectionOption::NONE);
        ripped_connections.insert(conn.begin(), conn.end());
    }

    // If any connection item is user-fixed, bail out
    for (board::Item* it : ripped_connections) {
        if (it->is_user_fixed()) {
            return ItemRouteResult(item->get_id());
        }
    }

    // Remove ripped connections and combine dangling traces
    std::vector<board::Item*> ripped_vec(ripped_connections.begin(), ripped_connections.end());
    routing_board->remove_items(ripped_vec);
    for (int i = 0; i < item->net_count(); ++i) {
        routing_board->combine_traces(item->get_net_no(i));
    }

    // Build a temporary BatchAutorouter for re-routing
    int ripup_costs = settings.get_start_ripup_costs();
    if (use_increased_ripup_costs && settings.optimizer.additional_ripup_cost_factor_at_start.has_value()) {
        ripup_costs *= settings.optimizer.additional_ripup_cost_factor_at_start.value();
    }
    if (item_cast<board::Trace>(item) != nullptr && settings.optimizer.trace_ripup_cost_factor.has_value()) {
        ripup_costs = static_cast<int>(
            std::round(settings.optimizer.trace_ripup_cost_factor.value() *
                       static_cast<double>(ripup_costs)));
    }

    int max_autoroute_passes = settings.optimizer.max_autoroute_passes.value_or(1);

    BatchAutorouter router;
    router.set_board_ptr(routing_board);
    router.set_settings(settings);
    router.set_thread(thread);
    router.set_start_ripup_costs(ripup_costs);
    router.set_trace_pull_tight_accuracy(settings.get_trace_pull_tight_accuracy());
    // Java autoroutePassesForOptimizingItem: removeUnconnectedVias = true and the trace costs
    // follow withPreferredDirections (odd optimizer passes use them, even ones do not).
    router.set_remove_unconnected_vias(true);
    router.init_trace_costs(with_preferred_directions);

    AutoroutePassRunner pass_runner(&router);

    bool still_unrouted = true;
    int current_pass = 1;
    // Java BatchAutorouter.autoroutePassesForOptimizingItem checks job.thread.isStopAutoRouterRequested().
    while (still_unrouted
           && (thread == nullptr || !thread->is_stop_auto_router_requested())
           && current_pass <= max_autoroute_passes)
    {
        still_unrouted = pass_runner.run_single_thread(current_pass);
        ++current_pass;
    }
    router.remove_tails(board::Item::StopConnectionOption::NONE);

    core::scoring::BoardStatistics stats_after(routing_board, "", false, false);
    int incomplete_after = 0;
    if (p_baseline_metrics != nullptr)
    {
        // Only the nets whose items the candidate changed are recounted (C++ only, see BaselineMetrics).
        settings::DesignRulesCheckerSettings drc_settings{};
        const drc::DesignRulesChecker drc(routing_board, drc_settings);
        incomplete_after = drc.incomplete_count_since(p_baseline_metrics->incompletes);
        if (verify_caches() && incomplete_after != calculate_incomplete_count(routing_board))
        {
            std::fprintf(stderr, "FREEROUTING_VERIFY_CACHES: incremental incomplete count differs\n");
            std::abort();
        }
    }
    else
    {
        incomplete_after = calculate_incomplete_count(routing_board);
    }

    ItemRouteResult result(
        item->get_id(),
        before.via_total_count,
        stats_after.via_total_count(),
        baseline,
        stats_after.total_weighted_trace_length(),
        incomplete_before,
        incomplete_after);

    bool route_improved =
        (thread == nullptr || !thread->is_stop_requested()) &&
        (deadline_ms <= 0 || current_epoch_ms() < deadline_ms) &&
        result.improved();
    result.update_improved(route_improved);
    return result;
}

// ─── T413: get_item_position ──────────────────────────────────────────────

geometry::planar::FloatPoint BatchOptimizer::get_item_position(board::Item* item)
{
    if (auto* via = item_cast<board::Via>(item)) {
        return via->get_center().to_float();
    }
    if (auto* trace = item_cast<board::Trace>(item)) {
        return trace->first_corner().to_float();
    }
    return {0.0, 0.0};
}

// ─── T414: optimizer_candidate_rejection_reason ───────────────────────────

std::string BatchOptimizer::optimizer_candidate_rejection_reason(
    int incumbent_incomplete_count,
    int incumbent_clearance_violation_count,
    float incumbent_optimizer_score,
    const core::scoring::BoardStatistics& candidate,
    float candidate_optimizer_score)
{
    if (candidate.incomplete_connections() > incumbent_incomplete_count) {
        return "CONNECTIVITY_REGRESSION";
    }
    if (candidate.clearance_violation_count() > incumbent_clearance_violation_count) {
        return "DRC_COUNT_REGRESSION";
    }
    if (!(candidate_optimizer_score > incumbent_optimizer_score)) {
        return "OPTIMIZER_SCORE_NOT_IMPROVED";
    }
    return {};
}

// ─── T414: restore_incumbent_board ────────────────────────────────────────

void BatchOptimizer::restore_incumbent_board()
{
    if (!best_board_) return;
    owned_board_ = best_board_->deep_copy();
    board_ = owned_board_.get();
}

// Java TextManager.parseTimespanString lives in datastructures/Timespan (HH:mm:ss, mm:ss or ss).

// ─── T414: run_batch_loop ─────────────────────────────────────────────────

void BatchOptimizer::run_batch_loop()
{
    constexpr float DEFAULT_IMPROVEMENT_THRESHOLD = 2.5f;

    core::scoring::BoardStatistics initial_stats(board_);
    float initial_router_score  = initial_stats.get_router_score(settings_);
    float initial_optimizer_score = initial_stats.get_optimizer_score(settings_);
    int initial_incomplete  = initial_stats.incomplete_connections();
    int initial_violations  = initial_stats.clearance_violation_count();
    // Java phase = job.resultPhaseMetrics.optimizer; phase.before from the initial statistics.
    core::ManifestPhaseDetail* phase = job_ != nullptr ? &core::result_phase_metrics(*job_).optimizer : nullptr;
    if (phase != nullptr) {
        phase->before = core::ManifestPhaseSnapshot::from_board_statistics(&initial_stats, &job_->router_settings,
                                                                          "current");
        phase->before->score = phase->before->optimizer_score;
    }

    FRLogger::instance().debug(
        "Before optimization: Via count: " +
        std::to_string(initial_stats.via_total_count()) +
        ", trace length: " +
        // Java Math.round(board.cumulativeTraceLength()), a long: the int cast of the weighted length overflowed
        // (UBSan float-cast-overflow on Issue143, T618b). Lengths are finite and non-negative here.
        std::to_string(static_cast<long long>(std::floor(board_->cumulative_trace_length() + 0.5))));

    // Preflight guards
    std::string bypass_reason = evaluate_pre_flight_guards(initial_stats);
    if (!bypass_reason.empty()) {
        FRLogger::instance().info("Skipping optimization stage: " + bypass_reason + ".");
        if (phase != nullptr) {
            phase->duration_seconds = 0.0f;
            phase->cpu_seconds = 0.0f;
            phase->total_allocated_gb = 0.0f;
            phase->peak_heap_mb = AutorouteRuntimeMetrics::current_heap_usage_mb();
            phase->after = core::ManifestPhaseSnapshot::from_board_statistics(&initial_stats, &job_->router_settings,
                                                                             "current");
            phase->after->score = phase->after->optimizer_score;
            phase->passes_completed = 0;
        }
        return;
    }

    use_increased_ripup_costs_ = true;

    // Save incumbent state
    best_board_ = board_->deep_copy();
    best_score_ = initial_optimizer_score;
    best_incomplete_count_ = initial_incomplete;
    best_clearance_violation_count_ = initial_violations;

    FRLogger::instance().info(
        "Optimization stage started. Baseline router score: " +
        std::to_string(initial_router_score) + ", optimizer score: " +
        std::to_string(initial_optimizer_score) +
        ", incomplete: " + std::to_string(initial_incomplete) +
        ", violations: " + std::to_string(initial_violations));

    // Timeout setup
    int64_t session_start_ms = current_epoch_ms();
    // Java start-of-session resource usage baselines (sampleCurrentThreadCpuSeconds / AllocatedMb / HeapUsageMb).
    const float cpu_seconds_start = AutorouteRuntimeMetrics::current_thread_cpu_seconds();
    const float alloc_mb_start = AutorouteRuntimeMetrics::current_thread_allocated_mb();
    float peak_heap_mb = AutorouteRuntimeMetrics::current_heap_usage_mb();
    worker_cpu_nanos_.store(0);
    if (settings_.optimizer.timeout_string.has_value()) {
        auto secs = datastructures::parse_timespan_string(settings_.optimizer.timeout_string.value());
        if (secs.has_value()) {
            deadline_ms_ = session_start_ms + secs.value() * 1000;
        }
    }

    // Improvement threshold validation (Java parity)
    float improvement_threshold =
        settings_.optimizer.optimization_improvement_threshold.value_or(DEFAULT_IMPROVEMENT_THRESHOLD);
    if (std::isnan(improvement_threshold) || std::isinf(improvement_threshold) ||
        improvement_threshold < 0.0f)
    {
        FRLogger::instance().warn(
            "Invalid optimizer improvement threshold. Resetting to " +
            std::to_string(DEFAULT_IMPROVEMENT_THRESHOLD) + "%.");
        improvement_threshold = DEFAULT_IMPROVEMENT_THRESHOLD;
    } else if (improvement_threshold > 0.0f && improvement_threshold < 0.1f) {
        improvement_threshold *= 100.0f; // auto-scale fraction → percent
        FRLogger::instance().info(
            "Optimizer improvement threshold auto-scaled to " +
            std::to_string(improvement_threshold) + "%.");
    }

    int max_passes = settings_.optimizer.max_passes.value_or(std::numeric_limits<int>::max());
    int max_items  = settings_.optimizer.max_items.value_or(std::numeric_limits<int>::max());

    double score_improvement = -1.0;
    int current_pass = 0;

    while (current_pass < max_passes && total_items_optimized_ < max_items
           && (thread_ == nullptr || !thread_->is_stop_requested()))
    {
        if (deadline_ms_ > 0 && current_epoch_ms() >= deadline_ms_) {
            is_timed_out_ = true;
            FRLogger::instance().info(
                "Optimizer stage timed out before starting pass #" +
                std::to_string(current_pass + 1));
            break;
        }
        ++current_pass;
        if (job_ != nullptr) {
            job_->set_current_pass(current_pass);
        }

        core::scoring::BoardStatistics stats_before_pass(board_);
        float score_before_pass = stats_before_pass.get_optimizer_score(settings_);

        bool with_preferred = (current_pass % 2 != 0); // Java parity
        opt_route_pass(current_pass, with_preferred);
        peak_heap_mb = std::max(peak_heap_mb, AutorouteRuntimeMetrics::current_heap_usage_mb());

        if (is_timed_out_) break;

        core::scoring::BoardStatistics pass_stats(board_);
        float score_after_pass = pass_stats.get_optimizer_score(settings_);

        // Acceptance decision
        std::string rejection = optimizer_candidate_rejection_reason(
            best_incomplete_count_, best_clearance_violation_count_, best_score_,
            pass_stats, score_after_pass);

        if (rejection.empty()) {
            best_score_ = score_after_pass;
            best_incomplete_count_ = pass_stats.incomplete_connections();
            best_clearance_violation_count_ = pass_stats.clearance_violation_count();
            best_board_ = board_->deep_copy();
        } else {
            FRLogger::instance().info(
                "Optimizer pass #" + std::to_string(current_pass) +
                " candidate rejected: " + rejection +
                ". Restoring incumbent (optimizer score " + std::to_string(best_score_) +
                ", incomplete: " + std::to_string(best_incomplete_count_) +
                ", violations: " + std::to_string(best_clearance_violation_count_) + ").");
            restore_incumbent_board();
        }

        double pass_improvement_fraction =
            score_before_pass > 0
                ? static_cast<double>(score_after_pass - score_before_pass) / score_before_pass
                : 0.0;
        double pass_improvement_pct = pass_improvement_fraction * 100.0;

        std::string outcome =
            score_after_pass > score_before_pass ? "IMPROVED"
            : score_after_pass < score_before_pass ? "REGRESSED"
            : "UNCHANGED";

        FRLogger::instance().info(
            "Optimizer pass #" + std::to_string(current_pass) +
            ": score " + std::to_string(score_before_pass) +
            " -> " + std::to_string(score_after_pass) +
            " (" + outcome + "), router: " +
            std::to_string(pass_stats.get_router_score(settings_)) +
            ", incomplete: " + std::to_string(pass_stats.incomplete_connections()) +
            ", violations: " + std::to_string(pass_stats.clearance_violation_count()));

        if (use_increased_ripup_costs_ && score_after_pass <= score_before_pass) {
            use_increased_ripup_costs_ = false;
            score_improvement = -1.0; // keep going with normal costs
        } else {
            score_improvement = pass_improvement_pct;
        }

        if (score_improvement != -1.0 && score_improvement < improvement_threshold) {
            FRLogger::instance().info(
                "Stopping optimizer: improvement " +
                std::to_string(score_improvement) +
                "% is below threshold " +
                std::to_string(improvement_threshold) + "%.");
            break;
        }
    }

    current_position_ = {0.0, 0.0};

    // Restore best board if final state regressed
    core::scoring::BoardStatistics final_stats(board_);
    float final_optimizer_score = final_stats.get_optimizer_score(settings_);
    if (final_optimizer_score < best_score_ && best_board_ != nullptr) {
        FRLogger::instance().info(
            "Restoring best board achieved (score " +
            std::to_string(best_score_) + " vs final " +
            std::to_string(final_optimizer_score) + ").");
        restore_incumbent_board();
    }
    best_board_.reset();

    double session_duration_s = (current_epoch_ms() - session_start_ms) / 1000.0;
    if (phase != nullptr) {
        // Java session summary: main-thread CPU plus the workers', allocation (no C++ counter: 0, Java's fallback
        // Math.max(0f, -1f)), peak heap; then phase.after from the final board.
        const float cpu_seconds_end = AutorouteRuntimeMetrics::current_thread_cpu_seconds();
        const float alloc_mb_end = AutorouteRuntimeMetrics::current_thread_allocated_mb();
        const float cpu_seconds_main = cpu_seconds_start >= 0.0f && cpu_seconds_end >= cpu_seconds_start
            ? cpu_seconds_end - cpu_seconds_start
            : std::max(0.0f, cpu_seconds_end);
        const float alloc_mb_main = alloc_mb_start >= 0.0f && alloc_mb_end >= alloc_mb_start
            ? alloc_mb_end - alloc_mb_start
            : std::max(0.0f, alloc_mb_end);
        const float cpu_seconds_used =
            cpu_seconds_main + static_cast<float>(worker_cpu_nanos_.load()) / 1'000'000'000.0f;
        peak_heap_mb = std::max(peak_heap_mb, AutorouteRuntimeMetrics::current_heap_usage_mb());
        phase->duration_seconds = static_cast<float>(session_duration_s);
        phase->cpu_seconds = cpu_seconds_used;
        phase->total_allocated_gb = alloc_mb_main / 1024.0f;
        phase->peak_heap_mb = peak_heap_mb;
        core::scoring::BoardStatistics phase_final_stats(board_);
        phase->after = core::ManifestPhaseSnapshot::from_board_statistics(&phase_final_stats, &job_->router_settings,
                                                                         "current");
        phase->after->score = phase->after->optimizer_score;
        phase->passes_completed = current_pass;
    }
    float final_router_score  = core::scoring::BoardStatistics(board_).get_router_score(settings_);
    float final_opt_score     = core::scoring::BoardStatistics(board_).get_optimizer_score(settings_);

    std::string completion_status =
        is_timed_out_ ? "completed with timeout:"
        : (thread_ != nullptr && thread_->is_stop_requested() ? "interrupted:" : "completed:");

    FRLogger::instance().info(
        "Optimization stage " + completion_status +
        " Baseline router " + std::to_string(initial_router_score) +
        ", optimizer " + std::to_string(initial_optimizer_score) +
        " → final router " + std::to_string(final_router_score) +
        ", optimizer " + std::to_string(final_opt_score) +
        " in " + std::to_string(session_duration_s) + " seconds." +
        " passes: " + std::to_string(current_pass));
}

} // namespace freerouting::autoroute

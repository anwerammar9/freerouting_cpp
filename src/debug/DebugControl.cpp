#include "debug/DebugControl.h"

#include <cctype>
#include <chrono>
#include <climits>
#include <thread>

namespace freerouting::debug {

namespace {

bool equals_ignore_case(std::string_view p_a, std::string_view p_b)
{
    if (p_a.size() != p_b.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < p_a.size(); ++i)
    {
        if (std::tolower(static_cast<unsigned char>(p_a[i])) != std::tolower(static_cast<unsigned char>(p_b[i])))
        {
            return false;
        }
    }
    return true;
}

} // namespace

DebugControl& DebugControl::instance()
{
    static DebugControl control;
    return control;
}

void DebugControl::set_settings(const settings::DebugSettings* p_settings)
{
    settings_.store(p_settings);
    auto& frlogger = logger::FRLogger::instance();
    frlogger.set_trace_debug_hook(this);
    frlogger.set_debug_checks_active(p_settings != nullptr
                                     && (p_settings->single_step_execution || p_settings->trace_insertion_delay != 0));
}

void DebugControl::add_debug_state_listener(DebugStateListener* p_listener)
{
    std::lock_guard<std::mutex> guard(listeners_mutex_);
    listeners_.push_back(p_listener);
}

void DebugControl::notify_listeners()
{
    const bool paused = is_paused_.load();
    std::lock_guard<std::mutex> guard(listeners_mutex_);
    for (DebugStateListener* listener : listeners_)
    {
        listener->on_debug_state_changed(paused);
    }
}

void DebugControl::reset()
{
    // Java dereferences Freerouting.globalSettings.debugSettings here; no settings counts as "off".
    const settings::DebugSettings* debug_settings = settings_.load();
    if (debug_settings != nullptr && debug_settings->single_step_execution)
    {
        pause();
    }
    else
    {
        resume();
    }
}

void DebugControl::reset_debug_state()
{
    is_fast_forwarding_.store(false);
    current_net_number_.store(-1);
    std::lock_guard<std::mutex> guard(history_mutex_);
    step_net_history_.clear();
}

void DebugControl::convert_to_fast_forward()
{
    if (is_paused_.load())
    {
        is_fast_forwarding_.store(true);
        resume();
    }
}

bool DebugControl::should_continue_rewind(int p_target_net_no)
{
    std::lock_guard<std::mutex> guard(history_mutex_);
    return !step_net_history_.empty() && step_net_history_.back() == p_target_net_no;
}

int DebugControl::pop_last_step_net()
{
    std::lock_guard<std::mutex> guard(history_mutex_);
    if (step_net_history_.empty())
    {
        return -1;
    }
    const int result = step_net_history_.back();
    step_net_history_.pop_back();
    return result;
}

int DebugControl::peek_last_step_net()
{
    std::lock_guard<std::mutex> guard(history_mutex_);
    return step_net_history_.empty() ? -1 : step_net_history_.back();
}

bool DebugControl::is_interested(std::string_view p_impacted_items) const
{
    const int net_number = get_net_number(p_impacted_items);
    const settings::DebugSettings* debug_settings = settings_.load();
    // Java would throw on missing settings; an unset filter permits every net.
    return debug_settings == nullptr || debug_settings->is_net_permitted(net_number, std::nullopt);
}

int DebugControl::get_net_number(std::string_view p_impacted_items)
{
    // Java Pattern "Net #(\d+)" with Matcher.find(): the first "Net #" followed by a digit.
    static constexpr std::string_view prefix = "Net #";
    std::size_t from = 0;
    while (true)
    {
        const std::size_t pos = p_impacted_items.find(prefix, from);
        if (pos == std::string_view::npos)
        {
            return -1;
        }
        std::size_t digit = pos + prefix.size();
        if (digit < p_impacted_items.size() && p_impacted_items[digit] >= '0' && p_impacted_items[digit] <= '9')
        {
            long long value = 0;
            for (; digit < p_impacted_items.size() && p_impacted_items[digit] >= '0' && p_impacted_items[digit] <= '9';
                 ++digit)
            {
                value = value * 10 + (p_impacted_items[digit] - '0');
                if (value > INT_MAX)
                {
                    return -1; // Java Integer.parseInt throws NumberFormatException, which is ignored
                }
            }
            return static_cast<int>(value);
        }
        from = pos + 1;
    }
}

bool DebugControl::check(std::string_view p_operation, std::string_view p_impacted_items)
{
    const settings::DebugSettings* debug_settings = settings_.load();
    if (debug_settings == nullptr)
    {
        return false;
    }
    if (!debug_settings->single_step_execution && debug_settings->trace_insertion_delay == 0)
    {
        return false;
    }
    const int net_number = get_net_number(p_impacted_items);
    if (!debug_settings->is_net_permitted(net_number, std::nullopt))
    {
        return false;
    }
    return check(std::optional<std::string_view>(p_operation), net_number, std::nullopt);
}

bool DebugControl::check(const std::optional<std::string_view>& p_operation, int p_net_number,
                         const std::optional<std::string>& p_net_name)
{
    const settings::DebugSettings* debug_settings = settings_.load();
    if (debug_settings == nullptr)
    {
        return false;
    }
    if (!debug_settings->single_step_execution && debug_settings->trace_insertion_delay == 0)
    {
        return false;
    }
    if (p_net_number >= 0 && !debug_settings->is_net_permitted(p_net_number, p_net_name))
    {
        return false;
    }
    if (!p_operation.has_value() || !is_interested_in_operation(*p_operation))
    {
        return false;
    }

    if (debug_settings->trace_insertion_delay > 0)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(debug_settings->trace_insertion_delay));
    }

    if (debug_settings->single_step_execution)
    {
        if (is_fast_forwarding_.load())
        {
            const int current = current_net_number_.load();
            if (current != -1 && p_net_number != -1 && current != p_net_number)
            {
                logger::FRLogger::instance().debug("FastForward Stopping: Net changed from " + std::to_string(current)
                                                   + " to " + std::to_string(p_net_number));
                pause();
            }
            else
            {
                if (p_net_number != -1)
                {
                    current_net_number_.store(p_net_number);
                }
                std::lock_guard<std::mutex> guard(history_mutex_);
                step_net_history_.push_back(p_net_number);
                return true;
            }
        }

        std::unique_lock<std::mutex> guard(lock_);
        const auto take_step = [this, p_net_number]() {
            current_net_number_.store(p_net_number);
            std::lock_guard<std::mutex> history_guard(history_mutex_);
            step_net_history_.push_back(p_net_number);
        };
        bool expected = true;
        if (should_step_.compare_exchange_strong(expected, false))
        {
            take_step();
        }
        while (is_paused_.load())
        {
            expected = true;
            if (should_step_.compare_exchange_strong(expected, false))
            {
                take_step();
                break;
            }
            if (is_fast_forwarding_.load())
            {
                take_step();
                break;
            }
            lock_cv_.wait(guard);
        }
    }

    return true;
}

bool DebugControl::is_interested_in_operation(std::string_view p_operation) const
{
    if (p_operation.empty())
    {
        return false;
    }
    const settings::DebugSettings* debug_settings = settings_.load();
    if (debug_settings == nullptr)
    {
        return false;
    }
    for (const std::string& filter_op : debug_settings->operation_filters)
    {
        if (equals_ignore_case(p_operation, filter_op))
        {
            return true;
        }
    }
    return false;
}

void DebugControl::pause()
{
    {
        std::lock_guard<std::mutex> guard(lock_);
        is_paused_.store(true);
        is_fast_forwarding_.store(false);
    }
    lock_cv_.notify_all();
    logger::FRLogger::instance().debug("DebugControl: Execution Paused");
    notify_listeners();
}

void DebugControl::resume()
{
    {
        std::lock_guard<std::mutex> guard(lock_);
        is_paused_.store(false);
        should_step_.store(false);
    }
    lock_cv_.notify_all();
    logger::FRLogger::instance().debug("DebugControl: Execution Resumed");
    notify_listeners();
}

void DebugControl::next()
{
    {
        std::lock_guard<std::mutex> guard(lock_);
        if (is_paused_.load())
        {
            should_step_.store(true);
        }
    }
    lock_cv_.notify_all();
    logger::FRLogger::instance().debug("DebugControl: Single Step Triggered");
}

} // namespace freerouting::debug

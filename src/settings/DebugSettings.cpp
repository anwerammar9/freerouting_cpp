#include "settings/DebugSettings.h"

#include <algorithm>
#include <cctype>

namespace freerouting::settings {

std::vector<std::string> DebugSettings::default_operation_filters()
{
    return {
        "insert_trace_segment",
        "remove_trace_segment",
        "insert_trace_failure",
        "remove_tail",
        "insert_trace",
        "remove_trace",
        "insert_via",
        "remove_via",
    };
}

bool DebugSettings::is_net_permitted(int p_net_number, const std::optional<std::string>& p_net_name) const
{
    if (filter_by_net.empty())
    {
        return true;
    }
    const std::string net_no_str = std::to_string(p_net_number);
    const auto contains = [this](const std::string& p_value) {
        return std::find(filter_by_net.begin(), filter_by_net.end(), p_value) != filter_by_net.end();
    };
    if (contains(net_no_str) || contains("Net #" + net_no_str) || contains("Net#" + net_no_str))
    {
        return true;
    }
    if (p_net_name)
    {
        std::string lower = *p_net_name;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return contains(lower);
    }
    return false;
}

std::string DebugSettings::to_string() const
{
    return "DebugSettings";
}

int copy_fields(const DebugSettings& p_source, DebugSettings& p_target)
{
    int changed = 0;
    changed += copy_primitive_field(p_source.enable_detailed_logging, p_target.enable_detailed_logging);
    changed += copy_primitive_field(p_source.single_step_execution, p_target.single_step_execution);
    changed += copy_primitive_field(p_source.trace_insertion_delay, p_target.trace_insertion_delay);
    // Java parity: ReflectionUtil.copyFields treats a Set<String> as a plain object and recurses into
    // its (private, hence skipped) fields, so filterByNet is never copied. DebugSettings is Java-
    // transient and never populated by Gson, so this is unobservable; it is reproduced here so the
    // copy stays faithful to the Java count/behaviour.
    changed += copy_array_field(p_source.operation_filters, p_target.operation_filters);
    return changed;
}

template <>
const std::vector<SettingsField<DebugSettings>>& settings_fields<DebugSettings>()
{
    using S = DebugSettings;
    static const std::vector<SettingsField<S>> fields = {
        settings_plain_leaf_field("enableDetailedLogging", "enable_detailed_logging", &S::enable_detailed_logging),
        settings_plain_leaf_field("singleStepExecution", "single_step_execution", &S::single_step_execution),
        settings_plain_leaf_field("traceInsertionDelay", "trace_insertion_delay", &S::trace_insertion_delay),
        settings_plain_leaf_field("filterByNet", "filter_by_net", &S::filter_by_net),
        settings_plain_leaf_field("operationFilters", "operation_filters", &S::operation_filters),
    };
    return fields;
}

} // namespace freerouting::settings

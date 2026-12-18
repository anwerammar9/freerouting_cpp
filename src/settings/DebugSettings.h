#pragma once

// Mirrors Java settings/DebugSettings.java (routing-engine debugging knobs). JSON name "debug"
// inside GlobalSettings; the Java field is `transient`, so it is never serialized (but, like Java,
// it is still handled by GlobalSettings.copy_fields).

#include <optional>
#include <string>
#include <vector>

#include "settings/SettingsFieldTable.h"

namespace freerouting::settings {

/** Java settings/DebugSettings.java. */
struct DebugSettings
{
    /** Java `boolean enableDetailedLogging` (JSON "enable_detailed_logging"). */
    bool enable_detailed_logging = false;
    /** Java `boolean singleStepExecution` (JSON "single_step_execution"). */
    bool single_step_execution = false;
    /** Java `int traceInsertionDelay` (JSON "trace_insertion_delay"). */
    int trace_insertion_delay = 0;
    /**
     * Java `Set<String> filterByNet = new HashSet<>()` (JSON "filter_by_net"). Held as a vector;
     * order is only relevant for the JSON round trip.
     */
    std::vector<std::string> filter_by_net;
    /** Java `String[] operationFilters` default (JSON "operation_filters"). */
    std::vector<std::string> operation_filters = default_operation_filters();

    DebugSettings() = default;

    /** Java DebugSettings default operation filters, in declaration order. */
    static std::vector<std::string> default_operation_filters();

    /**
     * Java isNetPermitted(int netNumber, String netName): all nets are permitted when the filter is
     * empty; otherwise the number must appear as "N"/"Net #N"/"Net#N" or the lower-cased net name.
     * p_net_name is std::nullopt for Java `null`.
     */
    bool is_net_permitted(int p_net_number, const std::optional<std::string>& p_net_name) const;

    std::string to_string() const;
};

/** Java ReflectionUtil.copyFields(source, target) for DebugSettings. */
int copy_fields(const DebugSettings& p_source, DebugSettings& p_target);

template <>
const std::vector<SettingsField<DebugSettings>>& settings_fields<DebugSettings>();

} // namespace freerouting::settings

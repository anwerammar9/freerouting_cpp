#pragma once

#include <optional>
#include <string>

namespace freerouting::datastructures {

/**
 * Port of Java util.TextManager.convertFromTimespanToDurationFormat: "HH:mm:ss" -> "PT{H}H{M}M{S}S",
 * "mm:ss" -> "PT{M}M{S}S", "ss" -> "PT{S}S" (Java String.split(":"), so trailing empty parts are
 * dropped; more than three parts give just "PT").
 */
std::string convert_from_timespan_to_duration_format(const std::string& p_timespan);

/**
 * Port of Java util.TextManager.parseTimespanString: the whole number of seconds of the timespan
 * (Duration.parse(...).getSeconds(), i.e. floored), or std::nullopt for a blank or unparsable
 * value. Lives in datastructures because the settings, autoroute and management libraries all
 * need it; management::TextManager delegates here.
 */
std::optional<long long> parse_timespan_string(const std::string& p_timespan);

} // namespace freerouting::datastructures

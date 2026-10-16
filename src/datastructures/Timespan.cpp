#include "datastructures/Timespan.h"

#include <limits>
#include <regex>
#include <vector>

namespace freerouting::datastructures {

namespace {

/** Java String.split with a single-character separator (limit 0: trailing empty parts dropped). */
std::vector<std::string> java_split(const std::string& p_text, char p_separator)
{
    std::vector<std::string> parts;
    std::size_t begin = 0;
    while (true)
    {
        const std::size_t pos = p_text.find(p_separator, begin);
        if (pos == std::string::npos)
        {
            parts.push_back(p_text.substr(begin));
            break;
        }
        parts.push_back(p_text.substr(begin, pos - begin));
        begin = pos + 1;
    }
    while (!parts.empty() && parts.back().empty())
    {
        parts.pop_back();
    }
    return parts;
}

/** Java String.isBlank: empty or only whitespace. */
bool is_blank(const std::string& p_text)
{
    for (char c : p_text)
    {
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != '\f' && c != '\v')
        {
            return false;
        }
    }
    return true;
}

/** Long.parseLong of a regex-matched signed digit group; std::nullopt on overflow. */
std::optional<long long> parse_long(const std::string& p_text)
{
    try
    {
        std::size_t consumed = 0;
        const long long value = std::stoll(p_text, &consumed, 10);
        if (consumed != p_text.size())
        {
            return std::nullopt;
        }
        return value;
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
}

bool add_overflows(long long p_a, long long p_b, long long& p_result)
{
    return __builtin_add_overflow(p_a, p_b, &p_result);
}

bool mul_overflows(long long p_a, long long p_b, long long& p_result)
{
    return __builtin_mul_overflow(p_a, p_b, &p_result);
}

} // namespace

std::string convert_from_timespan_to_duration_format(const std::string& p_timespan)
{
    const std::vector<std::string> parts = java_split(p_timespan, ':');
    std::string duration = "PT";
    if (parts.size() == 3)
    {
        duration += parts[0] + "H" + parts[1] + "M" + parts[2] + "S";
    }
    else if (parts.size() == 2)
    {
        duration += parts[0] + "M" + parts[1] + "S";
    }
    else if (parts.size() == 1)
    {
        duration += parts[0] + "S";
    }
    return duration;
}

std::optional<long long> parse_timespan_string(const std::string& p_timespan)
{
    if (is_blank(p_timespan))
    {
        return std::nullopt;
    }
    // Java Duration.parse pattern (days are never produced by the conversion above).
    static const std::regex pattern(
        "([-+]?)P(?:([-+]?[0-9]+)D)?(T(?:([-+]?[0-9]+)H)?(?:([-+]?[0-9]+)M)?(?:([-+]?[0-9]+)(?:[.,]([0-9]{0,9}))?S)?)?",
        std::regex::icase);
    const std::string text = convert_from_timespan_to_duration_format(p_timespan);
    std::smatch match;
    if (!std::regex_match(text, match, pattern))
    {
        return std::nullopt;
    }
    // Duration.parse: "T" must be followed by at least one of H/M/S, and something must be given.
    const bool has_hours = match[4].matched;
    const bool has_minutes = match[5].matched;
    const bool has_seconds = match[6].matched;
    const bool has_time_section = match[3].matched;
    if (!match[2].matched && !has_time_section)
    {
        return std::nullopt;
    }
    if (has_time_section && !has_hours && !has_minutes && !has_seconds)
    {
        return std::nullopt;
    }

    long long total = 0;
    long long term = 0;
    if (match[2].matched)
    {
        const auto days = parse_long(match[2].str());
        if (!days || mul_overflows(*days, 86400LL, term) || add_overflows(total, term, total))
        {
            return std::nullopt;
        }
    }
    if (has_hours)
    {
        const auto hours = parse_long(match[4].str());
        if (!hours || mul_overflows(*hours, 3600LL, term) || add_overflows(total, term, total))
        {
            return std::nullopt;
        }
    }
    if (has_minutes)
    {
        const auto minutes = parse_long(match[5].str());
        if (!minutes || mul_overflows(*minutes, 60LL, term) || add_overflows(total, term, total))
        {
            return std::nullopt;
        }
    }
    bool negative_fraction = false;
    if (has_seconds)
    {
        const std::string seconds_text = match[6].str();
        const auto seconds = parse_long(seconds_text);
        if (!seconds || add_overflows(total, *seconds, total))
        {
            return std::nullopt;
        }
        if (match[7].matched)
        {
            const std::string fraction = match[7].str();
            const bool fraction_nonzero = fraction.find_first_not_of('0') != std::string::npos;
            // Java: the nanos take the sign of the seconds field.
            negative_fraction = fraction_nonzero && !seconds_text.empty() && seconds_text[0] == '-';
        }
    }
    if (match[1].str() == "-")
    {
        // A leading '-' negates the whole duration (Java Duration.negated()).
        if (total == std::numeric_limits<long long>::min())
        {
            return std::nullopt;
        }
        total = -total;
        // The fraction sign flips with it.
        if (has_seconds && match[7].matched && match[7].str().find_first_not_of('0') != std::string::npos)
        {
            negative_fraction = !negative_fraction;
        }
    }
    // getSeconds() floors: a negative sub-second remainder borrows one second.
    if (negative_fraction)
    {
        if (total == std::numeric_limits<long long>::min())
        {
            return std::nullopt;
        }
        --total;
    }
    return total;
}

} // namespace freerouting::datastructures

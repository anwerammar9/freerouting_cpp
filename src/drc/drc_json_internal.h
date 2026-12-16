#pragma once

#include <charconv>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

/**
 * Internal hand-rolled JSON helpers shared by the DRC report/summary
 * serializers. The project has no JSON library; this keeps formatting
 * identical between DrcReport and DrcSummaryResponse.
 */
namespace freerouting {
namespace drc {
namespace detail {

inline std::string json_escape(const std::string& p_value)
{
    std::string result;
    result.reserve(p_value.size() + 8);
    for (char c : p_value)
    {
        switch (c)
        {
        case '"':
            result += "\\\"";
            break;
        case '\\':
            result += "\\\\";
            break;
        case '\b':
            result += "\\b";
            break;
        case '\f':
            result += "\\f";
            break;
        case '\n':
            result += "\\n";
            break;
        case '\r':
            result += "\\r";
            break;
        case '\t':
            result += "\\t";
            break;
        default:
            if (static_cast<unsigned char>(c) < 0x20)
            {
                std::ostringstream hex;
                hex << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                    << static_cast<int>(static_cast<unsigned char>(c));
                result += hex.str();
            }
            else
            {
                result += c;
            }
        }
    }
    return result;
}

inline void json_append_string(std::string& o_json, const std::string& p_value)
{
    o_json.push_back('"');
    o_json += json_escape(p_value);
    o_json.push_back('"');
}

inline void json_append_double(std::string& o_json, double p_value)
{
    const int64_t as_int = static_cast<int64_t>(p_value);
    if (static_cast<double>(as_int) == p_value)
    {
        o_json += std::to_string(as_int);
    }
    else
    {
        std::ostringstream stream;
        stream << std::setprecision(12) << p_value;
        o_json += stream.str();
    }
}

/**
 * Java String.format(Locale.ROOT, "%.2f", v): Formatter rounds the shortest decimal representation of the
 * double HALF_UP (103.505 -> "103.51", -119.605 -> "-119.61"), where printf rounds the exact binary value
 * (103.50499... -> "103.50").
 */
inline std::string java_format_2f(double p_value)
{
    char buffer[400];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), p_value, std::chars_format::fixed);
    std::string text(buffer, result.ptr);
    const bool negative = !text.empty() && text[0] == '-';
    if (negative)
    {
        text.erase(0, 1);
    }
    const size_t dot = text.find('.');
    std::string int_part = dot == std::string::npos ? text : text.substr(0, dot);
    std::string frac_part = dot == std::string::npos ? std::string() : text.substr(dot + 1);
    const bool round_up = frac_part.size() > 2 && frac_part[2] >= '5';
    frac_part.resize(2, '0');
    std::string digits = int_part + frac_part;
    if (round_up)
    {
        int i = static_cast<int>(digits.size()) - 1;
        for (; i >= 0 && digits[static_cast<size_t>(i)] == '9'; --i)
        {
            digits[static_cast<size_t>(i)] = '0';
        }
        if (i < 0)
        {
            digits.insert(digits.begin(), '1');
        }
        else
        {
            ++digits[static_cast<size_t>(i)];
        }
    }
    return std::string(negative ? "-" : "") + digits.substr(0, digits.size() - 2) + "." + digits.substr(digits.size() - 2);
}

/**
 * Java GsonProvider.TwoDecimalDoubleAdapter: new BigDecimal(String.format(Locale.ROOT, "%.2f", v)),
 * null for NaN and infinities. BigDecimal has no negative zero, so "-0.00" is written as "0.00".
 */
inline void json_append_gson_double(std::string& o_json, double p_value)
{
    if (!std::isfinite(p_value))
    {
        o_json += "null";
        return;
    }
    const std::string text = java_format_2f(p_value);
    o_json += text == "-0.00" ? "0.00" : text;
}

/**
 * Re-indents compact JSON the way GsonBuilder.setPrettyPrinting() writes it: two spaces per level,
 * "name": value, one member or element per line, and empty arrays and objects as [] and {}.
 */
inline std::string gson_pretty(const std::string& p_compact)
{
    std::string out;
    out.reserve(p_compact.size() * 2);
    int depth = 0;
    bool in_string = false;
    auto newline = [&](int p_depth) {
        out.push_back('\n');
        out.append(static_cast<size_t>(p_depth) * 2, ' ');
    };
    for (size_t i = 0; i < p_compact.size(); ++i)
    {
        const char c = p_compact[i];
        if (in_string)
        {
            out.push_back(c);
            if (c == '\\' && i + 1 < p_compact.size())
            {
                out.push_back(p_compact[++i]);
            }
            else if (c == '"')
            {
                in_string = false;
            }
            continue;
        }
        switch (c)
        {
        case '"':
            in_string = true;
            out.push_back(c);
            break;
        case '{':
        case '[':
            out.push_back(c);
            if (i + 1 < p_compact.size() && (p_compact[i + 1] == '}' || p_compact[i + 1] == ']'))
            {
                out.push_back(p_compact[++i]); // empty: [] or {}
            }
            else
            {
                newline(++depth);
            }
            break;
        case '}':
        case ']':
            newline(--depth);
            out.push_back(c);
            break;
        case ',':
            out.push_back(c);
            newline(depth);
            break;
        case ':':
            out += ": ";
            break;
        default:
            out.push_back(c);
        }
    }
    return out;
}

} // namespace detail
} // namespace drc
} // namespace freerouting
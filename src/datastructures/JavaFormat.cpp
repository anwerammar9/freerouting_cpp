#include "datastructures/JavaFormat.h"

#include <limits>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

namespace freerouting::datastructures {

namespace {

/**
 * Shared implementation for Java Double.toString / Float.toString. The shortest
 * round-trip digits are taken from std::to_chars in scientific notation (the
 * same digit sequence Java's Ryu/Schubfach produces) and then laid out with
 * Java's fixed/scientific thresholds.
 */
template <typename T>
std::string format_java_number(T p_value)
{
    if (std::isnan(p_value))
    {
        return "NaN";
    }
    if (std::isinf(p_value))
    {
        return std::signbit(p_value) ? "-Infinity" : "Infinity";
    }
    if (p_value == static_cast<T>(0))
    {
        return std::signbit(p_value) ? "-0.0" : "0.0";
    }

    const bool negative = std::signbit(p_value);
    const T magnitude = negative ? -p_value : p_value;

    char buffer[64];
    const std::to_chars_result result =
        std::to_chars(buffer, buffer + sizeof(buffer), magnitude, std::chars_format::scientific);
    const std::string scientific(buffer, result.ptr);

    // scientific = "D[.DDD]e[+/-]XX"
    const std::size_t exponent_pos = scientific.find('e');
    std::string digits;
    digits.reserve(exponent_pos);
    for (std::size_t i = 0; i < exponent_pos; ++i)
    {
        if (scientific[i] != '.')
        {
            digits.push_back(scientific[i]);
        }
    }
    std::string exponent_text = scientific.substr(exponent_pos + 1);
    if (!exponent_text.empty() && exponent_text.front() == '+')
    {
        exponent_text.erase(exponent_text.begin());
    }
    const int exponent = std::stoi(exponent_text);
    const int digit_count = static_cast<int>(digits.size());

    std::string result_text;
    if (exponent >= -3 && exponent < 7)
    {
        // Java plain notation (10^-3 <= magnitude < 10^7).
        if (exponent >= 0)
        {
            const int integer_digits = exponent + 1;
            if (integer_digits >= digit_count)
            {
                result_text = digits + std::string(static_cast<std::size_t>(integer_digits - digit_count), '0') + ".0";
            }
            else
            {
                result_text = digits.substr(0, static_cast<std::size_t>(integer_digits)) + "."
                    + digits.substr(static_cast<std::size_t>(integer_digits));
            }
        }
        else
        {
            result_text = "0." + std::string(static_cast<std::size_t>(-exponent - 1), '0') + digits;
        }
    }
    else
    {
        // Java computerized scientific notation.
        result_text.push_back(digits.front());
        if (digit_count > 1)
        {
            result_text += "." + digits.substr(1);
        }
        else
        {
            result_text += ".0";
        }
        result_text += "E" + std::to_string(exponent);
    }

    return negative ? "-" + result_text : result_text;
}

} // namespace

std::string java_double_to_string(double p_value)
{
    return format_java_number<double>(p_value);
}

std::string java_float_to_string(float p_value)
{
    return format_java_number<float>(p_value);
}

std::string java_number_format(double p_value, int p_min_fraction_digits, int p_max_fraction_digits)
{
    if (std::isnan(p_value))
    {
        return "NaN";
    }
    const bool negative = std::signbit(p_value);
    if (std::isinf(p_value))
    {
        return negative ? "-\u221E" : "\u221E";
    }
    // printf rounds the exact binary value to nearest, ties to even: DecimalFormat's HALF_EVEN.
    const int max_fraction = std::max(p_max_fraction_digits, 0);
    const int min_fraction = std::clamp(p_min_fraction_digits, 0, max_fraction);
    const int length = std::snprintf(nullptr, 0, "%.*f", max_fraction, std::fabs(p_value));
    std::string digits(static_cast<std::size_t>(length) + 1, '\0');
    std::snprintf(digits.data(), digits.size(), "%.*f", max_fraction, std::fabs(p_value));
    digits.resize(static_cast<std::size_t>(length));

    std::string integer_part = digits;
    std::string fraction_part;
    const std::size_t point = digits.find('.');
    if (point != std::string::npos)
    {
        integer_part = digits.substr(0, point);
        fraction_part = digits.substr(point + 1);
    }
    while (static_cast<int>(fraction_part.size()) > min_fraction && fraction_part.back() == '0')
    {
        fraction_part.pop_back();
    }

    std::string result = negative ? "-" : "";
    for (std::size_t i = 0; i < integer_part.size(); ++i)
    {
        if (i > 0 && (integer_part.size() - i) % 3 == 0)
        {
            result += ',';
        }
        result += integer_part[i];
    }
    if (!fraction_part.empty())
    {
        result += '.';
        result += fraction_part;
    }
    return result;
}

long long java_math_round(double p_value)
{
    if (std::isnan(p_value))
    {
        return 0;
    }
    const double rounded = std::floor(p_value + 0.5);
    if (rounded >= 9.223372036854775807e18)
    {
        return std::numeric_limits<long long>::max();
    }
    if (rounded <= -9.223372036854775808e18)
    {
        return std::numeric_limits<long long>::min();
    }
    return static_cast<long long>(rounded);
}

} // namespace freerouting::datastructures

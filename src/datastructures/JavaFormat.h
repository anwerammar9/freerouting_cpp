#pragma once

#include <string>

namespace freerouting::datastructures {

/**
 * Formats a double exactly like Java Double.toString: the shortest decimal
 * representation that round-trips, using plain notation for magnitudes in
 * [1e-3, 1e7) and computerized scientific notation (e.g. "1.0E7") outside that
 * range. Integral values always carry a fraction part ("1.0").
 *
 * Java parity: the DSN/SES writers call String.valueOf(double), so the shape
 * output is only token-equal to Java when these helpers are used.
 */
std::string java_double_to_string(double p_value);

/**
 * Formats a float exactly like Java Float.toString. Same rules as
 * java_double_to_string, on the shortest float round-trip representation.
 */
std::string java_float_to_string(float p_value);

/**
 * Formats a double like java.text.NumberFormat.getInstance(Locale.ENGLISH) with the given
 * minimum and maximum fraction digits: "," grouping by three, HALF_EVEN rounding on the exact
 * binary value, "-" kept when a negative value rounds to zero ("-0"), "NaN", "\u221E" ("∞").
 * Used by FloatPoint.toString(Locale) and the PrintableShape texts.
 */
std::string java_number_format(double p_value, int p_min_fraction_digits, int p_max_fraction_digits);

/**
 * Java String.format(Locale.ROOT, "%.<p_digits>f", v) for a double (a float argument is widened to double
 * first, as Java's Formatter does): the shortest decimal representation rounded HALF_UP (103.505 -> "103.51"
 * for 2 digits, where printf gives "103.50"). Finite values only.
 */
std::string java_format_fixed(double p_value, int p_digits);

/**
 * Java Formatter width: pads p_text with spaces to p_width characters (code points, as Java counts the
 * UTF-16 chars of these texts), on the right when p_left_justify ("%-34s"), else on the left ("%12s").
 */
std::string java_pad(const std::string& p_text, int p_width, bool p_left_justify = false);

/** Java Math.round(double): floor(p_value + 0.5) as a long (NaN gives 0; the long range is clamped). */
long long java_math_round(double p_value);

} // namespace freerouting::datastructures

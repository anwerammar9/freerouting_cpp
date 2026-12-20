// Tests for the Java-parity number formatting helpers. The expected strings are
// the output of Double.toString / Float.toString on JDK 25.

#include "datastructures/JavaFormat.h"

#include <gtest/gtest.h>

#include <limits>

namespace freerouting::datastructures {
namespace {

TEST(JavaFormatTest, DoublePlainNotation)
{
    EXPECT_EQ("0.0", java_double_to_string(0.0));
    EXPECT_EQ("-0.0", java_double_to_string(-0.0));
    EXPECT_EQ("1.0", java_double_to_string(1.0));
    EXPECT_EQ("2.0", java_double_to_string(2.0));
    EXPECT_EQ("0.1", java_double_to_string(0.1));
    EXPECT_EQ("0.001", java_double_to_string(0.001));
    EXPECT_EQ("338.5", java_double_to_string(338.5));
    EXPECT_EQ("-2.5", java_double_to_string(-2.5));
    EXPECT_EQ("0.3333333333333333", java_double_to_string(1.0 / 3.0));
    EXPECT_EQ("9999999.0", java_double_to_string(9999999.0));
}

TEST(JavaFormatTest, DoubleScientificNotation)
{
    EXPECT_EQ("1.0E7", java_double_to_string(1.0e7));
    EXPECT_EQ("1.0E-4", java_double_to_string(1.0e-4));
    EXPECT_EQ("1.23456789E8", java_double_to_string(123456789.0));
    EXPECT_EQ("1.2345678E7", java_double_to_string(12345678.0));
    EXPECT_EQ("1.5E-7", java_double_to_string(1.5e-7));
    EXPECT_EQ("1.0E10", java_double_to_string(1.0e10));
    EXPECT_EQ("1.0E20", java_double_to_string(1.0e20));
    EXPECT_EQ("1.0E-300", java_double_to_string(1.0e-300));
}

TEST(JavaFormatTest, DoubleSpecialValues)
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    EXPECT_EQ("NaN", java_double_to_string(nan));
    EXPECT_EQ("Infinity", java_double_to_string(inf));
    EXPECT_EQ("-Infinity", java_double_to_string(-inf));
}

TEST(JavaFormatTest, FloatPlainNotation)
{
    EXPECT_EQ("0.0", java_float_to_string(0.0f));
    EXPECT_EQ("-0.0", java_float_to_string(-0.0f));
    EXPECT_EQ("1.0", java_float_to_string(1.0f));
    EXPECT_EQ("0.1", java_float_to_string(0.1f));
    EXPECT_EQ("0.33333334", java_float_to_string(1.0f / 3.0f));
    EXPECT_EQ("9999999.0", java_float_to_string(9999999.0f));
}

TEST(JavaFormatTest, FloatScientificNotation)
{
    EXPECT_EQ("1.0E7", java_float_to_string(1.0e7f));
    EXPECT_EQ("1.0E-4", java_float_to_string(1.0e-4f));
    EXPECT_EQ("1.2345679E8", java_float_to_string(123456789.0f));
    EXPECT_EQ("1.0E10", java_float_to_string(1.0e10f));
}

// java.text.NumberFormat.getInstance(Locale.ENGLISH), JDK 25 (T625c oracle).
TEST(JavaFormatTest, NumberFormatEnglishMaxFourFractionDigits)
{
    const auto nf4 = [](double p_value) { return java_number_format(p_value, 0, 4); };
    EXPECT_EQ("0", nf4(0.0));
    EXPECT_EQ("-0", nf4(-0.0));
    EXPECT_EQ("1", nf4(1.0));
    EXPECT_EQ("-1.5", nf4(-1.5));
    EXPECT_EQ("0.0312", nf4(0.03125)); // exact tie: HALF_EVEN
    EXPECT_EQ("0.0001", nf4(0.00015)); // the double is just below the tie
    EXPECT_EQ("0.0003", nf4(0.00025)); // the double is just above the tie
    EXPECT_EQ("1,234,567.8912", nf4(1234567.891234));
    EXPECT_EQ("-9,876.5432", nf4(-9876.54321));
    EXPECT_EQ("0", nf4(1e-9));
    EXPECT_EQ("-0", nf4(-1e-9));
    EXPECT_EQ("123.4567", nf4(123.45675));
    EXPECT_EQ("100,000,000,000,000,000,000", nf4(1e20));
    EXPECT_EQ("NaN", nf4(std::numeric_limits<double>::quiet_NaN()));
    EXPECT_EQ("\u221E", nf4(std::numeric_limits<double>::infinity()));
    EXPECT_EQ("-\u221E", nf4(-std::numeric_limits<double>::infinity()));
    EXPECT_EQ("0.1", nf4(static_cast<float>(0.1)));
}

TEST(JavaFormatTest, NumberFormatEnglishFixedTwoFractionDigits)
{
    const auto nf2 = [](double p_value) { return java_number_format(p_value, 2, 2); };
    EXPECT_EQ("0.00", nf2(0.0));
    EXPECT_EQ("-0.00", nf2(-0.0));
    EXPECT_EQ("-1.50", nf2(-1.5));
    EXPECT_EQ("0.03", nf2(0.03125));
    EXPECT_EQ("1,234,567.89", nf2(1234567.891234));
    EXPECT_EQ("123.46", nf2(123.45675));
    EXPECT_EQ("100,000,000,000,000,000,000.00", nf2(1e20));
    EXPECT_EQ("-0.00", nf2(-1e-9));
}

} // namespace
} // namespace freerouting::datastructures

#include "settings/Json.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <sstream>

namespace freerouting::settings {

namespace {

std::string format_double(double p_value)
{
    if (std::isnan(p_value))
    {
        return "NaN";
    }
    if (std::isinf(p_value))
    {
        return p_value > 0 ? "Infinity" : "-Infinity";
    }
    char buffer[64];
    auto [ptr, ec] = std::to_chars(buffer, buffer + sizeof(buffer), p_value);
    (void)ec;
    std::string result(buffer, ptr);
    if (result.find_first_of(".eE") == std::string::npos)
    {
        result += ".0";
    }
    return result;
}

/** Appends the UTF-8 encoding of a Unicode code point. */
void append_utf8(std::string& p_out, unsigned int p_code_point)
{
    if (p_code_point <= 0x7F)
    {
        p_out += static_cast<char>(p_code_point);
    }
    else if (p_code_point <= 0x7FF)
    {
        p_out += static_cast<char>(0xC0 | (p_code_point >> 6));
        p_out += static_cast<char>(0x80 | (p_code_point & 0x3F));
    }
    else if (p_code_point <= 0xFFFF)
    {
        p_out += static_cast<char>(0xE0 | (p_code_point >> 12));
        p_out += static_cast<char>(0x80 | ((p_code_point >> 6) & 0x3F));
        p_out += static_cast<char>(0x80 | (p_code_point & 0x3F));
    }
    else
    {
        p_out += static_cast<char>(0xF0 | (p_code_point >> 18));
        p_out += static_cast<char>(0x80 | ((p_code_point >> 12) & 0x3F));
        p_out += static_cast<char>(0x80 | ((p_code_point >> 6) & 0x3F));
        p_out += static_cast<char>(0x80 | (p_code_point & 0x3F));
    }
}

class Parser
{
public:
    explicit Parser(const std::string& p_text)
        : text_(p_text)
    {
    }

    Json parse()
    {
        skip_whitespace();
        Json result = parse_value();
        skip_whitespace();
        if (pos_ != text_.size())
        {
            fail("trailing characters after the top-level value");
        }
        return result;
    }

private:
    [[noreturn]] void fail(const std::string& p_message) const
    {
        throw JsonParseError(p_message + " at offset " + std::to_string(pos_));
    }

    bool at_end() const { return pos_ >= text_.size(); }
    char peek() const
    {
        if (at_end())
        {
            fail("unexpected end of input");
        }
        return text_[pos_];
    }

    void skip_whitespace()
    {
        while (!at_end())
        {
            const char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
            {
                ++pos_;
            }
            else
            {
                break;
            }
        }
    }

    void expect(char p_char)
    {
        if (at_end() || text_[pos_] != p_char)
        {
            fail(std::string("expected '") + p_char + "'");
        }
        ++pos_;
    }

    Json parse_value()
    {
        if (at_end())
        {
            fail("unexpected end of input");
        }
        const char c = text_[pos_];
        switch (c)
        {
        case '{':
            return parse_object();
        case '[':
            return parse_array();
        case '"':
            return Json(parse_string());
        case 't':
            expect_literal("true");
            return Json(true);
        case 'f':
            expect_literal("false");
            return Json(false);
        case 'n':
            expect_literal("null");
            return Json();
        default:
            if (c == '-' || (c >= '0' && c <= '9'))
            {
                return parse_number();
            }
            fail("unexpected character");
        }
    }

    void expect_literal(const char* p_literal)
    {
        const std::size_t length = std::char_traits<char>::length(p_literal);
        if (text_.compare(pos_, length, p_literal) != 0)
        {
            fail(std::string("invalid literal, expected ") + p_literal);
        }
        pos_ += length;
    }

    Json parse_object()
    {
        expect('{');
        Json result = Json::object();
        skip_whitespace();
        if (!at_end() && text_[pos_] == '}')
        {
            ++pos_;
            return result;
        }
        while (true)
        {
            skip_whitespace();
            if (at_end() || text_[pos_] != '"')
            {
                fail("expected a string key");
            }
            std::string key = parse_string();
            skip_whitespace();
            expect(':');
            skip_whitespace();
            result.object_items().emplace_back(std::move(key), parse_value());
            skip_whitespace();
            if (at_end())
            {
                fail("unterminated object");
            }
            if (text_[pos_] == ',')
            {
                ++pos_;
                continue;
            }
            if (text_[pos_] == '}')
            {
                ++pos_;
                break;
            }
            fail("expected ',' or '}'");
        }
        return result;
    }

    Json parse_array()
    {
        expect('[');
        Json result = Json::array();
        skip_whitespace();
        if (!at_end() && text_[pos_] == ']')
        {
            ++pos_;
            return result;
        }
        while (true)
        {
            skip_whitespace();
            result.array_items().push_back(parse_value());
            skip_whitespace();
            if (at_end())
            {
                fail("unterminated array");
            }
            if (text_[pos_] == ',')
            {
                ++pos_;
                continue;
            }
            if (text_[pos_] == ']')
            {
                ++pos_;
                break;
            }
            fail("expected ',' or ']'");
        }
        return result;
    }

    std::string parse_string()
    {
        expect('"');
        std::string result;
        while (true)
        {
            if (at_end())
            {
                fail("unterminated string");
            }
            const char c = text_[pos_++];
            if (c == '"')
            {
                break;
            }
            if (c != '\\')
            {
                result += c;
                continue;
            }
            if (at_end())
            {
                fail("unterminated escape");
            }
            const char escape = text_[pos_++];
            switch (escape)
            {
            case '"':
                result += '"';
                break;
            case '\\':
                result += '\\';
                break;
            case '/':
                result += '/';
                break;
            case 'b':
                result += '\b';
                break;
            case 'f':
                result += '\f';
                break;
            case 'n':
                result += '\n';
                break;
            case 'r':
                result += '\r';
                break;
            case 't':
                result += '\t';
                break;
            case 'u':
            {
                unsigned int code_point = parse_hex4();
                // Combine UTF-16 surrogate pairs into one code point.
                if (code_point >= 0xD800 && code_point <= 0xDBFF && pos_ + 1 < text_.size()
                    && text_[pos_] == '\\' && text_[pos_ + 1] == 'u')
                {
                    pos_ += 2;
                    const unsigned int low = parse_hex4();
                    if (low >= 0xDC00 && low <= 0xDFFF)
                    {
                        code_point = 0x10000 + ((code_point - 0xD800) << 10) + (low - 0xDC00);
                    }
                    else
                    {
                        append_utf8(result, code_point);
                        code_point = low;
                    }
                }
                append_utf8(result, code_point);
                break;
            }
            default:
                fail("invalid escape sequence");
            }
        }
        return result;
    }

    unsigned int parse_hex4()
    {
        if (pos_ + 4 > text_.size())
        {
            fail("truncated \\u escape");
        }
        unsigned int value = 0;
        for (int i = 0; i < 4; ++i)
        {
            const char c = text_[pos_++];
            value <<= 4;
            if (c >= '0' && c <= '9')
            {
                value |= static_cast<unsigned int>(c - '0');
            }
            else if (c >= 'a' && c <= 'f')
            {
                value |= static_cast<unsigned int>(c - 'a' + 10);
            }
            else if (c >= 'A' && c <= 'F')
            {
                value |= static_cast<unsigned int>(c - 'A' + 10);
            }
            else
            {
                fail("invalid hex digit in \\u escape");
            }
        }
        return value;
    }

    Json parse_number()
    {
        const std::size_t start = pos_;
        if (!at_end() && text_[pos_] == '-')
        {
            ++pos_;
        }
        while (!at_end() && text_[pos_] >= '0' && text_[pos_] <= '9')
        {
            ++pos_;
        }
        if (!at_end() && text_[pos_] == '.')
        {
            ++pos_;
            while (!at_end() && text_[pos_] >= '0' && text_[pos_] <= '9')
            {
                ++pos_;
            }
        }
        if (!at_end() && (text_[pos_] == 'e' || text_[pos_] == 'E'))
        {
            ++pos_;
            if (!at_end() && (text_[pos_] == '+' || text_[pos_] == '-'))
            {
                ++pos_;
            }
            while (!at_end() && text_[pos_] >= '0' && text_[pos_] <= '9')
            {
                ++pos_;
            }
        }
        if (pos_ == start)
        {
            fail("invalid number");
        }
        return Json::number(text_.substr(start, pos_ - start));
    }

    const std::string& text_;
    std::size_t pos_ = 0;
};

void write_indent(std::string& p_out, int p_indent, int p_depth)
{
    p_out.append(static_cast<std::size_t>(p_indent) * static_cast<std::size_t>(p_depth), ' ');
}

void write_value(std::string& p_out, const Json& p_value, int p_indent, int p_depth, bool p_pretty)
{
    switch (p_value.type())
    {
    case Json::Type::Null:
        p_out += "null";
        break;
    case Json::Type::Boolean:
        p_out += p_value.as_bool() ? "true" : "false";
        break;
    case Json::Type::Number:
        p_out += p_value.number_text();
        break;
    case Json::Type::String:
        p_out += '"';
        p_out += Json::escape_string(p_value.as_string());
        p_out += '"';
        break;
    case Json::Type::Array:
    {
        const auto& items = p_value.as_array();
        if (items.empty())
        {
            p_out += "[]";
            break;
        }
        p_out += '[';
        for (std::size_t i = 0; i < items.size(); ++i)
        {
            if (i > 0)
            {
                p_out += ',';
            }
            if (p_pretty)
            {
                p_out += '\n';
                write_indent(p_out, p_indent, p_depth + 1);
            }
            write_value(p_out, items[i], p_indent, p_depth + 1, p_pretty);
        }
        if (p_pretty)
        {
            p_out += '\n';
            write_indent(p_out, p_indent, p_depth);
        }
        p_out += ']';
        break;
    }
    case Json::Type::Object:
    {
        const auto& members = p_value.as_object();
        if (members.empty())
        {
            p_out += "{}";
            break;
        }
        p_out += '{';
        for (std::size_t i = 0; i < members.size(); ++i)
        {
            if (i > 0)
            {
                p_out += ',';
            }
            if (p_pretty)
            {
                p_out += '\n';
                write_indent(p_out, p_indent, p_depth + 1);
            }
            p_out += '"';
            p_out += Json::escape_string(members[i].first);
            p_out += "\":";
            if (p_pretty)
            {
                p_out += ' ';
            }
            write_value(p_out, members[i].second, p_indent, p_depth + 1, p_pretty);
        }
        if (p_pretty)
        {
            p_out += '\n';
            write_indent(p_out, p_indent, p_depth);
        }
        p_out += '}';
        break;
    }
    }
}

} // namespace

Json::Json(double p_value)
    : type_(Type::Number)
    , text_(format_double(p_value))
{
}

Json::Json(float p_value)
    : type_(Type::Number)
    , text_(format_double(static_cast<double>(p_value)))
{
}

Json Json::array()
{
    Json result;
    result.type_ = Type::Array;
    return result;
}

Json Json::object()
{
    Json result;
    result.type_ = Type::Object;
    return result;
}

Json Json::number(std::string p_text)
{
    Json result;
    result.type_ = Type::Number;
    result.text_ = std::move(p_text);
    return result;
}

bool Json::as_bool() const
{
    if (type_ != Type::Boolean)
    {
        throw JsonParseError("JSON value is not a boolean");
    }
    return boolean_;
}

const std::string& Json::number_text() const
{
    if (type_ != Type::Number)
    {
        throw JsonParseError("JSON value is not a number");
    }
    return text_;
}

double Json::as_double() const
{
    if (type_ != Type::Number)
    {
        throw JsonParseError("JSON value is not a number");
    }
    if (text_ == "NaN")
    {
        return std::nan("");
    }
    if (text_ == "Infinity")
    {
        return std::numeric_limits<double>::infinity();
    }
    if (text_ == "-Infinity")
    {
        return -std::numeric_limits<double>::infinity();
    }
    std::size_t consumed = 0;
    const double value = std::stod(text_, &consumed);
    if (consumed != text_.size())
    {
        throw JsonParseError("invalid number: " + text_);
    }
    return value;
}

long long Json::as_long() const
{
    if (type_ != Type::Number)
    {
        throw JsonParseError("JSON value is not a number");
    }
    long long value = 0;
    const auto [ptr, ec] = std::from_chars(text_.data(), text_.data() + text_.size(), value);
    if (ec == std::errc() && ptr == text_.data() + text_.size())
    {
        return value;
    }
    // Fall back to a double for values such as "1.0" (Gson coerces these).
    return static_cast<long long>(as_double());
}

const std::string& Json::as_string() const
{
    if (type_ != Type::String)
    {
        throw JsonParseError("JSON value is not a string");
    }
    return text_;
}

const Json::Array& Json::as_array() const
{
    if (type_ != Type::Array)
    {
        throw JsonParseError("JSON value is not an array");
    }
    return array_;
}

Json::Array& Json::array_items()
{
    if (type_ != Type::Array)
    {
        throw JsonParseError("JSON value is not an array");
    }
    return array_;
}

const Json::Object& Json::as_object() const
{
    if (type_ != Type::Object)
    {
        throw JsonParseError("JSON value is not an object");
    }
    return object_;
}

Json::Object& Json::object_items()
{
    if (type_ != Type::Object)
    {
        throw JsonParseError("JSON value is not an object");
    }
    return object_;
}

std::size_t Json::size() const
{
    switch (type_)
    {
    case Type::Array:
        return array_.size();
    case Type::Object:
        return object_.size();
    default:
        return 0;
    }
}

const Json* Json::find(std::string_view p_key) const
{
    if (type_ != Type::Object)
    {
        return nullptr;
    }
    for (const auto& member : object_)
    {
        if (member.first == p_key)
        {
            return &member.second;
        }
    }
    return nullptr;
}

Json& Json::operator[](const std::string& p_key)
{
    if (type_ != Type::Object)
    {
        throw JsonParseError("JSON value is not an object");
    }
    for (auto& member : object_)
    {
        if (member.first == p_key)
        {
            return member.second;
        }
    }
    object_.emplace_back(p_key, Json());
    return object_.back().second;
}

const Json& Json::operator[](std::size_t p_index) const
{
    if (type_ != Type::Array)
    {
        throw JsonParseError("JSON value is not an array");
    }
    return array_[p_index];
}

Json& Json::operator[](std::size_t p_index)
{
    if (type_ != Type::Array)
    {
        throw JsonParseError("JSON value is not an array");
    }
    return array_[p_index];
}

void Json::push_back(Json p_value)
{
    if (type_ != Type::Array)
    {
        throw JsonParseError("JSON value is not an array");
    }
    array_.push_back(std::move(p_value));
}

Json Json::parse(const std::string& p_text)
{
    Parser parser(p_text);
    return parser.parse();
}

Json Json::parse_file(const std::string& p_path)
{
    std::ifstream input(p_path, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open file: " + p_path);
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return parse(buffer.str());
}

std::string Json::dump(int p_indent) const
{
    std::string result;
    write_value(result, *this, p_indent, 0, true);
    return result;
}

std::string Json::compact() const
{
    std::string result;
    write_value(result, *this, 0, 0, false);
    return result;
}

std::string Json::escape_string(std::string_view p_text)
{
    std::string result;
    result.reserve(p_text.size());
    for (const char c : p_text)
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
                char buffer[8];
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", static_cast<unsigned char>(c));
                result += buffer;
            }
            else
            {
                result += c;
            }
            break;
        }
    }
    return result;
}

} // namespace freerouting::settings

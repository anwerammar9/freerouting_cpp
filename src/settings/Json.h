#pragma once

// Minimal, dependency-free JSON value type with a parser and a pretty writer. The project rule is
// "no JSON library" (01_MEMORY.md gotcha 8). It is deliberately close to the subset of Gson that
// the settings files use: objects, arrays, strings (with escapes), numbers, booleans and null.
//
// Object member order is preserved (a vector of key/value pairs, not a map) because we write and
// read freerouting.json in Java field order (spec T303: key order = field order).
//
// Java parity notes:
//   - Numbers keep their raw source text so an integer round-trips without becoming "1.0" and a
//     Gson-written double keeps its exact spelling.
//   - The pretty writer uses Gson's default style: two-space indent, one member/element per line,
//     ": " after a name, "[ ]" / "{ }" for the empty containers.

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace freerouting::settings {

/** Thrown by Json::parse when the input is not valid JSON (Java: JsonSyntaxException). */
class JsonParseError : public std::runtime_error
{
public:
    explicit JsonParseError(const std::string& p_message)
        : std::runtime_error(p_message)
    {
    }
};

class Json
{
public:
    enum class Type
    {
        Null,
        Boolean,
        Number,
        String,
        Array,
        Object,
    };

    using Array = std::vector<Json>;
    using Member = std::pair<std::string, Json>;
    using Object = std::vector<Member>;

    Json() = default;
    Json(std::nullptr_t) {} // NOLINT(google-explicit-constructor): mirrors Gson's JsonNull

    // NOLINTNEXTLINE(google-explicit-constructor)
    Json(bool p_value)
        : type_(Type::Boolean)
        , boolean_(p_value)
    {
    }
    // NOLINTNEXTLINE(google-explicit-constructor)
    Json(int p_value)
        : type_(Type::Number)
        , text_(std::to_string(p_value))
    {
    }
    // NOLINTNEXTLINE(google-explicit-constructor)
    Json(long long p_value)
        : type_(Type::Number)
        , text_(std::to_string(p_value))
    {
    }
    // NOLINTNEXTLINE(google-explicit-constructor)
    Json(double p_value);
    // NOLINTNEXTLINE(google-explicit-constructor)
    Json(float p_value);
    // NOLINTNEXTLINE(google-explicit-constructor)
    Json(const char* p_value)
        : type_(Type::String)
        , text_(p_value)
    {
    }
    // NOLINTNEXTLINE(google-explicit-constructor)
    Json(std::string p_value)
        : type_(Type::String)
        , text_(std::move(p_value))
    {
    }

    static Json array();
    static Json object();
    /** A number with explicitly spelled text (e.g. from Java Double.toString). */
    static Json number(std::string p_text);

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_boolean() const { return type_ == Type::Boolean; }
    bool is_number() const { return type_ == Type::Number; }
    bool is_string() const { return type_ == Type::String; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }

    bool as_bool() const;
    /** The raw number text exactly as written (or as constructed). */
    const std::string& number_text() const;
    double as_double() const;
    long long as_long() const;
    const std::string& as_string() const;

    const Array& as_array() const;
    Array& array_items();
    const Object& as_object() const;
    Object& object_items();

    std::size_t size() const;
    bool empty() const { return size() == 0; }

    /** Object lookup; nullptr when this is not an object or the key is absent. */
    const Json* find(std::string_view p_key) const;
    /** Object write (insert or replace, preserving first-insertion order). */
    Json& operator[](const std::string& p_key);
    /** Array element access (bounds-unchecked, like Java arrays). */
    const Json& operator[](std::size_t p_index) const;
    Json& operator[](std::size_t p_index);
    /** Array append. */
    void push_back(Json p_value);

    /** Parses p_text; throws JsonParseError on malformed input. */
    static Json parse(const std::string& p_text);
    /** Reads a whole file and parses it; throws std::runtime_error on I/O errors. */
    static Json parse_file(const std::string& p_path);

    /** Gson-style pretty output (two-space indent). */
    std::string dump(int p_indent = 2) const;
    /** Single-line output without insignificant whitespace. */
    std::string compact() const;

    static std::string escape_string(std::string_view p_text);

private:
    Type type_ = Type::Null;
    bool boolean_ = false;
    std::string text_;
    Array array_;
    Object object_;
};

} // namespace freerouting::settings

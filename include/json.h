// A small JSON reader. It covers what Showdown sends and what data/ contains;
// it is not a general-purpose library (no writing, no \u surrogate pairs).
#pragma once
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

class Json {
public:
    enum class Kind { Null, Bool, Number, String, Array, Object };

    static Json parse(std::string_view text);     // throws std::runtime_error on bad input
    static Json parseFile(const std::string& path);

    Kind kind() const { return kind_; }
    bool isNull() const { return kind_ == Kind::Null; }
    bool isArray() const { return kind_ == Kind::Array; }
    bool isObject() const { return kind_ == Kind::Object; }
    bool isString() const { return kind_ == Kind::String; }
    bool isNumber() const { return kind_ == Kind::Number; }

    // Every accessor takes a fallback, so missing fields never throw.
    bool asBool(bool fallback = false) const;
    double asNumber(double fallback = 0) const { return kind_ == Kind::Number ? number_ : fallback; }
    int asInt(int fallback = 0) const { return kind_ == Kind::Number ? static_cast<int>(number_) : fallback; }
    const std::string& asString() const;          // "" when not a string

    const Json& operator[](std::string_view key) const;   // Null when missing
    const Json& operator[](size_t index) const;           // Null when out of range
    bool has(std::string_view key) const { return !(*this)[key].isNull(); }
    size_t size() const { return isArray() ? array_.size() : object_.size(); }

    const std::vector<Json>& items() const { return array_; }
    const std::map<std::string, Json, std::less<>>& fields() const { return object_; }

private:
    friend class JsonParser;
    Kind kind_ = Kind::Null;
    bool bool_ = false;
    double number_ = 0;
    std::string string_;
    std::vector<Json> array_;
    std::map<std::string, Json, std::less<>> object_;
};

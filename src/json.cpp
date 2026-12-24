#include "json.h"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

static const Json kNull;
static const std::string kEmpty;

class JsonParser {
public:
    explicit JsonParser(std::string_view text) : text_(text) {}

    Json parseDocument() {
        Json value = parseValue();
        skipSpace();
        if (pos_ != text_.size()) fail("trailing characters");
        return value;
    }

private:
    [[noreturn]] void fail(const std::string& why) const {
        throw std::runtime_error("JSON: " + why + " at offset " + std::to_string(pos_));
    }
    void skipSpace() {
        while (pos_ < text_.size() && (text_[pos_] == ' ' || text_[pos_] == '\n' || text_[pos_] == '\r' || text_[pos_] == '\t')) pos_++;
    }
    char peek() {
        skipSpace();
        if (pos_ >= text_.size()) fail("unexpected end");
        return text_[pos_];
    }
    void expect(char c) {
        if (peek() != c) fail(std::string("expected '") + c + "'");
        pos_++;
    }
    bool consumeWord(std::string_view word) {
        if (text_.substr(pos_, word.size()) != word) return false;
        pos_ += word.size();
        return true;
    }

    Json parseValue() {
        if (++depth_ > 100) fail("nested too deeply");
        Json v;
        char c = peek();
        if (c == '{') {
            v.kind_ = Json::Kind::Object;
            pos_++;
            if (peek() == '}') { pos_++; depth_--; return v; }
            while (true) {
                if (peek() != '"') fail("expected a key");
                std::string key = parseString();
                expect(':');
                v.object_[std::move(key)] = parseValue();
                if (peek() == ',') { pos_++; continue; }
                expect('}');
                break;
            }
        } else if (c == '[') {
            v.kind_ = Json::Kind::Array;
            pos_++;
            if (peek() == ']') { pos_++; depth_--; return v; }
            while (true) {
                v.array_.push_back(parseValue());
                if (peek() == ',') { pos_++; continue; }
                expect(']');
                break;
            }
        } else if (c == '"') {
            v.kind_ = Json::Kind::String;
            v.string_ = parseString();
        } else if (consumeWord("true")) {
            v.kind_ = Json::Kind::Bool;
            v.bool_ = true;
        } else if (consumeWord("false")) {
            v.kind_ = Json::Kind::Bool;
        } else if (!consumeWord("null")) {
            size_t start = pos_;
            while (pos_ < text_.size() && std::string_view("+-.eE0123456789").find(text_[pos_]) != std::string_view::npos) pos_++;
            if (start == pos_) fail("unexpected character");
            v.kind_ = Json::Kind::Number;
            v.number_ = std::strtod(std::string(text_.substr(start, pos_ - start)).c_str(), nullptr);
        }
        depth_--;
        return v;
    }

    std::string parseString() {
        std::string out;
        pos_++;  // opening quote
        while (true) {
            if (pos_ >= text_.size()) fail("unterminated string");
            char c = text_[pos_++];
            if (c == '"') return out;
            if (c != '\\') { out += c; continue; }
            if (pos_ >= text_.size()) fail("unterminated escape");
            char e = text_[pos_++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    if (pos_ + 4 > text_.size()) fail("bad \\u escape");
                    unsigned code = std::strtoul(std::string(text_.substr(pos_, 4)).c_str(), nullptr, 16);
                    pos_ += 4;
                    if (code < 0x80) {
                        out += static_cast<char>(code);
                    } else if (code < 0x800) {
                        out += static_cast<char>(0xC0 | (code >> 6));
                        out += static_cast<char>(0x80 | (code & 0x3F));
                    } else {
                        out += static_cast<char>(0xE0 | (code >> 12));
                        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                        out += static_cast<char>(0x80 | (code & 0x3F));
                    }
                    break;
                }
                default: out += e;  // covers \" \\ \/
            }
        }
    }

    std::string_view text_;
    size_t pos_ = 0;
    int depth_ = 0;
};

Json Json::parse(std::string_view text) { return JsonParser(text).parseDocument(); }

Json Json::parseFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::stringstream buffer;
    buffer << in.rdbuf();
    return parse(buffer.str());
}

bool Json::asBool(bool fallback) const { return kind_ == Kind::Bool ? bool_ : fallback; }
const std::string& Json::asString() const { return kind_ == Kind::String ? string_ : kEmpty; }

const Json& Json::operator[](std::string_view key) const {
    auto it = object_.find(key);
    return it == object_.end() ? kNull : it->second;
}
const Json& Json::operator[](size_t index) const {
    return index < array_.size() ? array_[index] : kNull;
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: a small JSON reader for glTF. Bounded depth and size, no exceptions escape as anything
// but mgs::Error.
#pragma once
#include "gs_util.hpp"
#include <memory>

namespace mgs::json {

struct Value {
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    bool b = false;
    double n = 0;
    std::string s;
    // An array's items, or an object's values with their keys in `keys` (same order). Two plain vectors rather than
    // a vector of (key, Value) pairs: a pair of a type still being defined trips C++20 library completeness checks.
    std::vector<Value> a;
    std::vector<std::string> keys;

    bool is_obj() const { return kind == Object; }
    bool is_arr() const { return kind == Array; }
    bool is_num() const { return kind == Number; }
    bool is_str() const { return kind == String; }
    const Value* get(const std::string& key) const
    {
        if (kind != Object)
            return nullptr;
        for (size_t i = 0; i < keys.size() && i < a.size(); ++i)
            if (keys[i] == key)
                return &a[i];
        return nullptr;
    }
    const Value& operator[](const std::string& key) const
    {
        static const Value none;
        const Value* v = get(key);
        return v ? *v : none;
    }
    const Value& operator[](size_t i) const
    {
        static const Value none;
        return kind == Array && i < a.size() ? a[i] : none;
    }
    size_t size() const { return kind == Array || kind == Object ? a.size() : 0; }
    double num(double d = 0) const { return kind == Number ? n : d; }
    // an index or count: a whole number in range, else -1
    long long index() const
    {
        if (kind != Number || !(n >= 0) || n > 9.0e15 || std::floor(n) != n)
            return -1;
        return static_cast<long long>(n);
    }
    const std::string& str() const
    {
        static const std::string none;
        return kind == String ? s : none;
    }
    bool has(const std::string& key) const { return get(key) != nullptr; }
    // an array's items (an object's values are not items)
    const std::vector<Value>& items() const
    {
        static const std::vector<Value> none;
        return kind == Array ? a : none;
    }
};

class Parser {
public:
    Parser(const char* p, size_t n) : p_(p), e_(p + n) {}
    Value parse()
    {
        Value v = value(0);
        ws();
        if (p_ != e_)
            fail("the model's JSON has extra text after its end");
        return v;
    }

private:
    const char* p_;
    const char* e_;
    size_t values_ = 0;
    void ws()
    {
        while (p_ < e_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\r' || *p_ == '\n'))
            ++p_;
    }
    [[noreturn]] void bad() { fail("the model's JSON is not valid"); }
    Value value(int depth)
    {
        if (depth > 64)
            fail("the model's JSON is nested too deeply");
        if (++values_ > 4000000)
            fail("the model's JSON is too large");
        ws();
        if (p_ >= e_)
            bad();
        Value v;
        const char c = *p_;
        if (c == '{') {
            v.kind = Value::Object;
            ++p_;
            ws();
            if (p_ < e_ && *p_ == '}') {
                ++p_;
                return v;
            }
            for (;;) {
                ws();
                if (p_ >= e_ || *p_ != '"')
                    bad();
                std::string k = string();
                ws();
                if (p_ >= e_ || *p_ != ':')
                    bad();
                ++p_;
                Value item = value(depth + 1);
                v.keys.push_back(std::move(k));
                v.a.push_back(std::move(item));
                ws();
                if (p_ < e_ && *p_ == ',') {
                    ++p_;
                    continue;
                }
                if (p_ < e_ && *p_ == '}') {
                    ++p_;
                    return v;
                }
                bad();
            }
        }
        if (c == '[') {
            v.kind = Value::Array;
            ++p_;
            ws();
            if (p_ < e_ && *p_ == ']') {
                ++p_;
                return v;
            }
            for (;;) {
                v.a.push_back(value(depth + 1));
                ws();
                if (p_ < e_ && *p_ == ',') {
                    ++p_;
                    continue;
                }
                if (p_ < e_ && *p_ == ']') {
                    ++p_;
                    return v;
                }
                bad();
            }
        }
        if (c == '"') {
            v.kind = Value::String;
            v.s = string();
            return v;
        }
        if (literal("true")) {
            v.kind = Value::Bool, v.b = true;
            return v;
        }
        if (literal("false")) {
            v.kind = Value::Bool;
            return v;
        }
        if (literal("null"))
            return v;
        // a number
        const char* a = p_;
        if (p_ < e_ && (*p_ == '-' || *p_ == '+'))
            ++p_;
        while (p_ < e_ && ((*p_ >= '0' && *p_ <= '9') || *p_ == '.' || *p_ == 'e' || *p_ == 'E' || *p_ == '-' || *p_ == '+'))
            ++p_;
        if (p_ == a || p_ - a > 64)
            bad();
        const std::string t(a, p_);
        char* end = nullptr;
        v.n = strtod(t.c_str(), &end);
        if (!end || *end || !std::isfinite(v.n))
            bad();
        v.kind = Value::Number;
        return v;
    }
    bool literal(const char* w)
    {
        const size_t n = strlen(w);
        if (size_t(e_ - p_) >= n && !memcmp(p_, w, n)) {
            p_ += n;
            return true;
        }
        return false;
    }
    static void utf8(std::string& out, uint32_t c)
    {
        if (c < 0x80)
            out += char(c);
        else if (c < 0x800)
            out += char(0xC0 | (c >> 6)), out += char(0x80 | (c & 63));
        else if (c < 0x10000)
            out += char(0xE0 | (c >> 12)), out += char(0x80 | ((c >> 6) & 63)), out += char(0x80 | (c & 63));
        else
            out += char(0xF0 | (c >> 18)), out += char(0x80 | ((c >> 12) & 63)), out += char(0x80 | ((c >> 6) & 63)), out += char(0x80 | (c & 63));
    }
    uint32_t hex4()
    {
        if (e_ - p_ < 4)
            bad();
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = *p_++;
            v = v << 4 | uint32_t(c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : (bad(), 0));
        }
        return v;
    }
    std::string string()
    {
        ++p_;  // the opening quote
        std::string out;
        while (p_ < e_ && *p_ != '"') {
            const char c = *p_++;
            if (static_cast<unsigned char>(c) < 0x20)
                bad();
            if (c != '\\') {
                out += c;
                continue;
            }
            if (p_ >= e_)
                bad();
            const char x = *p_++;
            switch (x) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                uint32_t u = hex4();
                if (u >= 0xD800 && u < 0xDC00 && e_ - p_ >= 6 && p_[0] == '\\' && p_[1] == 'u') {
                    p_ += 2;
                    const uint32_t lo = hex4();
                    if (lo >= 0xDC00 && lo < 0xE000)
                        u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                    else
                        u = 0xFFFD;
                } else if (u >= 0xD800 && u < 0xE000)
                    u = 0xFFFD;
                utf8(out, u);
                break;
            }
            default: bad();
            }
            if (out.size() > (16u << 20))
                fail("a text in the model's JSON is too long");
        }
        if (p_ >= e_)
            bad();
        ++p_;
        return out;
    }
};

inline Value parse(const char* p, size_t n) { return Parser(p, n).parse(); }
inline Value parse(const std::string& s) { return parse(s.data(), s.size()); }

}  // namespace mgs::json

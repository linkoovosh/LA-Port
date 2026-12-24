// editor_link.hpp - LinkoArts' fork of Modmee (GPL-3.0-or-later, like Modmee itself): the part of the editor's outside
// entry (editapi.inc) that needs no game: the JSON of its commands, the queue with its tickets, the rules a visit is
// opened with, and small sums. tests/editor_link.cpp runs it on its own.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace modmee::link {

// ---- JSON, as much as the commands need ----
struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool flag = false;
    double number = 0;
    std::string text;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> fields;

    const Json* get(const char* key) const {
        for (const auto& [k, v] : fields)
            if (k == key) return &v;
        return nullptr;
    }
    std::string str(const char* key, const std::string& or_ = {}) const {
        const Json* v = get(key);
        return v && v->type == Type::String ? v->text : or_;
    }
    double num(const char* key, double or_ = 0) const {
        const Json* v = get(key);
        return v && v->type == Type::Number ? v->number : or_;
    }
    bool yes(const char* key, bool or_ = false) const {
        const Json* v = get(key);
        return v && v->type == Type::Bool ? v->flag : or_;
    }
    std::vector<std::string> list(const char* key) const {
        std::vector<std::string> out;
        if (const Json* v = get(key); v && v->type == Type::Array)
            for (const auto& i : v->items)
                if (i.type == Type::String) out.push_back(i.text);
        return out;
    }
};

class Reader {
    const char* p;
    const char* end;
    static constexpr int MOST_DEPTH = 16;
    void space() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
    }
    bool word(const char* w) {
        const size_t n = strlen(w);
        if (static_cast<size_t>(end - p) < n || memcmp(p, w, n)) return false;
        p += n;
        return true;
    }
    static void utf8(std::string& o, uint32_t c) {
        if (c < 0x80) o += static_cast<char>(c);
        else if (c < 0x800) o += static_cast<char>(0xC0 | c >> 6), o += static_cast<char>(0x80 | (c & 63));
        else if (c < 0x10000)
            o += static_cast<char>(0xE0 | c >> 12), o += static_cast<char>(0x80 | (c >> 6 & 63)), o += static_cast<char>(0x80 | (c & 63));
        else
            o += static_cast<char>(0xF0 | c >> 18), o += static_cast<char>(0x80 | (c >> 12 & 63)),
                o += static_cast<char>(0x80 | (c >> 6 & 63)), o += static_cast<char>(0x80 | (c & 63));
    }
    bool hex4(uint32_t& c) {
        if (end - p < 4) return false;
        c = 0;
        for (int i = 0; i < 4; ++i, ++p) {
            const char h = *p;
            const int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
            if (d < 0) return false;
            c = c << 4 | static_cast<uint32_t>(d);
        }
        return true;
    }
    bool quoted(std::string& o) {
        if (p >= end || *p != '"') return false;
        ++p;
        while (p < end) {
            const unsigned char c = static_cast<unsigned char>(*p++);
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c != '\\') { o += static_cast<char>(c); continue; }
            if (p >= end) return false;
            switch (*p++) {
            case '"': o += '"'; break;
            case '\\': o += '\\'; break;
            case '/': o += '/'; break;
            case 'b': o += '\b'; break;
            case 'f': o += '\f'; break;
            case 'n': o += '\n'; break;
            case 'r': o += '\r'; break;
            case 't': o += '\t'; break;
            case 'u': {
                uint32_t u = 0;
                if (!hex4(u)) return false;
                if (u >= 0xD800 && u < 0xDC00) {
                    uint32_t lo = 0;
                    if (!word("\\u") || !hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
                    u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                } else if (u >= 0xDC00 && u < 0xE000)
                    return false;
                utf8(o, u);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool value(Json& v, int depth) {
        if (depth > MOST_DEPTH) return false;
        space();
        if (p >= end) return false;
        if (*p == '{') {
            v.type = Json::Type::Object;
            ++p;
            space();
            if (p < end && *p == '}') { ++p; return true; }
            for (;;) {
                space();
                std::string key;
                if (!quoted(key)) return false;
                space();
                if (p >= end || *p++ != ':') return false;
                Json item;
                if (!value(item, depth + 1)) return false;
                v.fields.emplace_back(std::move(key), std::move(item));
                space();
                if (p >= end) return false;
                const char c = *p++;
                if (c == '}') return true;
                if (c != ',') return false;
            }
        }
        if (*p == '[') {
            v.type = Json::Type::Array;
            ++p;
            space();
            if (p < end && *p == ']') { ++p; return true; }
            for (;;) {
                Json item;
                if (!value(item, depth + 1)) return false;
                v.items.push_back(std::move(item));
                space();
                if (p >= end) return false;
                const char c = *p++;
                if (c == ']') return true;
                if (c != ',') return false;
            }
        }
        if (*p == '"') {
            v.type = Json::Type::String;
            return quoted(v.text);
        }
        if (word("true")) { v.type = Json::Type::Bool, v.flag = true; return true; }
        if (word("false")) { v.type = Json::Type::Bool; return true; }
        if (word("null")) return true;
        std::string n;
        while (p < end && n.size() < 40 && ((*p >= '0' && *p <= '9') || *p == '-' || *p == '+' || *p == '.' || *p == 'e' || *p == 'E')) n += *p++;
        if (n.empty()) return false;
        char* stop = nullptr;
        v.type = Json::Type::Number;
        v.number = std::strtod(n.c_str(), &stop);
        return stop && !*stop && std::isfinite(v.number);
    }

public:
    Reader(const char* text, size_t len) : p(text), end(text + len) {}
    bool read(Json& v) {
        if (!value(v, 0)) return false;
        space();
        return p == end;
    }
};

inline std::string quote(const std::string& s) {
    std::string o = "\"";
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c == '"' || c == '\\') o += '\\', o += ch;
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else if (c < 0x20) {
            char b[8];
            snprintf(b, sizeof b, "\\u%04x", c);
            o += b;
        } else
            o += ch;
    }
    return o += '"';
}

// An object written field by field.
class Object {
    std::string s = "{";
    Object& key(const char* k) {
        if (s.size() > 1) s += ',';
        s += quote(k) + ":";
        return *this;
    }

public:
    Object& raw(const char* k, const std::string& json) { key(k).s += json; return *this; }
    Object& str(const char* k, const std::string& v) { key(k).s += quote(v); return *this; }
    Object& yes(const char* k, bool v) { key(k).s += v ? "true" : "false"; return *this; }
    Object& num(const char* k, long long v) { key(k).s += std::to_string(v); return *this; }
    Object& real(const char* k, double v) {
        char b[40];
        snprintf(b, sizeof b, "%.4f", std::isfinite(v) ? v : 0.0);
        std::string t = b;
        while (t.back() == '0') t.pop_back();
        if (t.back() == '.') t.pop_back();
        key(k).s += t == "-0" ? "0" : t;
        return *this;
    }
    std::string done() const { return s + "}"; }
};
inline std::string array(const std::vector<std::string>& json) {
    std::string s = "[";
    for (size_t i = 0; i < json.size(); ++i) s += (i ? "," : "") + json[i];
    return s + "]";
}
inline std::string fail(const char* code) { return Object().yes("ok", false).str("err", code).done(); }
inline std::string fine() { return "{\"ok\":true}"; }

// ---- the queue: any thread asks, the editor's own tick carries out ----
struct Request {
    int32_t ticket = 0;
    Json json;
    std::string op;
};
class Desk {
    mutable std::mutex mx;
    std::deque<Request> queue;
    struct Answer {
        std::string text;
        double at = 0;
    };
    std::map<int32_t, Answer> answers;
    int32_t next = 1;
    std::set<int32_t> working;  // a long one (a look going on) and what is asked meanwhile
    double now = 0;

    // Only the last of these counts: an older one still waiting is answered at once and never carried out.
    static bool replaces(const Request& fresh, const Request& old) {
        const bool hover = fresh.op == "try" || fresh.op == "untry" || fresh.op == "keep";
        if (hover && (old.op == "try" || old.op == "untry")) return true;
        if (fresh.op == "set" && old.op == "set" && !old.json.yes("end", true) && !fresh.json.get("list") && !old.json.get("list"))
            return fresh.json.str("id") == old.json.str("id");
        if (fresh.op == "colour" && old.op == "colour" && !old.json.yes("end", true))
            return fresh.json.str("for") == old.json.str("for");
        return false;
    }

public:
    static constexpr size_t MOST_TEXT = 512 * 1024, MOST_WAITING = 256;
    static constexpr double KEEP = 60.0;

    int32_t push(const char* text, uint32_t len) {
        if (!text || !len || len > MOST_TEXT) return -1;
        Request r;
        if (!Reader(text, len).read(r.json) || r.json.type != Json::Type::Object) return -1;
        r.op = r.json.str("op");
        if (r.op.empty()) return -1;
        std::lock_guard<std::mutex> lock(mx);
        if (queue.size() >= MOST_WAITING) return -3;
        while (!queue.empty() && replaces(r, queue.back())) {
            answers[queue.back().ticket] = {"{\"ok\":true,\"skipped\":true}", now};
            queue.pop_back();
        }
        if (next <= 0) next = 1;
        r.ticket = next++;
        queue.push_back(std::move(r));
        return queue.back().ticket;
    }
    bool take(Request& r, double at) {
        std::lock_guard<std::mutex> lock(mx);
        now = at;
        for (auto it = answers.begin(); it != answers.end();)
            it = at - it->second.at > KEEP || at < it->second.at ? answers.erase(it) : std::next(it);
        if (queue.empty()) return false;
        r = std::move(queue.front());
        queue.pop_front();
        working.insert(r.ticket);
        return true;
    }
    void finish(int32_t ticket, std::string text) {
        std::lock_guard<std::mutex> lock(mx);
        answers[ticket] = {std::move(text), now};
        working.erase(ticket);
    }
    // 0 not yet, 1 done, -1 no such ticket, -2 `cap` too small (*len the size needed; the answer stays).
    int32_t poll(int32_t ticket, char* out, uint32_t cap, uint32_t* len) {
        std::lock_guard<std::mutex> lock(mx);
        const auto it = answers.find(ticket);
        if (it == answers.end()) {
            if (working.count(ticket)) return 0;
            for (const auto& q : queue)
                if (q.ticket == ticket) return 0;
            return -1;
        }
        const auto& text = it->second.text;
        if (len) *len = static_cast<uint32_t>(text.size());
        if (!len) return 1;
        if (!out || cap < text.size()) return -2;
        memcpy(out, text.data(), text.size());
        answers.erase(it);
        return 1;
    }
    void clear(const char* code) {
        std::lock_guard<std::mutex> lock(mx);
        for (const auto& q : queue) answers[q.ticket] = {fail(code), now};
        queue.clear();
        for (const int32_t t : working) answers[t] = {fail(code), now};
        working.clear();
    }
};

// ---- what the one who opens the editor allows ----
struct Rules {
    bool net = false;  // on a server: only what other players see
    bool own = true;   // the plain hero may be put back
    bool service = true;  // a service's uniform may be put on (its people and the staff)
    std::vector<std::string> pages, kinds, people;

    static Rules from(const Json* j) {
        Rules r;
        if (!j || j->type != Json::Type::Object) return r;
        r.net = j->yes("net");
        r.own = j->yes("own", true);
        r.service = j->yes("service", !r.net);
        r.pages = j->list("pages"), r.kinds = j->list("kinds"), r.people = j->list("people");
        return r;
    }
    static bool in(const std::vector<std::string>& list, const std::string& id) {
        return list.empty() || std::find(list.begin(), list.end(), id) != list.end();
    }
    bool page(const std::string& id) const { return in(pages, id); }
    bool kind(const std::string& id) const { return in(kinds, id); }
    bool person(const std::string& id) const { return in(people, id); }
};

// "Hair colour" -> "hair_colour"
inline std::string slug(const char* words) {
    std::string o;
    for (; *words; ++words)
        o += *words == ' ' ? '_' : *words >= 'A' && *words <= 'Z' ? static_cast<char>(*words + 32) : *words;
    return o;
}
inline std::string id_hex(const char* prefix, uint32_t h) {
    char b[24];
    snprintf(b, sizeof b, "%s%08x", prefix, h);
    return b;
}
// "p:7c8f0011" with prefix "p:" -> true, the number
inline bool hex_of(const std::string& id, const char* prefix, uint32_t& h) {
    const size_t n = strlen(prefix);
    if (id.size() != n + 8 || id.compare(0, n, prefix)) return false;
    char* stop = nullptr;
    h = static_cast<uint32_t>(std::strtoul(id.c_str() + n, &stop, 16));
    return stop && !*stop;
}

// The part of the picture the window leaves free (left, top, right, bottom as shares of it): how far the character
// stands from the picture's middle, in the unit of the editor camera (half heights of the picture; right is +).
inline float free_ratio(const float* clear, float aspect) {
    for (int i = 0; i < 4; ++i)
        if (!std::isfinite(clear[i])) return 0;
    const float l = std::clamp(clear[0], 0.f, 1.f), r = std::clamp(clear[2], 0.f, 1.f);
    if (r - l < 0.1f || !(aspect > 0.2f && aspect < 8.f)) return 0;
    return (l + r - 1.f) * aspect;
}

// The editor's camera, as it is asked for: it looks at `target` from `dist` metres away, `head` and `pitch` are where it
// stands (radians), `side` how far it stepped aside (shares of the distance), `fov` how high it sees (degrees).
struct View {
    float target[3] = {}, head = 0, pitch = 0, dist = 1, side = 0, fov = 32;
};
// Where a point of the world is on the picture, as shares of its width and height; false: behind the camera or off it.
inline bool on_picture(const View& v, float aspect, const float* at, double& x, double& y) {
    const double ch = std::cos(v.head), sh = std::sin(v.head), cp = std::cos(v.pitch), sp = std::sin(v.pitch);
    const double f[3] = {-cp * ch, -cp * sh, -sp};
    const double rl = std::sqrt(f[0] * f[0] + f[1] * f[1]);
    if (!(rl > 1e-4) || !(aspect > 0.2f && aspect < 8.f) || !(v.fov > 1 && v.fov < 170)) return false;
    const double r[3] = {f[1] / rl, -f[0] / rl, 0};
    const double u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    double d[3];
    for (int i = 0; i < 3; ++i) d[i] = at[i] - (v.target[i] - f[i] * v.dist + r[i] * v.side * v.dist);
    const auto dot = [&](const double* a) { return d[0] * a[0] + d[1] * a[1] + d[2] * a[2]; };
    const double z = dot(f), t = std::tan(v.fov * 0.5 * 0.017453292519943295);
    if (!(z > 0.05)) return false;
    x = 0.5 + 0.5 * dot(r) / (z * t * aspect);
    y = 0.5 - 0.5 * dot(u) / (z * t);
    return x >= 0 && x <= 1 && y >= 0 && y <= 1;
}

// A slider's place on its way: v between lo and hi as 0..1.
inline float share(double v, double lo, double hi) {
    return hi > lo && std::isfinite(v) ? static_cast<float>(std::clamp((v - lo) / (hi - lo), 0.0, 1.0)) : 0.f;
}

// The window went away without a word (its program fell, its menu was closed): no call for `most` seconds.
struct Lease {
    double at = -1;
    void renew(double now) { at = now; }
    bool lost(double now, double most) const { return at >= 0 && now - at > most; }
};

}  // namespace modmee::link

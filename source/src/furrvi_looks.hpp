// Saved looks of FurrVI Studio, read for F5 (furrvi_studio.inc shows them).
//
// The launcher writes %APPDATA%\com.furrvi.launcher\studio\looks\looks.txt for FurrVI's own F4 menu: UTF-8, tab separated,
// one fact per line, first line "furrvi-looks<TAB>1". The format was learned from the menu's public reader; this code is
// Modmee's own (NOTICE-furrvi-viceped.md). Only reading: Modmee never writes into FurrVI's folders.
//
// Pure code, no Windows and no game: tests/furrvi_looks.cpp runs it on made-up files, damaged and hostile ones included.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace furrvi {
inline constexpr size_t kMaxBytes = size_t(1) << 20;  // the F4 menu reads no more either
inline constexpr size_t kMaxLooks = 500, kMaxPieces = 96, kMaxNotes = 64;
inline constexpr uint32_t kJason = 0xAE2449EFu, kLucia = 0xE472B687u;  // joaat of player_story000_01 / _00

struct Piece {
    uint32_t item = 0, variant = 0;
    bool operator==(const Piece&) const = default;
};
struct Look {
    std::string id, name, whoName, body;  // body: the .character file this look belongs to
    uint32_t who = 0, base = 0;
    std::vector<uint32_t> keep, off;
    std::vector<Piece> on, whole;
    std::vector<std::vector<uint32_t>> own;  // hair and beard the player did not choose in the Studio
    std::map<uint32_t, std::string> called;
    std::map<uint32_t, uint32_t> kits;  // piece -> joaat of the character whose files define it
    std::vector<std::string> needs, cannot, lacks;
    bool printed = false;
};
enum class Read { Ok, NotLooks, Newer, TooBig };
struct File {
    Read state = Read::NotLooks;
    std::vector<Look> looks;
    int skipped = 0;    // looks with an unreadable line, or cut off
    bool more = false;  // over kMaxLooks: the rest is not listed
};

// Text from another program's file, for one line of F5: no control characters, no writing-direction tricks, none of the
// separators F5's own rows use, valid UTF-8 and never endless.
inline std::string shown(std::string_view s, size_t most = 80) {
    std::string o;
    size_t n = 0;
    bool space = false;
    for (size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        uint32_t cp = c;
        size_t len = 1;
        if (c >= 0x80) {
            len = c >= 0xF0 && c < 0xF5 ? 4 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xC2 && c < 0xE0 ? 2 : 0;
            bool good = len && i + len <= s.size();
            if (good) {
                cp = c & (0xFFu >> (len + 1));
                for (size_t k = 1; k < len; ++k) {
                    const auto d = static_cast<unsigned char>(s[i + k]);
                    good = good && (d & 0xC0) == 0x80;
                    cp = cp << 6 | (d & 0x3F);
                }
                good = good && cp <= 0x10FFFF && !(cp >= 0xD800 && cp < 0xE000) && !(len == 3 && cp < 0x800) && !(len == 4 && cp < 0x10000);
            }
            if (!good) {
                cp = '?';
                len = 1;
            }
        }
        const std::string_view raw = s.substr(i, len);
        i += len;
        const bool hidden = cp < 0x20 || (cp >= 0x7F && cp < 0xA0) || cp == 0xAD || cp == 0x61C || (cp >= 0x200B && cp <= 0x200F) ||
                            (cp >= 0x2028 && cp <= 0x202E) || (cp >= 0x2060 && cp <= 0x206F) || cp == 0xFEFF || (cp >= 0xFFF0 && cp <= 0xFFFB) ||
                            (cp >= 0xE0000 && cp <= 0xE0FFF);
        if (hidden || cp == ' ' || cp == 0xA0 || cp == '|') {
            space = space || !hidden || cp == '\t';
            continue;
        }
        if (n >= most) {
            o += "...";
            break;
        }
        if (space && !o.empty()) o += ' ';
        space = false;
        if (cp == '?' && c >= 0x80) o += '?';
        else o.append(raw);
        ++n;
    }
    return o;
}
inline std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\r' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}
inline bool hex(std::string_view s, uint32_t& to) {
    s = trim(s);
    if (s.empty() || s.size() > 8) return false;
    uint32_t v = 0;
    for (char c : s) {
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        v = v << 4 | static_cast<uint32_t>(d);
    }
    to = v;
    return true;
}
// a comma list, each entry given to `one`; false: an entry is unreadable, or there are too many
template <class F>
inline bool list(std::string_view s, F one) {
    size_t n = 0;
    while (true) {
        const size_t cut = s.find(',');
        const auto x = trim(s.substr(0, cut));
        if (!x.empty() && (++n > kMaxPieces || !one(x))) return false;
        if (cut == s.npos) return true;
        s.remove_prefix(cut + 1);
    }
}
inline bool items(std::string_view s, std::vector<uint32_t>& to) {
    std::vector<uint32_t> v;
    const bool good = list(s, [&](std::string_view x) {
        uint32_t h = 0;
        if (!hex(x, h) || !h) return false;
        v.push_back(h);
        return true;
    });
    if (good) to = std::move(v);
    return good;
}
inline bool pieces(std::string_view s, std::vector<Piece>& to) {
    std::vector<Piece> v;
    const bool good = list(s, [&](std::string_view x) {
        const size_t cut = x.find(':');
        Piece p;
        if (cut == x.npos || !hex(x.substr(0, cut), p.item) || !hex(x.substr(cut + 1), p.variant) || !p.item) return false;
        v.push_back(p);
        return true;
    });
    if (good) to = std::move(v);
    return good;
}
// A .character file's plain name: never a path, a device or a stream of another file.
inline bool character_file(std::string_view s) {
    static constexpr std::string_view tail = ".character";
    if (s.size() <= tail.size() || s.size() > 180 || s.front() == ' ') return false;
    for (size_t i = 0; i < tail.size(); ++i) {
        const char c = s[s.size() - tail.size() + i];
        if ((c >= 'A' && c <= 'Z' ? c + 32 : c) != tail[i]) return false;
    }
    return std::none_of(s.begin(), s.end(), [](char c) {
        return static_cast<unsigned char>(c) < 0x20 || c == 0x7F || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' ||
               c == '|';
    });
}
inline File parse(std::string_view text) {
    File f;
    if (text.size() > kMaxBytes) {
        f.state = Read::TooBig;
        return f;
    }
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    auto line = [&](std::string_view& to) {
        if (text.empty()) return false;
        const size_t cut = text.find('\n');
        to = text.substr(0, cut);
        if (!to.empty() && to.back() == '\r') to.remove_suffix(1);
        text.remove_prefix(cut == text.npos ? text.size() : cut + 1);
        return true;
    };
    auto field = [](std::string_view& l) {
        const size_t cut = l.find('\t');
        const auto x = l.substr(0, cut);
        l.remove_prefix(cut == l.npos ? l.size() : cut + 1);
        return x;
    };
    std::string_view l;
    if (!line(l) || field(l) != "furrvi-looks") return f;
    const auto number = trim(field(l));
    if (number.empty() || number.size() > 9 || !std::all_of(number.begin(), number.end(), [](char c) { return c >= '0' && c <= '9'; })) return f;
    int version = 0;
    for (char c : number) version = version * 10 + (c - '0');
    if (version != 1) {
        f.state = version > 1 ? Read::Newer : Read::NotLooks;
        return f;
    }
    f.state = Read::Ok;
    Look now;
    bool open = false, good = false;
    while (line(l)) {
        const auto key = field(l);
        const auto a = trim(field(l)), b = trim(field(l));
        if (key == "look") {
            f.skipped += open;  // the one before had no end
            now = {};
            now.id = shown(a);
            open = true;
            good = !a.empty();
            continue;
        }
        if (!open) continue;
        if (key == "end") {
            open = false;
            if (!good || now.name.empty()) ++f.skipped;
            else if (f.looks.size() < kMaxLooks) f.looks.push_back(std::move(now));
            else f.more = true;
            now = {};
            continue;
        }
        const auto note = [&](std::vector<std::string>& to, std::string_view s) {
            if (auto t = shown(s, 160); !t.empty() && to.size() < kMaxNotes) to.push_back(std::move(t));
        };
        uint32_t x = 0, y = 0;
        if (key == "name") now.name = shown(a);
        else if (key == "who") {
            now.whoName = shown(b, 40);
            good = hex(a, now.who) && good;
        }
        else if (key == "custombody") {
            if (character_file(a) && b.empty() && now.body.empty()) now.body = shown(a, 180);
            else good = false;
        }
        else if (key == "base") good = hex(a, now.base) && good;
        else if (key == "keep") good = items(a, now.keep) && good;
        else if (key == "off") good = items(a, now.off) && good;
        else if (key == "on") good = pieces(a, now.on) && good;
        else if (key == "whole") good = pieces(a, now.whole) && good;
        else if (key == "own") {
            std::vector<uint32_t> v;
            good = items(a, v) && good;
            if (!v.empty() && now.own.size() < kMaxNotes) now.own.push_back(std::move(v));
        }
        else if (key == "printed") now.printed = a == "1";
        else if (key == "needs") note(now.needs, b);
        else if (key == "lacks") note(now.lacks, a);
        else if (key == "cannot") note(now.cannot, a);
        else if (key == "kit") {
            if (hex(a, x) && hex(b, y) && x && y && now.kits.size() < 4 * kMaxPieces) now.kits[x] = y;
        }
        else if (key == "called") {
            if (auto t = shown(b); hex(a, x) && x && !t.empty() && now.called.size() < 4 * kMaxPieces) now.called[x] = std::move(t);
        }
    }
    f.skipped += open;
    return f;
}

// The pieces a look is made of. `complete`: the launcher wrote everything that is on, so what is not in the list is off.
struct Wanted {
    std::vector<Piece> pieces;
    bool complete = false;
};
inline bool has(const std::vector<Piece>& v, uint32_t item) {
    return std::any_of(v.begin(), v.end(), [&](const Piece& p) { return p.item == item; });
}
inline bool has(const std::vector<uint32_t>& v, uint32_t item) { return std::find(v.begin(), v.end(), item) != v.end(); }
inline Wanted wanted(const Look& l, uint32_t plainVariant) {
    Wanted w;
    const auto add = [&](Piece p) {
        if (!has(w.pieces, p.item)) w.pieces.push_back(p);
    };
    w.complete = !l.whole.empty() && std::all_of(l.keep.begin(), l.keep.end(), [&](uint32_t k) { return has(l.whole, k); });
    if (w.complete) {
        for (const Piece& p : l.whole)
            if (!has(l.off, p.item) && !has(l.on, p.item)) add(p);
    } else {
        for (uint32_t k : l.keep)
            if (!has(l.off, k) && !has(l.on, k)) add({k, plainVariant});
    }
    for (const Piece& p : l.on) add(p);
    return w;
}
inline std::string call(const Look& l, uint32_t item) {
    if (const auto it = l.called.find(item); it != l.called.end()) return it->second;
    char b[24];
    snprintf(b, sizeof b, "Piece %08x", item);
    return b;
}
inline bool not_chosen(const Look& l, uint32_t item) {
    return std::any_of(l.own.begin(), l.own.end(), [&](const auto& g) { return has(g, item); });
}
// First fields of the menu's list of installed Workshop garments (name|character|look,look per line).
inline std::vector<std::string> garments(std::string_view text) {
    std::vector<std::string> v;
    if (text.size() > kMaxBytes) return v;
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    while (!text.empty() && v.size() < 1000) {
        const size_t cut = text.find('\n');
        auto l = text.substr(0, cut);
        text.remove_prefix(cut == text.npos ? text.size() : cut + 1);
        if (auto t = shown(l.substr(0, l.find('|'))); !t.empty()) v.push_back(std::move(t));
    }
    return v;
}
// A full path on one of the PC's own drives. A network path could hold up the game, a device is not a file.
inline bool local_path(std::string_view s) {
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    if (s.size() < 4 || s.size() > 1000 || !letter(s[0]) || s[1] != ':' || (s[2] != '\\' && s[2] != '/')) return false;
    for (char c : s.substr(2))
        if (static_cast<unsigned char>(c) < 0x20 || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return false;
    return true;
}
// One key of an ini text: "key=value", the last one counts; ';' and '#' start a comment line.
inline std::string ini(std::string_view text, std::string_view key) {
    std::string out;
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    while (!text.empty()) {
        const size_t cut = text.find('\n');
        const auto l = trim(text.substr(0, cut));
        text.remove_prefix(cut == text.npos ? text.size() : cut + 1);
        const size_t eq = l.find('=');
        if (l.empty() || l[0] == ';' || l[0] == '#' || eq == l.npos || trim(l.substr(0, eq)) != key) continue;
        out = trim(l.substr(eq + 1));
    }
    return out;
}
}  // namespace furrvi

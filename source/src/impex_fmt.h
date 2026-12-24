// impex_fmt.h - Modmee's shareable character file (owner 12-11: "import and export of custom NPCs / Modmee characters").
// Standard C++ only, nothing of the game: tools/impex_test.cpp builds and runs it on its own (the round trip, bad and
// foreign files). impex.inc is the game's side (the folder, the editor's rows, saved characters, people of the world).
//
//   modmee character 1          <- the first line: the format and its version (a newer one is refused, said so)
//   kind saved|person           <- a saved character of Lucia's or Jason's, or an edited person of the world
//   who lucia|jason             (saved) whose saved character it was
//   sex female|male             (shown on the card; the body rules of the editor decide when it goes on)
//   name <text>                 (shown on the card)
//   model <16 hex>              the game model: the person of the world (person), the look it sits on (saved; 0 own look)
//   ---
//   <the lines of the saved character's file or of the person's saved change, as the editor writes them>
//   pname <piece> <name>        the pieces' names (a piece this game does not have is named in the log when skipped)
//   rec ...                     (person) the record of the person whose look they wear (rec person / item / dof / sure);
//                               (saved) the record of a copied face's person (rec person / item) - checked again on import
#pragma once
#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ix {
constexpr int VERSION = 1;
constexpr size_t MAX_BYTES = 512 * 1024;  // a character file is a few KB; anything bigger is not one
constexpr size_t MAX_LINE = 1100;
// A full baseline stores 128 hash/variant pairs. The prefix, CRLF and terminator also need room.
constexpr size_t MAX_WEAR_LINE = 128 * 18 + 16;
inline bool wear_record(std::string_view row)
{
    if (!row.empty() && row.front() == 'x') row.remove_prefix(1);
    return row.rfind("wearbase ", 0) == 0 || row.rfind("wearwas ", 0) == 0 || row.rfind("wear ", 0) == 0;
}
constexpr size_t MAX_LINES = 6000;

struct Head {
    int version = 0;
    std::string kind, who, sex, name;
    unsigned long long model = 0;
};
struct File {
    Head h;
    std::vector<std::string> body;          // checked lines, in order (no names, no comments)
    std::vector<std::string> rec;           // (person) the look's record, checked lines
    std::map<uint32_t, std::string> names;  // pname lines
    std::vector<std::string> skipped;       // pieces this game does not have: "Name (1a2b3c4d)" or "1a2b3c4d"
    // Retain unavailable wardrobe history for a future export, never as live clothing.
    std::map<std::string, std::string> history;
    int dropped = 0;                        // lines not read (unknown, malformed or not allowed for the kind)
    std::string why;                        // parse() false: why, in plain words
};

inline std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
        ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
        --b;
    return s.substr(a, b - a);
}
// shown text: printable ASCII only, at most max characters
inline std::string clean_text(const std::string& s, size_t max)
{
    std::string o;
    for (unsigned char c : s)
        if (c >= 32 && c < 127 && o.size() < max)
            o += static_cast<char>(c);
    return trim(o);
}
inline std::string display_name(std::string_view text, size_t limit=80);
// Preserve UTF-8 names while excluding path separators and device aliases.
inline std::string clean_name(const std::string& s)
{
    std::string o;
    for (unsigned char c : display_name(s,60)) {
        o += c>=128 || std::isalnum(c) || c == ' ' || c == '-' || c == '_' || c == '(' || c == ')' || c == '.' ? static_cast<char>(c) : '_';
    }
    while (!o.empty() && (o.front() == '.' || o.front() == ' '))
        o.erase(o.begin());
    while (!o.empty() && (o.back() == '.' || o.back() == ' '))
        o.pop_back();
    static const char* const dev[] = {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    std::string up;
    for (char c : o)
        up += static_cast<char>(c>='a' && c<='z' ? c-'a'+'A' : c);
    const auto stem=trim(up.substr(0,up.find('.')));
    if ((stem.rfind("COM",0)==0 || stem.rfind("LPT",0)==0) &&
        (stem.substr(3)=="\xC2\xB9" || stem.substr(3)=="\xC2\xB2" || stem.substr(3)=="\xC2\xB3"))
        return "_"+o;
    for (const char* d : dev)
        if (trim(up.substr(0, up.find('.'))) == d)
            o = "_" + o;
    return o.empty() ? std::string("character") : o;
}
// Character names are UTF-8 metadata. Keep the format's keys, model names,
// item lines and comments outside this path. Never split a multibyte character.
inline std::string display_name(std::string_view text, size_t limit)
{
    std::string out;
    for (size_t i=0;i<text.size();) {
        const size_t start=i;
        const unsigned char b=text[i++];
        if (b<128) {
            if (b>=32 && b!=127) {
                if (out.size()>=limit) break;
                out.push_back(static_cast<char>(b));
            }
            continue;
        }
        if (b<0xc2 || b>0xf4) continue;
        const int count=b<0xe0 ? 1 : b<0xf0 ? 2 : 3;
        uint32_t cp=b & (0x3f >> count);
        int n=0;
        while (n<count && i<text.size() && (text[i]&0xc0)==0x80) {
            cp=(cp<<6)|(text[i++]&63);
            ++n;
        }
        if (n!=count || cp<0xa0 || (n==2 && cp<0x800) || (n==3 && cp<0x10000) ||
            (cp>=0xd800 && cp<=0xdfff) || cp>0x10ffff || cp==0x061c || cp==0xfeff ||
            (cp>=0x200b && cp<=0x200f) || (cp>=0x2028 && cp<=0x202e) || (cp>=0x2060 && cp<=0x206f))
            continue;
        if (out.size()+i-start>limit) break;
        out.append(text.data()+start,i-start);
    }
    return trim(out);
}
inline void erase_last(std::string& s)
{
    if (s.empty()) return;
    size_t i=s.size()-1;
    while (i && (s[i]&0xc0)==0x80) --i;
    s.resize(i);
}
inline std::string saved_name(std::string_view line)
{
    constexpr std::string_view prefix = "# name ";
    if (line.rfind(prefix, 0) == 0)
        return display_name(line.substr(prefix.size()));
    constexpr std::string_view old = "# Modmee character: imported from a shared file (";
    if (line.rfind(old, 0) == 0 && line.size() > old.size() + 2 && line.substr(line.size()-2) == ").")
        return display_name(line.substr(old.size(), line.size()-old.size()-2));
    return {};
}
inline std::string slot_title(const std::string& custom, int n)
{
    return custom.empty() ? "Character " + std::to_string(n) : custom;
}
inline std::string export_title(const std::string& custom, bool jason, int n, const std::string& label)
{
    if (!custom.empty()) return display_name(custom);
    // the card's label names a copied face, in whatever script that name is written (the same check as a saved name)
    return display_name(std::string(jason ? "Jason" : "Lucia") + " " + std::to_string(n) + (label.empty() ? "" : " - " + label));
}
// a key word (a person's model name, a slider's key): letters, digits and _ only
inline bool is_key(const std::string& s)
{
    if (s.empty() || s.size() > 64)
        return false;
    for (unsigned char c : s)
        if (!std::isalnum(c) && c != '_')
            return false;
    return true;
}
inline bool is_numbers(const std::string& s)  // hex and decimal numbers, signs, dots, colons and spaces
{
    for (unsigned char c : s)
        if (!std::isxdigit(c) && c != ' ' && c != '\t' && c != '.' && c != '-' && c != '+' && c != ':' && c != 'x' && c != 'X')
            return false;
    return true;
}
inline std::string hex64(unsigned long long m)
{
    char b[24];
    snprintf(b, sizeof b, "%016llx", m);
    return b;
}
// Copy face (face_copy.inc): "copyface <16 hex model> <piece>:<variant>:<place> [one more]", "copyfacename <text>",
// "copyfacebefore <face slider key> <number>". The written form back in out; false: drop the line. The places are the
// head (first, always), the face part and (head_teeth=1, 12-15) the teeth; the editor checks the person (adults only, not a story character) again
// before the face is ever worn.
inline bool copyface_line(const std::string& bare, const std::string& val, std::string& out)
{
    if (bare == "copyfacename") {
        // the donor's name, as the editor shows it: a saved character's name can be UTF-8 (Ctrl+V naming, the card's name)
        const std::string t = display_name(val, 80);
        if (t.empty()) return false;
        out = "copyfacename " + t;
        return true;
    }
    if (bare == "copyfacebefore") {
        const size_t s = val.find(' ');
        if (s == std::string::npos || !is_key(val.substr(0, s))) return false;
        const std::string num = trim(val.substr(s + 1));
        char* end = nullptr;
        const float v = strtof(num.c_str(), &end);
        if (num.empty() || end == num.c_str() || *end || !std::isfinite(v) || v < -10.f || v > 10.f) return false;
        out = "copyfacebefore " + val.substr(0, s) + " " + num;
        return true;
    }
    if (bare != "copyface") return false;
    const size_t s = val.find(' ');
    if (s != 16 || val.find_first_not_of("0123456789abcdefABCDEF") != 16 || val.substr(0, 16) == "0000000000000000")
        return false;
    std::string pieces = trim(val.substr(17));
    int n = 0;
    for (size_t a = 0; a < pieces.size();) {
        size_t b = pieces.find(' ', a);
        if (b == std::string::npos) b = pieces.size();
        const std::string one = pieces.substr(a, b - a);
        unsigned h = 0, v = 0, pl = 0;
        int used = 0;
        if (one.size() != 26 || sscanf(one.c_str(), "%8x:%8x:%8x%n", &h, &v, &pl, &used) != 3 || used != 26 || !h ||
            (pl != 0x378ad10cu && pl != 0xea24b45eu && pl != 0x96edae5cu) || (n == 0) != (pl == 0x378ad10cu) || ++n > 3)
            return false;
        a = pieces.find_first_not_of(' ', b);
        if (a == std::string::npos) break;
    }
    if (!n) return false;
    out = "copyface " + val.substr(0, 16) + " " + pieces;
    return true;
}
// the model of the copied face in a character's lines (x: the set of the other sex's body), 0: none
inline unsigned long long copyface_model(const std::vector<std::string>& body, bool x)
{
    const std::string k = x ? "xcopyface " : "copyface ";
    for (const std::string& l : body)
        if (l.rfind(k, 0) == 0 && l.size() >= k.size() + 16)
            return strtoull(l.substr(k.size(), 16).c_str(), nullptr, 16);
    return 0;
}
// Copied faces taken off a character's lines (their person's record did not pass on this PC). sets: 1 the set of the
// character's own body ("copyface ..."), 2 the set of the other sex's body ("xcopyface ..."); those sets' face lines go.
// When no copied face stays on the character, the face shape from before the copy goes back into the face slider lines
// (is_face_key: the sliders a copy brings, facecopy::face_key), as Restore original face does in the editor: the own
// body's set's 'before' when it had a face, else the other set's. true: a face was taken off.
// is_head_key (facecopy::head_key): a copy made with head_bones=1 also rested the character's head size, ear and teeth
// sliders under the copied head and marked its 'before' with the key "head_" (face_copy_ui.inc FC_HEAD_MARK). With that
// mark those sliders come back from it as well, as Restore does (fc_sliders_put); without it they stay as the lines have them.
inline bool strip_copyface(std::vector<std::string>& body, int sets, const std::function<bool(const std::string&)>& is_face_key,
                           const std::function<bool(const std::string&)>& is_head_key = nullptr)
{
    const auto is_head = [&](const std::string& k) { return is_head_key && is_head_key(k); };
    std::vector<std::pair<std::string, std::string>> before[2];
    std::vector<std::string> kept;
    bool had[2] = {false, false};
    for (const std::string& l : body) {
        const int x = !l.empty() && l[0] == 'x' ? 1 : 0;
        const std::string rest = l.substr(static_cast<size_t>(x));
        if (!(sets & (1 << x)) || rest.rfind("copyface", 0) != 0) {
            kept.push_back(l);
            continue;
        }
        if (rest.rfind("copyface ", 0) == 0)
            had[x] = true;
        else if (rest.rfind("copyfacebefore ", 0) == 0) {
            const std::string kv = trim(rest.substr(15));
            const size_t s = kv.find(' ');
            if (s != std::string::npos && (is_face_key(kv.substr(0, s)) || is_head(kv.substr(0, s))))
                before[x].emplace_back(kv.substr(0, s), trim(kv.substr(s + 1)));
        }
    }
    body.swap(kept);
    if (!had[0] && !had[1])
        return false;
    if (copyface_model(body, false) || copyface_model(body, true))
        return true;  // (a face stays: its face shape too)
    const auto& back = had[0] ? before[0] : before[1];
    const bool head = std::any_of(back.begin(), back.end(), [](const auto& b) { return b.first == "head_"; });
    const auto restored = [&](const std::string& k) { return is_face_key(k) || (head && is_head(k)); };
    std::vector<std::string> out;
    for (const std::string& l : body) {
        if (l.rfind("face ", 0) == 0) {
            const std::string kv = trim(l.substr(5));
            if (restored(kv.substr(0, kv.find(' '))))
                continue;  // (the copy's face shape, and with the mark the head's sliders under it: replaced below)
        }
        out.push_back(l);
    }
    for (const auto& [k, v] : back) {
        const float f = strtof(v.c_str(), nullptr);
        if (restored(k) && std::isfinite(f) && f != 0)
            out.push_back("face " + k + " " + v);
    }
    body.swap(out);
    return true;
}

// the whole file as text
inline std::string write(const Head& h, const std::vector<std::string>& body, const std::map<uint32_t, std::string>& names = {},
                         const std::vector<std::string>& rec = {})
{
    std::string t = "modmee character " + std::to_string(VERSION) + "\n";
    t += "kind " + h.kind + "\n";
    if (!h.who.empty())
        t += "who " + h.who + "\n";
    if (!h.sex.empty())
        t += "sex " + h.sex + "\n";
    t += "name " + display_name(h.name) + "\n";
    t += "model " + hex64(h.model) + "\n";
    t += "---\n";
    for (const std::string& l : body)
        t += trim(l) + "\n";
    for (const auto& [k, n] : names) {
        char b[16];
        snprintf(b, sizeof b, "%08x", k);
        t += std::string("pname ") + b + " " + clean_text(n, 80) + "\n";
    }
    for (const std::string& l : rec)
        t += "rec " + trim(l) + "\n";
    return t;
}

// a wardrobe line ("wear K h:v h:v ...", "wearwas", "wearbase", and the other body's "x..."): the pieces this game has,
// written back as the editor writes them; false: drop the line (malformed, or every piece of it unknown)
inline bool wear_line(const std::string& line, const std::function<bool(uint32_t)>& known, const std::map<uint32_t, std::string>& names, std::string& out,
                      std::vector<std::string>& skipped)
{
    const size_t sp = line.find(' ');
    if (sp == std::string::npos)
        return false;
    const std::string tag = line.substr(0, sp);
    const char* p = line.c_str() + sp;
    char* e = nullptr;
    const long k = strtol(p, &e, 10);
    if (e == p || k < 0 || k > 255)
        return false;
    std::string o = tag + " " + std::to_string(k);
    int had = 0, kept = 0;
    for (p = e; *p;) {
        while (*p == ' ' || *p == '\t')
            ++p;
        if (!*p)
            break;
        const unsigned long h = strtoul(p, &e, 16);
        if (e == p || h > 0xFFFFFFFFul)
            return false;
        p = e;
        unsigned long v = 0;
        bool hv = false;
        if (*p == ':') {
            v = strtoul(p + 1, &e, 16);
            if (e == p + 1 || v > 0xFFFFFFFFul)
                return false;
            p = e, hv = true;
        }
        if (*p && *p != ' ' && *p != '\t')
            return false;
        ++had;
        if (!h)
            continue;
        if (!known(static_cast<uint32_t>(h))) {
            char b[16];
            snprintf(b, sizeof b, "%08lx", h);
            const auto it = names.find(static_cast<uint32_t>(h));
            skipped.push_back(it != names.end() ? it->second + " (" + b + ")" : std::string(b));
            continue;
        }
        char b[24];
        if (hv)
            snprintf(b, sizeof b, " %08lx:%08lx", h, v);
        else
            snprintf(b, sizeof b, " %08lx", h);
        o += b;
        ++kept;
    }
    if (had > 0 && kept == 0)
        return false;  // (every piece of it unknown: the kind is left as it is, not emptied)
    out = o;
    return true;
}

inline std::string history_key(const std::string& row)
{
    std::string_view s(row);
    if (!s.empty() && s.front() == 'x') s.remove_prefix(1);
    if (s.rfind("wearwas ", 0) != 0 && s.rfind("wearbase ", 0) != 0) return {};
    return row.substr(0, row.find(' ', row.find(' ') + 1));
}
inline std::string for_slot(const std::string& row, bool swap)
{
    if (swap && row.rfind("xwear",0) == 0) return row.substr(1);
    if (swap && row.rfind("wear",0) == 0) return "x" + row;
    // a copied face goes with the wardrobe set of the body it was made for (Lucia's woman's face: Jason's set for a
    // woman's body, and the other way round)
    if (swap && row.rfind("xcopyface",0) == 0) return row.substr(1);
    if (swap && row.rfind("copyface",0) == 0) return "x" + row;
    return row;
}
inline std::vector<std::string> saved_rows(const File& f, bool jason)
{
    const bool swap = (f.h.who == "jason") != jason;
    std::vector<std::string> rows{"# name " + display_name(f.h.name)};
    for (const auto& row : f.body) rows.push_back(for_slot(row,swap));
    for (const auto& [key,row] : f.history) rows.push_back("# history " + for_slot(row,swap));
    return rows;
}
inline std::vector<std::string> sharing_rows(const std::vector<std::string>& rows)
{
    std::map<std::string, std::string> archive;
    std::vector<std::string> out;
    for (const auto& row : rows) {
        if (row.rfind("# history ",0) == 0) {
            const std::string old = row.substr(10);
            const auto key = history_key(old);
            if (!key.empty()) archive[key] = old;
        } else if (!row.empty() && row[0] != '#') out.push_back(row);
    }
    for (auto& row : out) {
        const auto it = archive.find(history_key(row));
        if (it == archive.end()) continue;
        row = it->second;
        archive.erase(it);
    }
    for (const auto& [key,row] : archive) out.push_back(row);
    return out;
}
// Modern story settings written by cc_save_to. Check widths, domains and
// ownership here. The editor checks actual body/appearance availability at Load.
inline bool preset_field(std::string_view key,std::string_view value,bool jason)
{
    auto next=[&]() {
        const auto pos=value.find(' ');
        const auto word=value.substr(0,pos);
        value.remove_prefix(pos==value.npos?value.size():pos+1);
        return word;
    };
    auto fixed=[](std::string_view w,size_t n) {
        return w.size()==n && w.find_first_not_of("0123456789abcdefABCDEF")==w.npos;
    };
    auto label=[&](){return value.size()<=80 && display_name(value)==value;};
    if (key=="skinzone" || key=="finish1") {
        const bool zones=key=="skinzone";
        for (int i=0;i<(zones?3:15);++i) {
            auto w=next();
            if (w.empty() || w.size()>4) return false;
            int n=0;
            auto r=std::from_chars(w.data(),w.data()+w.size(),n);
            int lo=zones?-100:i<9?75:0,hi=zones?100:i<9?135:i==10?(jason?5:7):100;
            if (r.ec!=std::errc{} || r.ptr!=w.data()+w.size() || n<lo || n>hi) return false;
        }
        return value.empty();
    }
    if (key=="full_look") return fixed(value,16) && value!="0000000000000000";
    if (key=="bodypreset") {
        auto who=next();
        auto look=next();
        auto head=next();
        auto body=next();
        return (jason?who=="072b3ff4":who=="d058819f") && fixed(look,16) && fixed(head,16) &&
            (head=="0000000000000000" || (!jason && look!="0000000000000000")) &&
            fixed(body,16) && body!="0000000000000000" && value.empty();
    }
    if (key=="copyfrom") {
        auto part=next();
        return (part=="clothes" || part=="hair" || part=="makeup") && fixed(next(),16) && label();
    }
    if (key=="walkstyle") {
        auto kind=next();
        if ((kind!="1" && kind!="2") || !fixed(next(),8) || !fixed(next(),8) || !fixed(next(),16)) return false;
        if (!value.empty() && value.front()=='@' && !fixed(next().substr(1),8)) return false;
        return label();
    }
    return false;
}
// text -> File. known: a piece this game has. False: not a character file this Modmee can read (why says why).
inline bool parse(const std::string& text, File& f, const std::function<bool(uint32_t)>& known)
{
    f = File{};
    if (text.size() > MAX_BYTES)
        return f.why = "too big to be a character file", false;
    for (unsigned char c : text)
        if (c == 0)
            return f.why = "not a text file", false;
    std::vector<std::string> lines;
    for (size_t a = 0; a <= text.size();) {
        size_t b = text.find('\n', a);
        if (b == std::string::npos)
            b = text.size();
        if (b - a > MAX_WEAR_LINE || (b - a > MAX_LINE && !wear_record(std::string_view(text.data() + a, b - a))))
            return f.why = "a line is too long", false;
        lines.push_back(text.substr(a, b - a));
        for (char& c : lines.back())
            if (c == '\t')
                c = ' ';  // (a tab is a space to the editor's readers)
        if (lines.size() > MAX_LINES)
            return f.why = "too many lines", false;
        a = b + 1;
    }
    size_t i = 0;
    while (i < lines.size() && trim(lines[i]).empty())
        ++i;
    if (i == lines.size())
        return f.why = "empty", false;
    {
        const std::string first = trim(lines[i]);
        int v = 0;
        char tail = 0;
        if (first.rfind("\xEF\xBB\xBF", 0) == 0)  // (a BOM from an editor)
            return f.why = "saved with a byte order mark - save it as plain text (ANSI or UTF-8 without BOM)", false;
        if (sscanf(first.c_str(), "modmee character %d%c", &v, &tail) != 1)
            return f.why = "not a Modmee character file (no 'modmee character' first line)", false;
        if (v < 1)
            return f.why = "not a Modmee character file (version " + std::to_string(v) + ")", false;
        if (v > VERSION)
            return f.why = "made by a newer Modmee (format " + std::to_string(v) + "; this one reads " + std::to_string(VERSION) + ")", false;
        f.h.version = v;
    }
    for (++i; i < lines.size(); ++i) {
        const std::string l = trim(lines[i]);
        if (l == "---")
            break;
        if (l.empty() || l[0] == '#')
            continue;
        const size_t sp = l.find(' ');
        const std::string k = l.substr(0, sp), val = sp == std::string::npos ? std::string() : trim(l.substr(sp + 1));
        if (k == "kind")
            f.h.kind = val;
        else if (k == "who")
            f.h.who = val;
        else if (k == "sex")
            f.h.sex = val;
        else if (k == "name")
            f.h.name = display_name(val);
        else if (k == "model") {
            char* e = nullptr;
            const unsigned long long m = strtoull(val.c_str(), &e, 16);
            if (e == val.c_str() || *e)
                return f.why = "its model line is not a number", false;
            f.h.model = m;
        }
    }
    if (i >= lines.size())
        return f.why = "no '---' line after the header", false;
    if (f.h.kind != "saved" && f.h.kind != "person")
        return f.why = "of a kind this Modmee does not know ('" + clean_text(f.h.kind, 20) + "')", false;
    if (f.h.kind == "saved" && f.h.who != "lucia" && f.h.who != "jason")
        f.h.who = "lucia";  // (whose it was: only what the card says)
    if (f.h.kind == "person" && !f.h.model)
        return f.why = "a person without a model", false;
    if (f.h.sex != "female" && f.h.sex != "male")
        f.h.sex.clear();
    if (f.h.name.empty())
        f.h.name = f.h.kind == "person" ? "A person" : "A character";
    // the names first (a skipped piece is named whatever line the name comes in)
    for (size_t j = i + 1; j < lines.size(); ++j) {
        const std::string l = trim(lines[j]);
        unsigned h = 0;
        int at = 0;
        if (l.rfind("pname ", 0) == 0 && sscanf(l.c_str() + 6, "%x %n", &h, &at) == 1 && at > 0 && f.names.size() < 2000)
            f.names[h] = clean_text(l.substr(6 + static_cast<size_t>(at)), 80);
    }
    static const char* const SAVED[] = {"look", "headfrom", "size", "skin", "wet", "warmth", "marks", "cloth", "haircol", "hairmap1", "hairmap2", "head", "c", "face", "jiggle", "fit", "gen"};
    static const char* const PERSON[] = {"model", "label", "size", "look", "skin", "ctl"};
    const bool saved = f.h.kind == "saved";
    bool model_seen = false;
    for (size_t j = i + 1; j < lines.size(); ++j) {
        const std::string l = trim(lines[j]);
        if (l.empty() || l[0] == '#' || l.rfind("pname ", 0) == 0)
            continue;
        const size_t sp = l.find(' ');
        const std::string k = l.substr(0, sp), val = sp == std::string::npos ? std::string() : trim(l.substr(sp + 1));
        const std::string bare = !k.empty() && k[0] == 'x' && saved ? k.substr(1) : k;
        if (bare == "wear" || bare == "wearoff" || bare == "wearwas" || bare == "wearbase") {
            if (!saved && k[0] == 'x') {
                ++f.dropped;
                continue;
            }
            std::string o;
            const size_t before = f.skipped.size();
            // An exclusion is a single canonical tattoo ID and variant, never a list.
            const bool accepted = wear_line(l, known, f.names, o, f.skipped) &&
                (bare != "wearoff" || (o == l && val.size() == 20 && val.rfind("38 ", 0) == 0 && val[11] == ':'));
            if (saved && before != f.skipped.size() && (bare == "wearwas" || bare == "wearbase")) {
                std::string original;
                std::vector<std::string> unused;
                if (wear_line(l, [](uint32_t){ return true; }, f.names, original, unused)) {
                    if (original.size() > MAX_WEAR_LINE || std::count(original.begin(),original.end(),' ') > (bare == "wearbase" ? 129 : 65))
                        return f.why = "too many pieces in a wardrobe line", false;
                    f.history[history_key(original)] = original;
                }
            }
            if (accepted) {
                // Never let the editor truncate a normalized row or silently discard its tail.
                const size_t maxPieces = bare == "wearbase" ? 128 : 64;
                if (o.size() > MAX_WEAR_LINE || static_cast<size_t>(std::count(o.begin(), o.end(), ' ')) > maxPieces + 1)
                    return f.why = "too many pieces in a wardrobe line", false;
                f.body.push_back(o);
            }
            else
                ++f.dropped;
            continue;
        }
        if (bare == "copyface" || bare == "copyfacename" || bare == "copyfacebefore") {  // Copy face: saved characters only
            std::string o;
            if (saved && copyface_line(bare, val, o))
                f.body.push_back((k[0] == 'x' ? "x" : "") + o);
            else
                ++f.dropped;
            continue;
        }
        if (k == "rec") {  // (person: the look's person; saved: a copied face's person - the editor checks it again)
            const size_t s2 = val.find(' ');
            const std::string rk = val.substr(0, s2), rv = s2 == std::string::npos ? std::string() : trim(val.substr(s2 + 1));
            if ((rk == "person" || rk == "item" || rk == "dof" || rk == "sure") && is_numbers(rv) && f.rec.size() < 600)
                f.rec.push_back(rk + " " + rv);
            else
                ++f.dropped;
            continue;
        }
        if (saved && k == "look" && val.empty()) {
            f.body.push_back("look ");  // (their own look: kept as the editor writes it - "look " - r301, the round trip lost it)
            continue;
        }
        if (saved && (k=="skinzone" || k=="finish1" || k=="bodypreset" || k=="copyfrom" || k=="full_look" || k=="walkstyle")) {
            if (!preset_field(k,val,f.h.who=="jason")) {
                f.why="invalid "+k+" or wrong character target";
                return false;
            }
            f.body.push_back(k+" "+val);
            continue;
        }
        const bool allowed = saved ? std::find(std::begin(SAVED), std::end(SAVED), k) != std::end(SAVED)
                                   : std::find(std::begin(PERSON), std::end(PERSON), k) != std::end(PERSON);
        if (!allowed || val.empty()) {
            ++f.dropped;
            continue;
        }
        bool ok;
        if (saved && (k == "look" || k == "headfrom"))
            ok = is_key(val) || (k == "look" && val == "?");
        else if (saved && k == "warmth") {
            char* end = nullptr;
            const auto value = std::strtol(val.c_str(),&end,10);
            ok = end!=val.c_str() && !*end && value>=-100 && value<=100;
        }
        else if (saved && (k == "hairmap1" || k == "hairmap2"))
            ok = val.size() == 388 && val[0] >= '0' && val[0] <= '4' && val[1] == ' ' &&
                 val[2] >= '0' && val[2] <= '4' && val[3] == ' ' &&
                 val.find_first_not_of("0123456789abcdefABCDEF", 4) == std::string::npos;
        else if (saved && k == "marks")
            ok = val.size() == 1 && val[0] >= '0' && val[0] <= '7';
        else if (saved && k == "cloth") {
            const size_t a = val.find(' '), b = val.find(' ',a+1);
            ok = a == 16 && b != std::string::npos && b > a+1 &&
                 val.find_first_not_of("0123456789abcdefABCDEF") == a && val.substr(0,a) != "0000000000000000";
            if (ok) {
                const auto region = val.substr(a+1,b-a-1);
                const char* number = val.c_str()+b+1;
                char* end = nullptr;
                const float amount = strtof(number, &end);
                ok = (region=="all" || region=="chest" || region=="waist" || region=="hips" || region=="sleeves" || region=="legs") &&
                     end!=number && !*end && std::isfinite(amount) && amount>=-0.030f && amount<=0.020f;
            }
        }
        else if (!saved && k == "label")
            ok = true;  // a person's caption, in any script: never a reason to refuse the editor's own file
        else if (k == "face" || k == "jiggle" || k == "fit") {
            const size_t s2 = val.find(' ');
            ok = s2 != std::string::npos && is_key(val.substr(0, s2)) && is_numbers(val.substr(s2 + 1));
        } else
            ok = is_numbers(val);
        if (ok && !saved && k == "model") {
            const unsigned long long m = strtoull(val.c_str(), nullptr, 16);
            if (m != f.h.model)
                return f.why = "its model lines do not agree", false;
            model_seen = true;
        }
        if (!ok) {
            ++f.dropped;
            continue;
        }
        f.body.push_back(!saved && k == "label" ? "label " + display_name(val, 60) : k + " " + val);
    }
    if (!saved && !model_seen)
        f.body.insert(f.body.begin(), "model " + hex64(f.h.model));
    return true;
}
}  // namespace ix

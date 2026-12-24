// Copy face (12-13): another adult's face on Lucia or Jason, and nothing else of theirs.
//
// What a face is in the game: the head piece in the head place is one mesh - the face with the ears, the skull and the
// top of the neck (the game draws them as one; the 581 loaded heads and the two story heads share that place). Some
// bodies also wear a separate part in the face place (Lucia 9b098d4e, Jason 90355d25). Hair, brows, lashes, make-up,
// teeth, face tattoos, skin layers, the body and the clothes are pieces of their own: they stay the character's.
// The face rides on the wardrobe set (WearSet::face, wear.inc): wd_merge lays it over whatever the body wears (the
// game's own outfit, a whole look, a shop's), so it needs no whole look and no other body.
//
// Pure: no game reads, no state. Needs only Item {h, v} before it, so the wardrobe's tests can build WearSet with it;
// what needs the story bodies and the tables (pick, beneath) is in face_pick.inc. Also compiled by tests/face_copy.py.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
namespace facecopy {
constexpr uint32_t P_HEAD = 0x378ad10c, P_FACE = 0xea24b45e;  // the head and face places (story_body::head / face)
constexpr uint32_t P_TEETH = 0x96edae5c;  // the teeth's place (head_teeth=1: a copied head may bring its owner's teeth)
// head_bones (modmee.ini, default 1; teeth_fit_game.inc sets this each tick, 0 in the tests unless they set it): the
// character's head size, ear and teeth sliders rest under a copied head as the face sliders do, and come back with the
// own head. 0: they stay the character's on any head.
inline bool g_head_keys = false;
// head_teeth (modmee.ini, GUESS T-HB6, default 0; set each tick as g_head_keys): a copied head brings its owner's teeth
inline bool g_head_teeth = false;

struct Face {
    uint64_t model = 0;            // the donor's model (kept in memory while the face is worn: the game lends a
                                   // person's head only while their model is in memory)
    std::vector<Item> pieces;      // the donor's head piece, and their face part if they wear one, as they wore them
                                   // (head_teeth=1: and their teeth)
    std::vector<uint32_t> places;  // the place of each piece when it was copied (P_HEAD / P_FACE / P_TEETH)
    std::string name;              // whose face, as shown in the editor
    std::vector<std::pair<std::string, float>> before;  // the face sliders before the copy: Restore puts them back
    bool on() const { return model && !pieces.empty() && pieces.size() == places.size(); }
    bool operator==(const Face& o) const
    {
        if (model != o.model || pieces.size() != o.pieces.size() || places != o.places || name != o.name || before != o.before)
            return false;
        for (size_t i = 0; i < pieces.size(); ++i)
            if (pieces[i].h != o.pieces[i].h || pieces[i].v != o.pieces[i].v)
                return false;
        return true;
    }
    bool operator!=(const Face& o) const { return !(*this == o); }
};

// The face sliders a copy brings with it (jaw, chin, cheeks, nose, lips, eyes). Head size, ears, teeth, the back of
// the head, throat and neck stay the character's: they are not the face.
inline bool face_key(const char* k)
{
    static const char* const pre[] = {"jaw_", "chin_", "cheek_", "nose_", "lip_", "mouth_", "eye_", "iris_", "pupil_"};
    for (const char* p : pre)
        if (!strncmp(k, p, strlen(p)))
            return true;
    return false;
}
// head_bones: the head's own sliders besides the face (head size, back of the head, ears, the teeth's place and size;
// not the Teeth Auto row, not the neck or throat: those are the body's) - with g_head_keys they come and go with a copy
inline bool head_key(const char* k)
{
    static const char* const pre[] = {"head_", "ear_"};
    for (const char* p : pre)
        if (!strncmp(k, p, strlen(p)))
            return true;
    static const char* const whole[] = {"occ", "teeth_u", "teeth_f", "teeth_s"};  // (whole keys: "teeth_fit" is the Auto row, not a slider)
    for (const char* w : whole)
        if (!strcmp(k, w))
            return true;
    return false;
}
// the sliders a copy takes and gives back (face_copy_ui.inc: fc_sliders_now / put, Cancel; the file's "before")
inline bool copy_key(const char* k) { return face_key(k) || (g_head_keys && head_key(k)); }

// The outfit with the face laid on: what sits in the face's places comes off, the face goes on last (the game keeps
// the later piece of two in one place, so even a piece whose place is not known yet loses to it).
// drop_own_part: the donor wears no face part - the body's own one comes off too (GUESS, private switch fc_drop_part;
// by default it stays: the game kept the story face part under other heads before, see story_body.inc).
inline std::vector<Item> overlay(const std::vector<Item>& cur, const Face& f, uint32_t (*place)(uint32_t), bool drop_own_part)
{
    if (!f.on())
        return cur;
    std::vector<uint32_t> places = f.places;
    if (drop_own_part && std::find(places.begin(), places.end(), P_FACE) == places.end())
        places.push_back(P_FACE);
    std::vector<Item> out;
    out.reserve(cur.size() + f.pieces.size());
    for (const Item& i : cur) {
        if (std::any_of(f.pieces.begin(), f.pieces.end(), [&](const Item& p) { return p.h == i.h; }))
            continue;  // put on again below, in the donor's variant
        const uint32_t pl = place(i.h);
        if (pl && std::find(places.begin(), places.end(), pl) != places.end())
            continue;
        out.push_back(i);
    }
    for (const Item& p : f.pieces)
        out.push_back(p);
    return out;
}

// The file lines: "copyface <model> <piece>:<variant>:<place> ...", "copyfacename <name>", "copyfacebefore <key> <v>"
// (an "x" in front for the set of the other sex's body, as the wardrobe's). Older versions skip them.
inline void write(FILE* f, const Face& c, const char* pre)
{
    if (!c.on())
        return;
    fprintf(f, "%scopyface %016llx", pre, static_cast<unsigned long long>(c.model));
    for (size_t i = 0; i < c.pieces.size(); ++i)
        fprintf(f, " %08x:%08x:%08x", c.pieces[i].h, c.pieces[i].v, c.places[i]);
    fprintf(f, "\n");
    std::string name;
    for (char ch : c.name)
        name += (ch == '\r' || ch == '\n' || ch == '\t') ? ' ' : ch;
    while (!name.empty() && name.back() == ' ')
        name.pop_back();
    if (!name.empty())  // (an empty name line would not pass the shared file's check)
        fprintf(f, "%scopyfacename %s\n", pre, name.c_str());
    for (const auto& [k, v] : c.before)
        fprintf(f, "%scopyfacebefore %s %.4f\n", pre, k.c_str(), v);
}
// true: a face line (read into c; a bad one leaves c off). Checked again by the editor (fc_valid) before it is used.
inline bool read_line(const char* line, Face& c)
{
    if (!strncmp(line, "copyfacename ", 13)) {
        std::string s = line + 13;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' '))
            s.pop_back();
        if (s.size() > 80)
            s.resize(80);
        c.name = s;
        return true;
    }
    if (!strncmp(line, "copyfacebefore ", 15)) {
        char key[40] = {};
        float v = 0;
        if (sscanf(line + 15, "%39s %f", key, &v) == 2 && (face_key(key) || head_key(key)) && std::isfinite(v) && c.before.size() < 64)
            c.before.emplace_back(key, v);
        return true;
    }
    if (strncmp(line, "copyface ", 9))
        return false;
    c.model = 0;
    c.pieces.clear();
    c.places.clear();
    const char* p = line + 9;
    char* e = nullptr;
    const unsigned long long m = strtoull(p, &e, 16);
    if (e == p)
        return true;
    std::vector<Item> pieces;
    std::vector<uint32_t> places;
    for (p = e; *p && pieces.size() < 3;) {
        while (*p == ' ' || *p == '\t')
            ++p;
        if (!*p || *p == '\r' || *p == '\n')
            break;
        unsigned h = 0, v = 0, pl = 0;
        int used = 0;
        if (sscanf(p, "%x:%x:%x%n", &h, &v, &pl, &used) != 3 || used <= 0)
            return true;  // a damaged line: no face
        p += used;
        if (!h || (pl != P_HEAD && pl != P_FACE && pl != P_TEETH) || std::find(places.begin(), places.end(), pl) != places.end())
            return true;
        pieces.push_back({h, v});
        places.push_back(pl);
    }
    if (places.empty() || places.front() != P_HEAD)
        return true;  // a face is a head first
    c.model = m;
    c.pieces = std::move(pieces);
    c.places = std::move(places);
    return true;
}
}  // namespace facecopy

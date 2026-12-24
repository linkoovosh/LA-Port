// A garment's own colour picture: its row in the game's table of picture names, and its key in a copied wardrobe item
// (1.0.2.1). Memory layout and rules only: no address of the game and no engine call in here, every read and write goes
// through the caller's Mem. tests/garment_name.py runs it on a table of its own. The game side: garment_picture.inc.
//
// What the game does (read from its code, nothing of it changed):
//  - A wardrobe item names its colour picture in each of its states (+16), as a 64-bit key. While the game builds the
//    worn piece (game+2790680) it looks the key up in a table of picture names; no row there = the piece is left out.
//    So a picture of our own needs a pool that holds it AND a row in that table. An imported garment is a copy of one
//    of the game's items: until 0.42.0 it kept that item's key, and the game drew the donor's picture on it.
//  - The table is an open hash table: groups of 16 one-byte tags and 16 rows of 56 bytes. The search (game+257ffc0)
//    starts at group (low 32 bits of the name >> 7), compares tag = name & 0x7f, then the whole name, and stops at the
//    first group with an empty place (tag 0x80). Rows never leave the table one by one, so there is no third tag.
//  - The game's own insert (game+2582010) grows the table when it holds groups * 1392 / 100 rows (87 %), and otherwise
//    takes the first empty place on the search's way. add() does the same, but never grows it: a full table is refused.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace garment_name {

constexpr uint8_t EMPTY = 0x80;
struct Row {
    uint64_t name = 0, base = 0;  // base: the key of the picture itself (the same number for a picture without variants)
    uint64_t kind = 0, items = 0;
    uint16_t count = 0, cap = 0;
    uint32_t aux = 0;
    uint64_t x = 0, y = 0;
};
struct Group {
    uint8_t tag[16];
    Row row[16];
};
static_assert(sizeof(Row) == 0x38 && sizeof(Group) == 0x390 && offsetof(Group, row) == 0x10);
struct Head {
    uint32_t groups = 0, size = 0;
    uint64_t rows = 0;
};
static_assert(sizeof(Head) == 0x10);

inline uint32_t first_group(uint64_t name, uint32_t groups) { return (uint32_t(name) >> 7) & (groups - 1); }
inline uint8_t tag_of(uint64_t name) { return uint8_t(name & 0x7f); }
inline uint32_t room(uint32_t groups) { return uint32_t(groups * 0x570u) / 100u; }  // (the game's sum, 32 bits)

// the table's head; false: not a table as the game writes it
template <class Mem>
bool head(Mem& m, uint64_t at, Head& h)
{
    return at && m.read(at, &h, sizeof h) && h.groups && h.groups <= 0x10000u && !(h.groups & (h.groups - 1)) && h.rows && !(h.rows & 15) &&
           h.size <= room(h.groups);
}

// the row of a name (its address; 0: none). bad: the table could not be read, or no group on the way has an empty place
template <class Mem>
uint64_t find(Mem& m, const Head& h, uint64_t name, bool& bad)
{
    bad = false;
    uint32_t g = first_group(name, h.groups);
    for (uint32_t i = 0; i < h.groups; ++i, g = (g + 1) & (h.groups - 1)) {
        const uint64_t at = h.rows + uint64_t(g) * sizeof(Group);
        uint8_t tag[16];
        if (!m.read(at, tag, sizeof tag))
            return bad = true, 0;
        bool empty = false;
        for (uint32_t k = 0; k < 16; ++k) {
            empty |= tag[k] == EMPTY;
            if (tag[k] != tag_of(name))
                continue;
            uint64_t n = 0;
            const uint64_t row = at + offsetof(Group, row) + k * sizeof(Row);
            if (!m.read(row, &n, sizeof n))
                return bad = true, 0;
            if (n == name)
                return row;
        }
        if (empty)
            return 0;
    }
    return bad = true, 0;
}

// a row as the game keeps one for a plain picture without variants: the only kind that is copied. (add() empties the
// copy's list as well: the game frees a list on its way out when cap is not 0, and that one belongs to the first row.)
inline bool plain(const Row& r, uint64_t name)
{
    return r.name == name && r.base == name && r.kind == 1 && !r.count && r.x == 0xffffffffff000002ull && !r.y;
}

struct Added {
    uint64_t head = 0, group = 0, row = 0;
    uint32_t slot = 0, size = 0;  // size: the table's before our row
    uint8_t tag = EMPTY;
};

// Our name as one more row, a copy of the row `like` (which plain() holds for). The caller holds the lock the game takes
// around its own inserts. The row is written first, then the count, the tag last: a search on another thread sees either
// no row or the whole row. Returns the reason when nothing was added ("": added, out filled).
template <class Mem>
std::string add(Mem& m, uint64_t head_at, uint64_t like, uint64_t name, Added& out)
{
    Head h;
    bool bad = false;
    if (!name || name == like)
        return "no name of its own";
    if (!head(m, head_at, h))
        return "the table of picture names does not read as in 1.0.2.1";
    if (h.size >= room(h.groups))
        return "the table of picture names is full (" + std::to_string(h.size) + " of " + std::to_string(room(h.groups)) + ")";
    const uint64_t from = find(m, h, like, bad);
    Row r;
    if (!from || bad || !m.read(from, &r, sizeof r) || !plain(r, like))
        return "no plain picture's row to copy";
    if (find(m, h, name, bad) || bad)
        return bad ? "the table of picture names cannot be read" : "the name is in the table already";
    uint32_t g = first_group(name, h.groups);
    for (uint32_t i = 0; i < h.groups; ++i, g = (g + 1) & (h.groups - 1)) {
        const uint64_t at = h.rows + uint64_t(g) * sizeof(Group);
        uint8_t tag[16];
        if (!m.read(at, tag, sizeof tag))
            return "the table of picture names cannot be read";
        for (uint32_t k = 0; k < 16; ++k) {
            if (tag[k] != EMPTY)
                continue;
            Added a;
            a.head = head_at, a.group = at, a.slot = k, a.size = h.size, a.tag = tag_of(name);
            a.row = at + offsetof(Group, row) + k * sizeof(Row);
            r.name = r.base = name;
            r.items = 0, r.cap = 0;
            const uint32_t size = h.size + 1;
            Row seen;
            if (!m.write(a.row, &r, sizeof r) || !m.read(a.row, &seen, sizeof seen) || memcmp(&seen, &r, sizeof r))
                return "its row could not be written";  // (an empty place: nobody reads what stands there)
            if (!m.write(head_at + offsetof(Head, size), &size, sizeof size))
                return "the table's count could not be written";
            if (!m.write(at + k, &a.tag, 1)) {
                m.write(head_at + offsetof(Head, size), &h.size, sizeof h.size);
                return "its tag could not be written";
            }
            out = a;
            return {};
        }
    }
    return "the table of picture names has no empty place";
}

// The row out again, right after add() and under the same lock (nobody added a row behind it since).
template <class Mem>
bool undo(Mem& m, const Added& a)
{
    uint8_t tag = 0;
    uint32_t size = 0;
    if (!a.head || !m.read(a.group + a.slot, &tag, 1) || tag != a.tag || !m.read(a.head + offsetof(Head, size), &size, sizeof size) || size != a.size + 1)
        return false;
    const uint8_t empty = EMPTY;
    return m.write(a.group + a.slot, &empty, 1) && m.write(a.head + offsetof(Head, size), &a.size, sizeof a.size);
}

// ---- the wardrobe item (88 bytes) and its states (184 bytes each)
constexpr size_t ITEM = 0x58, STATE = 0xB8;
constexpr uint32_t PAINTED = 0xfcef23e3;  // the palette of the game's own painted pieces; its row 0 leaves their colours as they are
struct Look {
    uint64_t picture = 0;               // our key; 0: the garment has none (its item stays as it is)
    uint64_t normal = 0, material = 0;  // 0: the donor's stay
    uint32_t palette = 0;               // PAINTED, or 0: no tint named here (right only when no parent of the donor names one)
    explicit operator bool() const { return picture != 0; }
};

// A copied item and its copied states, before the game sees them: our picture in every state, and no tint over it. Tint
// bytes of 255 mean "as the parent": with Palette 0 the game multiplies nothing in when no parent has a tint either. The
// parents of Jason's top and of the backpack do have one (a7c8d8e0, row 0), and it turned both black in the game. Such a
// donor's copy gets what the game's painted pieces hold, the backpack itself among them: PAINTED and row 0 three times.
inline void dress(uint8_t* item, uint8_t* states, uint32_t n, const Look& k)
{
    for (uint32_t i = 0; i < n; ++i) {
        uint8_t* s = states + size_t(i) * STATE;
        memcpy(s + 0x10, &k.picture, 8);
        if (k.normal)
            memcpy(s + 0x18, &k.normal, 8);
        if (k.material)
            memcpy(s + 0x20, &k.material, 8);
    }
    const uint64_t at = uint64_t(reinterpret_cast<uintptr_t>(states));
    memcpy(item + 0x10, &at, 8);
    memcpy(item + 0x1c, &k.palette, 4);                // Palette
    memset(item + 0x20, k.palette ? 0x00 : 0xff, 3);  // Tint0..2
    memset(item + 0x24, 0, 4);                         // GarmentPreset
}

// what the game made of it: the item and its first states, read back after the insert. "": as asked
template <class Mem>
std::string check(Mem& m, uint64_t item, uint32_t n, const Look& k)
{
    uint8_t rec[ITEM];
    if (!m.read(item, rec, sizeof rec))
        return "the new item cannot be read";
    uint32_t count = 0, palette = 0, preset = 0;
    uint64_t at = 0;
    memcpy(&count, rec + 0x08, 4), memcpy(&at, rec + 0x10, 8), memcpy(&palette, rec + 0x1c, 4), memcpy(&preset, rec + 0x24, 4);
    const uint8_t row = k.palette ? 0x00 : 0xff;
    if (count != n || !at || palette != k.palette || preset || rec[0x20] != row || rec[0x21] != row || rec[0x22] != row)
        return "the new item does not hold what was asked for";
    for (uint32_t i = 0; i < n; ++i) {
        uint64_t name[3] = {};
        if (!m.read(at + uint64_t(i) * STATE + 0x10, name, sizeof name))
            return "a state of the new item cannot be read";
        if (name[0] != k.picture || (k.normal && name[1] != k.normal) || (k.material && name[2] != k.material))
            return "a state of the new item names another picture";
    }
    return {};
}

}  // namespace garment_name

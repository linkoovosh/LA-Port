#pragma once
// Imported clothes in the game's own wardrobe (VISE 0.9.5 and newer): everything that needs no game.
// vise_wardrobe.inc holds the real calls. tests/vise_wardrobe.cpp runs this file against a fake VISE.
//
// A Garment Studio garment is a piece of its own in the game's clothing list (local_garment.inc). VISE 0.9.5 can add what
// a wardrobe row needs besides that: an item record, a name, a place in the menu and an owned item. All of them copy a
// game item of the same place on the body from the played lead's own wardrobe, here called the stand-in.
//
// The save: an owned item the game does not know at the next start is left out by the game itself. An outfit piece it does
// not know is left out too, and an outfit without its top is a bare chest. So the save never gets an imported piece in an
// outfit: SaveTable + patch_copy put the stand-in there. Memory keeps what was replaced, and the garment goes back on once
// after the next load.
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace vw {

// VISE's functions, called by hash through the host (VISE docs/native-wardrobe-store.md, MIT)
enum : uint64_t {
    ITEM_INFO_ADD = 0x5649534549494144ull,      // item, stand-in: 1 ready, 0 not ready or refused
    ITEM_INFO_FIND = 0x564953454954464Eull,     // item: the game's own record, 0 none
    ITEM_SET_NAME = 0x56495345494E414Dull,      // item, words: 1 done, 2 the game's own words kept, below 0 not done
    ITEM_SET_ADD_LIKE = 0x564953455341444Cull,  // item, stand-in: lists changed, 0 none, -1 not ready, -2 fault
    WARDROBE_SLOT_OF = 0x5649534557534C54ull,   // item: its slot, 0 none
    WARDROBE_GRANT_V = 0x5649534557475256ull,   // item, slot, mode, state: 0 added, 1 owned, below 0 not done
    WARDROBE_HAS_ITEM = 0x5649534557524448ull,  // ped (0: the played one), item
};

constexpr size_t NAME_BYTES = 255;           // VISE's limit, without the final zero
constexpr int CAP_JASON = 32, CAP_LUCIA = 20;  // garments of one lead: each takes one of the game's 46 / 28 spare drawables
constexpr uint32_t SET_JASON = 0x584369CBu, SET_LUCIA = 0xD1F7F979u;  // the wardrobe menu's item sets
constexpr uint32_t WHO_JASON = 0x072B3FF4u, WHO_LUCIA = 0xD058819Fu;
inline int cap_of(int lead) { return lead == 2 ? CAP_LUCIA : CAP_JASON; }

// The player's own name for a garment as VISE and the game's text take it: valid UTF-8, 1 to 255 bytes, no control
// characters, no text codes (~r~, <b>).
inline std::string clean_name(std::string_view in, size_t cap = NAME_BYTES)
{
    std::string out;
    bool space = false;
    for (size_t i = 0; i < in.size();) {
        const auto c = static_cast<unsigned char>(in[i]);
        size_t n = c < 0x80 ? 1 : c >= 0xC2 && c <= 0xDF ? 2 : (c & 0xF0) == 0xE0 ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
        if (!n || i + n > in.size()) {
            ++i;
            continue;
        }
        uint32_t cp = n == 1 ? c : c & (0xFFu >> (n + 1));
        bool ok = true;
        for (size_t k = 1; k < n; ++k) {
            const auto t = static_cast<unsigned char>(in[i + k]);
            ok = ok && (t & 0xC0) == 0x80;
            cp = cp << 6 | (t & 0x3Fu);
        }
        ok = ok && !(n == 3 && cp < 0x800) && !(n == 4 && (cp < 0x10000 || cp > 0x10FFFF)) && !(cp >= 0xD800 && cp <= 0xDFFF);
        if (!ok) {
            ++i;
            continue;
        }
        if (cp <= 0x20 || (cp >= 0x7F && cp <= 0xA0)) {
            space = !out.empty();
            i += n;
            continue;
        }
        char one = cp == '~' ? '-' : cp == '<' ? '(' : cp == '>' ? ')' : 0;
        const size_t need = (space ? 1 : 0) + (one ? 1 : n);
        if (out.size() + need > cap)
            break;
        if (space)
            out += ' ';
        space = false;
        if (one)
            out += one;
        else
            out.append(in.substr(i, n));
        i += n;
    }
    return out.empty() ? "Imported clothes" : out;
}

// ---- what the save gets instead of an imported piece ---------------------------------------------------------------

struct Pair {
    uint32_t item = 0, state = 0;
    bool operator==(const Pair&) const = default;
};
// what the piece covers: Upper, Legs and Feet always need something in their place. Extra (glasses, hat, bag) and Outer
// (an open vest over something) are left out of the saved outfit.
enum class Part : uint32_t { Extra = 0, Upper, Legs, Feet, Outer };

// The pieces the guard looks for. It only grows; the game's save may run on any thread, so nothing here locks or allocates.
class SaveTable {
public:
    static constexpr uint32_t MAX = 1024;
    // the game's thread only. stand: what stands in (item 0: nothing known yet, the piece is left out)
    bool set(uint32_t item, Part part, Pair stand)
    {
        if (!item)
            return false;
        const uint32_t n = n_.load(std::memory_order_relaxed);
        uint32_t i = 0;
        while (i < n && s_[i].item.load(std::memory_order_relaxed) != item)
            ++i;
        if (i == MAX)
            return false;
        s_[i].part.store(uint32_t(part), std::memory_order_relaxed);
        s_[i].stand.store(uint64_t(stand.item) << 32 | stand.state, std::memory_order_relaxed);
        if (i == n) {
            s_[i].item.store(item, std::memory_order_relaxed);
            n_.store(n + 1, std::memory_order_release);
        }
        return true;
    }
    bool find(uint32_t item, Part& part, Pair& stand) const
    {
        const uint32_t n = n_.load(std::memory_order_acquire);
        for (uint32_t i = 0; i < n; ++i)
            if (s_[i].item.load(std::memory_order_relaxed) == item) {
                const uint64_t v = s_[i].stand.load(std::memory_order_relaxed);
                part = Part(s_[i].part.load(std::memory_order_relaxed));
                stand = {uint32_t(v >> 32), uint32_t(v)};
                return true;
            }
        return false;
    }
    uint32_t size() const { return n_.load(std::memory_order_acquire); }

private:
    struct Slot {
        std::atomic<uint32_t> item{0}, part{0};
        std::atomic<uint64_t> stand{0};
    };
    std::array<Slot, MAX> s_{};
    std::atomic<uint32_t> n_{0};
};

// Which game pieces cover the upper body / the legs, and a one-piece per lead for an outfit that has nothing on the legs.
// Built once before the guard goes in and never changed after that.
struct Cover {
    std::vector<uint32_t> upper, legs;  // sorted
    Pair one_piece[2];                  // Jason, Lucia; item 0: none known
    static bool in(const std::vector<uint32_t>& v, uint32_t h) { return std::binary_search(v.begin(), v.end(), h); }
};

// one outfit of the save that held imported pieces
struct SavedOutfit {
    static constexpr uint32_t OURS = 12, WITH = 80;
    uint32_t who = 0, key = 0, n_ours = 0, n_with = 0;
    Pair ours[OURS];      // {our item, what stands in for it; 0: left out}
    uint32_t with[WITH];  // the pieces the save holds
};
struct Patched {
    uint32_t outfits = 0, changed = 0, replaced = 0, left_out = 0;
    bool odd = false;  // the copy does not look like the one this was written for: that part is not touched
};

namespace raw {
inline bool sane(uintptr_t p, size_t align = 4) { return p >= 0x10000u && p < 0x7FFFFFFF0000ull && (p & (align - 1)) == 0; }
template <class T>
T get(uintptr_t a)
{
    T v;
    memcpy(&v, reinterpret_cast<const void*>(a), sizeof v);
    return v;
}
}  // namespace raw

// The game's save object keeps a private copy of the stored outfits (1.0.2.1, filled by 0x02882F40): records of 0x130 bytes,
// outfits of 0x30 bytes, pieces of 8 bytes. Only that copy is changed: a piece of ours becomes its stand-in, or is
// taken out. The caller guards it against a fault. on_change(const SavedOutfit&) for each outfit that held one.
template <class F>
Patched patch_copy(uintptr_t self, const SaveTable& table, const Cover& cover, F&& on_change)
{
    using raw::get;
    Patched out;
    const uint16_t records = get<uint16_t>(self + 0x18);
    const uintptr_t rec0 = get<uintptr_t>(self + 0x10);
    if (!records)
        return out;
    if (records > 4096 || !raw::sane(rec0, 8)) {
        out.odd = true;
        return out;
    }
    for (uint32_t r = 0; r < records; ++r) {
        const uintptr_t rec = rec0 + size_t(r) * 0x130;
        const uint32_t who = get<uint32_t>(rec);
        const uint16_t outfits = get<uint16_t>(rec + 0x18);
        const uintptr_t of0 = get<uintptr_t>(rec + 0x10);
        if (!outfits)
            continue;
        if (outfits > 1024 || !raw::sane(of0, 8)) {
            out.odd = true;
            continue;
        }
        for (uint32_t k = 0; k < outfits; ++k) {
            const uintptr_t of = of0 + size_t(k) * 0x30;
            const uint32_t room = get<uint32_t>(of + 0x08), count = get<uint32_t>(of + 0x0C);
            const uintptr_t pairs = get<uintptr_t>(of + 0x10);
            if (!count)
                continue;
            if (count > 256 || room < count || !raw::sane(pairs)) {
                out.odd = true;
                continue;
            }
            ++out.outfits;
            Pair p[256];
            memcpy(p, reinterpret_cast<const void*>(pairs), size_t(count) * sizeof(Pair));
            Part part[256];
            Pair stand[256];
            bool ours[256], any = false, upper = false, legs = false, own_upper = false;
            for (uint32_t i = 0; i < count; ++i) {
                ours[i] = table.find(p[i].item, part[i], stand[i]);
                any |= ours[i];
                upper |= !ours[i] && Cover::in(cover.upper, p[i].item);
                legs |= (!ours[i] && Cover::in(cover.legs, p[i].item)) || (ours[i] && part[i] == Part::Legs && stand[i].item);
                own_upper |= ours[i] && part[i] == Part::Upper;
            }
            if (!any)
                continue;
            SavedOutfit note;
            note.who = who, note.key = get<uint32_t>(of);
            const Pair one = who == WHO_LUCIA ? cover.one_piece[1] : who == WHO_JASON ? cover.one_piece[0] : Pair{};
            const std::array<Pair, 256> q = std::to_array(p);  // the outfit as the game wrote it; p is written again below
            uint32_t n = 0;
            for (uint32_t i = 0; i < count; ++i) {
                if (!ours[i]) {
                    p[n++] = q[i];
                    continue;
                }
                Pair s{};
                switch (part[i]) {
                case Part::Legs:
                case Part::Feet:
                    s = stand[i];
                    break;
                case Part::Outer:  // an open vest over something is left out; over nothing it was the top
                    if (upper || own_upper)
                        break;
                    [[fallthrough]];
                case Part::Upper:  // with nothing on the legs a one-piece stands in: the save never holds bare legs because of us
                    s = one.item && (!legs || !stand[i].item) ? one : stand[i];
                    upper = true;
                    break;
                case Part::Extra:
                    break;
                }
                bool twice = false;  // nothing goes into an outfit twice
                for (uint32_t j = 0; j < n && !twice; ++j)
                    twice = p[j].item == s.item;
                for (uint32_t j = i + 1; j < count && !twice; ++j)
                    twice = !ours[j] && q[j].item == s.item;
                if (note.n_ours < SavedOutfit::OURS)
                    note.ours[note.n_ours++] = {q[i].item, s.item};
                if (s.item && !twice) {
                    p[n++] = s;
                    ++out.replaced;
                } else
                    ++out.left_out;
            }
            for (uint32_t i = 0; i < n && note.n_with < SavedOutfit::WITH; ++i)
                note.with[note.n_with++] = p[i].item;
            memcpy(reinterpret_cast<void*>(pairs), p, size_t(n) * sizeof(Pair));
            memcpy(reinterpret_cast<void*>(of + 0x0C), &n, sizeof n);
            ++out.changed;
            on_change(static_cast<const SavedOutfit&>(note));
        }
    }
    return out;
}

// What one save replaced, from the game's save (any thread) to the mod's tick. A save that finds the last one still
// being read keeps its change of the copy and only its note is lost (a garment is then not put back on by itself).
class Handoff {
public:
    static constexpr uint32_t MAX = 32;
    struct Batch {
        uint32_t n = 0;
        Patched sum;
        SavedOutfit v[MAX];
    };
    Batch* begin()
    {
        int s = 0;
        if (!st_.compare_exchange_strong(s, 1) && !(s == 2 && st_.compare_exchange_strong(s, 1)))
            return nullptr;
        b_.n = 0, b_.sum = {};
        return &b_;
    }
    void end() { st_.store(2); }
    void drop() { st_.store(0); }  // instead of end(): the save's part could not be read to its end
    bool waiting() const { return st_.load(std::memory_order_acquire) == 2; }
    template <class F>
    bool take(F&& f)
    {
        int s = 2;
        if (!st_.compare_exchange_strong(s, 3))
            return false;
        const struct Free {  // (also when f throws)
            std::atomic<int>& st;
            ~Free() { st.store(0); }
        } free{st_};
        f(static_cast<const Batch&>(b_));
        return true;
    }

private:
    std::atomic<int> st_{0};  // 0 empty, 1 written, 2 ready, 3 read
    Batch b_;
};

// ---- what goes back on after a load ----------------------------------------------------------------------------------

// The outfits the last save changed, in plugins\modmee_game_wardrobe.txt. One line per outfit:
//   outfit <who> <key> ours <item>:<stand-in> ... with <item> ...
struct Memory {
    struct Outfit {
        uint32_t who = 0, key = 0;
        std::vector<Pair> ours;  // {our item, its stand-in; 0: left out}
        std::vector<uint32_t> with;
        bool due = true;  // not back on since the last load: not looked at yet, or other clothes are on now
        bool on = false;  // back on the body only: the game's stored outfit still has the stand-in
        bool told = false;  // the log has a line about the other clothes
    };
    static constexpr size_t MAX = 64;
    static constexpr const char* TITLE = "Modmee game wardrobe 1";
    std::vector<Outfit> v;

    static Outfit from(const SavedOutfit& s)
    {
        Outfit o;
        o.who = s.who, o.key = s.key, o.due = false;
        o.ours.assign(s.ours, s.ours + std::min(s.n_ours, SavedOutfit::OURS));
        o.with.assign(s.with, s.with + std::min(s.n_with, SavedOutfit::WITH));
        return o;
    }
    // a save was written: its changed outfits are the list now. That save holds the stand-in as an ordinary piece for an
    // outfit that is still due, or that is back on the body only: the first stays, the second as long as still(it) says the
    // garment is worn. true: the file has to be written.
    template <class F>
    bool saved(const std::vector<Outfit>& now, F&& still)
    {
        std::vector<Outfit> next;
        for (const auto& o : v)
            if (std::none_of(now.begin(), now.end(), [&](const Outfit& x) { return x.who == o.who && x.key == o.key; }) &&
                (o.due || (o.on && still(o))))
                next.push_back(o);
        next.insert(next.end(), now.begin(), now.end());
        if (next.size() > MAX)
            next.erase(next.begin(), next.end() - MAX);
        const bool changed = text(next) != text(v);
        v = std::move(next);
        return changed;
    }
    void loaded()
    {
        for (auto& o : v)
            o.due = true, o.on = o.told = false;
    }
    // that outfit, not back on yet since the last load or back on the body only
    Outfit* of(uint32_t who, uint32_t key)
    {
        for (auto& o : v)
            if ((o.due || o.on) && o.who == who && o.key == key)
                return &o;
        return nullptr;
    }
    // the stored outfit is the one that save wrote: every piece of it is there (the game may add some) and none of ours
    static bool same(const Outfit& o, const std::vector<uint32_t>& stored)
    {
        const auto has = [&](uint32_t h) { return std::find(stored.begin(), stored.end(), h) != stored.end(); };
        return !o.with.empty() && !o.ours.empty() && std::all_of(o.with.begin(), o.with.end(), has) &&
               std::none_of(o.ours.begin(), o.ours.end(), [&](const Pair& p) { return has(p.item); });
    }
    static std::string text(const std::vector<Outfit>& list)
    {
        std::string s = std::string(TITLE) + "\n";
        char b[40];
        for (const auto& o : list) {
            snprintf(b, sizeof b, "outfit %08x %08x ours", o.who, o.key);
            s += b;
            for (const auto& p : o.ours)
                snprintf(b, sizeof b, " %08x:%08x", p.item, p.state), s += b;
            s += " with";
            for (uint32_t h : o.with)
                snprintf(b, sizeof b, " %08x", h), s += b;
            s += "\n";
        }
        return s + "end\n";
    }
    std::string text() const { return text(v); }
    // a file that is not ours, cut off or changed by hand: the lines that can be read count, the rest is left out
    static std::vector<Outfit> parse(std::string_view t)
    {
        std::vector<Outfit> out;
        const auto word = [](std::string_view& l) {
            const size_t a = l.find_first_not_of(" \t\r");
            if (a == l.npos)
                return l = {}, std::string_view{};
            l.remove_prefix(a);
            const size_t e = std::min(l.find_first_of(" \t\r"), l.size());
            const auto w = l.substr(0, e);
            l.remove_prefix(e);
            return w;
        };
        const auto hex = [](std::string_view w, uint32_t& v) {
            if (w.empty() || w.size() > 8 || w.find_first_not_of("0123456789abcdefABCDEF") != w.npos)
                return false;
            v = 0;
            for (const char c : w)
                v = v << 4 | uint32_t(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
            return true;
        };
        bool titled = false;
        while (!t.empty() && out.size() < MAX) {
            const size_t e = std::min(t.find('\n'), t.size());
            std::string_view l = t.substr(0, e);
            t.remove_prefix(std::min(e + 1, t.size()));
            if (!titled) {
                while (!l.empty() && l.back() == '\r')
                    l.remove_suffix(1);
                if (l != TITLE)
                    return {};
                titled = true;
                continue;
            }
            if (word(l) != "outfit")
                continue;
            Outfit o;
            bool ok = hex(word(l), o.who) && hex(word(l), o.key) && word(l) == "ours", with = false;
            for (auto w = word(l); ok && !w.empty(); w = word(l)) {
                uint32_t a = 0, b = 0;
                if (w == "with" && !with)
                    with = true;
                else if (with)
                    ok = hex(w, a) && o.with.size() < SavedOutfit::WITH && (o.with.push_back(a), true);
                else {
                    const size_t c = w.find(':');
                    ok = c != w.npos && hex(w.substr(0, c), a) && hex(w.substr(c + 1), b) && a && o.ours.size() < SavedOutfit::OURS &&
                         (o.ours.push_back({a, b}), true);
                }
            }
            if (ok && with && !o.ours.empty() && !o.with.empty())
                out.push_back(std::move(o));
        }
        return out;
    }
};

// ---- the wardrobe menu's own lists -------------------------------------------------------------------------------------

// The items of one item set in menu order, each once. rd(address, out, bytes): false when it cannot be read. db: the
// game's item-set table (1.0.2.1: records +0x10 / count +0x18, 0x28 each; nodes 0x38 bytes; entries 0x18 bytes).
template <class Read>
bool set_items(Read&& rd, uintptr_t db, uint32_t set, std::vector<uint32_t>& out)
{
    out.clear();
    struct Block {
        uintptr_t p;
        uint16_t n, pad[3];
    };
    static_assert(sizeof(Block) == 16);
    const auto block = [&](uintptr_t a, Block& b) { return rd(a, &b, sizeof b) && b.n < 4096 && (!b.n || raw::sane(b.p, 8)); };
    Block recs{};
    if (!raw::sane(db, 8) || !block(db + 0x10, recs) || !recs.n)
        return false;
    std::vector<uint32_t> seen;
    const auto entries = [&](const Block& b) {
        std::vector<std::array<uint32_t, 6>> e(b.n);
        if (!b.n)
            return true;
        if (!rd(b.p, e.data(), e.size() * 0x18))
            return false;
        for (const auto& x : e)
            if (x[0])
                seen.push_back(x[0]);
        return seen.size() < 200000;
    };
    for (uint32_t i = 0; i < recs.n; ++i) {
        const uintptr_t rec = recs.p + size_t(i) * 0x28;
        uint32_t h = 0;
        if (!rd(rec, &h, sizeof h))
            return false;
        if (h != set)
            continue;
        Block kids{}, own{};
        if (!block(rec + 0x08, kids) || !block(rec + 0x18, own) || !entries(own))
            return false;
        struct Todo {
            uintptr_t p;
            int depth;
        };
        std::vector<Todo> todo;
        size_t budget = 65536;
        const auto push = [&](const Block& b, int depth) {
            std::vector<uintptr_t> p(b.n);
            if (b.n && !rd(b.p, p.data(), p.size() * 8))
                return false;
            for (size_t k = p.size(); k-- > 0;)  // the first child is looked at first
                if (raw::sane(p[k], 8))
                    todo.push_back({p[k], depth});
            return true;
        };
        if (!push(kids, 1))
            return false;
        while (!todo.empty()) {
            const Todo t = todo.back();
            todo.pop_back();
            if (!budget--)
                return false;
            Block c{}, e{};
            if (!block(t.p + 0x18, c) || !block(t.p + 0x28, e) || !entries(e) || (t.depth < 10 && !push(c, t.depth + 1)))
                return false;
        }
        std::vector<uint32_t> known;
        for (uint32_t x : seen) {
            const auto it = std::lower_bound(known.begin(), known.end(), x);
            if (it == known.end() || *it != x) {
                known.insert(it, x);
                out.push_back(x);
            }
        }
        return true;
    }
    return false;
}

// ---- one garment after the other into the wardrobe ---------------------------------------------------------------------

struct Garment {
    uint32_t item = 0;
    int lead = 0;  // 1 Jason, 2 Lucia
    std::string label;
    // filled on the way
    uint32_t place = 0, state = 0;
    Pair stand;
    uint32_t slot = 0;
    enum Step : uint8_t { Piece, StandIn, Record, Name, List, Own, Done, GivenUp } step = Piece;
    int tries = 0;
    double next = 0;
    std::string named, why, said;  // said: the reason in the log
    bool record = false;  // VISE knows the item: that lasts until the game closes
    bool again = false, told = false;  // told: its line is in the log
    std::vector<uint32_t> not_these;  // stand-ins that did not work
};

struct Env {
    enum Answer { Ok, NoSuch, Refused };  // NoSuch: the host has no such function; Refused: it has, and gave an error
    virtual ~Env() = default;
    virtual Answer native(uint64_t hash, const uint64_t* args, uint32_t n, int64_t& value) = 0;
    // the garment as a piece of the game's clothing list: 1 in (place and state filled), 0 later, -1 not possible, -2 no room
    virtual int piece(Garment& g, bool& added, std::string& why) = 0;
    // game items of that place from the lead's own wardrobe list. shared: the other lead's list has it too
    struct Stand {
        Pair p;
        bool shared = false;
    };
    virtual std::vector<Stand> stand_ins(int lead, uint32_t place) = 0;
    virtual bool in_wardrobe(int lead, uint32_t item) = 0;  // the item is in the lead's wardrobe list now
    virtual void chosen(const Garment& g) = 0;               // its stand-in is known (the save guard takes it over)
    virtual void log(const std::string& line) = 0;
    virtual std::string name_of(uint32_t) { return {}; }  // a game item's name, for the log
};

class Keeper {
public:
    enum Mode { Off, On, NoVise, Faulted };
    static constexpr double GAP = 0.1, AFTER_ADD = 1.5, AFTER_LOAD = 3, DELAYS[] = {2, 5, 10, 20, 40, 60};

    explicit Keeper(Env& env) : env_(env) {}
    Mode mode() const { return mode_; }
    bool settled() const { return settled_; }
    const std::vector<Garment>& garments() const { return v_; }
    const std::string& fault() const { return fault_; }

    void on(bool yes)
    {
        if (mode_ == Faulted || (mode_ == On) == yes)
            return;
        mode_ = yes ? On : Off;
        settled_ = false;
        if (yes)
            restart();
    }
    // does the host offer the functions at all? Each looks at the number of its arguments first: a call without any does
    // nothing and is answered with an error, a function the host does not know with another one.
    bool offered()
    {
        for (const uint64_t h : {uint64_t(ITEM_INFO_ADD), uint64_t(ITEM_SET_ADD_LIKE), uint64_t(WARDROBE_SLOT_OF), uint64_t(WARDROBE_GRANT_V)}) {
            int64_t r = 0;
            if (env_.native(h, nullptr, 0, r) == Env::NoSuch)
                return false;
        }
        return true;
    }
    // the saved garments, the newest first. Known ones keep where they are; a new label is only a new name. VISE cannot
    // take a row out again, so with more garments than the game has room for those that are in stay until the next start.
    void list(const std::vector<Garment>& now)
    {
        std::vector<Garment> next;
        int n[3] = {};
        for (int l = 1; l <= 2; ++l)
            over_[l] = total_[l] = 0;
        const auto known = [&](uint32_t item) { return std::find_if(v_.begin(), v_.end(), [&](const Garment& x) { return x.item == item; }); };
        const auto good = [](const Garment& g) { return g.item && (g.lead == 1 || g.lead == 2); };
        std::vector<uint32_t> once;
        for (const auto& g : now)
            if (good(g) && std::find(once.begin(), once.end(), g.item) == once.end()) {
                once.push_back(g.item);
                ++total_[g.lead];
                const auto it = known(g.item);
                n[g.lead] += it != v_.end() && it->record;
            }
        for (const auto& g : now) {
            if (!good(g) || std::any_of(next.begin(), next.end(), [&](const Garment& x) { return x.item == g.item; }))
                continue;
            const auto it = known(g.item);
            if (it == v_.end() || !it->record) {
                if (n[g.lead] >= cap_of(g.lead)) {
                    ++over_[g.lead];
                    continue;
                }
                ++n[g.lead];
            }
            if (it == v_.end()) {
                Garment x;
                x.item = g.item, x.lead = g.lead, x.label = clean_name(g.label);
                next.push_back(std::move(x));
                settled_ = false;
                continue;
            }
            Garment x = *it;
            x.label = clean_name(g.label);
            if (x.label != x.named && x.step > Garment::Name && x.step != Garment::GivenUp)
                x.step = Garment::Name, x.tries = 0, x.next = 0, settled_ = false;
            next.push_back(std::move(x));
        }
        for (const auto& g : v_)  // not saved any more: VISE cannot take the row out, so its name says so until the next start
            if (!g.named.empty() && std::none_of(next.begin(), next.end(), [&](const Garment& x) { return x.item == g.item; })) {
                gone_.push_back(g);
                settled_ = false;
            }
        std::erase_if(gone_, [&](const Garment& g) { return std::any_of(next.begin(), next.end(), [&](const Garment& x) { return x.item == g.item; }); });
        v_ = std::move(next);
    }
    // this one before the others (it is due on the body)
    void first(uint32_t item)
    {
        const auto it = std::find_if(v_.begin(), v_.end(), [&](const Garment& g) { return g.item == item; });
        if (it != v_.end())
            std::rotate(v_.begin(), it, it + 1);
    }
    // One call of the mod's tick, at most one step. epoch: a new number after each load and each reload of the game's tables.
    void tick(double now, int lead, uint64_t epoch)
    {
        if (mode_ != On || (settled_ && lead == lead_ && epoch == epoch_))
            return;
        if (lead != lead_ || epoch != epoch_) {
            lead_ = lead, epoch_ = epoch;
            restart();
            next_ = now + AFTER_LOAD;  // the game's wardrobe has changed hands by then
        }
        if (now < next_)
            return;
        next_ = now + GAP;
        if (!gone_.empty()) {
            const Garment g = gone_.back();
            gone_.pop_back();
            int64_t r = 0;
            const std::string s = clean_name(g.named, NAME_BYTES - 10) + " (removed)";
            const auto a = name(g.item, s, r);
            env_.log("'" + clean_name(g.named, 60) + "' (" + hex(g.item) + ") is removed: its row " +
                     (a == Env::Ok && r > 0 ? "says so" : "stays") + " until the game starts again");
            return;
        }
        Garment* g = nullptr;
        double soonest = 1e300;
        for (auto& x : v_) {
            if (x.lead != lead || x.step >= Garment::Done)
                continue;
            if (x.next <= now) {
                g = &x;
                break;
            }
            soonest = std::min(soonest, x.next);
        }
        if (g) {
            step(*g, now);
            return;
        }
        if (soonest < 1e300) {
            next_ = soonest;
            return;
        }
        settled_ = true;
        if (count(lead) || over_[lead]) {
            char b[160];
            snprintf(b, sizeof b, "%d of %d garment(s) of %s are in the game's wardrobe%s", count(lead, Garment::Done), total_[lead], lead == 2 ? "Lucia" : "Jason",
                     over_[lead] ? " (there is room for no more)" : "");
            if (said_ != b)
                env_.log(said_ = b);
        }
    }
    int total(int lead) const { return lead == 1 || lead == 2 ? total_[lead] : 0; }
    int count(int lead, int step = -1) const
    {
        return int(std::count_if(v_.begin(), v_.end(), [&](const Garment& g) { return g.lead == lead && (step < 0 || g.step == step); }));
    }
    // the line under the switch in F5
    std::string status(int lead) const
    {
        const char* who = lead == 2 ? "Lucia" : "Jason";
        if (mode_ == Faulted)
            return "Off until the game starts again: " + fault_ + ". Your saved garments are not touched.";
        if (mode_ == NoVise)
            return "Needs VISE 0.9.5 or newer.";
        if (lead != 1 && lead != 2)
            return "Shown for the lead you play.";
        const int all = total(lead), in = count(lead, Garment::Done), no = count(lead, Garment::GivenUp);
        std::string s;
        if (!all)
            s = std::string("No saved garment for ") + who + " yet. Import one under Custom clothing.";
        else {
            s = std::to_string(in) + " of " + std::to_string(all) + (all == 1 ? " garment" : " garments") + " in " + who + "'s wardrobe.";
            if (over_[lead])
                s += " There is room for " + std::to_string(cap_of(lead)) + "; the newest go in first when the game starts.";
            if (no)
                for (const auto& g : v_)
                    if (g.lead == lead && g.step == Garment::GivenUp && !g.why.empty()) {
                        s += " '" + clean_name(g.label, 40) + "' is not in: " + g.why + ".";
                        break;
                    }
            if (!no && !settled_ && in < all - over_[lead])
                s += " The rest follow while you play.";
        }
        return s;
    }

private:
    void restart()
    {
        settled_ = false;
        for (auto& g : v_) {
            g.step = Garment::Piece, g.tries = 0, g.next = 0, g.again = false, g.why.clear();
            if (!g.record)
                g.not_these.clear();
        }
    }
    void give_up(Garment& g, const std::string& why)
    {
        g.step = Garment::GivenUp, g.why = why;
        if (g.said != why)
            env_.log("'" + clean_name(g.label, 60) + "' (" + hex(g.item) + ") is not in the game's wardrobe: " + why);
        g.said = why;
    }
    // not ready: again later, slower each time, and then no more until the next load
    void wait(Garment& g, double now, const std::string& why)
    {
        if (g.tries >= int(std::size(DELAYS))) {
            give_up(g, why);
            return;
        }
        g.next = now + DELAYS[g.tries++];
    }
    static constexpr const char* NOT_TAKEN = "VISE did not take it (its list of 256 mod items may be full)";
    void go(Garment& g, Garment::Step s) { g.step = s, g.tries = 0, g.next = 0; }
    void fault(const char* what)
    {
        mode_ = Faulted;
        fault_ = std::string(what) + " failed inside the game";
        env_.log("OFF until the game starts again - " + fault_);
    }
    bool ask(uint64_t h, std::initializer_list<uint64_t> a, int64_t& r, bool& refused)
    {
        refused = false;
        r = 0;
        switch (env_.native(h, a.begin(), uint32_t(a.size()), r)) {
        case Env::Ok:
            return true;
        case Env::NoSuch:
            mode_ = NoVise;
            env_.log("off - this VISE does not have the functions (0.9.5 or newer has them)");
            return false;
        case Env::Refused:
            break;
        }
        refused = true;
        return true;
    }
    Env::Answer name(uint32_t item, const std::string& words, int64_t& r)
    {
        char b[NAME_BYTES + 1] = {};
        memcpy(b, words.data(), std::min(words.size(), NAME_BYTES));
        const uint64_t a[2] = {item, reinterpret_cast<uintptr_t>(b)};
        return env_.native(ITEM_SET_NAME, a, 2, r);
    }
    static std::string hex(uint32_t h)
    {
        char b[12];
        snprintf(b, sizeof b, "%08x", h);
        return b;
    }

    void step(Garment& g, double now)
    {
        int64_t r = 0;
        bool refused = false;
        switch (g.step) {
        case Garment::Piece: {
            std::string why;
            bool added = false;
            const int in = env_.piece(g, added, why);
            if (added)
                next_ = now + AFTER_ADD;
            if (in > 0)
                go(g, g.record ? Garment::Record : Garment::StandIn);
            else if (in == 0)
                wait(g, now, why.empty() ? "the game was not ready" : why);
            else {
                give_up(g, why.empty() ? "the game's list did not take it" : why);
                if (in == -2)  // no room: the others of this lead need not try
                    for (auto& x : v_)
                        if (x.lead == g.lead && x.step == Garment::Piece)
                            x.step = Garment::GivenUp, x.why = g.why;
            }
            return;
        }
        case Garment::StandIn: {
            // The best is an owned one that only this lead's list has. One of both lists would put the garment into the other
            // lead's menu too (without the item, so no row), one that is not owned borrows the slot of its category.
            const auto list = env_.stand_ins(g.lead, g.place);
            bool no_slot = false;
            for (int pass = 0; pass < 4; ++pass) {
                const bool want_owned = !(pass & 1), shared = pass >= 2;
                int looked = 0;
                for (const auto& s : list) {
                    if (s.shared != shared || !s.p.item || s.p.item == g.item ||
                        std::find(g.not_these.begin(), g.not_these.end(), s.p.item) != g.not_these.end())
                        continue;
                    if (++looked > (want_owned ? 48 : 8))
                        break;
                    if (want_owned && !(env_.native(WARDROBE_HAS_ITEM, std::array<uint64_t, 2>{0, s.p.item}.data(), 2, r) == Env::Ok && r == 1))
                        continue;
                    if (env_.native(ITEM_INFO_FIND, std::array<uint64_t, 1>{s.p.item}.data(), 1, r) == Env::Ok && !r)
                        continue;  // (a host without this function: _ITEM_INFO_ADD looks at the record itself)
                    if (!ask(WARDROBE_SLOT_OF, {s.p.item}, r, refused))
                        return;
                    if (refused || !uint32_t(r)) {
                        no_slot = true;
                        continue;
                    }
                    g.stand = s.p, g.slot = uint32_t(r);
                    env_.chosen(g);
                    go(g, Garment::Record);
                    return;
                }
            }
            wait(g, now, !g.not_these.empty() ? NOT_TAKEN : no_slot ? "nothing of this kind is owned yet" : "the wardrobe has no fitting place for it");
            return;
        }
        case Garment::Record:
            if (!ask(ITEM_INFO_ADD, {g.item, g.stand.item}, r, refused))
                return;
            if (refused || r != 1) {
                if (!g.record && g.tries == 2 && g.not_these.size() < 4) {  // perhaps this stand-in: the next one
                    g.not_these.push_back(g.stand.item);
                    go(g, Garment::StandIn);
                    return;
                }
                wait(g, now, NOT_TAKEN);
                return;
            }
            g.record = true;
            go(g, g.named == g.label ? Garment::List : Garment::Name);
            return;
        case Garment::Name: {
            const auto a = name(g.item, g.label, r);
            if (a == Env::Ok && r == -2) {
                fault("_ITEM_SET_NAME");
                return;
            }
            if (a == Env::Ok && r == -1) {
                wait(g, now, "VISE was not ready for its name");
                return;
            }
            if (a == Env::Ok && r == -3 && !g.again) {  // its record is gone: once more from there
                g.again = true, g.record = false;
                go(g, Garment::Record);
                return;
            }
            if (a == Env::Ok && r > 0) {
                if (!g.named.empty() && g.named != g.label)
                    env_.log("renamed '" + clean_name(g.named, 60) + "' to '" + clean_name(g.label, 60) + "' (" + hex(g.item) + ")");
                g.named = g.label;
            }
            else  // the row then shows the stand-in's name
                env_.log("'" + clean_name(g.label, 60) + "' (" + hex(g.item) + ") goes in without its name (VISE answered " +
                         (a == Env::Ok ? std::to_string(r) : a == Env::NoSuch ? std::string("that it has no names") : std::string("an error")) + ")");
            go(g, Garment::List);
            return;
        }
        case Garment::List:
            if (!ask(ITEM_SET_ADD_LIKE, {g.item, g.stand.item}, r, refused))
                return;
            if (!refused && r == -2) {
                fault("_ITEM_SET_ADD_LIKE");
                return;
            }
            if (refused || r < 0) {
                wait(g, now, "the wardrobe's lists were not ready");
                return;
            }
            if (r == 0 && !env_.in_wardrobe(g.lead, g.item)) {  // 0: it is in already, or no list has the stand-in any more
                give_up(g, "the wardrobe has no fitting place for it");
                return;
            }
            go(g, Garment::Own);
            return;
        case Garment::Own:
            if (!ask(WARDROBE_GRANT_V, {g.item, g.slot, 1, g.state}, r, refused))
                return;
            if (!refused && r == -6) {
                fault("_WARDROBE_GRANT_V");
                return;
            }
            if (!refused && (r == 0 || r == 1)) {
                go(g, Garment::Done);
                if (r == 0 || !g.told) {  // (looked at again after each black screen: no line for "still there")
                    char b[256];
                    std::string beside = env_.name_of(g.stand.item);  // (its row is right before this one's in the menu)
                    if (!beside.empty())
                        beside = " '" + clean_name(beside, 60) + "'";
                    snprintf(b, sizeof b, "listed '%s' (%08x) for %s like %08x%s, slot %08x, %s", clean_name(g.label, 60).c_str(), g.item, g.lead == 2 ? "Lucia" : "Jason",
                             g.stand.item, beside.c_str(), g.slot, r ? "owned already" : "added");
                    env_.log(b);
                }
                g.told = true;
                return;
            }
            if (!refused && r == -3 && !g.again) {
                g.again = true, g.record = false;
                go(g, Garment::Record);
                return;
            }
            if (!refused && (r == -4 || r == -5 || r == -7 || r == -11)) {
                give_up(g, "the game's wardrobe did not take it (" + std::to_string(r) + ")");
                return;
            }
            wait(g, now, "the game's wardrobe did not take it (" + (refused ? std::string("error") : std::to_string(r)) + ")");
            return;
        case Garment::Done:
        case Garment::GivenUp:
            return;
        }
    }

    Env& env_;
    std::vector<Garment> v_, gone_;
    Mode mode_ = Off;
    bool settled_ = false;
    int lead_ = -1, total_[3] = {}, over_[3] = {};
    uint64_t epoch_ = 0;
    double next_ = 0;
    std::string fault_, said_;
};

}  // namespace vw

// ------------------------------------------------------------------------------------------------
// dress_v2.inc - Compose the outfit for each character.
// modmee.ini dress_v2=0 (default): nothing here is used, the build dresses exactly as before. dress_v2=1: the new path.
//
// The design:
//  - One ordered layer stack -> one item list: BODY (the look's head, skin, body parts, appearance) -> ANATOMY (the body's
//    layers, anatomy.inc) -> WARDROBE (the set, per kind, and the game's garments the set leaves alone) -> EXTRA (ini adds).
//    A wardrobe or extra piece takes a place (slot) from an earlier layer's piece; a body part's place is never taken;
//    pieces that stack (jewellery, tattoos, makeup, nails) share places, and so do two pieces of the game's own outfit. The list keeps the order of the base (the game's) list, new pieces
//    after it in layer order, so an unchanged game outfit stays the same list (the gate leaves it as it is).
//  - Per-piece admission before a request: a child's piece never; a person's own piece only with its place known (live,
//    else the baked table people_slots.inc) and its owner in memory; a piece that needs the lower layers' content tag only
//    with the tag on; a piece the game refused lately not before its wait is over. A piece held out drops out ALONE.
//  - A request the game refuses at piece i: that piece is remembered as refused and the rest is asked for again (at most
//    six pieces dropped) - one piece never holds the whole outfit off. A body part refused: the outfit is not ours.
//  - The F5 copy and the played body get the SAME list from the same inputs: the composer's list for the played body is
//    kept (Memo) and is the copy's base; both are compared at the open and the close (Invariant, logged).
//  - The editor filters wardrobe and copied outfit choices before composition.
//    The All clothes setting permits other cuts, which may clip.
// The core (namespace dv2) is plain C++ with no game calls: tests/dress_v2.py compiles it offline.
// ------------------------------------------------------------------------------------------------
#include "appearance_slots.hpp"
namespace dv2 {
enum Layer : uint8_t { BODY = 0, ANATOMY = 1, WARDROBE = 2, EXTRA = 3, NLAYERS = 4 };
inline const char* layer_name(int l)
{
    static const char* const n[] = {"body", "anatomy", "wardrobe", "extra"};
    return l >= 0 && l < NLAYERS ? n[l] : "?";
}
// ---- the baked table (people_slots.inc)
using appearance_slots::baked_slot;
inline int baked_place_kind(uint32_t slot)
{
    if (!slot)
        return -1;
    for (const auto& p : ps::PLACES)
        if (p.slot == slot)
            return p.kind;
    return -1;
}
// ---- what the core asks of the game (plain function pointers; any may be null: then "no" / "not known")
struct Hooks {
    uint32_t (*slot)(uint32_t h) = nullptr;     // the place a piece takes (live, else baked; 0: not known)
    bool (*layers)(uint32_t,uint32_t) = nullptr;
    bool (*stack)(uint32_t h) = nullptr;        // several such pieces may share a place (jewellery, tattoos, makeup, nails)
    bool (*essential)(uint32_t h) = nullptr;    // a head or body part: never dropped, its place never taken
    bool (*child)(uint32_t h) = nullptr;        // anything of a child's: never
    uint64_t (*owner)(uint32_t h) = nullptr;    // a person's own piece: whose (0: the catalog's or the body's own)
    bool (*owner_in)(uint64_t model) = nullptr; // that owner's model is in memory now
    bool (*tagged)(uint32_t h) = nullptr;       // taken only while the lower layers' content tag is on
    bool (*tag_on)() = nullptr;                 // that tag is on now
    bool (*listed)(uint32_t h) = nullptr;       // the wardrobe has an entry with a kind for it (an appearance page can tell
                                                // the kind of a person's piece whose place no read knows)
};
inline bool same_item(const Item& a, const Item& b) { return a.h == b.h && a.v == b.v; }
inline bool has_h(const std::vector<Item>& v, uint32_t h)
{
    return std::any_of(v.begin(), v.end(), [&](const Item& i) { return i.h == h; });
}
// ---- the composer
struct Dropped {
    uint32_t h;
    const char* why;
};
struct Composed {
    std::vector<Item> items;
    std::vector<uint8_t> layer;    // per item
    std::vector<Dropped> dropped;  // what the stack left out, and why
    bool child = false;            // a child's body part: nothing is composed (fail-closed)
};
// layers[l]: the pieces of layer l in their own order; order: the base list whose order the result keeps (the game's)
inline Composed compose(const std::vector<Item> (&layers)[NLAYERS], const std::vector<Item>& order, const Hooks& k)
{
    struct E {
        Item i;
        int layer;
        bool on;
    };
    Composed out;
    std::vector<E> es;
    auto slot = [&](uint32_t h) { return k.slot ? k.slot(h) : 0u; };
    auto essential = [&](uint32_t h) { return k.essential && k.essential(h); };
    auto stack = [&](uint32_t h) { return k.stack && k.stack(h); };
    for (int l = 0; l < NLAYERS; ++l)
        for (const auto& i : layers[l]) {
            if (!i.h)
                continue;
            if (k.child && k.child(i.h)) {
                if (l == BODY || essential(i.h)) {
                    out.child = true;
                    out.dropped.push_back({i.h, "a child's body part: nothing composed"});
                    out.items.clear(), out.layer.clear();
                    return out;
                }
                out.dropped.push_back({i.h, "a child's piece"});
                continue;
            }
            // the same piece again: the later layer's variant, one entry
            auto same = std::find_if(es.begin(), es.end(), [&](const E& e) { return e.on && e.i.h == i.h; });
            if (same != es.end()) {
                same->i.v = i.v;
                same->layer = l;
                continue;
            }
            const uint32_t sl = slot(i.h);
            bool on = true;
            if (sl && l >= WARDROBE)  // (skin layers of the anatomy stack on the body: they take no place)
                for (auto& e : es) {
                    if (!e.on || e.layer >= l || slot(e.i.h) != sl)
                        continue;
                    if (stack(e.i.h) && stack(i.h))
                        continue;  // jewellery, tattoos, makeup, nails: several at once
                    if (has_h(order, e.i.h) && has_h(order, i.h))
                        continue;  // both in the base (the game's own outfit): the game wears them together
                    if (essential(e.i.h)) {
                        on = false;  // a body part's place is never taken
                        out.dropped.push_back({i.h, "would take a body part's place"});
                        break;
                    }
                    if (k.layers && k.layers(e.i.h,i.h)) continue;
                    e.on = false;
                    out.dropped.push_back({e.i.h, l == ANATOMY ? "place taken by the anatomy" : l == WARDROBE ? "place taken by the wardrobe" : "place taken by an extra"});
                }
            if (on)
                es.push_back({i, l, true});
        }
    std::vector<bool> used(es.size(), false);
    for (const auto& o : order)
        for (size_t j = 0; j < es.size(); ++j)
            if (!used[j] && es[j].on && es[j].i.h == o.h) {
                used[j] = true;
                out.items.push_back(es[j].i);
                out.layer.push_back(static_cast<uint8_t>(es[j].layer));
                break;
            }
    for (int l = 0; l < NLAYERS; ++l)
        for (size_t j = 0; j < es.size(); ++j)
            if (!used[j] && es[j].on && es[j].layer == l) {
                used[j] = true;
                out.items.push_back(es[j].i);
                out.layer.push_back(static_cast<uint8_t>(l));
            }
    return out;
}
// ---- refusal memory: a piece the game refused is left out for a while (1, 2, 4, 8, 16 min), then tried again once
struct Off {
    double until = 0;
    int n = 0;
};
struct Memory {
    std::map<uint32_t, Off> off;
    void refused(uint32_t h, double now)
    {
        Off& o = off[h];
        if (now < o.until)
            return;
        if (now > o.until + 120.0)
            o.n = 0;  // it went on in between
        o.until = now + 60.0 * (1 << std::min(o.n, 4));
        ++o.n;
    }
    bool usable(uint32_t h, double now) const
    {
        const auto it = off.find(h);
        return it == off.end() || now >= it->second.until;
    }
    void forget(uint32_t h) { off.erase(h); }
    void clear() { off.clear(); }
};
// ---- admission: which pieces of a list may go into a request now
enum Why : uint8_t { CHILD = 1, PLACE_UNKNOWN, OWNER_OUT, TAG_OFF, REFUSED };
inline const char* why_name(int w)
{
    switch (w) {
    case CHILD: return "a child's piece";
    case PLACE_UNKNOWN: return "its place is not known";
    case OWNER_OUT: return "its owner is not in memory";
    case TAG_OFF: return "its content tag is off";
    case REFUSED: return "the game refused it lately";
    default: return "?";
    }
}
struct Held {
    uint32_t h;
    int why;
};
struct Admitted {
    std::vector<Item> items;
    std::vector<Held> held;
    bool child = false;  // a child's body part: the list is not ours to give (empty)
};
// `worn`: what the body wears now - a piece on it is in memory whatever its owner (the game itself put it there)
inline Admitted admit(const std::vector<Item>& want, const std::vector<Item>& worn, const Hooks& k, const Memory& m, double now)
{
    Admitted a;
    for (const auto& i : want) {
        const bool body = k.essential && k.essential(i.h);
        int why = 0;
        if (k.child && k.child(i.h))
            why = CHILD;
        else if (body)
            why = 0;  // a body part always goes (without it this is not that body)
        else if (has_h(worn, i.h))
            why = 0;
        else if (const uint64_t o = k.owner ? k.owner(i.h) : 0; o && !(k.slot && k.slot(i.h)) && !(k.listed && k.listed(i.h)))
            why = PLACE_UNKNOWN;
        else if (o && k.owner_in && !k.owner_in(o))
            why = OWNER_OUT;
        else if (k.tagged && k.tagged(i.h) && !(k.tag_on && k.tag_on()))
            why = TAG_OFF;
        if (!why && !body && !has_h(worn, i.h) && !m.usable(i.h, now))
            why = REFUSED;
        if (why == CHILD && body) {
            a.child = true;
            a.items.clear();
            a.held.push_back({i.h, CHILD});
            return a;
        }
        if (why)
            a.held.push_back({i.h, why});
        else
            a.items.push_back(i);
    }
    return a;
}
// ---- a request that drops a refused piece and goes on: try(list, bad) returns >= 0 (made), or < 0 with bad = the index
// of the refused piece (bad >= size: not one piece's fault). A body part refused: no retry (the outfit is not ours).
template <class Try>
int make_dropping(std::vector<Item>& want, Try try_make, const Hooks& k, Memory& m, double now, std::vector<uint32_t>* dropped, int max_drop = 6)
{
    for (int n = 0;; ++n) {
        uint32_t bad = ~0u;
        const int r = try_make(want, bad);
        if (r >= 0 || bad >= want.size())
            return r;
        const uint32_t h = want[bad].h;
        if ((k.essential && k.essential(h)) || n >= max_drop || want.size() <= 1)
            return r;
        m.refused(h, now);
        if (dropped)
            dropped->push_back(h);
        want.erase(want.begin() + static_cast<long>(bad));
    }
}
// ---- the invariant: the F5 copy and the played body wear the same list
inline bool same_list(const std::vector<Item>& a, const std::vector<Item>& b)
{
    return a.size() == b.size() && std::is_permutation(a.begin(), a.end(), b.begin(), same_item);
}
inline std::string list_diff(const std::vector<Item>& copy, const std::vector<Item>& played)
{
    std::string c, p;
    char b[24];
    for (const auto& i : copy)
        if (!std::any_of(played.begin(), played.end(), [&](const Item& x) { return same_item(x, i); }))
            snprintf(b, sizeof b, "%08x:%08x ", i.h, i.v), c += b;
    for (const auto& i : played)
        if (!std::any_of(copy.begin(), copy.end(), [&](const Item& x) { return same_item(x, i); }))
            snprintf(b, sizeof b, "%08x:%08x ", i.h, i.v), p += b;
    return "only on the copy: " + (c.empty() ? std::string("none") : c) + "; only on the played one: " + (p.empty() ? std::string("none") : p);
}
// the composer's last list for one body, with what it was made from
struct Memo {
    std::vector<Item> items;
    uintptr_t actor = 0;
    uint32_t load = 0, set = 0;
    double at = -1e9;
    bool fresh(uintptr_t a, uint32_t l, uint32_t s) const { return !items.empty() && a && a == actor && l == load && s == set; }
};
// ---- Copy clothes: every clothing piece of the donor with a kind, for anyone (no sex filter); a child's never
struct ClothPick {
    std::map<int, std::vector<Item>> kinds;
    std::vector<std::pair<uint32_t, int>> skipped;  // piece, its kind (-1: none) - not a kind of the outfit pages
    int n = 0, cross = 0;                           // picked; of them made for the other body (GUESS: clipping)
};
struct ClothHooks {
    bool (*clothing)(uint32_t h) = nullptr;     // a piece of clothing (not the body, not appearance)
    bool (*child)(uint32_t h) = nullptr;
    int (*kind)(uint32_t h) = nullptr;          // wardrobe kind (-1: none known)
    bool (*outfit_kind)(int k) = nullptr;       // a kind of the outfit pages (clothes, shoes, accessories)
    int (*sex)(uint32_t h) = nullptr;           // the piece is made for: 1 men, 2 women, 0 anyone / not known
    Item (*pick)(const Item& worn) = nullptr;   // the wardrobe's own entry for it (a catalog piece for a kit part)
};
// body: 1 a woman's body, 2 a man's (wd_body_sex); 0 not known
inline ClothPick pick_clothes(const std::vector<Item>& donor, const ClothHooks& k, int body)
{
    ClothPick out;
    for (const auto& i : donor) {
        if (!i.h || (k.child && k.child(i.h)) || (k.clothing && !k.clothing(i.h)))
            continue;
        const int kind = k.kind ? k.kind(i.h) : -1;
        if (kind < 0 || !(k.outfit_kind && k.outfit_kind(kind))) {
            out.skipped.push_back({i.h, kind});
            continue;
        }
        const Item p = k.pick ? k.pick(i) : i;
        auto& v = out.kinds[kind];
        if (has_h(v, p.h))
            continue;
        v.push_back(p);
        ++out.n;
        const int s = k.sex ? k.sex(i.h) : 0;
        if (body && s && !((body == 2 && s == 1) || (body == 1 && s == 2)))
            ++out.cross;
    }
    return out;
}
}  // namespace dv2

#ifndef DV2_OFFLINE
// ---- early glue (before wear.inc / creator.inc): the switch, places and kinds with the baked table
bool dv2_on() { return g_cfg.dress_v2; }
// the place of a piece: the live one (wear.inc wd_slot), else the baked one (dress_v2=1 only)
uint32_t dv2_slot(uint32_t h)
{
    if (const uint32_t s = wd_slot(h))
        return s;
    return dv2_on() ? dv2::baked_slot(h) : 0u;
}
// the wardrobe kind of a piece: the live one (wear.inc wd_kind_of: the catalog, the live place map, the appearance
// pages), else the kind the dump gave its baked place (dress_v2=1 only)
int dv2_kind(uint32_t h)
{
    const int k = wd_kind_of(h);
    if (k >= 0 || !dv2_on())
        return k;
    return dv2::baked_place_kind(dv2::baked_slot(h));
}
// Copy clothes maps each piece to a wardrobe category, including body chains,
// no kind in the dump's classes: Alicia's f6d0a7fd), else Other for a piece the game files as clothing. -1: none (skin
// and face overlays stay the wearer's own).
int dv2_kind_any(uint32_t h)
{
    if (const int k = dv2_kind(h); k >= 0)
        return k;
    if (dv2_slot(h) == 0x30A19102u)
        return 22;
    return ol_clothing(h) ? 42 : -1;
}
#endif

// Pure outfit checks, also compiled by tests/test_story_body.cpp. The story heads are NOT in zt::HEADS.
// The human catalog maps 144e6ee3 and 1ffa54dc to the slot of the 581 loaded heads. 9b098d4e is
// another part altogether. Never infer a body from that piece, a tooth, a haircut, or an item count.
#include "appearance_slots.hpp"
#include "core/appearance.hpp"
#include "core/delivery.hpp"
namespace story_body {
constexpr uint32_t face = 0xea24b45e, head = 0x378ad10c, upper = 0x3817131d, lower = 0x44925bfd;
constexpr uint32_t hair = 0x864b03ae, colour = 0x83bc550a, base = 0x44e21c90;
struct Part {
    uint32_t h, place, variant = base;
};
// 1.0.2.1 fresh outfits, excluding the five garments/accessories from each. Deliberately independent
// of the current save, the editor's "before", and g_lucia_ident (which learns from the played body).
// 12-07 19:20:29 Lucia, 12-11 14:59:49 fresh Jason. Catalog 0, record +0x18, as in wd_slots_tick.
constexpr Part lucia[] = {
    {0xadb206b7,0xf87ba513}, {0x9b098d4e,face}, {0x144e6ee3,head}, {0x9a20772d,0x96edae5c},
    {0x343c3d48,0x9d283797}, {0x07d27af3,lower}, {0x492eee75,upper}, {0x2e50b2e8,0x7c50ad43},
    {0x20b0fcc8,0xea89141b}, {0x117d2b10,0x089f5a97}, {0x09ee558b,0x56b9e6b8}, {0x3556a951,0xdafc38d7},
    {0xc59b1098,0x7def79ea}, {0x5305781b,0x83a664e7}, {0x9d40f390,0x1e047664}, {0x776b20b8,0xbc5d1108},
    {0x72c83830,0xbb5a1e47}, {0x9df06b83,0x0458b227}, {0xc4a50ff5,0x560bfb65}, {0x1058a252,0xa228cc57},
    {0x5ba5864b,0xc8bc4e01}, {0x49400ca6,0xdc6b933b}, {0x446b58a5,0x88f6a116}, {0x02b84ee7,hair}, {0xafa8b4c2,colour}
};
constexpr Part jason[] = {
    {0x6324c736,hair}, {0x025f155a,0x7c50ad43}, {0x5d08bce5,0x83a664e7}, {0xc8c73da0,0x904bb7ce},
    {0xbf43d9dd,0xf87ba513}, {0x90355d25,face}, {0x9bb292b4,0x96edae5c}, {0x1ffa54dc,head},
    {0xb9bab173,upper}, {0x25789079,lower}, {0xb543c553,0x5a52cdb7}, {0x32fe9e34,0x533a38d4},
    {0xb2024167,0x775184b7}, {0x8595c4c1,0x1e047664}, {0xbdbfef4d,0xbc5d1108}, {0xbb795106,0xc551e613},
    {0x38c92bd2,0x926f8865}, {0xaf03009b,0x0efe3892}, {0xaf85056d,0xc23fb388}, {0x9b355f82,0x56b9e6b8},
    {0x0a10293e,0xdafc38d7}, {0x97cea2b6,0x7def79ea}, {0x55a08b23,0x2b7f9bc8}, {0x879757f2,0xea89141b},
    {0x1aa4451f,0xbb5a1e47}, {0x404369b4,0x7b51b7c8}, {0x4763f298,0x4db1720b}, {0x7d49e472,0x2a7a13a4,0x339ebdba},
    {0x76978833,0x8c8f5410}, {0x8580b9d6,0x44d2709f}, {0xca00e972,colour}, {0xb0d52151,0x435c1aa9}
};
uint32_t place(uint32_t h)
{
    if (const auto sl = wd_slot(h))
        return sl;
    for (const auto& p : lucia)
        if (p.h == h) return p.place;
    for (const auto& p : jason)
        if (p.h == h) return p.place;
    if (h == 0xc3705dc9) return hair;  // fresh editor Lucia also uses this cut
    if (in(zt::HEADS, h)) return head;
    if (in(zt::BODY_UPPER, h)) return upper;
    if (in(zt::BODY_LOWER, h)) return lower;
    return 0;
}
bool essential(uint32_t sl) { return sl == face || sl == head || sl == upper || sl == lower; }
// A majority of matching accessories cannot confirm an NPC model.
// Only require parts present in the source itself.
bool retains_listed_meshes(const std::vector<Item>& source, const std::vector<Item>& equipped)
{
    for (const auto& i : source) {
        if (!in(zt::HEADS,i.h) && !in(zt::BODY_UPPER,i.h) && !in(zt::BODY_LOWER,i.h)) continue;
        if (!contains(equipped,i.h)) return false;
    }
    return true;
}
// NPC composition only. Live slots can be absent before streaming and
// the generic mesh lists omit some adult heads. Never use a slot fallback
// to grant ownership of a story actor or authorize a repair.
uint32_t model_slot(uint32_t h)
{
    const auto slot=place(h);
    return slot ? slot : appearance_slots::baked_slot(h);
}
bool retains_model(const std::vector<Item>& source, const std::vector<Item>& equipped)
{
    if (!retains_listed_meshes(source,equipped)) return false;
    // A later head can hide an earlier one. Compare effective identities.
    // The delivery path separately checks the user's requested variants.
    auto resolve=[](const std::vector<Item>& row) {
        struct Parts { uint32_t h=0,f=0,u=0,l=0; } out;
        for (const auto& i:row) switch (model_slot(i.h)) {
            case head: out.h=i.h; break;
            case face: out.f=i.h; break;
            case upper: out.u=i.h; break;
            case lower: out.l=i.h; break;
        }
        return out;
    };
    const auto a=resolve(source), b=resolve(equipped);
    return (!a.h || a.h==b.h) && (!a.f || a.f==b.f) &&
           (!a.u || a.u==b.u) && (!a.l || a.l==b.l);
}
// A mirror may contain shared accessories or a selected look. Only the
// other protagonist's actual anatomy is disqualifying, even under a later item.
bool foreign_anatomy(uint32_t who, const std::vector<Item>& items)
{
    const auto includes = [&](const auto& parts) {
        for (const auto& p : parts)
            if (essential(p.place) && contains(items, p.h)) return true;
        return false;
    };
    return who == PERSCHAR_LUCIA ? includes(jason) : who == 0x072b3ff4 && includes(lucia);
}
struct Seen {
    Item f{}, h{}, u{}, l{};
    bool has_lucia = false, has_jason = false;
    bool mixed(uint32_t who) const {
        return (who == PERSCHAR_LUCIA && has_jason) || (who == 0x072b3ff4 && has_lucia);
    }
};
// During a switch the new player handle can still report parts of the previous body.
// Count every identity piece, even one hidden by a later item in the same slot.
// Clothes and salon choices are independent of the story character.
template<size_t N> bool identity_piece(const Part (&parts)[N], uint32_t h)
{
    for (const auto& p : parts)
        if (p.h == h) return p.place != hair && p.place != colour;
    return false;
}
Seen inspect(const std::vector<Item>& items)
{
    Seen s;
    for (const Item& i : items) {  // last piece wins a place
        s.has_lucia = s.has_lucia || identity_piece(lucia, i.h);
        s.has_jason = s.has_jason || identity_piece(jason, i.h);
        switch (place(i.h)) {
        case face: s.f = i; break;
        case head: s.h = i; break;
        case upper: s.u = i; break;
        case lower: s.l = i; break;
        }
    }
    return s;
}
// LinkoArts (fork): a whole other person is worn, put on by another mod: their head, torso and legs, nothing of the
// other protagonist's anatomy. The people of the world share teeth, eye caps and lash colours with Lucia or Jason, so
// such a body reads as mixed() without being a half-done switch.
bool other_person(uint32_t who, const std::vector<Item>& items)
{
    const auto s = inspect(items);
    return s.h.h && s.u.h && s.l.h && s.h.h != (who == PERSCHAR_LUCIA ? 0x144e6ee3u : 0x1ffa54dcu) &&
           !foreign_anatomy(who, items);
}
// Two adult source outfits have a torso but no leg mesh. Exact matches
// from complete cached bodies with the same torso and variant (28/28,
// 22/22). Only complete the selected look, never a native or saved body.
bool complete_lower(uint64_t model, std::vector<Item>& items)
{
    const uint32_t torso = model == 0x3f6f7ec69874889aULL ? 0x733367a8u :
                           model == 0x7836e06db44b1c9aULL ? 0x8c352341u : 0;
    if (!torso || items.size() >= 255) return false;
    const uint32_t legs = torso == 0x733367a8u ? 0x53a75c53u : 0x6326fdcbu;
    if (!in(zt::BODY_LOWER,legs) || in(zt::CHILD_ITEMS,legs) || place(legs) != lower) return false;
    bool found = false;
    for (const auto& i : items) {
        if (in(zt::CHILD_ITEMS,i.h) || place(i.h)==lower || in(zt::BODY_LOWER,i.h)) return false;
        if (place(i.h)!=upper) continue;
        if (found || i.h != torso || i.v != base) return false;
        found = true;
    }
    if (!found) return false;
    items.push_back({legs,base});
    return true;
}
bool own(uint32_t who, const Seen& s)
{
    if (s.mixed(who)) return false;
    if (s.h.v != base || s.u.v != base || s.l.v != base) return false;
    if (who == PERSCHAR_LUCIA)
        return s.h.h == 0x144e6ee3 && s.u.h == 0x492eee75 && s.l.h == 0x07d27af3 && s.f == Item{0x9b098d4e,base};
    return who == 0x072b3ff4 && s.h.h == 0x1ffa54dc && s.u.h == 0xb9bab173 && s.l.h == 0x25789079 &&
           s.f.h == 0x90355d25 && (s.f.v == base || s.f.v == 0x6fa34840 || s.f.v == 0xb8ccc339);
}
// Fitness is part of the live appearance. Never replace it with the kit
// worn on the day the default tables were captured. A donor, conflicting
// slots or incomplete anatomy cannot supply a new story kit.
constexpr uint32_t shape_slot=0x1e047664;
// Freeze the effective single-slot details of the composed request. A
// successful identity check alone says nothing about dye, eyes or shape.
// The field historically called "face" is the eyes slot in the catalogue.
// Clothing, stacked decorations and unrequested slots are independent.
struct LookProof {
    using Value=modmee::Appearance<Item>;
    Value value;
    static LookProof from(const std::vector<Item>& row) {
        return {Value::resolve(row,[](Item item) {
            using modmee::Layer;
            const auto live=place(item.h);
            switch (live ? live : appearance_slots::baked_slot(item.h)) {
            case face: return Layer::Eyes;
            case head: return Layer::Head;
            case upper: return Layer::Upper;
            case lower: return Layer::Lower;
            case hair: return Layer::Hair;
            case colour: return Layer::Dye;
            case shape_slot: return Layer::Shape;
            default: return Layer::Other;
            }
        })};
    }
    const char* mismatch(const std::vector<Item>& row) const {
        return modmee::label(value.difference(from(row).value));
    }
};
bool keep_shape(uint32_t who,const std::vector<Item>& source,std::vector<Item>& out)
{
    if (!own(who,inspect(source)) || !own(who,inspect(out))) return false;
    const Item* shape=nullptr;
    for (const auto& i:source) if (place(i.h)==shape_slot) {
        if (shape || !i.h || in(zt::CHILD_ITEMS,i.h)) return false;
        shape=&i;
    }
    if (!shape) return false;
    Item* dst=nullptr;
    for (auto& i:out) if (place(i.h)==shape_slot) {
        if (dst) return false;
        dst=&i;
    }
    if (!dst) return false;
    *dst=*shape;
    return true;
}
// A very specific damaged base can be hidden underneath a complete, selected whole look.
// Require story remnants as well as three empty slots. A clothing-only delta, a bare head,
// a deliberate NPC look or one missing salon item is insufficient evidence to clear a choice.
bool stripped(uint32_t who, const std::vector<Item>& items)
{
    const auto s = inspect(items);
    if (s.h.h || s.u.h || s.l.h || items.size() < 8) return false;
    if (who == PERSCHAR_LUCIA)
        return contains(items, 0x9a20772d) && contains(items, 0x343c3d48) && contains(items, 0x9d40f390);
    return who == 0x072b3ff4 && contains(items, 0x9bb292b4) && contains(items, 0xbf43d9dd) && contains(items, 0x8595c4c1);
}
// hollow_fix (12-19, worker uo5s, ROOT-CAUSE.md in hollow-mission-1219): modmee.ini hollow_fix, set by plugin.cpp.
// 0 = live/main 9f6e152 behaviour, 1 = hollow() detection + completion (also in a cut: GUESS H-CUT) + the played one's
// record rebuild (default), 2 = also the GUESS variants H-OFF (the record check with dress_gate=0) and H-REC2 (the
// unplayed one's stored record); 2 exists in the private build only (the public parser caps it at 1).
inline int g_hollow_fix = 1;
// modmee.ini hollow_cut (GUESS H-CUT, T-H3; private build only, OFF by default): true = the world copy's fill also during a
// cut; false = at the cut's end (an edge). The public build never sets it.
inline bool g_hollow_cut = false;
// The story character's own pieces that are neither anatomy nor salon choices (teeth, join, brows, shape and so on).
template<size_t N> int own_marks(const Part (&parts)[N], const std::vector<Item>& items)
{
    int n = 0;
    for (const auto& p : parts)
        if (!essential(p.place) && p.place != hair && p.place != colour && contains(items, p.h)) ++n;
    return n;
}
// hollow_fix (c): a story outfit the game left without its anatomy - no head, no torso, no legs, and no eyes (or the
// character's own): the same empty places as stripped(). Unlike stripped() it needs no stock remnant: #54 (0.31.19, 09:33:26 actor 4,
// 09:38:41 actor 10, 09:50:31 actor 30) logged stripped=0 on a hollow Lucia because a whole look had replaced her shape
// piece 9d40f390 (that 35-piece row: stripped=0, hollow=1, 14 own pieces). Evidence that this is the story outfit itself:
// at least two of the character's own non-anatomy pieces and nothing of the other lead (a switch read). Still refused: a
// list under 8 pieces (streaming), an empty or child item, a bare head (it keeps its torso and legs), any torso or legs
// (also the character's own: a row that keeps its legs stays with WorldGap and the played repair, which first ask the
// appearance record whether it supplies the missing places), a piece the baked people catalogue knows as a head, torso
// or legs (a head the live catalogue misses).
// look: the selected look, if any. A row that still holds every non-garment piece of that look is the look worn as
// chosen, never hollow; a look with no head either catalogue can see cannot be judged at all (refused).
// hollow_no: the reason for a no in a few words, for the log (#40's logs had hollow=0 and no reason); nullptr: it is hollow.
const char* hollow_no(uint32_t who, const std::vector<Item>& items, const std::vector<Item>* look = nullptr)
{
    if (who != PERSCHAR_LUCIA && who != 0x072b3ff4) return "not Lucia or Jason";
    if (items.size() < 8 || items.size() > 255) return "too few or too many pieces";
    for (const auto& i : items) {
        if (!i.h) return "an empty piece";
        if (in(zt::CHILD_ITEMS, i.h)) return "a child's piece";
        const auto baked = appearance_slots::baked_slot(i.h);
        if (baked == head || baked == upper || baked == lower) return "a head, torso or legs of the people list";
    }
    const auto s = inspect(items);
    if (s.mixed(who)) return "pieces of both leads";
    if (s.h.h || s.u.h || s.l.h) return "a head, torso or legs";
    const bool lucia_ = who == PERSCHAR_LUCIA;
    if (s.f.h && (lucia_ ? !(s.f == Item{0x9b098d4e, base})
                         : s.f.h != 0x90355d25 || (s.f.v != base && s.f.v != 0x6fa34840 && s.f.v != 0xb8ccc339)))
        return "somebody else's eyes";
    if ((lucia_ ? own_marks(lucia, items) : own_marks(jason, items)) < 2) return "fewer than two own pieces";
    if (look && !look->empty()) {
        if (std::none_of(look->begin(), look->end(), [](const Item& i) { return model_slot(i.h) == head; }))
            return "the chosen look has no known head";
        if (std::all_of(look->begin(), look->end(), [&](const Item& i) {
                return is_wearable(i.h) || std::find(items.begin(), items.end(), i) != items.end();
            })) return "the look as chosen";
    }
    return nullptr;
}
bool hollow(uint32_t who, const std::vector<Item>& items, const std::vector<Item>* look = nullptr)
{
    return !hollow_no(who, items, look);
}
// both_leads (0.42.0, #40), modmee.ini both_leads: a list with no eyes, head, torso or legs at all and pieces of BOTH leads.
// CopyAppearance::damaged (dressgate.inc) knows it as damage of the appearance the game keeps in the save, and #40's log
// (0.41.0) shows it: "copy repair: d058819f stored appearance 25, wardrobe 4" is written for such a record only, and every
// cutscene and load then had a Lucia of 25 + 4 = 29 pieces with none of the four places, for the whole session. hollow() and
// the record's own check refused it, because a list read during a switch can hold both leads' pieces too. That read has a
// head and a body, or is gone at the next look; this one is asked for twice, seconds apart, by everybody who acts on it.
// false: as before 0.42.0, never touched.
inline bool g_both_leads = true;
bool both_leads(uint32_t who, const std::vector<Item>& items)
{
    if (!g_both_leads || g_hollow_fix <= 0 || (who != PERSCHAR_LUCIA && who != 0x072b3ff4) || items.size() < 8 ||
        items.size() > 255) return false;
    for (const auto& i : items)
        if (!i.h || in(zt::CHILD_ITEMS, i.h) || essential(appearance_slots::baked_slot(i.h))) return false;
    const auto s = inspect(items);
    return s.has_lucia && s.has_jason && !s.f.h && !s.h.h && !s.u.h && !s.l.h;
}
// The stock (1.0.2.1 fresh) piece of a place, {} if the table has none.
Item stock_item(uint32_t who, uint32_t sl)
{
    const auto find = [&](const auto& parts) {
        for (const Part& p : parts)
            if (p.place == sl) return Item{p.h, p.variant};
        return Item{};
    };
    return who == PERSCHAR_LUCIA ? find(lucia) : who == 0x072b3ff4 ? find(jason) : Item{};
}
// The body checks of the repair paths: the old strict test, or (hollow_fix >= 1) hollow().
bool bodyless(uint32_t who, const std::vector<Item>& items, const std::vector<Item>* look = nullptr)
{
    return stripped(who, items) || (g_hollow_fix > 0 && hollow(who, items, look));
}
// hollow_fix (b): the row with only its missing anatomy added at the end - every garment, variant and order kept, nothing
// removed. look (the selected look, or null): used only when no anatomy at all is left, so a partial own body is never
// mixed with a donor's. Its eyes and head go in, its torso and legs too when the look carries body meshes (else the
// character's own), plus its other non-garment pieces the row lacks whose place is free (lashes, make-up). Without a
// look, or when the look has no catalogued head (or torso/legs with meshes), the stock pieces of the missing places, in
// the order of the stock table (as WorldGap adds them). clothing: the caller's garment test (gt_preview_piece).
// {} when the row is not hollow or the result is not a whole body.
template<class Clothing>
std::vector<Item> fill(uint32_t who, const std::vector<Item>& row, const std::vector<Item>* look, bool meshes, Clothing clothing)
{
    if (!hollow(who, row, look)) return {};
    const bool lucia_ = who == PERSCHAR_LUCIA;
    const auto s = inspect(row);
    const auto has_place = [](const std::vector<Item>& v, uint32_t sl) {
        return std::any_of(v.begin(), v.end(), [&](const Item& i) { return place(i.h) == sl; });
    };
    // The stock pieces of the places in `want` that `v` lacks, in stock-table order.
    const auto add_stock = [&](std::vector<Item>& v, std::initializer_list<uint32_t> want) {
        const auto add = [&](const auto& parts) {
            for (const Part& p : parts)
                if (std::find(want.begin(), want.end(), p.place) != want.end() && !has_place(v, p.place))
                    v.push_back({p.h, p.variant});
        };
        if (lucia_) add(lucia); else add(jason);
    };
    if (look && !look->empty() && !s.f.h && !s.h.h && !s.u.h && !s.l.h) {
        const auto ref = inspect(*look);
        if (ref.h.h && (!meshes || (ref.u.h && ref.l.h)) && !ref.mixed(who)) {
            auto with = row;
            bool ok = true;
            for (const auto& i : *look) {
                if (!i.h || in(zt::CHILD_ITEMS, i.h) || (lucia_ ? identity_piece(jason, i.h) : identity_piece(lucia, i.h))) {
                    ok = false;
                    break;
                }
                if (is_wearable(i.h) || clothing(i) || contains(with, i.h)) continue;
                const auto sl = place(i.h);
                if (essential(sl)) {
                    if (!meshes && (sl == upper || sl == lower)) continue;
                } else if (sl && has_place(with, sl))
                    continue;
                with.push_back(i);
            }
            if (ok && !meshes) add_stock(with, {upper, lower});
            const auto got = inspect(with);
            if (ok && with.size() <= 255 && got.h == ref.h && (!ref.f.h || got.f == ref.f) && !got.mixed(who) &&
                (meshes ? got.u == ref.u && got.l == ref.l : got.u == stock_item(who, upper) && got.l == stock_item(who, lower)))
                return with;
        }
    }
    auto out = row;
    add_stock(out, {face, head, upper, lower});
    if (out.size() > 255 || !own(who, inspect(out))) return {};
    return out;
}
// hollow_fix (a): a stored appearance record with the character's own anatomy - its face (eyes), head, torso and legs
// (also one only the baked people catalogue knows as such) give way to the stock pieces, appended in stock-table order;
// every other piece stays in order and variant (lashes, make-up, shape, salon hair, teeth). look (the chosen whole look
// the record holds): the look's own non-garment pieces go too (its hair, lashes, make-up, a head private to its model),
// and the character's stock piece of each place they held comes in after the anatomy, so the record does not keep the
// look's person's hair or make-up when the look is turned off or Modmee is removed (review 12-19, finding 4). {} for a
// list with the other lead's identity pieces (a switch read), an empty or child item, over 255 pieces, or no whole own
// body after it.
std::vector<Item> own_anatomy(uint32_t who, const std::vector<Item>& items, const std::vector<Item>* look = nullptr)
{
    if ((who != PERSCHAR_LUCIA && who != 0x072b3ff4) || items.empty() || items.size() > 255) return {};
    std::vector<Item> out;
    std::vector<uint32_t> vacated;  // places a look piece held
    for (const auto& i : items) {
        if (!i.h || in(zt::CHILD_ITEMS, i.h)) return {};
        if (who == PERSCHAR_LUCIA ? identity_piece(jason, i.h) : identity_piece(lucia, i.h)) return {};
        const auto baked = appearance_slots::baked_slot(i.h);
        if (essential(place(i.h)) || essential(baked)) continue;
        if (look && !is_wearable(i.h) && std::any_of(look->begin(), look->end(), [&](const Item& x) { return x.h == i.h; })) {
            if (const auto sl = place(i.h)) vacated.push_back(sl);
            continue;
        }
        out.push_back(i);
    }
    const auto add = [&](const auto& parts) {
        for (const Part& p : parts)
            if (essential(p.place) ||
                (std::find(vacated.begin(), vacated.end(), p.place) != vacated.end() &&
                 std::none_of(out.begin(), out.end(), [&](const Item& x) { return place(x.h) == p.place; })))
                out.push_back({p.h, p.variant});
    };
    if (who == PERSCHAR_LUCIA) add(lucia); else add(jason);
    if (out.size() > 255 || !own(who, inspect(out))) return {};
    return out;
}
// The other lead's pieces on `who` are only what a look brought along: each stands in the look, state and all, and none is a
// face, head, torso or legs. (A body read in the middle of a change of character shows more of the other lead than that.)
bool brought_by(uint32_t who, const std::vector<Item>& items, const std::vector<Item>& look)
{
    const auto only = [&](const auto& other) {
        for (const auto& i : items)
            for (const auto& p : other) {
                if (i.h != p.h || p.place == hair || p.place == colour) continue;
                if (essential(p.place) || std::find(look.begin(), look.end(), i) == look.end())
                    return false;
            }
        return true;
    };
    return who == PERSCHAR_LUCIA ? only(jason) : only(lucia);
}
// An intentional look can have a head private to its model (not in the catalog). In that case
// insist on the same private pieces as the selected source, never accept just a handful of clothes.
bool selected_parts(const Seen& s, const std::vector<Item>& items, const std::vector<Item>& source, bool meshes, uint32_t who, bool omitted_head)
{
    // A fresh story outfit also contains shared NPC accessories. Never allow the
    // other protagonist's face, head or body, including parts hidden by a later
    // item. Every other overlap needs the exact variant in this selected source.
    if (s.mixed(who) && !brought_by(who, items, source)) return false;
    Seen ref = inspect(source);
    if (!meshes) {
        ref.u = {who == PERSCHAR_LUCIA ? 0x492eee75u : 0xb9bab173u, base};
        ref.l = {who == PERSCHAR_LUCIA ? 0x07d27af3u : 0x25789079u, base};
    }
    if (!ref.u.h || !ref.l.h || !(s.u == ref.u && s.l == ref.l)) return false;
    if (omitted_head)
        return !s.h.h && !s.f.h && ref.h.h && meshes && in(zt::HEADS, ref.h.h) &&
               !identity_piece(lucia, ref.h.h) && !identity_piece(jason, ref.h.h) &&
               !in(zt::CHILD_ITEMS, ref.h.h);
    if (ref.h.h) return s.h == ref.h;
    int n = 0;
    for (const auto& i : source)
        if (!place(i.h) && !is_wearable(i.h) && !in(zt::APPEAR, i.h) &&
            std::find(items.begin(), items.end(), i) != items.end() && ++n >= 2)
            return true;
    return false;
}
bool selected(const Seen& s, const std::vector<Item>& items, const std::vector<Item>& source, bool meshes, uint32_t who)
{
    return selected_parts(s, items, source, meshes, who, false);
}
// Only authorizes replacing what is already worn. Never use this proof for
// an incoming collection, learning defaults or accepting a character switch.
struct WornLook {
    uintptr_t actor = 0;
    uint32_t load = 0;
    double visit = 0;
    std::vector<Item> source;

    bool may_replace(uintptr_t body, uint32_t generation, double preview,
                     const std::vector<Item>& worn, const std::vector<Item>& incoming, bool meshes)
    {
        if (!body || worn.empty()) return false;
        if (actor != body || load != generation || visit != preview) {
            actor = body;
            load = generation;
            visit = preview;
            source.clear();
        }
        const auto seen = inspect(worn);
        if (!seen.mixed(PERSCHAR_LUCIA)) {
            source.clear();
            return true;
        }
        // Shared pieces need an exact match against a verified donor on
        // this actor. selected also rejects hidden foreign anatomy.
        if (selected(seen, worn, incoming, meshes, PERSCHAR_LUCIA)) {
            if (source != incoming) source = incoming;
            return true;
        }
        return !source.empty() && selected(seen, worn, source, meshes, PERSCHAR_LUCIA);
    }
};
// Keep clothing in its original order and variant. In particular do not replace a mission outfit
// with a default suit. Drop competing anatomy even if the game also calls that piece wearable.
template<class Keep>
std::vector<Item> rebuild(uint32_t who, const std::vector<Item>& worn, Keep keep)
{
    std::vector<Item> out, rest;
    if (worn.empty() || (who != PERSCHAR_LUCIA && who != 0x072b3ff4)) return {};
    for (const auto& i : worn) {
        if (!i.h || in(zt::CHILD_ITEMS, i.h)) return {};
        if (who == PERSCHAR_LUCIA ? identity_piece(jason, i.h) : identity_piece(lucia, i.h)) continue;
        const auto sl = place(i.h);
        if (!essential(sl) && keep(i.h) && !contains(rest, i.h))
            rest.push_back(i);
    }
    auto add = [&](const auto& parts) {
        for (const Part& p : parts)
            if (std::none_of(rest.begin(), rest.end(), [&](const Item& i) { return place(i.h) == p.place; }))
                out.push_back({p.h, p.variant});
    };
    if (who == PERSCHAR_LUCIA) add(lucia); else add(jason);
    out.insert(out.end(), rest.begin(), rest.end());
    if (out.size() > 255 || !own(who, inspect(out))) return {};
    return out;
}
// both_leads: such a list as this character's own again. The other lead's pieces go (their hair and dye too), every place
// nothing else fills gets the stock piece back, garments and this one's own choices stay in order and variant. look (the
// chosen whole look, for the stored record): its non-garment pieces go too, as in own_anatomy(). {}: not such a list.
std::vector<Item> own_from_both(uint32_t who, const std::vector<Item>& items, const std::vector<Item>* look = nullptr)
{
    if (!both_leads(who, items)) return {};
    const auto theirs = [&](uint32_t h) {
        const auto in_table = [&](const auto& parts) {
            return std::any_of(std::begin(parts), std::end(parts), [&](const Part& p) { return p.h == h; });
        };
        return who == PERSCHAR_LUCIA ? in_table(jason) : in_table(lucia) || h == 0xc3705dc9;
    };
    return rebuild(who, items, [&](uint32_t h) {
        return !theirs(h) && (!look || is_wearable(h) || !contains(*look, h));
    });
}
// The same, still without eyes, head, torso and legs: a hollow list, for fill().
std::vector<Item> own_without_body(uint32_t who, const std::vector<Item>& items)
{
    auto out = own_from_both(who, items);
    std::erase_if(out, [](const Item& i) { return essential(place(i.h)); });
    return out;
}
}  // namespace story_body

// An independently selected body is a pair of meshes, never a second outfit.
// Only the exact verified pair may stand in for the base during story checks.
// In particular it can never prove native defaults or a player switch.
// bodysteal: a head the character wears by a copy now
// (Copy -> Head = Copy face) stands for the base's own head when a chosen body is checked - the body no longer drops
// out when a head is copied after it (body_presets.inc bp_head_copied; null in the tests that do not set it).
inline bool (*g_bp_head_copied)(uint32_t who, uint32_t head) = nullptr;
// bodyback (12-15): body_presets.inc own_back - a person's body pieces in a list give way to the character's own while
// their body choice is their own (story_repair.inc's restore list); orig.inc's stored game outfit (appearance + wardrobe)
// for story_repair.inc's one re-establish of an outfit record that reads empty. Null in the tests that do not set them.
inline bool (*g_bp_own_back)(uint32_t who, std::vector<Item>& items, const char* why) = nullptr;
inline std::vector<Item> (*g_story_outfit_back)(uint32_t who) = nullptr;
inline bool (*g_bp_back_on)() = nullptr;  // modmee.ini body_back (body_presets.inc sets it; null: off, as test18)
// bodysteal GUESS (body_align=2, off): the place only Lucia's story outfit fills ("fp" in the rig check line, her
// 343c3d48): no adult person's piece takes it (people_slots.inc: 0 of 3562 pieces). Read as her hands and feet.
constexpr uint32_t bp_story_join = 0x9d283797u, bp_story_join_piece = 0x343c3d48u;
namespace body_preset {
using Items = std::vector<Item>;
using Shape = std::vector<std::pair<uint32_t,float>>;
struct Choice {
    uint32_t who = 0;
    uint64_t look = 0, head = 0, body = 0;
    bool operator==(const Choice&) const = default;
};
constexpr uint64_t original = ~uint64_t(0);
// Profile keys, never spawnable models or NPC indices. Keep this separate
// from normal NPC eligibility, random picks and the world-edit roster.
constexpr uint64_t luciaBody=original-1, jasonBody=original-2;
constexpr int storySex(uint64_t key){return key==luciaBody?1:key==jasonBody?2:0;}
constexpr uint64_t storyKey(int row){return row==-2?luciaBody:row==-3?jasonBody:0;}
constexpr int storyRow(uint64_t key){return key==luciaBody?-2:key==jasonBody?-3:-1;}
inline story_body::Seen storyPair(uint64_t key){
    story_body::Seen pair;
    auto read=[&](const auto& parts){
        for(const auto& p:parts){
            if(p.place==story_body::upper)pair.u={p.h,p.variant};
            if(p.place==story_body::lower)pair.l={p.h,p.variant};
        }
    };
    if(key==luciaBody)read(story_body::lucia);
    if(key==jasonBody)read(story_body::jason);
    return pair;
}
bool complete(const Items& items)
{
    using namespace story_body;
    int heads = 0, torsos = 0, legs = 0, faces = 0;
    if (items.size() > 255) return false;
    for (const auto& i : items) {
        if (!i.h || in(zt::CHILD_ITEMS,i.h)) return false;
        switch (place(i.h)) {
        case head: ++heads; break;
        case face: ++faces; break;
        case upper: ++torsos; break;
        case lower: ++legs; break;
        }
    }
    return heads == 1 && torsos == 1 && legs == 1 && faces <= 1;
}
void replace(Items& items, const story_body::Seen& pair)
{
    for (auto& i : items) {
        const uint32_t slot = story_body::place(i.h);
        if (slot == story_body::upper) i = pair.u;
        if (slot == story_body::lower) i = pair.l;
    }
}
struct Checked {
    Choice id;
    story_body::Seen base, pair;
    Shape controls;
    int sex = 0;             // bodysteal: the body's sex (1 a woman's, 2 a man's; 0 the character's own / not known)
    bool cross = false;      // bodysteal: a body of the other sex than the character (copy_any_sex=1)
    bool drop_join = false;  // bodysteal GUESS (body_align=2): Lucia's story-only joining piece comes off with this pair
    // the head worn: the base's own, or one a Copy -> Head put on (bodysteal: the chosen body stays under a copied head)
    bool head_ok(uint32_t who, const Item& seen) const {
        return seen == base.h || (seen.h && g_bp_head_copied && g_bp_head_copied(who, seen.h));
    }
    void join(uint32_t who, Items& items) const {  // bodysteal GUESS (body_align=2): her joining piece off under this pair
        if (drop_join && who == id.who)
            std::erase_if(items, [](const Item& i) { return story_body::place(i.h) == bp_story_join; });
    }
    // Receipt of the exact body-only application. An ordinary whole-look
    // rebuild can have a shorter clothing list than the actor actually wears.
    struct Receipt {
        Items items;
        uintptr_t owner = 0;
        uint32_t load = 0, wardrobe = 0;
        int marks = 0;
        bool copy = false;
        // Last verified copy for colour only. Never change layer ownership on reopen.
        uintptr_t colourCopy = 0;
        double colourVisit = 0;
    } receipt;
    bool worn(uint32_t who, const Items& items) const {
        if (!id.body || who != id.who || !complete(items)) return false;
        const auto seen = story_body::inspect(items);
        if(storySex(id.body)){
            // Only the two selected meshes may come from the opposite
            // lead. Check every remaining piece against the original guard.
            const auto expected=storyPair(id.body);
            if(!cross || sex!=storySex(id.body) || !(pair.u==expected.u && pair.l==expected.l) ||
               !base.u.h || !base.l.h || !base.h.h)return false;
            auto plain=items;
            replace(plain,base);
            if(story_body::foreign_anatomy(who,plain))return false;
        }else if(story_body::foreign_anatomy(who,items))return false;
        return head_ok(who, seen.h) && seen.u == pair.u && seen.l == pair.l;
    }
    bool retains(uint32_t who, const Items& look, const Items& live) const {
        if (look.size() >= live.size() || !worn(who,look) || !worn(who,live) ||
            !std::is_permutation(live.begin(),live.end(),receipt.items.begin(),receipt.items.end())) return false;
        // Only a strict omission. A new ID, variant, or duplicate is an edit.
        auto rest = live;
        for (const auto& item : look) {
            const auto i = std::find(rest.begin(),rest.end(),item);
            if (i == rest.end()) return false;
            rest.erase(i);
        }
        return true;
    }
    void compose(uint32_t who, Items& items) const {
        if (!id.body || who != id.who || !complete(items) || story_body::foreign_anatomy(who,items)) return;
        const auto seen = story_body::inspect(items);
        if (head_ok(who, seen.h) && seen.u == base.u && seen.l == base.l) { replace(items,pair); join(who,items); }
    }
};
Checked active;
// A subsequent whole look must never learn a preset as story anatomy.
Items before_look(uint32_t who, Items worn)
{
    if (!active.id.look && active.worn(who,worn)) {
        replace(worn,active.base);
        if (active.drop_join && who == active.id.who && worn.size() < 255 &&  // bodysteal GUESS (body_align=2): her piece back
            std::none_of(worn.begin(),worn.end(),[](const Item& i){ return story_body::place(i.h) == bp_story_join; }))
            worn.push_back({bp_story_join_piece, story_body::base});
    }
    return worn;
}
} // namespace body_preset

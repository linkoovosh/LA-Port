// copy_modes.inc - Pick which part of a look to copy on the People page.
//
// One chip row at the top of the page - Everything | Clothes | Body | Head | Hair | Makeup & tattoos (modmee.ini
// copy_mode) - and clicking a person (or The nearest person) copies that part of them onto Lucia or Jason, nothing else:
//   Everything  their whole look (head, skin, body, hair, brows, makeup, nails, tattoos) AND their clothes and accessories
//               as read; the character's own clothes off (the whole-look path: lc_arm + cc_pick_person, look_clothes on)
//   Clothes     test10's Copy clothes (lc_copy / lc_put, dress_v2=1: all they wear but their body, the rest off)
//   Body        their body parts, body skin and body shape under the character's own head, hair and clothes
//               (body_presets.inc take: the body preset machine, picked straight from the row); "Their height too"
//               (copy_height, off by default) brings the person's height with it
//   Head        their head and face (head skin) on the character's own body, hair and clothes (Copy face, face_copy_ui.inc,
//               ported from 7a5f22a; on Lucia wearing a whole look: the look's "head from" path, cc_pick_head)
//   Hair        hairstyle, hair colour, beard, eyebrows and their colours (wardrobe kinds 31-35)
//   Makeup & tattoos  makeup, nails, tattoos (kinds 36-38)
// Each mode is one Undo step that names what it undoes. Adults only throughout: every donor is a person record through the
// adults-only check (person_load / src_adult), as the old paths were. The old "Their clothes too" switch, the per-row Copy
// clothes button and the "Experimental - head from" row are gone from the page; their code paths are what the modes use.
// ------------------------------------------------------------------------------------------------
bool cc_people_edit();  // creator.inc (below): the page lists who to edit, not whose part to copy
enum CpyMode { CPY_ALL, CPY_CLOTHES, CPY_BODY, CPY_HEAD, CPY_HAIR, CPY_MAKEUP, CPY_WALK, CPY_N };
constexpr const char* CPY_CHIPS = "Everything|Clothes|Body|Head|Hair|Makeup & tattoos|Walk";
constexpr const char* CPY_WHAT[CPY_N] = {"whole look and clothes", "clothes", "body", "head", "hair", "makeup and tattoos", "walking style"};
// walkstyle.inc: the Walk chip copies just their walk; Everything too
void walk_copy_person(const CcRow& r, bool with_look);
void walk_own_press();
std::string walk_take_text(uint64_t m);
constexpr int CPY_HAIR_KINDS[] = {31, 32, 33, 34, 35};  // hairstyle, hair colour, beard, beard and brow colour, eyebrows
constexpr int CPY_MAKEUP_KINDS[] = {36, 37, 38};        // makeup, nails, tattoos
int cpy_mode() { return std::clamp(g_cfg.copy_mode, 0, CPY_N - 1); }
bool cpy_wd_mode(int m) { return m == CPY_CLOTHES || m == CPY_HAIR || m == CPY_MAKEUP; }  // a wardrobe change (cc_press's Undo step)
std::string cpy_who() { return g_cc_who == PERSCHAR_JASON ? "Jason" : "Lucia"; }
std::string cpy_his() { return g_cc_who == PERSCHAR_JASON ? "his" : "her"; }
std::string cpy_undo_what;  // set by a copy for cc_press's Undo step: "Alicia's clothes"
void cpy_name_step(std::vector<CcSnap>& undo, size_t before, const std::string& what)  // the step a copy made gets its name
{
    if (undo.size() > before || (!undo.empty() && undo.size() == 60))
        undo.back().what = what;
}

// ---- the person clicked: their record (a row of the list: their saved, adults-only checked record; the nearest one: read
// now through the same check, and saved as their record when there is none, as Copy face does)
std::string cpy_donor(const CcRow& r, PersonRead& donor, std::string& name)
{
    if (r.act == A_NEAREST) {
        const auto me = real_player_ped();
        uintptr_t p = 0;
        vise::NativeHandle person{};
        float distance = 0;
        const auto skip = g_near_skip;
        const auto skipModel = g_near_skip_model;
        g_near_skip = {cc_doll_ptr()};
        g_near_skip_model = CC_DOLL_JASON;
        const bool found = me.valid() && nearest_person(me, p, person, donor.model, distance);
        g_near_skip = skip;
        g_near_skip_model = skipModel;
        if (!found || !p)
            return "Move within 4 m of a person first.";
        donor.items = capture(person);
        std::string why;
        if (donor.items.size() < 3 || model_child(donor.model) || !src_adult(donor.items, p, donor.model, why))
            return "This person could not be checked as an adult. Nothing changed.";
        if (!person_known(donor.model)) {
            person_save({donor.model, src_stature(p), frame_of(p), donor.items, {}, false, equipped_outfit(person)});
            fc_checked_forget(donor.model);
        }
        const int i = fc_person_index(donor.model);
        name = i >= 0 ? g_people[i].second : "the nearest person";
        return {};
    }
    if (r.act != A_PERSON || r.arg < 0 || static_cast<size_t>(r.arg) >= g_people.size())
        return "Choose a person first.";
    name = g_people[r.arg].second;
    const uint64_t m = vise::game::model_hash64(g_people[r.arg].first.c_str());
    std::string why;
    if (!m || model_child(m) || !person_load(m, donor, &why))
        return why.empty() ? "No checked record of " + name + " yet. Use 'Read everyone once' on Saved characters, then try again."
                           : name + " cannot be copied: " + why + ".";
    return {};
}

// ---- one of a person's pieces as a wardrobe pick of one of the wanted kinds (k -1: not one of them). As lc_put (Copy
// clothes) reads them: a catalog piece, a person's own piece the wardrobe has an entry for, and with dress_v2=1 any piece
// of a kind found from its place (an entry of its own, its owner held while worn); never a head, body part, bare layer.
struct CpyPick {
    int k = -1;
    Item pick{};
    bool usable = false;  // false: of a wanted kind, but not for this body (dress_v2=0) or not usable
    bool cross = false;   // made for the other body (dress_v2=1 lets it on: GUESS clipping)
};
template <size_t N>
bool cpy_in(const int (&ks)[N], int k) { return std::find(std::begin(ks), std::end(ks), k) != std::end(ks); }
CpyPick cpy_pick_of(const Item& i, uint64_t model, const std::string& name, int sex, bool (*wanted)(int), bool add)
{
    CpyPick out;
    if (in(zt::CHILD_ITEMS, i.h) || in(zt::HEADS, i.h) || is_body_mesh(i.h) || in(zt::BARE_LAYERS, i.h) || in(zt::PUBIC, i.h))
        return out;
    const bool v2 = dv2_on();
    uint8_t made_for = 0;
    if (const wd::Piece* p = wd_piece_of_item(i.h)) {
        if (!wanted(p->cat))
            return out;
        out.k = p->cat;
        out.pick = Item{p->h, p->h == i.h && i.v ? i.v : WD_BASE};
        out.usable = (v2 || wd_fits(*p, sex)) && wd_usable(*p);
        made_for = p->sex;
    } else if (const WdExtra* x = wd_extra(i.h)) {
        if (!wanted(x->kind))
            return out;
        out.k = x->kind;
        out.pick = Item{x->h, x->v};
        out.usable = v2 || wd_fits_sex(x->sex, sex);
        made_for = x->sex;
    } else if (v2 && model) {
        const int dk = dv2_kind_any(i.h);
        if (dk < 0 || !wanted(dk))
            return out;
        out.k = dk;
        out.pick = Item{i.h, i.v};
        out.usable = !add || dv2_extra_add(i.h, i.v, model, dk, name) >= 0;
    } else
        return out;
    out.cross = out.usable && made_for && !wd_fits_sex(made_for, sex);
    return out;
}
bool cpy_hair_kind(int k) { return cpy_in(CPY_HAIR_KINDS, k); }
bool cpy_makeup_kind(int k) { return cpy_in(CPY_MAKEUP_KINDS, k); }
bool cpy_clothes_kind(int k) { return su_outfit_kind(k); }

// ---- who the character's parts are from now (the "On now" line and the person rows' marks)
std::string cpy_person_name(uint64_t m)
{
    const int i = fc_person_index(m);
    return i >= 0 ? g_people[i].second : "someone";
}
// how much of a part copied by Clothes, Hair or Makeup is still worn: 2 all of it, 1 some ("changed since"), 0 none of it
// (every kind it set was changed or given back: the character's own again). Read from the character file: 2 (whose only).
int cpy_from_left(const CpyFrom& f)
{
    if (!f.on())
        return 0;
    if (!f.known || f.kinds.empty())
        return 2;
    const WearSet& w = wd_cur();
    size_t same = 0;
    for (const auto& [k, v] : f.kinds)
        same += w.has(k) && w.kinds.at(k) == v;
    return same == f.kinds.size() ? 2 : same ? 1 : 0;
}
struct CpyNow {
    uint64_t head = 0, body = 0, clothes = 0, hair = 0, makeup = 0;  // a model, 0: the character's own
    std::string head_t, body_t, clothes_t, hair_t, makeup_t;
};
CpyNow cpy_now()
{
    CpyNow n;
    const std::string own = cpy_his() + " own";
    const int look = cc_look_now();
    const auto& hs = cc_people_hashes();
    const uint64_t lm = look >= 0 && static_cast<size_t>(look) < hs.size() ? hs[look] : 0;
    const std::string ln = look >= 0 ? g_people[look].second + "'s" : look == -3 ? std::string("a person's") : own;
    n.head = n.body = n.hair = n.makeup = lm;
    n.head_t = n.body_t = n.hair_t = n.makeup_t = ln;
    n.clothes = g_full_model && g_full_model == lm ? lm : 0;
    n.clothes_t = n.clothes ? ln : look != -1 ? own + " (with " + ln + " look)" : own;
    if (const int hk = cc_head_now(); hk >= 0) {
        n.head = hs[hk];
        n.head_t = g_people[hk].second + "'s";
    } else if (g_wear.face.on() && !fc_resting()) {
        n.head = g_wear.face.model;
        n.head_t = g_wear.face.name + "'s";
    }
    if (body_preset::saved.body && body_preset::saved.who == g_cc_who) {
        n.body = body_preset::saved.body == body_preset::original ? 0 : body_preset::saved.body;
        n.body_t = body_preset::saved.body == body_preset::original ? own : body_preset::name(body_preset::saved.body) + "'s";
    }
    const CpyFrom* f = g_cpy_from.part;
    uint64_t* model[3] = {&n.clothes, &n.hair, &n.makeup};
    std::string* text[3] = {&n.clothes_t, &n.hair_t, &n.makeup_t};
    for (int i = 0; i < 3; ++i)
        if (const int left = cpy_from_left(f[i])) {
            *model[i] = f[i].model;
            *text[i] = f[i].name + (left == 2 ? "'s" : "'s, changed since");
        }
    return n;
}
// a person row's mark: the parts of theirs the character wears now ("" none)
std::string cpy_row_on(uint64_t m, const CpyNow& n)
{
    if (!m)
        return {};
    std::string s;
    auto add = [&](uint64_t x, const char* what) {
        if (x == m)
            s += (s.empty() ? "" : ", ") + std::string(what);
    };
    add(n.head, "head");
    add(n.body, "body");
    add(n.hair, "hair");
    add(n.makeup, "makeup");
    add(n.clothes, "clothes");
    if (s == "head, body, hair, makeup, clothes")
        return "everything on now";
    return s.empty() ? s : s + " on now";
}

// ---- what the mode takes from a person (the person rows' subtitles): read from their record once, kept for the session
struct CpyTake {
    int sex = 0, skin = 0;
    int clothes = 0, acc = 0;  // pieces on the Clothes page and the Jewellery and accessories page
    bool kinds[WD_N] = {};     // the wardrobe kinds they wear something of
    int tattoos = 0;
    bool read = false, ok = false;
    double at = 0;
};
std::unordered_map<uint64_t, CpyTake> g_cpy_take;
const CpyTake* cpy_take_of(uint64_t m, int& budget)
{
    if (const auto it = g_cpy_take.find(m); it != g_cpy_take.end() && (it->second.ok || g_now - it->second.at < 15))
        return &it->second;  // (no record yet: read again after 15 s - 'Read everyone once' adds them)
    if (budget <= 0)
        return nullptr;
    --budget;
    CpyTake t;
    t.read = true;
    t.at = g_now;
    t.sex = wd_sex_of_model(m);
    PersonRead r;
    if (person_load(m, r)) {
        t.ok = true;
        const int sex = wd_body_sex();
        for (const auto& i : r.items) {
            const CpyPick p = cpy_pick_of(i, m, {}, sex, [](int k) { return k >= 0 && k < WD_N; }, false);
            if (p.k < 0)
                continue;
            t.kinds[p.k] = true;
            if (p.k == 38)
                ++t.tattoos;
            else if (cpy_clothes_kind(p.k)) {
                bool acc = false;
                for (int x : WD_PAGES[4].kinds)
                    acc = acc || x == p.k;
                ++(acc ? t.acc : t.clothes);
            }
        }
    }
    return &(g_cpy_take[m] = t);
}
std::string cpy_take_text(int mode, int i, int& budget)
{
    const auto& hs = cc_people_hashes();
    const uint64_t m = static_cast<size_t>(i) < hs.size() ? hs[i] : 0;
    const int body = wd_body_sex();
    const CcPerson& who = cc_person(i);  // (their sex by their place in the list: it was searched by model, all 2,200 for every row)
    const int sex = m ? who.sex : 0;
    const bool other = sex && body && sex != body;
    const std::string& tags = who.words;
    auto with = [&](std::string s) {
        if (!tags.empty())
            s.reserve(s.size() + 3 + tags.size()), s += " - ", s += tags;
        return s;
    };
    switch (mode) {
    case CPY_ALL:
        return with("head, body, hair + their clothes");
    case CPY_BODY:
        if (other && !g_cfg.copy_any_sex)
            return std::string(sex == 2 ? "a man's" : "a woman's") + " body - other sex: not offered";
        return with("body and body skin");
    case CPY_HEAD:
        if (!body || !sex || other)
            return std::string(sex == 2 ? "a man's" : "a woman's") + " head - other sex: not offered";
        return with("head and face");
    case CPY_WALK:  // walkstyle: any adult's walk (no sex rule: a walk fits any body)
        return with(walk_take_text(m));
    default:
        break;
    }
    const CpyTake* t = m ? cpy_take_of(m, budget) : nullptr;
    if (!t)
        return "reading ...";
    if (!t->ok)
        return "no checked record yet";
    std::string s;
    auto add = [&](const std::string& x) { s += (s.empty() ? "" : ", ") + x; };
    if (mode == CPY_CLOTHES) {
        if (t->clothes)
            add(std::to_string(t->clothes) + (t->clothes == 1 ? " piece of clothing" : " clothes"));
        if (t->acc)
            add(std::to_string(t->acc) + (t->acc == 1 ? " accessory" : " accessories"));
        return s.empty() ? "no clothes in their record" : s;
    }
    if (mode == CPY_HAIR) {
        if (t->kinds[31]) add("hairstyle");
        if (t->kinds[32]) add("hair colour");
        if (t->kinds[33]) add("beard");
        if (t->kinds[35]) add("eyebrows");
        if (t->kinds[34]) add("brow colour");
        return s.empty() ? "no hair pieces in their record" : s;
    }
    if (t->kinds[36]) add("makeup");
    if (t->kinds[37]) add("nails");
    if (t->tattoos) add(std::to_string(t->tattoos) + (t->tattoos == 1 ? " tattoo" : " tattoos"));
    return s.empty() ? "none: takes yours off" : s;
}

// ---- Hair, Makeup & tattoos: the person's pieces of those kinds become the set's picks of them (one Undo step through
// cc_press); a kind they wear nothing of is taken off where the wardrobe has a None for it (beard, makeup, nails,
// tattoos) and stays the character's where it has not (hairstyle, hair colour, eyebrows and their colours)
bool cpy_put_kinds(const PersonRead& donor, const std::string& name, int mode)
{
    bool (*wanted)(int) = mode == CPY_HAIR ? cpy_hair_kind : cpy_makeup_kind;
    const int* ks = mode == CPY_HAIR ? CPY_HAIR_KINDS : CPY_MAKEUP_KINDS;
    const size_t nk = mode == CPY_HAIR ? std::size(CPY_HAIR_KINDS) : std::size(CPY_MAKEUP_KINDS);
    wd_sex_sync();
    su_prev_back(mode == CPY_HAIR ? "copy hair" : "copy makeup");
    const int sex = wd_body_sex();
    std::map<int, std::vector<Item>> picks;
    int n = 0, refused = 0, cross = 0;
    std::string put;
    for (const auto& i : donor.items) {
        const CpyPick p = cpy_pick_of(i, donor.model, name, sex, wanted, true);
        if (p.k < 0)
            continue;
        if (!p.usable) {
            ++refused;
            continue;
        }
        auto& v = picks[p.k];
        if (wd_item_in(v, p.pick.h) || (!wd_stack(p.k) && !v.empty()))
            continue;  // one hairstyle, one beard, one pair of brows
        v.push_back(p.pick);
        ++n;
        cross += p.cross;
        char b[16];
        snprintf(b, sizeof b, "%08x ", p.pick.h);
        put += b;
    }
    WearSet& w = wd_cur();
    CpyFrom from;
    from.model = donor.model, from.name = name, from.known = true;
    int none = 0;
    for (size_t j = 0; j < nk; ++j) {
        const int k = ks[j];
        if (const auto it = picks.find(k); it != picks.end()) {
            su_put(w, k, it->second);
            from.kinds[k] = it->second;
        } else if (wd_can_none(k) && (w.has(k) ? !w.kinds.at(k).empty() : !wd_worn_in(g_wd_seen, k).empty())) {
            su_put(w, k, {});
            from.kinds[k] = {};
            ++none;
        }
    }
    const std::string part = mode == CPY_HAIR ? "hair" : "makeup and tattoos";
    if (!n && !none) {
        g_cc_note = name + " has no " + part + " the wardrobe can copy" + (refused ? " onto this body" : "") + ". Nothing changed.";
        logf("copy modes: %s - %s: nothing to copy (%d of their pieces refused for this body)", part.c_str(), name.c_str(), refused);
        return false;
    }
    if (mode == CPY_HAIR && g_cc_hair.any()) {
        // their hair colour is what comes: the "any colour" overrides of hair and beard go off (Undo puts them back)
        for (auto& c : g_cc_hair.t)
            c.on = false;
        cc_touch();
    }
    g_cpy_from.part[mode == CPY_HAIR ? 1 : 2] = from;
    cpy_undo_what = name + "'s " + part;
    std::string note = "Copied " + name + "'s " + part + " onto " + cpy_who() + ": " + std::to_string(n) + (n == 1 ? " piece" : " pieces");
    if (none)
        note += ", " + std::to_string(none) + (none == 1 ? " kind" : " kinds") + " of yours taken off (they wear none)";
    if (mode == CPY_HAIR && !picks.count(31))
        note += ". They have no hairstyle the wardrobe knows: " + cpy_his() + " own hairstyle stays";
    if (mode == CPY_MAKEUP && sex == 2 && (picks.count(36) || picks.count(37)))
        note += ". Makeup and nails may not show on a man's body (tattoos do)";  // (the 12-10 log; GUESS T-CM7 under dress_v2=1)
    wd_changed(note + ". Undo goes back.");
    logf("copy modes: %s from %s (model %016llx) onto %s - %d pieces (%s), %d kinds taken off, %d refused for this body, %d made for the other body%s",
         part.c_str(), name.c_str(), static_cast<unsigned long long>(donor.model), cpy_who().c_str(), n, put.c_str(), none, refused, cross,
         cross ? " (GUESS T-CM6: they go on as the game's pieces)" : "");
    return true;
}

// ---- Clothes: test10's Copy clothes; the record of whose they are
void cpy_clothes(const CcRow& r)
{
    const auto before = wd_cur().kinds;
    PersonRead donor;
    std::string name;
    if (!g_wd_slots_done || !g_wd_extra_done || ol_busy() || g_bc_want.load() != -1) {
        g_cc_note = "Still loading the look or wardrobe. Try again in a moment.";
        return;
    }
    if (const std::string why = cpy_donor(r, donor, name); !why.empty()) {
        g_cc_note = why;
        return;
    }
    lc_cancel();
    lc_put(donor.model, name, &donor.items);
    const auto& now = wd_cur().kinds;
    if (now == before)
        return;  // nothing compatible (lc_put said so)
    CpyFrom from;
    from.model = donor.model, from.name = name, from.known = true;
    for (const auto& [k, v] : now)
        if (cpy_clothes_kind(k) && (!before.count(k) || before.at(k) != v))
            from.kinds[k] = v;
    g_cpy_from.part[0] = from;
    cpy_undo_what = name + "'s clothes";
}

// ---- Body: the body preset machine, picked straight from the row (body_presets.inc take)
constexpr const char* CPY_NO_HEIGHT = " Their height is not read yet: 'Read everyone once'.";
// The size slider never makes Jason smaller than he is (cc_other_frame): a smaller person's height changes nothing on him.
bool cpy_too_small(float size) { return size > 0 && size < cc_size_floor() - 1e-4f; }
std::string cpy_small_note()
{
    return " " + cpy_who() + " cannot get smaller than " + (g_cc_who == PERSCHAR_JASON ? "he" : "she") + " is: the height stays.";
}
void cpy_body(const CcRow& r)
{
    PersonRead donor;
    std::string name;
    if (const std::string why = cpy_donor(r, donor, name); !why.empty()) {
        g_cc_note = why;
        return;
    }
    const size_t before = g_cc_undo.size();
    if (const std::string why = body_preset::take(donor.model, name); !why.empty()) {
        g_cc_note = why;
        logf("copy modes: body from %s refused - %s", name.c_str(), why.c_str());
        return;
    }
    // 12-15 live: the body pieces alone carry little of a body's
    // shape - the shape is the person's body controls (their record's dofs, the same values their whole look writes:
    // "shape: wrote N body controls (game value -> the person's)"). The game has no face controls (the face is the head
    // piece), so all of them are the body's: they become the editor's body sliders, in the same Undo step as the body.
    // bodysteal GUESS (body_align, T-BS5/T-BS6): a body of the other sex - its controls laid on this rig (shape_for), its
    // size with it (a man's height on Lucia), the rest of the alignment in the body machine (body_presets.inc check)
    const bool cross = body_preset::cross_of(donor.model);
    const auto dofs = body_preset::shape_for(donor.model, donor.dofs);
    const float size = body_preset::size_of(donor.model, donor);  // their height (0: the size stays as it is)
    int shaped = 0;
    if (!dofs.empty() || size > 0 || (cross && g_cfg.body_align)) {
        if (g_cc_undo.size() == before)
            cc_mark(0x5B0D);  // (take() made no step of its own: one for the shape)
        for (const auto& [id, v] : dofs)
            if (std::isfinite(v) && g_cc_over.size() < 2000) {
                g_cc_over[id] = std::clamp(v, CC_MIN_CTL, CC_MAX_CTL);
                ++shaped;
            }
        if (size > 0)
            g_cc_size = size;
        cc_touch();
    }
    // bodysteal skin match (skin_match, GUESS T-BS8): the new body's zones to the head's tone (or the head to the body's)
    const std::string skin = body_preset::match_skin(("body from " + name).c_str());
    cpy_name_step(g_cc_undo, before, name + "'s body");
    const bool less = cpy_too_small(size), tall = size > 0 && !less;  // (never `small`: Windows headers define it)
    const char* const with = shaped ? tall ? " (their shape and height too)" : " (their shape too)"
                           : tall   ? " (their height too, their shape is not read yet: 'Read everyone once')"
                                    : " (their shape is not read yet: 'Read everyone once')";
    g_cc_note = "Putting " + name + "'s body on " + cpy_who() + with + " - " + cpy_his() + " head, hair and clothes stay." +
                (less ? cpy_small_note() : g_cfg.copy_height && !tall ? CPY_NO_HEIGHT : "") + (skin.empty() ? "" : " " + skin) + " Undo (Ctrl+Z) goes back.";
    logf("copy modes: body from %s (model %016llx) asked for on %s - %d of their body controls become the sliders%s%s", name.c_str(),
         static_cast<unsigned long long>(donor.model), cpy_who().c_str(), shaped,
         cross ? (g_cfg.body_align ? " (the other sex: laid on this rig, body_align)" : " (the other sex: as read, body_align=0)") : "",
         size > 0 ? " and their size" : "");
}

// ---- Head: Copy face (face_copy_ui.inc) applied at once (its preview kept in the same press: one Undo step). Lucia in a
// whole look: the look's "head from" path (cc_pick_head), the old experimental row's (one Undo step too, CcSnap::hm)
void cpy_head(const CcRow& r)
{
    const std::string who = cpy_who();
    if (cc_look_now() != -1 && !fc_on_looks()) {
        if (!cc_other() && r.act == A_PERSON && cc_look_now() >= 0) {
            const auto& models = cc_people_hashes();
            const int body = wd_body_sex();
            if (!body || static_cast<size_t>(r.arg) >= models.size() || wd_sex_of_model(models[r.arg]) != body) {
                g_cc_note = "Choose a head that matches the current body's sex.";
                return;
            }
            PersonRead donor;
            std::string name;
            if (const std::string why = cpy_donor(r, donor, name); !why.empty()) {  // (before the Undo step: nothing has changed)
                g_cc_note = why;
                logf("copy modes: head - %s", why.c_str());
                return;
            }
            const size_t before = g_cc_undo.size();
            cc_mark(-40);
            cpy_name_step(g_cc_undo, before, g_people[r.arg].second + "'s head");
            if (!g_cc_undo.empty())
                g_cc_undo.back().hm_step = true;  // Undo / Redo put Lucia's look's own head back (cc_snap_put)
            cc_pick_head(r.arg);
            logf("copy modes: head from %s onto Lucia's whole look (head-from path)", g_people[r.arg].second.c_str());
            return;
        }
        g_cc_note = who + " wears " + (cc_look_now() >= 0 ? g_people[cc_look_now()].second + "'s" : std::string("a person's")) +
                    " whole look: a head goes onto " + who + "'s own body. Click '" + who + "'s own look' first" +
                    (cc_other() ? "." : ", or pick a person from the list (not the nearest one).");
        return;
    }
    FcDonor d;
    if (const std::string why = fc_person_donor(r, d); !why.empty()) {
        g_cc_note = why;
        logf("copy modes: head - %s", why.c_str());
        return;
    }
    fc_begin(std::move(d));
    if (!fc_pending())
        return;  // refused (fc_begin said why)
    const std::string name = g_fc.name;
    const std::string note = g_cc_note;
    // head_bones (12-15): the own head size, ear and teeth sliders rest under the copied head, the teeth go into its mouth
    // (face_copy_ui.inc fc_head_bones_note, read before Keep takes the preview's snapshot)
    const std::string bones = fc_head_bones_note(cpy_his());
    fc_keep();
    if (!g_cc_undo.empty())
        g_cc_undo.back().what = name + "'s head";
    g_cc_note = "Copied " + name + "'s head onto " + who + " - " + cpy_his() + " hair, makeup, body and clothes stay." +
                (note.find("seam") != std::string::npos ? " Their head brings its own skin: check the neck." : "") + bones + " Undo (Ctrl+Z) takes it off.";
}

// ---- Everything: the whole-look path with the person's clothes (look_clothes on)
void cpy_everything(const CcRow& r)
{
    if (!g_cfg.look_clothes) {
        g_cfg.look_clothes = true;
        ini_set("look_clothes", "1");
    }
    if (r.act == A_NEAREST) {
        live_begin(cc_other(), true);
        return;
    }
    if (r.arg < 0 || r.arg >= static_cast<int>(g_people.size())) return;
    lc_arm(r.arg);  // their clothes too, once the look is on (lc_tick: one Undo step)
    if (body_preset::saved.body) {
        body_preset::select({});
        cc_touch();
    }
    if (g_cc_zone[0] || g_cc_zone[1] || g_cc_zone[2]) {  // bodysteal: a whole look's head and body are one person's - no skin match
        g_cc_zone[0] = g_cc_zone[1] = g_cc_zone[2] = 0;
        cc_touch();
    }
    lc_staged();  // synchronous refusal must restore the cleared body and skin
    cc_pick_person(r.arg);
}

// a person clicked (a row of the list, The nearest person, or "Surprise me: a random person" with its pick)
void cpy_press_person(const CcRow& r)
{
    if (g_pe.on || cc_people_edit())
        return;
    if (g_cc_who != PERSCHAR_LUCIA && g_cc_who != PERSCHAR_JASON) {
        if (cpy_mode() == CPY_ALL && r.act == A_PERSON)
            cc_pick_person(r.arg);  // (cc_pick_person says why not)
        else
            g_cc_note = "Copying a part of a person goes onto Lucia and Jason only.";
        return;
    }
    if (cpy_mode() == CPY_ALL && g_cc_who == PERSCHAR_JASON && ol_pick_blocked()) {
        g_cc_note = "Still loading the previous look. Try again in a moment.";
        return;
    }
    cc_head_pick_end();
    cpy_undo_what.clear();
    const int mode = cpy_mode();
    logf("copy modes: %s of %s asked for on %s", CPY_WHAT[mode], r.act == A_NEAREST ? "the nearest person" : r.text.c_str(), cpy_who().c_str());
    switch (mode) {
    case CPY_ALL:
        cpy_everything(r);
        if (r.act!=A_NEAREST && !lc_unconfirmed()) break;
        walk_copy_person(r, true);  // walkstyle: their walk too (in the look's Undo step)
        lc_staged();
        break;
    case CPY_WALK:  // walkstyle: just their walk (one Undo step)
        walk_copy_person(r, false);
        break;
    case CPY_CLOTHES:
        cpy_clothes(r);
        break;
    case CPY_BODY:
        cpy_body(r);
        break;
    case CPY_HEAD: {
        const size_t before = g_cc_undo.size();
        cpy_head(r);
        if (g_cc_undo.size() != before)  // bodysteal skin match: a head went on (in the head's own Undo step)
            body_preset::match_skin(("head of " + r.text).c_str());
        break;
    }
    case CPY_HAIR:
    case CPY_MAKEUP: {
        if (!g_wd_slots_done || !g_wd_extra_done || ol_busy() || g_bc_want.load() != -1) {
            g_cc_note = "Still loading the look or wardrobe. Try again in a moment.";
            break;
        }
        PersonRead donor;
        std::string name;
        if (const std::string why = cpy_donor(r, donor, name); !why.empty()) {
            g_cc_note = why;
            break;
        }
        cpy_put_kinds(donor, name, mode);
        break;
    }
    }
}
// a part back to the character's own: the own row of every mode but Everything (that one is "Back to the original")
void cpy_own()
{
    const int mode = cpy_mode();
    const std::string who = cpy_who(), his = cpy_his();
    cpy_undo_what.clear();
    if (mode == CPY_WALK) {  // walkstyle: their own walk back (one Undo step)
        walk_own_press();
        return;
    }
    if (cpy_wd_mode(mode)) {  // (cc_press makes it one Undo step when the set changed)
        WearSet& w = wd_cur();
        su_prev_back("own part back");
        bool any = false;
        auto back = [&](int k) {
            if (w.has(k)) {
                w.forget(k);
                any = true;
            }
        };
        if (mode == CPY_CLOTHES)
            for (int pg : SU_OUTFIT_PAGES)
                for (int k : WD_PAGES[pg].kinds)
                    back(k);
        else if (mode == CPY_HAIR)
            for (int k : CPY_HAIR_KINDS)
                back(k);
        else
            for (int k : CPY_MAKEUP_KINDS)
                back(k);
        const int part = mode == CPY_CLOTHES ? 0 : mode == CPY_HAIR ? 1 : 2;
        const bool had = g_cpy_from.part[part].on();
        g_cpy_from.part[part] = {};
        if (!any) {
            if (had)
                cc_touch();
            g_cc_note = who + " wears " + his + " own " + CPY_WHAT[mode] + " already.";
            return;
        }
        cpy_undo_what = who + "'s own " + CPY_WHAT[mode] + " back";
        wd_changed(who + "'s own " + CPY_WHAT[mode] + " again (as the game dresses " + (g_cc_who == PERSCHAR_JASON ? "him" : "her") + "). Undo goes back.");
        logf("copy modes: %s's own %s back", who.c_str(), CPY_WHAT[mode]);
        return;
    }
    if (mode == CPY_BODY) {
        const size_t before = g_cc_undo.size();
        const uint64_t had = body_preset::saved.body;
        if (const std::string why = body_preset::take_own(); !why.empty()) {
            g_cc_note = why;
            return;
        }
        body_preset::own_shape(had);  // bodysteal: their body controls (and size) off with their body, in the same Undo step
        body_preset::match_skin("own body back");
        cpy_name_step(g_cc_undo, before, who + "'s own body back");
        g_cc_note = who + "'s own body is going back on. Undo (Ctrl+Z) goes back.";
        logf("copy modes: %s's own body back", who.c_str());
        return;
    }
    if (mode == CPY_HEAD) {
        if (g_wear.face.on()) {
            const size_t before = g_cc_undo.size();
            fc_restore();
            cpy_name_step(g_cc_undo, before, who + "'s own head back");
            if (g_cc_undo.size() != before)
                body_preset::match_skin("own head back");  // bodysteal skin match
            return;
        }
        if (!cc_other() && cc_head_now() != -1) {  // the old "head from" on Lucia's whole look
            const size_t before = g_cc_undo.size();
            cc_mark(-40);
            cpy_name_step(g_cc_undo, before, "the whole look's own head back");
            if (!g_cc_undo.empty())
                g_cc_undo.back().hm_step = true;
            cc_head_off();
            return;
        }
        g_cc_note = cc_look_now() != -1 ? who + "'s head is part of the whole look worn: choose Everything, then '" + who +
                                              "'s own look' (or 'Back to the original') to take it off."
                                        : who + " has " + his + " own head already.";
    }
}
void cpy_set_mode(int chip)
{
    const int m = chip >= 0 && chip < CPY_N ? chip : (cpy_mode() + 1) % CPY_N;
    if (m == cpy_mode())
        return;
    g_cfg.copy_mode = m;  // at once (the ini is read again a moment later)
    ini_set("copy_mode", std::to_string(m));
    cc_head_pick_end();
    static const char* const SAY[CPY_N] = {
        "Copy everything: clicking a person puts on their whole look and their clothes.",
        "Copy clothes: clicking a person puts on their clothes and accessories only.",
        "Copy body: clicking a person puts on their body only.",
        "Copy head: clicking a person puts on their head and face only.",
        "Copy hair: clicking a person puts on their hairstyle, hair colour, beard and eyebrows only.",
        "Copy makeup and tattoos: clicking a person puts on their makeup, nails and tattoos only.",
        "Copy walk: clicking a person gives their walking style only - walking, running and jumping. Fighting stays yours.",
    };
    g_cc_note = m == CPY_BODY && g_cfg.copy_height ? "Copy body: clicking a person puts on their body and height only." : SAY[m];
    logf("copy modes: mode %d (%s)", m, CPY_WHAT[m]);
}
// the help line under the chips: what a click does now
std::string cpy_help()
{
    const std::string who = cpy_who(), his = cpy_his();
    switch (cpy_mode()) {
    case CPY_ALL: return "Click a person: " + who + " gets their whole look - head, body, hair, makeup - and their clothes. " + who + "'s own clothes come off.";
    case CPY_CLOTHES: return "Click a person: " + who + " wears their clothes and accessories. Everything else stays " + his + " own.";
    case CPY_BODY: return "Click a person: " + who + (g_cfg.copy_height ? " gets their body and height. " : " gets their body. ") + who + "'s head, hair and clothes stay.";
    case CPY_HEAD: return "Click a person: " + who + " gets their head and face. " + who + "'s hair, makeup, body and clothes stay.";
    case CPY_HAIR: return "Click a person: " + who + " gets their hairstyle, hair colour, beard and eyebrows. Nothing else changes.";
    case CPY_WALK: return "Click a person: " + who + " walks, runs and jumps like them. Fighting, aiming and weapons stay " + his + ".";
    default: return "Click a person: " + who + " gets their makeup, nails and tattoos. Nothing else changes.";
    }
}
// the line of what is on now, part by part
std::string cpy_now_line()
{
    const CpyNow n = cpy_now();
    return "On " + cpy_who() + " now - head: " + n.head_t + ", body: " + n.body_t + ", hair: " + n.hair_t + ", makeup: " + n.makeup_t +
           ", clothes: " + n.clothes_t + ".";
}
// F5 open / close: whose parts are on, beside orig.inc's "match: at the open / close" lines (the dress_v2 invariant)
void cpy_log(const char* when)
{
    if (g_pe.on || (g_cc_who != PERSCHAR_LUCIA && g_cc_who != PERSCHAR_JASON))
        return;
    // Compare the visible body with the saved selection when diagnosing an outfit change.
    logf("copy modes: %s - mode %d (%s); %s%s", when, cpy_mode(), CPY_WHAT[cpy_mode()], cpy_now_line().c_str(), body_preset::worn_line().c_str());
}

// ---- "Their height too" under Copy > Body (modmee.ini copy_height, off by default). Pull request #59 asked for a person's
// face, body, skin and size on Lucia under her own hair. Head and Body did all of it but the size, which only a body of the
// other sex brought. A press with that person's body on puts their height on or takes it off again at once, as one Undo
// step: a click on their row would only say that their body is on already.
void cpy_height_press(int chip)
{
    const bool on = chip >= 0 && chip < 2 ? chip == 1 : !g_cfg.copy_height;
    const size_t before = g_cc_undo.size();
    std::string whose;
    bool read = false;
    const bool changed = body_preset::height_switch(on, whose, read);
    ini_set("copy_height", on ? "1" : "0");
    if (changed)
        cpy_name_step(g_cc_undo, before, on ? whose + "'s height" : whose + "'s height off");
    g_cc_note = on ? "Copy body brings the person's height too." : "Copy body leaves the height as it is.";
    if (on && !whose.empty() && !read)
        g_cc_note += CPY_NO_HEIGHT;
    else if (on && changed && cpy_too_small(g_cc_size))
        g_cc_note += cpy_small_note();
    else if (changed)
        g_cc_note += " " + whose + (on ? "'s height is on " + cpy_who() + " now." : "'s height is off again.") + " Undo (Ctrl+Z) goes back.";
    logf("copy modes: their height too %s (%s%s, size %.3f)", on ? "on" : "off", whose.empty() ? "no person's body on" : whose.c_str(),
         whose.empty() || read ? "" : ", height not read", g_cc_size);
}

// ---- bodyback: the Match strength row under Skin match (modmee.ini skin_match_gain, percent of the calibration): a press
// writes the ini, matches the records at once and what is worn next (one Undo step "skin match strength")
constexpr int CPY_GAINS[4] = {70, 100, 140, 180};
int cpy_gain_chip()
{
    int best = 0;
    for (int i = 1; i < 4; ++i)
        if (std::abs(CPY_GAINS[i] - g_cfg.skin_match_gain) < std::abs(CPY_GAINS[best] - g_cfg.skin_match_gain))
            best = i;
    return best;
}
void cpy_gain_press(int chip)
{
    const int pick = chip >= 0 && chip < 4 ? chip : (cpy_gain_chip() + 1) % 4;
    g_cfg.skin_match_gain = CPY_GAINS[pick];
    ini_set("skin_match_gain", std::to_string(CPY_GAINS[pick]));
    const size_t before = g_cc_undo.size();
    cc_mark(0x5B0F);
    body_preset::match_skin("the Match strength row");
    body_preset::rematch();
    cpy_name_step(g_cc_undo, before, "skin match strength");
    g_cc_note = "Skin match strength " + std::to_string(CPY_GAINS[pick]) + " %: the tones are matched again. Undo (Ctrl+Z) goes back.";
    logf("copy modes: skin match strength %d %%", CPY_GAINS[pick]);
}
// ---- bodysteal skin match row:
// "Skin match: Body to head | Head to body | Off" under the on-now line in Body and Head modes, and whenever a body or head
// is copied. A press: modmee.ini skin_match, then the tones of what is worn now matched again - one Undo step.
bool cpy_skin_row_shown(int mode)
{
    return mode == CPY_BODY || mode == CPY_HEAD || (body_preset::saved.body && body_preset::saved.who == g_cc_who) || g_wear.face.on() ||
           g_cc_zone[0] || g_cc_zone[1] || g_cc_zone[2];
}
int cpy_skin_chip() { return g_cfg.skin_match == 1 ? 0 : g_cfg.skin_match == 2 ? 1 : 2; }
std::string cpy_skin_line()
{
    auto say = [](int v) { return std::to_string(std::abs(v)) + (v > 0 ? " darker" : " lighter"); };
    // bodyback (C): which way to go by hand if a line stays at the neck. Verified in skin.inc (sk_zone_tone, zone mask 0x17):
    // the Body page's Skin tone moves the head AND the body (zones 0, 1, 2, 4) alike - it cannot close a neck line; the
    // match's strength is modmee.ini skin_match_gain (percent, 100 default)
    const std::string hand = " Still a line at the neck? Match strength: More if it is still the same way round, Less if it turned"
                             " the other way (" + std::to_string(g_cfg.skin_match_gain) + " % now). The Body page's Skin tone moves head"
                             " and body together and cannot close it.";
    if (g_cc_zone[0])
        return "Skin: the head " + say(g_cc_zone[0]) + " to meet the body's tone (the head and body worn now)." + hand;
    if (g_cc_zone[1] || g_cc_zone[2])
        return "Skin: the upper body " + say(g_cc_zone[1]) + ", the legs " + say(g_cc_zone[2]) + " to meet the head's tone (the head and body worn now)." + hand;
    if (!body_preset::wornNote.empty() && g_cfg.skin_match)
        return body_preset::wornNote;
    return g_cfg.skin_match ? "Skin: the copied part keeps its own tone where it is close or not measured." : "Skin match is off: the head and body keep their own tones.";
}
void cpy_skin_press(int chip)
{
    const int pick = chip >= 0 && chip < 3 ? chip : (cpy_skin_chip() + 1) % 3;
    const int mode = pick == 0 ? 1 : pick == 1 ? 2 : 0;
    g_cfg.skin_match = mode;
    ini_set("skin_match", std::to_string(mode));
    const size_t before = g_cc_undo.size();
    cc_mark(0x5B0E);
    const std::string note = body_preset::match_skin("the Skin match row");
    body_preset::rematch();  // bodyback: then from the head and body worn (the next tick)
    static const char* const WHAT[3] = {"skin match off", "skin: body to head", "skin: head to body"};
    cpy_name_step(g_cc_undo, before, WHAT[mode]);
    g_cc_note = (mode == 0 ? std::string("Skin match off: the head and body keep their own tones.") : note.empty() ? cpy_skin_line() : note) + " Undo (Ctrl+Z) goes back.";
    logf("copy modes: skin match %d (%s)", mode, WHAT[mode]);
}

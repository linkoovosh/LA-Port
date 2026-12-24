// The barber, make-up, nail and tattoo shops with a look on (#125, #68, #50, #100).
//
// The game shows each choice on a copy of the character and puts it on the character when it is bought. Each of these
// requests is a whole outfit: what the character wears, plus the choice. Up to 0.41.2 the look went on in its place
// and only the haircut and its colour were taken over. Make-up, beards, nails, tattoos and earrings never showed (#125: the game
// asked for the 30 pieces worn and then for the same 30 with make-up, and got the 30 back), a choice was not kept, and
// one made in F5 blocked the shop's for good (#50).
//
// Here the choice is the difference to the first outfit that copy was given: cosmetics only, never a head, a body,
// clothes or the lead's own skin. It goes on over the look. What the character is then dressed in was bought: it
// becomes a pick of the wardrobe, so F5 shows it, can take it off, and saves it.
//
// GUESS: read from players' logs, not tried in the game. salon_picks=0 gives 0.41.2.
struct SalonChange {
    struct Kind { std::vector<Item> now, before, fresh, gone; };  // all of that kind, with the choice and before it
    std::map<int, Kind> kinds;
    bool any() const { return !kinds.empty(); }
};
struct SalonCopy {
    uintptr_t ped = 0, from = 0;  // the copy, and which routine of the game dresses it
    uint32_t who = 0, load = 0;
    double at = -1e9;
    std::vector<Item> first, last;
};
struct Salon {
    std::array<SalonCopy, 8> copies;
    SalonChange shown, bought;  // on a copy now; on the character, not yet a pick
    std::vector<Item> list;     // the whole outfit shown last
    uintptr_t ped = 0, actor = 0;
    uint32_t who = 0, load = 0, bought_who = 0, bought_load = 0;
    double at = -1e9;
} g_salon;

bool salon_kind(int k) { return story_style::cosmetic(k) || (k >= 39 && k <= 41); }  // hair to tattoos, piercings, grills, chest hair
bool salon_piece(const Item& i)
{
    return i.h && !gt_preview_piece(i) && !story_body::essential(story_body::place(i.h)) &&
           !story_body::identity_piece(story_body::jason, i.h) && !story_body::identity_piece(story_body::lucia, i.h);
}
bool salon_whole(uint32_t who)
{
    return g_full_model && g_cfg.custom_looks && full_pick(who, who == PERSCHAR_JASON ? g_ol.model : g_cfg.src_model);
}
// Over a whole look every kind. On the own body the game's choices go on by themselves, except where a pick holds the kind.
bool salon_counts(uint32_t who, int k) { return salon_whole(who) || g_wear.has(k) || g_wear.was.count(k); }
bool salon_ready(uint32_t who)
{
    return g_cfg.salon_picks && who && who == g_cc_who && who == g_who_played && !g_wd_kind_slots.empty() && !g_game_cut &&
           !g_load_now && !g_load_screen && !g_story_manual && !g_story_editor_hide && !g_cc.open && !g_subj.on &&
           !g_pe.on && !g_bs_on && !g_gt_test && !g_wear_cross && !g_wd_bake_saved && !full_pending(who) &&
           !orig_due_for(who) && !shower_active(who);
}
bool salon_has(const std::vector<Item>& row, const Item& i) { return std::find(row.begin(), row.end(), i) != row.end(); }
bool salon_shares(const Item& a, const Item& b) { return wd_share_place(wd_places(a.h), wd_places(b.h)); }
// The same person in the same clothes: anything else is another outfit, not a choice.
bool salon_same(const std::vector<Item>& a, const std::vector<Item>& b)
{
    const auto body = [](const std::vector<Item>& row) {
        std::vector<Item> v;
        for (const auto& i : row) if (story_body::essential(story_body::place(i.h))) v.push_back(i);
        std::sort(v.begin(), v.end(), [](const Item& x, const Item& y) { return x.h == y.h ? x.v < y.v : x.h < y.h; });
        return v;
    };
    return gt_same_clothes(a, b) && body(a) == body(b);
}
SalonChange salon_change(const std::vector<Item>& first, const std::vector<Item>& game)
{
    SalonChange c;
    std::vector<Item> loose;
    for (const auto& i : game) {
        if (in(zt::CHILD_ITEMS, i.h)) return {};
        if (!salon_piece(i) || salon_has(first, i) || g_cfg.skip.count(i.h) || g_cfg.remove.count(i.h)) continue;
        if (const int k = wd_kind_of(i.h); salon_kind(k)) c.kinds[k].fresh.push_back(i);
        else loose.push_back(i);
    }
    // Taking something off counts only by itself. A request that adds a piece may simply not know one of ours.
    if (c.kinds.empty() && loose.empty())
        for (const auto& i : first)
            if (const int k = wd_kind_of(i.h); salon_piece(i) && salon_kind(k) && wd_can_none(k) && !salon_has(game, i)) c.kinds.try_emplace(k);
    // a part no kind is known for came with the rest of the choice; make-up is the one made of such parts
    if (!loose.empty()) {
        auto& home = c.kinds.empty() || c.kinds.count(story_style::makeup) ? c.kinds[story_style::makeup] : c.kinds.begin()->second;
        home.fresh.insert(home.fresh.end(), loose.begin(), loose.end());
    }
    for (auto& [k, x] : c.kinds) {
        for (const auto& i : first) if (salon_piece(i) && wd_kind_of(i.h) == k) {
            x.before.push_back(i);
            if (!salon_has(game, i)) x.gone.push_back(i);
        }
        for (const auto& i : game) if (salon_piece(i) && wd_kind_of(i.h) == k) x.now.push_back(i);
    }
    return c;
}
// One kind of the choice over a row: a whole outfit, or the wardrobe's picks of that kind (without the look's own).
void salon_over(std::vector<Item>& row, int k, const SalonChange::Kind& x, const std::vector<Item>* own = nullptr)
{
    const bool one = !wd_stack(k), tattoo = k == story_style::ink;
    const auto kin = [&](const Item& i) { return wd_kind_of(i.h) == k; };
    std::erase_if(row, [&](const Item& i) {
        if (story_body::essential(story_body::place(i.h)) || gt_preview_piece(i)) return false;
        if (wd_item_in(x.fresh, i.h) || wd_item_in(x.gone, i.h) || (kin(i) && (one || x.now.empty()))) return true;
        // tattoos lie over each other; anything else has its place to itself. A product stands for its parts.
        const auto shares = [&](const Item& a) { return salon_shares(a, i); };
        return !tattoo && (std::any_of(x.fresh.begin(), x.fresh.end(), shares) ||
                           (kin(i) && std::any_of(x.gone.begin(), x.gone.end(), shares)));
    });
    const auto add = [&](const Item& i) {
        if (!contains(row, i.h) && !(own && contains(*own, i.h))) row.push_back(i);
    };
    // what stays on of a product that was replaced in part
    if (!tattoo)
        for (const auto& i : x.now)
            if (!wd_item_in(x.fresh, i.h) &&
                std::none_of(row.begin(), row.end(), [&](const Item& r) { return kin(r) && salon_shares(r, i); })) add(i);
    for (const auto& i : x.fresh) add(i);
}
// {}: it would not hold, the outfit wanted stays as it is.
std::vector<Item> salon_put(uint32_t who, const std::vector<Item>& want, const SalonChange& c)
{
    auto row = want;
    for (const auto& [k, x] : c.kinds) if (salon_counts(who, k)) salon_over(row, k, x);
    if (row.empty() || row.size() > GT_MAX || !story_ok(who, row)) return {};
    return row;
}
// The choice into the outfit about to go on, if the game takes it. false: as 0.41.2 would dress them.
bool salon_lay(uint32_t who, std::vector<Item>& want, const SalonChange& c, uint64_t token)
{
    if (want.empty() || !c.any() || !salon_ready(who)) return false;
    auto with = salon_put(who, want, c);
    if (with.empty()) return false;
    if (with == want) return true;
    int i = gt_out_find(with);
    std::string why;
    if (i < 0) i = gt_out_make(with, &why);
    uint64_t rec = 0;
    const int fit = i < 0 ? 0 : gt_fits_raw(g_gt_outs[static_cast<size_t>(i)].look, token, &rec);
    if (fit != 1 && fit != -1) {
        gt_say("salon: the look with the choice cannot go on (%s) - without it", why.empty() ? "the dress routine's checks" : why.c_str());
        return false;
    }
    want = std::move(with);
    return true;
}
std::string salon_text(const SalonChange& c)
{
    std::string s;
    for (const auto& [k, x] : c.kinds) {
        char b[24];
        snprintf(b, sizeof b, "%skind %d:", s.empty() ? "" : ", ", k);
        s += b;
        for (const auto* row : {&x.gone, &x.fresh})
            for (const auto& i : *row) {
                if (s.size() > 400) return s + " ...";
                snprintf(b, sizeof b, " %c%08x:%08x", row == &x.gone ? '-' : '+', i.h, i.v);
                s += b;
            }
    }
    return s;
}
// Every request for a copy of the character, before anything else is decided: what the player chose on it. caller 0: a
// request the gate missed, read off the copy.
SalonChange salon_request(uint32_t who, uintptr_t ped, uintptr_t caller, const std::vector<Item>& game)
{
    auto& s = g_salon;
    if (!g_cfg.salon_picks || g_wd_kind_slots.empty() || game.empty()) return {};
    SalonCopy* c = &s.copies[0];
    for (auto& x : s.copies) {
        if (x.ped == ped) { c = &x; break; }
        if (x.at < c->at) c = &x;
    }
    if (c->ped != ped || (caller && c->from && c->from != caller) || c->who != who || c->load != g_load_over_gen ||
        g_now - c->at > 600.0 || !salon_same(c->first, game)) {
        *c = {ped, caller, who, g_load_over_gen, g_now, game, game};  // a new copy, page or outfit
        if (s.ped == ped) s.shown = {};
        return {};
    }
    c->at = g_now;
    c->last = game;
    if (caller) c->from = caller;
    auto change = salon_change(c->first, game);
    if (change.any()) {
        // A scene gives its own copy make-up and bruises too: that is nothing the player chose, and it must not become a
        // pick when they are dressed the same way later. What was chosen before the scene stays chosen.
        if (salon_ready(who)) {
            s.shown = change;
            s.list = game;
            s.ped = ped, s.actor = real_player_ptr();
            s.who = who, s.load = g_load_over_gen, s.at = g_now;
        }
    } else if (s.ped == ped) {
        s.shown = {};
    }
    return change;
}
// The character is dressed in what the copy showed last.
bool salon_is_bought(uint32_t who, uintptr_t actor, const std::vector<Item>& game)
{
    const auto& s = g_salon;
    if (!s.shown.any() || !salon_ready(who) || s.who != who || s.load != g_load_over_gen || s.actor != actor || g_now - s.at > 600.0)
        return false;
    bool added = false;
    for (const auto& [k, x] : s.shown.kinds) {
        for (const auto& i : x.fresh) {
            if (!salon_has(game, i)) return false;
            added = true;
        }
        for (const auto& i : x.gone) if (salon_has(game, i)) return false;
    }
    return added || salon_same(s.list, game);
}
void salon_bought(uint32_t who)
{
    auto& s = g_salon;
    s.bought = std::move(s.shown);
    s.shown = {};
    s.bought_who = who, s.bought_load = g_load_over_gen;
    for (auto& c : s.copies) if (c.who == who) c.first = c.last;  // the next choice starts from here
    gt_say("salon: %s bought %s", who == PERSCHAR_JASON ? "Jason" : "Lucia", salon_text(s.bought).c_str());
}
// The mod's tick: what was bought becomes a pick of the wardrobe.
void salon_keep()
{
    auto& s = g_salon;
    if (!s.bought.any()) return;
    const uint32_t who = s.bought_who;
    if (!g_cfg.salon_picks || s.bought_load != g_load_over_gen || who != g_who_played || who != g_cc_who) {
        s.bought = {};
        return;
    }
    if (g_cc.open || g_subj.on || g_pe.on || g_bs_on || g_wear_cross) return;  // never into an open editor
    const SalonChange c = std::move(s.bought);
    s.bought = {};
    const std::vector<Item>* own = !salon_whole(who) ? nullptr : who == PERSCHAR_JASON ? &g_ol.items : &g_src_items;
    const bool waiting = g_gt_pend >= 0 && g_story_pending.set == g_wd_gen;  // the outfit on its way has the choice in it
    int kept = 0;
    for (const auto& [k, x] : c.kinds) {
        if (!salon_counts(who, k)) continue;
        auto picks = g_wear.has(k) ? g_wear.kinds.at(k) : std::vector<Item>{};
        salon_over(picks, k, x, own);
        if (picks.size() > 64) continue;  // more than a saved character holds
        auto off = g_wear.tattoo_off;
        if (k == story_style::ink) {
            const auto& fresh = x.fresh;
            std::erase_if(off, [&](const Item& i) { return wd_item_in(fresh, i.h); });
            for (const auto& i : x.gone) if (!wd_item_in(off, i.h) && off.size() < 64) off.push_back(i);
        }
        // Nothing of ours left in the kind: taken off altogether, or the look's own again.
        const bool none = picks.empty() && (x.now.empty() ? wd_can_none(k) : k == story_style::ink && !off.empty());
        if (picks.empty() && !none && !g_wear.has(k)) continue;  // one piece of the look's own stack: not a pick
        if (!g_wear.was.count(k)) g_wear.was[k] = x.before;
        if (picks.empty() && !none) g_wear.forget(k);
        else g_wear.kinds[k] = std::move(picks);
        if (k == story_style::ink && g_wear.has(k)) g_wear.tattoo_off = std::move(off);
        gt_note_pick(g_wear, k, who);  // a later choice of the game's wins over it, as over one of F5's
        ++kept;
    }
    if (!kept) return;
    ++g_wd_gen;
    cc_touch();
    if (waiting) g_story_pending.set = g_wd_gen;
    logf("salon: %s keeps what was bought over the look: %s (salon_picks=1; F5 shows it and takes it off)",
         who == PERSCHAR_JASON ? "Jason" : "Lucia", salon_text(c).c_str());
}

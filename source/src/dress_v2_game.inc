// ------------------------------------------------------------------------------------------------
// dress_v2_game.inc - dress_v2's glue to the game's state (dress_v2.inc has the composer; this comes after dressgate.inc
// and anatomy.inc). modmee.ini dress_v2=0: dv2_arm leaves every hook null and nothing here runs - the build dresses
// exactly as before. dress_v2=1: the dress gate's own-body path and every list the gate gives the played body go through
// the layer stack and per-piece admission; the F5 copy starts from the played body's list; Copy clothes, People's
// outfit and the wardrobe lists offer every piece to anyone (lc_put, su_pp_pick, wd_ui_sex).
// Runs inside the dress gate's callback too: no natives here (reads of memory and the mod's own state only).
// ------------------------------------------------------------------------------------------------
dv2::Memory g_dv2_mem;        // pieces the game refused in a request (under the gate's lock, as every put-on of the mod's)
dv2::Memo g_dv2_played[2];    // the composer's last list for the played Lucia [0] / Jason [1]
std::string g_dv2_said[4];    // the last held / dropped / invariant lines (said once per change)
inline int dv2_ix(uint32_t who) { return who == PERSCHAR_JASON ? 1 : 0; }
inline const char* dv2_name(uint32_t who) { return who == PERSCHAR_JASON ? "Jason" : "Lucia"; }

// ---- the hooks the core asks
uint32_t dv2_h_slot(uint32_t h) { return dv2_slot(h); }
bool dv2_h_stack(uint32_t h) { return wd_stack(dv2_kind(h)); }
bool dv2_h_essential(uint32_t h)
{
    // The live catalog may not have seen this model yet.
    return story_body::essential(story_body::place(h)) || story_body::essential(dv2_slot(h)) ||
           in(zt::HEADS, h) || in(zt::BODY_UPPER, h) || in(zt::BODY_LOWER, h);
}
bool dv2_h_child(uint32_t h) { return in(zt::CHILD_ITEMS, h); }
uint64_t dv2_h_owner(uint32_t h)
{
    const WdExtra* x = wd_extra(h);
    return x ? x->model : 0;
}
// only an owner the wardrobe's hold saw out of memory counts as out (an owner nobody tracks: not known, not held out -
// the request itself then says, and the refusal memory takes it)
bool dv2_h_owner_in(uint64_t m)
{
    const auto it = g_wd_owner.find(m);
    return it == g_wd_owner.end() || g_now - it->second.last > 30.0 || it->second.in;
}
bool dv2_h_listed(uint32_t h)
{
    const WdExtra* x = wd_extra(h);
    return x && x->kind >= 0;
}
const dv2::Hooks& dv2_hooks()
{
    static const dv2::Hooks k = [] {
        dv2::Hooks h;
        h.slot = dv2_h_slot;
        h.stack = dv2_h_stack;
        h.layers = [](uint32_t a,uint32_t b) {return wd_layers(dv2_kind(a),dv2_kind(b));};
        h.essential = dv2_h_essential;
        h.child = dv2_h_child;
        h.owner = dv2_h_owner;
        h.owner_in = dv2_h_owner_in;
        h.listed = dv2_h_listed;
        return h;
    }();
    return k;
}
void dv2_say(int slot, const std::string& line)
{
    if (line == g_dv2_said[slot])
        return;
    g_dv2_said[slot] = line;
    if (!line.empty())
        logf("%s", line.c_str());
}

// ---- admission of a list the gate gives the played body (or its copy): a piece held out drops out alone
std::vector<Item> dv2_admit_list(uint32_t who, std::vector<Item> want, const std::vector<Item>& worn)
{
    if (!g_cfg.dress_v2 || want.empty())
        return want;
    // a person's piece refused while its owner was out: tried again once the wardrobe's hold sees the owner in (the old
    // memory ended its wait then too: wear.inc wd_owner_in)
    for (const auto& i : want) {
        if (g_dv2_mem.usable(i.h, g_now))
            continue;
        const WdExtra* x = wd_extra(i.h);
        const auto it = x && x->model ? g_wd_owner.find(x->model) : g_wd_owner.end();
        if (it != g_wd_owner.end() && it->second.in && g_now - it->second.last <= 30.0 && wd_extra_usable(i.h))
            g_dv2_mem.forget(i.h);
    }
    auto a = dv2::admit(want, worn, dv2_hooks(), g_dv2_mem, g_now);
    if (a.child) {
        dv2_say(0, std::string("dress v2: ") + dv2_name(who) + " - a child's body part in the list: nothing of ours (the game's outfit stays)");
        return {};
    }
    std::string l;
    for (const auto& x : a.held) {
        char b[96];
        snprintf(b, sizeof b, "%08x (%s) ", x.h, dv2::why_name(x.why));
        l += b;
    }
    dv2_say(0, l.empty() ? std::string() : std::string("dress v2: ") + dv2_name(who) + " - held out of the request, the rest goes on: " + l);
    return std::move(a.items);
}
std::vector<Item> dv2_admit_hook(uint32_t who, std::vector<Item> want, const std::vector<Item>& game)
{
    return dv2_admit_list(who, std::move(want), game);
}

// ---- the dress gate's own-body path (gt_compose with no look on): the pieces the old path chose (the set laid over the
// game's outfit, the game's garments where the game made a choice, the anatomy chosen), put in their layers: BODY (head,
// body, appearance) -> ANATOMY -> WARDROBE (garments). The game's order is kept; new pieces follow in layer order.
// true: `out` is the answer (empty: the game's outfit stays as it is).
bool dv2_own(uint32_t who, const std::vector<Item>& game, std::vector<Item>& out)
{
    if (!g_cfg.dress_v2)
        return false;
    auto selected = wd_on_main(game, who);
    const bool native = gt_keep_native_jason(who, game, selected);
    std::vector<Item> merged = native ? std::move(selected) : retain_layers(who, std::move(selected), game);
    out.clear();
    if (merged.empty())
        return true;
    std::vector<Item> anat = merged;
    std::vector<Item> layers[dv2::NLAYERS];
    for (const auto& i : merged) {
        if (!contains(anat, i.h))
            continue;  // taken off by the anatomy choice
        layers[gt_preview_piece(i) ? dv2::WARDROBE : dv2::BODY].push_back(i);
    }
    for (const auto& i : anat)
        if (!contains(merged, i.h))
            layers[dv2::ANATOMY].push_back(i);
    auto c = dv2::compose(layers, game, dv2_hooks());
    if (c.child) {
        dv2_say(1, std::string("dress v2: ") + dv2_name(who) + " - a child's body part: nothing of ours");
        return true;
    }
    std::string l;
    for (const auto& d : c.dropped) {
        char b[96];
        snprintf(b, sizeof b, "%08x (%s) ", d.h, d.why);
        l += b;
    }
    dv2_say(1, l.empty() ? std::string() : std::string("dress v2: ") + dv2_name(who) + " - the layer stack left out: " + l);
    out = dv2_admit_list(who, std::move(c.items), game);
    return true;
}

// ---- the played body's list (the invariant's one side): what the gate gives the played one, from the game's outfit
void dv2_note_played(uint32_t who, uintptr_t actor, const std::vector<Item>& list)
{
    if (!g_cfg.dress_v2 || list.empty() || (who != PERSCHAR_LUCIA && who != PERSCHAR_JASON))
        return;
    auto& m = g_dv2_played[dv2_ix(who)];
    m.items = list, m.actor = actor, m.load = g_load_over_gen, m.set = g_wd_gen, m.at = g_now;
}
const dv2::Memo* dv2_played_fresh(uint32_t who)
{
    const auto& m = g_dv2_played[dv2_ix(who)];
    return m.fresh(real_player_ptr(), g_load_over_gen, m.set) ? &m : nullptr;
}
void dv2_invariant_say(uint32_t who, const char* when, const std::vector<Item>& copy, const std::vector<Item>& played)
{
    const bool eq = dv2::same_list(copy, played);
    char b[160];
    snprintf(b, sizeof b, "dress v2: invariant %s %s - the copy's list %zu, the played one's %zu, equal=%d; ", dv2_name(who), when, copy.size(), played.size(), eq ? 1 : 0);
    dv2_say(2, b + dv2::list_diff(copy, played));
}

// ---- the F5 copy: the same list as the played one. The wardrobe's copy tick starts from the played one's list (the set is
// laid over it as before); the gate's answer to a re-dress of the copy keeps the played one's body layers and takes the
// game's garments (a shop preview on the copy) from the copy's own outfit.
bool dv2_copy_base(const CcDoll& d, std::vector<Item>& base)
{
    if (!g_cfg.dress_v2 || !wd_played_copy(d) || g_subj.cross)
        return false;
    const dv2::Memo* m = dv2_played_fresh(d.who);
    if (!m || !story_ok(d.who, m->items))
        return false;
    static uintptr_t said = 0;
    if (said != d.ptr) {
        said = d.ptr;
        logf("dress v2: the copy of %s starts from the played one's list (%zu pieces, made %.1f s ago) - its own read had %zu",
             dv2_name(d.who), m->items.size(), g_now - m->at, base.size());
        dv2_invariant_say(d.who, "at the open (lists)", base, m->items);
    }
    base = m->items;
    return true;
}
std::vector<Item> dv2_copy_want(uint32_t who, const std::vector<Item>& game)
{
    auto want = gt_copy_want(who, game);
    if (!g_cfg.dress_v2 || want.empty())
        return want;
    const dv2::Memo* m = dv2_played_fresh(who);
    if (!m)
        return want;
    std::vector<Item> out;
    for (const auto& i : m->items)
        if (!gt_preview_piece(i))
            out.push_back(i);
    for (const auto& i : want)
        if (gt_preview_piece(i) && !contains(out, i.h))
            out.push_back(i);
    // Keep the actor's body and the shop's verified preview, without
    // changing the cached outfit that a cancellation must restore.
    gt_whole_hair(who, game, out, &want);
    if (out.size() > GT_MAX || !story_ok(who, out))
        return want;
    dv2_invariant_say(who, "(the game re-dressed the copy)", out, m->items);
    return dv2_admit_list(who, std::move(out), game);
}

// ---- a request that drops a refused piece and goes on (gt_out_make): the piece is remembered as refused (and, a person's
// own piece, left out of the wardrobe's sets for its wait as before); a body part refused: the outfit is not ours
int dv2_make(std::vector<Item>& want, GtOut& o, std::string* why)
{
    std::vector<uint32_t> dropped;
    uint32_t last_bad = 0;
    int made = 0;
    const int r = dv2::make_dropping(
        want,
        [&](const std::vector<Item>& w, uint32_t& bad) {
            bad = ~0u;
            uint32_t at = 0;
            made = gt_make_raw(w.data(), static_cast<uint32_t>(w.size()), o.look, &o.state, &at);
            if (made == 1)
                return 0;
            if (made < 0 && at < w.size()) {
                bad = at;
                last_bad = w[at].h;
                wd_extra_refused(w[at].h);
            }
            return -1;
        },
        dv2_hooks(), g_dv2_mem, g_now, &dropped);
    if (!dropped.empty()) {
        std::string l;
        for (uint32_t h : dropped) {
            char b[16];
            snprintf(b, sizeof b, "%08x ", h);
            l += b;
        }
        logf("dress v2: the game refused %s- left out alone (tried again after its wait), %s", l.c_str(),
             r >= 0 ? "the rest is asked for" : "the rest could not be put together either");
    }
    if (r < 0 && why) {
        char b[96];
        if (made < 0)
            snprintf(b, sizeof b, "a piece the game refuses now (%08x)", last_bad);
        else
            snprintf(b, sizeof b, "it could not be put together");
        *why = b;
    }
    return r;
}

// ---- Copy clothes (creator.inc lc_put, dress_v2=1): a piece of a person's no wardrobe list has (a person of the street,
// or one read before its place was known) gets an entry of its own with its owner, so the set holds the owner's model
// while it is worn, like any person's piece (wear_ui.inc wd_hold_set). Adults only: never a child's model or piece.
// -1: not added. GUESS: a street person's piece may sit in another outfit of their model than the one held - then the
// game refuses it and the refusal memory leaves it out alone (dress v2 lines in the log).
int dv2_extra_add(uint32_t h, uint32_t v, uint64_t model, int kind, const std::string& who)
{
    if (!g_cfg.dress_v2 || !h || !model || kind < 0 || kind >= WD_N || !g_wd_extra_done || in(zt::CHILD_ITEMS, h) || model_child(model))
        return -1;
    if (const auto it = g_wd_extra_of.find(h); it != g_wd_extra_of.end())
        return static_cast<int>(it->second);
    WdExtra x;
    x.h = h, x.v = v, x.kind = kind, x.sex = 0, x.model = model;
    x.label = who + "'s " + WD_ONE[kind];
    x.low = wd_lower(x.label);
    const uint32_t e = static_cast<uint32_t>(g_wd_extra.size());
    g_wd_extra_of.emplace(h, e);
    g_wd_extra.push_back(std::move(x));
    if (static_cast<size_t>(kind) < g_wd_extra_kind.size())
        g_wd_extra_kind[static_cast<size_t>(kind)].push_back(e);
    logf("dress v2: %s (%08x) has a wardrobe entry now (%s, its owner %016llx held while it is worn)", g_wd_extra.back().label.c_str(), h, wd::CATS[kind].name,
         static_cast<unsigned long long>(model));
    wd_kept_copied(e);  // starred in an earlier session: this row takes over
    return static_cast<int>(e);
}

// ---- the switch: modmee.ini dress_v2 (load_cfg reads it into g_cfg.dress_v2; every hook asks it first and does nothing
// while it is 0, so the old path runs untouched). The hooks are set once when the core is loaded.
struct Dv2Arm {
    Dv2Arm()
    {
        g_dv2_own = dv2_own;
        g_dv2_admit = dv2_admit_hook;
        g_dv2_copy_base = dv2_copy_base;
    }
} g_dv2_arm;

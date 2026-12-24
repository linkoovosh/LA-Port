// ui1.inc (12-11) - the editor's Character page and its loading curtain (the game side of shopui.inc's ui1 parts).
// Included by creator.inc after wear_ui.inc, before cc_build. Game thread only.
//
// The Character page: who is in the editor, one click (or Enter) on a card switches - Lucia, Jason, any person of the
// world (the People list), the nearest person, and the saved characters of the one in the editor. It only calls what the
// who buttons and the Saved page already do (cc_who_ask, cc_slot_load, pe_put_saved): nothing new is asked of the game.
//
// The loading curtain: while a character comes into the editor its copy is made, dressed and its look put on. The
// panel covers the picture with these steps until the copy is calm. Every step is read from the copy's own state
// (g_doll, the wardrobe's put-on, the look machines) - never a timer. A 20 s cap lifts it anyway (logged), so a copy
// that never settles cannot hide the picture for good.

// ---- loading: the step the copy is at
// 0 nothing is loading; 1 the copy is being made; 2 it is being dressed; 3 its look is going on; 4 ready
int su_load_step()
{
    const CcDoll& d = g_doll;
    if (d.st == CcDoll::Off || d.st == CcDoll::Gone)
        return d.want && g_cc.open ? 1 : 0;
    if (d.st == CcDoll::Ask || d.st == CcDoll::Wait || d.st == CcDoll::Setup)
        return 1;
    // On: the copy stands there. Dressed: its own pieces mirrored, the wardrobe's put-on through (the gen it last put on
    // is the one picked now)
    if (d.mir != 0)
        return 2;
    if (!d.ptr)
        return 2;
    // Variant setup already streamed and verified the outfit on this copy.
    // The normal wardrobe is suspended until the draft is accepted.
    if (g_pe.on && variants::ui.page==variants::Browser::Preview)
        return g_pe.base_ok && variants::ui.checked ? 4 : 3;
    if (wd_copy_asking() || g_wd_copy_gen != g_wd_gen)
        return 2;
    // its look: a copy kept unseen until it wears the look, the look machines at work on it, a person's look going on
    if (d.veiled || g_ol_kick || ol_busy())
        return 3;
    if (g_pe.on && (g_pe.look_apply != 0 || !g_pe.base_ok))
        return 3;
    if (!g_pe.on && d.who == PERSCHAR_JASON && !d.model && g_ol.who == d.who && g_ol.st == OlState::On && g_ol.settled.size() == 1 && g_ol.settled[0].h == 1u)
        return 3;  // his look machine put the look on and has not yet seen what he shows after it
    return 4;
}
struct SuLoad {
    bool on = false;
    int step = 0, slot = 0;
    double t0 = 0, ready_at = 0;
    std::string who, how;
} g_sul;
// the curtain's own steps, by its own clock (cc_publish; with rows_once the ticks that leave the rows alone too). They only
// go forward while one character loads. Twice in one tick is the same as once
void su_load_tick()
{
    // F5CLEAN GUESS S1. 16:26:03.240 ready vs 05.235 first calm body. Only extend a curtain
    // already up on entry/remake. Never re-arm it on slider or wardrobe changes. If the body
    // never settles, after 3 s go back to the usual 350 ms wardrobe check and its existing cap.
    if (g_cfg.f5_reveal && g_sul.on && g_subj.on && !g_subj.cross && g_now - g_sul.t0 < 3.0 && !subj_body_ready())
        g_sul.ready_at = 0;
    SuLoad& L = g_sul;
    const int st = su_load_step();
    if (!g_cc.open || st == 0) {
        if (L.on)
            logf("ui1: loading %s ended at step %d after %.1f s (%s)", L.who.c_str(), L.step, g_now - L.t0, g_cc.open ? "the copy is gone" : "the editor closed");
        L = SuLoad{};
        return;
    }
    if (!L.on) {
        if (st != 1)
            return;  // only a copy seen from its start: an editor opened on a calm copy shows no curtain
        L.on = true, L.step = 1, L.t0 = g_now, L.ready_at = 0;
        const CcDoll& d = g_doll;
        const uint32_t who = d.want_who ? d.want_who : d.who;
        if (d.model || g_pe.on) {
            L.slot = 3;
            L.who = g_npc.label.empty() ? std::string("This person") : g_npc.label;
            L.how = "NPC preview only. Apply to all requires confirmation.";
        } else if (who == PERSCHAR_JASON) {
            L.slot = 2, L.who = "Jason";
            L.how = "Story character, in the clothes he wears in the game";
        } else {
            L.slot = 1, L.who = "Lucia";
            L.how = "Story character, in the clothes she wears in the game";
        }
        logf("ui1: loading %s into the editor", L.who.c_str());
    }
    if (st > L.step)
        logf("ui1: loading %s - step %d at %.2f s", L.who.c_str(), st, g_now - L.t0);
    L.step = std::max(L.step, st);
    if (st >= 4) {
        if (!L.ready_at)
            L.ready_at = g_now;
        if (g_now - L.ready_at >= 0.35) {  // calm for a moment: the curtain lifts
            logf("ui1: %s is ready in the editor after %.1f s", L.who.c_str(), g_now - L.t0);
            L = SuLoad{};
            return;
        }
    } else
        L.ready_at = 0;
    if (g_now - L.t0 > 20.0) {
        logf("ui1: loading %s still at step %d (now %d) after 20 s - the curtain lifts anyway", L.who.c_str(), L.step, st);
        L = SuLoad{};
        return;
    }
}
// fills the view's loading fields (cc_publish)
void su_load_fill(CcView& v)
{
    su_load_tick();
    const SuLoad& L = g_sul;
    if (!L.on)
        return;
    v.load = L.step;
    v.load_slot = L.slot;
    v.load_ms = static_cast<int>((g_now - L.t0) * 1000.0);
    if (g_cfg.rows_once)  // half seconds will do (the panel only asks whether it is long): the exact time made every tick a new menu to paint
        v.load_ms -= v.load_ms % 500;
    v.load_who = L.who;
    v.load_how = L.how;
}

// ---- the Character page
// the one in the editor: 1 Lucia, 2 Jason, 3 a person of the world (or the list of them), 0 not known
int su_who_editing()
{
    if (g_pe.on || g_npc_browse)
        return 3;
    return g_cc_who == PERSCHAR_JASON ? 2 : 1;
}
void su_who_card(CcView& v, int pic, const std::string& name, const std::string& sub, int act, int arg, bool on, bool rest = false)
{
    cc_row(v, 8, name, act, arg, sub, on);
    v.rows.back().pic = pic;
    v.rows.back().rest = rest;
    if (g_sul.on && act == A_WHO_CARD && g_sul.slot == (arg == 4 ? 3 : arg))
        v.rows.back().frac = 1.f;  // its card shows that it is loading
}
// ui3 (12-19, the owner: "Think hard about interactions and make the options streamlined"): the Character page's 8 places of
// saved characters, as a strip of tiles under the who cards. Enter / A / a click on a used place tries it on (one undo step);
// KEEP, or Enter / A on it again, keeps it; Esc / B takes it back off. An empty place saves the look into that place; SAVE LOOK
// takes the next empty one. A used place is written over only through its MORE (the Menu key, the pad's X, its ...) ->
// Replace, pressed twice. Saved characters past place 8 stay on the Saved characters page (a row here leads there).
// Its words: "Saved looks N/8", "Look N" (SU_STRIP_N, su_look_title: creator.inc, by Ui3Try).
bool su_ui3_try_live()  // the saved character tried on is still the look's last step (no edit, undo or switch since)
{
    return g_ui3_try.n && g_ui3_try.who == g_cc_who && g_cc_undo.size() == g_ui3_try.depth && !g_cc_undo.empty() &&
           g_cc_undo.back().what == g_ui3_try.what;
}
void su_slot_strip(CcView& v, const std::string& who)
{
    const CcSlot* at[SU_STRIP_N + 1] = {};
    int used = 0, past = 0;
    for (const CcSlot& s : g_cc_slots)
        if (s.n >= 1 && s.n <= SU_STRIP_N)
            at[s.n] = &s, ++used;
        else
            ++past;
    if (g_ui3_try.n && !su_ui3_try_live())
        g_ui3_try = {};  // (changed since: what is on now is the look)
    if (g_ui3_slot_more && (g_ui3_slot_more > SU_STRIP_N || !at[g_ui3_slot_more]))
        g_ui3_slot_more = 0;
    char b[96];
    snprintf(b, sizeof b, "Saved looks  %d/%d", used, SU_STRIP_N);
    cc_row(v, 2, b);
    auto fold = [&](int n) {  // a used place's MORE, under its line
        const CcSlot& s = *at[n];
        const bool armed = g_ui3_arm_n == n && g_now - g_ui3_arm_t < 4.0;
        cc_row(v, 2, su_look_title(s.custom, s.n) + ": more");
        cc_row(v, 0, "Replace with this look", A_UI3_SLOT, 0, armed && g_ui3_arm_op == 0 ? "press again" : "press twice");
        v.rows.back().transaction = g_cc_who;
        cc_row(v, 0, "Rename", A_UI3_SLOT, 1, "type a new name");
        v.rows.back().transaction = g_cc_who;
        cc_row(v, 0, "Load only a part", A_UI3_SLOT, 3, "face, body, hair, clothes...");
        v.rows.back().transaction = g_cc_who;
        cc_row(v, 0, "Remove", A_UI3_SLOT, 2, armed && g_ui3_arm_op == 2 ? "press again" : "press twice");
        v.rows.back().transaction = g_cc_who;
    };
    for (int n = 1; n <= SU_STRIP_N; ++n) {
        if (const CcSlot* s = at[n]) {
            const bool trying = g_ui3_try.n == n && g_ui3_try.page == P_WHO;
            cc_row(v, 8, su_look_title(s->custom, s->n), A_SLOT, n, trying ? "trying on" : who + " - " + s->label, g_ui3_slot_more == n);
            v.rows.back().pic = 3;
            v.rows.back().sub = s->label;
        } else {
            cc_row(v, 8, "Save here", A_SLOT_NEW, n, "Empty place " + std::to_string(n));
            v.rows.back().pic = 6;
        }
        v.rows.back().gx = (n - 1) % 4;
        v.rows.back().transaction = g_cc_who;
        if (n % 4 == 0 && g_ui3_slot_more > n - 4 && g_ui3_slot_more <= n)
            fold(g_ui3_slot_more);
    }
    if (past)
        cc_row(v, 0, "All saved looks", A_UI3_SLOT, 4, std::to_string(past) + " more past Look " + std::to_string(SU_STRIP_N));
}
void su_who_build(CcView& v)
{
    v.keys = "Type to search   Up/Down choose   Enter: switch   PgUp/PgDn page   Esc or F5 close";
    const std::string q = wd_lower(g_cc.search);
    auto hit = [&](const std::string& t) { return q.empty() || wd_lower(t).find(q) != std::string::npos; };
    cc_row(v, 3, g_cc.search, A_SEARCH, 0, "Search characters - just type");
    const int ed = su_who_editing();
    const int look = cc_look_now();
    const std::string own = look == -1 ? "own look" : look >= 0 ? "the look of " + g_people[static_cast<size_t>(look)].second : "someone's look";
    const bool can = cc_who_state() != 0;
    size_t shown = 0;
    if (hit("Lucia") || hit("Jason")) {
        cc_row(v, 2, "Story characters");
        if (hit("Lucia"))
            su_who_card(v, 0, "Lucia", ed == 1 ? "In the editor now - " + own : "Story character", A_WHO_CARD, 1, ed == 1, ed != 1 && !can), ++shown;
        if (hit("Jason"))
            su_who_card(v, 1, "Jason", ed == 2 ? "In the editor now - " + own : "Story character", A_WHO_CARD, 2, ed == 2, ed != 2 && !can), ++shown;
    }
    const std::string anyone = "Any person";
    if (g_pe.on || hit(anyone) || hit("people") || hit("nearest")) {
        cc_row(v, 2, "People of the world");
        if (g_pe.on)
            su_who_card(v, 4, g_pe.label, "In the editor now - a person of the world" + std::string(g_pe.dirty ? ", private draft" : g_pe.saved ? ", applied to world" : ""),
                        A_WHO_CARD, 3, true), ++shown;
        if (hit(anyone) || hit("people")) {
            if (g_people.empty())
                people_load();
            su_who_card(v, 2, anyone, g_pe.on ? "Choose someone else from the list" : "Choose from " + std::to_string(g_people.size()) + " people of the world", A_WHO_CARD, 3,
                        !g_pe.on && g_npc_browse), ++shown;
        }
        if (hit("The nearest person") || hit("nearest"))
            su_who_card(v, 5, "The nearest person", "Stand within 4 m of them", A_WHO_CARD, 4, false), ++shown;
    }
    // saved characters of the one in the editor (a person: the saved characters that can go on them)
    char b[96];
    if (g_pe.on) {
        if (g_now - g_pe_slots_at > 3.0)
            pe_slots_scan();
        size_t n = 0;
        for (const PeSlot& ps : g_pe_slots)
            n += hit(ps.label) ? 1 : 0;
        if (n) {
            snprintf(b, sizeof b, "Saved characters  %zu", n);
            cc_row(v, 2, b);
            for (size_t i = 0; i < g_pe_slots.size(); ++i) {
                const PeSlot& ps = g_pe_slots[i];
                if (!hit(ps.label))
                    continue;
                snprintf(b, sizeof b, "Put on %s - %d change%s", g_pe.label.c_str(), ps.changes, ps.changes == 1 ? "" : "s");
                su_who_card(v, 3, ps.label, b, A_PE_SLOT, static_cast<int>(i), false), ++shown;
            }
        }
    } else if (!g_npc_browse && cc_ui3_on() && q.empty()) {  // ui3: the strip of 8 places
        if (g_now - g_cc_slots_at > 3.0)
            cc_slots_scan();
        su_slot_strip(v, ed == 2 ? "Jason" : "Lucia");
        ++shown;
        v.keys = "Type to search   Arrows choose   Enter: try on, again: keep   Menu or pad X: more   Esc: back   F5 close";
    } else if (!g_npc_browse) {
        if (g_now - g_cc_slots_at > 3.0)
            cc_slots_scan();
        const std::string who = ed == 2 ? "Jason" : "Lucia";
        size_t n = 0;
        for (const CcSlot& s : g_cc_slots)
            n += hit(ix::slot_title(s.custom,s.n) + " " + s.label) ? 1 : 0;
        if (n) {
            snprintf(b, sizeof b, "Saved characters  %zu", n);
            cc_row(v, 2, b);
            for (const CcSlot& s : g_cc_slots) {
                if (!hit(ix::slot_title(s.custom,s.n) + " " + s.label))
                    continue;
                if (s.changes && s.picks)
                    snprintf(b, sizeof b, "%s - %s, %d slider%s, %d piece%s", who.c_str(), s.label.c_str(), s.changes, s.changes == 1 ? "" : "s", s.picks, s.picks == 1 ? "" : "s");
                else
                    snprintf(b, sizeof b, "%s - %s", who.c_str(), s.label.c_str());
                su_who_card(v, 3, ix::slot_title(s.custom,s.n), b, A_SLOT, s.n, false), ++shown;
                v.rows.back().transaction=g_cc_who;
            }
        }
    }
    if (!shown)
        cc_row(v, 4, "Nobody here fits '" + g_cc.search + "'. Clear the search box, or open 'Any person' to search everyone.");
    else if (cc_ui3_on() && q.empty() && !g_pe.on && !g_npc_browse)
        cc_row(v, 4, "A card switches who is in the editor. A saved character is tried on first: Enter or KEEP keeps it, Esc goes back.");
    else
        cc_row(v, 4, "One click or Enter switches. What you changed on the one in the editor stays on them.");
}
// a card of the Character page pressed
void su_who_pick(int a)
{
    const int ed = su_who_editing();
    if ((a == 1 || a == 2) && ed == a) {
        g_cc_note = std::string(a == 1 ? "Lucia" : "Jason") + " is in the editor now.";
        return;
    }
    if (a == 3 && g_pe.on) {  // the person in the editor: their page; "Any person": the list
        cc_who_ask(3);
        return;
    }
    logf("ui1: Character page - %s chosen", a == 1 ? "Lucia" : a == 2 ? "Jason" : a == 3 ? "any person" : "the nearest person");
    cc_who_ask(a);
}
// any colour's presets (the swatch row): one press sets the colour, strength and brightness, any colour on
void su_hc_recent_push(int t, int h, int s, int v);  // (below)
bool su_hc_paint(int t, int h, int s, int v, int action)
{
    const HcPick pick = !t && g_hc_mode==HcMode::Advanced ? g_hc_pick : HcPick{};
    HcCol next = g_cc_hair.t[t];
    if (!t && !next.on) {
        next=HcCol{};
        if ((pick != HcPick{} || g_hc_mode==HcMode::Tips) && !hc_begin(next)) {
            g_cc_note = "Choose a base colour or wait for the hair to load.";
            return false;
        }
    }
    if (!t)
        hc_edit(next,g_hc_mode,pick,h,s,v);
    else
        next.on = true, next.h = h, next.s = s, next.v = v;
    if (next != g_cc_hair.t[t]) {
        cc_mark(action * 4096 + 100 + (t ? 75 : 25*int(g_hc_mode)) + 5*pick.group + pick.part);
        g_cc_hair.t[t] = next;
        cc_touch();
    }
    return true;
}
void su_hc_preset(int t, int chip)
{
    if (t < 0 || t >= HC_N || g_pe.on || chip < 0 || chip >= SU_HC_NPRESET)
        return;
    const SuHcPreset& p = SU_HC_PRESETS[chip];
    if (!su_hc_paint(t, p.h, p.s, p.v, A_HC_PRESET))
        return;
    su_hc_recent_push(t, p.h, p.s, p.v);
    g_cc_note = std::string(t ? hc_target_title(t) : "The hair") + ": " + p.name + " (Undo goes back).";
    logf("creator: any colour - %s preset %s", t ? hc_target_name(t) : "hair", p.name);
}
// which preset the colour is now (-1: none)
int su_hc_preset_now(const HcCol& c)
{
    for (int i = 0; i < SU_HC_NPRESET; ++i)
        if (c.h == SU_HC_PRESETS[i].h && c.s == SU_HC_PRESETS[i].s && c.v == SU_HC_PRESETS[i].v)
            return i;
    return -1;
}
// a wardrobe page's kinds strip: the pieces of each kind that the list offers (counted once per body and filter)
void su_kind_counts(CcView& v, const std::vector<int>& kinds, int sex)
{
    static std::map<int, int> cache;
    static int cache_key = -1;
    const int key = (sex ? sex : 3 + wd_body_sex()) * 4 + (wd_kits_ready() ? 1 : 0) + (g_pe.on ? 2 : 0) + (static_cast<int>(g_wd_extra.size()) << 5);
    // An owner arriving or a cooldown expiring can make a piece visible again.
    // Recount only when the set of temporarily unavailable pieces changes.
    static std::vector<uint32_t> last_unavailable, unavailable;
    unavailable.clear();
    for (const auto& [h, state] : g_wd_extra_off)
        if (g_now < state.until) unavailable.push_back(h);
    if (key != cache_key || last_unavailable != unavailable) {
        cache.clear();
        cache_key = key;
        last_unavailable = unavailable;
    }
    for (int k : kinds) {
        auto it = cache.find(k);
        if (it == cache.end()) {
            int n = 0;
            for (uint16_t i : wd_kind_list(k))
                n += (k == 19 || wd_fits(wd::PIECES[i], sex)) && wd_usable(wd::PIECES[i]) ? 1 : 0;
            if (static_cast<size_t>(k) < g_wd_extra_kind.size())
                for (uint32_t xi : g_wd_extra_kind[static_cast<size_t>(k)])
                    n += wd_extra_visible(g_wd_extra[xi], sex) ? 1 : 0;
            it = cache.emplace(k, n).first;
        }
        v.kind_count.push_back(it->second);
    }
}

// ---- ui1 snap 2 (12-11, owner: "Really need item preview cards, hair color wheel if possible, and more polish too") ----

// The tattoos' body area of a catalog piece: from the appearance pages of its parts (Z-ROX: Face, Chest, Back,
// Stomach); nullptr when none of its parts is on those pages (then the place's number names it)
const char* su_tattoo_area(uint16_t i)
{
    if (i >= g_wd_kits.size())
        return nullptr;
    for (uint32_t x : g_wd_kits[i].items) {
        const int sp = appear_sub(x);
        if (sp >= 20 && sp <= 23)
            return zt::APPEAR_SUB_NAME[sp];
    }
    return nullptr;
}
// ui2: the tattoo places' own names. The game's place ids are joaat("tattoo" + part + side + position), lowercase, no
// separators (e.g. 399a9c28 = "tattoostomach", 256a3a62 = "tattooankleltout"); 83 of the 109 places the log lists were
// found offline by trying body words. A place not in the table keeps "<area> <number>" (and is logged once).
struct SuTatPlace {
    uint32_t h;
    const char* n;
};
const SuTatPlace SU_TAT_PLACES[] = {
    {0x012a53de, "Leg sleeve, right"},  // tattoolegsleevert
    {0x082cae2b, "Ear, right lower"},  // tattoofaceearrtlwr
    {0x089b9d09, "Arm sleeve, right"},  // tattooarmsleevert
    {0x0c401bc2, "Lower back"},  // tattoobacklwr
    {0x0d1f1b4d, "Whole back"},  // tattoobackfull
    {0x0d9b4bc4, "Back"},  // tattoobackctr
    {0x12926679, "Neck, front"},  // tattooneckctr
    {0x13090c0c, "Upper back"},  // tattoobackupr
    {0x1509eaff, "Hand, left"},  // tattoohandlt
    {0x16af092e, "Chest, left"},  // tattoochestlt
    {0x17c09418, "Upper arm, right back"},  // tattooarmuprrtbck
    {0x17cafac2, "Hip, right"},  // tattoohiprt
    {0x1f5890a9, "Hip, left"},  // tattoohiplt
    {0x256a3a62, "Ankle, left outer"},  // tattooankleltout
    {0x25c3fbe2, "Lower back, centre"},  // tattoobacklwrctr
    {0x28286d14, "Chest, centre"},  // tattoochestctr
    {0x2b32474f, "Middle of the back"},  // tattoobackmid
    {0x2e3ff261, "Arm sleeve, left"},  // tattooarmsleevelt
    {0x2efc9cdc, "Upper back, left"},  // tattoobackuprlt
    {0x302a6ad5, "Ribs, right"},  // tattooribsrt
    {0x375cd11a, "Ear, left lower"},  // tattoofaceearltlwr
    {0x399a9c28, "Stomach"},  // tattoostomach
    {0x399fb475, "Neck, right"},  // tattooneckrt
    {0x3a344dd0, "Wrist, left back"},  // tattoowristltbck
    {0x3e31b83c, "Collarbone, centre"},  // tattoocollarctr
    {0x40520ccd, "Knee, right back"},  // tattoolegkneertbck
    {0x413da039, "Lower leg, left"},  // tattooleglwrlt
    {0x42266c96, "Whole collarbone"},  // tattoocollarfull
    {0x44eb5200, "Neck, left"},  // tattoonecklt
    {0x4a151301, "Forearm, right back"},  // tattooarmlwrrtbck
    {0x4c328051, "Upper arm, right outer"},  // tattooarmuprrtout
    {0x509345d4, "Lower leg, right"},  // tattooleglwrrt
    {0x50c96f0a, "Elbow, right back"},  // tattooarmelbowrtbck
    {0x5939ffe0, "Lower leg, right outer"},  // tattooleglwrrtout
    {0x5cfb929b, "Stomach, centre"},  // tattoostomachctr
    {0x63e686b7, "Thigh, left front"},  // tattooleguprltfrt
    {0x6594d21d, "Lower leg, left back"},  // tattooleglwrltbck
    {0x65cdc12b, "Wrist, right back"},  // tattoowristrtbck
    {0x67c224c3, "Lower leg, left front"},  // tattooleglwrltfrt
    {0x68a2bd50, "Chest, right"},  // tattoochestrt
    {0x69dabb8b, "Whole chest"},  // tattoochestfull
    {0x7054a1bb, "Upper back, right"},  // tattoobackuprrt
    {0x70c99fc5, "Wrist, left front"},  // tattoowristltfrt
    {0x75eb5122, "Leg sleeve, left"},  // tattoolegsleevelt
    {0x764d8a26, "Upper arm, left back"},  // tattooarmuprltbck
    {0x7bb43cd5, "Temple, right"},  // tattoofacetemplert
    {0x7fea21f5, "Forearm, right"},  // tattooarmlwrrt
    {0x8111acbd, "Fingers, left"},  // tattoohandfingerslt
    {0x822a4d8c, "Shoulder, left"},  // tattooarmshoulderlt
    {0x86cc072b, "Forearm, right outer"},  // tattooarmlwrrtout
    {0x8cf610fc, "Ear, right front"},  // tattoofaceearrtfrt
    {0x9410e79c, "Thigh, right outer"},  // tattooleguprrtout
    {0x97d58b97, "Wrist, left"},  // tattoowristlt
    {0x980c20e1, "Upper back, centre"},  // tattoobackuprctr
    {0x99ad9136, "Thigh, left outer"},  // tattooleguprltout
    {0xa87a2e0f, "Ribs, left"},  // tattooribslt
    {0xaa6996b4, "Thigh, right back"},  // tattooleguprrtbck
    {0xab86a011, "Lower leg, left outer"},  // tattooleglwrltout
    {0xad666f11, "Upper arm, left front"},  // tattooarmuprltfrt
    {0xb0ea2a38, "Thigh, right front"},  // tattooleguprrtfrt
    {0xb249c93b, "Shoulder, right"},  // tattooarmshoulderrt
    {0xb28d1f1a, "Hand, right"},  // tattoohandrt
    {0xb3024c9f, "Wrist, right"},  // tattoowristrt
    {0xb9339a05, "Upper arm, left outer"},  // tattooarmuprltout
    {0xbba335b4, "Forearm, left outer"},  // tattooarmlwrltout
    {0xbef4a1e0, "Lower leg, right back"},  // tattooleglwrrtbck
    {0xc671acaf, "Ankle, right outer"},  // tattooanklertout
    {0xcdd20c03, "Torso, front"},  // tattootorsofrt
    {0xd069da5a, "Thumb, right"},  // tattoohandthumbrt
    {0xd24982fd, "Back of the neck"},  // tattooneckbck
    {0xd37f7931, "Torso, centre"},  // tattootorsoctr
    {0xd5b7625f, "Knee, left"},  // tattoolegkneelt
    {0xd5cf893b, "Torso, right"},  // tattootorsort
    {0xd75a045f, "Fingers, right"},  // tattoohandfingersrt
    {0xd775abe6, "Elbow, left back"},  // tattooarmelbowltbck
    {0xdbd8d6c2, "Ankle, left back"},  // tattooankleltbck
    {0xe1251173, "Forearm, left back"},  // tattooarmlwrltbck
    {0xeb636bb7, "Thigh, left back"},  // tattooleguprltbck
    {0xec45046e, "Eyebrow, left"},  // tattoofacebrowlt
    {0xf13cc158, "Foot, left"},  // tattoofeetlt
    {0xf4a6aca1, "Knee, right"},  // tattoolegkneert
    {0xfcc0c531, "Ear, left back"},  // tattoofaceearltbck
    {0xfd866d63, "Wrist, left outer"},  // tattoowristltout
};
const char* su_tattoo_place_name(uint32_t h)
{
    for (const SuTatPlace& p : SU_TAT_PLACES)
        if (p.h == h)
            return p.n;
    return nullptr;
}
// Resolve only after the catalogue is complete. Cache the searchable text
// so browsing and typing do not rescan every kit on every editor tick.
const InkLocation& su_ink_location(uint32_t h,int index)
{
    static const InkLocation pending{modmee::ink::Other,{}};
    if (!g_wd_slots_done || !wd_kits_ready()) return pending;
    static std::unordered_map<uint64_t,InkLocation> places;
    const uint64_t key=(uint64_t(index+1)<<32)|h;
    if (auto it=places.find(key);it!=places.end()) return it->second;
    std::string name;
    for(auto sl:wd_places(h)) if(auto place=su_tattoo_place_name(sl)){
        name=wd_lower(place);
        break;
    }
    if(name.empty() && index>=0)
        if(auto page=su_tattoo_area(static_cast<uint16_t>(index)))name=wd_lower(page);
    auto group=modmee::ink::area(name);
    if(group==modmee::ink::Back) name+=" torso rear";
    else if(auto p=name.find("back");p!=std::string::npos)
        name.replace(p,4,"rear");  // "upper back" must not match the back of the upper arm
    if(name.find("stomach")!=std::string::npos) name+=" abdomen";
    name+=" "+wd_lower(modmee::ink::names[group]);
    return places.emplace(key,InkLocation{group,std::move(name)}).first->second;
}
// the name of a worn piece, as the lists call it
std::string su_worn_name(uint32_t h)
{
    if (const wd::Piece* p = wd_piece_of_item(h))
        return wd_label(*p);
    if (const WdExtra* x = wd_extra(h))
        return x->label;
    return "a piece";
}
// A wardrobe list as picture cards. A card is one piece, its styles or colours ("Light Pink") a row of swatches in
// it: each style keeps a line of the list of its own (Up/Down and the pad go through them as before, the card shows
// the chosen one) - the card's first line is drawn as the card (pic 50), the others as its swatches (pic 51, no
// height). Tattoos are cards by design (Outline / Shaded / Colored are its styles) and, once the game's places are
// read, stand under their placement. Several designs can share an area.
void su_wd_section(CcView& v, int k, const std::vector<uint16_t>& rows, const std::vector<uint32_t>& xrows, size_t xn, const std::vector<Item>* picked)
{
    const bool tat = k == 38;
    const auto tattoos = tat && picked ? wd_tattoos(g_wd_seen, wd_cur()) : std::vector<Item>{};
    if (tat && picked) picked = &tattoos;
    const bool placed = tat && g_wd_slots_done && wd_kits_ready() && static_cast<size_t>(k) < g_wd_kind_slots.size();
    // what is worn in each place of this kind (several-at-once kinds: one per place)
    std::unordered_map<uint32_t, std::string> worn_at;
    std::unordered_map<uint32_t, uint32_t> worn_h;
    if (wd_stack(k) && g_wd_slots_done) {
        auto note = [&](uint32_t h) {
            const std::string nm = su_worn_name(h);
            for (uint32_t sl : wd_places(h))
                worn_at.emplace(sl, nm), worn_h.emplace(sl, h);
        };
        if (picked)
            for (const Item& x : *picked)
                note(x.h);
        else
            for (const Item& x : g_wd_seen)
                if (wd_kind_of(x.h) == k)
                    note(x.h);
    }
    auto on_now = [&](uint32_t h) { return picked ? wd_item_in(*picked, h) : contains(g_wd_seen, h); };
    auto replaces = [&](uint32_t h, bool on) -> std::string {
        if (on || worn_at.empty())
            return {};
        for (uint32_t sl : wd_places(h)) {
            const auto it = worn_at.find(sl);
            if (it != worn_at.end() && worn_h[sl] != h)
                return tat ? "Try over " + it->second : "replaces " + it->second;
        }
        return {};
    };
    struct Ent {
        int arg;
        uint32_t key, place;
        std::string_view base, chip;  // (texts of the catalog, or wd_label's: they stay)
        bool on;
    };
    std::vector<Ent> es;
    es.reserve(rows.size());
    std::unordered_map<uint32_t, int> place_rank;
    for (uint16_t i : rows) {
        const wd::Piece& p = wd::PIECES[i];
        const char* nm = p.name < std::size(wd::STR) ? wd::STR[p.name] : "";
        const char* vr = p.var && p.var < std::size(wd::STR) ? wd::STR[p.var] : "";
        Ent e{static_cast<int>(i), p.h, 0, {}, {}, g_wd_states.count(p.h)
            ? wd_marked(picked ? *picked : g_wd_seen, wd_catalog_item(p.h)) : on_now(p.h)};
        if (tat && vr && *vr)  // a tattoo: the design is its name, Outline / Shaded / Colored its styles
            e.base = vr, e.chip = nm ? nm : "";
        else if (nm && *nm)
            e.base = nm, e.chip = vr ? vr : "";
        else
            e.base = wd_label(p);
        if (placed) {
            const auto pl = wd_places(p.h);
            e.place = pl.empty() ? 0 : pl.front();
            place_rank.emplace(e.place, static_cast<int>(place_rank.size()));
        }
        es.push_back(std::move(e));
    }
    if (tat)  // the styles of one design (and, placed, the designs of one place) side by side
        std::stable_sort(es.begin(), es.end(), [&](const Ent& a, const Ent& b) {
            if (placed && a.place != b.place) {
                // the places in the order their first piece comes in the list; a place nobody knows last
                const int ra = a.place ? place_rank[a.place] : 1 << 20, rb = b.place ? place_rank[b.place] : 1 << 20;
                return ra < rb;
            }
            return a.base < b.base;
        });
    // the places as headings: "CHEST - PLACE 3 - 12 DESIGNS - WEARING ROSE"
    uint32_t cur_place = ~0u;
    int place_no = 0;
    int col = std::clamp(g_su_col0, 0, SU_GRID_COLS - 1);  // ui1 snap 2b: the cards stand in a grid of SU_GRID_COLS; the first of a line carries the line's height (ui2: after the None / Default cards)
    auto extra_card = [&](uint32_t xi) {
        const WdExtra& x = g_wd_extra[xi];
        const bool on = g_wd_states.count(x.h)
            ? wd_marked(picked ? *picked : g_wd_seen, {x.h, x.v}) : on_now(x.h);
        cc_row(v, 6, x.stock ? x.title : x.label, A_WD_PIECE, WD_XARG + static_cast<int>(xi), on ? "on now" : "", on);
        CcRow& r = v.rows.back();
        r.pic = col == 0 ? 50 : 52, r.gx = col, r.key = x.h, r.wk = k;
        if (x.stock) {
            r.var = x.stock->caption;
            r.key = 0;  // the image cache only identifies the item, never its state
        }
        r.sub = replaces(x.h, on);
        col = (col + 1) % SU_GRID_COLS;
    };
    size_t first = 0;
    while (first < xrows.size() && g_wd_extra[xrows[first]].featured)
        extra_card(xrows[first++]);
    for (size_t a = 0; a < es.size();) {
        size_t b = a;
        while (b + 1 < es.size() && es[b + 1].base == es[a].base && es[b + 1].place == es[a].place && b + 1 - a < 24)
            ++b;
        if (placed && es[a].place != cur_place) {
            cur_place = es[a].place;
            ++place_no;
            size_t designs = 0, pieces = 0;
            for (size_t q = a; q < es.size() && es[q].place == cur_place; ++q, ++pieces)
                designs += q == a || es[q].base != es[q - 1].base;
            // fewer words: "CHEST 2 · 12 · WEARING ROSE" - the area, which of its places, how many
            std::string head;
            const char* pname = cur_place ? su_tattoo_place_name(cur_place) : nullptr;  // ui2: the place's own name
            if (!cur_place)
                head = "Other places";
            else if (pname)
                head = pname;
            else {
                const char* area = su_tattoo_area(static_cast<uint16_t>(es[a].arg));
                head = std::string(area ? area : "Body") + " " + std::to_string(place_no);
                static std::unordered_set<uint32_t> said;
                if (said.insert(cur_place).second)
                    logf("ui2: tattoo place %08x has no name in the table - shown as '%s'", cur_place, head.c_str());
            }
            head += "  \xC2\xB7  " + std::to_string(designs);
            const auto wit = cur_place ? worn_at.find(cur_place) : worn_at.end();
            if (wit != worn_at.end()) {
                size_t active=0;
                for(size_t q=a;q<es.size() && es[q].place==cur_place;++q) active+=es[q].on;
                if(active) head += "  \xC2\xB7  "+std::to_string(active)+" selected";
            }
            cc_row(v, 2, cc_upper(head));
            col = 0;  // a new place starts a new line of cards
        }
        for (size_t q = a; q <= b; ++q) {
            const Ent& e = es[q];
            cc_row(v, 6, std::string(e.base), A_WD_PIECE, e.arg, e.on ? (tat ? "selected" : "on now") : "", e.on);
            CcRow& r = v.rows.back();
            r.pic = q == a ? (col == 0 ? 50 : 52) : 51;
            r.gx = q == a ? col : -1;
            r.key = e.key, r.wk = k;
            r.var = !e.chip.empty() ? std::string(e.chip) : b > a ? "Style " + std::to_string(q - a + 1) : std::string();
            r.sub = tat && e.on && !contains(g_wd_seen,e.key) ? "Not confirmed" : replaces(e.key, e.on);
        }
        col = (col + 1) % SU_GRID_COLS;
        a = b + 1;
    }
    col = 0;
    if (first < xrows.size())
        cc_row(v, 4, k == 19 ? "More masks and head wraps (" + std::to_string(xn - first) + "). Enter keeps the selected piece." :
               "More pieces (" + std::to_string(xn) + "). Press Enter to equip. The first load can take a few seconds.");
    for (; first < xrows.size(); ++first)
        extra_card(xrows[first]);
}
void su_wd_cards(CcView& v,int k,const std::vector<uint16_t>& rows,const std::vector<uint32_t>& xrows,size_t xn,const std::vector<Item>* picked)
{
    if(k!=38 || !g_wd_slots_done || !wd_kits_ready() || (rows.empty() && xrows.empty()))
        return su_wd_section(v,k,rows,xrows,xn,picked);
    using namespace modmee::ink;
    std::vector<uint16_t> shop[Count];
    std::vector<uint32_t> extra[Count];
    unsigned visible=0;
    for(auto i:rows) shop[su_ink_location(wd::PIECES[i].h,i).group].push_back(i);
    for(auto i:xrows) extra[su_ink_location(g_wd_extra[i].h,-1).group].push_back(i);
    for(int i=0;i<Count;++i) if(!shop[i].empty() || !extra[i].empty()) visible|=1u<<i;
    // Use the normal wardrobe strip, including its counts, selection
    // markers, keyboard, controller, wheel and mouse event targets.
    auto& browser=g_ink_groups;
    v.kind=browser.rebuild(g_cc.search,visible);
    v.kinds={"All"};v.kind_count={int(rows.size()+xrows.size())};v.kind_changed={0};
    const auto marked=[&](uint32_t h){return picked?wd_item_in(*picked,h):contains(g_wd_seen,h);};
    for(int c=1;c<browser.size;++c){
        const auto i=browser.tabs[c];
        v.kinds.push_back(names[i]);
        v.kind_count.push_back(int(shop[i].size()+extra[i].size()));
        bool on=false;
        for(auto id:shop[i])if(marked(wd::PIECES[id].h)){on=true;break;}
        if(!on)for(auto id:extra[i])if(marked(g_wd_extra[id].h)){on=true;break;}
        v.kind_changed.push_back(on);
        if(on)v.kind_changed[0]=1;
    }
    g_su_col0=0;
    for(int i=0;i<Count;++i) {
        if(!(visible&(1u<<i)) || (v.kind && browser.area()!=i))continue;
        su_wd_section(v,k,shop[i],extra[i],extra[i].size(),picked);
    }
}

// The any-colour wheel (hc_rows): a hue ring, a strength / brightness square, the colour now and the last ones used.
// The panel sends a colour at most every 100 ms while the mouse drags and once more when it lets go (ev 29); the hair
// is painted through the same path as the sliders (haircol.inc: a new colour is written to the game's tables when it
// changes, nothing on a timer). Undo: one drag is one step.
std::vector<std::array<int, 3>> g_su_hc_recent[HC_N];
void su_hc_recent_push(int t, int h, int s, int v)
{
    if (t < 0 || t >= HC_N)
        return;
    auto& r = g_su_hc_recent[t];
    const std::array<int, 3> c{h, s, v};
    r.erase(std::remove(r.begin(), r.end(), c), r.end());
    r.insert(r.begin(), c);
    if (r.size() > 8)
        r.resize(8);
}
// ui3 (12-19): a colour of the recent row (the list keeps its order while Left / Right go through it: no push here)
void su_hc_recent_pick(int t, int chip)
{
    if (t < 0 || t >= HC_N || g_pe.on || chip < 0 || chip >= static_cast<int>(g_su_hc_recent[t].size()))
        return;
    const std::array<int, 3> c = g_su_hc_recent[t][static_cast<size_t>(chip)];
    if (!su_hc_paint(t, c[0], c[1], c[2], A_HC_RECENT))
        return;
    g_cc_note = std::string(t ? hc_target_title(t) : "The hair") + ": " + hc_words(c[0], c[1], c[2]) + ", a colour used before (Undo goes back).";
    logf("ui3: any colour - %s recent %d", t ? hc_target_name(t) : "hair", chip);
}
std::string su_hc_recent_text(int t)
{
    std::string o;
    if (t < 0 || t >= HC_N)
        return o;
    for (const auto& c : g_su_hc_recent[t]) {
        char b[32];
        snprintf(b, sizeof b, "%s%d,%d,%d", o.empty() ? "" : ";", c[0], c[1], c[2]);
        o += b;
    }
    return o;
}
// ev 29: a = track << 24 | hue << 14 | strength << 7 | brightness; fin: the mouse let go (or a swatch was clicked)
void su_hc_wheel(int a, bool fin)
{
    const int t = (a >> 24) & 0xff, h = (a >> 14) & 0x3ff, sv = (a >> 7) & 0x7f, vv = a & 0x7f;
    if (t >= HC_N || g_pe.on || h > 359 || sv > 100 || vv > 100)
        return;
    if (!su_hc_paint(t, h, sv, vv, A_HC))
        return;
    g_cc_note=std::string(t ? hc_target_title(t) : g_hc_mode==HcMode::Tips ? "Tips" :
                          g_hc_mode==HcMode::Base ? "Base" : "Strands")+" — "+hc_words(h,sv,vv);
    if (fin) {
        su_hc_recent_push(t, h, sv, vv);
        logf("ui1: colour wheel - %s %d %d %d", t ? hc_target_name(t) : "hair", h, sv, vv);
    }
}

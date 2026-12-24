// ------------------------------------------------------------------------------------------------
// orig.inc - back to the original Lucia or Jason (issue #14 "Can't get base model (Lucia) back").
//
// The game stores clothes and appearance separately. Dressing a ped by itself
// does not restore the record that will supply their body after removing the plugin.
// Back to the original restores identity only. The game still chooses the outfit.
// A verified per-load appearance snapshot takes priority over a fabricated default.
//
// Both lists are kept in modmee_original_lucia.txt / modmee_original_jason.txt (the mod's folder; delete the file to
// have them taken again).
// ------------------------------------------------------------------------------------------------
struct OrigKeep {
    bool read = false;
    std::vector<Item> before, deflt;
};
OrigKeep g_orig_l, g_orig_j;
OrigKeep* orig_slot(uint32_t who) { return who == PERSCHAR_LUCIA ? &g_orig_l : who == PERSCHAR_JASON ? &g_orig_j : nullptr; }
const char* orig_name(uint32_t who) { return who == PERSCHAR_JASON ? "Jason" : "Lucia"; }
std::filesystem::path orig_file(uint32_t who) { return g_dir / (who == PERSCHAR_JASON ? L"modmee_original_jason.txt" : L"modmee_original_lucia.txt"); }

// "before 9b098d4e:44e21c90 ..." / "default ..." - one line per list; anything else is skipped. A list of fewer than
// 5 pieces is no outfit and is not used.
std::vector<Item> orig_parse(const char* s)
{
    std::vector<Item> v;
    while (*s && v.size() < 300) {
        while (*s == ' ' || *s == '\t')
            ++s;
        unsigned h = 0, x = 0;
        int n = 0;
        if (sscanf(s, "%x:%x%n", &h, &x, &n) != 2 || n <= 0)
            break;
        if (h)
            v.push_back({h, x});
        s += n;
    }
    return v.size() >= 5 ? v : std::vector<Item>{};
}
OrigKeep& orig_read(uint32_t who)
{
    OrigKeep& k = *orig_slot(who);
    if (k.read)
        return k;
    k.read = true;
    if (FILE* f = _wfopen(orig_file(who).c_str(), L"rb")) {
        static char line[8192];
        while (fgets(line, sizeof line, f)) {
            if (!strncmp(line, "before ", 7))
                k.before = orig_parse(line + 7);
            else if (!strncmp(line, "default ", 8))
                k.deflt = orig_parse(line + 8);
        }
        fclose(f);
        for (auto list : {&k.before, &k.deflt})
            if (!list->empty() && !story_body::own(who, story_body::inspect(*list))) {
                logf("back to the original: ignored %s's cached outfit with incomplete or foreign body", orig_name(who));
                list->clear();
            }
        logf("back to the original: %s's file read - before %zu pieces, default %zu pieces", orig_name(who), k.before.size(), k.deflt.size());
    }
    return k;
}
bool orig_write(uint32_t who)
{
    const OrigKeep& k = *orig_slot(who);
    const auto p = orig_file(who), t = std::filesystem::path(p).concat(L".tmp");
    FILE* f = _wfopen(t.c_str(), L"wb");
    if (!f)
        return false;
    fprintf(f, "# Modmee: %s as the game had them, for \"Back to the original\" (delete this file to have it taken again)\n", orig_name(who));
    const auto put = [&](const char* tag, const std::vector<Item>& v) {
        if (v.empty())
            return;
        fprintf(f, "%s", tag);
        for (const auto& i : v)
            fprintf(f, " %08x:%08x", i.h, i.v);
        fprintf(f, "\n");
    };
    put("before", k.before);
    put("default", k.deflt);
    const bool ok = fclose(f) == 0;
    std::error_code ec;
    if (ok)
        std::filesystem::rename(t, p, ec);
    return ok && !ec;
}

// Why nothing can be taken as "before" from this body now (nullptr: it can). Every reason is about the mod: a body the
// mod has ever changed may wear the mod's pieces in its outfit, also with the look off now.
const char* orig_dirty(uint32_t who, const std::vector<Item>& worn)
{
    if (!story_body::own(who, story_body::inspect(worn)))
        return "the story head and body are incomplete or foreign";
    std::error_code ec;
    if (std::filesystem::exists(cc_char_file_of(who), ec))
        return "the editor has kept changes for them (their character file is there)";
    if (g_bs_on)
        return "a body swap is on";
    if (who == PERSCHAR_LUCIA) {
        if (g_cfg.enabled || g_cfg.head_model || g_cfg.picked)
            return "a person's look is or was chosen for her";
        if (!contains(worn, g_lucia_face[0].h))
            return "her own head piece is not on her";
        for (const auto& i : worn)
            if (contains(g_src_items, i.h) && !is_wearable(i.h) && !contains(g_lucia_face, i.h) && !contains(g_lucia_ident, i.h))
                return "a piece of a person's look is on her";
    } else {
        if (std::filesystem::exists(ol_file(who), ec) || g_ol.st != OlState::Off)
            return "a person's look is or was chosen for him";
        for (const auto& i : g_ol_base_own)  // his head as the game gives it (known once the editor was open)
            if (in(zt::APPEAR, i.h) && !contains(worn, i.h))
                return "his own head pieces are not all on him";
    }
    for (const auto& i : worn)
        if (wd_main_set_piece(i.h, who))
            return "a piece of the wardrobe set is on them";
    return nullptr;
}
// "before": the played story character, calm for 3 looks in a row (2 s apart), the editor closed, no cutscene.
void orig_watch()
{
    static double next = 0;
    static std::vector<Item> last;
    static uint32_t last_who = 0;
    static int same = 0;
    static std::string said[2];
    if (g_now < next)
        return;
    next = g_now + 2.0;
    const uint32_t who = g_who_played;
    if ((who != PERSCHAR_LUCIA && who != PERSCHAR_JASON) || g_subj.on || g_cc.open || !who_fresh())
        return;
    OrigKeep& k = orig_read(who);
    if (!k.before.empty())
        return;
    {
        vise::NativeCall nc{};
        if (call(0x5729033625EDA6F2ULL, nc) && nc.return_bool())  // _IS_CUTSCENE_PLAYING: dressed for the cut
            return;
    }
    const uintptr_t mine = real_player_ptr();
    const auto me = real_player_ped();
    const uint64_t m = mine ? sk_model_of(mine) : 0;
    if (!me.valid() || (who == PERSCHAR_LUCIA ? m != 0x6B13B6B43F959856ull && m != g_lucia_model : m != CC_DOLL_JASON))
        return;
    auto worn = capture(me);
    const auto by_piece = [](const Item& a, const Item& b) { return a.h != b.h ? a.h < b.h : a.v < b.v; };
    std::sort(worn.begin(), worn.end(), by_piece);
    if (worn.size() < 10 || worn != last || who != last_who) {
        last = std::move(worn), last_who = who, same = 0;
        return;
    }
    if (++same < 2)
        return;
    std::string& was = said[who == PERSCHAR_JASON ? 1 : 0];
    if (const char* why = orig_dirty(who, last)) {
        if (was != why)
            was = why, logf("back to the original: what %s wears is not kept as 'before' - %s", orig_name(who), why);
        next = g_now + 10.0;
        return;
    }
    k.before = last;
    const size_t cloth = static_cast<size_t>(std::count_if(last.begin(), last.end(), [](const Item& i) { return ol_clothing(i.h); }));
    const bool ok = orig_write(who);
    logf("back to the original: %s before the mod's first change kept - %zu pieces (%zu of them clothing)%s", orig_name(who), last.size(), cloth,
         ok ? "" : " - the file could not be written (kept for this session only)");
}
// "default": the editor's copy as the game made it (creator.inc, before anything of ours goes on it).
void orig_fresh(uint32_t who, const std::vector<Item>& fresh)
{
    OrigKeep* k = orig_slot(who);
    if (!k)
        return;
    orig_read(who);
    const size_t cloth = static_cast<size_t>(std::count_if(fresh.begin(), fresh.end(), [](const Item& i) { return ol_clothing(i.h); }));
    const bool head = story_body::own(who, story_body::inspect(fresh));
    if (fresh.size() < 10 || !cloth || !head) {
        logf("back to the original: a fresh copy of %s wears %zu pieces (%zu clothing, own head %d) - not kept as the default outfit", orig_name(who), fresh.size(), cloth,
             head ? 1 : 0);
        return;
    }
    std::vector<Item> a = fresh, b = k->deflt;
    const auto by_piece = [](const Item& x, const Item& y) { return x.h != y.h ? x.h < y.h : x.v < y.v; };
    std::sort(a.begin(), a.end(), by_piece);
    std::sort(b.begin(), b.end(), by_piece);
    if (a == b)
        return;
    k->deflt = std::move(a);
    const bool ok = orig_write(who);
    logf("back to the original: what the game gives a fresh %s kept as the default outfit - %zu pieces (%zu of them clothing)%s", orig_name(who), k->deflt.size(), cloth,
         ok ? "" : " - the file could not be written (kept for this session only)");
}

// The way back asked for in the editor: the outfit goes onto the editor's copy of them (when the editor is open on
// them) and onto them in the world (when they are played), each once, after their look machine has taken the look off.
struct OrigDue {
    uint32_t who = 0;
    uint32_t requested_load = 0;
    bool preview_only = false;
    double since = 0, next = 0;
    bool copy_done = false, size_done = false;
    std::vector<Item> list, return_body;
    uint32_t load = 0;
    WdPut put;
    vise::NativeHandle on{};
    bool on_copy = false;
    bool world = false;  // the editor has closed since the press: the world part has its own 90 s
};
// one per character (review 12-11 #3: a single slot dropped Lucia's outfit still due when Jason was reverted next)
OrigDue g_orig_dues[2];
bool orig_pe_on() { return g_pe.on; }
inline OrigDue& orig_due_of(uint32_t who) { return g_orig_dues[who == PERSCHAR_JASON ? 1 : 0]; }
bool orig_due_for(uint32_t who) { return who && orig_due_of(who).who == who; }  // SMOOTH (close hold): their original outfit is still due
// the row's Undo: what is still due for them is not put on any more
// One snapshot per story actor. A black screen or a new player invalidates the
// snapshot. A backup from a different save must never seed the current game.
struct OrigGuard {
    enum State { Idle, Requested, Verified, Blocked };
    State state = Idle;
    uint32_t who = 0, load = 0, key = 0, seq = 0;
    uintptr_t actor = 0;
    std::vector<Item> good, last, lastClothes;
    double next = 0;
    bool attempted = false;
    bool backed = false;  // bodyback: the stored appearance's person's body replaced (one try per actor and load)
    // hollow_fix (a): automatic record rebuilds on this actor in this load (one per dress event and record state, at most 3)
    int hollowTries = 0;
    uint64_t hollowKey = ~0ull;
    bool hollowCapped = false;
    void request(uint32_t id, uint32_t gen) {
        if (who != id || load != gen) *this = {};
        who = id; load = gen; state = Requested; attempted = false;
        last.clear(); lastClothes.clear(); next = 0;
    }
    void scope(uint32_t id, uintptr_t ptr, uint32_t gen) {
        if (id != who || gen != load || (actor && ptr != actor)) *this = {};
        who = id; load = gen; actor = ptr;
    }
    enum Action { Skip, Observe, Remember, Restore, Reset, Rebuild };
    Action inspect(uint32_t slot, const std::vector<Item>& app, const std::vector<Item>& clothes,
                   uint32_t dresses, bool nativeLive, bool selectedLook) {
        const bool asked = state == Requested;
        if (!actor || (who != PERSCHAR_LUCIA && who != PERSCHAR_JASON) ||
            (slot != 0x9d26590d && slot != 0xebb951c3) || app.empty() || app.size()>255 ||
            clothes.empty() || clothes.size()>255 || story_body::inspect(clothes).mixed(who)) {
            last.clear(); lastClothes.clear();
            if (state == Verified) state = Idle;
            return Skip;
        }
        if (key != slot || last != app || lastClothes != clothes || seq != dresses) {
            if (state == Verified) state = Idle;
            key = slot; last = app; lastClothes = clothes; seq = dresses;
            return Observe;
        }
        const auto body = story_body::inspect(app);
        if (story_body::own(who,body)) {
            if (asked && nativeLive) state = Verified;
            if (good == app) return Skip;
            good = app;
            return Remember;
        }
        // hollow_fix (a) (12-19, ROOT-CAUSE.md G6): a stored record without the character's anatomy (stripped() or
        // hollow()) or holding the selected whole look is rebuilt by itself once per dress event and record state, at
        // most 3 times on this actor in this load - also when no good record was seen on this actor first and after an
        // earlier one-time Restore (#54: the record a whole look left, recaptured before the guard saw a good one, gave
        // every new actor a hollow body). An explicit request keeps its own path below; a record with the other lead's
        // pieces (a switch read) keeps the old rule, unless it has no body at all (both_leads, #40: that is the damage).
        if (!asked && story_body::g_hollow_fix > 0 &&
            (story_body::both_leads(who, app) ||
             (!body.mixed(who) && (story_body::bodyless(who, app) || selectedLook)))) {
            uint64_t k = 1469598103934665603ull ^ dresses;
            for (const auto& i : app) k = (k ^ ((uint64_t(i.h) << 32) | i.v)) * 1099511628211ull;
            if (k == hollowKey) return Skip;
            if (hollowTries >= 3) {
                if (hollowCapped) return Skip;
                hollowCapped = true;
                logf("hollow fix: %s's stored game appearance still has no own body after 3 rebuilds on this actor in "
                     "this load - left as it is until the actor or the load changes", orig_name(who));
                return Skip;
            }
            hollowKey = k;
            ++hollowTries;
            return Rebuild;
        }
        if (attempted) return Skip;
        // Do not infer damage from missing hair, a single unexpected item, or a
        // scripted model. Only an explicit return to the native body may reset
        // an ambiguous nonempty appearance. Never automatically guess a default.
        if (asked && !nativeLive) return Skip;
        const bool copying = !good.empty() && (body.mixed(who) || story_body::stripped(who,app) || selectedLook);
        if (!asked && !copying) return Skip;
        attempted = true;
        return good.empty() ? Reset : Restore;
    }
};
OrigGuard g_orig_guard;
void orig_cancel(uint32_t who)
{
    if (orig_slot(who)) original_check(who) = {};
    if (g_orig_guard.who == who) g_orig_guard.state = OrigGuard::Idle;
    OrigDue& d = orig_due_of(who);
    if (!d.who)
        return;
    logf("back to the original: %s's outfit still due is not put on - the step was undone", orig_name(d.who));
    d.put.drop();
    d = OrigDue{};
}
std::string orig_what(uint32_t who)
{
    if (g_subj.on && g_subj.real_who != who && orig_slot(who))
        return std::string("Reset editor choices only. Play ") + orig_name(who) + " in free roam to repair the stored body.";
    return orig_slot(who) ? "restore their appearance and keep their current clothes" : "";
}
void orig_ask(uint32_t who)
{
    if (!orig_slot(who)) return;
    auto& d = orig_due_of(who);
    d.put.drop();
    d = OrigDue{};
    d.who = who;
    d.requested_load = g_load_over_gen;
    // Back clears the look state before this second, deferred check runs.
    // Keep its validated return body so the check preserves the same face and shape.
    if (who == PERSCHAR_JASON && g_ol.who == who && g_ol.st == OlState::Back &&
        story_body::own(who,story_body::inspect(g_ol.own))) d.return_body = g_ol.own;
    d.preview_only = g_who_played != who || (g_subj.on && g_subj.real_who != who);
    if (d.preview_only) {
        original_check(who) = {};
        logf("back to the original: %s preview only, stored body needs this character in free roam", orig_name(who));
    } else {
        original_check(who).begin();
        g_orig_guard.request(who,g_load_over_gen);
    }
    d.since = g_now;
    reset_layers(who);
    logf("back to the original: %s appearance only, keep current game clothing", orig_name(who));
}
// The editor's copy and the played one wear the same pieces (owner 04:08 UTC 12-11: "right now the menu and the real
// character are different"). Log only: one line once the copy is calm after the editor opened on the played one, one
// once the played one is calm after it closed (compared with what the copy wore last): what only one of them wears,
// equal=0|1, and both lists.
struct OrigMatch {
    int st = 0;  // 0 idle, 1 open: the copy not calm yet, 2 open: line written, 3 closed: the played one not calm yet
    double next = 0, since = 0;
    uint32_t who = 0;
    int same = 0;
    std::vector<Item> last, copy_seen;
    bool again = false;  // (note 7i) the copy's list went on once more after a line that was not equal
    WdExact receipt;  // closing snapshot, independent of the wardrobe's pending write
} g_orig_m;
void orig_match_close(const WdExact& e)
{
    // A quick pick and close can precede the next steady sample by seconds.
    // Record the actual closing list even if the keeper finishes this frame.
    auto& m = g_orig_m;
    m = OrigMatch{};
    m.st = 3;
    m.who = e.who;
    m.since = g_now;
    m.next = g_now + 1.0;
    m.receipt = e;
}
std::vector<Item> orig_sorted(std::vector<Item> v)
{
    std::sort(v.begin(), v.end(), [](const Item& a, const Item& b) { return a.h != b.h ? a.h < b.h : a.v < b.v; });
    return v;
}
std::string orig_list(const std::vector<Item>& v)
{
    std::string s;
    char b[24];
    for (const auto& i : v) {
        snprintf(b, sizeof b, " %08x:%08x", i.h, i.v);
        s += b;
    }
    return s;
}
bool orig_match_say(const char* when, uint32_t who, const std::vector<Item>& copy, const std::vector<Item>& real, const char* note)
{
    const auto has = [](const std::vector<Item>& v, const Item& i) {
        return std::any_of(v.begin(), v.end(), [&](const Item& x) { return x.h == i.h && x.v == i.v; });
    };
    std::vector<Item> only_copy, only_real;
    for (const auto& i : copy)
        if (!has(real, i))
            only_copy.push_back(i);
    for (const auto& i : real)
        if (!has(copy, i))
            only_real.push_back(i);
    const bool eq = !copy.empty() && copy == real;  // both sorted by hash and variant
    logf("match: %s - %s: the editor's copy %zu pieces, the played one %zu pieces, equal=%d%s; only on the copy:%s; only on the played one:%s", when,
         orig_name(who), copy.size(), real.size(), eq ? 1 : 0, note, only_copy.empty() ? " none" : orig_list(only_copy).c_str(),
         only_real.empty() ? " none" : orig_list(only_real).c_str());
    logf("match: %s - the copy:%s", when, orig_list(copy).c_str());
    logf("match: %s - the played one:%s", when, orig_list(real).c_str());
    return eq;
}
void orig_match_tick()
{
    OrigMatch& m = g_orig_m;
    if (g_now < m.next)
        return;
    m.next = g_now + 1.0;
    const bool open = g_cc.open && g_subj.on;
    if (m.st == 0) {
        if (!open || g_pe.on || (g_subj.who != PERSCHAR_LUCIA && g_subj.who != PERSCHAR_JASON) || g_subj.real_who != g_subj.who)
            return;  // the editor on the played Lucia or Jason only (their copy is a model of them)
        m = OrigMatch{};
        m.st = 1, m.who = g_subj.who, m.since = g_now, m.next = g_now + 1.0;
        return;
    }
    if (m.st == 1 || m.st == 2) {
        if (!open) {  // closed: the played one next
            // Jason's comparison comes only from ch_left. A missing or stale
            // close sample cannot be replaced by an earlier donor.
            if (m.who == PERSCHAR_JASON) {
                m = OrigMatch{};
                return;
            }
            m.st = 3, m.since = g_now, m.same = 0, m.last.clear();
            return;
        }
        if (g_subj.who != m.who) {
            m = OrigMatch{};
            return;
        }
        const CcDoll& d = g_doll;
        if (d.st != CcDoll::On || d.mir != 0 || d.veiled || wd_copy_asking() || !exists(d.h)) {
            m.same = 0;
            return;
        }
        auto cur = orig_sorted(capture(d.h));
        if (cur.empty() || cur != m.last) {
            m.last = std::move(cur), m.same = 0;
            return;
        }
        if (++m.same < 2)
            return;
        m.copy_seen = m.last;  // what the copy wears while calm: the close compares with the last of these
        if (m.st == 1) {
            const auto me = real_player_ped();
            if (!me.valid())
                return;
            char note[64];
            snprintf(note, sizeof note, " (%.1f s after the open)", g_now - m.since);
            orig_match_say("at the open", m.who, m.copy_seen, orig_sorted(capture(me)), note);
            m.st = 2;
        }
        return;
    }
    // m.st == 3: the editor closed; the played one calm (3 reads 1 s apart) after the look machines and the wardrobe are through
    if (g_who_played != m.who || open || (m.receipt.who && !m.receipt.current(m.who))) {
        logf("match: at the close - %s is not the played one any more (or the editor opened again): no line", orig_name(m.who));
        m = OrigMatch{};
        return;
    }
    const auto me = real_player_ped();
    const bool late = g_now - m.since > 45.0;
    const bool report_only = m.who == PERSCHAR_JASON;
    const bool pending = !report_only && wd_exact_live(m.who);
    const bool busy = !me.valid() || g_wd_keep.st == 1 || (pending && !g_wd_exact.puts) ||
                      g_own_back_real || coll_valid(g_pending) || g_ol_back_real || g_ol_kick_real || g_ol_backing_real;
    if (busy && !late) {
        m.same = 0;
        return;
    }
    auto cur = me.valid() ? orig_sorted(capture(me)) : std::vector<Item>{};
    if (!late && (cur.empty() || cur != m.last)) {
        m.last = std::move(cur), m.same = 0;
        return;
    }
    if (!late && ++m.same < 2)
        return;
    char note[64];
    if (late)
        snprintf(note, sizeof note, " (not calm within 45 s: read anyway)");
    else
        snprintf(note, sizeof note, " (%.1f s after the close)", g_now - m.since);
    // note 7i: the copy's list from the close is what went on her (wear_ui.inc) - compared with that
    const bool exact = m.receipt.who != 0;
    if (!exact && m.copy_seen.empty()) {
        // closed before the copy was ever calm (12-11 01:02 local: Jason's editor open 4 s) - "the copy 0 pieces, equal=0"
        // was a false line: there is nothing of the copy's to compare with
        logf("match: at the close - the copy of %s was never calm while the editor was open: no line", orig_name(m.who));
        m = OrigMatch{};
        return;
    }
    const auto copy = exact ? orig_sorted(m.receipt.items) : m.copy_seen;
    const bool eq = orig_match_say(m.again ? "at the close, once more" : "at the close", m.who, copy, cur, note);
    if (report_only) {
        m = OrigMatch{};
        return;
    }
    if (eq && !late && !busy && exact && !g_bs_on && !g_pe.on && !g_subj.on && who_fresh() &&
        m.who==g_cc_who && m.who==g_who_played && !story_saving() && story_ok(m.who,m.receipt.items)) {
        // The closing snapshot can precede the last wardrobe application.
        // Publish the final order only after the played model agrees.
        auto& w=wself_of(m.who);
        if (w.items!=m.receipt.items && CopyAppearance::legal(m.receipt.items)) {
            w.items=m.receipt.items;
            ++w.gen;
            wself_save(w);
            logf("portrait: updated %08x from %zu confirmed editor pieces",m.who,w.items.size());
        }
    }
    if (!eq && !m.again && pending && wd_exact_again(m.who)) {
        logf("match: at the close - not equal: the copy's %zu pieces go on %s once more", copy.size(), orig_name(m.who));
        m.st = 3, m.since = g_now, m.same = 0, m.last.clear(), m.again = true, m.copy_seen = copy;
        return;
    }
    if (!eq && m.again && pending)
        g_wd_exact = WdExact{};  // two stable mismatches: resume regular look reconciliation
    m = OrigMatch{};
}
void orig_tick_one(OrigDue& d);
// The outfit director stores a wardrobe collection and a separate appearance collection.
// Only the engine owns the handle returned by the reader. Never release or mutate it.
constexpr uint32_t ORIG_APPEARANCE = 0x3db5f65a;
uint32_t orig_active_key(uint32_t who)
{
    vise::NativeCall nc{};
    nc.push_u32(who);
    nc.push_bool(false);
    return call(0x191BF9A5317725A0ULL, nc) ? static_cast<uint32_t>(nc.return_u64()) : 0;
}
std::vector<Item> orig_stored(uint32_t who, uint32_t key)
{
    if (!orig_slot(who) || !key || !g_pool_ok) return {};
    vise::NativeCall nc{};
    nc.push_u32(who);
    nc.push_u32(key);
    if (!call(0x0E21C2761D0FB0EBULL, nc)) return {};
    const auto c = static_cast<uint32_t>(nc.return_u64());
    return coll_valid(c) ? coll_items(c) : std::vector<Item>{};
}
std::vector<Item> orig_appearance(uint32_t who)
{
    // These are the game's fresh story parts, with clothing omitted. Use the
    // default hairstyle supplied by a fresh copy where the game gave us one.
    std::vector<Item> parts;
    if (!orig_slot(who)) return parts;
    const auto& fresh = orig_read(who).deflt;
    const auto add = [&](const auto& table) {
        for (const auto& p : table) {
            Item i{p.h,p.variant};
            if (who == PERSCHAR_LUCIA && p.place == story_body::hair && contains(fresh,0xc3705dc9))
                i = {0xc3705dc9,story_body::base};
            parts.push_back(i);
        }
    };
    if (who == PERSCHAR_LUCIA) add(story_body::lucia); else add(story_body::jason);
    if (!story_body::own(who,story_body::inspect(parts))) return {};
    return parts;
}
// The reset supplies only the body. Read the garment list on this very
// actor, never from a default, an old donor or the other editor subject.
std::vector<Item> reset_outfit(uint32_t who, const std::vector<Item>& body, const std::vector<Item>& worn)
{
    if (worn.empty() || g_wd_kind_slots.empty() || !story_body::own(who, story_body::inspect(body))) return {};
    // A saved "own" list is input, not proof. Last-slot wins alone can
    // hide an earlier donor head under Jason's valid native head.
    int essentials = 0;
    for (const auto& i : body) {
        if (!i.h || in(zt::CHILD_ITEMS, i.h)) return {};
        if (story_body::essential(story_body::place(i.h))) ++essentials;
    }
    if (essentials != 4) return {};
    for (const auto& i : worn)
        if (!i.h || in(zt::CHILD_ITEMS, i.h)) return {};
    auto result = ShowerOutfit::combine(body, worn, gt_preview_piece);
    if (result.size() > GT_MAX || !story_body::own(who, story_body::inspect(result)) ||
        !gt_same_clothes(result, worn)) return {};
    return result;
}
std::vector<Item> reset_body(uint32_t who, const std::vector<Item>& worn, bool full)
{
    const auto base = full ? orig_appearance(who) : story_restore(who, worn, {});
    return reset_outfit(who, base, worn);
}
bool orig_backup_slot(uint32_t who, uint32_t key, const std::vector<Item>& old, const std::vector<Item>& clothes)
{
    wchar_t name[120];
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    swprintf(name,120,L"modmee_appearance_%08x_%08x%08x.txt",who,ft.dwHighDateTime,ft.dwLowDateTime);
    const auto path = g_dir / name;
    const auto bytes = std::to_string(who) + " " + std::to_string(key) + "\nappearance" + orig_list(old) + "\nwardrobe" + orig_list(clothes) + "\n";
    HANDLE file = CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD n=0;
    const bool ok = WriteFile(file,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr) && n == bytes.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if (!ok) return false;
    FILE* f = _wfopen(path.c_str(),L"rb");
    if (!f) return false;
    std::string read(bytes.size(),0);
    const bool verified = fread(read.data(),1,read.size(),f) == read.size() && read == bytes && fgetc(f)==EOF;
    fclose(f);
    if (verified) logf("original check: appearance backup verified %ls",name);
    return verified;
}
struct OrigCollection {
    uint32_t id = coll_new();
    ~OrigCollection() { if (coll_valid(id)) coll_release(id); }
    bool build(const std::vector<Item>& items) {
        if (!coll_valid(id) || items.empty() || items.size() > 255) return false;
        for (const auto& item : items)
            if (!item.h || !coll_insert(id,item.h,item.v)) return false;
        return orig_sorted(coll_items(id)) == orig_sorted(items);
    }
};
// Use the same copy operation as the appearance director. Never write to
// the game wardrobe, the current outfit identifier or a save file.
bool orig_store_copy(uint32_t who, uint32_t collection)
{
    vise::NativeCall nc{};
    nc.push_u32(who);
    nc.push_u32(collection);
    nc.push_u32(ORIG_APPEARANCE);
    return call(0xFE3B247C095DE5E5ULL,nc) && nc.return_bool();
}
bool story_model(uint32_t who, uintptr_t p);
bool orig_busy()
{
    auto me=real_player_ped();
    vise::NativeCall save{}, queued{};
    return !call(bsn::IS_SAVE_IN_PROGRESS,save) || save.return_bool() ||
           !call(bsn::IS_AUTOSAVE_QUEUED,queued) || queued.return_bool() || !me.valid() || !exists(me) || !who_fresh() || g_subj.on || g_bs_on || g_pe.on || g_cc.open ||
           g_load_screen || story_saving() || *bs_unsafe(me,false) || shower_active(g_who_played);
}
std::vector<Item> orig_game_baseline(uint32_t who)
{
    if (who != g_who_played || !orig_slot(who) || !g_pool_ok || orig_busy() ||
        !story_model(who,real_player_ptr()) || bs_is_body(real_player_ped())) return {};
    const auto key = orig_active_key(who);
    if (key != 0x9d26590d && key != 0xebb951c3) return {};
    auto base = orig_stored(who,ORIG_APPEARANCE);
    if (!story_body::own(who,story_body::inspect(base))) return {};
    const auto clothes = orig_stored(who,key);
    if (clothes.empty() || clothes.size()+base.size()>GT_MAX || orig_active_key(who)!=key) return {};
    for (const auto& x : clothes) {
        if (!x.h || in(zt::CHILD_ITEMS,x.h) || story_body::essential(story_body::place(x.h))) return {};
        if (!contains(base,x.h)) base.push_back(x);
    }
    if (!story_body::own(who,story_body::inspect(base))) return {};
    logf("original check: %08x startup used the stored game appearance and %zu clothes",who,clothes.size());
    return base;
}
// bodyback GUESS (T-BB10): the outfit story_repair.inc puts back once when the played one's outfit record reads empty
struct OrigOutfitBack {
    OrigOutfitBack() { g_story_outfit_back = orig_game_baseline; }
} g_orig_outfit_back;
// unplayed (hollow_fix=2 GUESS H-REC2 only): who is the story character NOT played; actor is the played one (the other
// lead) - the same transaction (backup file, exact staging, verify, exact rollback), checked against that scene.
bool orig_store_repair(uint32_t who, const std::vector<Item>& old, const std::vector<Item>& intended,
                       uintptr_t actor, uint32_t load, uint32_t seq, uint32_t key, const std::vector<Item>& clothes,
                       bool unplayed = false)
{
    // the scene the write was planned in is still the scene now
    const auto scene = [&] {
        if (!actor || real_player_ptr() != actor) return false;
        if (!unplayed) return who == g_who_played && story_model(who, actor);
        const uint32_t other = who == PERSCHAR_LUCIA ? PERSCHAR_JASON : PERSCHAR_LUCIA;
        return g_who_played == other && story_model(other, actor);
    };
    // the rollback's own test, as live/main has it for the played one (no model check: the same tick, review finding 8)
    const auto same_player = [&] {
        if (!unplayed) return who == g_who_played && actor == real_player_ptr();
        const uint32_t other = who == PERSCHAR_LUCIA ? PERSCHAR_JASON : PERSCHAR_LUCIA;
        return g_who_played == other && actor == real_player_ptr();
    };
    if (!orig_slot(who) || old.empty() || old.size()>255 || orig_busy()) return false;
    if (story_body::own(who,story_body::inspect(old))) return true;
    if ((key != 0x9d26590d && key != 0xebb951c3) || clothes.empty() ||
        story_body::inspect(clothes).mixed(who) || !story_body::own(who,story_body::inspect(intended))) return false;
    OrigCollection fresh, undo;
    if (!fresh.build(intended) || !undo.build(old)) {
        logf("original check: %08x cannot stage appearance and rollback exactly, kept both records",who);
        return false;
    }
    if (!orig_backup_slot(who,key,old,clothes) || orig_busy() || orig_active_key(who)!=key ||
        orig_stored(who,key)!=clothes || orig_stored(who,ORIG_APPEARANCE)!=old || !scene() ||
        g_load_over_gen!=load || g_story_dresses.load()!=seq || orig_busy()) return false;
    const bool copied=orig_store_copy(who,fresh.id);
    auto got=orig_stored(who,ORIG_APPEARANCE);
    const bool matched=orig_sorted(got)==orig_sorted(intended);
    const bool same=orig_stored(who,key)==clothes && orig_active_key(who)==key;
    logf("original check: %08x appearance %zu to %zu, copy=%d match=%d wardrobe unchanged=%d",who,old.size(),got.size(),copied,matched,same);
    if (copied && matched && same) return true;
    if (!got.empty() && got != old && same_player() &&
        load == g_load_over_gen && !orig_busy() && orig_active_key(who)==key && orig_stored(who,ORIG_APPEARANCE)==got) {
        const bool back=orig_store_copy(who,undo.id);
        logf("original check: %08x appearance rollback verified=%d",who,back && orig_sorted(orig_stored(who,ORIG_APPEARANCE))==orig_sorted(old));
    }
    return false;
}
bool story_ok(uint32_t who, const std::vector<Item>& items);
// hollow_fix (a): what a rebuilt record holds - the good record seen on this actor in this load (exact) when there is
// one, else this record with its anatomy swapped for the character's own (story_body::own_anatomy); look: the chosen
// whole look the record holds - its other pieces (hair, lashes, make-up) give way to the character's stock ones too.
// {}: nothing safe.
std::vector<Item> orig_rebuilt(uint32_t who, const std::vector<Item>& good, const std::vector<Item>& record,
                               const std::vector<Item>* look = nullptr)
{
    if (!good.empty() && story_body::own(who, story_body::inspect(good))) return good;
    if (story_body::both_leads(who, record)) return story_body::own_from_both(who, record, look);
    return story_body::own_anatomy(who, record, look);
}
// hollow_fix GUESS H-OFF (hollow_fix=2, private build, T-H4): with dress_gate=0 (#54's whole session) gt_why_not answers
// "off in the ini" and the stored-record check below never ran (ROOT-CAUSE.md G3). At level 2 it runs with the gate off,
// under every other hold gt_why_not has (the same order). Level 0/1 and the public build: gt_why_not unchanged.
const char* orig_hold(uint32_t who)
{
    const char* why = gt_why_not(who);
    return why;
}
// hollow_fix GUESS H-REC2 (hollow_fix=2, private build, T-H5): the stored record of the character NOT played. #54's hollow
// actors were the unplayed Lucia's (actors 4/10/30, Jason played); the record check above only ever sees the played one,
// so her record stayed hollow until she was played again. When the world copy finds a hollow actor of the unplayed one
// (creator.inc wself_hollow: a new actor or a dress event - no timer starts this), her record is read twice (stable), and
// only a record without anatomy (stripped / hollow, never a chosen look: that is hers to keep) is rebuilt with
// own_anatomy through the same backup / verify / rollback transaction. At most 3 per character and load, once per record.
struct OrigOther {
    uint32_t who = 0, load = 0, slot = 0;
    uint64_t key = ~0ull;
    int tries = 0, reads = 0;  // reads: of this flag, at most 4 (review 12-19, finding 7: never an endless re-read)
    bool due = false;
    double at = 0;
    std::vector<Item> last, lastClothes;
} g_orig_other;
void orig_record_due(uint32_t who)
{
    (void)who;
}
void orig_other_tick()
{
}
void orig_store_tick()
{
    auto& guard = g_orig_guard;
    const auto who = g_who_played;
    if (g_subj.on || g_cc.open) return;
    const auto actor = real_player_ptr();
    guard.scope(who,actor,g_load_over_gen);
    if (!actor || !orig_slot(who) || g_now < guard.next) return;
    guard.next = g_now + (guard.state == OrigGuard::Requested ? 0.8 : 2.0);
    if (!g_pool_ok || !who_fresh() || g_cc_who != who || g_story_manual ||
        orig_due_for(who) || coll_valid(g_pending) || g_wd_keep.st == 1 || g_gt_pend >= 0 ||
        g_own_back_real || g_ol_back_real || g_ol_backing_real || !story_model(who,actor) ||
        bs_is_body(real_player_ped()) || ch_hold() || orig_busy() ||
        bs_q(bsn::IS_ENTITY_DEAD,real_player_ped()) != 0 || *orig_hold(who)) {
        guard.last.clear();
        return;
    }
    const auto slot = orig_active_key(who);
    if (slot != 0x9d26590d && slot != 0xebb951c3) { guard.last.clear(); return; }
    const auto body = orig_stored(who,ORIG_APPEARANCE);
    const auto clothes = orig_stored(who,slot);
    // bodyback (12-15): the game's stored appearance still holds a person's body (a body copy that was on) while the body
    // choice is the character's own - their own body pieces go in its place, nothing else in it changes; one verified
    // transaction per actor and load (orig_store_repair: backup file, exact rollback). So a save / reload (or Modmee
    // removed) does not bring the person's body back.
    if (std::vector<Item> fixed = body; !guard.backed && !body.empty() && body_preset::own_back(who, fixed, nullptr)) {
        guard.backed = true;
        const bool done = orig_store_repair(who, body, fixed, actor, guard.load, g_story_dresses.load(), slot, clothes);
        logf("body back: %s's stored game appearance held a person's body - %s own body stored instead, verified=%d",
             orig_name(who), who == PERSCHAR_JASON ? "his" : "her", done);
        guard.last.clear();
        return;
    }
    const bool asked = guard.state == OrigGuard::Requested;
    const bool native = asked && cc_look_now() == -1 &&
                        story_body::own(who,story_body::inspect(capture(real_player_ped())));
    const auto seq = g_story_dresses.load();
    const auto action = guard.inspect(slot,body,clothes,seq,native,cc_look_now()!=-1 && story_ok(who,body));
    if (action == OrigGuard::Remember || (asked && guard.state == OrigGuard::Verified))
        logf("original check: %08x stored body verified (%zu parts), wardrobe %08x (%zu items), explicit=%d",
             who,body.size(),slot,clothes.size(),asked);
    if (action == OrigGuard::Rebuild) {  // hollow_fix (a)
        const bool both = story_body::both_leads(who, body);  // #40
        const bool bare = story_body::bodyless(who, body);
        const auto intended = orig_rebuilt(who, guard.good, body, story_look(who));  // the chosen look's pieces go too
        const bool done = !intended.empty() && orig_store_repair(who, body, intended, actor, guard.load, seq, slot, clothes);
        guard.last.clear();
        logf("hollow fix: %s's stored game appearance %s (%zu pieces) - %s stored instead (%zu pieces), verified=%d (%d of 3)",
             orig_name(who), both ? "had pieces of both leads and no body" : bare ? "had no own anatomy" : "held the chosen whole look", body.size(),
             intended.empty() ? "nothing safe" : intended == guard.good ? "the good record of this actor" : "the own anatomy",
             intended.size(), done, guard.hollowTries);
        return;
    }
    if (action != OrigGuard::Restore && action != OrigGuard::Reset) return;
    const auto intended = action == OrigGuard::Restore ? guard.good : orig_appearance(who);
    // At most one transaction for an actor in a load, unless explicitly asked again.
    const bool done = orig_store_repair(who,body,intended,actor,guard.load,seq,slot,clothes);
    guard.last.clear();
    guard.state = done ? (asked ? OrigGuard::Requested : OrigGuard::Idle) : OrigGuard::Blocked;
    logf("original check: %08x %s, source=%s, verified=%d",who,asked ? "requested" : "recapture",
         action == OrigGuard::Restore ? "same actor" : "story default",done);
}
const char* orig_evidence(uint32_t who)
{
    if (!orig_slot(who)) return nullptr;
    const auto& c = original_check(who);
    const auto& proof = g_orig_guard;
    if (proof.who == who && proof.load == g_load_over_gen && proof.actor == real_player_ptr()) {
        if (proof.state == OrigGuard::Blocked) return "Stored body unverified. Keep your backup and retry Repair in free roam.";
        if (proof.state == OrigGuard::Requested) return "Close F5 and wait in free roam to check the stored body.";
        if (proof.state == OrigGuard::Verified && proof.seq == g_story_dresses.load() && cc_look_now() == -1)
            return "Stored and equipped bodies checked. Save in a separate slot and test it.";
    }
    if (c.state == OriginalCheck::Off) return nullptr;
    if (!g_gt_on) return "Outfit check unavailable. Keep your backup.";
    if (c.state == OriginalCheck::Reset) return "Close F5 and wait for the original body before changing outfits.";
    if (c.actor != real_player_ptr() || c.load != g_load_over_gen) return "Switch back and check another game outfit before removing Modmee.";
    if (c.state == OriginalCheck::Matched && c.dresses == g_story_dresses.load() && g_wear.kinds.empty() && !g_wear.face.on() && cc_look_now() == -1)
        return "Live outfit checked only. Use Repair body to verify the stored body.";
    if (c.state == OriginalCheck::Checking) return "Checking the game outfit. Close F5 and wait in free roam.";
    if (c.state == OriginalCheck::Bad) return "Outfit unverified. Keep Modmee installed and try another stock outfit.";
    return "Before removal, equip a stock outfit in the game wardrobe. Check here again.";
}
void orig_check_tick()
{
    const uint32_t who = g_who_played;
    if (!orig_slot(who) || g_subj.on || g_cc.open || !g_gt_on) return;
    auto& c = original_check(who);
    if (c.state == OriginalCheck::Off) return;
    const auto p = real_player_ptr();
    if (c.state != OriginalCheck::Reset && !c.same(p, g_load_over_gen, g_wd_gen)) c.begin();
    if (!p || !who_fresh() || gt_who_of(p) != who || *gt_why_not(who) || g_bs_on ||
        orig_due_for(who) || g_cc_who != who || g_story_manual || g_pe.on) return;
    if (!g_wear.kinds.empty() || g_wear.face.on() || cc_look_now() != -1) { c = {}; return; }
    if (coll_valid(g_pending) || g_wd_keep.st == 1 || g_gt_pend >= 0 || g_own_back_real || wd_exact_live(who)) return;
    if (c.state == OriginalCheck::Waiting || c.state == OriginalCheck::Bad || g_now < c.at) return;
    const auto me = real_player_ped();
    if (!me.valid() || !exists(me) || *bs_unsafe(me,false)) return;
    const auto worn = capture(me);
    if (c.state == OriginalCheck::Reset) {
        c.at = g_now + 0.75;
        if (!story_body::own(who,story_body::inspect(worn))) return;
        gt_prime_body(who,worn);
        c.bind(p,g_load_over_gen,g_wd_gen);
        logf("original check: %08x restored. Waiting for a new stock outfit from the game.",who);
        return;
    }
    const auto before = c.state;
    c.readback(g_story_dresses.load(),g_now,orig_sorted(worn) == orig_sorted(c.requested));
    if (before != c.state) logf("original check: %08x %s",who,orig_evidence(who));
}
// Script tick only. Cache read-only evidence once per stable player outfit.
// No writes to the wardrobe, the stored appearance, or the player's body.
void orig_copy_evidence() {
    if (!g_gt_on || !g_pool_ok || g_copy_recovery.current() || g_wd_kind_slots.empty() ||
        !orig_slot(g_who_played) || !who_fresh() || g_cc_who!=g_who_played ||
        g_cc.open || g_subj.on || g_bs_on || g_pe.on || g_load_screen || g_story_manual ||
        g_gt_pend>=0 || g_wd_keep.st==1 || *gt_why_not(g_who_played)) return;
    static double next=0;
    if (g_now<next) return;
    next=g_now+0.5;
    if (orig_busy()) return;
    CopyRecovery sample;
    sample.actor=real_player_ptr(); sample.player=g_who_played; sample.load=g_load_over_gen;
    sample.revision=g_wd_gen; sample.dresses=g_story_dresses.load(); sample.epoch=g_outfit_epoch.load();
    if (!sample.allowed()) return;
    for (const auto who:{PERSCHAR_JASON,PERSCHAR_LUCIA}) {
        const auto key=orig_active_key(who);
        if (key!=0x9d26590d && key!=0xebb951c3) continue;
        const auto app=orig_stored(who,ORIG_APPEARANCE);
        if (!CopyAppearance::damaged(who,app)) continue;
        auto& e=sample.slot(who);
        const auto clothes=orig_stored(who,key);
        if (key!=orig_active_key(who) || !e.prepare(who,app,clothes)) continue;
        // Carry only a previously observed, verified same-person outfit
        // across a character switch. Never use a saved editor snapshot.
        const auto choice=read_companion(who);
        e.model=choice.model; e.selected=choice.source; e.body_meshes=g_cfg.body_meshes;
        if (who==sample.player) {
            const auto worn=capture(real_player_ped());
            if (CopyAppearance::legal(worn) && story_ok(who,worn)) e.visible=worn;
        } else if (sample.load==g_copy_recovery.load) {
            const auto& prior=g_copy_recovery.slot(who);
            if (prior.same_source(e.model,e.selected,e.body_meshes) &&
                CopyAppearance::legal(prior.visible) && choice.valid(prior.visible)) {
                e.visible=prior.visible;
                e.from_switch=true;
            }
        }
        if (!e.visible.empty()) {
            prime_portrait(e.visible);
            auto bare=e.visible;
            std::erase_if(bare,[](const Item& i){const int k=wd_kind_of(i.h); return k==17 || k==20;});
            if (bare!=e.visible && (who==sample.player ? story_ok(who,bare) : wself_selected(who,bare))) prime_portrait(bare);
        }
        gt_say("copy repair: %08x stored appearance %zu, wardrobe %zu, %s %zu",who,e.bad.size(),e.wardrobe.size(),e.from_switch?"last equipped":"equipped",e.visible.size());
    }
    if (sample.allowed()) g_copy_recovery=std::move(sample);
}
// The switch HUD reads a cached texture, separately from the two menu models.
// Refresh only an existing story key, from the actual player after the outfit
// settles. Leave the shared studio preset alone and coalesce repeated edits.
namespace hud_portrait {
uint64_t texture(uint32_t key)
{
    vise::NativeCall q{};
    q.push_u32(key);
    return call(0x85F32F00ECA27047ULL,q) ? q.return_u64() : 0;
}
struct Request {
    uint32_t who=0, load=0, key=0;
    uintptr_t actor=0;
    double due=0, deadline=0, poll=0;
    uint64_t old=0;
    int attempts=0;
    bool editor=false, waiting=false;
    std::vector<Item> last;
};
struct Confirmed {
    uint32_t load=0;
    uint64_t texture=0;
    std::vector<Item> worn;
};
void tick()
{
    static Request r;
    static Confirmed cache[2];
    if (g_cc.open) { r.editor=true; return; }
    if (g_subj.on || g_bs_on || g_pe.on || g_load_screen) { r={}; return; }
    const auto who=g_who_played;
    if ((who!=PERSCHAR_JASON && who!=PERSCHAR_LUCIA) || g_cc_who!=who) return;
    const auto actor=real_player_ptr();
    if (!actor) return;
    auto& known=cache[who==PERSCHAR_JASON ? 0 : 1];
    if (r.editor || r.who!=who || r.actor!=actor || r.load!=g_load_over_gen) {
        if (r.editor) known={}; // Face sliders can change without changing a single item.
        r={};
        r.who=who; r.actor=actor; r.load=g_load_over_gen;
        r.due=g_now+1.0;
        r.deadline=g_now+32.;
    }
    if (!r.deadline || g_now<r.due || g_now<r.poll) return;
    r.poll=g_now+0.25;
    if (g_now>r.deadline) {
        logf("switch portrait: %08x %s",who,r.key?"no new texture returned":"no ready portrait or settled player");
        r.deadline=0;
        return;
    }
    if (r.key) {
        const auto tx=texture(r.key);
        if (tx && tx!=r.old) {
            known={r.load,tx,r.last};
            logf("switch portrait: %08x key %08x fresh texture",who,r.key);
            r.deadline=0;
        }
        return;
    }
    if (g_game_cut || g_story_manual || g_story_editor_hide || g_gt_pend>=0 || g_wd_keep.st==1 ||
        g_own_back_real || g_ol_back_real || g_ol_kick_real || g_ol_backing_real || coll_valid(g_pending) ||
        !who_fresh() || gt_who_of(actor)!=who || story_saving() || bs_game_switching()) {
        r.last.clear();
        return;
    }
    const auto ped=real_player_ped();
    if (!ped.valid() || !exists(ped)) return;
    auto worn=capture(ped);
    if (!CopyAppearance::legal(worn) || !story_ok(who,worn)) { r.last.clear(); return; }
    if (worn!=r.last) { r.last=std::move(worn); r.due=g_now+0.7; return; }
    vise::NativeCall mode{}, preset{}, name{}, ready{}, shot{};
    preset.push_u32(0xE5D3FEB6u);
    name.push_u32(who);
    if (!call(0xE77C20FCE7C8AA9FULL,mode) || mode.return_u64() ||
        !call(0xECEBA71714785DB6ULL,preset) || !preset.return_bool() ||
        !call(0x45651669594B90BAULL,name)) return;
    const auto key=static_cast<uint32_t>(name.return_u64());
    if (!key || key==0xffffffffu) return;
    const auto before=texture(key);
    if (before && before==known.texture && r.load==known.load && r.last==known.worn) {
        r.deadline=0;
        return;
    }
    if (!before || !call(0xD63B41849A1396D8ULL,ready) || !ready.return_bool()) {
        if (!r.waiting) logf("switch portrait: %08x key %08x waiting for %s",who,key,before?"studio":"original texture");
        r.waiting=true;
        r.due=g_now+1.;
        return;
    }
    if (real_player_ptr()!=actor || !who_fresh()) return;
    shot.push_u32(key); shot.push_handle(ped); shot.push_u32(0);
    if (!call(0x07F7AC553636FE1FULL,shot) || !shot.return_bool()) {
        ++r.attempts;
        r.due=g_now+1.;
        if (r.attempts>=3) { logf("switch portrait: %08x request declined",who); r.deadline=0; }
        return;
    }
    r.key=key; r.old=before; r.deadline=g_now+8.;
    logf("switch portrait: %08x key %08x queued from %zu equipped pieces",who,key,r.last.size());
}
}
void orig_tick()
{
    hud_portrait::tick();
    orig_copy_evidence();
    orig_store_tick();
    orig_other_tick();  // hollow_fix=2 GUESS H-REC2 (private build): runs only when the world copy flagged her record
    orig_check_tick();
    orig_watch();
    orig_match_tick();
    for (OrigDue& d : g_orig_dues)
        orig_tick_one(d);
}
void orig_tick_one(OrigDue& d)
{
    if (!d.who)
        return;
    // A preview reset is never a delayed request to dress a future player.
    if (d.requested_load != g_load_over_gen || (!g_subj.on && (d.preview_only || g_who_played != d.who))) {
        logf("back to the original: %s request ended on preview close or story change", orig_name(d.who));
        orig_cancel(d.who);
        return;
    }
    if (!g_subj.on && !d.world) {  // the editor closed (or was not open): the 90 s count from here, not from the press
        d.world = true;
        d.since = g_now;
    }
    if (!(g_subj.on && d.copy_done) && g_now - d.since > 90.0) {  // done on the copy and the editor still open: wait for the close
        logf("back to the original: %s's outfit did not go on within 90 s%s - given up", orig_name(d.who), d.copy_done ? " (it is on the editor's copy)" : "");
        d.put.drop();
        d = OrigDue{};
        return;
    }
    if (g_now < d.next)
        return;
    d.next = g_now + 0.25;
    const bool copy = g_subj.on;
    if (copy && (g_subj.who != d.who || g_subj.cross || d.copy_done))
        return;  // the copy of the other one (or already done): theirs at the close
    if (!copy && !who_fresh())
        return;
    const auto me = player_ped();
    if (!me.valid())
        return;
    auto done = [&] {
        d.put.drop();
        if (copy) d.copy_done = true;
        else d = OrigDue{};
    };
    if (d.put.st == 1) {
        if (me.lo != d.on.lo || me.hi != d.on.hi || copy != d.on_copy ||
            d.load != g_load_over_gen || !gt_same_clothes(capture(me), d.list)) {
            d.put.drop();  // the game replaced the outfit while the assets streamed
            return;
        }
        if (!copy && (story_saving() || g_load_now || shower_active(d.who) || g_bs_on)) return;
        const int r = d.put.poll(me);
        if (r == 0) return;
        logf("back to the original: %s body with current clothes on %s=%d", orig_name(d.who),
             copy ? "editor copy" : "player", r > 0);
        if (r < 0) { d.next = g_now + 2.0; return; }
        done();
        return;
    }
    // their look machine first: the person's look off and its way back done (it puts their own body values back)
    if (d.who == PERSCHAR_LUCIA ? g_cfg.enabled || g_was_enabled || coll_valid(g_pending) || (g_own_back_real && !copy)
                                : g_ol.st != OlState::Off || (!copy && (g_ol_back_real || g_ol_kick_real || g_ol_backing_real)))
        return;
    // and the wardrobe: a put-on of the set (taken off by the row) still on its way would land after ours
    if (g_wd_keep.st == 1 || g_wd_copy.st == 1)
        return;
    if (!copy && (story_saving() || g_load_now || shower_active(d.who) || g_bs_on ||
                  gt_who_of(real_player_ptr()) != d.who)) return;
    const auto worn = capture(me);
    if (worn.empty()) return;
    if (!copy && !d.size_done && g_cfg.frame && !(g_cc_size > 0) && g_cc_who == d.who) {
        // Returning the preview to normal height did not change the player.
        const float size = d.who == PERSCHAR_LUCIA ? CC_MIN_SIZE : g_other_size;
        if (size > 0.5f && size < 2.f) {
            frame_set(real_player_ptr(), size - 1.f);
            d.size_done = true;
        }
    }
    // The ordinary own-look path usually already did the entire job.
    // Never put the editor's default clothes on top of that result.
    d.list = reset_outfit(d.who, d.return_body, worn);
    if (d.list.empty()) d.list = reset_body(d.who, worn, true);
    if (d.list.empty()) return;
    if (orig_sorted(d.list) == orig_sorted(worn)) {
        done();
        return;
    }
    std::string why;
    if (!d.put.ask(d.list, &why)) {
        logf("back to the original: %s body request unavailable (%s)", orig_name(d.who), why.c_str());
        d.next = g_now + 3.0;
        return;
    }
    d.on = me, d.on_copy = copy, d.load = g_load_over_gen;
}

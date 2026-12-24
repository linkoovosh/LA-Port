// teeth_fit_game.inc - head_bones (modmee.ini, default 1), the game's side of teeth_fit.inc (what and why: there).
// Included by creator.inc after copy_modes.inc; ticked by sculpt.inc fs_tick right after the head meshes are routed
// (fs_mesh_tick: g_fmh[] holds the head the played body wears, when it is a head of the protagonists' kind).
//
// Each tick, reads only (no writes, no polled re-applies: the pose hook puts the offsets on top of the game's pose, as for
// the Teeth sliders):
//  - the played character's OWN story head (Lucia's or Jason's) is measured once, whenever it is in memory;
//  - the head the played body wears is measured once per head (its own words: our face-slider shape never counts);
//  - another person's head (Copy -> Head, Everything, a whole look, the look's "head from"): Auto = where that head's
//    mouth is against the own head's (teethfit::fit); g_fs_dirty binds it onto the skeleton with the other face bones.
//  - the own head again, Undo, Back to the original, head_bones=0 or the Teeth row on Off: Auto is nothing (the teeth
//    where the game puts them).
//  - headmesh (12-15, head_mesh=1): a head the finder does not list (NPC heads: test22/23) is read off the body itself
//    (facemesh.inc fm_worn_head, tf_worn_mesh) and measured like a listed one; only while (or when) it cannot be read does
//    the story head of its sex stand in (T-HB5). head_mesh=2: the model-space variant (T-HM2b); teeth_tuck (T-HM4).
// Also: facecopy::g_head_keys (face_copy.inc) follows head_bones - Lucia's head size, ear and teeth sliders rest under
// a copied head and come back with her own (the copy's "before").
// ------------------------------------------------------------------------------------------------
struct TfState {
    teethfit::Mouth own[2];     // Lucia's (0) and Jason's (1) own story heads, measured once a session
    uintptr_t own_at[2] = {};   // headmesh: the blob each was measured from (fm_worn_head never takes that piece)
    double own_next = 0;        // an own head that could not be measured is read again then
    uintptr_t worn_at = 0;      // the worn head measured (by address and size)
    uint32_t worn_n = 0;
    teethfit::Mouth worn;
    teethfit::Fit fit;          // Auto now (for `who`)
    uint32_t who = 0;
    bool on = false;
    std::string head;           // whose head the fit is for ("Andy")
    bool proxy = false;         // the fit is from the other story head standing in (the worn one not measurable)
    std::string key;            // the head expected on the played body ("" its own): a new one starts over
    int scans = 0;              // searches asked for this head (at most 4)
    double next_scan = 0;
    std::string said;           // the last line logged (said once)
    std::string note;           // the Face page's line under the Teeth group
    double key_at = 0;          // when the expected head last changed
    double foreign_next = 0;    // 12-15: the worn head read at most once a second
    bool foreign = false;
    // headmesh (12-15): the head worn read off the body itself, any kind (facemesh.inc fm_worn_head)
    bool mesh = false;          // g_tf.worn is that head's own measure (not a story blob of the finder's)
    int mesh_tries = 0;         // reads asked for this head (at most TF_MESH_TRIES)
    int mesh_waits = 0;         // reads that found only the own story head on the body (the copy not on yet): not counted
                                // as tries, every 5 s, at most TF_MESH_WAITS
    double mesh_next = 0;
    std::string mesh_why;       // the last read's "not found" reason
} g_tf;
constexpr int TF_MESH_TRIES = 12;  // headmesh: once a second for 5 s, then every 5 s (about 40 s), then the stand-in stays
constexpr int TF_MESH_WAITS = 60;  // headmesh: while only the own head is on the body, every 5 s for 5 minutes
// 12-15 (live test23): a person's head (Ali's, Andy's) is not of the face-mesh finder's kind, so the router keeps the own
// head's mesh and the fit waited forever without a word. Set by plugin.cpp (null in the offline harness): whether the played
// body wears a head that is not its own story head.
bool (*g_tf_worn_foreign)(int w) = nullptr;
// headmesh (12-15): the bodies whose head is read (the body in the editor, then the played one: player_ptr, real_player_ptr)
uintptr_t player_ptr();
uintptr_t real_player_ptr();
const teethfit::Fit* tf_fit_for(uint32_t who) { return g_tf.on && who && who == g_tf.who && g_tf.fit.on() ? &g_tf.fit : nullptr; }
void tf_say(const std::string& s)
{
    if (s == g_tf.said)
        return;
    g_tf.said = s;
    logf("head bones: %s", s.c_str());
}
// a head blob's own shape (the game's words: ours are kept aside in g_fm_ours while our shape is in it)
bool tf_measure_blob(const FmBlob& b, teethfit::Mouth& m)
{
    FmHead t;
    if (!fm_take(t, b))
        return false;
    if (const auto it = g_fm_ours.find(b.at); it != g_fm_ours.end() && it->second.orig.size() == t.n && t.orig == it->second.cur) {
        t.orig = it->second.orig;
        fm_decode_all(t);
    }
    m = teethfit::measure(t.P, t.n);
    return m.ok;
}
const FmBlob* tf_blob(uintptr_t at)
{
    for (const FmBlob& b : g_fm_blobs)
        if (b.at == at)
            return &b;
    return nullptr;
}
bool tf_own_blob(const FmBlob& b, int w) { return !strncmp(fm_name(b.nrm8), FM_WHO[w], strlen(FM_WHO[w])); }
// the head the played body is meant to wear now: "" its own; else a key, whose ("Andy") and their sex (1 a woman, 2 a man, 0
// not known)
std::string tf_expected(std::string& name, int& sex)
{
    name.clear();
    sex = 0;
    if (g_wear.face.on() && !fc_resting()) {
        name = g_wear.face.name;
        sex = wd_sex_of_model(g_wear.face.model);
        char b[40];
        snprintf(b, sizeof b, "face %016llx %08x", static_cast<unsigned long long>(g_wear.face.model), g_wear.face.pieces.front().h);
        return b;
    }
    if (const int k = cc_head_now(); k >= 0 && static_cast<size_t>(k) < g_people.size()) {
        name = g_people[k].second;
        sex = cc_sex(g_people[k].first, cc_tag(g_people[k].first));
        return "headfrom " + g_people[k].first;
    }
    if (const int k = cc_look_now(); k != -1) {
        name = k >= 0 && static_cast<size_t>(k) < g_people.size() ? g_people[k].second : std::string("the person");
        sex = wd_main_sex(g_who_played);  // (a whole look: the body and the head are the person's)
        return "look " + (k >= 0 && static_cast<size_t>(k) < g_people.size() ? g_people[k].first : std::string("?"));
    }
    return {};
}
void tf_off(const std::string& why)
{
    if (g_tf.on && g_tf.fit.on()) {
        g_fs_dirty = true;
        ++g_tf_gen;
    }
    g_tf.on = false, g_tf.proxy = false;
    g_tf.fit = {};
    if (!why.empty())
        tf_say(why);
}
// headmesh (12-15, GUESS T-HM1): the head the body wears, measured from its own mesh whatever its kind (facemesh.inc
// fm_worn_head: the body's pieces, the blob shaped like a head). Reads only; at most once a second for the first 5 reads, then
// every 5 s, TF_MESH_TRIES in all per head (then the stand-in stays); once measured it is kept for that head (no re-reads).
// true: g_tf.worn holds that head's measure (g_tf.mesh).
bool tf_worn_mesh(int w, const std::string& name, const std::string& whoName)
{
    if (!g_cfg.head_mesh)
        return false;
    if (g_tf.mesh)
        return true;
    if (g_tf.mesh_tries >= TF_MESH_TRIES || g_now < g_tf.mesh_next || g_load_now || bs_game_switching())
        return false;
    ++g_tf.mesh_tries;
    g_tf.mesh_next = g_now + (g_tf.mesh_tries < 5 ? 1.0 : 5.0);
    FmWorn r;
    const uintptr_t played = real_player_ptr(), shown = player_ptr();
    bool got = fm_worn_head(played, w, g_tf.own[w], g_tf.own_at[w], r);
    if (!got && shown && shown != played) {
        const std::string why = r.why;
        got = fm_worn_head(shown, w, g_tf.own[w], g_tf.own_at[w], r);
        if (!got)
            r.why = why + "; the body in the editor: " + r.why;
    }
    if (!got && r.own_only && g_tf.mesh_waits < TF_MESH_WAITS) {  // the body still shows its own head: the copy is not on yet
        ++g_tf.mesh_waits, --g_tf.mesh_tries;
        g_tf.mesh_next = g_now + 5.0;
        g_tf.mesh_why = r.why;
        return false;
    }
    if (!got) {
        g_tf.mesh_why = r.why;
        if (g_tf.mesh_tries == 1 || g_tf.mesh_tries == TF_MESH_TRIES)
            tf_say(name + "'s head mesh is not found on the body yet (" + r.why + ") - " +
                   (g_tf.mesh_tries == TF_MESH_TRIES ? "no more looks for it (GUESS T-HM1)" : "looking again (" + std::to_string(TF_MESH_TRIES) + " looks in about 40 s)"));
        return false;
    }
    g_tf.worn = r.m, g_tf.worn_at = r.at, g_tf.worn_n = r.n, g_tf.mesh = true;
    char b[400];
    const teethfit::Mouth& o = g_tf.own[w];
    if (o.ok)
        snprintf(b, sizeof b, "; its eye line sits %.1f mm %s and %.1f mm %s than %s's own head's in the body's model space (GUESS T-HM2)",
                 std::fabs(r.m.selZ - o.selZ) * 1000.f, r.m.selZ < o.selZ ? "lower" : "higher", std::fabs(r.m.selY - o.selY) * 1000.f,
                 r.m.selY > o.selY ? "further back" : "further forward", whoName.c_str());
    else
        b[0] = 0;
    logf("head bones: %s's head measured - %s (its mesh %p: %u vertices, axis mode %u, piece %d of %u, box %.3f..%.3f / %.3f..%.3f / %.3f..%.3f m%s%s; "
         "%zu blobs read)%s",
         name.c_str(), teethfit::say_band(r.m).c_str(), reinterpret_cast<void*>(r.at), r.n, r.mode, r.piece, r.pieces, r.lo[0], r.hi[0], r.lo[1], r.hi[1], r.lo[2],
         r.hi[2], r.cx != 0 ? ", middle line moved to its centre" : "", r.deep ? ", three pointer steps from its piece (GUESS T-HM1b)" : "", r.blobs, b);
    return true;
}
void tf_tick()
{
    facecopy::g_head_keys = g_cfg.head_bones;
    facecopy::g_head_teeth = g_cfg.head_bones && g_cfg.head_teeth;
    const uint32_t who = g_who_played;
    const int w = who == PERSCHAR_JASON ? 1 : who == PERSCHAR_LUCIA ? 0 : -1;
    const int wm = fs_mesh_who();
    if (w < 0 || wm < 0) {
        tf_off({});
        g_tf.note.clear();
        return;
    }
    if (g_cc_who && g_cc_who != who) {  // the editor works on the other one: the played body keeps what it has
        g_tf.note = "Teeth: Auto works on the character you play.";
        return;
    }
    if (g_tf.who != who) {  // another character played: start over (their own head is measured on its own)
        tf_off({});
        g_tf.who = who, g_tf.key.clear(), g_tf.worn_at = 0, g_tf.scans = 0, g_tf.mesh = false;
    }
    const std::string whoName = FM_WHO[w];
    // the story heads (Lucia's, Jason's): measured whenever in memory (once a session) - the own head, and the stand-in for
    // a woman's or a man's head that cannot be measured itself
    const auto own_measured = [](int x, const FmBlob& b) {
        g_tf.own_at[x] = b.at;
        logf("head bones: %s's own head measured - mouth band %.1f mm below the eye line, %.1f mm in front of it (upper teeth), %.1f / %.1f mm (lower)",
             FM_WHO[x], (g_tf.own[x].selZ - g_tf.own[x].upZ) * 1000.f, (g_tf.own[x].selY - g_tf.own[x].upY) * 1000.f,
             (g_tf.own[x].selZ - g_tf.own[x].loZ) * 1000.f, (g_tf.own[x].selY - g_tf.own[x].loY) * 1000.f);
    };
    // headmesh (12-15): the played one's own head is taken first from the body that wears it (the router's blob while no
    // copied head is meant to be on) - the first normals only tell a woman's head of this kind from a man's (12-10), so a
    // blob named "Lucia" need not be hers
    // One that cannot be measured is read again every 5 s, not at every tick (72 KB and a whole face each time).
    if (g_now >= g_tf.own_next) {
        bool failed = false;
        if (!g_tf.own[w].ok && g_fmh[wm].at) {
            std::string n0;
            int s0 = 0;
            const FmBlob* rb = tf_blob(g_fmh[wm].at);
            if (rb && tf_own_blob(*rb, w) && tf_expected(n0, s0).empty()) {
                if (tf_measure_blob(*rb, g_tf.own[w]))
                    own_measured(w, *rb);
                else
                    failed = true;
            }
        }
        for (int x = 0; x < 2; ++x)
            if (!g_tf.own[x].ok)
                for (const FmBlob& b : g_fm_blobs)
                    if (tf_own_blob(b, x)) {
                        if (tf_measure_blob(b, g_tf.own[x])) {
                            own_measured(x, b);
                            break;
                        }
                        failed = true;
                    }
        if (failed)
            g_tf.own_next = g_now + 5.0;
    }
    if (!g_cfg.head_bones) {
        tf_off("head_bones=0 - the teeth stay where the game puts them");
        g_tf.note = "Teeth: head_bones=0 in modmee.ini - the teeth stay where the game puts them.";
        return;
    }
    if (!fs_teeth_auto(g_fs_v)) {
        tf_off("the Teeth row is on Off - the teeth stay where the game puts them (the sliders still move them)");
        g_tf.note = "Teeth: Auto is off - only the sliders below move them.";
        return;
    }
    std::string name;
    int sex = 0;
    const std::string key = tf_expected(name, sex);
    if (key != g_tf.key) {  // another head is meant to be on now
        g_tf.key = key, g_tf.scans = 0, g_tf.next_scan = g_now + 2.0;  // (the head goes on within a second or two)
        g_tf.key_at = g_now, g_tf.foreign = false, g_tf.foreign_next = 0;
        g_tf.worn_at = 0;
        g_tf.mesh = false, g_tf.mesh_tries = 0, g_tf.mesh_waits = 0, g_tf.mesh_next = g_now + 2.0, g_tf.mesh_why.clear();
        if (key.empty())
            tf_off(whoName + "'s own head again - the teeth back where the game puts them");
    }
    if (key.empty()) {
        g_tf.note = "Teeth: " + whoName + "'s own head - they sit where the game puts them.";
        return;
    }
    const FmHead& h = g_fmh[wm];
    const FmBlob* b = h.at ? tf_blob(h.at) : nullptr;
    if (b && tf_own_blob(*b, w)) {  // the own head is still on (a copied face waits for its owner in memory): nothing moves yet
        if (g_tf_worn_foreign && g_now - g_tf.key_at >= 3.0 && g_now >= g_tf.foreign_next) {
            g_tf.foreign_next = g_now + 1.0;
            g_tf.foreign = g_tf_worn_foreign(w);
        }
        if (!g_tf.foreign) {
            tf_off({});
            g_tf.note = "Teeth: waiting for " + name + "'s head to go on.";
            return;
        }
        b = nullptr;  // the body wears the copied head, but its mesh is not one the finder knows: as a head not in memory (below)
    }
    // headmesh: a head the finder does not list is read off the body itself (g_tf.worn, g_tf.mesh) and fitted below like a
    // listed head; until (or unless) it is, the search and the stand-in below
    if (!b && !tf_worn_mesh(w, name, whoName)) {
        // the head worn is not known (it came into memory after the last search, or is not of this kind): a search now and
        // then
        const bool quiet = g_load_now || bs_game_switching();
        if (!quiet && g_now >= g_tf.next_scan && g_tf.scans < 4 && g_fmf.state.load() == 0) {
            ++g_tf.scans;
            g_tf.next_scan = g_now + 15.0;
            fm_find_start(false);
            tf_say(name + "'s head is not found among the heads in memory yet - looking again (" + std::to_string(g_tf.scans) + " of 4)");
        }
        // GUESS (T-HB5): until (or unless) that head can be measured, the story head of its sex stands in for it - Jason's
        // for a man's head, Lucia's for a woman's (heads of one sex are closer to each other than to the other's)
        const int sw = sex == 2 ? 1 : sex == 1 ? 0 : -1;
        if (sw >= 0 && g_tf.own[sw].ok && g_tf.own[w].ok && (!g_tf.on || g_tf.proxy || g_tf.head != name)) {
            teethfit::Fit f = sw == w ? teethfit::Fit{} : teethfit::fit(g_tf.own[w], g_tf.own[sw]);
            if (g_cfg.teeth_tuck == 2)  // test29: teeth_tuck=2 tucks them in for a head that is not measured too (GUESS T-HM4)
                teethfit::tuck(f, 2);
            if (!g_tf.on || !f.close_to(g_tf.fit) || g_tf.head != name) {
                g_tf.fit = f, g_tf.on = true, g_tf.head = name, g_tf.proxy = true;
                g_fs_dirty = true;
                ++g_tf_gen;
                tf_say(name + "'s head is not measurable yet - " + std::string(FM_WHO[sw]) + "'s head stands in for a " + (sex == 2 ? "man's" : "woman's") +
                       " head (GUESS T-HB5): " + teethfit::describe(FM_WHO[sw], whoName, f));
            }
        }
        if (g_tf.scans >= 4 && g_now >= g_tf.next_scan && (!g_cfg.head_mesh || g_tf.mesh_tries >= TF_MESH_TRIES))
            tf_say(name + "'s head was not found among the heads of this kind (" + std::to_string(g_fm_blobs.size()) + " in memory)" +
                   (g_cfg.head_mesh ? " nor on the body (" + g_tf.mesh_why + ")" : std::string()) + " - " + (g_tf.on ? "the stand-in fit stays" : "the teeth stay") +
                   " (GUESS T-HB5: a head of another kind; the Teeth sliders move them by hand)");
        g_tf.note = g_tf.on ? std::string("Teeth: fitted to ") + (g_tf.proxy ? "a " + std::string(sex == 2 ? "man's" : "woman's") + " head for now (" + name + "'s is not measured yet)."
                                                                       : g_tf.head + "'s head.")
                            : "Teeth: measuring " + name + "'s head ...";
        return;
    }
    if (b && (h.at != g_tf.worn_at || h.n != g_tf.worn_n)) {  // a new head on the body: measure it (its own shape)
        g_tf.worn_at = h.at, g_tf.worn_n = h.n, g_tf.mesh = false;
        g_tf.worn = teethfit::measure(h.P, h.n);
        if (!g_tf.worn.ok)
            tf_say(name + "'s head could not be measured (no nose tip, chin or eye line found) - the teeth stay");
    }
    if (!g_tf.worn.ok) {
        tf_off({});
        g_tf.note = "Teeth: " + name + "'s head could not be measured - use the sliders.";
        return;
    }
    if (!g_tf.own[w].ok) {
        tf_off(whoName + "'s own head has not been in memory since the game started - nothing to measure the mouth against yet; the teeth stay "
                         "(GUESS T-HB1: put " + whoName + "'s own head on once, then the copy again)");
        g_tf.note = "Teeth: " + whoName + "'s own head is not measured yet - put it on once (Undo), then the copy again.";
        return;
    }
    // head_mesh=2 (GUESS T-HM2b): where the worn head's mouth sits in the body's model space; else from the eye lines (T-HB2)
    teethfit::Fit f = g_cfg.head_mesh == 2 ? teethfit::fit_abs(g_tf.own[w], g_tf.worn) : teethfit::fit(g_tf.own[w], g_tf.worn);
    teethfit::tuck(f, g_cfg.teeth_tuck);  // GUESS T-HM4 (teeth_tuck=0: never)
    if (!g_tf.on || g_tf.proxy || !f.close_to(g_tf.fit) || g_tf.head != name) {
        g_tf.fit = f, g_tf.on = true, g_tf.head = name, g_tf.proxy = false;
        g_fs_dirty = true;  // bound onto the skeleton with the other face bones (fs_tick -> fs_bind)
        ++g_tf_gen;
        std::string how = g_cfg.head_mesh == 2 ? "GUESS T-HM2b: where the two mouths sit in the body's model space" : "GUESS T-HB2: eye line to mouth";
        how += g_tf.mesh ? ", T-HM1: measured from the mesh the body wears" : ", measured from the two head meshes";
        std::string line = teethfit::describe(name, whoName, f) + " (" + how + ")";
        if (g_cfg.head_mesh == 2)  // (describe says "from the eye line": not this variant's way)
            if (const size_t at = line.find(" (from the eye line)"); at != std::string::npos)
                line.replace(at, 20, " (where they sit)");
        tf_say(line);
        if (f.capped && f.tuck == 0)
            tf_say(name + "'s mouth is more than 15 mm from where " + whoName + "'s teeth can follow - they may still show (teeth_tuck=1 in modmee.ini "
                   "makes them smaller inside the closed mouth then, GUESS T-HM4; or the Teeth sliders)");
    }
    const std::string from = g_tf.mesh ? ", measured on the head worn" : "";
    g_tf.note = f.on() ? "Teeth: Auto fits them to " + name + "'s mouth (" + teethfit::say_move(0.5f * (f.top_up + f.bot_up), 0.5f * (f.top_fwd + f.bot_fwd)) +
                             " than " + whoName + "'s own" + from + ")." + (f.tuck != 0 ? " Tucked in smaller (teeth_tuck)." : "")
                       : "Teeth: " + name + "'s mouth is where " + whoName + "'s is - nothing to move" + from + ".";
}

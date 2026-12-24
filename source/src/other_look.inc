// other_look.inc - "A person's whole look" for Jason: another adult's head, skin and body parts on him, his own
// clothes kept, and his own look back at a click. A small machine of its own beside Lucia's swap (which is not
// touched): it reads the person (someone in the world, or a hidden copy 10 m below that is deleted right after),
// keeps their pieces in memory, and puts them on through an outfit request.
// ADULTS ONLY, fail closed, fixed in code: the same check as "Become someone" (src_adult: a head from the game
// data's list of adult heads, nothing from a child's wardrobe, adult body length), and only for Jason himself.
// Credit: KLVS and Z-ROX (GPL-3.0) for the item tables and the outfit calls.
constexpr uint32_t OL_JASON = 0x072B3FF4u;  // joaat32("player_jason")
bool wd_recorded_clothing(uint32_t h);  // wear.inc
extern bool g_wd_extra_done;
extern uint32_t g_wd_gen;
bool ol_clothing(uint32_t h)
{
    if (is_wearable(h) || h == 0x016A3A89u || h == 0xD4E2C10Du || h == 0x08006A1Cu)
        return true;
    if (is_known_identity(h))
        return false;
    if (nk_defined_clothing(h))
        return true;
    // A missing definition can otherwise put a mask or glove in the
    // donor's identity. A known excluded definition still wins.
    return h != NK_JASON_LAYER && !in(zt::CHILD_ITEMS, h) && wd_recorded_clothing(h) && !nk_def_type(h);
}
struct OlState {
    enum St { Off, Find, Spawn, WaitSpawn, Hide, Settle, Hold, Apply, On, Back, Cached } st = Off;
    uint32_t who = 0;         // the character this state is for
    bool loaded = false;      // his file was read
    uint64_t model = 0;       // the person's model
    std::string label;        // their name for the panel
    vise::NativeHandle src{};
    bool exact = false, prev_exact = false;
    uint32_t kit = 0, prev_kit = 0;  // the outfit `items` were read in (0: not told, the model's first is held)
    std::vector<Item> exact_clothes, prev_exact_clothes;
    bool ours = false;
    bool kill = false;        // the hidden copy is done with: deleted at the next tick inside its own script
    double keep = 0;          // when the person's model was last asked for (it keeps their pieces usable)
    uintptr_t owner = 0;
    uint32_t owner_key = 0;   // the id of the script thread the hidden copy was made in (0: not readable)
    double kill_at = 0;       // when the hidden copy was first due to be deleted
    int kill_tries = 0;       // deletes asked for that left it standing
    SpawnTask task;
    double at = 0, t0 = 0, next = 0, settle_at = 0;
    int settle = 0, tries = 0;
    std::vector<Item> reset_clothes;
    struct Owner {
        uintptr_t actor;
        uint32_t load, who, wardrobe;
        bool copy;
        double visit;
        bool operator==(const Owner&) const = default;
    };
    modmee::Delivery<Owner,story_body::LookProof> delivery;
    bool check_selected = false, resubmitted = false;
    std::vector<Item> last_cap;
    std::vector<Item> items;  // the person's pieces that go onto him (no clothes)
    std::vector<Item> own;    // his own pieces that came off (no clothes)
    std::vector<Item> own_cloth;  // a look of the other sex: the clothes he wore when its person's clothes went on
    uint64_t cloth_model = 0;     // ... and the person whose clothes went on him (they come off with that look)
    std::vector<Item> settled;  // what he showed after the look went on: only a change from this is put right
    std::vector<uint32_t> shown;  // the look's own pieces (head, hair, skin ...) he showed after it went on (of shown_model)
    uint64_t shown_model = 0;
    std::vector<uint32_t> stays;  // his own pieces still on him right after the look went on: the game keeps them (until a load)
    double stays_at = 0;          // when: after 20 s they count again (a shop or the game's wardrobe has no loading screen)
    std::vector<uint32_t> kept;   // his own pieces the game puts on him whatever he is dressed in: not counted (until a load)
    std::vector<uint32_t> again_own;  // the look went on again for these pieces of his own alone (how the kept ones are told)
    int again_clash = 0;          // ... times in a row with one of them where the look has a piece of its own (kept at 3 all the same)
    std::vector<uint32_t> clash_own;  // ... and the pieces that count is of (others back: a new count)
    uint64_t kept_model = 0;      // ... both learnt with this person's look
    std::vector<uint32_t> flaky;  // pieces of the look the game shows and drops on its own: not counted (until a load)
    std::map<uint32_t, int> drops;  // pieces of the look gone by themselves (a second time makes them flaky)
    std::vector<uint32_t> drop_seen;  // pieces of the look off him now (counted once each time they go)
    redress::Turn turn;           // GUESS LMB-H (look_redress=1): the pieces on him that are not the look's, last pass (a change: re-dress)
    int redress_said = 0;         // ... how many times a piece of the look that went with a re-dress was said (a few per load)
    std::vector<uint32_t> shown_best;  // the most of the look he showed after a put-on: looked for again after a load
    bool fresh = false;           // the look just went on: what he shows next is learnt (settled, shown)
    bool said_wait = false;       // the waiting between tries was written down
    std::vector<std::pair<uint32_t, float>> dofs, merged;
    uint32_t hold = 0xFFFFFFFF, coll = 0xFFFFFFFF;
    std::pair<uint64_t, uint64_t> hold_id{}, id{};
    bool was_on = false;      // a look was on when another was asked for
    // ... and whose it was, while that pick is under way: if the new look cannot be taken, the one he wears is still that
    // person's (ol_fail). Until 12-10 a pick that failed left the new person's model and name with the old pieces - the
    // other body (bodyswap.inc), the wardrobe's sex and the clothes of a look of the other sex all go by the model.
    uint64_t prev_model = 0, prev_cloth_model = 0;
    std::string prev_label;
    std::vector<Item> prev_items, prev_own_cloth;
    // A replay has its own source already. Only a new pick may resolve a model.
    bool replaying() const {
        return was_on && !prev_model && !read_only && (st == Find || st == Hold || st == Apply);
    }
    void pin_clothes(const std::vector<Item>& all);
    // The F5 preview can change several times before the player changes once.
    // Keep the source for that player until close, never the preview's last pick.
    struct PlayedLook {
        uintptr_t actor = 0;
        uint32_t load = 0;
        std::vector<Item> source;
    } played;
    std::vector<std::pair<uint32_t, float>> prev_dofs;
    bool cached = false;      // the pieces come from an earlier read of this person: no hidden copy
    bool read_only = false;   // "Read everyone": the person is read and kept in a file, nothing is put on anyone
    int read_result = 0;      // read_only: 1 read, -1 refused or failed
    uint16_t word = 0, word_old = 0;  // the game's request for the person's model with their own outfit
    uint32_t mid = INVALID_MODEL_ID;
    IdOut oid{};
} g_ol;
void ol_word_drop(uint16_t& w)
{
    if (w && g_base && site_ok(S_MODEL_REQUEST_RELEASE)) {
        auto f = reinterpret_cast<void (*)(uint16_t*)>(g_base + S_MODEL_REQUEST_RELEASE.rva);
        f(&w);
    }
    w = 0;
}
void ol_reset(uint32_t who)
{
    ol_word_drop(g_ol.word);
    ol_word_drop(g_ol.word_old);
    g_ol = OlState{};
    g_ol.who = who;
    g_ol.loaded = who != 0;
}
bool g_ol_kick_real = false;  // the editor closed with another look than the played one last got: the look goes on him
bool g_ol_picked_in_subj = false;  // a person's look was picked while the editor worked on his copy (even the same one again)
bool g_ol_kick_force = false;      // ... and the editor closed: the look goes on the played character anew, whatever he shows
uint64_t g_ol_real_model = 0;  // the person whose look the played one was last given (0: not known since this start)
bool g_ol_kick = false;  // the editor's stand-in came up: a look he wears is put on it
// "Own look" chosen in the editor goes onto the editor's copy; the played one still wears the person's look. These
// keep his own pieces (put aside when the look went on him) so the look machine takes the look off him too on close.
bool g_ol_back_real = false;       // the editor closed with his own look chosen: off the played character as well
bool g_ol_backing_real = false;    // restoring the played character after a preview
// (12-11 01:35, the "monster" Jason: another man's head, hair, beard and body under his own sliders) When the mod's own
// put-ons last went onto the played one (his look machine) and onto the editor's copy (the stand-in's list of what the
// played one wears). A list read off a body in the same pass as such a put-on is still the body from before it: the
// wardrobe keepers wait for the body after it, and a put-on of theirs asked before it is dropped, never laid over it.
double g_ol_put_at = -1e9;
std::vector<Item> g_ol_real_own;   // his own pieces, as the look machine had them for the played character
// ... and, when that look is one of the other sex: whose clothes came with it, and his own clothes put aside then. Until
// 12-10 these were lost when the copy got his own look back, and at the close the played one kept her clothes on his
// own body.
uint64_t g_ol_real_cloth_model = 0;
std::vector<Item> g_ol_real_own_cloth;
uintptr_t cc_doll_ptr();  // creator.inc: the editor's copy, 0 when none
// His own look as the game gives a fresh body of his (the editor's copy before anything of ours goes on it): his head,
// face and body pieces, no clothes. The way back to his own look uses these, not a list read off him while a look was
// on (12-09: that list had another man's body and no head - "own look" left him headless every time).
std::vector<Item> g_ol_base_own;
bool g_ol_own_asked = false;  // "own look" was chosen in the editor: on close it goes onto the played character too
std::filesystem::path ol_base_file() { return g_dir / L"modmee_base_072b3ff4.txt"; }
void ol_base_load()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    FILE* f = _wfopen(ol_base_file().c_str(), L"rb");
    if (!f)
        return;
    unsigned a = 0, b = 0;
    while (fscanf(f, "%x %x", &a, &b) == 2 && g_ol_base_own.size() < 200)
        g_ol_base_own.push_back({a, b});
    fclose(f);
    if (!story_body::own(OL_JASON, story_body::inspect(g_ol_base_own)))
        g_ol_base_own.clear();  // not a whole head: not used
}
// From the fresh copy (creator.inc, once it stands): only a list with his appearance pieces (head, face) is kept.
void ol_base_take(const std::vector<Item>& fresh)
{
    std::vector<Item> b;
    for (const auto& i : fresh)
        if (!ol_clothing(i.h))
            b.push_back(i);
    const int heads = static_cast<int>(std::count_if(b.begin(), b.end(), [](const Item& i) { return in(zt::APPEAR, i.h); }));
    if (heads < 1 || b.size() < 5 || !story_body::own(OL_JASON, story_body::inspect(b)))
        return;
    std::vector<Item> x = b, y = g_ol_base_own;
    auto key = [](const Item& i) { return (static_cast<uint64_t>(i.h) << 32) | i.v; };
    std::sort(x.begin(), x.end(), [&](const Item& p, const Item& q) { return key(p) < key(q); });
    std::sort(y.begin(), y.end(), [&](const Item& p, const Item& q) { return key(p) < key(q); });
    if (x.size() == y.size() && std::equal(x.begin(), x.end(), y.begin(), [&](const Item& p, const Item& q) { return key(p) == key(q); }))
        return;
    g_ol_base_own = b;
    if (FILE* f = _wfopen(ol_base_file().c_str(), L"wb")) {
        for (const auto& i : b)
            fprintf(f, "%08x %08x\n", i.h, i.v);
        fclose(f);
    }
    logf("whole look: his own head and body as the game gives them: %zu pieces (%d appearance pieces) - kept for the way back to his own look", b.size(), heads);
}
bool ol_on() { return g_ol.st == OlState::On; }
bool ol_busy() { return g_ol.st != OlState::Off && g_ol.st != OlState::On; }
std::filesystem::path ol_file(uint32_t who)
{
    wchar_t fn[48];
    swprintf(fn, 48, L"modmee_whole_%08x.txt", who);
    return g_dir / fn;
}
uint32_t g_ol_file_generation = 0;
bool ol_save()
{
    if (g_ol.who!=OL_JASON || ol_busy()) return false;
    const auto file=ol_file(g_ol.who);
    if (g_ol.st==OlState::Off) {
        std::error_code ec;
        if (!DeleteFileW(file.c_str()) && (std::filesystem::exists(file,ec) || ec)) return false;
    } else {
        if (g_ol.label.find_first_of("\r\n")!=std::string::npos) return false;
        char line[128];
        snprintf(line,sizeof line,"model %016llx\nlabel ",(unsigned long long)g_ol.model);
        std::string body=std::string(line)+g_ol.label+"\n";
        auto append=[&](const char* key,const auto& pieces) {
            for (const auto& i:pieces) {
                snprintf(line,sizeof line,"%s %08x %08x\n",key,i.h,i.v);
                body+=line;
            }
        };
        append("item",g_ol.items);
        append("own",g_ol.own);
        append("garment",g_ol.exact_clothes);
        if (g_ol.cloth_model) {
            snprintf(line,sizeof line,"clothmodel %016llx\n",(unsigned long long)g_ol.cloth_model);
            body+=line;
        }
        append("owncloth",g_ol.own_cloth);
        for (const auto& [id,v]:g_ol.dofs) {
            snprintf(line,sizeof line,"dof %08x %.6f\n",id,v);
            body+=line;
        }
        if (!save_snapshot(file,SnapshotKind::Look,g_ol.who,body)) return false;
    }
    ++g_ol_file_generation;
    return true;
}
void ol_drop(uint32_t& c)
{
    if (coll_valid(c))
        coll_release(c);
    c = 0xFFFFFFFF;
}
// Stop only an automatic rebuild. It owns no borrowed person or spawn.
void ol_stop_replay()
{
    if (!g_ol.replaying()) return;
    ol_drop(g_ol.coll);
    g_ol.delivery.reset();
    g_ol.st = OlState::On;
    g_ol.was_on = false;
    g_ol.next = g_now + 2.0;
}
void ol_forget_actions()
{
    g_ol_kick = g_ol_kick_real = g_ol_kick_force = false;
    g_ol_picked_in_subj = g_ol_own_asked = false;
    g_ol_back_real = g_ol_backing_real = false;
}
// The person's pieces stay in memory through a collection that is kept requested.
bool ol_hold_make()
{
    ol_drop(g_ol.hold);
    g_ol.hold = coll_new();
    if (!coll_valid(g_ol.hold))
        return false;
    for (const auto& i : g_ol.items)
        if (!coll_insert(g_ol.hold, i.h, i.v)) {
            ol_drop(g_ol.hold);
            return false;
        }
    if (!internal_request(g_ol.hold)) {
        ol_drop(g_ol.hold);
        return false;
    }
    g_ol.hold_id = coll_request_id(g_ol.hold);
    return true;
}
void ol_load(uint32_t who)
{
    ol_drop(g_ol.hold);
    ol_drop(g_ol.coll);
    ol_reset(who);
    ol_forget_actions();
    g_ol_real_model = g_ol_real_cloth_model = 0;
    g_ol_real_own.clear();
    g_ol_real_own_cloth.clear();
    if (who != OL_JASON)
        return;
    SavedSnapshot saved;
    if (!SavedSnapshot::read(_wfopen(ol_file(who).c_str(),L"rb"),SnapshotKind::Look,who,saved))
        return;
    g_ol.model=saved.model;
    g_ol.label=trim(saved.label);
    g_ol.items=std::move(saved.items);
    g_ol.own=std::move(saved.own);
    g_ol.cloth_model=saved.cloth_model;
    g_ol.dofs=std::move(saved.controls);
    for (auto i:saved.exact_clothes)
        if (!in(zt::CHILD_ITEMS,i.h) && !story_body::essential(story_body::place(i.h)))
            g_ol.exact_clothes.push_back(i);
    for (auto i:saved.own_cloth)
        if (!in(zt::CHILD_ITEMS,i.h)) g_ol.own_cloth.push_back(i);
    // what was saved is checked again: only pieces with an adult head among them, nothing of a child's
    bool head = model_adult(g_ol.model), child = model_child(g_ol.model);
    for (const auto& i : g_ol.items) {
        head = head || std::binary_search(std::begin(zt::HEADS), std::end(zt::HEADS), i.h);
        child = child || std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), i.h);
    }
    for (auto i:g_ol.own) child=child || in(zt::CHILD_ITEMS,i.h);
    if (!head || child || g_ol.own.empty()) {
        logf("whole look: the saved look for %08x is not usable - his own look stays", who);
        ol_reset(g_ol.who);
        return;
    }
    complete_look_legs(g_ol.model,g_ol.items);
    g_ol.exact = true;  // older files still own their saved body, never a model cache's replacement
    g_ol.kit = person_kit(g_ol.model, g_ol.exact_clothes);
    ol_hold_make();
    g_ol.st = OlState::On;
    g_ol.next = g_now + 3.0;
    if (!g_subj.on) {
        g_ol.played = {real_player_ptr(),g_load_over_gen,g_ol.items};
        g_ol_real_model = g_ol.model;  // what the file says he wears: the played character wears it
    }
    logf("whole look: %08x wears the look of %s since an earlier start (%zu pieces, %zu of his own put aside)", who, g_ol.label.c_str(), g_ol.items.size(), g_ol.own.size());
}
void ol_back_failed()
{
    ol_drop(g_ol.coll);
    g_ol.delivery.reset();
    if (g_ol_backing_real) ol_load(OL_JASON);
    else g_ol.st = g_ol.items.empty() ? OlState::Off : OlState::On;
    g_ol_backing_real = g_ol_own_asked = false;
    g_cc_note = "His own look could not be put back. Try again.";
    logf("whole look: %s", g_cc_note.c_str());
}
void ol_prev_drop()
{
    g_ol.prev_model = 0, g_ol.prev_cloth_model = 0;
    g_ol.prev_kit = 0;
    g_ol.prev_label.clear();
    g_ol.prev_items.clear();
    g_ol.prev_own_cloth.clear();
    g_ol.prev_dofs.clear();
    g_ol.prev_exact = false;
    g_ol.prev_exact_clothes.clear();
}
void lc_cancel();  // creator.inc
void orig_cancel(uint32_t who);  // orig.inc
void ol_fail(const char* why)
{
    g_ol.delivery.reset();
    logf("whole look: stopped - %s", why);
    if (!g_ol.read_only)
        g_cc_note = std::string("Could not take that look: ") + why + ".";
    ol_drop(g_ol.coll);
    if (g_ol.src.valid() && g_ol.ours)
        g_ol.kill = true;  // deleted from inside its own script (ol_tick)
    else
        g_ol.src = {};
    g_ol.cached = false;
    if (g_ol.read_only) {
        g_ol.read_result = -1;
        g_ol.st = OlState::Off;
        return;
    }
    if (full_pending(OL_JASON)) lc_cancel();
    if (g_ol.replaying()) {
        ol_stop_replay();
        return;
    }
    ol_word_drop(g_ol.word);
    if (g_ol.was_on && g_ol.prev_model) {  // the look he wore before stays on
        g_ol.own_cloth = g_ol.prev_own_cloth;
        g_ol.model = g_ol.prev_model, g_ol.cloth_model = g_ol.prev_cloth_model;
        g_ol.kit = g_ol.prev_kit;
        g_ol.label = g_ol.prev_label;
        g_ol.items = g_ol.prev_items;
        g_ol.dofs = g_ol.prev_dofs;
        g_ol.exact = g_ol.prev_exact;
        g_ol.exact_clothes = g_ol.prev_exact_clothes;
        g_ol.merged.clear();
        ol_hold_make();  // even two people of the same model can have different pieces
        g_ol.word = g_ol.word_old;
        g_ol.word_old = 0;
        g_ol.st = OlState::On;
        g_ol.next = g_now + 2.0;
    } else {
        ol_word_drop(g_ol.word_old);
        ol_drop(g_ol.hold);
        g_ol.items.clear();
        g_ol.exact_clothes.clear();
        g_ol.exact = false;
        g_ol.st = OlState::Off;
    }
    g_ol.was_on = false;
    ol_prev_drop();
}
// The pieces of a person stay independent of body_meshes so a reload can change the
// setting without rereading another instance. Filter the applied list in ol_want.
// lookfilter (12-11): and only the pieces look_off (wear_ui.inc) lets through - a piece no table knows that sits in no
// place of the body's own stays off (a woman's look came with a goatee line and a chin tuft), as does facial and chest
// hair when the look gives him a woman's body.
std::vector<Item> ol_pieces(const std::vector<Item>& all, uint64_t model)
{
    std::vector<Item> pieces;
    const bool woman = wd_sex_of_model(model) == 1;
    std::string lf;
    for (const auto& i : all) {
        if (ol_clothing(i.h))
            continue;
        if (const int why = look_off(i.h, woman)) {
            char b[64];
            snprintf(b, sizeof b, "%08x@%08x%s ", i.h, wd_slot(i.h), why == 2 ? "(facial/chest hair)" : why == 3 ? "(ini)" : "");
            lf += b;
            continue;
        }
        pieces.push_back(i);
    }
    if (!lf.empty())
        logf("whole look: pieces of the person left off (no table knows them and they sit in no place of the body's own; piece@place): %s- modmee.ini look_keep=<piece or place> puts one back on, look_unknown=1 all of them",
             lf.c_str());
    complete_look_legs(model,pieces);
    return pieces;
}
// The body, clothes and shape must come from the same adult read.
void OlState::pin_clothes(const std::vector<Item>& all) {
    exact = true;
    exact_clothes.clear();
    for (const auto& i : all)
        if (ol_clothing(i.h) && !in(zt::CHILD_ITEMS, i.h)) exact_clothes.push_back(i);
}
bool ol_try_cached(uint64_t model)
{
    OlState& o = g_ol;
    PersonRead r;
    if (o.exact && !o.read_only) return false;  // Find will reuse the pinned pieces
    if (!person_load(model, r) || !r.sure)  // a record without body controls: read from the person again
        return false;
    const auto pieces = ol_pieces(r.items, model);
    if (pieces.size() < 3)
        return false;
    // Keep this source even if the separate model request is unavailable.
    o.items = pieces;
    o.kit = r.kit;
    o.pin_clothes(r.items);
    o.dofs = r.dofs;
    o.merged.clear();
    ol_drop(o.hold);
    if (!g_wear_ok) return true;
    const uint32_t mid = model_id_of(model);
    const auto outfits = model_outfits(model);
    IdOut oid{};
    if (mid == INVALID_MODEL_ID || outfits.empty())
        return true;
    const bool told = std::any_of(outfits.begin(), outfits.end(), [&](const auto& p) { return r.kit && p.first == r.kit; });
    if (!model_outfit_id(mid, told ? r.kit : outfits.front().first, oid))
        return true;
    const uint16_t w = request_model_wearing(mid, oid);
    if ((w & MODEL_REQUEST_INDEX_MASK) == 0)
        return true;
    o.word = w;
    o.mid = mid;
    o.oid = oid;
    o.cached = true;
    o.st = OlState::Cached;
    return true;
}
bool hv_on();
std::string hv_status();
void hv_tick();
// Check before lc_arm replaces the previous snapshot, walk or target.
// A background repair can yield, a user-initiated reselect cannot.
bool ol_pick_blocked()
{
    return g_who_played != OL_JASON || g_ol.who != OL_JASON || hv_on() ||
           (g_ol.src.valid() && g_ol.ours) ||
           (ol_busy() && (!g_ol.replaying() || full_pending(OL_JASON)));
}
// Asked for from the panel. kind 0: his own look back, 1: the nearest person, 2: a person from the list.
void ol_ask(int kind, uint64_t model, const std::string& label)
{
    live_cancel();
    if (g_who_played != OL_JASON || g_ol.who != OL_JASON) {
        g_cc_note = "This page works for Lucia and Jason.";
        return;
    }
    if (hv_on()) {
        g_cc_note = "Still reading everyone (" + hv_status() + "): wait for it, or stop it on this page.";
        return;
    }
    ol_stop_replay();
    if (ol_busy() || (g_ol.src.valid() && g_ol.ours)) {
        g_cc_note = "Still busy with the last choice: try in a moment.";
        // (SURPRISE 12-11: said in the log too - a pick lost this way looked like "does not apply properly")
        logf("whole look: the pick of %s is not taken - still busy with the last choice (%s)", label.empty() ? "a look" : label.c_str(),
             ol_busy() ? "that look is on its way" : "its hidden copy still stands");
        return;
    }
    const auto me = player_ped();
    if (!me.valid() || !exists(me))
        return;
    if (kind == 0) {
        ol_base_load();
        if (g_ol.st != OlState::On && (g_who_played != OL_JASON || g_ol_base_own.empty())) {
            g_cc_note = "He already wears his own look.";
            return;
        }
        ol_forget_actions();
        if (g_subj.on)
            g_ol_own_asked = true;  // on close, the played character gets it as well
        g_ol.st = OlState::Back;
        g_ol.t0 = g_now;
        g_ol.at = g_now;
        g_ol.tries = 0;
        g_cc_note = "His own look comes back in a moment.";
        return;
    }
    g_ol.resubmitted = false;
    g_ol.was_on = g_ol.st == OlState::On;
    if (orig_due_for(OL_JASON)) orig_cancel(OL_JASON);
    const std::string label_was = g_ol.label;
    g_ol_own_asked = false;
    if (g_subj.on)
        g_ol_picked_in_subj = true;  // on close the played character gets it too, also the same look again (12-09: after
                                     // waking his look could not be put on again by picking it, only by another one)
    if (kind == 1) {
        g_ol.label = "the person next to him";
    } else {
        if (!model || model_id_of(model) == INVALID_MODEL_ID) {
            g_cc_note = "That is not a person model this game knows.";
            return;
        }
        g_ol.label = label;
    }
    ol_prev_drop();
    if (g_ol.was_on) {  // whose look he wears now: it stays that person's if this one cannot be taken (ol_fail)
        g_ol.prev_model = g_ol.model, g_ol.prev_cloth_model = g_ol.cloth_model;
        g_ol.prev_kit = g_ol.kit;
        g_ol.prev_label = label_was;
        g_ol.prev_items = g_ol.items;
        g_ol.prev_own_cloth = g_ol.own_cloth;
        g_ol.prev_dofs = g_ol.dofs;
        g_ol.prev_exact = g_ol.exact;
        g_ol.prev_exact_clothes = g_ol.exact_clothes;
    }
    full_target(OL_JASON, model);
    // Selecting the current row again is an explicit retry. A fresh nearby
    // selection (kind 1) is always allowed, even on the same model.
    if (kind == 2 && g_ol.was_on && model == g_ol.model && label == label_was) {
        ol_prev_drop();
        g_ol.st = OlState::Find;
        g_ol.t0 = g_ol.at = g_now;
        g_ol.tries = 0;
        g_ol.cached = false;
        return;
    }
    g_ol.word_old = g_ol.word;
    g_ol.word = 0;
    g_ol.exact = false;
    g_ol.exact_clothes.clear();
    g_ol.kit = 0;
    g_ol.model = model;
    g_ol.st = OlState::Find;
    g_ol.t0 = g_ol.at = g_now;
    g_ol.next = 0;
    g_ol.tries = 0;
    g_ol.settle = 0;
    g_ol.read_only = false;
    g_ol.cached = false;
    g_ol.last_cap.clear();
    const bool c = kind == 2 && ol_try_cached(model);
    logf("whole look: asked for the look of %s (model %016llx)%s", g_ol.label.c_str(), (unsigned long long)model, c ? " - read before, no hidden copy" : "");
}
// What he should wear with the look on: his clothes as they are now, and the person's pieces.
// The clothes of the person of `model` as read before (their record, checked again when read): what a look of the
// other sex brings along. Empty when there is no record yet (looked for again a second later).
const std::vector<Item>& person_cloth(uint64_t model)
{
    // A partial early read can precede the adult owner's wardrobe entry.
    // Re-read once after discovery, keeping earlier references valid.
    static std::map<std::pair<uint64_t, bool>, std::pair<std::vector<Item>, double>> cache;
    if (g_ol.exact && !g_ol.read_only && model == g_ol.model) return g_ol.exact_clothes;
    auto& e = cache[{model, g_wd_extra_done}];
    if (!model || !e.first.empty() || g_now < e.second)
        return e.first;
    e.second = g_now + 1.0;
    PersonRead r;
    if (person_load(model, r))
        for (const auto& i : r.items)
            if (ol_clothing(i.h) && !std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), i.h))
                e.first.push_back(i);
    return e.first;
}
std::vector<Item> gt_game_cloth(uint32_t who);  // dressgate.inc: the clothes of the game's last own outfit for a main character
bool wd_at_work();                              // wear_ui.inc: the wardrobe is putting the body his look machine looks at right just now
// A look of the other sex is on him (or is being put on): a woman's on Jason.
bool ol_cross() { return g_ol.who == OL_JASON && g_ol.model && wd_sex_of_model(g_ol.model) == 1; }
bool mf_editor_open();  // creator.inc
bool ol_recovery_wait(bool mirror);  // dressgate.inc
extern bool g_game_cut;
std::vector<Item> ol_want(const std::vector<Item>& cur)
{
    // The person's pieces first, his clothes after: where both have a piece for the same place the game keeps
    // the later one (seen on Lucia 12-08: asked for first, her trousers lost to the person's bare legs).
    // His wardrobe set (hair, beard, tattoos, clothes ...) is laid over it last: wd_on_main.
    wd_sex_sync();  // the set for the body he shows with this list (a look of the other sex has its own)
    std::vector<Item> w;
    std::string marks;  // #6: the person's freckles and moles left off (Freckles and moles: Off on the Body page)
    for (const auto& i : g_ol.items) {
        if (!full_pending(g_ol.who) && g_cc_marks && (g_cc_marks & skin_mark(i.h))) {
            char b[16];
            snprintf(b, sizeof b, "%08x ", i.h);
            marks += b;
            continue;
        }
        if (!ol_clothing(i.h) || !contains(cur, i.h))
            w.push_back(i);
    }
    marks_note("on Jason", marks);
    if (!g_cfg.body_meshes) {
        // Only a verified Jason kit can supply the pair. During replay the
        // actor can already be wearing the donor head, so check the saved
        // return kit too. Never strip foreign anatomy to make a proof pass.
        const auto native = [](const auto& row) {
            return body_preset::complete(row) &&
                   story_body::own(OL_JASON,story_body::inspect(row));
        };
        if (g_ol.who != OL_JASON || g_who_played != g_ol.who || ol_cross() ||
            story_body::foreign_anatomy(g_ol.who,cur) ||
            story_body::foreign_anatomy(g_ol.who,g_ol.items) ||
            (!native(cur) && !native(g_ol.own))) return {};
        std::erase_if(w, [](Item i) {
            const auto slot = story_body::place(i.h);
            return slot == story_body::upper || slot == story_body::lower ||
                   in(zt::BODY_UPPER,i.h) || in(zt::BODY_LOWER,i.h);
        });
        const auto pair = body_preset::storyPair(body_preset::jasonBody);
        w.push_back(pair.u);
        w.push_back(pair.l);
        if (!story_body::selected(story_body::inspect(w), w, g_ol.items, false, g_ol.who)) return {};
    }
    // A look of the other sex brings its person's own clothes: his are made for his own body (12-10: a man's jacket
    // and beard on a woman's body in the editor, her chest through his shirt). His own, as he wore them when hers went
    // on, are kept and go back on with the next look of his own sex or his own look.
    const bool full = full_pick(g_ol.who, g_ol.model);
    const std::vector<Item>* theirs = (full || ol_cross()) ? &person_cloth(g_ol.model) : nullptr;
    if (theirs && !theirs->empty()) {
        g_ol.cloth_model = g_ol.model;
        for (const auto& i : *theirs)
            if (!contains(w, i.h))
                w.push_back(i);
    } else {
        const std::vector<Item>* was = g_ol.cloth_model ? &person_cloth(g_ol.cloth_model) : nullptr;
        bool had = false;
        for (const auto& i : cur) {
            if (!ol_clothing(i.h) || contains(w, i.h))
                continue;
            if (was && contains(*was, i.h)) {
                had = true;  // the clothes of the look of the other sex that was on: they come off with it
                continue;
            }
            w.push_back(i);
        }
        if (had) {
            const std::vector<Item> game = g_ol.own_cloth.empty() ? gt_game_cloth(g_ol.who) : std::vector<Item>{};
            for (const auto& i : g_ol.own_cloth.empty() ? game : g_ol.own_cloth)
                if (!contains(w, i.h))
                    w.push_back(i);
        }
    }
    const bool preparing = g_ol.st == OlState::Hold;
    auto out = retain_layers(g_ol.who, wd_on_main(std::move(w), g_ol.who), cur,
                             preparing ? &g_ol.items : nullptr);
    return out;
}
// A list read back from what the game says he wears leaves some of a person's
// pieces out (12-08: 27 put on, 23 read back; without them the head was gone). With a look on, the list becomes
// the look's pieces plus the clothes he wears, in the order the look itself asks for them.
bool ol_refill(std::vector<Item>& worn)
{
    if (g_ol.st != OlState::On || g_ol.who != g_who_played || g_ol.items.empty() || worn.empty())
        return false;
    auto w = ol_want(worn);
    if (w.size() == worn.size() && std::all_of(w.begin(), w.end(), [&](const Item& i) { return contains(worn, i.h); }))
        return false;  // (the same pieces: with a look of the other sex the count alone can agree while the clothes differ)
    worn = std::move(w);
    return true;
}
// #6: Freckles and moles switched on the Body page while a look is on him: the look goes on once more, so the
// person's skin marks come off (or back) now and not only at the next put-on. One put-on per press, nothing polled.
bool ol_marks_again(int zones)  // zones: those switched (1 face, 2 upper body, 4 legs)
{
    auto& o = g_ol;
    if (o.st != OlState::On || o.who != g_who_played || o.items.empty() || o.kill)
        return false;
    if (std::none_of(o.items.begin(), o.items.end(), [&](const Item& i) { return (skin_mark(i.h) & zones) != 0; }))
        return false;  // the person has no freckles or moles where the switch changed: nothing to put on again
    logf("whole look: freckles and moles switched (off now: %s%s%s%s) - the look of %s goes on again", g_cc_marks & 1 ? "face " : "", g_cc_marks & 2 ? "upper body " : "",
         g_cc_marks & 4 ? "legs " : "", g_cc_marks ? "" : "none", o.label.c_str());
    o.was_on = true;
    o.st = OlState::Find;
    o.t0 = o.at = g_now;
    o.next = 0;
    o.settle = 0;
    o.last_cap.clear();
    return true;
}
bool ol_same_pieces(const std::vector<Item>& a, const std::vector<Item>& b)
{
    std::vector<uint32_t> x, y;
    for (const auto& i : a)
        if (!ol_clothing(i.h))
            x.push_back(i.h);
    for (const auto& i : b)
        if (!ol_clothing(i.h))
            y.push_back(i.h);
    std::sort(x.begin(), x.end());
    std::sort(y.begin(), y.end());
    return x == y;
}
// His own body-control values with the person's on top, for the body sliders to work from.
const std::vector<std::pair<uint32_t, float>>* ol_shape(const std::vector<std::pair<uint32_t, float>>& own)
{
    if (g_ol.st != OlState::On || g_ol.dofs.empty() || g_ol.who != g_who_played)
        return &own;
    if (g_ol.merged.size() != own.size()) {
        g_ol.merged = own;
        int n = 0;
        for (auto& [id, v] : g_ol.merged) {
            const auto it = std::find_if(g_ol.dofs.begin(), g_ol.dofs.end(), [&](const auto& q) { return q.first == id; });
            if (it != g_ol.dofs.end())
                v = it->second, ++n;
        }
        logf("whole look: %d of his %zu body controls take the person's values", n, own.size());
    }
    return &g_ol.merged;
}
// A hidden copy of ours is deleted for sure, or said to be left. The game deletes a ped only for the script thread it
// was made in and does nothing for any other caller - also not for another thread of the same program, which is all
// the program check (in_owner_script) can tell. Read everyone lost about one copy in five that way: each stayed in the
// world with its model, and the game gave up after some 110 of them (12-11). So the thread's id is compared too, the
// ped is looked for again after the delete, and the handle is kept for the next try while it still stands.
int g_ol_copies_made = 0, g_ol_copies_gone = 0, g_ol_copies_left = 0, g_ol_copies_other = 0;
bool ol_in_copy_script()
{
    const OlState& o = g_ol;
    if (!in_owner_script(o.owner))
        return false;
    if (!o.owner_key || cur_script_key() == o.owner_key)
        return true;
    if (++g_ol_copies_other <= 5 || g_ol_copies_other % 100 == 0)
        logf("whole look: the hidden copy's program runs here in another thread (id %08x, made under %08x) - not deleted from this one (%d times now)", cur_script_key(),
             o.owner_key, g_ol_copies_other);
    return false;
}
// True once the copy is gone or given up on (120 s): nothing of it is held any more.
void hv_stop(const char* why);
bool ol_copy_delete(const char* what)
{
    OlState& o = g_ol;
    if (!o.src.valid() || !o.ours) {
        o.kill = false;
        return true;
    }
    if (!o.kill_at)
        o.kill_at = g_now;
    bool gone = false;
    if (ol_in_copy_script()) {
        gone = delete_ped_checked(o.src);
        if (gone) {
            ++g_ol_copies_gone;
            if (o.kill_tries)
                logf("whole look: the hidden copy is gone at try %d, %.2f s after it was done with (%s)", o.kill_tries + 1, g_now - o.kill_at, what);
        } else if (++o.kill_tries == 2 || o.kill_tries % 200 == 0) {
            logf("whole look: the hidden copy still stands after %d deletes over %.2f s (script id %08x, made under %08x; %s)", o.kill_tries, g_now - o.kill_at,
                 cur_script_key(), o.owner_key, what);
        }
    }
    if (!gone) {
        if (g_now - o.kill_at <= 120)
            return false;
        // its script is gone or the game keeps it: left alone (never touched from another script), and no more copies are made in a row
        ++g_ol_copies_left;
        logf("whole look: the hidden copy could not be deleted in 120 s (%d deletes asked; %s) - it is left where it is", o.kill_tries, what);
        o.src = {};
        hv_stop("stopped, a hidden copy could not be deleted");
    }
    o.ours = o.kill = false;
    o.kill_at = 0;
    o.kill_tries = 0;
    return true;
}
// "Read everyone": each person on the list is read once from a hidden copy (10 m below, deleted right after) and
// kept in a file, so that every later pick needs no copy. Nothing is put on anyone. Same adults-only check.
struct Harvest {
    bool on = false;
    size_t idx = 0;
    int done = 0, refused = 0, known = 0;
    int made0 = 0, gone0 = 0, left0 = 0;  // the hidden-copy counts when it started
    uint64_t cur = 0;
    double t0 = 0, at = 0;
    std::vector<uint64_t> tried;
} g_hv;
bool hv_on() { return g_hv.on; }
void hv_start()
{
    if (g_hv.on)
        return;
    if (g_ol.st != OlState::Off) {
        g_cc_note = "Take his own look back first, then read everyone.";
        return;
    }
    g_hv = Harvest{};
    g_hv.on = true;
    g_hv.t0 = g_now;
    g_hv.made0 = g_ol_copies_made, g_hv.gone0 = g_ol_copies_gone, g_hv.left0 = g_ol_copies_left;
    logf("read everyone: started, %zu people on the list", g_people.size());
}
void hv_stop(const char* why)
{
    if (!g_hv.on)
        return;
    g_hv.on = false;
    logf("read everyone: %s after %.0f s - %d read now, %d known before, %d refused or not readable; hidden copies: %d made, %d deleted, %d left standing", why,
         g_now - g_hv.t0, g_hv.done, g_hv.known, g_hv.refused, g_ol_copies_made - g_hv.made0, g_ol_copies_gone - g_hv.gone0, g_ol_copies_left - g_hv.left0);
    g_cc_note = "Reading people: " + std::string(why) + ".";
}
std::string hv_status()
{
    char b[96];
    snprintf(b, sizeof b, "%zu of %zu", std::min(g_hv.idx, g_people.size()), g_people.size());
    return b;
}
void hv_tick()
{
    Harvest& h = g_hv;
    OlState& o = g_ol;
    if (!h.on || o.st != OlState::Off || (o.src.valid() && o.ours))
        return;  // busy, or the last hidden copy is not deleted yet
    if (h.cur) {  // the one just read
        if (o.read_result > 0)
            ++h.done;
        else
            ++h.refused;
        model_unneeded(h.cur);  // their model may leave memory again
        h.cur = 0;
        o.read_only = false;
        o.read_result = 0;
        h.at = g_now;
    }
    if (g_now - h.at < 0.1)
        return;
    while (h.idx < g_people.size()) {
        const uint64_t m = vise::game::model_hash64(g_people[h.idx].first.c_str());
        const std::string label = g_people[h.idx].second;
        ++h.idx;
        if (!m || model_child(m) || model_id_of(m) == INVALID_MODEL_ID || std::find(h.tried.begin(), h.tried.end(), m) != h.tried.end())
            continue;
        if (PersonRead pr; person_known(m) && person_load(m, pr) && pr.sure) {  // a record without body controls is read again
            ++h.known;
            continue;
        }
        h.tried.push_back(m);
        h.cur = m;
        o.model = m;
        o.label = label;
        o.read_only = true;
        o.read_result = 0;
        o.cached = false;
        o.was_on = false;
        o.st = OlState::Find;
        o.t0 = o.at = g_now;
        o.next = 0;
        o.tries = 0;
        o.settle = 0;
        o.last_cap.clear();
        if (h.idx % 10 == 0)
            logf("read everyone: %zu of %zu (%d read, %d refused or not readable)", h.idx, g_people.size(), h.done, h.refused);
        return;
    }
    hv_stop("finished");
}
std::vector<Item> reset_outfit(uint32_t who, const std::vector<Item>& body, const std::vector<Item>& worn);
void ol_tick()
{
    const auto owner=[] {
        return OlState::Owner{player_ptr(),g_load_over_gen,g_ol.who,g_wd_gen,g_subj.on,g_subj.on ? g_subj.since : 0.0};
    };
    const uint32_t who = g_who_played;
    if (!who)
        return;
    // lookfilter: a look read in the first seconds (before the places of the game's pieces were known) is gone through once more
    if (static bool pruned = false; !pruned && look_places_known()) {
        pruned = true;
        if (g_ol.model && !g_ol.items.empty()) {
            const size_t n0 = g_ol.items.size();
            auto kept = ol_pieces(g_ol.items, g_ol.model);
            if (kept.size() != n0 && kept.size() >= 3) {
                g_ol.items = std::move(kept);
                logf("whole look: %zu of the look's pieces are off its list now that the places are known (they go with the look's next put-on)", n0 - g_ol.items.size());
            }
        }
    }
    if (!g_ol.loaded || g_ol.who != who) {
        // a hidden copy of ours is still there: deleted first, from inside its own script
        if (!ol_copy_delete("the played character changed"))
            return;
        ol_load(who);
    }
    OlState& o = g_ol;
    if (o.kill)  // the hidden copy is done with
        ol_copy_delete("done with");
    hv_tick();
    if (!who_fresh())
        return;  // the game plays the other character already (plugin.cpp: who_fresh): his look is not this body's
    if (g_ol_back_real && !g_subj.on) {  // his own look was chosen in the editor: now off the played character himself
        g_ol_back_real = false;
        ol_base_load();
        if (who == OL_JASON && o.st == OlState::Off && (!g_ol_real_own.empty() || !g_ol_base_own.empty())) {
            if (!g_ol_real_own.empty())
                o.own = g_ol_real_own;
            if (g_ol_real_cloth_model) {  // the clothes of a look of the other sex come off him with it, his own go back on
                o.cloth_model = g_ol_real_cloth_model, o.own_cloth = g_ol_real_own_cloth;
                g_ol_real_cloth_model = 0, g_ol_real_own_cloth.clear();
            }
            o.st = OlState::Back, o.t0 = o.at = g_now, o.tries = 0;
            g_ol_backing_real = true;
            // (the way back can wait and is asked again each pass:
            // this line came 30 times a second, 1000+ lines. Said once, then every 30 s with the count.)
            static double said = -1e9;
            static int again = 0;
            if (g_now - said > 30.0) {
                if (again)
                    logf("whole look: the editor closed with his own look - it goes back on the played character himself (asked %d more times meanwhile)", again);
                else
                    logf("whole look: the editor closed with his own look - it goes back on the played character himself");
                said = g_now, again = 0;
            } else
                ++again;
        }
    }
    if ((who != OL_JASON && !o.read_only) || o.st == OlState::Off)
        return;
    // the person's model stays asked for while their look is wanted or worn: their pieces stay usable
    if (o.model && o.st >= OlState::Settle && g_now - o.keep > 2.0) {
        request_model(o.model);
        o.keep = g_now;
    }
    const auto me = player_ped();
    if (!me.valid() || !exists(me))
        return;
    {  // the body watched changed (the editor's copy came or went): what it shows is learnt anew, no retry is counted
        // (each switch used to count as "his pieces changed", and after four he was left as he was)
        static uintptr_t watched = 0;
        static bool watched_hers = false;
        const uintptr_t body = player_ptr();
        if (body != watched) {
            watched = body;
            if (o.st == OlState::On)
                o.settled.clear(), o.tries = 0;  // a kick (g_ol_kick, g_ol_kick_real) still forces it on, below
        }
        // To or from a stand-in that is the body of the look's own person (g_subj.cross): on her own body the look shows
        // other pieces than on his. Which of them show is learnt anew from the body watched now - none of them counts as
        // "gone from him", and the look is not put on again just for that.
        if (const bool hers = g_subj.on && g_subj.cross; hers != watched_hers) {
            watched_hers = hers;
            o.shown_model = 0, o.drop_seen.clear();
        }
    }
    switch (o.st) {
    case OlState::Find: {
        // A preview closing or a dress retry must keep the captured person.
        if ((o.exact || o.replaying()) && !o.read_only) {
            request_model(o.model);
            if (o.items.empty() || ((!coll_valid(o.hold) || !request_loaded(o.hold_id)) && !ol_hold_make())) {
                ol_fail("the captured look is unavailable. Please try again");
                return;
            }
            o.st = OlState::Hold;
            o.at = g_now;
            return;
        }
        auto found = peds_of_model(o.model, me);
        if (!found.empty()) {
            o.src = found.front().second;
            o.ours = false;
            o.kill = false;
            logf("whole look: found them in the world after %.2f s", g_now - o.t0);
            o.at = g_now - 10;
            o.st = OlState::Settle;
            return;
        }
        if (g_now < o.next)
            return;
        o.next = g_now + 0.05;
        request_model(o.model);
        if (!model_loaded(o.model)) {
            if (g_now - o.t0 > 25)
                ol_fail("that person's model did not load in 25 s");
            return;
        }
        if (!g_spawn_ok) {
            ol_fail("this game build is not the one the hidden copy was made for");
            return;
        }
        logf("whole look: their model loaded after %.2f s", g_now - o.t0);
        o.st = OlState::Spawn;
        o.at = g_now;
        return;
    }
    case OlState::Spawn: {
        auto pos = coords_of(me);
        if (pos.x == 0 && pos.y == 0 && pos.z == 0)
            return;
        pos.z -= 10.f;
        // made from a script that runs often (the copy can only be touched from it); any script after a second
        if (!prog_frequent() && g_now - o.at < 2.0)
            return;
        // only some of the game's scripts can make a ped: tried every tick until one of those is running
        if (!spawn_ped(o.model, pos, 0.f, o.task).empty()) {
            if (g_now - o.at > 30)
                ol_fail("a hidden copy of that person could not be made");
            return;
        }
        o.st = OlState::WaitSpawn;
        return;
    }
    case OlState::WaitSpawn: {
        vise::NativeHandle h{};
        const int r = spawn_poll(o.task, h, 20.0);
        if (r == 0)
            return;
        if (r < 0 || !exists(h)) {
            if (++o.tries >= 3)
                ol_fail("the hidden copy did not appear");
            else
                o.st = OlState::Spawn, o.at = g_now;
            return;
        }
        o.src = h;
        o.ours = true;
        o.kill = false;
        o.kill_at = 0, o.kill_tries = 0;
        ++g_ol_copies_made;
        logf("whole look: the hidden copy is there after %.2f s (its script runs %.1f times a second, the busiest that can %.1f)", g_now - o.t0, g_prog_cur, g_prog_best);
        o.owner = o.task.prog;
        o.owner_key = o.task.key;
        o.at = g_now;
        o.st = OlState::Hide;
        return;
    }
    case OlState::Hide: {
        if (!in_owner_script(o.owner)) {
            if (g_now - o.at > 30) {  // left alone: it is never touched from another script
                o.src = {};
                o.ours = false;
                ol_fail("the hidden copy's script stopped running");
            }
            return;
        }
        if (!exists(o.src)) {
            o.src = {};
            o.ours = false;
            ol_fail("the hidden copy is gone");
            return;
        }
        hide_ped(o.src);
        o.at = g_now;
        o.st = OlState::Settle;
        return;
    }
    case OlState::Settle: {
        if (o.ours && !in_owner_script(o.owner))
            return;  // a ped of ours is only touched from inside its own script
        if (g_now < o.next)
            return;
        o.next = g_now + 0.1;
        if (!exists(o.src)) {
            o.src = {};
            o.ours = false;
            ol_fail("that person is gone");
            return;
        }
        if (g_now - o.at < 0.15)
            return;
        const auto outfit = capture(o.src);
        if (!outfit.empty() && outfit == o.last_cap)
            ++o.settle;
        else
            o.settle = 0, o.settle_at = g_now;
        o.last_cap = outfit;
        // settled: what they show has not changed for 0.3 s (the copy's script may only run twice a second)
        if ((o.settle < 1 || g_now - o.settle_at < 0.3) && g_now - o.at < 20)
            return;
        // their body controls can arrive a moment after their pieces: wait for them, 3 s at most
        if (g_now - o.at < 3.0 && read_body(ped_ptr_of(o.src, o.model)).empty())
            return;
        uint32_t ca = coll_new();
        std::vector<Item> all;
        if (coll_valid(ca) && coll_capture_appearance(ca, o.src))
            all = coll_items(ca);
        for (const auto& i : outfit)
            if (!contains(all, i.h)) {
                all.push_back(i);
                if (coll_valid(ca))
                    coll_insert(ca, i.h, i.v);
            }
        const uintptr_t mp = ped_ptr_of(o.src, o.model);
        std::string why;
        const bool adult = src_adult(all, mp, o.model, why);  // on what was just read; anything unreadable is a no
        std::vector<std::pair<uint32_t, float>> dofs;
        if (adult)
            dofs = read_body(mp);
        // The collection read from the person themself is the one kept requested: their pieces stay in memory
        // after a hidden copy is deleted (a collection filled by hand afterwards was refused 5 pieces).
        const uint32_t kit = equipped_outfit(o.src);
        if (adult)  // kept in a file: the next pick of this person needs no hidden copy
            person_save({o.model, src_stature(mp), frame_of(mp), all, dofs, !o.read_only, kit});
        if (adult)
            logf("read: %s (model %016llx) has %zu body controls %.2f s after the copy stood", o.label.c_str(), (unsigned long long)o.model, dofs.size(), g_now - o.at);
        if (o.read_only) {
            ol_drop(ca);
            if (o.ours)
                o.kill = true;
            else
                o.src = {};
            if (!adult) {
                logf("read everyone: %s (model %016llx) is refused - %s", o.label.c_str(), (unsigned long long)o.model, why.c_str());
                not_offered_add(o.model);
            }
            o.read_result = adult ? 1 : -1;
            o.st = OlState::Off;
            return;
        }
        if (adult && coll_valid(ca)) {
            ol_drop(o.hold);
            o.hold = ca;
            ca = 0xFFFFFFFF;
            if (!internal_request(o.hold)) {
                ol_drop(o.hold);
                ol_fail("the captured outfit request was refused");
                return;
            }
            o.hold_id = coll_request_id(o.hold);
        }
        ol_drop(ca);
        // a hidden copy stays until the look is on (the game refused pieces of a person no longer there);
        // someone in the world is not ours and is let go of here
        if (!o.ours)
            o.src = {};
        if (!adult) {
            logf("whole look: model %016llx is refused - %s", (unsigned long long)o.model, why.c_str());
            logf("whole look: what was read from them (%zu items): %s", all.size(), dump(all).c_str());
            g_people_refused.insert(o.model);
            ol_fail("refused: adults only");
            return;
        }
        const std::vector<Item> pieces = ol_pieces(all, o.model);
        if (pieces.size() < 3) {
            ol_fail("that person's look could not be read");
            return;
        }
        logf("whole look: read %zu items from %s after %.2f s, %zu of them go onto him, %zu body controls", all.size(), o.label.c_str(), g_now - o.t0, pieces.size(), dofs.size());
        o.items = pieces;
        o.kit = kit;
        o.pin_clothes(all);
        o.dofs = dofs;
        o.merged.clear();
        o.st = OlState::Hold;
        o.at = g_now;
        return;
    }
    case OlState::Hold: {
        if (!coll_valid(o.hold)) {
            ol_fail("no free outfit");
            return;
        }
        if (!request_loaded(o.hold_id)) {
            if (o.cached && g_now - o.at > 6)
                ol_fail("the recorded pieces did not load in 6 s");
            else if (g_now - o.at > 30)
                ol_fail("that person's pieces did not load in 30 s");
            return;
        }
        const auto cur = capture(me);
        bool child = false;
        for (const auto& i : cur)
            child = child || std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), i.h);
        if (cur.empty() || child) {
            ol_fail("what he wears could not be read");
            return;
        }
        // (Nothing of his own is read off a stand-in that is the body of the look's own person, g_subj.cross: what she
        // wears is hers.)
        const bool hers = g_subj.on && g_subj.cross;
        const auto seen = story_body::inspect(cur);
        // GUESS (0.42.3, #137): a save made in the look comes back with some of it only: no head, torso or legs, but the look's
        // teeth, which are Lucia's too. That is no body of hers: the look goes on over it. (A third person's head on him is a
        // body in the middle of a change: refused as before.) His own pieces are learned below from a whole body of his only,
        // and the list that goes on is checked as before.
        const auto left_of = [&](const std::vector<Item>& look) {
            const uint32_t h = seen.h.h;
            return (!h || h == (o.who == OL_JASON ? 0x1ffa54dcu : 0x144e6ee3u) || h == story_body::inspect(look).h.h) &&
                   story_body::brought_by(o.who, cur, look);
        };
        const bool of_look = g_cfg.look_after_load && (left_of(o.items) || (o.prev_model && left_of(o.prev_items)));
        if (!hers && seen.mixed(o.who) && !of_look && !story_body::other_person(o.who, cur)) {
            const auto matches = [&](const auto& source) {
                if (story_body::selected(seen,cur,source,g_cfg.body_meshes,o.who)) return true;
                // Older builds sometimes put Jason's own pair under a selected
                // head. Allow replacing this exact combination only. Keep the
                // normal source and variant checks on both incoming collections.
                const auto donor = story_body::inspect(source);
                return g_cfg.body_meshes && o.who == OL_JASON && donor.h.h &&
                       in(zt::HEADS,donor.h.h) && donor.u.h && donor.l.h &&
                       !story_body::foreign_anatomy(o.who,cur) &&
                       story_body::selected(seen,cur,source,false,o.who);
            };
            const auto same_player = [&] {
                return !g_subj.on && o.played.actor && o.played.actor == real_player_ptr() &&
                       o.played.load == g_load_over_gen && matches(o.played.source);
            };
            if (!o.was_on || o.own.empty() ||
                !(o.prev_model ? matches(o.prev_items) : matches(o.items) || same_player())) {
                ol_fail("The current outfit doesn't match the active character. Wait for the outfit to finish loading.");
                return;
            }
        }
        if ((!o.was_on || o.own.empty()) && !hers) {
            auto native = [&](const std::vector<Item>& worn) {
                std::vector<Item> parts;
                for (const auto& i : body_preset::before_look(o.who,worn))
                    if (!ol_clothing(i.h)) parts.push_back(i);
                if (!story_body::own(o.who,story_body::inspect(parts))) parts.clear();
                return parts;
            };
            // Never learn an NPC as the return body. Prefer the played
            // character over the editor's stock stand-in.
            const auto real = real_player_ped();
            o.own = g_subj.on && real.valid() && exists(real) ? native(capture(real)) : std::vector<Item>{};
            if (o.own.empty()) o.own = native(cur);
            if (o.own.empty()) o.own = g_ol_base_own;
        }
        if (!hers) {  // his own clothes as he wears them now, for the way back from a look of the other sex - unless what he
                      // wears is such a look's (then the ones kept before stand)
            const std::vector<Item>* was = o.cloth_model ? &person_cloth(o.cloth_model) : nullptr;
            std::vector<Item> mine;
            bool theirs_on = false;
            for (const auto& i : cur)
                if (ol_clothing(i.h)) {
                    if (was && contains(*was, i.h))
                        theirs_on = true;
                    else
                        mine.push_back(i);
                }
            if (!theirs_on)
                o.own_cloth = std::move(mine);
        }
        if (!g_cfg.body_meshes && (hers || ol_cross())) {
            ol_fail("This look needs the donor body. Enable body_meshes first.");
            return;
        }
        const auto want = ol_want(cur);
        if (want.empty()) {
            if (g_now - o.at > 8)
                ol_fail("the selected body could not be combined with the current clothes");
            return;
        }
        o.coll = coll_new();
        int refused = 0;
        std::string ref;
        if (!coll_valid(o.coll)) {
            ol_fail("no free outfit");
            return;
        }
        std::vector<uint32_t> bad_h;
        insert_items(o.coll, want, &refused, &ref, &bad_h);
        for (uint32_t h : bad_h)
            wd_extra_refused(h);  // a person's own piece of his wardrobe set (laid over the look in ol_want): left out, the look goes on
        if (refused > 0) {
            ol_drop(o.coll);
            if (g_now - o.at > (o.cached ? 1.5 : 8.0)) {
                logf("whole look: the game refused %d pieces (%s)", refused, ref.c_str());
                ol_fail("the game refused some of that person's pieces");
            }
            return;
        }
        if (!internal_request(o.coll)) {
            ol_fail("the game refused the outfit request");
            return;
        }
        o.id = coll_request_id(o.coll);
        o.delivery.begin(owner(),story_body::LookProof::from(want));
        o.check_selected = !hers && story_body::selected(story_body::inspect(want), want, o.items,
                                                         g_cfg.body_meshes, o.who);
        if (!hers && !o.check_selected && (!g_cfg.body_meshes || full_pending(o.who) ||
            (g_cfg.body_meshes && story_body::inspect(o.items).u.h &&
             story_body::selected(story_body::inspect(want),want,o.items,false,o.who)))) {
            ol_fail("the composed outfit lost the selected body");
            return;
        }
        o.st = OlState::Apply;
        o.at = g_now;
        return;
    }
    case OlState::Apply:
    case OlState::Back: {
        if (o.st == OlState::Back && g_now - o.t0 > 30) {
            ol_back_failed();
            return;
        }
        // A load or a stand-in handoff invalidates a prepared collection.
        if ((coll_valid(o.coll) || o.delivery.awaiting()) && o.delivery.key()!=owner()) {
            const bool loaded=o.delivery.key().load!=g_load_over_gen;
            ol_drop(o.coll);
            o.delivery.reset();
            if (loaded && o.st==OlState::Back) { ol_back_failed(); return; }
            if (o.st == OlState::Apply) {
                if (loaded)
                    ol_fail("the game loaded during the look change");
                else
                    o.st = OlState::Hold; // rebuild on the new copy or on the player at close
            }
            return;
        }
        if (o.st == OlState::Back && !o.delivery.awaiting() && !coll_valid(o.coll)) {
            const auto cur = capture(me);
            if (cur.empty())
                return;
            auto want = reset_outfit(OL_JASON, o.own, cur);
            if (want.empty()) want = reset_body(OL_JASON, cur, orig_due_for(OL_JASON));
            if (want.empty()) return;
            o.reset_clothes = want;
            o.coll = coll_new();
            if (!coll_valid(o.coll))
                return;
            int refused = 0;
            insert_items(o.coll, want, &refused, nullptr);
            if (want.empty() || refused || !internal_request(o.coll)) {
                ol_drop(o.coll);
                logf("whole look: Jason's own outfit refused, no partial body applied");
                ol_back_failed();
                return;
            }
            o.delivery.begin(owner(),story_body::LookProof::from(want));
            o.id = coll_request_id(o.coll);
            o.at = g_now;
            return;
        }
        bool ok = false;
        if (o.delivery.awaiting() && o.st==OlState::Apply) {
            const auto worn = capture(me);
            const char* missing=o.delivery.expected().mismatch(worn);
            ok = !missing && story_body::selected(story_body::inspect(worn),worn,o.items,g_cfg.body_meshes,o.who);
            ok=o.delivery.observe(owner(),modmee::readback(ok,g_now-o.at>=3.0));
            if (o.delivery.awaiting()) return;
            if (!ok) {
                if (missing) logf("whole look: readback disagrees with requested %s",missing);
                // One bounded resubmission of a new choice. A replay already
                // has a retry budget and must remain interruptible by F5.
                if (!o.replaying() && !o.resubmitted) {
                    o.resubmitted = true;
                    o.st = OlState::Hold;
                    o.at = g_now;
                    return;
                }
                ol_fail("could not confirm the selected body on this character");
                return;
            }
        } else if (o.delivery.awaiting()) {
            // Native acceptance only starts the dress. Keep the selection
            // recoverable until the same actor actually has the native body.
            const auto worn=capture(me);
            ok=story_body::own(OL_JASON,story_body::inspect(worn)) && !o.delivery.expected().mismatch(worn);
            ok=o.delivery.observe(owner(),modmee::readback(ok,g_now-o.at>=3.0));
            if (o.delivery.awaiting()) return;
        } else {
            if (!request_loaded(o.id)) {
                if (g_now - o.at > 30) ol_fail("the look did not load in 30 s");
                return;
            }
            if (o.st == OlState::Back && !gt_same_clothes(o.reset_clothes, capture(me))) {
                ol_drop(o.coll);  // rebuild with the outfit the game just supplied
                return;
            }
            // The generic safety gate also accepts a valid native body.
            // That is not a successful request for a specific donor.
            if (o.st == OlState::Apply && o.check_selected) {
                bool complete=false;
                const auto actual = coll_items(o.coll,&complete);
                const char* missing=o.delivery.expected().mismatch(actual);
                if (!complete || missing || !story_body::selected(story_body::inspect(actual), actual, o.items, g_cfg.body_meshes, o.who)) {
                    if (missing) logf("whole look: collection disagrees with requested %s",missing);
                    ol_fail("the loaded outfit does not contain the selected body");
                    return;
                }
            }
            ok = story_collection_ok(me, o.coll) && stream_apply(me,o.coll,o.id);
            if (ok && !g_subj.on) {
                g_ol_put_at = g_now;
                if (o.st == OlState::Apply) finish_outfit(o.who);
            }
            ol_drop(o.coll);
            if (ok && (o.st==OlState::Back || o.check_selected)) {
                ok=o.delivery.accept(owner(),true);
                if (ok) {
                    o.at=g_now;
                    return;
                }
            }
        }
        if (o.st == OlState::Back) {
            logf("whole look: his own look back=%d after %.2f s%s", ok, g_now - o.at, g_subj.on ? " (on the editor's copy)" : "");
            if (ok) {
                if (g_subj.on && g_ol_real_model)  // the played one still wears the look: his own pieces are kept for the close
                    g_ol_real_own = o.own, g_ol_real_cloth_model = o.cloth_model, g_ol_real_own_cloth = o.own_cloth;
                else if (!g_subj.on)
                    g_ol_real_model = 0, g_ol_real_own.clear(), g_ol_real_cloth_model = 0, g_ol_real_own_cloth.clear();
                g_ol_backing_real = false;
                ol_drop(o.hold);
                ol_reset(o.who);
                // The player still wears the selection until close. Keep
                // its file for recovery if the second request fails.
                if (!g_subj.on) {
                    ol_forget_actions();
                    if (!ol_save()) {
                        g_cc_note="His own look is back, but the previous save could not be cleared.";
                        logf("whole look: %s",g_cc_note.c_str());
                        return;
                    }
                }
                g_cc_note = g_subj.on ? "Original look previewed." : "His own look is back.";
            } else {
                ol_back_failed();
            }
            return;
        }
        logf("whole look: the look of %s on=%d after %.2f s (%.2f s since asked)", o.label.c_str(), ok, g_now - o.at, g_now - o.t0);
        if (o.src.valid() && o.ours)
            o.kill = true;
        if (!ok) {
            ol_fail("the game did not put the look on");
            return;
        }
        ol_word_drop(o.word_old);
        if (!o.cached && !o.replaying())
            ol_word_drop(o.word);
        if (!o.replaying()) {
            o.shown_model = o.kept_model = 0;
            o.stays.clear();
            o.flaky.clear();
            o.drops.clear();
            o.drop_seen.clear();
            o.turn.reset();
        }
        ol_prev_drop();  // it is on: no earlier look to fall back to
        o.st = OlState::On;
        o.was_on = false;
        o.settled.clear();
        o.fresh = true;
        o.next = g_now + 2.0;
        // The F5 actor is disposable. Close sends the pinned source to the
        // player and only the player's verified result belongs on disk.
        g_cc_note = "Requested the look of " + o.label + ".";
        if (!g_subj.on && o.check_selected) {
            o.played = {real_player_ptr(),g_load_over_gen,o.items};
            if (!ol_save()) {
                g_cc_note="Look applied, but saving failed. The previous file is unchanged.";
                logf("whole look: %s",g_cc_note.c_str());
            }
        }
        if (!g_subj.on) {
            g_ol_real_model = o.model, g_ol_real_own = o.own, g_ol_real_cloth_model = 0, g_ol_real_own_cloth.clear();
        }
        return;
    }
    case OlState::On: {
        // The game puts his own head back with other clothes or after a cut: the look is put on again, with the
        // clothes he wears then. Only a change from what he showed after the last time counts.
        if (g_ol_kick) {
            g_ol_kick = false;
            if (g_subj.on)
                o.settled = {Item{1u, 1u}}, o.tries = 0, o.next = 0;
        }
        const bool check_close = g_ol_kick_real && !g_subj.on && !g_ol_kick_force;
        if (g_ol_kick_real && !g_subj.on) {
            g_ol_kick_real = false;
            o.settled = {Item{1u, 1u}}, o.tries = 0, o.next = 0;
            logf("whole look: the editor closed - the look of %s is put on the played character himself", o.label.c_str());
        }
        if (g_ol_kick_force && !g_subj.on && !o.kill) {  // picked again: put on anew
            g_ol_kick_force = false;
            logf("whole look: %s was picked in the editor - put on him anew", o.label.c_str());
            o.tries = 0, o.was_on = true, o.st = OlState::Find, o.t0 = o.at = g_now, o.next = 0, o.settle = 0;
            o.last_cap.clear();
            o.read_only = o.cached = false;
            return;
        }
        if (g_now < o.next)
            return;
        o.next = g_now + 0.75;  // looked at often: his own look back (bed, a shop) is put right within a second or two
        {  // a loading screen or a black screen (sleep, a cut, a save loaded) is over: the tries count afresh
            static uint32_t load_seen = 0;
            if (load_seen != g_load_over_gen) {
                load_seen = g_load_over_gen, o.tries = 0, o.said_wait = false, o.stays.clear(), o.flaky.clear(), o.drops.clear(), o.drop_seen.clear();
                o.turn.reset(), o.redress_said = 0;
                o.kept.clear(), o.again_own.clear(), o.again_clash = 0, o.clash_own.clear();
                if (o.shown_model == o.model && o.shown_best.size() > o.shown.size())
                    o.shown = o.shown_best;  // after sleep or a cut all of the look is looked for again
            }
        }
        const auto cur = capture(me);
        if (cur.empty())
            return;
        // What he should wear with the look (his wardrobe set laid over it), and his own pieces that the look takes off
        // him (his head, his face ...) that are on him again: one of those back is the look gone - the game put his own
        // back (sleep, a shop, a cut, a new start of the game). Pieces his body shares with the look's never count.
        const auto want0 = ol_want(cur);
        auto own_on = [&](uint32_t h) { return !ol_clothing(h) && contains(cur, h) && !contains(want0, h) && !contains(o.items, h); };
        if (!o.stays.empty() && g_now - o.stays_at > 20.0)
            o.stays.clear();
        if (o.kept_model != o.model)  // another person's look: learnt anew
            o.kept.clear(), o.again_own.clear(), o.again_clash = 0, o.clash_own.clear(), o.kept_model = o.model;
        auto kept = [&](uint32_t h) { return std::find(o.kept.begin(), o.kept.end(), h) != o.kept.end(); };
        size_t back = 0;
        for (const auto& i : o.own)
            back += own_on(i.h) && !kept(i.h) && std::find(o.stays.begin(), o.stays.end(), i.h) == o.stays.end();
        // A complete stock body or another NPC can arrive before the
        // first readback. Never learn that body as the selected donor.
        // A reset on the same-character editor copy is not a tolerated
        // accessory. Never turn a preview observation into a player receipt.
        const bool mirror = g_subj.on && mf_editor_open() && !g_subj.cross && g_subj.who == o.who &&
                            g_subj.real_who == o.who && g_cc_who == o.who && g_who_played == o.who;
        if ((!g_subj.on || mirror) && !g_bs_on && o.who == OL_JASON && o.model) {
            const auto seen = story_body::inspect(cur);
            if (story_body::selected(seen, cur, o.items, g_cfg.body_meshes, o.who)) {
                if (!mirror && (o.played.actor != real_player_ptr() || o.played.load != g_load_over_gen ||
                                o.played.source != o.items))
                    o.played = {real_player_ptr(),g_load_over_gen,o.items};
            } else if (story_body::own(o.who, seen) ||
                       (mirror && g_cfg.body_meshes && !story_body::foreign_anatomy(o.who,cur) &&
                        story_body::selected(seen,cur,o.items,false,o.who)) ||
                       (!mirror && o.exact && seen.h.h && seen.u.h && seen.l.h && !story_body::foreign_anatomy(o.who, cur))) {
                const auto target = story_body::inspect(want0);
                if (target.h.h && target.h.h != 0x1ffa54dc &&
                    story_body::selected(target, want0, o.items, g_cfg.body_meshes, o.who)) {
                    if (ol_recovery_wait(mirror)) return;
                    o.fresh = false;
                    if (!back) back = 1;
                }
            }
        }
        auto flaky = [&](uint32_t h) { return std::find(o.flaky.begin(), o.flaky.end(), h) != o.flaky.end(); };
        // a piece of the look (none of his own body has it too)
        auto look_piece = [&](uint32_t h) { return !ol_clothing(h) && contains(o.items, h) && !contains(o.own, h); };
        // the look's pieces he shows now (not all of a person's pieces can be read back off him)
        auto learn = [&]() {
            if (o.shown_model != o.model)
                o.shown_best.clear();
            o.shown.clear(), o.shown_model = o.model, o.drop_seen.clear();
            for (const auto& i : cur)
                if (look_piece(i.h) && !flaky(i.h))
                    o.shown.push_back(i.h);
            if (!back && o.shown.size() > o.shown_best.size())
                o.shown_best = o.shown;
        };
        // the same pieces, but for his clothes, the flaky ones, his wardrobe set's (the keeper's: wear_ui.inc) and
        // those of his own the game puts on him whatever he wears (kept: one coming back later than the look's fresh
        // picture, after a re-dress by the game, was "his pieces changed" - the whole look on again each time).
        // Also every piece in a kind the set picks or takes off: what the game shows for a picked piece is not always
        // that piece (12-10, a woman's look on him in the editor: nails "90s Neutral" showed as four other pieces and
        // took the look's own nails off - "his pieces changed", and the whole look went on again with every pick: the
        // person's body controls written anew, tattoos and face colour gone for a moment).
        auto set_biz = [&](uint32_t h) { return wd_main_set_piece(h, o.who) || wd_main_set_kind(h, o.who); };
        // GUESS LMB-H: the pieces on him that are not the look's (his clothes, his own pieces) - a change of them is a re-dress
        auto others_of = [&](const std::vector<Item>& row) {
            std::vector<uint32_t> v;
            for (const auto& i : row)
                if (!look_piece(i.h))
                    v.push_back(i.h);
            return v;
        };
        auto same = [&](const std::vector<Item>& a, const std::vector<Item>& b) {
            std::vector<uint32_t> x, y;
            for (const auto& i : a)
                if (!ol_clothing(i.h) && !flaky(i.h) && !set_biz(i.h) && !kept(i.h))
                    x.push_back(i.h);
            for (const auto& i : b)
                if (!ol_clothing(i.h) && !flaky(i.h) && !set_biz(i.h) && !kept(i.h))
                    y.push_back(i.h);
            std::sort(x.begin(), x.end());
            std::sort(y.begin(), y.end());
            return x == y;
        };
        if (o.fresh) {  // the look just went on: what he shows now is the look as the game keeps it
            o.fresh = false;
            if (!g_subj.on) {
                const auto body = story_body::inspect(cur);
                logf("whole look: %s readback selected=%d head=%08x upper=%08x lower=%08x pieces=%zu",
                     o.label.c_str(), story_body::selected(body, cur, o.items, g_cfg.body_meshes, o.who),
                     body.h.h, body.u.h, body.l.h, cur.size());
            }
            o.settled = cur;
            // his own pieces the game keeps on him even right after the put-on (or puts back at once, as in bed) are
            // not fought over: they count again after the next load, or 20 s on
            o.stays.clear(), o.stays_at = g_now;
            for (const auto& i : o.own)
                if (own_on(i.h) && !kept(i.h))
                    o.stays.push_back(i.h);
            std::string which;  // (for the log: the first few)
            for (size_t i = 0; i < o.stays.size() && i < 6; ++i) {
                char b[16];
                snprintf(b, sizeof b, " %08x", o.stays[i]);
                which += b;
            }
            // A piece of his own that is on him right after the look went on again for it alone, with all of the look
            // there too, is one the game puts on him whatever he is dressed in (12-10, Jason's 32270447 under the look
            // of Zeek: "his own pieces are back on him" every 22 s, 289 times in one afternoon - each time the whole
            // look, the person's body controls and his wardrobe set put on anew, for nothing: the piece was on again
            // two seconds later). Not counted until the next load; a few at most - many of his own at once is the game
            // putting his own look back (bed), and that is tried again as before.
            // Only where the look has no piece of its own: not every piece of a look reads back off him, so "all of the
            // look there" does not see a head or hair of the look that did not go on - one of his own in such a place
            // is the look not on in full there, and is tried again as before (second review, finding 4). Three times
            // in a row with the same pieces back is the game's doing all the same: kept then, and said so.
            // A piece of the look whose place is not known (people's pieces the game has not in memory now) and that is
            // not on him counts as one that may sit there; and the three times are counted over put-ons made for other
            // reasons in between - only other pieces back, or none, start the count anew (third review, finding 4).
            bool again = false;
            if (!o.stays.empty() && o.stays.size() <= 3 && o.stays == o.again_own && !o.shown.empty() && o.shown_model == o.model) {
                bool all = true;  // the look's own pieces he showed before are all on him
                for (uint32_t h : o.shown)
                    all = all && (flaky(h) || !contains(want0, h) || contains(cur, h));
                if (all) {
                    int clash = 0;
                    std::string where;  // (for the log)
                    for (uint32_t h : o.stays) {
                        const auto pl = wd_places(h);
                        bool taken = false;
                        for (const auto& x : o.items) {
                            if (taken || x.h == h || !look_piece(x.h))
                                continue;
                            const auto xp = wd_places(x.h);
                            taken = xp.empty() ? !contains(cur, x.h) : wd_share_place(xp, pl);
                        }
                        clash += pl.empty() || taken;
                        char b[72];
                        snprintf(b, sizeof b, " %08x in place %08x%s", h, wd_slot(h), pl.empty() ? " (not known)" : taken ? " (the look has a piece of its own there)" : "");
                        where += b;
                    }
                    again = clash > 0;
                    if (clash && o.stays != o.clash_own)
                        o.again_clash = 0, o.clash_own = o.stays;  // other pieces than the last count's
                    if (clash && ++o.again_clash < 3)
                        logf("whole look: %zu of his own pieces are on him again right after the look went on again for them alone -%s: the look is tried again (%d of 3)",
                             o.stays.size(), where.c_str(), o.again_clash);
                    else {
                        o.kept.insert(o.kept.end(), o.stays.begin(), o.stays.end());
                        logf("whole look: %zu of his own pieces are on him again right after the look went on again for them alone, with all of the look there - the game puts them on him itself: not counted until the next load:%s%s",
                             o.stays.size(), where.c_str(), clash ? " - three times in a row" : "");
                        o.stays.clear();
                        again = false, o.again_clash = 0, o.clash_own.clear();  // settled: the next count is a new one
                    }
                }
            }
            if (!again && o.stays != o.clash_own)  // none of them back, or other pieces: the count starts anew
                o.again_clash = 0, o.clash_own.clear();
            o.again_own.clear();
            if (!o.stays.empty())
                logf("whole look: %zu of his own pieces are still on him right after the look went on - left to the game for 20 s or until the next load:%s", o.stays.size(), which.c_str());
            o.turn.step(others_of(cur));  // GUESS LMB-H: what the look's own put-on left on him is the next pass's picture, not a re-dress
            learn();
            return;
        }
        if (o.shown_model != o.model && !back) {  // the look was on since an earlier start: learnt now, if it shows
            learn();
            if (!o.shown.empty() && o.settled.empty()) {
                o.settled = cur;
                return;
            }
        }
        // A piece of the look that came on by itself is one the game shows and drops on its own (12-09: two of Cal's
        // pieces came and went every few seconds, and the look was put on again each time): not counted from now on.
        // Only against a real picture of him (a kick leaves a placeholder; a switch of body leaves none), and a few at
        // a time: many pieces of the look at once is the look itself going on (12-09: 21 marked at an editor close).
        const bool real_settled = o.settled.size() > 1 || (o.settled.size() == 1 && o.settled[0].h != 1u);
        // GUESS LMB-H (0.41.2, look_redress=1; core/redress.hpp): a pass where the pieces on him that are not the look's
        // changed is a re-dress (a hat or glasses from the item wheel, the game's own outfit): a piece of the look that
        // came or went with it is not one the game shows and drops on its own. Report 12-20 (LMB): Raymond's hair on
        // Jason went with two clothing changes and stayed off until the next load.
        const bool turned = o.turn.step(others_of(cur)) && g_cfg.look_redress;
        if (!back && real_settled) {
            std::vector<uint32_t> came;
            for (const auto& i : cur)
                if (look_piece(i.h) && !contains(o.settled, i.h) && !flaky(i.h))
                    came.push_back(i.h);
            if (turned && !came.empty()) {
                // part of his picture from now on: a later pass (while a retry waits) must not take them for pieces
                // the game shows on its own - marked so, they would not be put back when the next re-dress takes them
                for (const auto& i : cur)
                    if (std::find(came.begin(), came.end(), i.h) != came.end())
                        o.settled.push_back(i);
                if (o.redress_said++ < 4)
                    logf("whole look: %zu pieces of the look came back with a re-dress (his other pieces changed) - not marked as the game's own (GUESS, look_redress=1)", came.size());
            } else if (!came.empty() && came.size() <= 3)
                for (uint32_t h : came) {
                    o.flaky.push_back(h);
                    logf("whole look: piece %08x of the look came on by itself - the game shows and drops it on its own: not counted until the next load", h);
                }
        }
        // A piece of the look gone by itself: counted once each time it goes; a second time makes it flaky too. One that
        // went with a re-dress is not counted (GUESS LMB-H) - the look goes on again for it below, as for any piece gone.
        if (!back) {
            int spared = 0;
            for (uint32_t h : redress::count_drops(o.shown, o.flaky, o.drops, o.drop_seen, turned,
                                                   [&](uint32_t x) { return contains(want0, x) && !contains(cur, x); }, &spared))
                logf("whole look: piece %08x of the look went off by itself a second time - not counted until the next load", h);
            if (spared && o.redress_said++ < 4)
                logf("whole look: %d pieces of the look went off with a re-dress (his other pieces changed) - put back, not counted as the game's own drop (GUESS, look_redress=1)", spared);
        }
        // The look's own pieces that showed on him: one of them gone is the look gone too. Only those the look still
        // asks for (his wardrobe set may have taken a place, as hair does).
        size_t gone = back;
        for (uint32_t h : o.shown)
            gone += !flaky(h) && contains(want0, h) && !contains(cur, h) && !wd_main_set_kind(h, o.who);
        // A look of the other sex: its person's clothes belong to it. His own clothes on him with it (the look was on
        // before this build, or the game's wardrobe, a shop or a cut dressed him) are put right like the look itself -
        // three times between loads at most (a piece the body never shows must not keep him changing).
        // Not what his wardrobe set has there (set_biz): a picked piece is a kit, and the body is read to wear the kit's
        // own parts, not the piece asked for (12-10: pants picked in the editor counted as "his own clothes", and the
        // whole look went on again over the pick). A kind the set picks is the wardrobe keeper's to put right.
        {
            static uint32_t cloth_load = 0;
            static uint64_t cloth_for = 0;
            static int cloth_tries = 0;
            if (cloth_load != g_load_over_gen || cloth_for != o.model)
                cloth_load = g_load_over_gen, cloth_for = o.model, cloth_tries = 0;
            // Not while the wardrobe is at it: the piece of a kind just given back, or of a try-on that ended, is still
            // on him for a moment, and the wardrobe's own put-on takes it off (wear_ui.inc: wd_cross_left). Asked on
            // every pass - that is how it notes when the set last changed.
            const bool at_work = wd_at_work();
            if (!gone && ol_cross() && cloth_tries < 3 && !at_work) {
                const auto& theirs = person_cloth(o.model);
                size_t his = 0;
                std::string which;  // (for the log: the first few)
                for (const auto& i : cur)
                    if (ol_clothing(i.h) && !contains(want0, i.h) && !set_biz(i.h) && !theirs.empty() && his++ < 6) {
                        char b[16];
                        snprintf(b, sizeof b, " %08x", i.h);
                        which += b;
                    }
                if (his) {
                    ++cloth_tries;
                    gone += his;
                    logf("whole look: %zu pieces of his own clothes are on him with the look of %s, a person of the other sex - the look goes on again with that person's clothes (%d of 3):%s", his,
                         o.label.c_str(), cloth_tries, which.c_str());
                }
            }
        }
        if (!gone) {
            // A wardrobe close invalidates the preview's settled list. A
            // native accessory on the player can differ from that list even
            // while the selected head, face and both body meshes still match.
            // Leave this clothing change to the keeper. Never learn a partial
            // body, a different face, a fresh pick or an editor stand-in here.
            if (check_close && !g_bs_on && !g_game_cut && !ol_cross() &&
                o.who == OL_JASON && o.who == g_who_played && o.who == g_cc_who &&
                o.model && !full_pending(o.who) && !want0.empty()) {
                const auto seen = story_body::inspect(cur);
                if (seen.h.h && seen.f == story_body::inspect(o.items).f &&
                    story_body::selected(seen, cur, o.items, g_cfg.body_meshes, o.who)) {
                    o.settled = cur;
                    return;
                }
            }
            if (o.settled.empty()) {
                o.settled = cur;
                return;
            }
            if (same(cur, o.settled)) {
                if (g_now - o.at > 10)
                    o.tries = 0, o.said_wait = false;
                return;
            }
            if (same(cur, want0)) {
                o.settled = cur;
                return;
            }
        }
        // A permanent refusal must yield to F5. A new pick, actor or load
        // starts a new budget, as does ten seconds of stable readback.
        constexpr int max_retries = 6;
        if (o.tries >= max_retries) {
            if (!o.said_wait) {
                logf("whole look: automatic retries stopped. Select the look again in F5 to retry.");
                o.said_wait = true;
            }
            return;
        }
        if (o.tries >= 4) {
            const double gap = std::min(30.0, 5.0 * static_cast<double>(1 << std::min(o.tries - 4, 3)));
            if (g_now - o.at < gap) {
                if (!o.said_wait)
                    o.said_wait = true, logf("whole look: the game keeps changing his pieces back - next retry in %.0f s", gap);
                return;
            }
        }
        if (o.kill)
            return;  // the last hidden copy is not deleted yet: wait for that first
        ++o.tries;
        o.said_wait = false;
        // put on again for pieces of his own alone (nothing of the look gone, no clothes of his): if the same pieces are
        // on him right after, the game keeps them (see where the look is fresh)
        o.again_own.clear();
        if (back && gone == back)
            for (const auto& i : o.own)
                if (own_on(i.h) && !kept(i.h))
                    o.again_own.push_back(i.h);
        std::string diff;  // what changed against what he showed after the look went on (not his clothes)
        {
            int n = 0;
            for (const auto& i : cur)
                if (!ol_clothing(i.h) && !contains(o.settled, i.h) && n++ < 8) {
                    char b[16];
                    snprintf(b, sizeof b, " +%08x", i.h);
                    diff += b;
                }
            for (const auto& i : o.settled)
                if (!ol_clothing(i.h) && !contains(cur, i.h) && n++ < 16) {
                    char b[16];
                    snprintf(b, sizeof b, " -%08x", i.h);
                    diff += b;
                }
        }
        logf("whole look: %s - putting the look of %s on again (%d);%s", back ? "his own pieces are back on him" : gone ? "pieces of the look are gone from him" : "his pieces changed", o.label.c_str(), o.tries,
             diff.empty() ? " nothing else changed" : diff.c_str());
        // Request the selected pieces, even if the original person left.
        o.was_on = true;
        o.st = OlState::Find;
        o.t0 = o.at = g_now;
        o.next = 0;
        o.settle = 0;
        o.last_cap.clear();
        o.read_only = o.cached = false;
        return;
    }
    case OlState::Cached: {
        const bool in = model_outfit_loaded(o.mid, o.oid);
        if (!in) {
            if (g_now - o.t0 > 8) ol_fail("the recorded model and outfit did not load in 8 s");
            return;
        }
        if (!ol_hold_make()) {
            ol_fail("the recorded pieces could not be requested");
            return;
        }
        logf("whole look: their model and outfit are in memory after %.2f s", g_now - o.t0);
        o.st = OlState::Hold;
        o.at = g_now;
        return;
    }
    default:
        return;
    }
}
// Unload: nothing of ours is left behind in the world; the look he wears stays (it is saved and held again).
void ol_shutdown()
{
    if (g_ol.src.valid() && g_ol.ours && ol_in_copy_script())
        delete_ped_checked(g_ol.src);
    ol_drop(g_ol.coll);
    ol_drop(g_ol.hold);
    ol_reset(0);
}

// Script thread only. Body presets never ask either whole-look machine for a
// person, spawn a donor, or edit an NPC. A pick is tried on the F5 copy first.
#include "appearance_session.hpp"
#include "core/equipment.hpp"
namespace body_preset {
appearance::Owner preview_owner() {
    return {player_ptr(), g_cc_who, g_load_over_gen, g_subj.on ? g_subj.since : 0, g_subj.on};
}
appearance::VerifiedPreview session;
Choice saved, preview;
bool browsing = false;
Checked kept; // the last committed overlay, independent of a temporary preview
Checked played; // the last verified pair on the actual player, possibly older than kept
struct Visit {
    uint32_t who = 0, load = 0;
    uintptr_t actor = 0;
    double since = 0;
    Choice base;
    bool same() const {
        return who && who == g_cc_who && load == g_load_over_gen && actor == real_player_ptr() &&
               g_subj.on && g_subj.real_who == who && g_subj.who == who && since == g_subj.since;
    }
} visit;
// A rejected copy-to-player transfer restores the last confirmed choice.
// Never roll back a new player's file or clobber a later slot selection.
struct Transfer {
    uintptr_t player = 0;
    uint32_t load = 0;
    Choice wanted;
    bool current_player() const {
        return player && player == real_player_ptr() && load == g_load_over_gen &&
               wanted == saved && !g_subj.on && g_cc_who == g_who_played;
    }
} transfer;
double next = 0;
bool rewatch = false;  // bodyback: the body choice changed - the ped is read again (watch_worn) as at an outfit event
// bodysteal: a request for the saved body (not a preview) that an outfit change overtook - our own close re-dress, the
// wardrobe, the composer - is asked again after the outfit settles (0.6 s, 1.2 s, 2.4 s, 4.8 s), never the choice given
// up for it. After the last try it waits for the next outfit event (a load, a wardrobe change, F5) - nothing polled.
constexpr int raceTries = 4;
int tries = 0;
struct Gave {
    uint32_t load = 0, wardrobe = 0;
    double visit = 0;
    bool on = false;
    bool same() const { return on && load == g_load_over_gen && wardrobe == g_wd_gen && visit == (g_subj.on ? g_subj.since : 0); }
} gave;
struct Job {
    WdPut put;
    Choice target;
    Checked checked, previous;
    Items before, want;
    uintptr_t actor = 0;
    vise::NativeHandle ped{};
    uint32_t load = 0, wardrobe = 0;
    double since = 0, visit = 0;
    modmee::Equipment<Items> delivery;
    bool back = false;  // bodyback: the one re-dress that puts the character's own body back (watch.due)
} job;

void stop()
{
    job.put.drop();
    job = {};
    next = 0;
}
void cancel()
{
    stop();
    session = {};
    preview = {};
}
void select(Choice choice)
{
    cancel();
    transfer = {};
    saved = choice;
    tries = 0;
    gave = {};
    rewatch = true;
}
void leave()
{
    browsing = false;
    cancel();
}
void forget()
{
    leave();
    active = kept = played = {};
    visit = {};
    transfer = {};
    saved = {};
    rewatch = true;
}
void write(FILE* f)
{
    if (saved.body && saved.who == g_cc_who)
        fprintf(f,"bodypreset %08x %016llx %016llx %016llx\n",saved.who,
                (unsigned long long)saved.look,(unsigned long long)saved.head,(unsigned long long)saved.body);
}
Choice parse(const char* line)
{
    unsigned who = 0;
    unsigned long long l = 0, h = 0, b = 0;
    char extra;
    if (sscanf(line,"bodypreset %8x %16llx %16llx %16llx %c",&who,&l,&h,&b,&extra) != 4 ||
        (who != PERSCHAR_LUCIA && who != PERSCHAR_JASON) || !b || (h && (!l || who != PERSCHAR_LUCIA))) return {};
    return {who,l,h,b};
}
int index_of(uint64_t model)
{
    if (!model || model == original) return -1;
    if(storySex(model))return storyRow(model);
    const auto& hashes = cc_people_hashes();
    auto i = std::find(hashes.begin(),hashes.end(),model);
    return i == hashes.end() ? -1 : static_cast<int>(i-hashes.begin());
}
std::string name(uint64_t model)
{
    if(model==luciaBody)return "Lucia";
    if(model==jasonBody)return "Jason";
    const int k = index_of(model);
    if (k >= 0) return g_people[k].second;
    if (model && model != original) return "Unavailable";
    return g_cc_who == PERSCHAR_JASON ? "Jason" : "Lucia";
}
Choice current(uint64_t body)
{
    const bool j = g_cc_who == PERSCHAR_JASON;
    const uint64_t l = j ? (ol_on() && g_ol.who == g_cc_who ? g_ol.model : 0) :
                           (g_cfg.enabled ? g_cfg.src_model : 0);
    return {g_cc_who,l,!j && l && head_on() ? g_cfg.head_model : 0,body};
}
bool eligible(uint64_t m, int sex)
{
    // T-CM9: an experimental body from a different rig may fit poorly.
    const int theirs = m ? wd_sex_of_model(m) : 0;
    return m && !model_child(m) && !not_offered(m) && (theirs == sex || (g_cfg.copy_any_sex && theirs != 0));
}
bool read(uint64_t m, int sex, PersonRead& r)
{
    return eligible(m,sex) && person_load(m,r) && std::isfinite(r.stature) && r.items.size() <= 255;
}
bool donor(uint64_t m, int sex, PersonRead& r)
{
    if (!read(m,sex,r)) return false;
    complete_look_legs(m,r.items);
    const auto s = story_body::inspect(r.items);
    return complete(r.items) && !story_body::foreign_anatomy(PERSCHAR_LUCIA,r.items) &&
           !story_body::foreign_anatomy(PERSCHAR_JASON,r.items) &&
           in(zt::BODY_UPPER,s.u.h) && in(zt::BODY_LOWER,s.l.h);
}
// bodysteal: any adult head the character wears now stands for the base's own head (story_body.inc Checked::head_ok) - a
// body chosen before or after a Copy -> Head stays chosen (test14 log: 12 Body copies under Andy's copied head,
// the upper stayed 492eee75 - the pair was bound to the base's head). A catalog head (zt::HEADS: the story heads are not
// in it) or the head piece of a Copy face; never a child's piece; the other protagonist's head stays refused by
// foreign_anatomy in worn() / compose(). Lucia's whole look keys the choice by its head-from: follow() re-keys it.
bool head_copied(uint32_t who, uint32_t h)
{
    (void)who;
    if (!g_cfg.body_keep || !h || in(zt::CHILD_ITEMS, h))
        return false;
    if (in(zt::HEADS, h))
        return true;
    for (const facecopy::Face* f : {&g_wear.face, &g_wear_alt.face})
        if (f->on())
            for (size_t i = 0; i < f->pieces.size() && i < f->places.size(); ++i)
                if (f->pieces[i].h == h && f->places[i] == facecopy::P_HEAD)
                    return true;
    return false;
}
bool own_back(uint32_t who, Items& items, const char* why);  // bodyback (below)
struct Arm {
    Arm() {
        g_bp_head_copied = head_copied;
        g_bp_own_back = own_back;
        g_bp_back_on = [] { return g_cfg.body_back; };
    }
} arm;
// bodysteal GUESS (body_align, T-BS5): a body of the other sex brings controls read on the other rig. Kept: only the
// controls this rig has (its own body's list); each is this body's own value plus how far the person stands from their
// sex's story body (Jason for a man's, Lucia for a woman's) - "their build relative to their kind, on this frame".
// Unproven: that one control id means the same bone on both rigs. A rig never measured: the values as read (test12).
Shape aligned(const Shape& theirs, bool onto_jason)
{
    const Shape& mine = onto_jason ? g_jason_dofs : g_lucia_dofs;
    const Shape& kind = onto_jason ? g_lucia_dofs : g_jason_dofs;
    if (mine.empty())
        return theirs;
    auto find = [](const Shape& s, uint32_t id) -> const float* {
        for (const auto& p : s)
            if (p.first == id)
                return &p.second;
        return nullptr;
    };
    Shape out;
    for (const auto& [id, v] : theirs) {
        const float* own = find(mine, id);
        if (!own || !std::isfinite(v))
            continue;  // a control this rig does not have
        const float* base = find(kind, id);
        const float nv = base && std::isfinite(*base) && std::isfinite(*own) ? *own + (v - *base) : v;
        if (std::isfinite(nv))
            out.emplace_back(id, std::clamp(nv, CC_MIN_CTL, CC_MAX_CTL));
    }
    return out;
}
// the body controls a Copy -> Body writes as the editor's sliders (copy_modes.inc cpy_body): as read for a body of the
// same sex (test12), laid on this rig for one of the other sex (body_align)
Shape shape_for(uint64_t m, const Shape& dofs)
{
    const bool j = g_cc_who == PERSCHAR_JASON;
    const int theirs = m ? wd_sex_of_model(m) : 0;
    if (!g_cfg.body_align || !theirs || theirs == (j ? 2 : 1))
        return dofs;
    return aligned(dofs, j);
}
bool cross_of(uint64_t m)
{
    const int theirs = m && m != original ? wd_sex_of_model(m) : 0;
    return theirs && theirs != (g_cc_who == PERSCHAR_JASON ? 2 : 1);
}
// bodysteal: the body the character shows is a person's of the other sex (body_align): their sex and model, so the
// anatomy is that body's, not the story character's own. false: their own sex.
bool body_of(uint32_t who, int& sex, uint64_t& model)
{
    if (!g_cfg.body_align || !g_cfg.body_meshes || !active.id.body || active.id.body == original || active.id.who != who ||
        !active.cross || (active.sex != 1 && active.sex != 2))
        return false;
    sex = active.sex, model = storySex(active.id.body) ? 0 : active.id.body;
    return true;
}
// Re-read each source at the point of use. Never trust a UI row or slot to
// certify eligibility. The current head must match the actual selected head.
bool check(Choice id, Checked& out)
{
    out = {};
    if ((id.who != PERSCHAR_LUCIA && id.who != PERSCHAR_JASON) || id != current(id.body) ||
        !g_cfg.body_meshes) return false;
    const bool j = id.who == PERSCHAR_JASON;
    const int sex = j ? 2 : 1;
    Items native;
    auto fill = [&](const auto& parts) {
        for (const auto& p : parts) native.push_back({p.h,p.variant});
    };
    if (j) fill(story_body::jason); else fill(story_body::lucia);
    const Items& source = !id.look ? native : j ? g_ol.items : g_src_items;
    if (!complete(source) || story_body::foreign_anatomy(id.who,source)) return false;
    out.base = story_body::inspect(source);
    if (id.look) {
        PersonRead a;
        if (!read(id.look,sex,a)) return false;
        complete_look_legs(id.look,a.items);
        const auto s = story_body::inspect(a.items);
        if (!(s.u == out.base.u && s.l == out.base.l)) return false;
        if (id.head && !read(id.head,sex,a)) return false;
        if (!(story_body::inspect(a.items).h == out.base.h)) return false;
    }
    out.id = id;
    if (!id.body) { out.pair = out.base; return true; }
    if (id.body == original) {
        out.pair = story_body::inspect(native);
        out.controls = j ? g_jason_dofs : g_lucia_dofs;
    } else if(storySex(id.body)){
        if(!g_cfg.copy_any_sex || storySex(id.body)==sex)return false;
        out.pair=storyPair(id.body);
        auto probe=source;
        replace(probe,out.pair);
        out.sex=storySex(id.body);
        out.cross=true;
        if(!out.worn(id.who,probe))return false;
        out.controls=j?g_lucia_dofs:g_jason_dofs;
        out.drop_join = g_cfg.body_align >= 2 && !j && !id.look;
    } else {
        PersonRead b;
        if (!donor(id.body,sex,b)) return false;
        out.pair = story_body::inspect(b.items);
        out.controls = std::move(b.dofs);
    }
    // Never take a donor's head, neck, expression, age, or unidentified
    // control. Existing explicit slider edits stay above the new base.
    std::erase_if(out.controls,[](const auto& p) {
        return !std::isfinite(p.second) || p.second < CC_MIN_CTL || p.second > CC_MAX_CTL ||
            std::none_of(std::begin(CC_NAMES),std::end(CC_NAMES),[&](const CcName& n){
                return p.first == n.id && strcmp(n.group,"Neck and head");
            });
    });
    if (id.body != original && !storySex(id.body)) {  // NPC shape alignment
        out.sex = wd_sex_of_model(id.body);
        out.cross = out.sex && out.sex != sex;
        if (out.cross && g_cfg.body_align) {
            out.controls = aligned(out.controls, j);
            out.drop_join = g_cfg.body_align >= 2 && !j && !id.look;
        }
    }
    return true;
}
// Validate a local slot before loading even its sliders or asking for its
// look. Older files lack the optional line and use their original path.
bool slot_ok(const modmee::Document& document)
{
    int count = 0;
    Choice id;
    std::string look, head;
    for (const auto& row:document.lines) {
        const char* line=row.c_str();
        if (!strncmp(line,"bodypreset ",11)) { id = parse(line); ++count; }
        else if (!strncmp(line,"look ",5)) look = trim(line+5);
        else if (!strncmp(line,"headfrom ",9)) head = trim(line+9);
    }
    if (!count) return true;
    if (count != 1 || id.who != g_cc_who || !g_cfg.body_meshes) return false;
    const int sex = id.who == PERSCHAR_JASON ? 2 : 1;
    PersonRead record;
    auto source = [&](uint64_t m, const std::string& key, bool base) {
        if (!m) return key.empty();
        const int k = index_of(m);
        if (k < 0 || key != g_people[k].first || !read(m,sex,record)) return false;
        if (base) complete_look_legs(m,record.items);
        return story_body::inspect(record.items).h.h && (!base || complete(record.items));
    };
    return source(id.look,look,true) && source(id.head,head,false) &&
           (id.body == original ? id.look != 0 : storySex(id.body) ?
               (g_cfg.copy_any_sex && storySex(id.body)!=sex) : donor(id.body,sex,record));
}
float control(uint32_t who, uint32_t id, float value)
{
    if (g_cfg.body_meshes && active.id.body && active.id.who == who && !g_bs_on && !g_pe.on && !g_subj.cross &&
        active.id == current(active.id.body))
        for (const auto& p : active.controls) if (p.first == id) return p.second;
    return value;
}
const Shape* shape(const Shape* base, uint32_t who)
{
    if (!g_cfg.body_meshes || !active.id.body || active.id.who != who || active.id != current(active.id.body) ||
        g_bs_on || g_pe.on || g_subj.cross || base->empty()) return base;
    static Shape values;
    values = *base;
    for (auto& [id,value] : values)
        for (const auto& p : active.controls)
            if (p.first == id) { value = p.second; break; }
    return &values;
}
int skin_of(int k)
{
    const auto t = k < 0 ? nullptr : cc_tag(g_people[k].first);
    return t ? t->skin : 0;
}
int skin(uint64_t m) { return skin_of(index_of(m)); }
// Rank by unadjusted texture medians. Opposing channel errors must not
// cancel. This is a picker hint only, never a tint or geometry request.
constexpr int noEstimate = 256;
int distance(const UnColour* reference, const story_body::Seen& body)
{
    const auto* top = sk_sample(body.u,1);
    if (!reference || !top || !sk_sample(body.l,0)) return noEstimate;
    return (3*std::abs(top->r-reference->r) + 6*std::abs(top->g-reference->g) +
            std::abs(top->b-reference->b))/10;
}
const char* tone(int gap)
{
    if (gap == noEstimate) return "No estimate - check neck";
    return gap <= 8 ? "Close colour estimate" : "Colour differs - check neck";
}
bool ready()
{
    const uint32_t w = g_cc_who;
    if (w != g_who_played || (w != PERSCHAR_LUCIA && w != PERSCHAR_JASON) ||
        cc_people_edit() || g_bs_on || g_cc.cmp || in_load() || g_game_cut || g_story_manual || orig_due_for(w) ||
        story_saving() || bs_native_switching() || shower_active(w) ||
        activity_holds_target(w) || full_pending(w) || g_lc.on || su_tryon_on() ||
        coll_valid(g_pending) || g_gt_pend >= 0 || g_wd_copy.st || g_wd_keep.st || g_story_fix.put.st ||
        g_bc_want.load() != -1 || !g_wd_slots_done || !who_fresh()) return false;
    if (g_subj.on) {
        if (!g_cc.open || !g_subj.tick || g_subj.who != w || g_subj.real_who != w || g_subj.cross ||
            g_doll.mir || g_doll.veiled || (current(0).look && !g_subj.look_in) || played_character() != w) return false;
    } else if (g_cc.open || !story_model(w,real_player_ptr())) return false;
    return w == PERSCHAR_JASON ? g_ol.loaded && g_ol.who == w && !ol_busy() && !g_ol_back_real && (!ol_on() || (!g_ol_kick && !g_ol_kick_real)) :
        !g_cfg.enabled || (g_stage == Stage::Ready && g_src_active == g_cfg.src_model && g_head_active == g_cfg.head_model);
}

// Restoring a body should discard the previous body's meshes. Earlier versions
// kept the current clothing (the dress gate's own-body answer, the copy's base, Surprise me - Clothes, the close set, the
// game's stored appearance) kept them as if they were clothes. A person's body is appearance, never clothing: while the
// body choice is the character's own (no body chosen, no look, no full look), a person's body piece in a body place gives
// way to the story body's own piece. Only plain adult body meshes (zt::BODY_UPPER / BODY_LOWER) that are no story
// character's piece (the other protagonist's are story repair's), never a child's piece, a body swap or a person edit.
// modmee.ini body_back=0: as test18.
Item native_of(uint32_t who, uint32_t place)
{
    auto find = [&](const auto& parts) -> Item {
        for (const auto& p : parts)
            if (p.place == place) return {p.h, p.variant};
        return {};
    };
    return who == PERSCHAR_JASON ? find(story_body::jason) : find(story_body::lucia);
}
// the body choice is the character's own and nothing else decides their body pieces now (the pair a previous choice left in
// `active` until its own body is confirmed on is stale: never composed again)
bool own_now(uint32_t who)
{
    // A whole look owns both meshes even before it reaches On, including
    // a restore from disk or an editor handoff with no clothing action.
    if (who == PERSCHAR_JASON && g_ol.who == who &&
        (g_ol.st == OlState::Hold || g_ol.st == OlState::Apply)) return false;
    return g_cfg.body_back && g_cfg.body_meshes && (who == PERSCHAR_LUCIA || who == PERSCHAR_JASON) && who == g_cc_who &&
           !saved.body && !preview.body && !(job.actor && job.target.body) && !g_bs_on && !g_pe.on &&
           !g_subj.cross && !current(0).look && !full_pending(who);  // (a full look rides on a look: excluded with it)
}
// a person's body piece (not the character's own) in a body place: story_body::upper / lower, else 0
uint32_t stray_place(uint32_t who, const Item& i)
{
    if (!i.h || in(zt::CHILD_ITEMS, i.h) || story_body::identity_piece(story_body::lucia, i.h) ||
        story_body::identity_piece(story_body::jason, i.h))
        return 0;
    const uint32_t sl = story_body::place(i.h);
    if (sl == story_body::upper && in(zt::BODY_UPPER, i.h) && !(i == native_of(who, sl))) return sl;
    if (sl == story_body::lower && in(zt::BODY_LOWER, i.h) && !(i == native_of(who, sl))) return sl;
    return 0;
}
struct Taken {  // the last person's body put on (names a body that stayed on in the log)
    uint64_t model = 0;
    Item u{}, l{};
} taken;
std::string whose(uint32_t who, const story_body::Seen& s)
{
    if (!s.u.h) return "none";
    if (s.u == native_of(who, story_body::upper)) return who == PERSCHAR_JASON ? "his own" : "her own";
    if (saved.body && saved.body != original && saved.who == who && kept.id == saved && s.u == kept.pair.u) return name(saved.body) + "'s";
    if (taken.model && s.u == taken.u) return name(taken.model) + "'s";
    return "another person's";
}
double backSaid = -100;
Item backWas[2] = {};
// A person's body pieces in `items` -> the character's own while their body choice is their own. why: for the log (null:
// no line; a repeat of the same pieces within 5 s: no line). true: something was replaced.
bool own_back(uint32_t who, Items& items, const char* why)
{
    if (!own_now(who) || items.empty() || items.size() > 255) return false;
    Item was[2] = {};
    for (auto& i : items)
        if (const uint32_t sl = stray_place(who, i)) {
            was[sl == story_body::lower ? 1 : 0] = i;
            i = native_of(who, sl);
        }
    if (!was[0].h && !was[1].h) return false;
    // one of each: the own piece may have been in the list already (under the person's)
    const Item nu = native_of(who, story_body::upper), nl = native_of(who, story_body::lower);
    bool hadU = false, hadL = false;
    for (auto it = items.begin(); it != items.end();) {
        bool& had = *it == nu ? hadU : hadL;
        if ((*it == nu || *it == nl) && had) { it = items.erase(it); continue; }
        if (*it == nu || *it == nl) had = true;
        ++it;
    }
    // body_align=2 took Lucia's joining piece off under a man's body: hers again with her own body
    if (who == PERSCHAR_LUCIA && g_cfg.body_align >= 2 && items.size() < 255 &&
        std::none_of(items.begin(), items.end(), [](const Item& i) { return story_body::place(i.h) == bp_story_join; }))
        items.push_back({bp_story_join_piece, story_body::base});
    if (why && (g_now - backSaid > 5 || !(was[0] == backWas[0]) || !(was[1] == backWas[1]))) {
        backSaid = g_now, backWas[0] = was[0], backWas[1] = was[1];
        logf("body back: %s - %s's body choice is %s own: a person's body pieces (upper %08x lower %08x) give way to %s own "
             "(upper %08x lower %08x)", why, who == PERSCHAR_JASON ? "Jason" : "Lucia", who == PERSCHAR_JASON ? "his" : "her",
             was[0].h, was[1].h, who == PERSCHAR_JASON ? "his" : "her", nu.h, nl.h);
    }
    return true;
}
// The ped read at an outfit event (a load, a wardrobe set change, an F5 visit, another actor, a body choice made) once its head and body read
// the same twice 0.5 s apart (bounded: 15 s) - nothing read again until the next event, nothing polled:
// (1) the skin match from the head and body WORN (match_worn); (2) a person's body still worn while the body choice is the
// character's own: one re-dress with their own (job.back), logged; it fails -> it waits for the next outfit event.
struct Watch {
    uint32_t load = 0, wardrobe = 0;
    double visit = -1, since = 0, next = 0;
    uintptr_t actor = 0;
    story_body::Seen last;
    bool done = false, due = false;
    bool same() const {
        return load == g_load_over_gen && wardrobe == g_wd_gen && visit == (g_subj.on ? g_subj.since : 0) && actor == player_ptr();
    }
} watch;
void match_worn(uint32_t who, const story_body::Seen& s, const char* why);  // below (needs the skin colours)
void watch_worn()
{
    const uint32_t who = g_cc_who;
    if (!g_cfg.body_back || (who != PERSCHAR_LUCIA && who != PERSCHAR_JASON)) return;
    if (!watch.same() || rewatch) {
        rewatch = false;
        watch = Watch{};
        watch.load = g_load_over_gen, watch.wardrobe = g_wd_gen, watch.visit = g_subj.on ? g_subj.since : 0;
        watch.actor = player_ptr(), watch.since = g_now;
    }
    if (watch.done || job.actor || preview.body || g_now < watch.next || !ready()) return;
    watch.next = g_now + 0.5;
    const auto ped = player_ped();
    if (!ped.valid() || !exists(ped)) return;
    const Items worn = capture(ped);
    const auto s = story_body::inspect(worn);
    if (!complete(worn) || (story_body::foreign_anatomy(who, worn) && !active.worn(who,worn))) {
        if (g_now - watch.since > 15) watch.done = true;
        return;
    }
    if (!(s.h == watch.last.h && s.u == watch.last.u && s.l == watch.last.l)) {
        watch.last = s;
        if (g_now - watch.since > 15) watch.done = true;
        return;
    }
    if (!g_wear.face.on() && !current(0).look && g_now - watch.since <= 15 &&
        s.h.h != (who == PERSCHAR_JASON ? 0x1ffa54dcu : 0x144e6ee3u))
        return;  // 12-15 (live test23): a copied face just came off - the read was of that head; wait for the own head
    if (g_wear.face.on() && g_now - watch.since <= 15) {  // (a resting face - a whole look on - only waits out the 15 s)
        // 12-15 (live test22): two equal reads were of the head BEFORE a Copy -> Head went on (it lands ~0.1 s later), so
        // the match was made for her own head and never again - wait until the copied head is the one worn
        bool on = false;
        for (const auto& p : g_wear.face.pieces)
            on = on || p.h == s.h.h;
        if (!on)
            return;
    }
    watch.done = true;
    const bool copy = g_subj.on;
    match_worn(who, s, copy ? "worn by the F5 copy" : "worn by the played one");
    Items fixed = worn;
    if (own_back(who, fixed, nullptr)) {
        logf("body back: mismatch - %s %s wears %s body (upper %08x lower %08x) but the body choice is %s own; %s own body goes "
             "back on once (one re-dress at this outfit event)", copy ? "the F5 copy of" : "the played",
             who == PERSCHAR_JASON ? "Jason" : "Lucia", whose(who, s).c_str(), s.u.h, s.l.h, who == PERSCHAR_JASON ? "his" : "her",
             who == PERSCHAR_JASON ? "his" : "her");
        watch.due = true;
    }
}
void rematch() { rewatch = true; }  // the Copy page's Skin rows: what is worn is matched again (within ~1 s)
// the one re-dress could not be made: no second ask until the next outfit event (the composer still answers every outfit)
void give_back(const char* why)
{
    logf("body back: %s own body did not go back on by the one re-dress (%s) - nothing more is asked until the next outfit "
         "event; every outfit composed still carries it", g_cc_who == PERSCHAR_JASON ? "Jason's" : "Lucia's", why);
    watch.due = false;
    stop();
    next = g_now + 0.55;
}
// bodyback (4): a saved body whose record cannot be checked yet right after a load / hot-swap (test log: "Unavailable or
// incompatible adult record" at 0.77 s, her own upper for ~10 s, then the body) - waited for, at most 20 s per load, asked
// again every 0.5 s while waiting (nothing put on meanwhile); after that it fails as before.
struct LoadWait {
    uint32_t load = 0;
    double since = 0;
    bool said = false;
} loadWait;
bool wait_records(const Choice& t)
{
    if (!g_cfg.body_back || preview.body || !t.body || t.body == original) return false;
    if (loadWait.load != g_load_over_gen || !loadWait.since) loadWait = {g_load_over_gen, g_now, false};
    if (g_now - loadWait.since > 20) return false;
    if (!loadWait.said) {
        loadWait.said = true;
        logf("body copy: %s's record is not ready yet (people %zu, sex %d) - waiting for it (at most 20 s after the load) "
             "instead of giving up for 10 s", name(t.body).c_str(), cc_people_hashes().size(), wd_sex_of_model(t.body));
    }
    stop();
    next = g_now + 0.5;
    return true;
}
void compose(uint32_t who, Items& items)
{
    if (g_cfg.body_back && own_now(who)) {  // bodyback: a person's body is never kept as clothes, nor the stale pair composed
        own_back(who, items, "an outfit composed");
        return;
    }
    if (g_cfg.body_meshes && active.id.body && who == g_cc_who && !g_bs_on && !g_pe.on && !g_subj.cross &&
        active.id == current(active.id.body)) active.compose(who,items);
}
void changed()
{
    g_cc_retry_all = true;
    g_fs_dirty = true;
    // A body changes neither clothes nor style: an outfit or style chosen again earlier in this visit (Try on, a saved outfit
    // or character) stays chosen again, so the close still puts it on.
    const bool outfit = pick_stays(g_outfit_pick), style = pick_stays(g_style_pick);
    ++g_wd_gen;
    if (outfit) g_outfit_pick.revision = g_wd_gen;
    if (style) g_style_pick.revision = g_wd_gen;
    g_wd_exact = {};
    if (g_cc_who == PERSCHAR_JASON) g_ol.settled.clear();
}
void fail(const char* reason)
{
    if (job.back) {  // bodyback: the one re-dress of the own body - never the choice, never a note
        give_back(reason);
        return;
    }
    g_cc_note = job.delivery.restoring() ? "Body preset: rollback unverified. Check your outfit." :
                 std::string("Body preset: ") + reason;
    logf("%s",g_cc_note.c_str());
    const bool was_preview = preview.body != 0;
    // bodyback: an own choice is never reverted to a person's body (the composer and the watch put the own body on)
    if (!was_preview && transfer.current_player() && !(g_cfg.body_back && !saved.body)) {
        saved = played.id;
        kept = active = played;
        transfer = {};
        cc_touch();
    }
    cancel();
    if (!was_preview) next = g_now + 10;
}
bool same_actor()
{
    return job.load == g_load_over_gen && job.actor == player_ptr() &&
           job.visit == (g_subj.on ? g_subj.since : 0) && bs_same(job.ped,player_ped());
}
// bodysteal: Lucia's head-from path (Copy -> Head on her whole look) changes the choice's head; the body chosen stays and
// follows the new head (the same look, the same body). Never across another look, never while that head still loads.
void follow()
{
    if (!g_cfg.body_keep || !saved.body || preview.body || saved.who != g_cc_who)
        return;
    const Choice now = current(saved.body);
    if (now == saved || now.look != saved.look || (now.head && (g_stage != Stage::Ready || g_head_active != g_cfg.head_model)))
        return;
    logf("body copy: %s's body stays chosen under the new head (%016llx -> %016llx)", name(saved.body).c_str(),
         static_cast<unsigned long long>(saved.head), static_cast<unsigned long long>(now.head));
    if (transfer.wanted == saved)
        transfer.wanted = now;
    saved = now;
    tries = 0;
    gave = {};
    cc_touch();
}
// bodysteal GUESS (body_align=2): Lucia's own joining piece back once no pair that takes it off is worn
void rejoin(uint32_t who, Items& items)
{
    if (who != PERSCHAR_LUCIA || !(active.drop_join || kept.drop_join || played.drop_join) || items.size() >= 255)
        return;
    if (std::none_of(items.begin(), items.end(), [](const Item& i) { return story_body::place(i.h) == bp_story_join; }))
        items.push_back({bp_story_join_piece, story_body::base});
}
// bodysteal: a request for the saved body that an outfit change overtook - asked again once the outfit settles (bounded),
// the owner's choice kept; a preview, or body_keep=0, fails as before
void race(const char* why)
{
    if (job.back) {  // bodyback
        give_back(why);
        return;
    }
    if (!g_cfg.body_keep || preview.body || (!saved.body && !g_cfg.body_back)) {  // bodyback: the own body asked again too
        fail(why);
        return;
    }
    const bool copy = g_subj.on;
    stop();
    if (++tries > raceTries) {
        logf("body copy: %s - %d tries overtaken by outfit changes; %s's body stays chosen and goes on at the next outfit "
             "change, load or F5 close (nothing polled)", why, raceTries, name(saved.body).c_str());
        gave = {g_load_over_gen, g_wd_gen, copy ? g_subj.since : 0, true};
        tries = 0;
        return;
    }
    const double wait = 0.6 * (1 << (tries - 1));
    next = g_now + wait;
    logf("body copy: %s (%s) - asked again in %.1f s (try %d of %d); %s's body stays chosen", why, copy ? "the F5 copy" : "the played one",
         wait, tries, raceTries, name(saved.body).c_str());
}

// The close list may still contain a cancelled or superseded preview.
// Never put it on the player, even when closing before rollback streams.
Items closing(Items items, bool unchanged)
{
    // The copy may omit tattoos, makeup or accessories. With no separate
    // outfit/identity edits the only authoritative input is the live outfit.
    // An empty close list skips the exact-copy write. tick() substitutes the
    // two meshes on the played actor after the copy leaves, or does nothing.
    if (unchanged && visit.same() && visit.base == current(0) && !g_wd_changed_in_subj &&
        g_game_open_set == g_wear.kinds && !full_look_edited()) return {};
    if (active.worn(g_cc_who,items)) { replace(items,active.base); rejoin(g_cc_who,items); }
    if (kept.id == saved) kept.compose(g_cc_who,items);
    else if (g_cfg.body_keep && saved.body && saved.who == g_cc_who) {
        // bodysteal: the copy never confirmed the saved body (a head copied after it, a request overtaken): the close set
        // still carries it - checked here as the tick checks it, then laid over the copy's list
        Checked c;
        if (check(saved,c)) {
            c.compose(g_cc_who,items);
            const auto s = story_body::inspect(items);
            logf("body copy: at the close - %s's body goes into the close set (upper %08x lower %08x%s)", name(saved.body).c_str(),
                 s.u.h, s.l.h, s.u == c.pair.u && s.l == c.pair.l ? "" : ": NOT composed, the list's base differs - the tick puts it on after");
        } else
            logf("body copy: at the close - %s's body could not be checked against the head and look worn now; the tick tries after the close",
                 name(saved.body).c_str());
    }
    own_back(g_cc_who, items, "the close set");  // bodyback: own body means own body on the played one too
    return items;
}
bool resident(uint64_t m) { return !m || m == original || storySex(m) || hold_outfit(m) == 2; }
// An accepted request can still lose a layer on readback. Recover once
// if the same actor has a strict subset of our exact request and the head
// and both meshes are intact. Never undo a newly added or changed item.
bool shortened(const Items& actual)
{
    if (actual.size() >= job.want.size() || !complete(actual)) return false;
    const auto a = story_body::inspect(actual), b = story_body::inspect(job.want);
    if (!(a.h == b.h && a.f == b.f && a.u == b.u && a.l == b.l)) return false;
    auto rest = job.want;
    for (const auto& item : actual) {
        const auto i = std::find(rest.begin(),rest.end(),item);
        if (i == rest.end()) return false;
        rest.erase(i);
    }
    return true;
}

void tick()
{
    if (browsing && (!g_cc.open || g_cc.page != P_PEOPLE || cc_people_edit())) leave();
    if (preview.body && (!session.current(preview_owner()) || !visit.same() || !g_subj.on || g_subj.real_who != g_cc_who || g_subj.who != g_cc_who ||
                         preview != current(preview.body))) cancel();
    if (browsing && !visit.same() && g_subj.on && g_subj.real_who == g_cc_who)
        visit = {g_cc_who,g_load_over_gen,real_player_ptr(),g_subj.since,current(0)};
    if (!g_subj.on) {
        if (visit.who) {
            active = played;
            visit = {};
            next = 0;
            if (job.actor) stop(); // the previous request belonged to the copy
        }
        if (!job.delivery.reading() && active.id != played.id) active = played;
    }
    watch_worn();  // bodyback: at an outfit event, what is worn (skin match, a person's body under an own choice)
    if (!job.actor && !saved.body && !preview.body && !active.id.body && !kept.id.body && !watch.due) return;
    follow();
    if (job.actor && (!same_actor() || job.wardrobe != g_wd_gen || g_now-job.since > 10)) {
        if (!preview.body && !job.delivery.restoring() && g_cfg.body_keep) race("Body request interrupted by an outfit change or timed out");
        else fail("Preview interrupted or timed out. Previous choice kept.");
        return;
    }
    if (!job.actor && !preview.body && gave.same()) return;  // bodysteal: given up until the next outfit event
    if (!job.actor && gave.on) { gave = {}; tries = 0; }
    if (active.id.body) resident(active.id.body);
    if (kept.id.body && active.id != kept.id) resident(kept.id.body);
    if (!ready()) {
        if (job.actor) stop();
        return;
    }
    const auto target = preview.body ? preview : saved.body ? saved : current(0);
    if (target != current(target.body)) {
        // A slot's original look may still be loading. Do not transfer its
        // body to a different head or infer a replacement from the list.
        if (job.actor) stop();
        if (active.id != current(active.id.body)) active = kept = played = {};
        return;
    }
    if (active.id.body && active.id != current(active.id.body)) {
        active = kept = played = {};
        if (!target.body) return;
    }
    if (!job.actor && g_now < next) return;
    if (!job.actor) {
        next = g_now + 0.55;
        job.ped = player_ped();
        job.actor = player_ptr();
        if (!job.actor || !job.ped.valid() || !exists(job.ped)) { stop(); return; }
        job.load = g_load_over_gen;
        job.visit = g_subj.on ? g_subj.since : 0;
        job.wardrobe = g_wd_gen;
        job.target = target;
        job.since = g_now;
        job.before = capture(job.ped);
        if (active.id == target && active.worn(target.who,job.before)) {
            // Reopened on the saved pair. The colour reader also requires the
            // owner's exact receipt, generation, layers and a fresh capture.
            if (g_subj.on && target.who == PERSCHAR_JASON && !target.look) {
                active.receipt.colourCopy = job.actor;
                active.receipt.colourVisit = job.visit;
            }
            if (preview.body) session.observe(true);
            else {
                kept = active;
                if (!g_subj.on) { played = active; transfer = {}; }
            }
            stop();
            next = g_now + 0.55;
            return;
        }
        session.observe(false);
        if (!check(target,job.checked)) {
            if (watch.due && !target.body) {  // bodyback: the own body's re-dress
                give_back("the head and look worn now could not be checked");
                return;
            }
            if (wait_records(target)) return;  // bodyback (4): right after a load the records may not be readable yet
            fail("Unavailable or incompatible adult record. No substitute applied.");
            return;
        }
        const auto& base = job.checked.base;
        auto plain = job.before;
        if (active.worn(target.who,plain)) replace(plain,active.base);
        // Reload while the saved pair is still equipped, before active is known.
        else if (job.checked.worn(target.who,plain)) replace(plain,base);
        else if (watch.due && !target.body && own_back(target.who,plain,nullptr)) job.back = true;  // bodyback
        rejoin(target.who,plain);
        const auto s = story_body::inspect(plain);
        if (!complete(plain) || !(job.checked.head_ok(target.who,s.h) && s.u == base.u && s.l == base.l) ||
            !story_ok(target.who,plain) || story_body::foreign_anatomy(target.who,plain)) {
            if (job.back || (watch.due && !target.body)) {
                job.back = true;
                give_back("the outfit is not complete or not the story's");
                return;
            }
            stop();
            next = g_now + 0.5;
            if (preview.body) fail("Waiting for a complete head and body. Pick again when ready.");
            return;
        }
        job.want = plain;
        replace(job.want,job.checked.pair);
        job.checked.join(target.who,job.want);
        job.delivery.start(orig_sorted(job.want));
        if (job.before==job.want) job.delivery.accepted();
    }
    if (job.target != target || !same_actor()) { stop(); return; }
    const auto request = job.delivery.restoring() ? job.checked.id : target;
    if (!resident(request.body)) return;
    if (job.put.st && request_loaded(job.put.req)) {
        Checked fresh;
        if ((!job.delivery.restoring() || request.body) && (!check(request,fresh) || !(fresh.pair.u == job.checked.pair.u && fresh.pair.l == job.checked.pair.l &&
                                      fresh.base.h == job.checked.base.h))) {
            fail("Record changed while loading. Previous choice kept.");
            return;
        }
    }
    if (job.delivery.reading()) {
        const auto actual = capture(job.ped);
        if (!job.delivery.verify(orig_sorted(actual))) {
            if (!job.delivery.restoring() && g_now-job.since >= 1.0 && shortened(actual)) {
                job.checked = job.previous;
                job.want = std::move(job.before);
                job.delivery.start(orig_sorted(job.want),true);
                job.before = actual;
                job.since = g_now;
            }
            return;
        }
        if (job.delivery.restoring()) {
            job.delivery = {};
            changed();
            fail("Incomplete outfit. Previous outfit restored.");
            return;
        }
        active = target.body ? job.checked : Checked{};
        changed();
        if (target.body && target.body != original)
            taken = {target.body, job.checked.pair.u, job.checked.pair.l};  // bodyback: names it if it ever stays on
        if (job.back)
            logf("body back: %s own body is on %s again (upper %08x lower %08x)", target.who == PERSCHAR_JASON ? "Jason's" : "Lucia's",
                 g_subj.on ? "the F5 copy" : "the played one", job.checked.pair.u.h, job.checked.pair.l.h);
        if (!target.body)
            watch.due = false;  // the own body is on (by the re-dress or the own choice's request)
        if (target.body)
            active.receipt = {actual,real_player_ptr(),g_load_over_gen,g_wd_gen,g_cc_marks,g_subj.on,
                              g_subj.on ? job.actor : 0,job.visit};
        if (preview.body) {
            session.observe(true);
            g_cc_note = "Preview ready. Apply to keep it or Cancel to go back.";
        } else {
            kept = active;
            if (!g_subj.on) { played = active; transfer = {}; }
            if (tries && target.body)
                logf("body copy: %s's body is on %s after %d overtaken tries", name(target.body).c_str(), g_subj.on ? "the F5 copy" : "the played one", tries);
            tries = 0;
        }
        stop();
        next = g_now + 0.55;
        return;
    }
    if (!job.put.st) {
        std::string refused;
        if (!job.put.ask(job.want,&refused)) fail("The game refused the outfit. Previous choice kept.");
        return;
    }
    if (!request_loaded(job.put.req) || tw_wait(job.ped)) return;
    // A late completion cannot undo a haircut, outfit change, or a newer
    // selection. Compare every variant before allowing the native call.
    if (capture(job.ped) != job.before || orig_sorted(job.want) != job.delivery.expected() ||
        orig_sorted(coll_items(job.put.coll)) != job.delivery.expected()) {
        if (!preview.body && !job.delivery.restoring() && g_cfg.body_keep) race("Outfit changed or incomplete under the body request");
        else fail("Outfit changed or incomplete. Previous choice kept.");
        return;
    }
    const auto previous = active;
    active = job.checked; // authorize only this validated pair at the story gate
    const int applied = job.put.poll(job.ped,&job.want);
    if (applied != 1) {
        active = previous;
        if (applied < 0) fail("Could not apply this body. Previous choice kept.");
        return;
    }
    job.previous = previous.worn(target.who,job.before) ? previous : Checked{};
    job.since = g_now;
    job.delivery.accepted();
}

std::vector<int> catalog, gaps;
Choice guideFor;
const UnColour* reference = nullptr;
size_t scanned = 0;
void open()
{
    cc_head_pick_end();
    su_prev_back("body presets");
    leave();
    g_cc.page = P_PEOPLE;
    g_cc.sel = g_cc.top = 0;
    g_cc.search.clear();
    catalog.clear();
    gaps.clear();
    reference = nullptr;
    guideFor = {};
    scanned = 0;
    browsing = true;
    if (g_subj.on && g_subj.real_who == g_cc_who)
        visit = {g_cc_who,g_load_over_gen,real_player_ptr(),g_subj.since,current(0)};
}
// Pinned separately so an NPC filter, an empty record cache, or the
// default same-sex filter cannot hide a story character. Search still works.
int lead_rows(CcView& v,int editAction)
{
    const auto query=cc_lower(g_cc.search);
    int count=0;
    for(const auto key:{luciaBody,jasonBody}){
        const auto label=name(key);
        if(!query.empty() && cc_lower(label+" story character player_"+label).find(query)==std::string::npos)continue;
        if(!count++)cc_row(v,2,editAction?"STORY CHARACTERS":"STORY BODIES");
        const bool same=storySex(key)==(g_cc_who==PERSCHAR_JASON?2:1);
        if(editAction)cc_row(v,6,label,editAction,storySex(key),"Edit story character");
        else cc_row(v,6,label,A_BP_PICK,storyRow(key),
            same?"Preview original body":!g_cfg.copy_any_sex?"Requires copy_any_sex=1":"Preview body only. Keep head and outfit.",
            same?(saved.body==original || (!saved.body && !current(0).look)):saved.body==key);
    }
    return count;
}
void rows(CcView& v)
{
    v.preset_who = g_cc_who;
    v.keys = "Type to search   Enter to preview   Apply to keep   Ctrl+Z undo   Esc or F5 close (discard preview)";
    const Choice id = current(0);
    const uint64_t head = id.head ? id.head : id.look;
    const int hue = skin(head);
    const int sex = id.who == PERSCHAR_JASON ? 2 : 1;
    cc_row(v,2,"Body presets");
    cc_row(v,4,"Head: " + name(head) + "    Body: " + name(saved.body ? saved.body : id.look));
    cc_row(v,4,"Keeps your head, hair, makeup, edits and outfit.");
    cc_row(v,4,UN_SKIN.empty() ? "No local measurements. Check neck and adjust skin manually." :
               id.look ? "Colour estimates use the selected head. Check neck fit in preview." :
                          "Colour estimates use the stock torso. Check neck fit in preview.");
    if (preview.body) {
        const int estimate = session.verified() && active.id == preview && id == guideFor ?
                             distance(reference,active.pair) : noEstimate;
        cc_row(v,4,"Preview: " + name(preview.body) + "   " + tone(estimate));
        cc_row(v,0,session.verified() ? "Apply body" : "Loading preview...",A_BP_APPLY,index_of(preview.body),name(preview.body));
        v.rows.back().transaction = session.apply_id();
        cc_row(v,0,"Cancel preview",A_BP_CANCEL);
        v.rows.back().transaction = session.cancel_id();
    }
    cc_row(v,0,"Whole look",A_BP_WHOLE,0,"Choose a head and body together");
    if (!g_cfg.body_meshes || g_bs_on || g_subj.cross || (g_subj.on && g_subj.real_who != id.who)) {
        cc_row(v,4,"Use the played character on their own rig with body meshes enabled.");
        return;
    }
    if (saved.body || id.look) cc_row(v,0,"Restore original body",A_BP_PICK,-1,name(0));
    if (id.look && saved.body) cc_row(v,0,"Return to this look's body",A_BP_BASE,0,name(id.look));
    cc_row(v,3,g_cc.search,A_SEARCH,0,"Search adult bodies by name or skin tag");
    const int leads=lead_rows(v,0);
    const auto& hashes = cc_people_hashes();
    if (!g_wd_slots_done) { cc_row(v,4,"Waiting for the clothing catalog."); return; }
    if (guideFor != id || gaps.size() != hashes.size()) {
        guideFor = id;
        scanned = 0;
        catalog.clear();
        gaps.assign(hashes.size(),noEstimate);
        Checked held;
        reference = nullptr;
        if (check(id,held)) {
            if (id.look) reference = sk_sample(held.base.h,2);
            else if (story_body::own(id.who,held.base)) reference = sk_sample(held.base.u,1);
        }
    }
    if (scanned < hashes.size()) {
        const size_t end = std::min(scanned+8,hashes.size());
        for (; scanned < end; ++scanned) {
            PersonRead r;
            if (!donor(hashes[scanned],sex,r)) continue;
            catalog.push_back(static_cast<int>(scanned));
            gaps[scanned] = distance(reference,story_body::inspect(r.items));
        }
        if (scanned != hashes.size()) { cc_row(v,4,"Checking compatible adults..."); return; }
        if (hue) std::stable_partition(catalog.begin(),catalog.end(),[&](int k){return skin_of(k) == hue;});
        std::stable_sort(catalog.begin(),catalog.end(),[](int a,int b){return gaps[a] < gaps[b];});
    }
    const auto search = cc_lower(g_cc.search);
    int count = 0;
    for (int k : catalog) {
        if (size_t(k) >= hashes.size()) continue;
        const auto& p = g_people[k];
        if (!search.empty() && cc_lower(p.first + " " + p.second + " " + cc_person_tags(k)).find(search) == std::string::npos) continue;
        cc_row(v,6,p.second,A_BP_PICK,k,tone(gaps[k]),saved.body == hashes[k]);
        ++count;
    }
    if (!count && !leads) cc_row(v,4,catalog.empty() ? "No compatible records. Use Read everyone once in Saved characters." : "No matching bodies.");
}
// ---- bodysteal skin match:
// the measured skin colours of the head and the body worn after a copy -> per-zone amounts (g_cc_zone, skin.inc) so the
// body's zones meet the head's tone (skin_match=1) or the head the body's (2). Colours: bare.inc BN_SKIN (0 lower body,
// 1 upper body, 2 head; exact item and state first, then the item in any state), else the optional local UN_SKIN.
struct Rgb {
    int r = 0, g = 0, b = 0;
    bool known = false;
};
Rgb measured(Item it, int zone)
{
    Rgb out;
    for (int pass = 0; pass < 2 && !out.known; ++pass) {
        auto row = std::lower_bound(std::begin(BN_SKIN), std::end(BN_SKIN), it.h, [](const BnColour& c, uint32_t h) { return c.item < h; });
        for (; row != std::end(BN_SKIN) && row->item == it.h; ++row)
            if (row->priority == zone && (pass || row->variant == it.v)) {
                out = {row->r, row->g, row->b, true};
                break;
            }
    }
    if (!out.known)
        if (const UnColour* u = sk_sample(it, zone))
            out = {u->r, u->g, u->b, true};
    return out;
}
int lum(const Rgb& c) { return (3 * c.r + 6 * c.g + c.b) / 10; }
// 12-15 (live test22: "head 66e4bb62 0/0/0 (L 0) ... a colour not measured"): a copied head of a person of the world has
// no row of its own in BN_SKIN, so Copy -> Head never matched. Its owner's own torso stands for it (as the story head's
// does): the Copy face's person record. GUESS T-BB11: a person's head and torso share one tone.
// #114 ("trying to put Mandy's face on Lucia's body the skin matching just looks awful"): the same for a head that came with
// a picked look (Lucia's look, its head from another person, or Jason's) and now sits over another body. Up to 0.41.2 it had
// no tone, so nothing was matched: 13 different heads in seven players' logs, Mandy's in four of them. skin_owner=0: as then.
uint64_t head_owner(uint32_t head)
{
    if (g_wear.face.on())
        for (const auto& p : g_wear.face.pieces)
            if (p.h == head)
                return g_wear.face.model;
    if (!g_cfg.skin_owner)
        return 0;
    const Choice id = current(0);
    for (const uint64_t m : {id.head, id.look}) {
        PersonRead r;
        if (m && person_load(m, r) && story_body::inspect(r.items).h.h == head)
            return m;
    }
    return 0;
}
Rgb head_tone(Item head, bool& by_owner)
{
    by_owner = false;
    Rgb h = measured(head, 2);
    if (h.known)
        return h;
    const uint64_t owner = head_owner(head.h);
    if (!owner)
        return h;
    static uint64_t model = 0;
    static Rgb cached;
    if (model != owner || !cached.known) {  // (their record may be read only later: a miss is not remembered)
        model = owner;
        cached = {};
        PersonRead r;
        if (person_load(model, r))
            if (const auto s = story_body::inspect(r.items); s.u.h)
                cached = measured(s.u, 1);
    }
    by_owner = cached.known;
    return cached;
}
// bodyback calibration (C), GUESS T-BB6 (was T-BS8: gap / 3, sk_neck's own guess). What the code shows: the skin shader
// MULTIPLIES the painted skin by LUT(shifted melanin) / LUT(base) (skin.inc header), so a tone amount scales the colour -
// the match is made on the ratio of the two luminances, not on their difference. The scale: 100 points = SK_DMEL 0.5 =
// "the whole width of the shader's melanin axis" (skin.inc), taken to span the adult skins the game paints (BN_SKIN upper
// bodies, 156 measured: 1st..99th percentile L 58..169; tests/bodyback.py derives it again from the table) ->
// 100 / ln(169/58) = 93 points per unit of ln(L ratio). For the reference pair (L 129 head-side, 149 body) 13 points where
// gap / 3 gave 6. Unproven: that the axis spans exactly the painted range (the LUT is not read offline). A gap of 8 or
// less is left alone (measured medians), capped at 60; modmee.ini skin_match_gain (percent) scales it by hand.
constexpr double SKIN_PER_LN = 93.0;
int points(const Rgb& from, const Rgb& to)
{
    if (!from.known || !to.known)
        return 0;
    const int a = lum(from), b = lum(to);
    if (std::abs(a - b) <= 8)
        return 0;
    const double ratio = static_cast<double>(std::max(a, 1)) / std::max(b, 1);
    const double p = SKIN_PER_LN * std::clamp(g_cfg.skin_match_gain, 0, 300) / 100.0 * std::log(ratio);
    return std::clamp(static_cast<int>(std::lround(p)), -60, 60);
}
// mode 1 body to head, 2 head to body (the upper body's tone, else the lower's), 0 off; out: head, upper, lower
void amounts(int mode, const Rgb& head, const Rgb& upper, const Rgb& lower, int (&out)[3])
{
    out[0] = out[1] = out[2] = 0;
    if (mode == 1) {
        out[1] = points(upper, head);
        out[2] = points(lower, head);
    } else if (mode == 2)
        out[0] = points(head, upper.known ? upper : lower);
}
// the head, the upper and the lower body worn after the copy, from the records (the F5 copy is not dressed yet): the head
// of a Copy face, else the look's (its head-from), else the story head (unmeasured: its own torso stands for it, as
// sk_neck does); the body of the saved choice's person, else the look's or the story body
bool parts_now(Item& head, Item& upper, Item& lower, bool& story_head)
{
    const uint32_t who = g_cc_who;
    if (who != PERSCHAR_LUCIA && who != PERSCHAR_JASON)
        return false;
    const bool j = who == PERSCHAR_JASON;
    Items native;
    auto fill = [&](const auto& parts) {
        for (const auto& p : parts) native.push_back({p.h, p.variant});
    };
    if (j) fill(story_body::jason); else fill(story_body::lucia);
    const Choice id = current(0);
    const Items& source = !id.look ? native : j ? g_ol.items : g_src_items;
    const auto base = story_body::inspect(source);
    head = base.h;
    if (id.head) {
        PersonRead h;
        if (person_load(id.head, h))
            if (const auto s = story_body::inspect(h.items); s.h.h)
                head = s.h;
    }
    if (const auto& f = g_wear.face; f.on())
        for (size_t i = 0; i < f.pieces.size() && i < f.places.size(); ++i)
            if (f.places[i] == facecopy::P_HEAD)
                head = f.pieces[i];
    upper = base.u, lower = base.l;
    if (saved.body && saved.who == who && saved.body != original) {
        PersonRead b;
        if (person_load(saved.body, b)) {
            complete_look_legs(saved.body, b.items);
            const auto s = story_body::inspect(b.items);
            if (s.u.h) upper = s.u;
            if (s.l.h) lower = s.l;
        }
    } else if (saved.body == original) {
        const auto s = story_body::inspect(native);
        upper = s.u, lower = s.l;
    }
    const Item nativeHead{j ? 0x1ffa54dcu : 0x144e6ee3u, story_body::base};
    story_head = head.h == nativeHead.h;
    return head.h && upper.h;
}
// Sets g_cc_zone for the head and body worn now (one Undo step with the copy that called it). The note for the editor.
std::string match_skin(const char* why)
{
    int z[3] = {0, 0, 0};
    Item head{}, upper{}, lower{};
    bool story_head = false;
    const int mode = std::clamp(g_cfg.skin_match, 0, 2);
    std::string note;
    const bool have = mode && parts_now(head, upper, lower, story_head);
    if (have && story_head && upper.h == native_of(g_cc_who, story_body::upper).h && lower.h == native_of(g_cc_who, story_body::lower).h) {
        // 12-15 (live test23: "own head back ... lower body -9"): her own head over her own body is one person - nothing to match
        logf("skin match: %s - the story head over the story body: one person's, no match", why);
    } else if (have) {
        const bool j = g_cc_who == PERSCHAR_JASON;
        bool by_owner = false;
        const Rgb h = story_head ? measured({j ? 0xb9bab173u : 0x492eee75u, story_body::base}, 1) : head_tone(head, by_owner);
        const Rgb u = measured(upper, 1), l = measured(lower, 0);
        amounts(mode, h, u, l, z);
        logf("skin match: %s - mode %d (%s); head %08x %s%d/%d/%d (L %d), upper %08x %d/%d/%d (L %d), lower %08x %d/%d/%d (L %d)%s"
             " -> head %+d, upper body %+d, lower body %+d", why, mode, mode == 1 ? "the body to the head" : "the head to the body",
             head.h, story_head ? "(its own torso) " : by_owner ? "(its owner's torso) " : "", h.r, h.g, h.b, lum(h), upper.h, u.r, u.g, u.b, lum(u), lower.h, l.r, l.g, l.b, lum(l),
             h.known && u.known ? "" : " (a colour not measured: that zone left alone)", z[0], z[1], z[2]);
        if (!h.known || (!u.known && !l.known))
            note = "Skin: this head or body is not measured - no match for it.";
        else if (!z[0] && !z[1] && !z[2])
            note = "Skin: the head and body tones are close already.";
        else
            note = mode == 1 ? "Skin: the body's tone is moved to meet the head's." : "Skin: the head's tone is moved to meet the body's.";
    } else
        logf("skin match: %s - %s", why, mode ? "nothing to match (no head or body known)" : "off (skin_match=0): the per-zone tone cleared");
    const bool changed = z[0] != g_cc_zone[0] || z[1] != g_cc_zone[1] || z[2] != g_cc_zone[2];
    std::copy(std::begin(z), std::end(z), g_cc_zone);
    if (changed)
        cc_touch();
    return note;
}
// bodyback (2): the skin match from the head and body WORN (the played one in the world, the copy in F5), at an outfit
// event once the outfit settled (watch_worn) - so a mismatched pair that got there any way (a body that stayed on, an older
// save, a hot-swap reload, a look + wardrobe) is matched too, not only right after a Copy press. Head and body one person's
// (the story head over the story body, or the look's own head and body with no body chosen): no match, the zones cleared.
// Otherwise as match_skin, from the worn pieces (the story head: its own torso stands for it). skin_match=0: the zones stay
// as the row left them. Saved with the character (cc_touch -> skinzone), logged every time with why.
std::string wornNote;  // the Copy page's Skin line: what the last worn match did
void match_worn(uint32_t who, const story_body::Seen& s, const char* why)
{
    const int mode = std::clamp(g_cfg.skin_match, 0, 2);
    if (!mode || !s.h.h || !s.u.h)
        return;
    const bool j = who == PERSCHAR_JASON;
    const Item nh{j ? 0x1ffa54dcu : 0x144e6ee3u, story_body::base};
    const Item nu = native_of(who, story_body::upper), nl = native_of(who, story_body::lower);
    bool one = s.h.h == nh.h && s.u == nu && s.l == nl;
    const char* pair = "the story head over the story body";
    if (!one && !saved.body && current(0).look) {
        Checked c;
        if (check(current(0), c) && s.h == c.base.h && s.u == c.base.u && s.l == c.base.l)
            one = true, pair = "the look's own head and body";
    }
    int z[3] = {0, 0, 0};
    if (one) {
        logf("skin match: %s - %s (head %08x, upper %08x, lower %08x): one person's, no match%s", why, pair, s.h.h, s.u.h, s.l.h,
             g_cc_zone[0] || g_cc_zone[1] || g_cc_zone[2] ? " - the per-zone tone cleared" : "");
        wornNote.clear();
    } else {
        const bool story_head = s.h.h == nh.h;
        bool by_owner = false;
        const Rgb h = story_head ? measured(nu, 1) : head_tone(s.h, by_owner);
        const Rgb u = measured(s.u, 1), l = s.l.h ? measured(s.l, 0) : Rgb{};
        amounts(mode, h, u, l, z);
        logf("skin match: %s - mode %d (%s), gain %d %%; head %08x %s%d/%d/%d (L %d), upper %08x %d/%d/%d (L %d), lower %08x "
             "%d/%d/%d (L %d)%s -> head %+d, upper body %+d, lower body %+d (was %+d %+d %+d)", why, mode,
             mode == 1 ? "the body to the head" : "the head to the body", g_cfg.skin_match_gain, s.h.h, story_head ? "(its own torso) " : by_owner ? "(its owner's torso) " : "",
             h.r, h.g, h.b, lum(h), s.u.h, u.r, u.g, u.b, lum(u), s.l.h, l.r, l.g, l.b, lum(l),
             h.known && u.known ? "" : " (a colour not measured: that zone left alone)", z[0], z[1], z[2], g_cc_zone[0], g_cc_zone[1], g_cc_zone[2]);
        wornNote = !h.known || (!u.known && !l.known) ? "Skin: the head or body worn now is not measured - no match for it."
                   : !z[0] && !z[1] && !z[2]           ? "Skin: the head and body worn now are close in tone - no shift needed."
                                                       : "Skin: matched to the head and body worn now.";
    }
    const bool changed = z[0] != g_cc_zone[0] || z[1] != g_cc_zone[1] || z[2] != g_cc_zone[2];
    std::copy(std::begin(z), std::end(z), g_cc_zone);
    if (changed)
        cc_touch();
}
// bodyback: what the ped wears now, for the "copy modes: at the open / close" line - read from the ped, never assumed from
// the record; a body that is not the one chosen is said so
std::string worn_line()
{
    const uint32_t who = g_cc_who;
    if (who != PERSCHAR_LUCIA && who != PERSCHAR_JASON)
        return {};
    const auto ped = player_ped();
    if (!ped.valid() || !exists(ped))
        return "; worn: not readable now";
    Items worn = capture(ped);
    const auto s = story_body::inspect(worn);
    char b[200];
    snprintf(b, sizeof b, "; worn by %s: body %s (upper %08x lower %08x)", g_subj.on ? "the F5 copy" : "the played one",
             whose(who, s).c_str(), s.u.h, s.l.h);
    std::string out = b;
    if (own_back(who, worn, nullptr))
        out += " - NOT the body chosen (" + std::string(who == PERSCHAR_JASON ? "his" : "her") + " own): put right at the next outfit event";
    else if (saved.body && saved.body != original && saved.who == who && kept.id == saved && s.u.h && !(s.u == kept.pair.u))
        out += " - not the chosen body (" + name(saved.body) + "'s) yet";
    return out;
}
// A person's height as the size slider holds it, 0 when it was never read.
float size_read(const PersonRead& r)
{
    return std::isfinite(r.frame) && r.frame > 0 ? std::clamp(r.frame, CC_MIN_SIZE, CC_MAX_SIZE) : 0.f;
}
// The size a copied body brings, 0 for none: a person of the other sex brings theirs with body_align, anyone with
// copy_height ("Their height too", from pull request #59).
float size_of(uint64_t m, const PersonRead& r)
{
    return g_cfg.copy_height || (cross_of(m) && g_cfg.body_align) ? size_read(r) : 0.f;
}
bool size_is(float size) { return size > 0 && g_cc_size > 0 && std::fabs(g_cc_size - size) < 1e-4f; }
// "Their height too" switched on or off. With a person's body on, their height goes on at once, or comes off again where it
// is still theirs (one Undo step). True: the size changed. `who`: whose body is on (empty: nobody's), `read`: whether their
// height is known.
bool height_switch(bool on, std::string& who, bool& read)
{
    g_cfg.copy_height = on;
    const uint64_t m = saved.who == g_cc_who ? saved.body : 0;
    PersonRead r;
    read = false;
    if (!m || m == original || storySex(m) || !person_load(m, r))
        return false;
    who = name(m);
    read = size_read(r) > 0;
    const float want = size_of(m, r);  // (off: a body of the other sex keeps the size body_align gave it)
    if (on ? want <= 0 || size_is(want) : want > 0 || !size_is(size_read(r)))  // (off only takes theirs off, never puts it on)
        return false;
    cc_mark(0x5B10);
    g_cc_size = want;
    cc_touch();
    return true;
}
// bodysteal: the body controls a Copy -> Body wrote come off with "own body" (those still at that person's values) - the
// record read again, so it works after a restart too; the size their body brought (size_of) too
void own_shape(uint64_t m)
{
    if (!m || m == original || storySex(m))
        return;
    PersonRead r;
    if (!person_load(m, r))
        return;
    int n = 0;
    for (const auto& [id, v] : shape_for(m, r.dofs)) {
        const auto it = g_cc_over.find(id);
        if (it != g_cc_over.end() && std::fabs(it->second - std::clamp(v, CC_MIN_CTL, CC_MAX_CTL)) < 1e-4f)
            g_cc_over.erase(it), ++n;
    }
    const bool sized = size_is(size_of(m, r));
    if (sized)
        g_cc_size = 0;
    if (n || sized)
        cc_touch();
    logf("body copy: %s's body controls off with the own body (%d of them%s)", name(m).c_str(), n, sized ? ", and their size" : "");
}
void commit(Choice id)
{
    g_cc_undo_key = 0; // individual body changes never merge as a slider drag
    cc_mark(-31);
    select(id);
    transfer = {real_player_ptr(),g_load_over_gen,id};
    cc_touch();
    g_cc_note = "Body selected. Ctrl+Z to undo.";
}
// copy modes (12-15): the People page's Body chip - a person's body straight from their row (no preview list), checked
// as a pick of the list is (donor: the adults-only record, a complete body, no story character's parts; check: the head
// and look worn now). One Undo step (commit); the tick puts it on the F5 copy, the close on the played one.
std::string take(uint64_t m, const std::string& who)
{
    if (cc_people_edit() || (g_cc_who != PERSCHAR_LUCIA && g_cc_who != PERSCHAR_JASON))
        return "A body goes onto Lucia and Jason only.";
    if (!g_cfg.body_meshes)
        return "Copying a body needs body meshes (modmee.ini body_meshes=1).";
    if (g_bs_on || g_subj.cross || (g_subj.on && g_subj.real_who != g_cc_who))
        return "A body is copied onto the played character on their own rig only (not a swapped body).";
    const int sex = g_cc_who == PERSCHAR_JASON ? 2 : 1;
    const int theirs = wd_sex_of_model(m);
    if (theirs && theirs != sex && !g_cfg.copy_any_sex)
        return who + (theirs == 2 ? " is a man" : " is a woman") + ": that body is made for another rig. Pick someone of the same sex. Nothing changed.";
    PersonRead b;
    if (!donor(m, sex, b))
        return "No complete adult body record of " + who + " that fits. Use 'Read everyone once' on Saved characters. Nothing changed.";
    const Choice id = current(m);
    Checked fresh;
    if (!check(id, fresh))
        return who + "'s body does not fit the head and look worn now. Nothing changed.";
    if (saved == id)
        return (g_cc_who == PERSCHAR_JASON ? "Jason" : "Lucia") + std::string(" has ") + who + "'s body already.";
    commit(id);
    return {};
}
std::string take_own()  // copy modes: the Body chip's own row - the body of the look worn (or the character's own) back
{
    if (cc_people_edit() || (g_cc_who != PERSCHAR_LUCIA && g_cc_who != PERSCHAR_JASON))
        return "A body goes onto Lucia and Jason only.";
    if (!saved.body)
        return std::string(g_cc_who == PERSCHAR_JASON ? "Jason has his" : "Lucia has her") + " own body already.";
    commit({});
    return {};
}
void press(int act, int k)
{
    if (cc_people_edit() || (g_cc_who != PERSCHAR_LUCIA && g_cc_who != PERSCHAR_JASON)) return;
    if (act == A_BP_OPEN) { open(); return; }
    const auto lead=act==A_BP_PICK?storyKey(k):0;
    if(lead && g_cc.open && g_cc.page==P_PEOPLE){
        if(storySex(lead)!=(g_cc_who==PERSCHAR_JASON?2:1) && !g_cfg.copy_any_sex){
            g_cc_note="Cross-body preview needs copy_any_sex=1 in modmee.ini.";
            return;
        }
        if(!browsing)open();
    }
    if (!browsing || g_cc.page != P_PEOPLE) return;
    g_cc.sel = g_cc.top = 0;
    if (act == A_BP_WHOLE) { leave(); g_cc.search.clear(); return; }
    if (act == A_BP_CANCEL) { cancel(); g_cc_note = "Preview cancelled."; return; }
    if (!g_subj.on || !visit.same() || !ready()) {
        g_cc_note = "Wait for the played character's F5 copy and current outfit to finish loading.";
        return;
    }
    if (act == A_BP_BASE && saved.body && current(0).look) { commit({}); return; }
    if (act == A_BP_APPLY) {
        Checked fresh;
        if (!session.verified() || !preview.body || k != index_of(preview.body)) return;
        if (!session.current(preview_owner()) || !g_cc.open || preview != current(preview.body) ||
            active.id != preview || !check(preview,fresh) ||
            !(fresh.pair.u == active.pair.u && fresh.pair.l == active.pair.l && fresh.base.h == active.base.h) ||
            !active.worn(g_cc_who,capture(player_ped()))) {
            fail("Preview changed. Pick the body again.");
            return;
        }
        const bool native = preview.body == original && !preview.look;
        kept = native ? Checked{} : active;
        commit(native ? Choice{} : preview);
        if (native) active = {};
        return;
    }
    if (act != A_BP_PICK || (k < -1 && !lead)) return;
    if (k >= 0 && (size_t(k) >= cc_people_hashes().size() || std::find(catalog.begin(),catalog.end(),k) == catalog.end())) return;
    cancel();
    session.begin(preview_owner());
    const auto choice=lead && storySex(lead)!=(g_cc_who==PERSCHAR_JASON?2:1) ? lead : original;
    preview = current(k < 0 ? choice : cc_people_hashes()[k]);
    g_cc_note = "Loading " + name(preview.body) + ". Your saved body is unchanged.";
}
} // namespace body_preset

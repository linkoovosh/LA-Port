// Copy face (12-13), the editor's side: the "Copy face" buttons (Someone's look: every person and the nearest one; Saved
// characters: every one with a face to give), the preview with Keep / Cancel, "Restore original face", Undo / Redo.
// The face itself: face_copy.inc (what a face is, the file lines), face_pick.inc (a donor's face pieces, the view under
// a face), wear.inc (WearSet::face, laid on by wd_merge through wd_face_on), wear_ui.inc (the adults-only check, the
// donor's model held in memory, resting while a whole look is on), story_repair.inc (story_ok asks fc_story_ok below).
//
// Only Lucia and Jason, on their own bodies (a person of the world never gets one: their sets are read and written without
// it, and the press is refused while one is in the editor). Only a face of the same sex as the body (the head and neck rig
// differ), only an adult's, never a story character's.
bool cc_face_wait();  // (below)
using FcSliders = std::vector<std::pair<std::string, float>>;
#include "appearance_session.hpp"
#include "core/equipment.hpp"
appearance::Owner fc_owner() {
    return {player_ptr(), g_cc_who, g_load_over_gen, g_subj.on ? g_subj.since : 0, g_subj.on};
}
struct FcPending {
    appearance::VerifiedPreview session;
    facecopy::Face draft;
    std::vector<float> sliders;
    bool cross = false;
    int page = 0, sel = -1;  // where it was begun (and the row: Cancel goes back to it)
    bool focus = false;      // the next view puts the choice on Keep
    bool subj_changed = false;
    std::string name;
    std::unique_ptr<CcSnap> pre;  // before the preview: Cancel puts the face and the face sliders back; Keep makes it the Undo step
} g_fc;
bool fc_pending() { return g_fc.session.cancel_id() != 0; }
struct FcDonor {
    facecopy::Face face;  // off: the character's own face (a saved character of their own look: only its face shape)
    FcSliders sliders;    // the face sliders that come with it (none for a person of the world: their face as they have it)
    int sex = 0, skin = 0;
    std::string title;    // shown: "Andy", "Character 3 - Andy"
};
std::string fc_who() { return g_cc_who == PERSCHAR_JASON ? "Jason" : "Lucia"; }
FcSliders fc_sliders_now()
{
    FcSliders v;
    for (int c = 0; c < FS_N; ++c)
        if (facecopy::copy_key(FS_CTLS[c].key) && g_fs_v[c] != 0)
            v.emplace_back(FS_CTLS[c].key, g_fs_v[c]);
    return v;
}
// the face sliders as in v (the rest of the face's at 0); neck untouched. head_bones=1: the head size, ear and teeth sliders
// as well (facecopy::head_key) - the character's own rest under a copied head and come back with the own head. restore:
// v is a copy's "before" - the head's sliders are put back only when it holds them (FC_HEAD_MARK: a copy made with
// head_bones=1; a face copied by an older build left them on the character, so they stay as they are)
constexpr const char* FC_HEAD_MARK = "head_";
void fc_sliders_put(const FcSliders& v, bool restore = false)
{
    const bool head = restore ? std::any_of(v.begin(), v.end(), [](const auto& x) { return x.first == FC_HEAD_MARK; }) : facecopy::g_head_keys;
    for (int c = 0; c < FS_N; ++c)
        if (facecopy::face_key(FS_CTLS[c].key) || (head && facecopy::head_key(FS_CTLS[c].key)))
            g_fs_v[c] = 0;
    for (const auto& [k, x] : v)
        if (const int c = fs_find(k); c >= 0 && (facecopy::face_key(FS_CTLS[c].key) || facecopy::head_key(FS_CTLS[c].key)) && std::isfinite(x))
            g_fs_v[c] = std::clamp(x, FS_CTLS[c].lo, FS_CTLS[c].hi);
    g_fs_dirty = true;
}
// a model of the people list: its index, -1 not on it
int fc_person_index(uint64_t m)
{
    const auto& hashes = cc_people_hashes();
    for (size_t i = 0; i < hashes.size() && i < g_people.size(); ++i)
        if (hashes[i] == m)
            return static_cast<int>(i);
    return -1;
}
void fc_tags(uint64_t m, FcDonor& d)
{
    if (const int i = fc_person_index(m); i >= 0) {
        const PTag* t = cc_tag(g_people[i].first);
        d.sex = cc_sex(g_people[i].first, t);
        d.skin = t ? t->skin : 0;
    }
}
// "" when a face can be copied onto the one in the editor now, else why
std::string fc_why_not_here()
{
    if (g_pe.on)
        return "Copy face is for Lucia and Jason. A person of the world keeps their own face.";
    if (g_cc_who != PERSCHAR_LUCIA && g_cc_who != PERSCHAR_JASON)
        return "Copy face works on Lucia and Jason only.";
    if (g_cc.cmp)
        return "Let go of Compare first.";
    if (g_cc_head_pick)
        return "Finish or cancel the experimental head pick first.";
    if (!g_wd_slots_done || ol_busy() || g_bc_want.load() != -1 || full_pending(g_cc_who))
        return "Still loading the look. Try again in a moment.";
    if (cc_look_now() != -1 && !fc_on_looks())
        return fc_who() + " is wearing another person's whole look. Copy face goes on " + fc_who() + "'s own body: choose '" + fc_who() +
               "'s own look' first, then Copy face.";
    if (cc_face_wait())
        return g_cc_note;
    return {};
}
// A person of Someone's look (a row of the list, or the nearest one)
std::string fc_person_donor(const CcRow& r, FcDonor& d)
{
    PersonRead donor;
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
        if (!person_known(donor.model)) {  // their record: the face is checked through it from now on (and after a restart)
            person_save({donor.model, src_stature(p), frame_of(p), donor.items, {}, false, equipped_outfit(person)});
            fc_checked_forget(donor.model);
        }
        const int i = fc_person_index(donor.model);
        d.title = i >= 0 ? g_people[i].second : "the nearest person";
    } else if (r.act == A_PERSON && r.arg >= 0 && static_cast<size_t>(r.arg) < g_people.size()) {
        const uint64_t m = vise::game::model_hash64(g_people[r.arg].first.c_str());
        if (!m || model_child(m))
            return "Only adults' faces can be copied.";
        std::string why;
        if (!person_load(m, donor, &why))
            return why.empty() ? "No checked record of " + g_people[r.arg].second + " yet. Use 'Read everyone once' on Saved characters, then Copy face again."
                               : g_people[r.arg].second + "'s face cannot be copied: " + why + ".";
        d.title = g_people[r.arg].second;
    } else
        return "Choose a person first.";
    fc_tags(donor.model, d);
    if (const std::string why = facecopy::pick(g_cc_who, donor.items, &story_body::place, d.face); !why.empty())
        return d.title + ": " + why + ". Nothing changed.";
    d.face.model = donor.model;
    d.face.name = d.title;
    d.sliders.clear();  // a person of the world has no sliders: their face as they have it
    return {};
}
// A saved character of the one in the editor: its copied face, else the face of the person whose look (or experimental
// head) it wears, else its own face's shape (the face sliders alone, on the character's own face)
std::string fc_slot_donor(int n, FcDonor& d)
{
    FILE* f = _wfopen(cc_slot_file(n).c_str(), L"rb");
    if (!f)
        return "That saved character is gone.";
    modmee::Document document;
    if (!document.read(f,WD_N)) return "Incomplete saved character. Nothing changed.";
    facecopy::Face own, alt;
    std::string look, head, custom;
    for (const auto& note:document.comments)
        if (custom.empty()) custom=ix::saved_name(ix::trim(note));
    for (const auto& row:document.lines) {
        const char* line=row.c_str();
        char key[40] = {};
        float v = 0;
        if (facecopy::read_line(line, own)) {
        } else if (line[0] == 'x' && facecopy::read_line(line + 1, alt)) {
        } else if (!strncmp(line, "look ", 5))
            look = trim(line + 5);
        else if (!strncmp(line, "headfrom ", 9))
            head = trim(line + 9);
        else if (sscanf(line, "face %39s %f", key, &v) == 2 && facecopy::copy_key(key) && std::isfinite(v) && v != 0 && d.sliders.size() < 64)
            d.sliders.emplace_back(key, v);
    }
    if (look == "*mandy")
        look = "cs_mandy";
    const std::string base = custom.empty() ? "Character " + std::to_string(n) : custom;
    const facecopy::Face& saved = g_wear_cross ? alt : own;
    if (saved.on()) {
        d.face = saved;
        d.face.before.clear();
        d.title = saved.name.empty() ? base : saved.name;
        d.face.name = d.title;
        fc_tags(saved.model, d);
        return {};
    }
    const std::string person = !head.empty() ? head : look == "?" ? std::string() : look;
    if (!person.empty()) {
        const uint64_t m = vise::game::model_hash64(person.c_str());
        if (!m || model_child(m))
            return "Only adults' faces can be copied.";
        PersonRead r;
        std::string why;
        const int i = fc_person_index(m);
        const std::string nm = i >= 0 ? g_people[i].second : person;
        if (!person_load(m, r, &why))
            return why.empty() ? "No checked record of " + nm + " (whose face " + base + " has) yet. Use 'Read everyone once', then Copy face again."
                               : nm + "'s face cannot be copied: " + why + ".";
        if (const std::string w = facecopy::pick(g_cc_who, r.items, &story_body::place, d.face); !w.empty())
            return base + ": " + w + ". Nothing changed.";
        d.face.model = m;
        d.title = base == nm ? nm : base + " (" + nm + ")";
        d.face.name = d.title;
        fc_tags(m, d);
        return {};
    }
    if (d.sliders.empty())
        return base + " has " + fc_who() + "'s own face with no face shaping: there is no face to copy from it.";
    d.face = {};  // the character's own face, with this one's face shape
    d.title = base;
    return {};
}
// The set's revision moves with the face. A face changes neither clothes nor style: an outfit or style chosen again earlier
// in this visit (Try on, a saved outfit or character) stays chosen again, so the F5 close still puts it on.
void fc_next_gen()
{
    const bool outfit = pick_stays(g_outfit_pick), style = pick_stays(g_style_pick);
    ++g_wd_gen;
    if (outfit) g_outfit_pick.revision = g_wd_gen;
    if (style) g_style_pick.revision = g_wd_gen;
}
// the preview: the face on now (in the editor's picture), Keep or Cancel
void fc_begin(FcDonor d)
{
    const std::string who = fc_who();
    if (const std::string why = fc_why_not_here(); !why.empty()) {
        g_cc_note = why;
        return;
    }
    if (d.face.on()) {
        const int body = wd_body_sex();
        if (!d.sex) {
            g_cc_note = "Cannot tell whether " + d.title + " is a woman or a man, so their face is not put on " + who + " (a face is made for one head and neck rig). Nothing changed.";
            return;
        }
        if (!body || d.sex != body) {
            g_cc_note = d.title + (d.sex == 2 ? " is a man" : " is a woman") + ": that face is made for another head and neck rig than " + who +
                        "'s body. Pick someone of the same sex. Nothing changed.";
            logf("copy face: %s refused - sex %d on a body of sex %d", d.title.c_str(), d.sex, body);
            return;
        }
        std::string why;
        fc_checked_forget(d.face.model);  // read anew: a record may have changed since
        if (!fc_checked(d.face, &why)) {
            g_cc_note = "Cannot copy " + d.title + "'s face: " + why + ". Nothing changed.";
            return;
        }
        if (g_wear.face.on() && g_wear.face.model == d.face.model && g_wear.face.pieces == d.face.pieces && fc_sliders_now() == d.sliders) {
            g_cc_note = who + " has " + d.title + "'s face already.";
            return;
        }
    } else if (!g_wear.face.on() && fc_sliders_now() == d.sliders) {
        g_cc_note = who + " has this face already.";
        return;
    }
    if (fc_pending())
        fc_cancel("another face");  // one preview at a time
    su_prev_back("copy face");
    su_surprise_cancel();
    lc_cancel();
    g_fc.pre = std::make_unique<CcSnap>(cc_snap_take());
    g_fc.subj_changed = g_wd_changed_in_subj;
    facecopy::Face nf = d.face;
    if (nf.on()) {
        nf.before = g_wear.face.on() ? g_wear.face.before : fc_sliders_now();  // Restore: the face shape from before the first copy
        if (!g_wear.face.on() && facecopy::g_head_keys)
            nf.before.emplace_back(FC_HEAD_MARK, 0.f);  // head_bones: the head's sliders in it too (put back by Restore)
    }
    else
        nf = {};
    g_wear.face = nf;
    fc_sliders_put(d.sliders);
    fc_next_gen();
    g_wd_changed_in_subj = true;
    g_fc.session.begin(fc_owner());
    g_fc.draft = g_wear.face;
    g_fc.sliders.assign(g_fs_v, g_fs_v + FS_N);
    g_fc.cross = g_wear_cross;
    g_fc.page = g_cc.page;
    g_fc.sel = g_cc.sel;
    g_fc.focus = true;
    g_fc.name = d.title;
    std::string note = nf.on() ? "Previewing " + d.title + "'s face on " + who + ". Enter or A keeps it, Esc or B cancels."
                               : "Previewing " + who + "'s own face with " + d.title + "'s face shape. Enter or A keeps it, Esc or B cancels.";
    note += " Hair, brows, make-up, skin, body and clothes stay " + who + "'s.";
    int bsex = 0, bskin = 0;
    cc_body_tags(bsex, bskin);
    if (nf.on() && d.skin && bskin && d.skin != bskin)
        note += " Their head has its own skin tone: the neck may show a seam.";
    else if (nf.on())
        note += " Their head brings its own skin; if the neck shows a seam, Cancel.";
    g_cc_note = note;
    logf("copy face: preview of %s on %s (model %016llx, %zu pieces, %zu face sliders)", d.title.c_str(), who.c_str(),
         static_cast<unsigned long long>(nf.model), nf.pieces.size(), d.sliders.size());
}
appearance::FaceEffect fc_decide(appearance::FaceAction action) {
    const bool moved = g_fc.cross != g_wear_cross;
    const auto& set = moved ? g_wear_alt : g_wear;
    return appearance::face_action(action, g_fc.session.snapshot(), fc_owner(), g_pe.on, moved,
                                   g_cc.open && g_cc.page == g_fc.page,
                                   g_fc.pre && set.face == g_fc.draft);
}
bool fc_same_place() {
    return fc_pending() && fc_decide(appearance::FaceAction::Check) == appearance::FaceEffect::Continue;
}
void fc_cancel(const char* why, bool said)
{
    if (!fc_pending()) return;
    const auto result = fc_decide(appearance::FaceAction::Cancel);
    const bool same = result == appearance::FaceEffect::Restore;
    const bool moved = result == appearance::FaceEffect::RestoreOtherSet;
    if (same || moved) {
        (same ? g_wear : g_wear_alt).face = g_fc.pre->fc;
        bool newer = false;
        for (int c = 0; c < FS_N && c < static_cast<int>(g_fc.pre->fs.size()); ++c) {
            if (g_fc.sliders[c] == g_fc.pre->fs[c]) continue;
            if (g_fs_v[c] == g_fc.sliders[c]) g_fs_v[c] = g_fc.pre->fs[c];
            else newer = true;
        }
        g_fs_dirty = true;
        fc_next_gen();
        if (same && !newer) g_wd_changed_in_subj = g_fc.subj_changed;
    }
    if (said && same) {
        g_cc.sel = g_fc.sel;
        g_cc_note = "Cancelled the face preview.";
    }
    logf("copy face: preview of %s cancelled (%s)%s", g_fc.name.c_str(), why, same ? "" : moved ? " - given back to the set it was put on" : " - superseded: nothing to give back");
    g_fc = FcPending{};
}
// head_bones (12-15): what a head copy does besides the head, said when it is kept (copy modes' Head) - the own head size,
// ear and teeth sliders that rest under it (back with the own head) and the teeth (Auto of the Face page's Teeth group;
// head_teeth=1: their own teeth piece too). "" with head_bones=0. Before fc_keep (the preview's snapshot).
std::string fc_head_bones_note(const std::string& his)
{
    if (!facecopy::g_head_keys || !fc_pending() || !g_fc.pre || !g_wear.face.on())
        return {};
    int rested = 0;
    for (int c = 0; c < FS_N && c < static_cast<int>(g_fc.pre->fs.size()); ++c)
        rested += facecopy::head_key(FS_CTLS[c].key) && g_fc.pre->fs[c] != 0 && g_fs_v[c] == 0;
    const auto& pl = g_wear.face.places;
    const bool teeth = std::find(pl.begin(), pl.end(), facecopy::P_TEETH) != pl.end();
    logf("head bones: %s's head on %s - %d of %s own head size, ear and teeth sliders rest under it (back with the own head)%s; the teeth fit "
         "follows once the head is in memory",
         g_fc.name.c_str(), fc_who().c_str(), rested, his.c_str(), teeth ? ", their own teeth piece with it (head_teeth=1)" : "");
    return std::string(" The teeth go into their mouth (Face page, Teeth: Auto)") + (teeth ? ", their own teeth with it" : "") +
           (rested ? "; " + his + " head size, ear and teeth sliders rest under it" : "") + ".";
}
bool fc_observe()
{
    const auto& face=g_fc.draft;
    // A shape-only slot has no donor pieces. Its sliders are local edits.
    const bool seen=!face.on() || (wd_face_ready(face) &&
        modmee::face_present(face,capture(player_ped()),&story_body::place));
    g_fc.session.observe(seen && g_fc.session.current(fc_owner()));
    return g_fc.session.verified();
}
void fc_keep(uint64_t ticket=0)
{
    if (!fc_pending())
        return;
    if (fc_decide(appearance::FaceAction::Keep) != appearance::FaceEffect::Commit) {
        fc_cancel("kept on another character", false);
        return;
    }
    if (!fc_observe() || (ticket && ticket!=g_fc.session.apply_id())) {
        g_cc_note = "Waiting for the selected face. Keep when it is ready.";
        return;
    }
    g_cc_undo.push_back(std::move(*g_fc.pre));  // one Undo step: the face and face shape from before
    if (g_cc_undo.size() > 60)
        g_cc_undo.erase(g_cc_undo.begin());
    g_cc_redo.clear();
    g_cc_undo_key = 0;
    const std::string name = g_fc.name;
    const bool face = g_wear.face.on();
    g_fc = FcPending{};
    cc_touch();
    g_cc_note = face ? "Kept " + name + "'s face. 'Restore original face' or Undo (Ctrl+Z) takes it off again."
                     : "Kept " + name + "'s face shape on " + fc_who() + "'s own face. Undo (Ctrl+Z) goes back.";
    logf("copy face: %s kept on %s", name.c_str(), fc_who().c_str());
}
void fc_restore()
{
    if (fc_pending()) {
        fc_cancel("restore", true);
        return;
    }
    if (g_pe.on || (g_cc_who != PERSCHAR_LUCIA && g_cc_who != PERSCHAR_JASON))
        return;
    if (!g_wear.face.on()) {
        g_cc_note = fc_who() + " has their own face already.";
        return;
    }
    su_prev_back("restore original face");
    cc_mark(A_FC_RESTORE * 4096 + 1);
    const facecopy::Face was = g_wear.face;
    g_wear.face = {};
    fc_sliders_put(was.before, true);
    fc_next_gen();
    g_wd_changed_in_subj = true;
    cc_touch();
    g_cc_note = fc_who() + "'s own face is back, with the face shape from before " + was.name + "'s. Undo puts " + was.name + "'s face back.";
    logf("copy face: %s's face off %s - the original face back", was.name.c_str(), fc_who().c_str());
}
// the editor moved on while a face was previewed (another page, character or set, a person of the world, closed): the
// preview is given back, as a try-on is
void fc_tick()
{
    if (!fc_pending())
        return;
    if (!fc_same_place()) fc_cancel("preview context changed", false);
}
// a press: chip 104 on a row with copyFace, or the rows of this file. true: done
bool fc_press(const CcRow& r, int chip)
{
    if (r.act == A_FC_KEEP) {
        fc_keep(r.transaction);
        return true;
    }
    if (r.act == A_FC_CANCEL) {
        if (!r.transaction || r.transaction==g_fc.session.cancel_id()) fc_cancel("Cancel", true);
        return true;
    }
    if (r.act == A_FC_RESTORE) {
        fc_restore();
        return true;
    }
    if (chip != 104 || !r.copyFace)
        return false;
    FcDonor d;
    std::string why;
    if (g_cc.page == P_PEOPLE && (r.act == A_PERSON || r.act == A_NEAREST))
        why = fc_person_donor(r, d);
    else if (g_cc.page == P_SAVED && r.act == A_SLOT)
        why = fc_slot_donor(r.arg, d);
    else
        return true;
    if (!why.empty()) {
        g_cc_note = why;
        logf("copy face: not offered - %s", why.c_str());
        return true;
    }
    fc_begin(std::move(d));
    return true;
}
// any other press while a face is previewed: the preview goes first (as a try-on's does)
void fc_before_press(const CcRow& r, int chip)
{
    if (fc_pending() && r.act != A_FC_KEEP && r.act != A_FC_CANCEL && r.act != A_FC_RESTORE && !(chip == 104 && r.copyFace))
        fc_cancel("another press", false);
}
// the rows: what Copy face takes (always shown on Someone's look), the preview's Keep / Cancel, Restore original face
void fc_rows(CcView& v, bool scope)
{
    if (g_pe.on || (g_cc_who != PERSCHAR_LUCIA && g_cc_who != PERSCHAR_JASON))
        return;
    const std::string who = fc_who();
    if (fc_pending() && fc_same_place()) {
        cc_row(v, 2, "COPY FACE - PREVIEW");
        const bool loading = !fc_observe();
        cc_row(v, 0, "Keep " + g_fc.name + "'s face", A_FC_KEEP, 0, loading ? "loading their face..." : "Enter / A", true);
        v.rows.back().transaction = g_fc.session.apply_id();
        if (g_fc.focus) {
            g_cc.sel = static_cast<int>(v.rows.size()) - 1;
            g_fc.focus = false;
        }
        cc_row(v, 0, "Cancel - " + who + "'s face as it was", A_FC_CANCEL, 0, "Esc / B");
        v.rows.back().transaction = g_fc.session.cancel_id();
    } else if (g_wear.face.on()) {
        cc_row(v, 0, "Restore original face", A_FC_RESTORE, 0,
               fc_resting() ? g_wear.face.name + "'s (resting: a whole look is on)" : g_wear.face.name + "'s face on now");
    }
    if (scope)
        cc_row(v, 4, "Copy face takes only the face: the head piece (face, ears, scalp, top of the neck) and the face shape. Hair, brows, "
                     "make-up, skin, body, clothes, jewellery and tattoos stay " + who + "'s. Same sex, adults only.");
}

// The story checks (story_repair.inc story_ok) under a copied face: the face sits where the body's own head was, so
// the outfit is judged as the body under it - the story character's own head, or the head of the whole look worn - and
// only for the exact checked face of this character's set. Every other part (torso, legs, the other story character's
// anatomy) is judged as before; a person of the world and a body in the people editor never pass through here.
bool story_ok_plain(uint32_t who, const std::vector<Item>& items);  // story_repair.inc
bool fc_story_ok(uint32_t who, const std::vector<Item>& items)
{
    const uint32_t mine = g_cc_who ? g_cc_who : PERSCHAR_LUCIA;
    if (who != mine || g_pe.on)
        return false;
    const facecopy::Face& f = g_wear.face;
    if (!f.on() || !fc_checked(f))
        return false;
    std::vector<Item> under;
    auto own = [&](const auto& parts) {
        for (const auto& p : parts)
            if (p.place == story_body::head || p.place == story_body::face || p.place == facecopy::P_TEETH)  // (teeth: head_teeth=1)
                under.push_back({p.h, p.variant});
    };
    if (who == PERSCHAR_LUCIA)
        own(story_body::lucia);
    else if (who == PERSCHAR_JASON)
        own(story_body::jason);
    else
        return false;
    if (story_ok_plain(who, facecopy::beneath(items, f, under, &story_body::place)))
        return true;
    const std::vector<Item>* look = who == PERSCHAR_LUCIA && g_cfg.enabled ? &g_src_items
                                  : who == PERSCHAR_JASON && g_ol.who == who ? &g_ol.items : nullptr;
    return look && story_ok_plain(who, facecopy::beneath(items, f, *look, &story_body::place));
}

"""Copy face (12-13): another adult's face on Lucia or Jason, nothing else of theirs - no game needed.

Part 1 reads the sources (the action is offered where the owner asked, the old route's limit, the private switches stay
out of the public build). Part 2 builds the real face code (face_copy.inc, face_copy_ui.inc, the adults-only check of
wear_ui.inc, the shared-file lines of impex_fmt.h / impex.inc) with stand-ins for the game and runs it: base Lucia with a
person's face, a saved character's face, Jason, preview / Keep / Cancel / Restore / Undo / Redo, the character file and a
shared file, refusals (another sex, a child, a story face, a whole look on, a person of the world), dropped or stale
callbacks and the people of the world left alone.

On a tree without Copy face it fails and says what is missing (the 'before' run)."""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "source" / "src"
results = []


def check(name, ok, why=""):
    results.append((name, bool(ok)))
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else " - " + why), flush=True)


def read(name):
    p = SRC / name
    return p.read_text(encoding="utf-8", errors="replace") if p.exists() else ""


def between(text, start, end):
    a = text.find(start)
    if a < 0:
        return None
    b = text.find(end, a + len(start))
    return text[a:b] if b > 0 else None


creator, wear, wear_ui, impex, impex_fmt, shopui, plugin = (read(n) for n in
                                                            ("creator.inc", "wear.inc", "wear_ui.inc", "impex.inc", "impex_fmt.h", "shopui.inc", "plugin.cpp"))
face_inc, face_ui = read("face_copy.inc"), read("face_copy_ui.inc")

# ---- Part 1: the sources
head_pick = between(creator, "void cc_head_pick_begin()", "\n}\n") or ""
check("old route: the experimental head pick still needs another person's whole look on Lucia (why base Lucia could not take a face)",
      "cc_look_now() == -1" in head_pick and "Put a person's look on Lucia first" in head_pick, "cc_head_pick_begin changed")
check("face_copy.inc, face_pick.inc and face_copy_ui.inc exist (the face, the donor's pieces, the editor's side)",
      face_inc and face_ui and read("face_pick.inc"), "no Copy face sources")
check("Copy face is offered on Someone's look (every person, the nearest one) - since 12-15 through the Copy chip 'Head' (copy_modes.inc)",
      "fc_person_donor(r, d)" in read("copy_modes.inc") and "cpy_press_person(r)" in creator, "no Head copy on the people rows")
check("Copy face is offered on Saved characters (a slot with a face to give)",
      re.search(r"copyFace\s*=\s*s\.face", creator) is not None, "no copyFace on saved rows")
check("Copy face can be pressed: mouse button, Ctrl+F, pad X", "Copy face" in shopui and "faceKey" in creator and "cpad::X" in creator,
      "button / key / pad wiring missing")
check("Keep / Cancel / Restore original face are rows of their own", all(a in creator for a in ("A_FC_KEEP", "A_FC_CANCEL", "A_FC_RESTORE")),
      "actions missing")
check("Esc / B and Undo / Redo take a preview back", "fc_cancel(\"Esc\", true)" in creator and "fc_cancel(redo ? \"redo\" : \"undo\", true)" in creator,
      "Esc or Undo does not cancel")
check("a preview is never written to the character file (save gives it back first, the timed save waits)",
      "fc_cancel(\"the character is being saved\")" in creator and "!fc_pending()" in creator, "a preview could be saved")
check("closing the editor, another character, a reload give a preview back",
      all(s in creator for s in ('fc_cancel("the editor closed")', 'fc_cancel("another character")', 'fc_cancel("the mod is being reloaded")')),
      "a leave path keeps the preview")
check("the character file keeps the face per set (write and read of both sets)",
      "wd_write_both(f, su_wear_for_file());" in creator and "facecopy::read_line(line + 1, g_wear_alt.face)" in creator,
      "no copyface lines in the character file")
snap_put = between(creator, "void cc_snap_put(", "\nstd::vector<CcSnap> g_cc_undo") or ""
check("Undo / Redo snapshots carry the face (taken and put back on the same character and set)",
      "s.fc = g_wear.face" in creator and "g_wear.face = s.fc" in snap_put and "s.wowner == g_cc_who" in snap_put, "undo does not carry the face")
check("the keeper lays the face on (wd_merge -> wd_face_on) and leaves its places alone (wd_main_set_kind / piece)",
      "out = wd_face_on(out, w.face)" in wear and "facecopy::overlay" in wear_ui and wear_ui.count("if (wd_face_place(h))") >= 2,
      "the face is not applied by the keeper")
shared = between(creator, "fs_tick([](uintptr_t head) {", "\n    });") or ""
check("NPC isolation: the face sliders give a copied face's head back while a person of the donor's model wears it",
      "face_on ? face.model" in shared and "!face_on" in shared and "peds_of_model(model, me)" in shared,
      "the shared-head guard does not know the copied face (the sliders could reshape a world person's head)")
story_repair = read("story_repair.inc") or ""
check("the story checks judge a copied face as the body under it (story_ok -> fc_story_ok), the rest as before",
      "return story_ok_plain(who, items) || fc_story_ok(who, items);" in story_repair and "bool fc_story_ok(" in face_ui,
      "story_ok does not know the copied face")
check("shared files: saved characters carry their face donor's record, checked again on import",
      "ix_face_recs" in impex and 'if (k == "rec")' in impex_fmt and "copyface_model" in impex, "no face support in export / import")
fc_looks = between(wear_ui, "bool fc_on_looks()", "\n}\n") or ""
cfg = between(plugin, "bool fc_on_looks = false;", "#endif") is not None and re.search(r"#ifndef LOOK_ONLY[^#]*bool fc_drop_part[^#]*fc_on_looks", plugin, re.S)
check("GUESS switches (fc_on_looks, fc_drop_part) are private and off by default, not in the public build",
      "#ifndef LOOK_ONLY" in fc_looks and "return false;" in fc_looks and cfg is not None, "switch reachable in the public build")
check("tools/check_editor.py runs this check", '"face_copy"' in (ROOT / "tools" / "check_editor.py").read_text(), "not in CHECKS")

# ---- Part 2: the code, built with stand-ins for the game
CPP = r'''
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include "zrox_tables.hpp"
#include "impex_fmt.h"
#include "core/document.hpp"
constexpr int WD_N=43;
static int pass_n = 0, fail_n = 0;
#define CHECK(...) do { if (__VA_ARGS__) ++pass_n; else { ++fail_n; printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (0)
constexpr uint32_t PERSCHAR_LUCIA = 0xd058819f, PERSCHAR_JASON = 0x072b3ff4;
struct Item {
    uint32_t h = 0, v = 0;
    bool operator==(const Item& o) const { return h == o.h && v == o.v; }
};
template <size_t N> bool in(const uint32_t (&a)[N], uint32_t h) { return std::binary_search(a, a + N, h); }
bool contains(const std::vector<Item>& r, uint32_t h) { return std::any_of(r.begin(), r.end(), [=](Item x) { return x.h == h; }); }
constexpr uint32_t DONOR_PART = 0x11111111;  // a person's own face part (the catalog's face place)
uint32_t wd_slot(uint32_t h) { return h == DONOR_PART ? 0xea24b45e : 0; }
bool is_wearable(uint32_t h) { return in(zt::WARDROBE, h); }
#include "story_body.inc"
#include "face_copy.inc"
#include "face_pick.inc"
bool g_log = getenv("FC_LOG") != nullptr;
void logf(const char* f, ...) { if (!g_log) return; va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }

// ---- the game, stood in
namespace vise {
struct NativeHandle { uint64_t lo = 0, hi = 0; bool valid() const { return lo != 0; } };
namespace game {
std::map<std::string, uint64_t> names;
uint64_t model_hash64(const char* n) { auto i = names.find(n); return i == names.end() ? 0 : i->second; }
}
}
struct PersonRead {
    uint64_t model = 0;
    float stature = 0, frame = 0;
    std::vector<Item> items;
    std::vector<std::pair<uint32_t, float>> dofs;
    bool sure = false;
    uint32_t kit = 0;
};
std::map<uint64_t, PersonRead> g_records;  // modmee_people on this PC
std::set<uint64_t> g_child_models;
bool model_child(uint64_t m) { return g_child_models.count(m) != 0; }
bool person_known(uint64_t m) { return g_records.count(m) != 0; }
void person_save(const PersonRead& r) { if (r.model && r.items.size() >= 3) g_records[r.model] = r; }
bool person_load(uint64_t m, PersonRead& r, std::string* why = nullptr)
{
    r = {};
    auto i = g_records.find(m);
    if (i == g_records.end()) return false;
    for (const Item& x : i->second.items)
        if (in(zt::CHILD_ITEMS, x.h)) { if (why) *why = "adults only"; return false; }
    if (i->second.items.size() < 3 || model_child(m)) { if (why) *why = "adults only"; return false; }
    r = i->second;
    return true;
}
std::filesystem::path person_file(uint64_t m) { char b[40]; snprintf(b, sizeof b, "rec_%016llx", (unsigned long long)m); return b; }
int DeleteFileW(const char* p) { if (!strncmp(p, "rec_", 4)) g_records.erase(strtoull(p + 4, nullptr, 16)); return 1; }
std::string trim(std::string s)
{
    while (!s.empty() && strchr(" \t\r\n", s.back())) s.pop_back();
    size_t a = s.find_first_not_of(" \t");
    return a == std::string::npos ? std::string() : s.substr(a);
}
std::filesystem::path g_tmp;
std::filesystem::path cc_slot_file(int n) { return g_tmp / ("modmee_character" + std::to_string(n) + ".txt"); }
FILE* _wfopen(const char* p, const wchar_t*) { return fopen(p, "rb"); }

struct WearSet { std::map<int, std::vector<Item>> kinds; facecopy::Face face; bool operator==(const WearSet& o) const { return kinds == o.kinds && face == o.face; } };
WearSet g_wear, g_wear_alt;
bool g_wear_cross = false;
void wd_write(FILE*, const WearSet&, const char* = "") {}
uint32_t g_wd_gen = 0, g_load_over_gen = 0;
struct { bool on = true, cross = false; double since = 1; uint32_t real_who = PERSCHAR_LUCIA; } g_subj;
uintptr_t copy_actor = 13;
uintptr_t player_ptr() { return copy_actor; }
bool g_wd_changed_in_subj = false;
uint32_t g_cc_who = PERSCHAR_LUCIA;
// an outfit or style chosen again in this visit (creator.inc OutfitPick, below): whose editor, who is played, the body
uint32_t g_game_open_who = PERSCHAR_LUCIA, g_who_played = PERSCHAR_LUCIA;
uintptr_t real_player_ptr() { return 21; }
std::string g_cc_note;
double g_now = 100;
struct FsCtl { const char* key; float lo, hi; };
const FsCtl FS_CTLS[] = {{"head_w", -0.15f, 0.2f}, {"jaw_s", -0.12f, 0.12f}, {"chin_w", -0.1f, 0.1f}, {"nose_w", -0.1f, 0.1f},
                         {"lip_f", -0.1f, 0.1f}, {"eye_s", -0.1f, 0.1f}, {"ear_s", -0.2f, 0.2f}, {"neck_w", -0.1f, 0.1f}};
constexpr int FS_N = 8;
float g_fs_v[FS_N];
bool g_fs_dirty = false;
int fs_find(const std::string& k) { for (int c = 0; c < FS_N; ++c) if (k == FS_CTLS[c].key) return c; return -1; }
struct { bool on = false; } g_pe;
struct { bool cmp = false, open = true; int page = 0, sel = 0; } g_cc;
enum CcPage { P_PEOPLE = -2, P_SAVED = -5, P_FACEPAGE = -3 };
enum CcAct { A_NONE, A_PERSON, A_NEAREST, A_SLOT, A_OTHER, A_FC_KEEP, A_FC_CANCEL, A_FC_RESTORE };
struct CcRow { int kind = 0; std::string text, value; int act = A_NONE, arg = 0; bool copyFace = false; uint64_t transaction = 0; };
struct CcView { std::vector<CcRow> rows; };
void cc_row(CcView& v, int kind, const std::string& text, int act = A_NONE, int arg = 0, const std::string& value = {}, bool = false)
{
    CcRow r; r.kind = kind; r.text = text; r.act = act; r.arg = arg; r.value = value; v.rows.push_back(r);
}
bool g_cc_head_pick = false, g_wd_slots_done = true, g_loading = false, g_swapped = false;
std::atomic<int> g_bc_want{-1};
bool ol_busy() { return g_loading; }
bool full_pending(uint32_t) { return false; }
int g_look = -1;  // cc_look_now: -1 the character's own look, >= 0 a person's whole look
int cc_look_now() { return g_look; }
bool cc_face_wait() { if (g_swapped) { g_cc_note = "Face editing is unavailable on a swapped body."; return true; } return false; }
struct PTag { const char* name; uint8_t sex, age, skin; };
std::vector<std::pair<std::string, std::string>> g_people;
std::vector<PTag> g_tags;
std::vector<uint64_t> g_hashes;
const std::vector<uint64_t>& cc_people_hashes() { return g_hashes; }
const PTag* cc_tag(const std::string& m) { for (const PTag& t : g_tags) if (m == t.name) return &t; return nullptr; }
int cc_sex(const std::string&, const PTag* t) { return t ? t->sex : 0; }
int g_body_sex = 1, g_body_skin = 2;
int wd_body_sex() { return g_body_sex; }
int wd_sex_of_model(uint64_t m) {
    for (size_t i = 0; i < g_hashes.size(); ++i)
        if (g_hashes[i] == m) return cc_sex(g_people[i].first, cc_tag(g_people[i].first));
    return 0;
}
void cc_body_tags(int& s, int& k) { s = g_body_sex; k = g_body_skin; }
int g_prev_back = 0, g_touch = 0;
void su_prev_back(const char*) { ++g_prev_back; }
void su_surprise_cancel() {}
void lc_cancel() {}
void cc_touch() { ++g_touch; }
// the nearest person
vise::NativeHandle real_player_ped() { return {1, 1}; }
uintptr_t cc_doll_ptr() { return 0; }
constexpr uint64_t CC_DOLL_JASON = 0xFBF1DAE41545B75Dull;
std::vector<uintptr_t> g_near_skip;
uint64_t g_near_skip_model = 0;
uint64_t g_near_model = 0;
std::vector<Item> g_near_items;
uint32_t equipped_outfit(vise::NativeHandle) { return 0x31979dc0u; }
bool nearest_person(vise::NativeHandle, uintptr_t& p, vise::NativeHandle& g, uint64_t& m, float& d, float = 4.0f)
{
    if (!g_near_model) return false;
    p = 7, g = {7, 7}, m = g_near_model, d = 1.5f;
    return true;
}
vise::NativeHandle player_ped(){ return {1,1}; }
int deliveryFault=0;
std::vector<Item> capture(vise::NativeHandle ped) {
    if (ped.lo==7) return g_near_items;
    auto items=g_wear.face.pieces;
    if (!items.empty()) {
        if (deliveryFault==1) items.pop_back();
        if (deliveryFault==2) ++items.back().v;
        if (deliveryFault==3) { items.push_back(items.front()); ++items.back().v; }
    }
    return items;
}
bool src_adult(const std::vector<Item>& w, uintptr_t, uint64_t m, std::string& why, float = -1.f)
{
    for (const Item& i : w) if (in(zt::CHILD_ITEMS, i.h)) return why = "a child's piece", false;
    return !model_child(m);
}
float src_stature(uintptr_t) { return 1.0f; }
float frame_of(uintptr_t, uintptr_t* = nullptr) { return 1.0f; }

// undo / redo as creator.inc keeps them (cc_snap_take / cc_snap_put: the face part, checked against the source in part 1;
// cc_snap_put's face part is creator.inc's own)
bool orig_pe_on() { return g_pe.on; }
void fc_next_gen();  // face_copy_ui.inc
struct CcSnap { std::vector<float> fs; bool entire = false, wd = false, fc_ok = false; uint32_t wowner = 0; bool wcross = false; facecopy::Face fc; };
CcSnap cc_snap_take()
{
    CcSnap s;
    s.fs.assign(g_fs_v, g_fs_v + FS_N);
    s.wd = !g_pe.on, s.wowner = g_cc_who, s.wcross = g_wear_cross;
    if (s.wd) s.fc_ok = true, s.fc = g_wear.face;
    return s;
}
void cc_snap_put(const CcSnap& s)
{
    for (int c = 0; c < FS_N; ++c) g_fs_v[c] = s.fs[c];
@@SNAP_FACE@@
}
std::vector<CcSnap> g_cc_undo, g_cc_redo;
int g_cc_undo_key = 0;
bool cc_mark(int) { g_cc_undo.push_back(cc_snap_take()); g_cc_redo.clear(); return true; }
bool fc_pending();
void fc_cancel(const char* why, bool said = false);
void fc_checked_forget(uint64_t model);
void cc_undo(bool redo)
{
    if (fc_pending()) { fc_cancel(redo ? "redo" : "undo", true); return; }
    auto& from = redo ? g_cc_redo : g_cc_undo;
    auto& to = redo ? g_cc_undo : g_cc_redo;
    if (from.empty()) return;
    to.push_back(cc_snap_take());
    cc_snap_put(from.back());
    from.pop_back();
}
// wear_ui.inc around the check (the real fc_checked is below)
bool fc_on_looks() { return false; }
bool fc_resting() { return g_wear.face.on() && cc_look_now() != -1 && !fc_on_looks(); }
bool wd_face_ready(const facecopy::Face&) { return true; }
// the story checks (story_repair.inc story_ok_plain: the story character's own body; the whole look's parts are not modelled)
struct { bool enabled = false, copy_any_sex = false, look_stays = true; uint64_t src_model = 0, head_model = 0; } g_cfg;
constexpr uint64_t DEFAULT_SOURCE_MODEL = 0xb2;
struct { uint32_t who = 0; std::vector<Item> items; } g_ol;
std::vector<Item> g_src_items;
bool story_ok_plain(uint32_t who, const std::vector<Item>& items) { return story_body::own(who, story_body::inspect(items)); }
@@WEAR_UI_CHECK@@
@@OUTFIT_PICK@@
@@FACE_UI@@
@@IMPEX_RECS@@

// ---- the people
constexpr uint64_t ANDY = 0xa1, MIA = 0xb2, KID = 0xc3, NOSEX = 0xd4, LOOKALIKE = 0xe5, NEARBY = 0xf6, ZOE = 0x17;
uint32_t H_ANDY, H_MIA, H_ZOE, H_NEAR;
const uint32_t HAIR = 0x22222222, SHIRT = 0x33333333, SHOES = 0x44444444;
std::vector<Item> lucia_base()
{
    std::vector<Item> v;
    for (const auto& p : story_body::lucia) v.push_back({p.h, p.variant});
    return v;
}
void person(uint64_t m, const char* name, const char* label, uint8_t sex, uint8_t skin, std::vector<Item> items, bool record = true)
{
    vise::game::names[name] = m;
    g_people.push_back({name, label});
    g_tags.push_back({name, sex, 30, skin});
    g_hashes.push_back(m);
    if (record) g_records[m] = {m, 1.0f, 1.0f, items, {}, true};
}
int idx(uint64_t m) { for (size_t i = 0; i < g_hashes.size(); ++i) if (g_hashes[i] == m) return (int)i; return -1; }
void fresh(uint32_t who = PERSCHAR_LUCIA)
{
    g_fc = FcPending{};
    g_cc_who = who, g_wear_cross = false, g_pe.on = false, g_cc = {}, g_cc.page = P_PEOPLE, g_cc.open = true;
    g_look = -1, g_cc_head_pick = false, g_wd_slots_done = true, g_loading = false, g_swapped = false;
    g_body_sex = who == PERSCHAR_JASON ? 2 : 1, g_body_skin = 2;
    g_wear = {}, g_wear_alt = {};
    g_wear.kinds[1] = {{HAIR, 3}, {SHIRT, 1}};  // her hair and clothes as picked
    g_wear_alt.kinds[1] = {{SHOES, 2}};
    for (int c = 0; c < FS_N; ++c) g_fs_v[c] = 0;
    g_fs_v[fs_find("jaw_s")] = 0.05f, g_fs_v[fs_find("nose_w")] = -0.03f, g_fs_v[fs_find("head_w")] = 0.1f, g_fs_v[fs_find("ear_s")] = 0.12f;
    g_cc_undo.clear(), g_cc_redo.clear(), g_cc_note.clear(), g_wd_changed_in_subj = false, g_fc_verdicts.clear();
}
CcRow person_row(uint64_t m) { CcRow r; r.act = A_PERSON; r.arg = idx(m); r.copyFace = true; return r; }
CcRow slot_row(int n) { CcRow r; r.act = A_SLOT; r.arg = n; r.copyFace = true; return r; }
CcRow plain(int act) { CcRow r; r.act = act; return r; }
bool copy_person(uint64_t m) { g_cc.page = P_PEOPLE; return fc_press(person_row(m), 104); }
float fs(const char* k) { return g_fs_v[fs_find(k)]; }
bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
void slot(int n, const std::string& text) { FILE* f = fopen(cc_slot_file(n).c_str(), "wb"); fputs(text.c_str(), f); fclose(f); }
std::string hex8(uint32_t h) { char b[12]; snprintf(b, sizeof b, "%08x", h); return b; }

// a refusal changes nothing of hers and starts no preview
struct Unchanged {
    WearSet a = g_wear, b = g_wear_alt; std::vector<float> s{g_fs_v, g_fs_v + FS_N}; uint32_t gen = g_wd_gen; size_t undo = g_cc_undo.size();
    bool same() const { return g_wear == a && g_wear_alt == b && std::vector<float>(g_fs_v, g_fs_v + FS_N) == s && g_wd_gen == gen && !fc_pending() && g_cc_undo.size() == undo; }
};

int main(int argc, char** argv)
{
    g_tmp = argv[1];
    std::vector<uint32_t> heads;
    for (uint32_t h : zt::HEADS)
        if (!in(zt::CHILD_ITEMS, h) && !facecopy::story_part(story_body::lucia, h) && !facecopy::story_part(story_body::jason, h)) heads.push_back(h);
    H_ANDY = heads.at(3), H_MIA = heads.at(10), H_ZOE = heads.at(20), H_NEAR = heads.at(30);
    person(ANDY, "a_m_y_andy", "Andy", 2, 2, {{H_ANDY, 5}, {DONOR_PART, 6}, {HAIR + 1, 0}, {SHIRT + 1, 0}});
    person(MIA, "a_f_y_mia", "Mia", 1, 2, {{H_MIA, 4}, {HAIR + 2, 0}, {SHIRT + 2, 0}});
    person(ZOE, "a_f_y_zoe", "Zoe", 1, 3, {{H_ZOE, 2}, {HAIR + 3, 0}, {SHIRT + 3, 0}});
    person(KID, "a_f_y_kid", "Kid", 1, 2, {{heads.at(40), 0}, {zt::CHILD_ITEMS[0], 0}, {SHIRT + 4, 0}});
    g_child_models.insert(KID);
    person(NOSEX, "a_x_someone", "Someone", 0, 2, {{heads.at(50), 0}, {HAIR + 5, 0}, {SHIRT + 5, 0}});
    person(LOOKALIKE, "a_f_y_lookalike", "Lookalike", 1, 2, {{0x144e6ee3, story_body::base}, {HAIR + 6, 0}, {SHIRT + 6, 0}});
    person(NEARBY, "a_f_y_nearby", "Nearby", 1, 2, {}, false);
    person(0x99, "a_f_y_unread", "Unread", 1, 2, {}, false);
    const auto place = &story_body::place;
    // The saved whole-look path must check the active rig again after a switch.
    g_cfg.copy_any_sex = true;
    g_cfg.head_model = ZOE;
    CHECK(head_on());
    g_cfg.src_model = ANDY;
    CHECK(!head_on());
    g_cfg.src_model = MIA;
    g_cfg.head_model = ANDY;
    CHECK(!head_on());
    g_cfg.head_model = NOSEX;
    CHECK(!head_on());
    g_cfg.head_model = MIA;
    CHECK(!head_on());
    g_cfg = {};

    // ---- the face itself (face_copy.inc)
    {
        facecopy::Face f;
        CHECK(facecopy::pick(PERSCHAR_LUCIA, g_records[ANDY].items, place, f).empty() && f.pieces.size() == 2 && f.places[0] == facecopy::P_HEAD &&
              f.places[1] == facecopy::P_FACE && f.pieces[0] == (Item{H_ANDY, 5}));
        CHECK(facecopy::pick(PERSCHAR_LUCIA, g_records[MIA].items, place, f).empty() && f.pieces.size() == 1);
        CHECK(has(facecopy::pick(PERSCHAR_LUCIA, g_records[KID].items, place, f), "adults"));
        CHECK(has(facecopy::pick(PERSCHAR_LUCIA, g_records[LOOKALIKE].items, place, f), "own face"));
        CHECK(has(facecopy::pick(PERSCHAR_LUCIA, {{0x1ffa54dc, 0}, {HAIR, 0}, {SHIRT, 0}}, place, f), "other story character"));
        CHECK(has(facecopy::pick(PERSCHAR_JASON, {{0x144e6ee3, 0}, {HAIR, 0}, {SHIRT, 0}}, place, f), "other story character"));
        CHECK(has(facecopy::pick(PERSCHAR_LUCIA, {{HAIR, 0}, {SHIRT, 0}, {SHOES, 0}}, place, f), "not a separate piece"));
        CHECK(has(facecopy::pick(PERSCHAR_LUCIA, {}, place, f), "no outfit"));
        // laid on base Lucia: her head and face part give way, everything else of hers stays, in order
        facecopy::pick(PERSCHAR_LUCIA, g_records[ANDY].items, place, f);
        f.model = ANDY;
        const auto base = lucia_base();
        const auto on = facecopy::overlay(base, f, place, false);
        CHECK(!contains(on, 0x144e6ee3) && !contains(on, 0x9b098d4e) && on.size() == base.size() && on[on.size() - 2] == f.pieces[0] && on.back() == f.pieces[1]);
        std::vector<Item> rest;
        for (const Item& i : base) if (i.h != 0x144e6ee3 && i.h != 0x9b098d4e) rest.push_back(i);
        CHECK(std::equal(rest.begin(), rest.end(), on.begin()));  // hair 02b84ee7, its colour, the body: all hers
        facecopy::Face m;
        facecopy::pick(PERSCHAR_LUCIA, g_records[MIA].items, place, m);
        m.model = MIA;
        CHECK(contains(facecopy::overlay(base, m, place, false), 0x9b098d4e));   // her face part stays under a head-only face (default)
        CHECK(!contains(facecopy::overlay(base, m, place, true), 0x9b098d4e));   // GUESS fc_drop_part: it goes
        CHECK(facecopy::overlay(base, facecopy::Face{}, place, false) == base);  // no face: nothing changes
        const auto under = facecopy::beneath(on, f, base, place);                  // the story checks see her own face
        CHECK(contains(under, 0x144e6ee3) && contains(under, 0x9b098d4e) && !contains(under, H_ANDY));
        CHECK(facecopy::beneath(base, f, base, place) == base);
        // the character file's lines, both sets, read back as written
        f.name = "Andy", f.before = {{"jaw_s", 0.05f}, {"nose_w", -0.03f}};
        m.name = "Mia";
        FILE* t = tmpfile();
        facecopy::write(t, f, "");
        facecopy::write(t, m, "x");
        facecopy::write(t, facecopy::Face{}, "");  // off: no lines
        rewind(t);
        facecopy::Face a, b;
        char line[2400];
        int lines = 0;
        while (fgets(line, sizeof line, t)) {
            ++lines;
            if (!facecopy::read_line(line, a) && line[0] == 'x') facecopy::read_line(line + 1, b);
        }
        fclose(t);
        CHECK(lines == 6 && a == f && b == m);
        // damaged lines: no face, never a half one
        for (const char* bad : {"copyface zz 1:2:378ad10c\n", "copyface 00000000000000a1 1234:5:ea24b45e\n", "copyface 00000000000000a1 1234:5:12345678\n",
                                "copyface 00000000000000a1 0:5:378ad10c\n", "copyface 00000000000000a1 1234:5:378ad10c 99:1:378ad10c\n",
                                "copyface 00000000000000a1 12x4:5\n", "copyface 00000000000000a1\n"}) {
            facecopy::Face d = f;
            CHECK(facecopy::read_line(bad, d) && !d.on());
        }
        facecopy::Face old;  // a file of an older Modmee: no face lines, no face
        CHECK(!facecopy::read_line("look \n", old) && !facecopy::read_line("face jaw_s 0.05\n", old) && !old.on());
        CHECK(facecopy::face_key("jaw_s") && facecopy::face_key("eye_s") && !facecopy::face_key("head_w") && !facecopy::face_key("ear_s") && !facecopy::face_key("neck_w"));
    }

    // ---- base Lucia, her own look, a person of Someone's look (the player's case: another person's face, her body)
    {
        fresh();
        const WearSet before = g_wear, alt = g_wear_alt;
        const uint32_t gen = g_wd_gen;
        CHECK(copy_person(MIA) && fc_pending() && g_wear.face.on() && g_wear.face.model == MIA && g_wear.face.pieces.size() == 1 && g_wear.face.pieces[0] == (Item{H_MIA, 4}));
        CHECK(g_wear.kinds == before.kinds && g_wear_alt == alt);                        // hair, clothes, the other set: untouched
        CHECK(fs("jaw_s") == 0 && fs("nose_w") == 0 && fs("head_w") == 0.1f && fs("ear_s") == 0.12f);  // her face shape off the copy, head/ears stay
        CHECK(g_wear.face.before.size() == 2 && g_wd_gen == gen + 1 && g_wd_changed_in_subj && g_cc_undo.empty());
        CHECK(has(g_cc_note, "Previewing Mia's face on Lucia") && has(g_cc_note, "Hair, brows, make-up, skin, body and clothes stay Lucia's"));
        CcView v;
        fc_rows(v, true);
        CHECK(v.rows.size() == 4 && v.rows[1].act == A_FC_KEEP && v.rows[2].act == A_FC_CANCEL && g_cc.sel == 1 && has(v.rows[3].text, "Same sex, adults only"));
        // Cancel: all back as it was, no Undo step
        CHECK(fc_press(plain(A_FC_CANCEL), 0) && !fc_pending() && g_wear == before && fs("jaw_s") == 0.05f && fs("nose_w") == -0.03f && !g_wd_changed_in_subj && g_cc_undo.empty());
        CHECK(has(g_cc_note, "Cancelled"));
        // Keep: one Undo step, saved
        copy_person(MIA);
        const int touched = g_touch;
        CHECK(fc_press(plain(A_FC_KEEP), 0) && !fc_pending() && g_wear.face.model == MIA && g_cc_undo.size() == 1 && !g_cc_undo.back().fc.on() && g_touch == touched + 1);
        v = {};
        fc_rows(v, false);
        CHECK(v.rows.size() == 1 && v.rows[0].act == A_FC_RESTORE && has(v.rows[0].value, "Mia's face on now"));
        // the character file: written and read back (close / reopen / restart)
        FILE* t = tmpfile();
        wd_write_both(t, g_wear);
        rewind(t);
        const facecopy::Face kept = g_wear.face;
        g_wear.face = {};
        char line[2400];
        while (fgets(line, sizeof line, t))
            if (!facecopy::read_line(line, g_wear.face) && line[0] == 'x') facecopy::read_line(line + 1, g_wear_alt.face);
        fclose(t);
        CHECK(g_wear.face == kept && !g_wear_alt.face.on());
        // The alternate body writes the confirmed view with the x prefix.
        t = tmpfile();
        const auto confirmed = g_wear;
        g_wear.face = {};
        g_wear_cross = true;
        wd_write_both(t, confirmed);
        rewind(t);
        facecopy::Face own, other;
        while (fgets(line, sizeof line, t))
            if (!facecopy::read_line(line, own) && line[0] == 'x') facecopy::read_line(line + 1, other);
        fclose(t);
        CHECK(!own.on() && other == kept && !g_wear.face.on());
        g_wear_cross = false;
        g_wear = confirmed;
        // Undo / Redo
        cc_undo(false);
        CHECK(!g_wear.face.on() && fs("jaw_s") == 0.05f && g_cc_redo.size() == 1);
        cc_undo(true);
        CHECK(g_wear.face.model == MIA && fs("jaw_s") == 0);
        // a second face over the first: Restore still goes back to her very own face shape
        copy_person(ZOE);
        fc_press(plain(A_FC_KEEP), 0);
        CHECK(g_wear.face.model == ZOE && g_wear.face.before.size() == 2 && g_wear.face.before[0].second == 0.05f);
        CHECK(has(g_cc_note, "Kept Zoe's face"));
        // Restore original face, and its Undo
        const size_t steps = g_cc_undo.size();
        CHECK(fc_press(plain(A_FC_RESTORE), 0) && !g_wear.face.on() && fs("jaw_s") == 0.05f && fs("nose_w") == -0.03f && g_cc_undo.size() == steps + 1);
        CHECK(g_wear.kinds == before.kinds);
        cc_undo(false);
        CHECK(g_wear.face.model == ZOE);
        fc_restore();
        fc_restore();  // twice: nothing more
        CHECK(has(g_cc_note, "own face already") && !g_wear.face.on());
        // a different skin type: said before Keep
        copy_person(ZOE);
        CHECK(has(g_cc_note, "seam"));
        fc_cancel("test", true);
    }

    // ---- refusals: nothing of hers changes, nothing starts
    {
        auto refused = [&](auto setup, uint64_t m, const char* says) {
            fresh();
            setup();
            Unchanged u;
            copy_person(m);
            const bool ok = u.same() && has(g_cc_note, says);
            if (!ok) printf("  refusal '%s': note '%s'\n", says, g_cc_note.c_str());
            return ok;
        };
        auto none = [] {};
        CHECK(refused(none, ANDY, "is a man"));                 // another sex's head and neck rig
        CHECK(refused(none, NOSEX, "Cannot tell whether"));     // sex not known: no guess
        CHECK(refused(none, KID, "adults"));                    // a child: never
        CHECK(refused(none, LOOKALIKE, "own face"));            // her own story face
        CHECK(refused(none, 0x99, "Read everyone once"));      // no checked record yet
        CHECK(refused([] { g_look = 2; }, MIA, "own look"));    // another person's whole look on: their head is that look (GUESS fc_on_looks off)
        CHECK(refused([] { g_pe.on = true; }, MIA, "person of the world"));
        CHECK(refused([] { g_cc_who = 0x12345678; }, MIA, "Lucia and Jason only"));
        CHECK(refused([] { g_cc.cmp = true; }, MIA, "Compare"));
        CHECK(refused([] { g_cc_head_pick = true; }, MIA, "head pick"));
        CHECK(refused([] { g_loading = true; }, MIA, "Still loading"));
        CHECK(refused([] { g_wd_slots_done = false; }, MIA, "Still loading"));
        CHECK(refused([] { g_swapped = true; }, MIA, "swapped body"));
        // the record went bad after it was checked once: a saved face of hers is checked again at the press, refused
        fresh();
        copy_person(MIA);
        fc_cancel("test", false);
        g_records[MIA].items.push_back({zt::CHILD_ITEMS[1], 0});
        g_cc.page = P_SAVED;
        slot(10, "# name Ten\ncopyface 00000000000000b2 " + hex8(H_MIA) + ":00000004:378ad10c\ncopyfacename Mia\n");
        Unchanged u;
        fc_press(slot_row(10), 104);
        CHECK(u.same() && has(g_cc_note, "Cannot copy Mia's face"));
        g_records[MIA].items.pop_back();
        fc_checked_forget(MIA);
        // a face file naming a child, or a story face: never worn (the check every load runs)
        facecopy::Face bad;
        bad.model = KID, bad.pieces = {{g_records[KID].items[0]}}, bad.places = {facecopy::P_HEAD};
        CHECK(!fc_checked(bad));
        bad.model = MIA, bad.pieces = {{0x144e6ee3, 0}};
        CHECK(!fc_checked(bad));
        bad.pieces = {{H_ZOE, 2}};  // not this person's head
        CHECK(!fc_checked(bad));
        bad.pieces = {{H_MIA, 4}};
        CHECK(fc_checked(bad));
        g_cfg.copy_any_sex = true;
        g_body_sex = 2;
        CHECK(!fc_checked(bad));  // same cached head, different destination
        g_body_sex = 0;
        CHECK(!fc_checked(bad));
        g_body_sex = 1;
        CHECK(fc_checked(bad));
        g_cfg.copy_any_sex = false;
    }

    // ---- a person of the world in the editor: their sets are never touched, no rows offered
    {
        fresh();
        copy_person(MIA);
        fc_press(plain(A_FC_KEEP), 0);
        g_pe.on = true;
        const WearSet a = g_wear, b = g_wear_alt;
        CcView v;
        fc_rows(v, true);
        fc_restore();
        CHECK(v.rows.empty() && g_wear == a && g_wear_alt == b);
        Unchanged u;
        g_cc.page = P_SAVED;
        slot(9, "# name Nine\ncopyface " + std::string("00000000000000b2 ") + hex8(H_MIA) + ":00000004:378ad10c\n");
        fc_press(slot_row(9), 104);
        CHECK(u.same());
    }

    // ---- Jason, a man's face (head and face part)
    {
        fresh(PERSCHAR_JASON);
        for (int fault:{1,2,3}) {
            CHECK(copy_person(ANDY));
            deliveryFault=fault;
            CcView loading,ready;
            fc_rows(loading,true);
            fc_press(loading.rows[1],0);
            CHECK(fc_pending() && g_cc_undo.empty());
            deliveryFault=0;
            fc_rows(ready,true);
            CHECK(ready.rows[1].transaction!=loading.rows[1].transaction);
            fc_press(loading.rows[1],0);
            CHECK(fc_pending() && g_cc_undo.empty());
            deliveryFault=fault;
            fc_press(ready.rows[1],0);
            CHECK(fc_pending() && g_cc_undo.empty());
            deliveryFault=0;
            fc_cancel("fixture",false);
        }
        CHECK(copy_person(ANDY) && g_wear.face.model == ANDY && g_wear.face.pieces.size() == 2 && has(g_cc_note, "on Jason"));
        fc_press(plain(A_FC_KEEP), 0);
        CHECK(g_wear.face.on() && g_cc_undo.size() == 1);
        fresh(PERSCHAR_JASON);
        Unchanged u;
        copy_person(MIA);
        CHECK(u.same() && has(g_cc_note, "is a woman"));
    }

    // ---- the story checks under a copied face (fc_story_ok, what story_repair.inc story_ok adds to its own checks)
    {
        fresh();
        const auto base = lucia_base();
        CHECK(story_ok_plain(PERSCHAR_LUCIA, base) && !fc_story_ok(PERSCHAR_LUCIA, base));  // no face: nothing added
        copy_person(MIA);
        fc_press(plain(A_FC_KEEP), 0);
        const auto on = facecopy::overlay(base, g_wear.face, place, false);
        CHECK(g_wear.face.model == MIA && !story_ok_plain(PERSCHAR_LUCIA, on) && fc_story_ok(PERSCHAR_LUCIA, on));  // her body, Mia's face
        auto other = on;  // not the exact face kept: judged as it is
        for (Item& i : other) if (i.h == H_MIA) i.v ^= 1;
        CHECK(!fc_story_ok(PERSCHAR_LUCIA, other));
        auto torso = on;  // the other story character's torso under the face: refused as before
        for (Item& i : torso) if (story_body::place(i.h) == story_body::upper) i = {0xb9bab173, story_body::base};
        CHECK(!fc_story_ok(PERSCHAR_LUCIA, torso));
        CHECK(!fc_story_ok(PERSCHAR_JASON, on));  // only the edited character's own set
        g_pe.on = true;                           // a person of the world in the editor: never
        CHECK(!fc_story_ok(PERSCHAR_LUCIA, on));
        g_pe.on = false;
        g_records.erase(MIA);  // the record gone: the face is not checked any more, judged as it is
        fc_checked_forget(MIA);
        CHECK(!fc_story_ok(PERSCHAR_LUCIA, on));
        g_records[MIA] = {MIA, 1.0f, 1.0f, {{H_MIA, 4}, {HAIR + 2, 0}, {SHIRT + 2, 0}}, {}, true};
        fc_checked_forget(MIA);
        CHECK(fc_story_ok(PERSCHAR_LUCIA, on));
        fresh(PERSCHAR_JASON);  // Jason with Andy's head and face part
        std::vector<Item> jb;
        for (const auto& p : story_body::jason) jb.push_back({p.h, p.variant});
        copy_person(ANDY);
        fc_press(plain(A_FC_KEEP), 0);
        const auto jon = facecopy::overlay(jb, g_wear.face, place, false);
        CHECK(story_ok_plain(PERSCHAR_JASON, jb) && g_wear.face.model == ANDY && !story_ok_plain(PERSCHAR_JASON, jon) &&
              fc_story_ok(PERSCHAR_JASON, jon) && !fc_story_ok(PERSCHAR_LUCIA, jon));
    }

    // ---- dropped or stale callbacks: a preview left behind is given back, never kept or moved onto someone else
    {
        // Keep can be dispatched before fc_tick sees an owner or page change.
        for (int fault=0; fault<5; ++fault) {
            fresh();
            const WearSet committed = g_wear;
            copy_person(MIA);
            if (fault==0) ++g_load_over_gen;
            if (fault==1) ++copy_actor;
            if (fault==2) ++g_subj.since;
            if (fault==3) g_cc.page = P_SAVED;
            if (fault==4) g_cc.open = false;
            fc_keep();
            CHECK(!fc_pending() && g_wear == committed && g_cc_undo.empty() && fs("jaw_s") == 0.05f);
        }
        // A newer assignment owns the same set. Old Cancel must leave it alone.
        fresh();
        copy_person(MIA);
        g_wear.face.model = ZOE;
        g_fs_v[fs_find("jaw_s")] = 0.09f;
        fc_cancel("another draft");
        CHECK(!fc_pending() && g_wear.face.model == ZOE && fs("jaw_s") == 0.09f);
        // Another control changed during this preview. Only our changes roll back.
        fresh();
        copy_person(MIA);
        g_fs_v[fs_find("jaw_s")] = 0.07f;
        fc_cancel("slider edited");
        CHECK(!fc_pending() && !g_wear.face.on() && fs("jaw_s") == 0.07f && fs("nose_w") == -0.03f);
        // another page
        fresh();
        WearSet before = g_wear;
        copy_person(MIA);
        g_cc.page = P_SAVED;
        fc_tick();
        CHECK(!fc_pending() && g_wear == before && fs("jaw_s") == 0.05f);
        // the editor closed
        fresh();
        copy_person(MIA);
        g_cc.open = false;
        fc_tick();
        CHECK(!fc_pending() && g_wear == before);
        // another press
        fresh();
        copy_person(MIA);
        fc_before_press(plain(A_OTHER), 0);
        CHECK(!fc_pending() && g_wear == before);
        // Undo while previewing: the preview goes, nothing else
        fresh();
        copy_person(MIA);
        cc_undo(false);
        CHECK(!fc_pending() && g_wear == before && g_cc_undo.empty() && g_cc_redo.empty());
        // a second Copy face press while previewing: the first goes, Cancel goes back to her own (not to the first)
        fresh();
        copy_person(MIA);
        copy_person(ZOE);
        CHECK(fc_pending() && g_wear.face.model == ZOE);
        fc_cancel("Cancel", true);
        CHECK(g_wear == before && fs("jaw_s") == 0.05f);
        // another character came in under the preview (story switch): their set is never written with hers
        fresh();
        copy_person(MIA);
        g_cc_who = PERSCHAR_JASON;
        WearSet jason;
        jason.kinds[1] = {{SHOES, 9}};
        g_wear = jason;
        fc_tick();
        CHECK(!fc_pending() && g_wear == jason);
        // ... also when his body is of the other sex (his other set in place): neither of his sets gets her face back
        fresh();
        copy_person(MIA);
        g_cc_who = PERSCHAR_JASON;
        g_wear = jason;
        g_wear_cross = true;
        WearSet jason_alt;
        jason_alt.kinds[2] = {{SHOES, 4}};
        jason_alt.face.model = ZOE, jason_alt.face.pieces = {{H_ZOE, 2}}, jason_alt.face.places = {facecopy::P_HEAD};
        g_wear_alt = jason_alt;
        fc_tick();
        CHECK(!fc_pending() && g_wear == jason && g_wear_alt == jason_alt);
        g_wear_cross = false;
        // Keep pressed late, after the switch: not kept on him
        fresh();
        copy_person(MIA);
        g_cc_who = PERSCHAR_JASON;
        g_wear = jason;
        fc_keep();
        CHECK(!fc_pending() && g_wear == jason && g_cc_undo.empty());
        // the body changed sex under the preview (her sets swapped): the face goes back to the set it was put on
        fresh();
        before = g_wear;
        copy_person(MIA);
        std::swap(g_wear, g_wear_alt);
        g_wear_cross = true;
        const WearSet now = g_wear;
        fc_tick();
        CHECK(!fc_pending() && g_wear == now && g_wear_alt == before && fs("jaw_s") == 0.05f);
        // the mod reloaded / the character saved during a preview: given back first
        fresh();
        before = g_wear;
        copy_person(MIA);
        fc_cancel("the character is being saved");
        CHECK(!fc_pending() && g_wear == before);
    }

    // ---- Saved characters: a slot's copied face, the face of the look it wears, or its face shape alone
    {
        fresh();
        g_cc.page = P_SAVED;
        slot(35, "# Modmee profile 2\nsize 1.0\nface jaw_s 0.0900\n");
        FcDonor partial{};
        CHECK(!fc_slot_donor(35,partial).empty() && partial.sliders.empty());
        slot(1, "# name Party\nlook \nface jaw_s 0.0800\ncopyface 00000000000000b2 " + hex8(H_MIA) + ":00000004:378ad10c\ncopyfacename Mia\ncopyfacebefore jaw_s 0.0100\n");
        CHECK(fc_press(slot_row(1), 104) && fc_pending() && g_wear.face.model == MIA && g_wear.face.name == "Mia" && fs("jaw_s") == 0.08f);
        CHECK(g_wear.face.before.size() == 2 && g_wear.face.before[0].second == 0.05f);  // her own shape, not the slot's 'before'
        fc_cancel("test", true);
        slot(2, "# name Zed\nlook a_f_y_zoe\nwear 1 33333333:00000001\n");
        CHECK(fc_press(slot_row(2), 104) && g_wear.face.model == ZOE && g_fc.name == "Zed (Zoe)" && g_wear.kinds == fresh_kinds());
        fc_cancel("test", true);
        slot(3, "# name Shaped\nlook \nface jaw_s 0.1100\nface head_w 0.2000\n");
        CHECK(fc_press(slot_row(3), 104) && fc_pending() && !g_wear.face.on() && fs("jaw_s") == 0.11f && fs("head_w") == 0.1f);
        fc_press(plain(A_FC_KEEP), 0);
        CHECK(g_cc_undo.size() == 1 && has(g_cc_note, "face shape"));
        cc_undo(false);
        CHECK(fs("jaw_s") == 0.05f);
        Unchanged u;
        slot(4, "# name Plain\nlook \nwear 1 33333333:00000001\n");
        fc_press(slot_row(4), 104);
        CHECK(u.same() && has(g_cc_note, "no face to copy"));
        fc_press(slot_row(5), 104);
        CHECK(u.same() && has(g_cc_note, "gone"));
        slot(6, "# name Other\nxcopyface 00000000000000b2 " + hex8(H_MIA) + ":00000004:378ad10c\nlook \n");
        fc_press(slot_row(6), 104);  // the other body's set only: not this one's face
        CHECK(u.same());
        slot(7, "# name Kid\nlook a_f_y_kid\n");
        fc_press(slot_row(7), 104);
        CHECK(u.same() && has(g_cc_note, "adults"));
        slot(8, "# name Bad\ncopyface 00000000000000c3 " + hex8(g_records[KID].items[0].h) + ":00000000:378ad10c\n");
        fc_press(slot_row(8), 104);
        CHECK(u.same());
    }

    // ---- the nearest person (Someone's look, "Nearest person"): read, checked as an adult, its record kept
    {
        fresh();
        g_near_model = NEARBY;
        g_near_items = {{H_NEAR, 1}, {HAIR + 7, 0}, {SHIRT + 7, 0}};
        CcRow r = plain(A_NEAREST);
        r.copyFace = true;
        CHECK(fc_press(r, 104) && g_wear.face.model == NEARBY && person_known(NEARBY) && g_fc.name == "Nearby");
        fc_cancel("test", true);
        g_records.erase(NEARBY);
        g_near_items.push_back({zt::CHILD_ITEMS[2], 0});
        Unchanged u;
        fc_press(r, 104);
        CHECK(u.same() && !person_known(NEARBY) && has(g_cc_note, "adult"));
        g_near_model = 0;
        fc_press(r, 104);
        CHECK(u.same() && has(g_cc_note, "4 m"));
    }

    // ---- shared files (impex_fmt.h, impex.inc): the face and its person's record travel, and are checked again
    {
        const std::string head = "copyface 00000000000000b2 " + hex8(H_MIA) + ":00000004:378ad10c";
        const std::string andy = "copyface 00000000000000a1 " + hex8(H_ANDY) + ":00000005:378ad10c " + hex8(DONOR_PART) + ":00000006:ea24b45e";
        std::string o;
        CHECK(ix::copyface_line("copyface", head.substr(9), o) && o == head);
        CHECK(ix::copyface_line("copyface", andy.substr(9), o) && o == andy);
        const std::vector<std::string> bads = {"0000000000000000 " + hex8(H_MIA) + ":00000004:378ad10c", "00000000000000b2 " + hex8(H_MIA) + ":00000004:ea24b45e",
                                               "00000000000000b2 " + hex8(H_MIA) + ":00000004:12345678", "00000000000000b2", "b2 " + hex8(H_MIA) + ":00000004:378ad10c",
                                               "00000000000000b2 " + hex8(H_MIA) + ":4:378ad10c"};
        for (const std::string& bad : bads)
            CHECK(!ix::copyface_line("copyface", bad, o));
        CHECK(ix::copyface_line("copyfacebefore", "jaw_s 0.0500", o) && !ix::copyface_line("copyfacebefore", "jaw_s 99", o) && !ix::copyface_line("copyfacename", "", o));
        // the donor's name keeps its letters (a saved character named with Ctrl+V, its face copied: "<name> (<person>)");
        // control characters and direction overrides never travel, and a name with nothing left to show is still refused
        const std::string lin = "\xe6\x9e\x97", lusia = "\xd0\x9b\xd1\x83\xd1\x81\xd0\xb8\xd1\x8f";
        CHECK(ix::copyface_line("copyfacename", lin + " (Mia)", o) && o == "copyfacename " + lin + " (Mia)");
        CHECK(ix::copyface_line("copyfacename", "Zo\xc3\xab", o) && o == "copyfacename Zo\xc3\xab");
        CHECK(ix::copyface_line("copyfacename", lusia + " " + lusia, o) && o == "copyfacename " + lusia + " " + lusia);
        CHECK(ix::copyface_line("copyfacename", "Mia\xe2\x80\xae (Andy)\x01", o) && o == "copyfacename Mia (Andy)");
        CHECK(!ix::copyface_line("copyfacename", "\xe2\x80\xae \x01", o));
        // Share names an unnamed character after its card's label, which names the copied face: the same letters stay,
        // an ASCII title is as before, and a long one is still cut at 80 bytes, between characters
        CHECK(ix::export_title("", false, 1, "Mandy with the face of " + lin + " (Mandy)") == "Lucia 1 - Mandy with the face of " + lin + " (Mandy)");
        CHECK(ix::export_title("", false, 2, "own look with the face of " + lin) == "Lucia 2 - own look with the face of " + lin);
        CHECK(ix::export_title("", true, 12, "Zo\xc3\xab\xe2\x80\xae\x01 ") == "Jason 12 - Zo\xc3\xab");
        CHECK(ix::export_title("", true, 3, "") == "Jason 3" && ix::export_title("", false, 4, std::string(100, 'a')) == "Lucia 4 - " + std::string(70, 'a'));
        std::string lins, fits;
        for (int i = 0; i < 40; ++i) { lins += lin; if (i < 23) fits += lin; }
        CHECK(ix::export_title("", false, 5, lins) == "Lucia 5 - " + fits);
        const std::vector<std::string> body = {"look ", "face jaw_s 0.00000", "face head_w 0.10000", head, "copyfacename Mia", "copyfacebefore jaw_s 0.0500",
                                               "copyfacebefore nose_w -0.0300", "x" + andy, "xcopyfacename Andy"};
        std::vector<std::string> rec = {"person 00000000000000b2 1.000000 1.000000", "item " + hex8(H_MIA) + " 00000004", "item 22222224 00000000", "item 33333335 00000000",
                                        "person 00000000000000a1 1.000000 1.000000", "item " + hex8(H_ANDY) + " 00000005", "item 11111111 00000006", "item 22222223 00000000"};
        ix::Head h;
        h.version = 1, h.kind = "saved", h.who = "lucia", h.sex = "female", h.name = "Party";
        ix::File f;
        CHECK(ix::parse(ix::write(h, body, {}, rec), f, [](uint32_t) { return true; }) && f.dropped == 0 && f.body == body && f.rec == rec);
        {  // Share's own check (ix_write_new): every row comes back, none dropped - also with names in other scripts
            std::vector<std::string> named = body;
            named[4] = "copyfacename " + lin + " (Mia)";
            named[8] = "xcopyfacename " + lusia;
            ix::File nf;
            CHECK(ix::parse(ix::write(h, named, {}, rec), nf, [](uint32_t) { return true; }) && nf.dropped == 0 && nf.body == named);
        }
        CHECK(ix::copyface_model(f.body, false) == MIA && ix::copyface_model(f.body, true) == ANDY);
        const auto onJason = ix::saved_rows(f, true);  // Jason's slot: the woman's face goes with his set for a woman's body
        CHECK(std::count(onJason.begin(), onJason.end(), "x" + head) == 1 && std::count(onJason.begin(), onJason.end(), andy) == 1);
        const auto onLucia = ix::saved_rows(f, false);
        CHECK(std::count(onLucia.begin(), onLucia.end(), head) == 1);
        ix::Head ph = h;
        ph.kind = "person", ph.model = 0x1234;
        ix::File pf;
        CHECK(ix::parse(ix::write(ph, {"size 1.0", head}, {}, {}), pf, [](uint32_t) { return true; }) && pf.dropped == 1);  // never on a person of the world
        // import on a PC that never read Mia: her record comes with the file, through the adults-only check
        g_records.erase(MIA);
        g_records.erase(ANDY);
        ix::File im = f;
        CHECK(ix_face_recs(im).empty() && im.body == body && person_known(MIA) && g_records[MIA].items.size() == 3 && person_known(ANDY) &&
              g_records[ANDY].items.size() == 3);
        // no record in the file: that face is left out, her own face shape back, the rest comes in
        g_records.erase(MIA);
        g_records.erase(ANDY);
        im = f;
        im.rec.clear();
        const std::string note = ix_face_recs(im);
        CHECK(has(note, "copied face was left out") && !ix::copyface_model(im.body, false) && !ix::copyface_model(im.body, true));
        CHECK(std::count(im.body.begin(), im.body.end(), "face jaw_s 0.0500") == 1 && std::count(im.body.begin(), im.body.end(), "face nose_w -0.0300") == 1 &&
              std::count(im.body.begin(), im.body.end(), "face head_w 0.10000") == 1 && std::count(im.body.begin(), im.body.end(), "look ") == 1);
        CHECK(std::none_of(im.body.begin(), im.body.end(), [](const std::string& l) { return l.find("copyface") != std::string::npos; }));
        // a record with a child's piece: refused and removed again
        im = f;
        im.rec[2] = "item " + hex8(zt::CHILD_ITEMS[0]) + " 00000000";
        ix_face_recs(im);
        CHECK(!person_known(MIA) && !ix::copyface_model(im.body, false) && ix::copyface_model(im.body, true) == ANDY);
        // a child's model: refused whatever the file says
        g_child_models.insert(MIA);
        im = f;
        ix_face_recs(im);
        CHECK(!person_known(MIA) && !ix::copyface_model(im.body, false));
        g_child_models.erase(MIA);
        // the other set keeps its face: the face shape lines are left as they are
        std::vector<std::string> two = body;
        ix::strip_copyface(two, 1, [](const std::string& k) { return facecopy::face_key(k.c_str()); });
        CHECK(std::count(two.begin(), two.end(), "face jaw_s 0.00000") == 1 && ix::copyface_model(two, true) == ANDY);
        // the record on this PC wins over the file's
        g_records[MIA] = {MIA, 1.0f, 1.0f, {{H_MIA, 4}, {HAIR + 2, 0}, {SHIRT + 2, 0}, {SHOES, 0}}, {}, true};
        im = f;
        CHECK(ix_face_recs(im).empty() && g_records[MIA].items.size() == 4);
        g_records[ANDY] = {ANDY, 1.0f, 1.0f, {{H_ANDY, 5}, {DONOR_PART, 6}, {HAIR + 1, 0}, {SHIRT + 1, 0}}, {}, true};
        g_records[MIA] = {MIA, 1.0f, 1.0f, {{H_MIA, 4}, {HAIR + 2, 0}, {SHIRT + 2, 0}}, {}, true};
    }
    // head_bones=1 (the default): the copy rested her head size and ear sliders under Mia's head and marked its 'before'
    // ("copyfacebefore head_ 0"). Left out on import, the face gives them back as well, as Restore does on her own PC
    {
        facecopy::g_head_keys = true;
        fresh();
        CHECK(copy_person(MIA) && fc_press(plain(A_FC_KEEP), 0) && fs("head_w") == 0 && fs("ear_s") == 0);
        std::vector<std::string> body = {"look "};  // her character file: the sliders not at 0 (cc_save_to), then the face
        char b[96];
        for (int c = 0; c < FS_N; ++c)
            if (g_fs_v[c] != 0) snprintf(b, sizeof b, "face %s %.5f", FS_CTLS[c].key, g_fs_v[c]), body.push_back(b);
        FILE* t = tmpfile();
        facecopy::write(t, g_wear.face, "");
        rewind(t);
        char line[2400];
        while (fgets(line, sizeof line, t)) body.push_back(trim(line));
        fclose(t);
        CHECK(std::count(body.begin(), body.end(), "copyfacebefore head_ 0.0000") == 1 && std::count(body.begin(), body.end(), "copyfacebefore head_w 0.1000") == 1);
        ix::Head h;
        h.version = 1, h.kind = "saved", h.who = "lucia", h.sex = "female", h.name = "Party";
        ix::File im;
        CHECK(ix::parse(ix::write(h, body, {}, {}), im, [](uint32_t) { return true; }) && im.dropped == 0 && im.body == body);
        g_records.erase(MIA);  // a PC that never read Mia, and no record in the file
        CHECK(has(ix_face_recs(im), "copied face was left out") && !ix::copyface_model(im.body, false));
        std::vector<std::string> faces;
        for (const std::string& l : im.body)
            if (l.rfind("face ", 0) == 0) faces.push_back(l);
        std::sort(faces.begin(), faces.end());
        CHECK(faces == (std::vector<std::string>{"face ear_s 0.1200", "face head_w 0.1000", "face jaw_s 0.0500", "face nose_w -0.0300"}));
        g_records[MIA] = {MIA, 1.0f, 1.0f, {{H_MIA, 4}, {HAIR + 2, 0}, {SHIRT + 2, 0}}, {}, true};
        fc_restore();  // the same face shape as Restore original face gives her
        CHECK(!g_wear.face.on() && fs("head_w") == 0.1f && fs("ear_s") == 0.12f && fs("jaw_s") == 0.05f && fs("nose_w") == -0.03f);
        facecopy::g_head_keys = false;
    }

    // ---- an outfit or style chosen again (Try on of pieces already in the set, a saved outfit or character) still goes on
    // at the F5 close after a face is copied and kept, previewed and cancelled, or taken off with Restore original face:
    // the face moves the set's revision but changes no clothes. A mark that is no longer current stays so.
    for (uint32_t who : {PERSCHAR_LUCIA, PERSCHAR_JASON})
        for (int step = 0; step < 3; ++step) {  // 0 copy a face and keep it, 1 preview one and cancel it, 2 Restore original face
            fresh(who);
            const uint64_t donor = who == PERSCHAR_JASON ? ANDY : MIA;
            if (step == 2) CHECK(copy_person(donor) && fc_press(plain(A_FC_KEEP), 0) && g_wear.face.on());
            g_game_open_who = g_who_played = g_subj.real_who = who;
            g_outfit_pick = {real_player_ptr(), who, g_load_over_gen, g_wd_gen, 1ull << 0};  // as su_mark_outfit leaves them
            g_style_pick = {real_player_ptr(), who, g_load_over_gen, g_wd_gen, 1ull << 36};
            CHECK(g_outfit_pick.current(who) && g_style_pick.current(who));
            const uint32_t gen = g_wd_gen;
            if (step < 2) CHECK(copy_person(donor) && fc_pending());
            CHECK(fc_press(plain(step == 0 ? A_FC_KEEP : step == 1 ? A_FC_CANCEL : A_FC_RESTORE), 0) && !fc_pending());
            CHECK(g_wd_gen != gen && g_wear.face.on() == (step == 0) && g_outfit_pick.current(who) && g_style_pick.current(who));
        }
    // ... and through Undo (Ctrl+Z), or Undo and Redo (Ctrl+Y), of that face step (creator.inc cc_snap_put's face part)
    for (uint32_t who : {PERSCHAR_LUCIA, PERSCHAR_JASON})
        for (int step = 0; step < 4; ++step) {  // a face kept, then 0 Undo, 1 Undo and Redo; Restore original face, then 2 Undo, 3 Undo and Redo
            fresh(who);
            const uint64_t donor = who == PERSCHAR_JASON ? ANDY : MIA;
            const bool restore = step >= 2, redo = step % 2;
            if (restore) CHECK(copy_person(donor) && fc_press(plain(A_FC_KEEP), 0) && g_wear.face.on());
            g_cc_undo.clear(), g_cc_redo.clear();
            g_game_open_who = g_who_played = g_subj.real_who = who;
            g_outfit_pick = {real_player_ptr(), who, g_load_over_gen, g_wd_gen, 1ull << 0};
            g_style_pick = {real_player_ptr(), who, g_load_over_gen, g_wd_gen, 1ull << 36};
            if (!restore) CHECK(copy_person(donor) && fc_pending());
            CHECK(fc_press(plain(restore ? A_FC_RESTORE : A_FC_KEEP), 0) && !fc_pending() && g_cc_undo.size() == 1);
            const uint32_t gen = g_wd_gen;
            cc_undo(false);
            if (redo) cc_undo(true);
            CHECK(g_wd_gen != gen && g_wear.face.on() == (restore != redo) && g_outfit_pick.current(who) && g_style_pick.current(who));
        }
    fresh();
    g_game_open_who = g_who_played = g_subj.real_who = PERSCHAR_LUCIA;
    g_outfit_pick = {real_player_ptr(), PERSCHAR_LUCIA, g_load_over_gen, g_wd_gen - 1, 1ull << 0};  // chosen before a later change
    CHECK(!g_outfit_pick.current(PERSCHAR_LUCIA) && copy_person(MIA) && fc_press(plain(A_FC_CANCEL), 0) && !g_outfit_pick.current(PERSCHAR_LUCIA));
    CHECK(copy_person(MIA) && fc_press(plain(A_FC_KEEP), 0) && g_wear.face.on());
    cc_undo(false);
    CHECK(!g_wear.face.on() && !g_outfit_pick.current(PERSCHAR_LUCIA));
    // look_stays=0 (modmee.ini): as in 0.42.3, the face step ends the choice
    fresh();
    g_cfg.look_stays = false;
    g_game_open_who = g_who_played = g_subj.real_who = PERSCHAR_LUCIA;
    g_outfit_pick = {real_player_ptr(), PERSCHAR_LUCIA, g_load_over_gen, g_wd_gen, 1ull << 0};
    CHECK(g_outfit_pick.current(PERSCHAR_LUCIA) && copy_person(MIA) && fc_press(plain(A_FC_KEEP), 0) && !g_outfit_pick.current(PERSCHAR_LUCIA));
    g_cfg.look_stays = true;
    clear_outfit_pick();

    printf("%s: %d face checks passed, %d failed\n", fail_n ? "FAIL" : "PASS", pass_n, fail_n);
    return fail_n ? 1 : 0;
}
'''


def build_and_run():
    need = {"face_copy.inc": face_inc, "face_pick.inc": read("face_pick.inc"), "face_copy_ui.inc": face_ui}
    missing = [n for n, t in need.items() if not t]
    if missing:
        check("face code builds and runs offline", False, "missing " + ", ".join(missing) + " (no Copy face in this tree)")
        return
    check_block = between(wear_ui, "struct FcVerdict {", "bool wd_face_drop_part()")
    recs = between(impex, "bool ix_rec_ensure(", "// either kind onto the person in the editor")
    if not check_block or not recs or "ix_face_recs" not in recs:
        check("face code builds and runs offline", False, "the adults-only check (wear_ui.inc) or ix_face_recs (impex.inc) not found")
        return
    saved_head = between(plugin, "bool head_on()", "bool body_side(")
    assert saved_head
    mark = between(creator, "struct OutfitPick {", "bool wardrobe_edited(")  # an outfit or style chosen again (fc_next_gen keeps it)
    assert mark
    snap_face = between(snap_put, "    if (!s.entire && s.fc_ok", "\n    }\n")  # Undo / Redo of a face step
    if not snap_face:
        check("face code builds and runs offline", False, "the face part of creator.inc's cc_snap_put not found")
        return
    ui = face_ui.replace("bool cc_face_wait();  // (below)", "")
    writer = between(wear, "void wd_write_both(", "// ---- The editor's wardrobe pages")
    code = CPP.replace("@@WEAR_UI_CHECK@@", writer + saved_head + check_block).replace("@@OUTFIT_PICK@@", mark).replace("@@FACE_UI@@", ui)
    code = code.replace("@@IMPEX_RECS@@", recs).replace("@@SNAP_FACE@@", snap_face + "\n    }")
    code = code.replace("g_wear.kinds == fresh_kinds()", "g_wear.kinds == std::map<int, std::vector<Item>>{{1, {{HAIR, 3}, {SHIRT, 1}}}}")
    compiler = shutil.which("clang++") or shutil.which("g++")
    if not compiler:
        check("face code builds and runs offline", False, "no C++ compiler")
        return
    with tempfile.TemporaryDirectory() as tmp:
        cpp, exe = Path(tmp) / "face_copy.cpp", Path(tmp) / "face_copy"
        cpp.write_text(code)
        slots = Path(tmp) / "slots"
        slots.mkdir()
        flags = ["-std=c++20", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-Wall", "-Wno-unused-function",
                 "-Wno-unused-variable", "-Wno-unused-but-set-variable", "-Wno-format-security", "-I", str(SRC)]
        b = subprocess.run([compiler, *flags, str(cpp), "-o", str(exe)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if b.returncode:
            print(b.stdout[-6000:])
            check("face code builds and runs offline", False, "build failed")
            return
        check("face code builds offline (clang, ASan + UBSan)", True)
        r = subprocess.run([str(exe), str(slots)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env={"ASAN_OPTIONS": "detect_leaks=1"})
        print(r.stdout.rstrip())
        m = re.search(r"(\d+) face checks passed, (\d+) failed", r.stdout)
        check("face behaviour checks (" + (m.group(1) + " passed, " + m.group(2) + " failed" if m else "no result") + ")", r.returncode == 0 and m is not None,
              "see the lines above")


build_and_run()
failed = [n for n, ok in results if not ok]
print(f"face_copy: {len(results) - len(failed)}/{len(results)} checks passed")
sys.exit(1 if failed else 0)

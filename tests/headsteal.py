"""head_bones (12-15): a copied head's teeth and head sliders - no game needed.

Part 1 reads the sources (switches, the Teeth group, the bone path, the tick). Part 2 builds teeth_fit.inc and measures
synthetic heads (own head vs a head whose mouth is lower and further back: the fit moves the teeth there; caps; a shape
that is no face). Part 3 builds the real teeth_fit_game.inc with stand-ins for the game's head meshes: the own head
measured once, a copied head fitted, Teeth Off, head_bones=0, the own head back, a head not in memory (searches). Part 4
reuses tests/face_copy.py's stand-ins with the real face_copy*.inc and face_pick.inc: the head size and ear sliders rest
under a copied head and come back with Undo and Restore, an older copy leaves them alone, head_teeth brings the donor's
teeth (file line, overlay, the story checks' view).

headmesh (12-15, test22/23: the finder only ever lists the two story heads, so Andy's and Ali's heads on Lucia were never
measured): Part 5 reads the sources (fm_worn_head, the switches, the tuck path). Part 6 builds teeth_fit.inc's any-kind
pieces (decode by axis mode, measure_at, pick_head, tuck). Part 7 builds the REAL fm_worn_head (facemesh.inc) over a
simulated body in memory: appearance list -> models -> blobs two steps away, a top, hair, the own story head, a mask and the
copied head in three details. Part 8 drives teeth_fit_game.inc: a copied head of another kind found and measured on the body,
fitted, kept (no re-reads), Undo; the stand-in only while (or when) it is not found; head_mesh=0; teeth_tuck."""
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


sculpt, creator, plugin, game, fit_inc = read("sculpt.inc"), read("creator.inc"), read("plugin.cpp"), read("teeth_fit_game.inc"), read("teeth_fit.inc")
facemesh = read("facemesh.inc")
face_inc, face_ui, pick_inc, cm = read("face_copy.inc"), read("face_copy_ui.inc"), read("face_pick.inc"), read("copy_modes.inc")

# ---- Part 1: the sources
check("modmee.ini head_bones=1 (default on) and head_teeth=0 (GUESS, off): struct, template, parsing",
      "bool head_bones = true;" in plugin and "bool head_teeth = false;" in plugin and '"head_bones=1\\n"' in plugin and '"head_teeth=0\\n"' in plugin
      and 'k == "head_bones"' in plugin and 'k == "head_teeth"' in plugin, "switch missing")
check("the Teeth group: Auto row (toggle), Up / down, Forward / back, Size on the teeth bones",
      all(s in sculpt for s in ('{"teeth_fit", "Teeth: fit the head worn"', '{"teeth_u", "Teeth up / down", "Teeth", {"fb_teeth_root_top", "fb_teeth_root_bot"}, FS_MU',
                                '{"teeth_f", "Teeth forward / back", "Teeth", {"fb_teeth_root_top", "fb_teeth_root_bot"}, FS_MF', '{"teeth_s", "Teeth size"')),
      "rows missing")
check("toggles steer no bone and never count as a moved slider (fs_any / fs_vals_any)",
      sculpt.count("!FS_CTLS[c].toggle && ") >= 2, "a toggle would bind an empty set")
bind = between(sculpt, "int fs_bind_set(", "\n}\n") or ""
check("Auto goes through the same bone moves as the sliders (fs_bind_set add FS_MU / FS_MF on the teeth roots, the tongue when it hangs elsewhere)",
      "const teethfit::Fit* teeth" in bind and 'add("fb_teeth_root_top", FS_MU, teeth->top_up' in bind and 'add("fb_teeth_root_bot", FS_MF' in bind
      and "fb_tongue_root" in bind and "fs_teeth_auto(v)" in bind, "not in the bone path")
check("the played body and its other bodies get Auto (fs_bind, FsXtra rebinding on g_tf_gen)",
      "tf_fit_for(g_who_played)" in sculpt and "tf_fit_for(x.who)" in sculpt and "x.tf_gen != g_tf_gen" in sculpt, "not passed")
tick = between(sculpt, "void fs_tick(", "\n}\n") or ""
check("tf_tick runs each tick right after the head meshes are routed (fs_mesh_tick), nothing polled on its own",
      "fs_mesh_tick(shared);\n    tf_tick();" in tick, "tick order")
check("teeth_fit_game.inc is included after copy_modes.inc (creator.inc)", '#include "copy_modes.inc"' in creator and '#include "teeth_fit_game.inc"' in creator
      and creator.index('#include "teeth_fit_game.inc"') > creator.index('#include "copy_modes.inc"'), "include")
face_rows = between(creator, "} else if (g_cc.page == P_FACE) {", "} else if (g_cc.page == P_PEOPLE && cc_people_edit()) {") or ""
check("the Face page shows the Auto row as Auto / Off with the note of what Auto did",
      "if (k.toggle)" in face_rows and '"Auto" : "Off"' in face_rows and "g_tf.note" in face_rows, "row")
setrow = between(creator, "case A_FS: {", "case A_CM:") or ""
check("pressing the Auto row switches it, a reset puts Auto back, and it is one Undo step (cc_mark before)",
      "if (k.toggle)" in setrow and "reset || g_fs_v[c] != 0 ? 0.f : k.lo" in setrow, "press")
check("the log names what Auto did: 'head bones: <head>'s mouth is N mm lower ... teeth moved'",
      '"head bones: %s"' in game and "teeth moved: upper" in fit_inc and "than \" + who + \"'s own (from the eye line)" in fit_inc, "log")
check("a Head copy says what happens to the teeth and head sliders (cpy_head -> fc_head_bones_note before Keep)",
      "fc_head_bones_note(cpy_his())" in (between(cm, "void cpy_head(", "\n}\n") or "") and "fc_head_bones_note" in face_ui, "note")
check("GUESS labels with T-lines in the code (T-HB1 own head, T-HB2 eye line, T-HB4 tongue, T-HB5 other kind, T-HB6 donor teeth)",
      all(t in (fit_inc + game + sculpt + plugin + pick_inc) for t in ("T-HB1", "T-HB2", "T-HB4", "T-HB5", "T-HB6")), "labels")

# ---- Part 5 (headmesh): the sources
worn_fn = between(facemesh, "bool fm_worn_head(", "\n}\n") or ""
check("headmesh: fm_worn_head walks the body's own list of pieces (entity +0x28, +0x150, count +0x28, list +0x30, 0x50 per piece, 3 models 0x18 apart, 2 steps)",
      all(x in worn_fn for x in ("ped + 0x28", "handler + 0x150", "app + 0x28", "app + 0x30", "size_t(e) * 10 + size_t(l) * 3", "node(a[i], b)")), "walk")
check("headmesh: any 0x4042 blob is taken by its own header (fm_parse) and axis mode +0x6C, decoded by teethfit::decode, the head picked by shape",
      "w0 != 0x4042" in worn_fn and "hdr + 0x6c" in worn_fn and "teethfit::decode(" in worn_fn and "teethfit::pick_head(" in worn_fn and "FM_SIG_L0" not in worn_fn, "blob kind")
check("headmesh: reads only, guarded (fm_copy), no __try in fm_worn_head itself (MSVC C2712), the own story head's piece never taken",
      "__try" not in worn_fn and "fm_write" not in worn_fn and "memcpy(reinterpret_cast<void*>" not in worn_fn and "own_pieces" in worn_fn, "reads")
check("headmesh: modmee.ini head_mesh=0 since test30 (shared base mesh, proven live; 1 and 2 still parse) and teeth_tuck=0 (struct, template, parsing)",
      "int head_mesh = 0;" in plugin and "int teeth_tuck = 0;" in plugin and '"head_mesh=0\\n"' in plugin and '"teeth_tuck=0\\n"' in plugin
      and 'c.head_mesh = v == "2" ? 2 : on ? 1 : 0;' in plugin and 'k == "teeth_tuck"' in plugin, "switch missing")
check("headmesh: tf_tick reads the worn head off the body before the stand-in, logs 'head bones: <name>'s head measured - mouth band ...', the note says so",
      "tf_worn_mesh(w, name, whoName)" in game and "'s head measured - %s" in game and "measured on the head worn" in game
      and game.index("tf_worn_mesh(w, name, whoName)") < game.index("GUESS (T-HB5): until (or unless)"), "route")
check("headmesh: teeth_tuck goes through the Size path (FS_SA) on the teeth roots and the tongue, a child bone not scaled twice",
      'add("fb_teeth_root_top", FS_SA, teeth->tuck' in bind and 'add("fb_teeth_root_bot", FS_SA, teeth->tuck' in bind and "!bot_under_top" in bind
      and 'add("fb_tongue_root", FS_SA, teeth->tuck' in bind, "tuck path")
check("headmesh: GUESS labels T-HM1 (other head kinds on the body), T-HM2 (model space), T-HM4 (tuck) in the code",
      all(t in (fit_inc + game + facemesh + plugin + sculpt) for t in ("T-HM1", "T-HM2", "T-HM4")), "labels")

compiler = shutil.which("clang++") or shutil.which("g++")
FLAGS = ["-std=c++20", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-Wall", "-Wno-unused-function",
         "-Wno-unused-variable", "-Wno-unused-but-set-variable", "-Wno-format-security", "-I", str(SRC)]


def run(name, code, args=()):
    if not compiler:
        check(name, False, "no C++ compiler")
        return
    with tempfile.TemporaryDirectory() as tmp:
        cpp, exe = Path(tmp) / "t.cpp", Path(tmp) / "t"
        cpp.write_text(code)
        b = subprocess.run([compiler, *FLAGS, str(cpp), "-o", str(exe)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if b.returncode:
            print(b.stdout[-6000:])
            check(name + " builds", False, "build failed")
            return
        slots = Path(tmp) / "slots"
        slots.mkdir()
        r = subprocess.run([str(exe), *[str(slots) if a == "@SLOTS@" else a for a in args]], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                           env={"ASAN_OPTIONS": "detect_leaks=1"})
        print(r.stdout.rstrip())
        m = re.search(r"(\d+) checks passed, (\d+) failed", r.stdout)
        check(name + " (" + (m.group(1) + " passed, " + m.group(2) + " failed" if m else "no result") + ")", r.returncode == 0 and m is not None and m.group(2) == "0",
              "see the lines above")


HEADS = r'''
// a synthetic head of the protagonists' kind: the middle line's front profile (and a copy 3 mm to each side), the back of
// the head far behind. nasion: the eye line's height above the nose tip; lip_back: the lips that much further back.
std::vector<double> head(float nasion = 0.040f, float lip_back = 0.f, float mouth_drop = 0.f)
{
    std::vector<double> P;
    auto put = [&](float x, float y, float z) { P.push_back(x), P.push_back(y), P.push_back(z); };
    const float tipY = -0.10f, tipZ = 0.70f;
    for (float dz = -0.095f; dz <= 0.09f; dz += 0.0005f) {
        float y;
        if (dz >= 0) y = dz <= nasion ? tipY + (0.024f / nasion) * dz : tipY + 0.024f - 0.4f * (dz - nasion);  // (the dip as deep for any height)
        else if (dz >= -0.02f) y = tipY - 1.2f * dz;
        else if (dz >= -0.06f) y = -0.085f + lip_back;
        else if (dz >= -0.09f) y = -0.080f;
        else y = -0.070f;
        (void)mouth_drop;
        for (float x : {-0.003f, 0.f, 0.003f}) put(x, y, tipZ + dz);
        put(0.f, 0.09f, tipZ + dz);  // the back of the head
    }
    for (int i = 0; i < 200; ++i) put(0.05f + 0.0001f * i, -0.02f, 0.62f + 0.0005f * i);  // a cheek, off the middle line
    return P;
}
'''

PURE = r'''
#include <cstdio>
#include "teeth_fit.inc"
static int pass_n = 0, fail_n = 0;
#define CHECK(...) do { if (__VA_ARGS__) ++pass_n; else { ++fail_n; printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (0)
@@HEADS@@
bool close_to(float a, float b, float t = 0.0006f) { return std::fabs(a - b) <= t; }
int main()
{
    const auto own = head(), worn = head(0.046f, 0.003f);
    const uint32_t n = static_cast<uint32_t>(own.size() / 3);
    const teethfit::Mouth a = teethfit::measure(own, n), b = teethfit::measure(worn, static_cast<uint32_t>(worn.size() / 3));
    CHECK(a.ok && b.ok);
    CHECK(close_to(a.tipY, -0.10f) && close_to(a.tipZ, 0.70f) && close_to(a.mZ, 0.605f, 0.001f));  // nose tip and menton as fs_landmarks
    CHECK(close_to(a.selZ, 0.74f, 0.0011f) && close_to(b.selZ, 0.746f, 0.0011f));             // the eye line (nasion)
    CHECK(close_to(a.upY, -0.085f) && close_to(b.upY, -0.082f) && a.upZ > a.loZ && a.upZ < a.tipZ && a.loZ > a.mZ);
    const teethfit::Fit f = teethfit::fit(a, b);
    // the worn head's mouth: 6 mm lower and 3 mm further back from its eye line than the own head's
    CHECK(close_to(f.top_up, -0.006f, 0.0012f) && close_to(f.bot_up, -0.006f, 0.0012f) && close_to(f.top_fwd, -0.003f) && close_to(f.bot_fwd, -0.003f) && !f.capped && f.on());
    const std::string s = teethfit::describe("Andy", "Lucia", f);
    CHECK(s.find("Andy's mouth is") == 0 && s.find("mm lower and") != std::string::npos && s.find("further back than Lucia's own (from the eye line)") != std::string::npos &&
          s.find("teeth moved: upper") != std::string::npos);
    // the same head: nothing moves
    const teethfit::Fit same = teethfit::fit(a, a);
    CHECK(!same.on() && teethfit::describe("Mia", "Lucia", same).find("teeth stay") != std::string::npos);
    // a far other head: capped at 15 mm
    const auto far = head(0.060f, 0.02f);
    const teethfit::Mouth c = teethfit::measure(far, static_cast<uint32_t>(far.size() / 3));
    const teethfit::Fit g = teethfit::fit(a, c);
    CHECK(c.ok && g.capped && std::fabs(g.top_fwd) <= teethfit::CAP && std::fabs(g.top_up) <= teethfit::CAP);
    // not a face: nothing measured, nothing moved
    std::vector<double> flat;
    for (int i = 0; i < 500; ++i) flat.push_back(0), flat.push_back(-0.1), flat.push_back(0.6 + 0.0001 * i);
    CHECK(!teethfit::measure(flat, 500).ok && !teethfit::fit(a, teethfit::measure(flat, 500)).on());
    CHECK(!teethfit::measure(own, n + 1).ok);  // a wrong size: refused, no read past the end
    // a face whose profile has no dip between nose and brow: no eye line, not measured
    auto nodip = head(0.07f);
    CHECK(!teethfit::measure(nodip, static_cast<uint32_t>(nodip.size() / 3)).ok);
    printf("%s: %d checks passed, %d failed\n", fail_n ? "FAIL" : "PASS", pass_n, fail_n);
    return fail_n ? 1 : 0;
}
'''

HEAD3D = r'''
// a symmetric synthetic head (head()'s middle-line profile, cheeks on both sides) moved by dx, dy, dz in the body's model space
std::vector<double> head3d(float nasion = 0.040f, float lip_back = 0.f, float dx = 0.f, float dy = 0.f, float dz = 0.f)
{
    std::vector<double> P = head(nasion, lip_back);
    const size_t n = P.size() / 3;
    for (size_t i = 0; i < n; ++i)
        if (P[3 * i] >= 0.05) P.push_back(-P[3 * i]), P.push_back(P[3 * i + 1]), P.push_back(P[3 * i + 2]);  // the other cheek
    for (size_t i = 0; i < P.size(); i += 3) P[i] += dx, P[i + 1] += dy, P[i + 2] += dz;
    return P;
}
// a hair cap: head-sized, no face on the middle line below the brow
std::vector<double> hair3d()
{
    std::vector<double> P;
    for (int i = 0; i <= 60; ++i)
        for (int j = 0; j <= 30; ++j) {
            const double a = 3.14159 * i / 60, b = 1.5708 * j / 30;
            P.push_back(0.09 * std::cos(a) * std::cos(b)), P.push_back(-0.11 * std::sin(a) * std::cos(b) + 0.0), P.push_back(0.72 + 0.10 * std::sin(b));
            P.push_back(0.09 * std::cos(a) * std::cos(b)), P.push_back(0.11 * std::sin(a) * std::cos(b) + 0.0), P.push_back(0.72 + 0.10 * std::sin(b) - 0.06);
        }
    return P;
}
// a top: body-sized
std::vector<double> top3d()
{
    std::vector<double> P;
    for (int i = 0; i < 3000; ++i) P.push_back(-0.58 + 1.16 * (i % 100) / 99.0), P.push_back(-0.12 + 0.24 * ((i / 100) % 10) / 9.0), P.push_back(0.0 + 0.45 * (i / 1000) / 2.0);
    return P;
}
// P (model X, Y, Z) into a blob's words for an axis mode: base and step per slot, slots 0/1 24-bit, slot 2 16-bit
void encode(const std::vector<double>& P, uint32_t mode, std::vector<uint64_t>& w, float base[3], float step[3])
{
    int s[3];
    teethfit::axes(mode, s[0], s[1], s[2]);
    const size_t n = P.size() / 3;
    double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
    for (size_t i = 0; i < n; ++i)
        for (int k = 0; k < 3; ++k) lo[s[k]] = std::min(lo[s[k]], P[3 * i + k]), hi[s[k]] = std::max(hi[s[k]], P[3 * i + k]);
    const double top[3] = {16777215.0, 16777215.0, 65535.0};
    for (int k = 0; k < 3; ++k) base[k] = float(lo[k]), step[k] = float(std::max(hi[k] - lo[k], 1e-6) / top[k]);
    w.assign(n, 0);
    for (size_t i = 0; i < n; ++i) {
        uint32_t q[3];
        for (int k = 0; k < 3; ++k) {
            const double t = std::round((P[3 * i + k] - base[s[k]]) / step[s[k]]);
            q[s[k]] = uint32_t(std::clamp(t, 0.0, top[s[k]]));
        }
        w[i] = (uint64_t(q[0] >> 8) << 16) | uint64_t(q[0] & 0xff) | (uint64_t((q[1] >> 8) & 0xffff) << 32) | (uint64_t(q[1] & 0xff) << 8) | (uint64_t(q[2] & 0xffff) << 48);
    }
}
'''

ANY = r'''
#include <cstdio>
#include "teeth_fit.inc"
static int pass_n = 0, fail_n = 0;
#define CHECK(...) do { if (__VA_ARGS__) ++pass_n; else { ++fail_n; printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (0)
@@HEADS@@
@@HEAD3D@@
bool close_to(float a, float b, float t = 0.0006f) { return std::fabs(a - b) <= t; }
teethfit::Cand cand(const std::vector<double>& P, bool own = false)
{
    teethfit::Cand c;
    c.n = uint32_t(P.size() / 3), c.own = own;
    std::vector<uint64_t> w;
    float base[3], step[3];
    encode(P, 0, w, base, step);
    std::vector<double> Q;
    teethfit::decode(w.data(), c.n, base, step, 0, Q, c.lo, c.hi);
    if (teethfit::head_box(c.lo, c.hi)) c.m = teethfit::measure_at(Q, c.n, c.lo, c.hi, c.cx);
    return c;
}
int main()
{
    const auto own = head3d(), worn = head3d(0.046f, 0.003f, 0.f, 0.004f, 0.08f);  // a man's head: 8 cm higher in the body's space
    const uint32_t n = uint32_t(own.size() / 3);
    const teethfit::Mouth a = teethfit::measure(own, n);
    CHECK(a.ok);
    // every axis mode decodes back to the same head (within the quantisation) and measures the same
    for (uint32_t mode = 0; mode < 3; ++mode) {
        std::vector<uint64_t> w;
        float base[3], step[3], lo[3], hi[3], cx = 1;
        encode(worn, mode, w, base, step);
        std::vector<double> P;
        CHECK(teethfit::decode(w.data(), uint32_t(w.size()), base, step, mode, P, lo, hi) && P.size() == worn.size());
        double err = 0;
        for (size_t i = 0; i < P.size(); ++i) err = std::max(err, std::fabs(P[i] - worn[i]));
        CHECK(err < 0.00002);
        CHECK(teethfit::head_box(lo, hi) && close_to(lo[2], 0.605f + 0.08f, 0.001f));
        const teethfit::Mouth m = teethfit::measure_at(P, uint32_t(P.size() / 3), lo, hi, cx);
        CHECK(m.ok && cx == 0 && close_to(m.selZ, 0.746f + 0.08f, 0.0011f));
        const teethfit::Fit f = teethfit::fit(a, m);  // the 8 cm and 4 mm of where it sits cancel: from each head's eye line
        CHECK(close_to(f.top_up, -0.006f, 0.0012f) && close_to(f.top_fwd, -0.003f) && !f.capped);
    }
    // a mode the format does not have: not read
    {
        std::vector<uint64_t> w(10);
        float base[3] = {}, step[3] = {1, 1, 1}, lo[3], hi[3];
        std::vector<double> P;
        CHECK(!teethfit::decode(w.data(), 10, base, step, 3, P, lo, hi) && !teethfit::decode(nullptr, 10, base, step, 0, P, lo, hi));
        const float nan_base[3] = {NAN, 0, 0};
        CHECK(!teethfit::decode(w.data(), 10, nan_base, step, 0, P, lo, hi));
    }
    // a head off the middle (x + 2 cm): measure() misses its middle line, measure_at() takes the box centre
    {
        const auto off = head3d(0.040f, 0.f, 0.02f);
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, cx = 0;
        for (size_t i = 0; i < off.size(); i += 3)
            for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], float(off[i + k])), hi[k] = std::max(hi[k], float(off[i + k]));
        CHECK(!teethfit::measure(off, uint32_t(off.size() / 3)).ok);
        const teethfit::Mouth m = teethfit::measure_at(off, uint32_t(off.size() / 3), lo, hi, cx);
        CHECK(m.ok && close_to(cx, 0.02f, 0.0002f) && !teethfit::fit(a, m).on());
    }
    // pick_head: the head among a body's blobs
    {
        std::vector<double> lod1;  // (fewer vertices, the same face: two of every three)
        for (size_t i = 0; i < worn.size() / 3; ++i) if (i % 3 != 2) lod1.insert(lod1.end(), worn.begin() + 3 * i, worn.begin() + 3 * i + 3);
        std::vector<teethfit::Cand> c = {cand(top3d()), cand(hair3d()), cand(own, true), cand(lod1), cand(worn), cand(head3d(0.05f, 0.f, 0.f, 0.f, 0.40f))};
        c[3].n = 2500, c[4].n = 7000, c[5].n = 9000;  // the copied head's details; a head-shaped mask 40 cm away with the most vertices
        CHECK(!teethfit::is_head(c[0]) && !teethfit::is_head(c[1]) && !teethfit::is_head(c[2]) && teethfit::is_head(c[4]) && teethfit::is_head(c[5]));
        CHECK(teethfit::pick_head(c, a) == 4);     // the eye line nearest to the own head's, the highest detail of it
        CHECK(teethfit::pick_head(c, teethfit::Mouth{}) == 5);  // own not measured: the most vertices
        c[4].n = 2000;
        CHECK(teethfit::pick_head(c, a) == 3);     // (the details of one head: the one with more vertices)
        std::vector<teethfit::Cand> none = {cand(top3d()), cand(own, true)};
        CHECK(teethfit::pick_head(none, a) == -1 && teethfit::pick_head({}, a) == -1);
        teethfit::Cand small = cand(worn);
        small.n = 700;
        CHECK(!teethfit::is_head(small));          // a far low detail is not taken
    }
    // the band said for the log
    CHECK(teethfit::say_band(a).find("mouth band ") == 0 && teethfit::say_band(a).find("(upper teeth)") != std::string::npos);
    // GUESS T-HM4: teeth_tuck 0 never, 1 when capped, 2 always; on() and the log say it
    {
        const auto far = head3d(0.060f, 0.02f);
        teethfit::Fit g = teethfit::fit(a, teethfit::measure(far, uint32_t(far.size() / 3)));
        CHECK(g.capped && !teethfit::tuck(g, 0) && g.tuck == 0);
        CHECK(teethfit::tuck(g, 1) && g.tuck == teethfit::TUCK && teethfit::describe("Ali", "Lucia", g).find("35 % smaller inside the closed mouth (GUESS T-HM4") != std::string::npos);
        teethfit::Fit h = teethfit::fit(a, teethfit::measure(worn, uint32_t(worn.size() / 3)));
        CHECK(!teethfit::tuck(h, 1) && teethfit::tuck(h, 2) && h.tuck == teethfit::TUCK);
        teethfit::Fit z;
        z.tuck = teethfit::TUCK;
        CHECK(z.on() && !(z == teethfit::Fit{}) && !z.close_to(teethfit::Fit{}));
    }
    printf("%s: %d checks passed, %d failed\n", fail_n ? "FAIL" : "PASS", pass_n, fail_n);
    return fail_n ? 1 : 0;
}
'''

WALK = r'''
// The real fm_worn_head (facemesh.inc) over a simulated body in memory.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>
static int pass_n = 0, fail_n = 0;
#define CHECK(...) do { if (__VA_ARGS__) ++pass_n; else { ++fail_n; printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (0)
// ---- Windows, stood in: the simulated address space
typedef void* HANDLE;
typedef size_t SIZE_T;
struct MEMORY_BASIC_INFORMATION { void* BaseAddress; void* AllocationBase; unsigned long AllocationProtect; size_t RegionSize; unsigned long State, Protect, Type; };
constexpr unsigned long MEM_COMMIT = 0x1000;
std::map<uintptr_t, std::vector<uint8_t>> g_ram;  // start -> bytes
constexpr uintptr_t RES_LO = 0x2F00000000ull, RES_HI = 0x3500000000ull;
int g_reads = 0, g_queries = 0;
bool sim_read(void* dst, uintptr_t src, size_t n)
{
    ++g_reads;
    auto it = g_ram.upper_bound(src);
    if (it == g_ram.begin()) return false;
    --it;
    if (src < it->first || src + n > it->first + it->second.size()) return false;
    memcpy(dst, it->second.data() + (src - it->first), n);
    return true;
}
HANDLE GetCurrentProcess() { return nullptr; }
bool ReadProcessMemory(HANDLE, const void* a, void* dst, SIZE_T n, SIZE_T* got) { const bool ok = sim_read(dst, reinterpret_cast<uintptr_t>(a), n); if (got) *got = ok ? n : 0; return ok; }
SIZE_T VirtualQuery(const void* p, MEMORY_BASIC_INFORMATION* m, SIZE_T)
{
    ++g_queries;
    const uintptr_t a = reinterpret_cast<uintptr_t>(p);
    *m = {};
    if (a >= RES_LO && a < RES_HI) {  // the resource memory: one reservation of 24 GiB
        m->BaseAddress = reinterpret_cast<void*>(RES_LO), m->AllocationBase = reinterpret_cast<void*>(RES_LO), m->RegionSize = RES_HI - RES_LO, m->State = MEM_COMMIT;
        return sizeof *m;
    }
    auto it = g_ram.upper_bound(a);
    if (it == g_ram.begin()) return 0;
    --it;
    if (a >= it->first + it->second.size()) return 0;
    m->BaseAddress = m->AllocationBase = reinterpret_cast<void*>(it->first), m->RegionSize = it->second.size(), m->State = MEM_COMMIT;
    return sizeof *m;
}
bool fm_copy(void* dst, uintptr_t src, size_t n) { return sim_read(dst, src, n); }
#include "teeth_fit.inc"
@@FMBLOB@@
@@FMNAME@@
@@FMPARSE@@
const char* FM_WHO[2] = {"Lucia", "Jason"};
struct FmOurs { std::vector<uint64_t> orig, cur; };
std::map<uintptr_t, FmOurs> g_fm_ours;
@@WORN@@
@@HEADS@@
@@HEAD3D@@
void put64(uintptr_t at, uint64_t v) { auto it = --g_ram.upper_bound(at); memcpy(it->second.data() + (at - it->first), &v, 8); }
void put32(uintptr_t at, uint32_t v) { auto it = --g_ram.upper_bound(at); memcpy(it->second.data() + (at - it->first), &v, 4); }
void region(uintptr_t at, size_t n) { g_ram[at].assign(n, 0); }
// a 0x4042 blob at `at`: header (stream table: positions to slot 1's offset, normals at slot 2), base / mode / step, words
void blob(uintptr_t at, const std::vector<double>& P, uint32_t mode, uint64_t nrm8)
{
    std::vector<uint64_t> w;
    float base[3], step[3];
    encode(P, mode, w, base, step);
    const uint32_t n = uint32_t(w.size()), off1 = 0x80 + n * 8, off2 = off1 + n * 4;
    region(at, off2 + 8);
    put32(at, 0x4042);
    put32(at + 4, ((off1 / 2) << 8) | 0x26);
    put32(at + 8, ((off2 / 2) << 8) | 0x21);
    auto it = g_ram.find(at);
    memcpy(it->second.data() + 0x60, base, 12);
    put32(at + 0x6c, mode);
    memcpy(it->second.data() + 0x70, step, 12);
    memcpy(it->second.data() + 0x80, w.data(), size_t(n) * 8);
    put64(at + off2, nrm8);
}
// a model whose blob is two steps away (model +0xb0 -> node, node +0x368 -> blob), or one (model +0x20 -> blob)
void model(uintptr_t at, uintptr_t blob_at, bool one_step = false)
{
    region(at, 0x400);
    if (one_step) { put64(at + 0x20, blob_at); return; }
    region(at + 0x1000, 0x400);
    put64(at + 0xb0, at + 0x1000);
    put64(at + 0x1000 + 0x368, blob_at);
}
constexpr uintptr_t PED = 0x10000000, HANDLER = 0x10010000, APP = 0x10020000, ARR = 0x10030000;
void body(uint32_t pieces)
{
    g_ram.clear();
    region(PED, 0x100), region(HANDLER, 0x200), region(APP, 0x100), region(ARR, 0x50 * 64);
    put64(PED + 0x28, HANDLER), put64(HANDLER + 0x150, APP), put32(APP + 0x28, pieces), put64(APP + 0x30, ARR);
}
void piece(int e, int lod, uintptr_t model_at) { put64(ARR + 0x50 * e + 0x18 * lod, model_at); }
int main()
{
    const auto own = head3d(), andy = head3d(0.046f, 0.003f, 0.f, 0.004f, 0.08f);
    const teethfit::Mouth om = teethfit::measure(own, uint32_t(own.size() / 3));
    CHECK(om.ok);
    // the body: 0 a top (clothing mode 1), 1 hair (head-sized, no face), 2 the own story head (Lucia's first normals), 3 the
    // copied head in three details (low first; the highest in mode 2, the middle one one step away), 4 a head-shaped mask
    // far above with the most vertices, 5 a model outside the resource memory
    body(6);
    uintptr_t r = RES_LO + 0x1000000;
    auto add = [&](int e, int lod, const std::vector<double>& P, uint32_t mode, uint64_t nrm, bool one = false) {
        const uintptr_t m = r, b = r + 0x100000;
        r += 0x400000;
        blob(b, P, mode, nrm);
        model(m, b, one);
        piece(e, lod, m);
    };
    add(0, 2, top3d(), 1, 0x9f4d95ff9f1dae04ull);
    add(1, 2, hair3d(), 0, 0x1111);
    add(2, 2, own, 0, 0x801281edbef24a2bull);
    std::vector<double> andy1;  // a lower detail: two of every three vertices
    for (size_t i = 0; i < andy.size() / 3; ++i) if (i % 3 != 2) andy1.insert(andy1.end(), andy.begin() + 3 * i, andy.begin() + 3 * i + 3);
    add(3, 0, std::vector<double>(andy.begin(), andy.begin() + 3 * 700), 0, 0x2222);  // (700 vertices: too few to count)
    add(3, 1, andy1, 0, 0x3333, true);
    add(3, 2, andy, 2, 0x4444);
    add(4, 2, head3d(0.05f, 0.f, 0.f, 0.f, 0.40f), 0, 0x5555);
    region(0x20000000, 0x400);
    piece(5, 2, 0x20000000);
    FmWorn w;
    CHECK(fm_worn_head(PED, 0, om, 0, w));
    const uint32_t n_andy = uint32_t(andy.size() / 3);
    CHECK(w.piece == 3 && w.n == n_andy && w.mode == 2 && w.pieces == 6 && w.nrm8 == 0x4444 && w.m.ok && w.blobs >= 6);
    CHECK(std::fabs(w.m.selZ - (om.selZ + 0.086f)) < 0.0015f && std::fabs(w.lo[2] - (0.605f + 0.08f)) < 0.001f);
    const teethfit::Fit f = teethfit::fit(om, w.m);
    CHECK(f.top_up < -0.004f && f.top_fwd < -0.002f && !f.capped);
    // the own head is never taken, even alone
    body(3);
    r = RES_LO + 0x1000000;
    add(0, 2, top3d(), 1, 1), add(2, 2, own, 0, 0x801281ed23f92389ull);
    CHECK(!fm_worn_head(PED, 0, om, 0, w) && w.why.find("none shaped like a head other than the own story head") != std::string::npos && w.own_only);
    // ... but Lucia's head on Jason is a head (his own is the one never taken)
    CHECK(fm_worn_head(PED, 1, teethfit::Mouth{}, 0, w) && w.piece == 2);
    // the own head is told by where it was measured (own_at), not by its first normals: a woman's head of the story heads'
    // kind (the same first normals, another shape) at another address is a copied head; her own head at a new address is
    // still hers by its shape (same_shape)
    body(3);
    r = RES_LO + 0x1000000;
    const uintptr_t her_blob = r + 0x100000;
    add(0, 2, own, 0, 0x801281edbef24a2bull);
    add(1, 2, head3d(0.044f, 0.002f), 0, 0x801281edbef24a2bull);  // "Ali": named Lucia by her normals
    add(2, 2, top3d(), 1, 3);
    CHECK(fm_worn_head(PED, 0, om, her_blob, w) && w.piece == 1);
    CHECK(!fm_worn_head(PED, 0, om, 0, w));  // (own_at not known: both named hers - as before, nothing taken)
    CHECK(fm_worn_head(PED, 0, om, 0x2F00000010ull, w) && w.piece == 1);  // (her own moved: still hers by its shape)
    // our face-slider shape in her head: its game words are measured (g_fm_ours), so it is still hers by its shape
    {
        auto& ram = g_ram[her_blob];
        std::vector<uint64_t> orig((ram.size() - 0x80) / 12), cur;
        memcpy(orig.data(), ram.data() + 0x80, orig.size() * 8);
        cur = orig;
        {  // the lips 8 mm forward (as a lip slider would): decoded, moved, encoded on the blob's own grid (mode 0: slots z, y, x)
            float base[3], step[3], lo[3], hi[3];
            memcpy(base, ram.data() + 0x60, 12), memcpy(step, ram.data() + 0x70, 12);
            std::vector<double> P;
            teethfit::decode(cur.data(), uint32_t(cur.size()), base, step, 0, P, lo, hi);
            for (size_t i = 0; i < cur.size(); ++i) {
                if (std::fabs(P[3 * i]) < 0.006 && P[3 * i + 2] < 0.70 - 0.01 && P[3 * i + 2] > 0.70 - 0.06 && P[3 * i + 1] < 0) P[3 * i + 1] -= 0.008;
                const uint32_t a = uint32_t(std::lround((P[3 * i + 2] - base[0]) / step[0])), b = uint32_t(std::lround((P[3 * i + 1] - base[1]) / step[1])),
                               c = uint32_t(std::lround((P[3 * i] - base[2]) / step[2]));
                cur[i] = (uint64_t(a >> 8) << 16) | uint64_t(a & 0xff) | (uint64_t((b >> 8) & 0xffff) << 32) | (uint64_t(b & 0xff) << 8) | (uint64_t(c & 0xffff) << 48);
            }
        }
        memcpy(ram.data() + 0x80, cur.data(), cur.size() * 8);
        FmWorn w2;
        const bool without = fm_worn_head(PED, 0, om, 0x2F00000010ull, w2);
        CHECK(!(without && w2.piece == 1));  // (read as it is now, her head is not her shape: the wrong one would be taken)
        g_fm_ours[her_blob] = {orig, cur};
        CHECK(fm_worn_head(PED, 0, om, 0x2F00000010ull, w) && w.piece == 1);
        g_fm_ours.clear();
    }
    // a head whose blob is three steps from its model (no blob two steps from that piece)
    body(2);
    r = RES_LO + 0x1000000;
    region(r, 0x400), region(r + 0x1000, 0x400), region(r + 0x2000, 0x400);
    put64(r + 0x8, r + 0x1000), put64(r + 0x1000 + 0x8, r + 0x2000);
    blob(r + 0x100000, andy, 0, 7);
    put64(r + 0x2000 + 0x10, r + 0x100000);  // three steps away
    piece(1, 2, r);
    CHECK(fm_worn_head(PED, 0, om, 0, w) && w.deep && w.piece == 1);  // GUESS T-HM1b: one step more from a piece with no blob
    // four steps away: not found (said why)
    body(2);
    r = RES_LO + 0x1000000;
    region(r, 0x400), region(r + 0x1000, 0x400), region(r + 0x2000, 0x400), region(r + 0x3000, 0x400);
    put64(r + 0x8, r + 0x1000), put64(r + 0x1000 + 0x8, r + 0x2000), put64(r + 0x2000 + 0x8, r + 0x3000);
    blob(r + 0x100000, andy, 0, 7);
    put64(r + 0x3000 + 0x10, r + 0x100000);
    piece(1, 2, r);
    CHECK(!fm_worn_head(PED, 0, om, 0, w) && w.why.find("no vertex blob two steps") != std::string::npos &&
          w.why.find("pieces with no blob of 800+ vertices two steps away: 1") != std::string::npos && !w.deep);
    // test29 (live test28: the own story head stayed listed on the body for 40 s while Ali's head was worn): the fallback is
    // taken even while the own head is listed - the head three steps from a piece without a blob is found
    body(3);
    r = RES_LO + 0x1000000;
    add(0, 2, own, 0, 0x801281edbef24a2bull);
    region(r, 0x400), region(r + 0x1000, 0x400), region(r + 0x2000, 0x400);
    put64(r + 0x8, r + 0x1000), put64(r + 0x1000 + 0x8, r + 0x2000);
    blob(r + 0x100000, andy, 0, 7);
    put64(r + 0x2000 + 0x10, r + 0x100000);
    piece(2, 2, r);
    CHECK(fm_worn_head(PED, 0, om, 0, w) && w.deep && w.piece == 2);
    // a head-sized blob with no face: named in the reason
    body(1);
    r = RES_LO + 0x1000000;
    add(0, 2, hair3d(), 0, 9);
    CHECK(!fm_worn_head(PED, 0, om, 0, w) && w.why.find("head-sized but no face found in:") != std::string::npos && !w.own_only);
    // nothing to read: a person without an appearance, a broken list, no person
    g_ram.clear();
    CHECK(!fm_worn_head(PED, 0, om, 0, w) && w.why == "no appearance on the body" && !fm_worn_head(0, 0, om, 0, w));
    body(65);
    CHECK(!fm_worn_head(PED, 0, om, 0, w) && w.why == "no list of pieces on the body");
    body(4);  // a list that runs past what can be read
    g_ram[ARR].resize(0x50 * 2);
    CHECK(!fm_worn_head(PED, 0, om, 0, w) && w.why == "the list of pieces could not be read");
    // a blob header that lies (vertex count past the readable bytes, an unknown axis mode): skipped, nothing read past it
    body(2);
    r = RES_LO + 0x1000000;
    add(0, 2, andy, 0, 1);
    put32(r - 0x400000 + 0x100000 + 0x6c, 7);  // mode 7
    add(1, 2, andy, 0, 2);
    g_ram[r - 0x400000 + 0x100000].resize(0x80 + 100 * 8);  // its words cut short
    CHECK(!fm_worn_head(PED, 0, om, 0, w));
    printf("%s: %d checks passed, %d failed\n", fail_n ? "FAIL" : "PASS", pass_n, fail_n);
    return fail_n ? 1 : 0;
}
'''


GAME = r'''
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>
static int pass_n = 0, fail_n = 0;
#define CHECK(...) do { if (__VA_ARGS__) ++pass_n; else { ++fail_n; printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (0)
constexpr uint32_t PERSCHAR_LUCIA = 0xd058819f, PERSCHAR_JASON = 0x072b3ff4;
struct Item { uint32_t h = 0, v = 0; bool operator==(const Item& o) const { return h == o.h && v == o.v; } };
#include "face_copy.inc"
#include "teeth_fit.inc"
std::vector<std::string> g_log;
void logf(const char* f, ...) { char b[2000]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); g_log.push_back(b); }
bool logged(const char* part) { for (auto& l : g_log) if (l.find(part) != std::string::npos) return true; return false; }
@@HEADS@@
// ---- facemesh.inc, stood in: blobs in memory and the head each character's sliders shape
struct FmBlob { uintptr_t at = 0; uint32_t n = 0; float base[3] = {}, step[3] = {}; uint64_t nrm8 = 0; };
struct FmHead { uintptr_t at = 0; uint32_t n = 0; std::vector<uint64_t> orig, cur; std::vector<double> P; bool mine = false; };
struct FmOurs { std::vector<uint64_t> orig, cur; };
std::map<uintptr_t, FmOurs> g_fm_ours;
std::vector<FmBlob> g_fm_blobs;
FmHead g_fmh[2];
const char* FM_WHO[2] = {"Lucia", "Jason"};
std::map<uintptr_t, std::vector<double>> g_mem;  // a blob's decoded positions
const char* fm_name(uint64_t n) { return n == 1 ? "Lucia (player_story000_00_head)" : n == 2 ? "Jason (player_story000_01_head)" : "?"; }
bool fm_take(FmHead& h, const FmBlob& b) { h = {}; h.at = b.at, h.n = b.n; h.P = g_mem[b.at]; h.orig.assign(b.n, 7); return true; }
void fm_decode_all(FmHead&) {}
struct { std::atomic<int> state{0}; } g_fmf;
int g_finds = 0;
void fm_find_start(bool) { ++g_finds; }
// ---- the editor, stood in
struct { bool head_bones = true, head_teeth = false; int head_mesh = 1, teeth_tuck = 0; } g_cfg;
struct WearSet { facecopy::Face face; } g_wear;
int g_look = -1, g_headfrom = -1;
int cc_look_now() { return g_look; }
int cc_head_now() { return g_headfrom; }
bool fc_resting() { return g_wear.face.on() && g_look != -1; }
struct PTag { int sex; };
std::map<uint64_t, int> g_sex = {{0xa1, 2}, {0xb2, 1}};
int wd_sex_of_model(uint64_t m) { return g_sex.count(m) ? g_sex[m] : 0; }
int g_look_sex = 2;
int wd_main_sex(uint32_t) { return g_look_sex; }
const PTag* cc_tag(const std::string&) { return nullptr; }
int cc_sex(const std::string& model, const PTag*) { return model.find("_m_") != std::string::npos ? 2 : 1; }
std::vector<std::pair<std::string, std::string>> g_people = {{"a_m_y_andy", "Andy"}, {"a_f_y_mia", "Mia"}};
uint32_t g_who_played = PERSCHAR_LUCIA, g_cc_who = PERSCHAR_LUCIA;
bool g_load_now = false;
bool bs_game_switching() { return false; }
int fs_mesh_who() { return g_cc_who == PERSCHAR_JASON ? 1 : 0; }
constexpr int FS_N = 3, FS_TEETH_FIT = 1;
float g_fs_v[FS_N] = {};
inline bool fs_teeth_auto(const float* v) { return v[FS_TEETH_FIT] == 0; }
bool g_fs_dirty = false;
uint32_t g_tf_gen = 0;
double g_now = 100;
@@HEAD3D@@
// ---- facemesh.inc fm_worn_head, stood in: the head mesh the body wears (g_worn; empty: none found on the body)
struct FmWorn { uintptr_t at = 0; uint32_t n = 0, mode = 0; int piece = -1; uint32_t pieces = 0; uint64_t nrm8 = 0; float lo[3] = {}, hi[3] = {}, cx = 0; teethfit::Mouth m; size_t blobs = 0; bool own_only = false, deep = false; std::string why; };
std::vector<double> g_worn;
bool g_worn_own_only = false;  // the body shows only its own story head (the copy not on yet)
int g_worn_calls = 0;
uintptr_t g_body = 0x7000;
uintptr_t player_ptr() { return g_body; }
uintptr_t real_player_ptr() { return g_body; }
uintptr_t g_worn_own_at = 0;
bool fm_worn_head(uintptr_t ped, int own_w, const teethfit::Mouth& own, uintptr_t own_at, FmWorn& out)
{
    ++g_worn_calls;
    g_worn_own_at = own_at;
    out = FmWorn{};
    if (g_worn_own_only) { out.own_only = true, out.why = "12 vertex blobs on 23 pieces, none shaped like a head other than the own story head"; return false; }
    if (ped != g_body || g_worn.empty()) { out.why = "no vertex blob two steps from any of the 23 pieces"; return false; }
    std::vector<teethfit::Cand> c(1);
    c[0].n = uint32_t(g_worn.size() / 3), c[0].piece = 4;
    std::vector<uint64_t> w;
    float base[3], step[3];
    encode(g_worn, 0, w, base, step);
    std::vector<double> P;
    teethfit::decode(w.data(), c[0].n, base, step, 0, P, c[0].lo, c[0].hi);
    c[0].m = teethfit::measure_at(P, c[0].n, c[0].lo, c[0].hi, c[0].cx);
    if (teethfit::pick_head(c, own) != 0) { out.why = "1 vertex blobs on 23 pieces, none shaped like a head"; return false; }
    out.at = 0x2F50000000ull, out.n = c[0].n, out.piece = 4, out.pieces = 23, out.m = c[0].m, out.blobs = 31;
    memcpy(out.lo, c[0].lo, 12), memcpy(out.hi, c[0].hi, 12);
    (void)own_w;
    return true;
}
bool g_foreign = false;
@@GAME@@
FmBlob blob(uintptr_t at, const std::vector<double>& P, uint64_t nrm) { g_mem[at] = P; FmBlob b; b.at = at, b.n = uint32_t(P.size() / 3), b.nrm8 = nrm; return b; }
void wear_head(const FmBlob& b) { FmHead h; fm_take(h, b); g_fmh[0] = h; }
void tick(int n = 1) { for (int i = 0; i < n; ++i) { tf_tick(); g_now += 0.1; } }
int main()
{
    const FmBlob lucia = blob(0x10000, head(), 1), andy = blob(0x20000, head(0.046f, 0.003f), 0);
    g_fm_blobs = {lucia, andy};
    // her own head on: measured, nothing to fit
    wear_head(lucia);
    tick();
    CHECK(g_tf.own[0].ok && logged("Lucia's own head measured") && !tf_fit_for(PERSCHAR_LUCIA) && g_tf.note.find("own head") != std::string::npos);
    // Copy -> Head: Andy's face on her; his head is what the body wears
    g_wear.face.model = 0xa1, g_wear.face.name = "Andy", g_wear.face.pieces = {{0x1234, 1}}, g_wear.face.places = {facecopy::P_HEAD};
    wear_head(andy);
    g_fs_dirty = false;
    const uint32_t gen = g_tf_gen;
    tick();
    const teethfit::Fit* f = tf_fit_for(PERSCHAR_LUCIA);
    CHECK(f && f->top_up < -0.004f && f->top_fwd < -0.002f && g_fs_dirty && g_tf_gen == gen + 1);
    CHECK(logged("head bones: Andy's mouth is") && logged("mm lower and") && logged("teeth moved") && g_tf.note.find("Andy's mouth") != std::string::npos);
    CHECK(!tf_fit_for(PERSCHAR_JASON));  // only the character it was measured for
    // nothing new: no rebinding each tick
    g_fs_dirty = false;
    tick(5);
    CHECK(!g_fs_dirty && g_tf_gen == gen + 1 && tf_fit_for(PERSCHAR_LUCIA));
    // the Teeth row on Off: Auto lets go (bound again without it)
    g_fs_v[FS_TEETH_FIT] = -1;
    tick();
    CHECK(!tf_fit_for(PERSCHAR_LUCIA) && g_fs_dirty && logged("the Teeth row is on Off"));
    g_fs_v[FS_TEETH_FIT] = 0, g_fs_dirty = false;
    tick();
    CHECK(tf_fit_for(PERSCHAR_LUCIA) && g_fs_dirty);
    // head_bones=0: as before (and the head sliders' switch follows it)
    CHECK(facecopy::g_head_keys);
    g_cfg.head_bones = false, g_fs_dirty = false;
    tick();
    CHECK(!tf_fit_for(PERSCHAR_LUCIA) && g_fs_dirty && !facecopy::g_head_keys && logged("head_bones=0"));
    g_cfg.head_bones = true;
    tick();
    CHECK(tf_fit_for(PERSCHAR_LUCIA) && facecopy::g_head_keys && !facecopy::g_head_teeth);
    g_cfg.head_teeth = true;
    tick();
    CHECK(facecopy::g_head_teeth);
    g_cfg.head_teeth = false;
    // Undo / the own head back: Auto off at once, the teeth where the game puts them
    g_wear.face = {};
    wear_head(lucia);
    g_fs_dirty = false;
    tick();
    CHECK(!tf_fit_for(PERSCHAR_LUCIA) && g_fs_dirty && logged("Lucia's own head again"));
    // a whole look (Everything) whose head is not among the blobs yet: searched for (4 times at most), the teeth stay
    g_look = 0;
    FmBlob mia = blob(0x30000, head(0.043f), 0);
    g_fmh[0] = {};
    g_finds = 0;
    tick(2);
    CHECK(!tf_fit_for(PERSCHAR_LUCIA));
    g_now += 3;
    tick();
    CHECK(g_finds == 1 && logged("not found among the heads in memory yet"));
    for (int i = 0; i < 12; ++i) { g_now += 16; tick(); }  // (the searches, and the looks on the body: TF_MESH_TRIES)
    CHECK(g_finds == 4 && logged("was not found among the heads of this kind") && logged("nor on the body (no vertex blob") && !tf_fit_for(PERSCHAR_LUCIA));
    CHECK(g_worn_calls == TF_MESH_TRIES && logged("head mesh is not found on the body yet") && logged("no more looks for it (GUESS T-HM1)"));
    // GUESS T-HB5: Jason's story head in memory stands in for a man's head that cannot be measured
    const FmBlob jason = blob(0x40000, head(0.047f, 0.002f), 2);
    g_fm_blobs.push_back(jason);
    tick();
    CHECK(g_tf.own[1].ok && tf_fit_for(PERSCHAR_LUCIA) && g_tf.proxy && logged("Jason's head stands in for a man's head (GUESS T-HB5)") &&
          g_tf.note.find("a man's head for now") != std::string::npos);
    const teethfit::Fit stand_in = *tf_fit_for(PERSCHAR_LUCIA);
    // found: fitted (the look's person named)
    g_fm_blobs.push_back(mia);
    wear_head(mia);
    tick();
    CHECK(tf_fit_for(PERSCHAR_LUCIA) && tf_fit_for(PERSCHAR_LUCIA)->top_up < -0.002f && g_tf.head == "Andy" && !g_tf.proxy &&
          !tf_fit_for(PERSCHAR_LUCIA)->close_to(stand_in));  // (the look of people[0]: measured itself now)
    // the editor on the other character: the played body keeps its fit
    g_cc_who = PERSCHAR_JASON;
    tick();
    CHECK(tf_fit_for(PERSCHAR_LUCIA));
    g_cc_who = PERSCHAR_LUCIA;
    // a copied face that waits for its owner: her own head still on - nothing moves inside it
    g_look = -1;
    g_wear.face.model = 0xb2, g_wear.face.name = "Mia", g_wear.face.pieces = {{0x5678, 1}}, g_wear.face.places = {facecopy::P_HEAD};
    wear_head(lucia);
    tick();
    CHECK(!tf_fit_for(PERSCHAR_LUCIA) && g_tf.note.find("waiting for Mia's head") != std::string::npos);
    g_wear.face = {};
    // another character played: starts over against his own head (measured before, while it stood in)
    g_look = -1;
    g_who_played = g_cc_who = PERSCHAR_JASON;
    g_wear.face.model = 0xa1, g_wear.face.name = "Andy", g_wear.face.pieces = {{0x1234, 1}}, g_wear.face.places = {facecopy::P_HEAD};
    g_fm_blobs = {andy};
    FmHead h; fm_take(h, andy); g_fmh[1] = h;
    tick();
    CHECK(tf_fit_for(PERSCHAR_JASON) && !g_tf.proxy && !tf_fit_for(PERSCHAR_LUCIA) && logged("Andy's mouth is 1.0 mm higher and 1.0 mm further back than Jason's own"));
    // an own head never seen this session: nothing to measure against, said (T-HB1)
    g_tf = TfState{};
    g_who_played = g_cc_who = PERSCHAR_JASON;
    tick();
    CHECK(!tf_fit_for(PERSCHAR_JASON) && logged("Jason's own head has not been in memory"));

    // ---- headmesh (test22/23): Copy -> Head of Ali (a woman, a head of another kind) on Lucia. The finder lists only the
    // story heads, so the router keeps her own blob; the body wears Ali's head (g_tf_worn_foreign) - read off the body
    g_tf = TfState{};
    g_log.clear();
    g_who_played = g_cc_who = PERSCHAR_LUCIA, g_look = -1, g_wear.face = {};
    g_fm_blobs = {lucia, jason};
    wear_head(lucia);
    tick();
    CHECK(g_tf.own[0].ok && g_tf.own[1].ok && g_tf.own_at[0] == lucia.at && g_tf.own_at[1] == jason.at);
    g_tf_worn_foreign = [](int) { return g_foreign; };
    g_worn = head3d(0.046f, 0.003f, 0.f, 0.f, 0.03f), g_worn_calls = 0, g_foreign = true;
    g_wear.face.model = 0xb2, g_wear.face.name = "Ali", g_wear.face.pieces = {{0x1ad77bbf, 1}}, g_wear.face.places = {facecopy::P_HEAD};
    g_fs_dirty = false;
    tick(25);  // (the worn head is asked for 3 s after the copy)
    CHECK(!tf_fit_for(PERSCHAR_LUCIA) && g_worn_calls == 0 && g_tf.note.find("waiting for Ali's head") != std::string::npos);
    g_now += 1;
    tick();
    const teethfit::Fit* af = tf_fit_for(PERSCHAR_LUCIA);
    CHECK(af && !g_tf.proxy && g_tf.mesh && g_worn_calls == 1 && g_fs_dirty && af->top_up < -0.004f && af->top_fwd < -0.002f && af->tuck == 0 &&
          g_worn_own_at == lucia.at);
    CHECK(logged("head bones: Ali's head measured - mouth band ") && logged("axis mode 0, piece 4 of 23") && logged("eye line sits") &&
          logged("Ali's mouth is") && logged("teeth moved: upper") && logged("(GUESS T-HB2: eye line to mouth, T-HM1: measured from the mesh the body wears)") &&
          !logged("stands in for a woman's head"));
    CHECK(g_tf.note.find("Ali's mouth") != std::string::npos && g_tf.note.find("measured on the head worn") != std::string::npos);
    // measured once: no more reads, no rebinding (owner rule 12-11: no polled re-applies)
    g_fs_dirty = false;
    for (int i = 0; i < 20; ++i) { g_now += 3; tick(); }
    CHECK(g_worn_calls == 1 && !g_fs_dirty && tf_fit_for(PERSCHAR_LUCIA));
    // the Teeth row on Off and back: the measure is kept (no new read)
    g_fs_v[FS_TEETH_FIT] = -1;
    tick();
    CHECK(!tf_fit_for(PERSCHAR_LUCIA));
    g_fs_v[FS_TEETH_FIT] = 0;
    tick();
    CHECK(tf_fit_for(PERSCHAR_LUCIA) && g_worn_calls == 1);
    // Undo (her own head back): Auto lets go at once
    g_wear.face = {}, g_foreign = false, g_fs_dirty = false;
    tick();
    CHECK(!tf_fit_for(PERSCHAR_LUCIA) && g_fs_dirty && logged("Lucia's own head again"));
    // Mia's head not on the body's list yet: the stand-in (her own head for a woman's: nothing moves) until it is read, then the
    // measured fit replaces it
    g_log.clear();
    g_worn.clear(), g_worn_calls = 0, g_foreign = true;
    g_wear.face.model = 0xb2, g_wear.face.name = "Mia", g_wear.face.pieces = {{0x5678, 1}}, g_wear.face.places = {facecopy::P_HEAD};
    tick(31);
    CHECK(g_tf.on && g_tf.proxy && !tf_fit_for(PERSCHAR_LUCIA) && g_worn_calls == 1 && logged("Mia's head mesh is not found on the body yet (no vertex blob") &&
          logged("Lucia's head stands in for a woman's head (GUESS T-HB5)"));
    g_worn = head3d(0.050f, 0.004f);
    for (int i = 0; i < 12; ++i) tick();
    CHECK(tf_fit_for(PERSCHAR_LUCIA) && !g_tf.proxy && g_tf.mesh && g_worn_calls == 2 && logged("head bones: Mia's head measured") && logged("Mia's mouth is"));
    // the body still shows her own head (the copy goes on late): those reads are not counted, every 5 s (5 minutes at most)
    g_log.clear();
    g_worn = head3d(0.046f, 0.003f), g_worn_calls = 0, g_worn_own_only = true;
    g_wear.face.name = "Lia", g_wear.face.pieces = {{0x0aa0, 1}};
    for (int i = 0; i < 120; ++i) { g_now += 1; tick(); }  // 2 minutes
    CHECK(g_tf.mesh_tries == 0 && g_tf.mesh_waits >= 20 && g_tf.mesh_waits <= 25 && !g_tf.mesh && !logged("no more looks for it"));
    g_worn_own_only = false;
    for (int i = 0; i < 6; ++i) { g_now += 1; tick(); }
    CHECK(g_tf.mesh && tf_fit_for(PERSCHAR_LUCIA) && !g_tf.proxy && logged("head bones: Lia's head measured"));
    // a man's head that cannot be read (the reads end after TF_MESH_TRIES): Jason's stands in, said
    g_log.clear();
    g_worn.clear(), g_worn_calls = 0;
    g_wear.face.model = 0xa1, g_wear.face.name = "Andy", g_wear.face.pieces = {{0x66e4bb62, 1}};
    tick(31);
    CHECK(tf_fit_for(PERSCHAR_LUCIA) && g_tf.proxy && logged("Jason's head stands in for a man's head (GUESS T-HB5)"));
    for (int i = 0; i < 60; ++i) { g_now += 1; tick(); }
    CHECK(g_worn_calls == TF_MESH_TRIES && g_tf.proxy && logged("no more looks for it (GUESS T-HM1)") && logged("nor on the body"));
    // head_mesh=0: never read off the body (the stand-in as in test23)
    g_cfg.head_mesh = 0;
    g_worn = head3d(0.046f, 0.003f), g_worn_calls = 0;
    g_wear.face.name = "Bo", g_wear.face.pieces = {{0x0bb0, 1}};
    for (int i = 0; i < 10; ++i) { g_now += 1; tick(); }
    CHECK(g_worn_calls == 0 && g_tf.proxy && tf_fit_for(PERSCHAR_LUCIA));
    g_cfg.head_mesh = 1;
    // head_mesh=2 (GUESS T-HM2b): where the mouths sit in the body's model space (this head sits 1 cm higher: the teeth go
    // 1 cm up, where the eye-line way would take them 6 mm down)
    g_cfg.head_mesh = 2;
    g_log.clear();
    g_worn = head3d(0.046f, 0.003f, 0.f, 0.f, 0.01f), g_worn_calls = 0;
    g_wear.face.name = "Kai", g_wear.face.pieces = {{0x0ee0, 1}};
    for (int i = 0; i < 5; ++i) { g_now += 1; tick(); }
    CHECK(tf_fit_for(PERSCHAR_LUCIA) && std::fabs(tf_fit_for(PERSCHAR_LUCIA)->top_up - 0.010f) < 0.0012f && logged("than Lucia's own (where they sit)") &&
          logged("GUESS T-HM2b: where the two mouths sit in the body's model space, T-HM1"));
    g_cfg.head_mesh = 1;
    // GUESS T-HM4: a head whose mouth is far from hers - teeth_tuck=0 says so, 1 tucks them in (35 % smaller), 2 under any head
    g_log.clear();
    g_worn = head3d(0.060f, 0.02f), g_worn_calls = 0;
    g_wear.face.name = "Zed", g_wear.face.pieces = {{0x0cc0, 1}};
    for (int i = 0; i < 5; ++i) { g_now += 1; tick(); }
    CHECK(tf_fit_for(PERSCHAR_LUCIA) && tf_fit_for(PERSCHAR_LUCIA)->capped && tf_fit_for(PERSCHAR_LUCIA)->tuck == 0 && logged("more than 15 mm from where Lucia's teeth can follow"));
    g_cfg.teeth_tuck = 1, g_fs_dirty = false;
    tick();
    CHECK(tf_fit_for(PERSCHAR_LUCIA)->tuck == teethfit::TUCK && g_fs_dirty && logged("35 % smaller inside the closed mouth (GUESS T-HM4") &&
          g_tf.note.find("Tucked in smaller") != std::string::npos && g_worn_calls == 1);
    g_cfg.teeth_tuck = 0;
    tick();
    CHECK(tf_fit_for(PERSCHAR_LUCIA)->tuck == 0);
    g_cfg.teeth_tuck = 2;
    g_worn = head3d(0.046f, 0.003f), g_worn_calls = 0;
    g_wear.face.name = "Ida", g_wear.face.pieces = {{0x0dd0, 1}};
    for (int i = 0; i < 5; ++i) { g_now += 1; tick(); }
    CHECK(tf_fit_for(PERSCHAR_LUCIA) && !tf_fit_for(PERSCHAR_LUCIA)->capped && tf_fit_for(PERSCHAR_LUCIA)->tuck == teethfit::TUCK);
    g_cfg.teeth_tuck = 0;
    printf("%s: %d checks passed, %d failed\n", fail_n ? "FAIL" : "PASS", pass_n, fail_n);
    return fail_n ? 1 : 0;
}
'''


def face_flow():
    fc = (ROOT / "tests" / "face_copy.py").read_text()
    m = re.search(r"\nCPP = r'''(.*?)\n'''\n", fc, re.S)
    check_block = between(read("wear_ui.inc"), "struct FcVerdict {", "bool wd_face_drop_part()")
    recs = between(read("impex.inc"), "bool ix_rec_ensure(", "// either kind onto the person in the editor")
    mark = between(read("creator.inc"), "struct OutfitPick {", "bool wardrobe_edited(")
    snap_face = between(between(read("creator.inc"), "void cc_snap_put(", "\nstd::vector<CcSnap> g_cc_undo") or "", "    if (!s.entire && s.fc_ok", "\n    }\n")
    if not m or not check_block or not recs or not mark or not snap_face:
        check("Copy face stand-ins (tests/face_copy.py) found", False, "harness changed")
        return
    code = m.group(1)
    code = code[:code.index("int main(int argc, char** argv)")]
    code = code.replace('{"ear_s", -0.2f, 0.2f}, {"neck_w", -0.1f, 0.1f}};\nconstexpr int FS_N = 8;',
                        '{"ear_s", -0.2f, 0.2f}, {"neck_w", -0.1f, 0.1f}, {"teeth_u", -0.01f, 0.01f}};\nconstexpr int FS_N = 9;')
    if "constexpr int FS_N = 9;" not in code:
        check("Copy face stand-ins take the teeth slider", False, "FS_CTLS stand-in changed")
        return
    ui = face_ui.replace("bool cc_face_wait();  // (below)", "")
    code = code.replace("@@WEAR_UI_CHECK@@", check_block).replace("@@OUTFIT_PICK@@", mark).replace("@@FACE_UI@@", ui).replace("@@IMPEX_RECS@@", recs)
    code = code.replace("@@SNAP_FACE@@", snap_face + "\n    }")
    code = code.replace("static int pass_n = 0, fail_n = 0;", "static int pass_n = 0, fail_n = 0;")
    code += r'''
int main(int argc, char** argv)
{
    g_tmp = argv[1];
    std::vector<uint32_t> heads;
    for (uint32_t h : zt::HEADS)
        if (!in(zt::CHILD_ITEMS, h) && !facecopy::story_part(story_body::lucia, h) && !facecopy::story_part(story_body::jason, h)) heads.push_back(h);
    H_MIA = heads.at(10), H_ZOE = heads.at(20);
    constexpr uint32_t THEIR_TEETH = 0x9bb292b4, HER_TEETH = 0x9a20772d;  // (the teeth place 96edae5c: story_body's lists)
    person(MIA, "a_f_y_mia", "Mia", 1, 2, {{H_MIA, 4}, {HAIR + 2, 0}, {SHIRT + 2, 0}, {THEIR_TEETH, 3}});
    person(ZOE, "a_f_y_zoe", "Zoe", 1, 2, {{H_ZOE, 2}, {HAIR + 3, 0}, {SHIRT + 3, 0}});
    const auto place = &story_body::place;
    CHECK(place(THEIR_TEETH) == facecopy::P_TEETH && place(HER_TEETH) == facecopy::P_TEETH);
    // the keys: the face (as before) and the head's (head_bones)
    CHECK(facecopy::head_key("head_w") && facecopy::head_key("ear_s") && facecopy::head_key("occ") && facecopy::head_key("teeth_u") && facecopy::head_key("teeth_s"));
    CHECK(!facecopy::head_key("teeth_fit") && !facecopy::head_key("neck_w") && !facecopy::head_key("throat") && !facecopy::head_key("jaw_s"));
    facecopy::g_head_keys = false;
    CHECK(facecopy::copy_key("jaw_s") && !facecopy::copy_key("head_w"));

    // ---- head_bones=0: as before - her head size and ears stay on a copied head
    fresh();
    g_fs_v[fs_find("teeth_u")] = 0.002f;
    CHECK(copy_person(MIA) && fc_press(plain(A_FC_KEEP), 0));
    CHECK(fs("jaw_s") == 0 && fs("head_w") == 0.1f && fs("ear_s") == 0.12f && fs("teeth_u") == 0.002f);
    CHECK(fc_head_bones_note("her").empty());
    fc_restore();

    // ---- head_bones=1: her head size, ear and teeth sliders rest under Mia's head (the donor's: the game's own = 0)
    facecopy::g_head_keys = true;
    fresh();
    g_fs_v[fs_find("teeth_u")] = 0.002f;
    CHECK(copy_person(MIA) && fc_pending());
    CHECK(fs("jaw_s") == 0 && fs("nose_w") == 0 && fs("head_w") == 0 && fs("ear_s") == 0 && fs("teeth_u") == 0 && fs("neck_w") == 0);
    const std::string note = fc_head_bones_note("her");
    CHECK(note.find("The teeth go into their mouth (Face page, Teeth: Auto)") != std::string::npos && note.find("her head size, ear and teeth sliders rest under it") != std::string::npos);
    CHECK(fc_press(plain(A_FC_KEEP), 0) && g_cc_undo.size() == 1);
    const auto& before = g_wear.face.before;
    CHECK(std::any_of(before.begin(), before.end(), [](const auto& x) { return x.first == "head_"; }));  // the mark: Restore gives the head's back
    // the owner moves a head slider on the copied head: it is his for this head
    g_fs_v[fs_find("head_w")] = 0.05f;
    // Undo: her own head and all her sliders; Redo: Mia's head without them
    cc_undo(false);
    CHECK(!g_wear.face.on() && fs("head_w") == 0.1f && fs("ear_s") == 0.12f && fs("teeth_u") == 0.002f && fs("jaw_s") == 0.05f);
    cc_undo(true);
    CHECK(g_wear.face.model == MIA && fs("head_w") == 0.05f && fs("ear_s") == 0 && fs("teeth_u") == 0);  // (Redo: as it was, his move kept)
    // Restore original face (copy modes' "own head"): all of hers back
    CHECK(fc_press(plain(A_FC_RESTORE), 0) && !g_wear.face.on() && fs("head_w") == 0.1f && fs("ear_s") == 0.12f && fs("teeth_u") == 0.002f && fs("jaw_s") == 0.05f && fs("nose_w") == -0.03f);
    // the file keeps the mark ("copyfacebefore head_ 0"), read back as written
    copy_person(MIA), fc_press(plain(A_FC_KEEP), 0);
    {
        FILE* t = tmpfile();
        facecopy::write(t, g_wear.face, "");
        rewind(t);
        facecopy::Face back;
        char line[2400];
        while (fgets(line, sizeof line, t)) facecopy::read_line(line, back);
        fclose(t);
        CHECK(back == g_wear.face);
    }
    // a second face over the first: Restore still goes back to her very own
    copy_person(ZOE), fc_press(plain(A_FC_KEEP), 0);
    CHECK(g_wear.face.model == ZOE && fs("head_w") == 0);
    fc_restore();
    CHECK(fs("head_w") == 0.1f && fs("ear_s") == 0.12f);
    // a face copied by an older build (no mark, her head sliders left on): Restore leaves them as they are
    fresh();
    copy_person(MIA), fc_press(plain(A_FC_KEEP), 0);
    std::erase_if(g_wear.face.before, [](const auto& x) { return facecopy::head_key(x.first.c_str()); });  // (no mark, no head sliders in it)
    g_fs_v[fs_find("head_w")] = 0.07f;  // (as they were under the old copy)
    fc_restore();
    CHECK(fs("head_w") == 0.07f && fs("jaw_s") == 0.05f);
    facecopy::g_head_keys = false;

    // ---- head_teeth=1 (GUESS T-HB6): the donor's teeth come with the head
    {
        facecopy::Face f;
        CHECK(facecopy::pick(PERSCHAR_LUCIA, g_records[MIA].items, place, f, false).empty() && f.pieces.size() == 1);  // off: head only
        CHECK(facecopy::pick(PERSCHAR_LUCIA, g_records[MIA].items, place, f, true).empty() && f.pieces.size() == 2 && f.places[1] == facecopy::P_TEETH &&
              f.pieces[1] == (Item{THEIR_TEETH, 3}));
        CHECK(facecopy::pick(PERSCHAR_LUCIA, g_records[ZOE].items, place, f, true).empty() && f.pieces.size() == 1);  // none of their own: hers stay
        facecopy::pick(PERSCHAR_LUCIA, g_records[MIA].items, place, f, true);
        f.model = MIA, f.name = "Mia";
        const auto base = lucia_base();
        const auto on = facecopy::overlay(base, f, place, false);
        CHECK(!contains(on, HER_TEETH) && contains(on, THEIR_TEETH) && !contains(on, 0x144e6ee3) && contains(on, 0x9b098d4e));
        const auto under = facecopy::beneath(on, f, base, place);  // the story checks see her own head and teeth
        CHECK(contains(under, HER_TEETH) && contains(under, 0x144e6ee3) && !contains(under, THEIR_TEETH));
        facecopy::Face head_only;
        facecopy::pick(PERSCHAR_LUCIA, g_records[MIA].items, place, head_only, false);
        head_only.model = MIA;
        CHECK(contains(facecopy::beneath(facecopy::overlay(base, head_only, place, false), head_only, base, place), HER_TEETH));
        // the character file and a shared file take the third piece; a fourth or another place is refused
        FILE* t = tmpfile();
        facecopy::write(t, f, "");
        rewind(t);
        facecopy::Face back;
        char line[2400];
        std::string first;
        while (fgets(line, sizeof line, t)) { if (first.empty()) first = line; facecopy::read_line(line, back); }
        fclose(t);
        CHECK(back.on() && back.pieces == f.pieces && back.places == f.places);
        std::string out;
        first.pop_back();
        CHECK(ix::copyface_line("copyface", first.substr(9), out) && out == first);
        CHECK(!ix::copyface_line("copyface", first.substr(9) + " 0000beef:00000001:ea24b45e 0000beee:00000001:96edae5c", out));  // a 4th: refused
        CHECK(!ix::copyface_line("copyface", first.substr(9) + " 0000beef:00000001:12345678", out));                                  // another place
        facecopy::Face bad;
        CHECK(facecopy::read_line((first + " 0000beef:00000001:12345678\n").c_str(), bad) && !bad.on());  // a damaged third: no face (as before)
        CHECK(facecopy::read_line((first + " 0000beef:00000001:ea24b45e 0000beee:00000001:12345678\n").c_str(), bad) && bad.on() && bad.pieces.size() == 3);  // (a 4th is not read)
        CHECK(facecopy::read_line("copyface 00000000000000b2 00001234:00000001:378ad10c 0000beef:00000001:12345678\n", bad) && !bad.on());
        // Copy face with the switch: the donor's teeth in the face worn, said in the Head copy's note
        facecopy::g_head_keys = true, facecopy::g_head_teeth = true;
        fresh();
        CHECK(copy_person(MIA) && g_wear.face.pieces.size() == 2 && fc_head_bones_note("her").find("their own teeth with it") != std::string::npos);
        fc_press(plain(A_FC_KEEP), 0);
        facecopy::g_head_keys = false, facecopy::g_head_teeth = false;
    }
    printf("%s: %d checks passed, %d failed\n", fail_n ? "FAIL" : "PASS", pass_n, fail_n);
    return fail_n ? 1 : 0;
}
'''
    run("Copy -> Head: head sliders rest and come back, donor teeth (real face_copy*.inc)", code, ["@SLOTS@"])


run("teeth_fit.inc measures heads and fits the teeth", PURE.replace("@@HEADS@@", HEADS))
run("headmesh: teeth_fit.inc any head kind - decode by axis mode, measure_at, pick_head, tuck", ANY.replace("@@HEADS@@", HEADS).replace("@@HEAD3D@@", HEAD3D))
fm_parts = {"@@FMBLOB@@": between(facemesh, "struct FmBlob {", "\n};"), "@@FMNAME@@": between(facemesh, "const char* fm_name(uint64_t nrm8)", "\n}\n"),
            "@@FMPARSE@@": between(facemesh, "bool fm_parse(uintptr_t at, const uint8_t* b, FmBlob& o)", "\n}\n"),
            "@@WORN@@": between(facemesh, "struct FmWorn {", "// Character w's sliders shape the head")}
if all(fm_parts.values()):
    walk = WALK
    for k, v in fm_parts.items():
        walk = walk.replace(k, v + ("\n};" if k == "@@FMBLOB@@" else "\n}\n" if k in ("@@FMNAME@@", "@@FMPARSE@@") else ""))
    run("headmesh: the REAL fm_worn_head over a simulated body (pieces -> models -> blobs, the head by shape, the own head never)",
        walk.replace("@@HEADS@@", HEADS).replace("@@HEAD3D@@", HEAD3D))
else:
    check("headmesh: facemesh.inc pieces for the walk test found", False, "facemesh.inc changed")
teeth_block = between(bind, "    if (teeth && teeth->on() && fs_teeth_auto(v)) {", "    if (missing_out)")
BIND = r'''
#include <cstdio>
#include <map>
#include <string>
#include <tuple>
#include <vector>
#include "teeth_fit.inc"
static int pass_n = 0, fail_n = 0;
#define CHECK(...) do { if (__VA_ARGS__) ++pass_n; else { ++fail_n; printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (0)
enum { FS_SW, FS_SU, FS_SF, FS_SA, FS_MS, FS_MU, FS_MF, FS_MB };
constexpr int FS_TEETH_FIT = 0;
inline bool fs_teeth_auto(const float* v) { return v[FS_TEETH_FIT] == 0; }
struct Skel { std::map<std::string, int> idx; std::map<int, int> parent; } s;
int fs_parent(const Skel& k, int b) { auto it = k.parent.find(b); return it == k.parent.end() ? -1 : it->second; }
std::vector<std::tuple<std::string, int, float>> g_adds;
void bind(const teethfit::Fit* teeth, const float* v)
{
    auto idx = [&](const char* n) { auto it = s.idx.find(n); return it == s.idx.end() ? -1 : it->second; };
    auto add = [&](const char* bone, int kind, float val, bool) { g_adds.emplace_back(bone, kind, val); };
@@BLOCK@@
}
float got(const char* bone, int kind)
{
    float t = 0;
    for (auto& [b, k, v] : g_adds) if (b == bone && k == kind) t += v;
    return t;
}
int count(const char* bone, int kind)
{
    int c = 0;
    for (auto& [b, k, v] : g_adds) if (b == bone && k == kind) ++c;
    return c;
}
int main()
{
    const float v[1] = {0};
    teethfit::Fit f;
    f.top_up = -0.006f, f.top_fwd = -0.003f, f.bot_up = -0.008f, f.bot_fwd = -0.004f;
    // the teeth roots apart, the tongue apart: each moved; no tuck - no scale
    s.idx = {{"fb_teeth_root_top", 1}, {"fb_teeth_root_bot", 2}, {"fb_tongue_root", 3}};
    s.parent = {{1, 9}, {2, 9}, {3, 9}};
    bind(&f, v);
    CHECK(got("fb_teeth_root_top", FS_MU) == -0.006f && got("fb_teeth_root_bot", FS_MF) == -0.004f && got("fb_tongue_root", FS_MU) == -0.008f);
    CHECK(count("fb_teeth_root_top", FS_SA) == 0 && count("fb_teeth_root_bot", FS_SA) == 0 && count("fb_tongue_root", FS_SA) == 0);
    // GUESS T-HM4: tucked - the Size path (FS_SA) on each of them
    g_adds.clear();
    f.tuck = teethfit::TUCK;
    bind(&f, v);
    CHECK(got("fb_teeth_root_top", FS_SA) == teethfit::TUCK && got("fb_teeth_root_bot", FS_SA) == teethfit::TUCK && got("fb_tongue_root", FS_SA) == teethfit::TUCK);
    // the lower teeth hang from the upper ones and the tongue from the lower: scaled once, through the parent
    g_adds.clear();
    s.parent = {{1, 9}, {2, 1}, {3, 2}};
    bind(&f, v);
    CHECK(count("fb_teeth_root_top", FS_SA) == 1 && count("fb_teeth_root_bot", FS_SA) == 0 && count("fb_tongue_root", FS_SA) == 0);
    CHECK(got("fb_teeth_root_bot", FS_MU) == f.bot_up - f.top_up);  // (the move: as before)
    // a tuck alone (no move) still binds; the Teeth row on Off: nothing at all
    g_adds.clear();
    teethfit::Fit t;
    t.tuck = teethfit::TUCK;
    bind(&t, v);
    CHECK(t.on() && count("fb_teeth_root_top", FS_SA) == 1);
    g_adds.clear();
    const float off[1] = {-1};
    bind(&f, off);
    CHECK(g_adds.empty());
    printf("%s: %d checks passed, %d failed\n", fail_n ? "FAIL" : "PASS", pass_n, fail_n);
    return fail_n ? 1 : 0;
}
'''
if teeth_block:
    run("headmesh: fs_bind_set's teeth block (the real one) - moves, the T-HM4 tuck through the Size path, a child bone scaled once", BIND.replace("@@BLOCK@@", teeth_block))
else:
    check("headmesh: fs_bind_set's teeth block found", False, "sculpt.inc changed")
glue = game
run("teeth_fit_game.inc: own head, copied head, Off, head_bones=0, own head back, a head not in memory; headmesh: a head of another kind read off the body",
    GAME.replace("@@HEADS@@", HEADS).replace("@@HEAD3D@@", HEAD3D).replace("@@GAME@@", glue))
face_flow()
failed = [n for n, ok in results if not ok]
print(f"headsteal: {len(results) - len(failed)}/{len(results)} checks passed")
sys.exit(1 if failed else 0)

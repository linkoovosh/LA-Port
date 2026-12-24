"""An eye colour that is not put on says why, in the log and in F5 (0.42.3, #135).

A player wrote that the colour of Jason's eyes cannot be changed and that no message appears. The code had several places where a
colour somebody chose waits, or is given up, and nobody is told: F5 kept "Previewing ..." and the log had no line, so such a report
could not be read. What happens to the colour is as before; only the telling is new.

The real rows(), press(), prepare(), editor() and tick() run against the small stand-in of the game of eye_beside.py, the real
story_source() against a small catalogue.
"""
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
beside = {"__file__": str(here / "eye_beside.py")}
exec(compile((here / "eye_beside.py").read_text().split("with tempfile.TemporaryDirectory")[0], "eye_beside.py", "exec"), beside)
fixture, live, surface, cut, src, new = (beside[k] for k in ("fixture", "live", "surface", "cut", "src", "new"))
own_editing = "bool editing() { return g_cc.open && material_rgb::irisOpen; }"
own_colour = "struct { int rgb = 0; void reset() { rgb = 0; } } irisColour; }"
assert fixture.count(own_editing) == 1 and fixture.count(own_colour) == 1
game = fixture[:fixture.index("int main(int, char** v) {")]
game = game.replace(own_colour, "constexpr int irisTrack = 9; struct { int rgb = 0, base = 0; bool edited = false; void reset() { rgb = base; } void read(int c) { rgb = c; }"
                    " void draw(CcView& v, const char* n, int) { cc_row(v, 0, n); } } irisColour; }")
game = game.replace("namespace material_rgb {", "struct CcView { std::string all; };\nvoid cc_row(CcView& v, int, const std::string& t, int = 0, int = 0, const std::string& = {}) { v.all += t + \"\\n\"; }\n"
                    "namespace material_rgb {", 1)
game = game.replace(own_editing, "constexpr uint32_t DEFAULT_RGB = 0x808080;\n" + cut(live, "void rows(CcView& v)", "void let_go()"))

waits = game + r"""
std::string face() { CcView v; rows(v); return v.all; }                       // the Face page as F5 shows it now
bool has(const std::string& t, const char* w) { return t.find(w) != std::string::npos; }
int logged(const char* a, const char* b = "")                                 // log lines with both words
{
    std::lock_guard lk(lines_mx);
    return int(std::count_if(lines.begin(), lines.end(), [&](const std::string& l) { return has(l, a) && has(l, b); }));
}
void seconds(double s) { for (const double t = g_now + s; g_now < t;) { if (g_cc.open) face(); if (t - g_now > 1) ms += 83; one(); } }  // (ten pictures a second while nothing is due)
void open() { g_cc.open = true; seconds(1); }
void shut() { g_cc.open = false; }

int main(int, char** v) {
    g_dir = fs::path(v[1]) / "plugins"; game_dir = fs::path(v[1]) / "game";
    fs::create_directories(g_dir); fs::create_directories(game_dir / "data/ttdb/peds");
    { FILE* f = fopen((game_dir / "data/ttdb/peds/ttdb_peds_0.ttpf").string().c_str(), "wb"); fputs("x", f); fclose(f); }
    pictures(5); open();

    // the preview never gets all of its clothes (one of them is refused, for instance): F5 waited for ever and said "Previewing"
    surface::dressed = false; choose(0x112233, A_PREVIEW_RGB); seconds(1);
    want(!logged("waits for") && has(face(), "Previewing #112233"), "a short wait says nothing new");
    seconds(20);
    printf("%s", face().c_str());
    want(logged("IRIS: F5 #112233 waits for", "still dressing the preview") == 1, "a colour that waits for the preview's clothes has one line in the log, with the reason");
    want(logged("waits for", "load step 2") == 1, "and with the values behind it");
    want(has(face(), "Not on the preview yet: F5 is still dressing the preview"), "F5 says that the colour is not on and why");
    want(!shows(doll, 0x112233), "it is not on the eyes (nothing is forced)");
    surface::dressed = true;
    until([] { return shows(doll, 0x112233); }); seconds(1);
    want(shows(doll, 0x112233) && !has(face(), "Not on the preview yet"), "and it comes on by itself afterwards, as before");

    // the other reasons
    cloth_busy = true; choose(0x223344, A_APPLY); seconds(5);
    want(logged("#223344 waits for", "clothes are being tried on") == 1 && has(face(), "Not on the preview yet"), "a try-on that does not end is named");
    cloth_busy = false; until([] { return saved_rgb(2) == 0x223344; });
    want(saved_rgb(2) == 0x223344, "an Apply that waited is saved once it is on");
    posed = false; choose(0x334455, A_PREVIEW_RGB); seconds(5);
    want(logged("#334455 waits for", "the preview is not ready yet") == 1, "a preview that is not there yet is named");
    posed = true; until([] { return shows(doll, 0x334455); });
    const int before = logged("waits for");
    posed = false; choose(0x343434, A_PREVIEW_RGB);
    for (int n = 0; n < 40; ++n) { cloth_busy = n & 1; seconds(1); }
    cloth_busy = false; posed = true; seconds(1);
    printf("two reasons in turn for 40 s: %d lines\n", logged("waits for") - before);
    want(logged("waits for") - before >= 2 && logged("waits for") - before <= 4, "reasons that take turns do not fill the log");

    // F5 closed before an Apply was on the preview: it is not saved (as before), and now that is said at the next opening
    surface::dressed = false; choose(0x445566, A_APPLY); seconds(0.5); shut(); seconds(2); surface::dressed = true;
    want(saved_rgb(2) == 0x223344, "an Apply that was cut off is not saved, as before");
    want(logged("before #445566 was on it, not saved") == 1, "the log says that it was cut off");
    open();
    want(has(face(), "Not saved: F5 was closed before #445566"), "F5 says it at the next opening");
    choose(0x556677, A_APPLY); until([] { return saved_rgb(2) == 0x556677; });
    want(!has(face(), "Not saved:"), "until another colour is chosen");

    // F5 closed, the played one cannot take the colour (a mission holds the character, for instance)
    held = true; shut(); seconds(30);
    want(logged("IRIS: player #556677 waits for", "held by the game") == 1, "a saved colour that has to wait has one line in the log, with the reason");
    open();
    want(has(face(), "#556677 is saved but was not on the character yet"), "F5 says it at the next opening");
    held = false; shut(); until([] { return shows(me, 0x556677); });
    want(shows(me, 0x556677), "it goes on as soon as it can, as before");
    open();
    want(!has(face(), "was not on the character yet"), "and then F5 has nothing to say about it");

    // F5 closed, the colour cannot be made for the played one: the message was only for an open F5, so nobody saw it
    choose(0x667788, A_APPLY); until([] { return saved_rgb(2) == 0x667788; });
    shut(); surface::eye_ready = false; seconds(4);  // (its eyes are not drawn completely at that moment)
    surface::eye_ready = true; open();
    printf("%s", face().c_str());
    want(logged("IRIS: player actor", "refused: eye drawing incomplete") == 1, "a colour that failed after F5 closed has its line in the log, as before");
    want(has(face(), "Last time #667788 did not go onto the character after F5 closed: Eye textures not ready"), "and is told at the next opening of F5");
    shut(); until([] { return shows(me, 0x667788); }); open();
    want(shows(me, 0x667788) && !has(face(), "Last time"), "gone once it is on");

    // the other character's Face page
    g_cc_who = 1; const std::string other = face(); g_cc_who = 2;
    want(has(other, "Only for the character you play now.") && has(other, "For Lucia's eyes, switch to Lucia in the game first."),
         "the page of the one who is not played says what to do");
    g_prep.stop();
    printf("%d failed\n", bad);
    return bad != 0;
}
"""

# ---- the catalogue: which condition refused an eye, with what was seen
named = "std::string& why" in cut(surface, "Source story_source(", "{")
catalogue = r"""
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
constexpr uint32_t PERSCHAR_LUCIA = 1, PERSCHAR_JASON = 2;
uint8_t mem[0x400];
uint32_t in_it; bool readable = true;
namespace story_body { constexpr uint32_t face = 0x77; }
namespace iris_any { constexpr size_t STATE = 0xB8; constexpr uint32_t MAX_STATES = 8; }
#define IRIS_AT(x) 0
namespace cat {
constexpr int RVA_LOCK = 0;
struct Lock { bool held = true; explicit Lock(int) {} };
struct Cat {};
bool read(Cat&) { return readable; }
uintptr_t find(const Cat&, uint32_t item) { return item == in_it ? reinterpret_cast<uintptr_t>(mem) : 0; }
}
template<class T> T at(uintptr_t a) { T t{}; if (a >= 0x10000) memcpy(&t, reinterpret_cast<void*>(a), sizeof t); return t; }
uintptr_t ptr(uintptr_t a) { return at<uintptr_t>(a); }
""" + cut(surface, "constexpr uint32_t LUCIA_EYE=", "bool eye_slot(") + cut(surface, "Source story_source(", "// NPC assets may not have") + r"""
int bad;
void want(bool ok, const char* what) { printf("  %s: %s\n", ok ? "ok" : "FAILED", what); if (!ok) ++bad; }
void item(uint32_t h, uint32_t states, uint32_t place, uint32_t worn, uint64_t map) {
    memset(mem, 0, sizeof mem); in_it = h;
    uint8_t* st = mem + 0x40; const uint32_t room = 8; const uint32_t names[3] = {BASE_EYE, 0x6fa34840, 0xb8ccc339};
    memcpy(mem + 8, &room, 4); memcpy(mem + 12, &states, 4); memcpy(mem + 16, &st, 8); memcpy(mem + 24, &place, 4);
    for (uint32_t i = 0; i < states && i < 3; ++i) { memcpy(st + i * iris_any::STATE, &names[i], 4); const uint64_t m = names[i] == worn ? map : JASON_MAP; memcpy(st + i * iris_any::STATE + 16, &m, 8); }
}
int main() {
    std::string why; bool on;
    auto ask = [&](uint32_t h, uint32_t v) { why.clear(); const auto s = """ + ("story_source(h == LUCIA_EYE ? 1 : 2, h, v, why)" if named else "story_source(h == LUCIA_EYE ? 1 : 2, h, v)") + r"""; on = s.map != 0; if (!on) printf("  %s\n", why.c_str()); };
    auto says = [&](const char* w) { return !on && why.find(w) != std::string::npos; };
    item(JASON_EYE, 3, 0x77, BASE_EYE, JASON_MAP); ask(JASON_EYE, BASE_EYE); want(on && why.empty(), "Jason's own eyes are taken");
    item(LUCIA_EYE, 1, 0x77, BASE_EYE, LUCIA_MAP); ask(LUCIA_EYE, BASE_EYE); want(on, "Lucia's own eyes are taken");
    item(JASON_EYE, 2, 0x77, BASE_EYE, JASON_MAP); ask(JASON_EYE, BASE_EYE); want(says("should have 3 states") && says("2 of 8"), "Jason with two states: refused as before, and the number is said");
    item(JASON_EYE, 3, 0x77, BASE_EYE, 0x1234); ask(JASON_EYE, BASE_EYE); want(says("picture 0000000000001234") && says("ten known"), "a picture nobody knows: refused as before, and which one is said");
    item(JASON_EYE, 3, 0x77, BASE_EYE, LUCIA_MAP); ask(JASON_EYE, BASE_EYE); want(says("not the stock one"), "another known picture on Jason's normal eyes: refused as before, and that is said");
    item(JASON_EYE, 3, 0x12, BASE_EYE, JASON_MAP); ask(JASON_EYE, BASE_EYE); want(says("not an eye here"), "an item in another place is said");
    item(JASON_EYE, 3, 0x77, BASE_EYE, JASON_MAP); ask(JASON_EYE, 0x999); want(says("not one of them"), "a worn state that is not there is said");
    ask(LUCIA_EYE, BASE_EYE); want(says("not in the catalogue"), "an item that is not there is said");
    readable = false; ask(JASON_EYE, BASE_EYE); want(says("not readable"), "a catalogue that cannot be read is said");
    printf("%d failed\n", bad);
    return bad != 0;
}
"""
flags = ["-std=c++20", "-O1", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-unused-parameter", "-Wno-unused-variable", "-Wno-unused-but-set-variable",
         "-Wno-missing-field-initializers", "-Wno-ignored-attributes", "-I", str(src), "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]
lane = '#include "core/file_lane.hpp"'
bad = []
with tempfile.TemporaryDirectory(prefix="modmee-eye-says-") as tmp:
    t = Path(tmp)
    (t / "waits.cpp").write_text(waits if new else waits.replace(lane, "namespace modmee { struct FileLane { void stop() {} }; }\n#include <mutex>"))
    (t / "catalogue.cpp").write_text(catalogue)
    built = [(n, subprocess.Popen(["clang++", *flags, str(t / f"{n}.cpp"), "-o", str(t / n), "-lpthread"])) for n in ("waits", "catalogue")]
    assert not [n for n, b in built if b.wait()], "does not compile"
    (t / "pc").mkdir()
    for n, _ in built:
        print(n)
        if subprocess.run([str(t / n), str(t / "pc")], timeout=100).returncode:
            bad.append(n)
assert 'refuse(("story eye catalogue mismatch ("+why+")").c_str())' in surface, "the reason is in the log line of the refusal"
assert not bad, bad
print("eye says why: PASS")

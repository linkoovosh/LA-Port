"""Custom clothing: the saved garments and the game files are read and hashed beside the game.

Every saved garment (its fit, up to 64 MB) and the six game files a kit needs were read and hashed on the game's own
thread: when Custom clothing opened (49 to 114 ms in the runs of 23 December, "editor: before pictures"), at each later F5
open with that page left open (22 to 72 ms) and every 30 seconds there (46 to 92 ms, "editor: who, surprise, their
clothes"). The production studio runs here with a real worker. Counted: bytes hashed on the game's thread in one tick."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

root = Path(__file__).resolve().parents[1]
src = root / "source" / "src"
ui, inc, plugin = ((src / n).read_text() for n in ("garment_studio/gs_ui.hpp", "garment_studio.inc", "plugin.cpp"))
new = "virtual bool beside(" in ui
code = r"""
#include "garment_studio/gs_util.hpp"
#include <cassert>
#include <thread>
namespace mgs {
std::thread::id script = std::this_thread::get_id();
size_t hashed = 0;  // bytes on the game's thread
template <class T> size_t bytes_of(const T& v) { return v.size(); }
template <class T> std::string counted(const T& v) { if (std::this_thread::get_id() == script) hashed += v.size(); return sha256_hex(v); }
inline std::string counted(const uint8_t* p, size_t n) { if (std::this_thread::get_id() == script) hashed += n; return sha256_hex(p, n); }
}
#define sha256_hex counted
#include "garment_studio/gs_ui.hpp"
#undef sha256_hex
""" + ('#include "core/file_lane.hpp"\n' if new else "") + r"""
using namespace mgs;
struct Host : ui::Host {
    fs::path plugins_;
    double t = 1000;
    int lead_ = 2, changes = 0;
    std::vector<std::string> worn_, started;
    std::string answer;
    int result = 0;
    std::function<void()> on_start;
    double now() override { return t; }
    int lead() override { return lead_; }
    uint64_t identity() override { return 1; }
    bool free_to_wear(std::string&) override { return true; }
    fs::path plugins() override { return plugins_; }
    fs::path game() override { return {}; }
    std::vector<std::pair<std::string, fs::path>> places() override { return {}; }
    bool start(const std::vector<std::string>& a, std::string&) override { started = a; if (on_start) on_start(); return true; }
    void cancel() override {}
    int poll(int&, std::string&, std::string& a) override { a = answer; return result; }
    bool worn(const lib::Entry& e) override { return std::find(worn_.begin(), worn_.end(), e.id) != worn_.end(); }
    bool equip(const lib::Entry& e, std::string&) override { worn_.push_back(e.id); return e.has_kit(); }
    bool take_off(const lib::Entry&, std::string&) override { return true; }
    void changed() override { ++changes; }
    bool thread = true;
""" + (r"""
    modmee::FileLane lane;
    std::atomic<bool> stopped{false};  // the disk does not answer yet
    int given = 0;
    bool beside(std::function<void()> work) override {
        ++given;
        return thread && lane.give([this, work] {
            while (stopped) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            work();
        });
    }
    ~Host() { lane.stop(); }
""" if new else "") + r"""
};
int failed = 0;
void check(bool ok, const char* what) { printf("  %s: %s\n", ok ? "ok" : "FAILED", what); failed += !ok; }
void garment(const fs::path& plugins, int sex, int n, bool kit, size_t points = 6000) {
    Fitted f;
    f.sex = sex;
    f.pos.assign(points, V3{0, 0, float(n)}), f.nrm.assign(points, V3{0, 0, 1}), f.uv.assign(points, V2{0, 0});
    f.region.assign(points, 0), f.weld.assign(points, 0), f.joint.assign(points, {}), f.weight.assign(points, {});
    f.idx = {0, 1, 2}, f.auto_colours = {{1, 2, 3}}, f.colours = {{1, 2, 3}}, f.region_area = {1};
    const auto fit = mgf_write(f);
    lib::Entry e;
    e.id = "shirt-" + std::to_string(sex) + "-" + std::to_string(n), e.label = "Shirt " + std::to_string(n), e.sex = sex, e.created = uint64_t(n);
    e.source_sha256 = e.plan_sha256 = std::string(64, 'a'), e.fit_sha256 = sha256_hex(fit);
    const auto dir = lib::lead_dir(plugins, sex) / e.id;
    fs::create_directories(dir);
    if (kit) {
        e.kit_name = "gkit" + std::to_string(n), e.kit_manifest_sha256 = sha256_hex(std::string("{}"));
        fs::create_directories(dir / ("additem-" + e.kit_name));
        std::ofstream(dir / ("additem-" + e.kit_name) / "manifest.txt") << "{}";
    }
    std::ofstream(dir / "fit.mgf", std::ios::binary).write(reinterpret_cast<const char*>(fit.data()), std::streamsize(fit.size()));
    std::ofstream(dir / "plan.txt") << "Modmee garment plan 1\nend\n";
    std::ofstream(dir / "entry.txt") << lib::entry_text(e);
}
struct F5 {
    Host& h;
    ui::Studio s;
    size_t worst = 0, last = 0;
    std::vector<ui::Row> rows;
    explicit F5(Host& host) : h(host), s(host) {}
    void build() { rows.clear(); s.rows([&](const ui::Row& r) { rows.push_back(r); }); }
    void tick(double dt = .02) {
        h.t += dt;
        hashed = 0;
        if (h.lead_) s.tick();
        build();
        worst = std::max(worst, last = hashed);
    }
    void settle() {  // until nothing is on its way any more
        tick(0);
        for (int i = 0; i < 20000 && reading(); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); tick(0); }
        tick(0);
    }
    bool reading() const { return """ + ("s.reading()" if new else "false") + r"""; }
    int garments(const char* with = "") const {
        int n = 0;
        for (auto& r : rows) n += r.kind == 6 && r.text.find(with) != std::string::npos;
        return n;
    }
    bool says(const std::string& what) const {
        return std::any_of(rows.begin(), rows.end(), [&](auto& r) { return r.text.find(what) != std::string::npos; });
    }
    std::string text() const { std::string o; for (auto& r : rows) o += r.text + "|" + r.value + "\n"; return o; }
};
int main(int, char** v) {
    const fs::path plugins = v[1];
    for (int n = 1; n <= 5; ++n) garment(plugins, 2, n, true);
    garment(plugins, 1, 6, true);
    const auto refs = plugins / "modmee_garments" / "reference";
    fs::create_directories(refs);
    for (const char* lod : ref::LODS) {
        const std::string name = std::string(ref::CARRIER) + lod, data(1000000, 'x');
        std::ofstream(refs / (name + ".zdd")) << data;
        ref::test_pins()[name] = {data.size(), sha256_hex(data)};
    }
    std::string plain;
    if (true) {  // the same pages from a host without a thread: what 0.42.2 shows
        Host h;
        h.plugins_ = plugins, h.thread = false;
        F5 f(h);
        f.tick(), f.tick();
        plain = f.text();
    }
    Host h;
    h.plugins_ = plugins;
    F5 f(h);
    // the press on "Custom clothing": rows first, then the ticks
    hashed = 0;
    f.build();
    const size_t open = hashed;
    f.settle();
    printf("  Custom clothing opens: %.1f MB hashed on the game's thread at the press, %.1f MB in its worst tick after\n", open / 1e6, f.worst / 1e6);
    check(open + f.worst < 1000, "opening Custom clothing hashes nothing on the game's thread");
    check(f.text() == plain && f.garments() == 5 && f.s.refs_ready, "the page is the one 0.42.2 shows");

    // F5 closes on that page and opens again
    h.lead_ = 0;
    f.tick();
    h.lead_ = 2;
    hashed = 0;
    f.build();
    const size_t again = hashed;
    printf("  F5 opens again on that page: %.1f MB\n", again / 1e6);
    check(again < 1000, "F5 opens again without reading a garment on the game's thread");
    check(f.garments() == 5, "with the garments as they were on the page at once");
    f.settle();

    f.worst = 0;
    for (int i = 0; i < 40; ++i) { f.tick(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    printf("  40 seconds on the page: %.1f MB in the worst tick\n", f.worst / 1e6);
    check(f.worst < 1000 && f.s.refs_ready, "the look at the game files every 30 s costs the game nothing");
""" + (r"""
    f.settle();
    const int steady = h.changes;
    for (int i = 0; i < 65; ++i) { f.tick(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    check(h.changes == steady && f.text() == plain, "and builds nothing anew while nothing changed");

    // the other lead: never hers while his are read
    h.stopped = true;
    h.lead_ = 1;
    f.tick();
    check(f.garments() == 0 && !f.says("No saved garments"), "Jason's page never shows Lucia's garments, nor says there are none before it knows");
    h.stopped = false;
    f.settle();
    check(f.garments() == 1 && f.garments("Shirt 6") == 1, "then his own");

    // changed twice while the disk is slow: the newest list counts
    h.stopped = true;
    h.lead_ = 2;
    f.tick();
    fs::remove_all(lib::lead_dir(plugins, 2) / "shirt-2-5");
    h.lead_ = 0, f.tick(), h.lead_ = 2, f.tick();
    std::ofstream(lib::lead_dir(plugins, 2) / "shirt-2-4" / "fit.mgf") << "broken";
    h.lead_ = 0, f.tick(), h.lead_ = 2, f.tick();
    h.stopped = false;
    f.settle();
    check(f.garments() == 4 && f.garments("damaged") == 1, "a garment deleted and one damaged by hand meanwhile: both seen at the next open");

    // which garment is open stays with that garment, not with its place in the list
    for (size_t i = 0; i < f.s.saved.size(); ++i) if (f.s.saved[i].id == "shirt-2-2") f.s.expanded = int(i);
    garment(plugins, 2, 9, false);
    f.s.run = ui::Run::Restore, h.result = 1, h.answer = "restore x";
    f.tick();
    f.settle();
    check(f.garments() == 5 && f.s.expanded >= 0 && f.s.saved[size_t(f.s.expanded)].id == "shirt-2-2", "the garment that is open stays open when one is added above it");

    // Wear on a garment without a kit: built, listed, put on once
    int at = -1;
    for (size_t i = 0; i < f.s.saved.size(); ++i) if (f.s.saved[i].id == "shirt-2-9") at = int(i);
    h.result = 0;
    h.worn_.clear();
    f.s.press(ui::Wear, at, -1);
    assert(f.s.run == ui::Run::Build && h.worn_.empty());
    garment(plugins, 2, 9, true);
    h.result = 1, h.answer = "build shirt-2-9";
    h.stopped = true;
    f.tick(), f.tick();
    check(h.worn_.empty() && f.s.run == ui::Run::None, "Wear without a kit: it waits for the list that knows the kit");
    h.stopped = false;
    f.settle();
    check(h.worn_ == std::vector<std::string>{"shirt-2-9"}, "and is put on once");

    // the game files' setup ends: its note says what the check found, not what was known before
    h.result = 0;
    f.s.press(ui::Reference, 0, -1);
    f.settle();
    f.s.press(ui::ReferenceAuto, 0, -1);
    assert(f.s.run == ui::Run::Reference);
    for (const char* lod : ref::LODS) std::ofstream(refs / (std::string(ref::CARRIER) + lod + ".zdd")) << "another version";
    h.result = 1, h.answer = "reference";
    f.settle();
    check(f.s.page == ui::Page::Reference && !f.s.refs_ready && f.s.note_bad && f.s.note.find("not found") != std::string::npos, "the note after a setup waits for the check");
    check(!f.s.reading(), "nothing is left on its way");
""" if new else "") + r"""
    printf("%d failed\n", failed);
    return failed != 0;
}
"""
with TemporaryDirectory() as tmp:
    t = Path(tmp)
    (t / "plugins").mkdir()
    (t / "studio.cpp").write_text(code)
    subprocess.run(["clang++", "-std=c++20", "-O1", "-DMGS_TEST_PINS", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-pthread", "-I", str(src),
                    str(t / "studio.cpp"), "-o", str(t / "studio")], check=True)
    subprocess.run([str(t / "studio"), str(t / "plugins")], check=True, timeout=100)
assert "return g_cfg.studio_worker && g_prep.give(std::move(work));" in inc, "the game's host does not use its thread"
end = plugin[plugin.index("void core_shutdown()"):]
assert end.index("g_prep.stop();") < end.index('logf("core unloaded");'), "the worker outlives the DLL"
print("PASS saved garments and game files are read beside the game")

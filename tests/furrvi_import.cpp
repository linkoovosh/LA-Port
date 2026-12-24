// The bridge from the FurrVI Studio page to the importer (furrvi_workshop.inc) with the importer's real pages and the
// real hidden program, as F5 runs them. Driven by furrvi_import.py. The same checks hold with and without the importer's
// own way for finished garments (the plan's `finished` line).
#define main garment_main
#include "garment_studio.cpp"
#undef main
#include "furrvi_files.hpp"
#include "garment_studio/gs_furrvi.hpp"
#include "garment_studio/gs_wear.hpp"
#include <cstdarg>
#include <map>

static struct { int additem = 1; } g_cfg;
static fs::path g_dir;
static std::vector<std::string> logged;
static std::map<std::string, std::string> kept;
static void logf(const char* f, ...)
{
    char b[600];
    va_list v;
    va_start(v, f);
    vsnprintf(b, sizeof b, f, v);
    va_end(v);
    logged.push_back(b);
}
static void ini_set(const char* k, const std::string& v) { kept[k] = v; }
static struct { bool open = true; } g_cc;
static std::string g_cc_note;
namespace gstudio {
static struct Host : MockHost {
    fs::path docs;
    std::vector<std::pair<std::string, fs::path>> places() override
    {
        auto v = MockHost::places();
        if (!docs.empty()) v.push_back({"Documents", docs});
        return v;
    }
} g_host;
static mgs::wear::Notes g_notes;
static ui::Studio g_studio(g_host);
static bool g_open = false;
namespace browser {
static struct { bool open = false; } b;
}
}  // namespace gstudio
namespace gf {
static int closed = 0;
static void close() { ++closed; }
static void jump(int) {}
}  // namespace gf
#include "furrvi_workshop.inc"

using mgs::studio::What;
static auto& s = gstudio::g_studio;
static auto& h = gstudio::g_host;
// One frame of F5: gs_tick, then gs_rows (furrvi_import.py checks that the mod keeps this order).
static std::vector<ui::Row> frame()
{
    h.t += .05;
    furrvi_finished();
    s.tick();
    furrvi_finished();
    return rows_of(s);
}
static std::vector<ui::Row> wait_for()
{
    const auto t0 = std::chrono::steady_clock::now();
    while (s.run != ui::Run::None) {
        frame();
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
        CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(60));
    }
    frame();
    return frame();
}
static bool says(const std::vector<ui::Row>& r, const std::string& t)
{
    for (const auto& x : r)
        if ((x.text + "\n" + x.value).find(t) != std::string::npos) return true;
    return false;
}
static bool in_log(const std::string& t)
{
    for (const auto& l : logged)
        if (l.find(t) != std::string::npos) return true;
    return false;
}
static std::string slurp(const fs::path& p) { return read_text(p, 1 << 20); }
#define SHOW(r) for (const auto& x : r) printf("   | %d %s | %s\n", x.act, x.text.c_str(), x.value.c_str())

static int bodies(const fs::path& shop, const fs::path& peds)
{
    // A built body project: read, shown on the character page, then given to pack.py as it is.
    auto p = mgs::studio::open(shop / "Ada");
    CHECK(p.ok() && p.what == What::Body);
    const std::string said = gf::studioImport(&p);
    CHECK(said.empty() && gstudio::g_open && gf::closed == 1 && s.run == ui::Run::Inspect && s.plan.label == "Neon Ada" && s.plan.credit == "FurrVI Studio project: Neon Ada");
    CHECK(in_log("studio project: Body \"Neon Ada\" opened in the importer"));
    auto r = wait_for();
    if (s.page != ui::Page::Avatar) SHOW(r);
    CHECK(s.page == ui::Page::Avatar && !s.note_bad && s.plan.source == p.model && says(r, "It is on the game's skeleton already, so Modmee does not fit it again."));
    CHECK(in_log("studio project: this file is the Body \"Neon Ada\"") && s.plan.label == "Neon Ada");
    const int lines = int(logged.size());
    r = frame();
    CHECK(int(logged.size()) == lines);  // looked up once
    press(s, r, find_row(r, ui::AvatarNew));
    CHECK(s.run == ui::Run::Avatar);
    r = wait_for();
    if (s.note_bad) printf("   %s\n", s.note.c_str());
    CHECK(!s.note_bad && fs::exists(s.job() / "finished.glb") && slurp(s.job() / "credit.txt") == "FurrVI Studio project: Neon Ada" && slurp(s.job() / "title.txt") == "Neon Ada");
    // A VicePeds character: its own model is taken out of the file first.
    p = mgs::studio::open(peds / "ada.character");
    CHECK(p.ok() && p.what == What::Character);
    CHECK(gf::studioImport(&p).empty() && s.run == ui::Run::Inspect && s.plan.credit == "VicePeds character: Ada of VicePeds");
    r = wait_for();
    if (s.page != ui::Page::Avatar) SHOW(r);
    CHECK(s.page == ui::Page::Avatar && s.plan.source == s.job() / "model.glb" && fs::exists(s.plan.source) && says(r, "It is on the game's skeleton already"));
    press(s, r, find_row(r, ui::AvatarNew));
    r = wait_for();
    CHECK(!s.note_bad && s.plan.label == "Ada of VicePeds");
    // A damaged one is refused with the reason, and the importer stays usable.
    p.model = peds / "changed.character";
    p.name = "Changed";
    gf::studioImport(&p);
    r = wait_for();
    CHECK(s.note_bad && s.note.find("Could not finish: ") == 0 && s.note.find("/") == std::string::npos && s.page != ui::Page::Avatar);
    return 0;
}
static int garments(const fs::path& shop)
{
    constexpr bool can = furrvi_import::can_keep_shape<mgs::Plan>;
    printf("   this build %s keep the shape of a finished garment\n", can ? "can" : "can not yet");
    const auto p = mgs::studio::open(shop / "Shirt");
    CHECK(p.ok() && p.what == What::Garment);
    CHECK(gf::studioImport(&p).empty());
    auto r = wait_for();
    CHECK(s.page == ui::Page::Meshes && s.plan.kind == Kind::Top && s.plan.sex == 2 && s.plan.parts.size() == s.inspected.parts.size() && s.plan.parts.size() == 3 && s.plan.label == "Red Stage Shirt");
    const std::string keeps = "Finished in FurrVI Studio: it keeps its shape, without a second fit.", made = "Made in FurrVI Studio: its type and all its parts are chosen.";
    CHECK(says(r, can ? keeps : made) && furrvi_import::keeps_shape(s.plan, nullptr) == can);
    CHECK((s.plan.text().find("\nfinished 1\n") != std::string::npos) == can);
    // For the other character it is fitted like any garment; back again it is finished again.
    s.press(ui::LeadChip, 0, 1);
    r = frame();
    CHECK(s.plan.sex == 1 && says(r, "Made for Lucia in FurrVI Studio: for Jason it is fitted like any other garment.") && !furrvi_import::keeps_shape(s.plan, nullptr));
    s.press(ui::LeadChip, 0, 0);
    r = frame();
    CHECK(s.plan.sex == 2 && says(r, can ? keeps : made) && furrvi_import::keeps_shape(s.plan, nullptr) == can);
    // The player's own choice of type or parts stays.
    s.press(ui::PartToggle, s.inspected.parts.back().index, -1);
    frame();
    CHECK(s.plan.parts.size() == 2);
    s.press(ui::PartToggle, s.inspected.parts.back().index, -1);
    frame();
    r = frame();
    press(s, r, find_row(r, ui::Fit));
    r = wait_for();
    if (s.page != ui::Page::Adjust) printf("   %s\n", s.note.c_str());
    CHECK(s.page == ui::Page::Adjust && !s.note_bad);
    if (can) {
        // A fit slider: a normal fit from here. Reset fit: the finished shape again.
        CHECK(slurp(s.job() / "plan.txt").find("\nfinished 1\n") != std::string::npos);
        s.slide(0, true, .6f, 0, false);
        CHECK(!s.plan.adjust.identity());
        frame();
        CHECK(!furrvi_import::keeps_shape(s.plan, nullptr));
        h.t += 2;
        frame();
        wait_for();
        CHECK(!s.note_bad && slurp(s.job() / "plan.txt").find("\nfinished 1\n") == std::string::npos);
        s.press(ui::ResetFit, 0);
        frame();
        CHECK(furrvi_import::keeps_shape(s.plan, nullptr) && s.plan.adjust.identity());
        h.t += 2;
        frame();
        wait_for();
        CHECK(!s.note_bad && slurp(s.job() / "plan.txt").find("\nfinished 1\n") != std::string::npos);
    }
    return 0;
}
static int others(const fs::path& shop, const fs::path& plain)
{
    // "Choose a file...": the file list opens in the Workshop; what is picked there is recognised by itself.
    kept.clear(), logged.clear();
    CHECK(gf::studioImport(nullptr).find("Choose fitted.glb") == 0 && s.page == ui::Page::Browse);
    auto r = frame();
    CHECK(s.folder == shop && find_row(r, ui::Item, "Shirt") >= 0);
    press(s, r, find_row(r, ui::Item, "Shirt"));
    r = frame();
    press(s, r, find_row(r, ui::Item, "fitted.glb"));
    r = wait_for();
    CHECK(s.page == ui::Page::Meshes && s.plan.kind == Kind::Top && in_log("studio project: this file is the Garment \"Red Stage Shirt\"") && kept.empty());
    // A Workshop Modmee did not know: remembered.
    furrvi::files(g_dir);
    unsetenv("APPDATA");
    CHECK(furrvi::files(g_dir, true).workshop.empty());
    gf::studioImport(nullptr);
    s.folder = shop / "Ada" / "build";
    s.press(ui::Place, -1, -1);
    s.items = {{"character.glb", "", shop / "Ada/build/character.glb", false}};
    s.press(ui::Item, 0);
    r = wait_for();
    CHECK(s.page == ui::Page::Avatar && s.plan.label == "Neon Ada" && kept["furrvi_workshop"] == shop.string());
    // A file of nobody's: nothing changes for it, not in the notes and not in the log.
    kept.clear(), logged.clear();
    s.press(ui::Browse, 0);
    s.items = {{"shirt.glb", "", plain, false}};
    s.press(ui::Item, 0);
    r = wait_for();
    CHECK(s.page == ui::Page::Meshes && logged.empty() && kept.empty() && !says(r, "FurrVI") && !furrvi_import::keeps_shape(s.plan, nullptr) && furrvi_import::open.job == s.job());
    // Busy, no lead, switched off: said, and nothing starts.
    const auto p = mgs::studio::open(shop / "Shirt");
    const int runs = h.starts;
    s.press(ui::Browse, 0);
    s.items = {{"shirt.glb", "", plain, false}};
    s.press(ui::Item, 0);
    CHECK(s.run == ui::Run::Inspect && gf::studioImport(&p).find("The importer is busy.") == 0 && h.starts == runs + 1);
    s.press(ui::Cancel, 0);
    gstudio::browser::b.open = true;
    CHECK(gf::studioImport(&p).find("The importer is busy.") == 0);
    gstudio::browser::b.open = false;
    g_cfg.additem = 0;
    CHECK(gf::studioImport(&p).find("switched off") != std::string::npos);
    g_cfg.additem = 1;
    h.lead_ = 0;
    CHECK(gf::studioImport(&p).find("regular Jason or Lucia") != std::string::npos && h.starts == runs + 1);
    // Jason is edited now, and the importer has not seen that yet: the project opens all the same.
    h.lead_ = 1;
    CHECK(gf::studioImport(&p).empty() && s.run == ui::Run::Inspect);
    r = wait_for();
    CHECK(s.page == ui::Page::Meshes && s.plan.sex == 2 && s.plan.label == "Red Stage Shirt");  // Lucia's garment, whoever is edited
    // furrvi_studio=0: a project's file is a file like any other.
    std::ofstream(g_dir / "modmee.ini") << "furrvi_studio=0\n";
    furrvi::files(g_dir, true);
    logged.clear();
    s.press(ui::Browse, 0);
    s.items = {{"fitted.glb", "", shop / "Shirt/fitted.glb", false}};
    s.press(ui::Item, 0);
    r = wait_for();
    CHECK(s.page == ui::Page::Meshes && logged.empty() && !says(r, "FurrVI"));
    return 0;
}
// The other way: a saved garment as a .glb file, written by the hidden program while the game runs on.
static int exported(const fs::path& shop, const fs::path& docs)
{
    const auto saved = mgs::lib::save(g_dir, s.plan, s.job(), std::nullopt);  // (what garments() has just fitted)
    const std::string id = "lucia/" + saved.id, label = "Red Stage Shirt";
    const auto shirt = mgs::studio::open(shop / "Shirt");
    std::string name;
    const auto until = [&](bool from_f5) {
        const auto t0 = std::chrono::steady_clock::now();
        g_cc.open = from_f5;
        while (gf::studioExporting(name) >= 0) {
            CHECK(name == label && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(60));
            furrvi_export_tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        g_cc.open = true;
        return 0;
    };
    const auto send = [&](const char* what, const std::string& which, const char* place = "Documents") { return gf::studioExport(label, what, which, place); };
    const auto files = [&] { return std::distance(fs::directory_iterator(docs), fs::directory_iterator()); };
    // Only the player's own folders are offered, not the importer's other places.
    int runs = h.starts;
    CHECK(gf::studioPlaces().empty() && send("--garment", id) == "This folder is not there any more. Press Refresh.");
    h.docs = docs;
    CHECK(gf::studioPlaces() == std::vector<std::string>{"Documents"});
    for (const char* no : {"", "Game", "Fixtures", "documents", "/tmp"}) CHECK(send("--garment", id, no).find("This folder is not there") == 0);
    g_cfg.additem = 0;
    CHECK(send("--garment", id).find("switched off") != std::string::npos);
    g_cfg.additem = 1;
    gstudio::browser::b.open = true;
    CHECK(send("--garment", id).find("The importer is busy.") == 0);
    gstudio::browser::b.open = false;
    CHECK(h.starts == runs && gf::studioExporting(name) < 0);
    gf::studioExportStop();  // nothing runs: nothing is said
    CHECK(g_cc_note.empty());
    // Written, while the importer takes nothing else.
    logged.clear();
    CHECK(send("--garment", id) == "Saving Red Stage Shirt..." && gf::studioExporting(name) >= 0 && h.starts == runs + 1);
    CHECK(send("--garment", id).find("The importer is busy.") == 0 && gf::studioImport(&shirt).find("The importer is busy.") == 0 && s.page == ui::Page::Adjust && h.starts == runs + 1);
    if (until(true)) return 1;
    CHECK(g_cc_note == "Saved as Red Stage Shirt.glb in Documents." && in_log("studio export: Saved as Red Stage Shirt.glb in Documents.") && gstudio::g_notes.empty());
    const auto first = docs / "Red Stage Shirt.glb";
    CHECK(fs::is_regular_file(first) && files() == 1 && mgs::studio::on_game_skeleton(mgs::studio::read_glb(first).doc));
    const std::string bytes = mgs::sha256_hex(mgs::read_file(first, 64 << 20));
    // F5 closed meanwhile: said the next time. The first file stays as it is.
    g_cc_note.clear();
    CHECK(send("--garment", id).find("Saving ") == 0 && !until(false));
    CHECK(g_cc_note.empty() && gstudio::g_notes.text() == "Saved as Red Stage Shirt 2.glb in Documents." && !gstudio::g_notes.bad());
    CHECK(files() == 2 && bytes == mgs::sha256_hex(mgs::read_file(first, 64 << 20)));
    gstudio::g_notes.clear();
    // Stopped: no file, and the hidden program is free again.
    CHECK(send("--garment", id).find("Saving ") == 0);
    gf::studioExportStop();
    CHECK(g_cc_note == "Stopped. Red Stage Shirt was not saved." && gf::studioExporting(name) < 0 && h.child.pid <= 0 && files() == 2);
    // Something else ended it (the importer's own Cancel): not left hanging.
    CHECK(send("--garment", id).find("Saving ") == 0);
    h.cancel();
    CHECK(!until(true) && g_cc_note == "Could not save Red Stage Shirt." && files() == 2);
    // The hidden program's reason, as a sentence, without a path; F5 closed: marked as bad.
    fs::remove(saved.dir / "fit.mgf");
    for (const auto& [what, which] : {std::pair{"--garment", id}, {"--garment", std::string("lucia/gone-1")}, {"--garment", std::string("../../x")}, {"--character", std::string("6")}, {"--character", std::string("-1")}}) {
        gstudio::g_notes.clear();
        CHECK(send(what, which).find("Saving ") == 0 && !until(false));
        const auto t = gstudio::g_notes.text();
        CHECK(t.find("Could not save Red Stage Shirt: ") == 0 && t.size() < 200 && t.find('/') == std::string::npos && gstudio::g_notes.bad() && files() == 2);
    }
    gstudio::g_notes.clear();
    // The folder went away between the page and the press.
    fs::rename(docs, docs.parent_path() / "moved");
    CHECK(send("--garment", id).find("Saving ") == 0 && !until(true) && g_cc_note.find("Could not save Red Stage Shirt: ") == 0 && g_cc_note.find(docs.string()) == std::string::npos && !fs::exists(docs));
    // A program that is not there.
    std::swap(h.helper, h.game_);
    CHECK(send("--garment", id).find("Saving ") == 0 && !until(true) && g_cc_note.find("Could not save") == 0);
    std::swap(h.helper, h.game_);
    h.docs.clear();
    return 0;
}
int main(int, char** a)
{
    ref::load_test_pins();
    h.helper = a[1], h.plugins_ = a[2], h.fixtures = a[4], h.game_ = a[4];
    g_dir = a[3];
    const fs::path base = a[4];
    if (bodies(base / "Workshop", base / "Characters") || garments(base / "Workshop") || exported(base / "Workshop", a[5]) || others(base / "Workshop", base / "plain.glb")) return 1;
    printf("PASS FurrVI Studio projects and VicePeds characters through the importer's pages: %d runs of the hidden program\n", h.starts);
}

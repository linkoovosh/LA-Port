// FurrVI Studio's Workshop projects and VicePeds characters in Modmee's own importer (Garment Studio, garment_studio.inc).
// Both programs finish their work on the game's skeleton, so nothing is fitted a second time:
//  - a body is imported like any character file; the helper sees by its bones that it is finished (helper_furrvi.inc);
//  - a garment keeps its shape (plan line "finished 1"). A player who moves a fit slider gets a normal fit, and Reset fit
//    brings the finished shape back.
// The Studio's folders are only read. Every file is copied into Modmee's own job folder by the usual steps.
namespace furrvi_import {
struct Open {
    std::filesystem::path job;   // the import this is about
    mgs::studio::Project is;     // what the file belongs to (What::None: nothing Modmee knows)
    size_t note = 0;             // its line in the importer's notes
    bool finished = false;       // this garment keeps its shape
} open;
// The plan's field for a finished garment. True: this build has it.
template <class Plan> bool keeps_shape(Plan& p, const bool* set)
{
    if constexpr (requires { p.finished; }) {
        if (set) p.finished = *set;
        return p.finished;
    } else return false;
}
template <class Plan> constexpr bool can_keep_shape = requires(Plan p) { p.finished; };
}  // namespace furrvi_import

// The other way: a saved garment or an imported character as a .glb file (garment_studio/gs_export.hpp). The helper writes it.
namespace furrvi_export {
struct {
    bool on = false;
    int percent = 0;
    std::string name, place;
} job;
// Where it may go: the player's own three folders, no drive and no folder of a program.
std::vector<std::pair<std::string, std::filesystem::path>> places()
{
    std::vector<std::pair<std::string, std::filesystem::path>> out;
    for (auto& p : gstudio::g_host.places())
        if (p.first == "Downloads" || p.first == "Documents" || p.first == "Desktop") out.push_back(std::move(p));
    return out;
}
}  // namespace furrvi_export

namespace gf {
std::string studioImport(const mgs::studio::Project* p)
{
    auto& s = gstudio::g_studio;
    if (!g_cfg.additem) return "This build has the importers switched off.";
    if (furrvi_export::job.on || s.run != mgs::ui::Run::None || gstudio::browser::b.open) return "The importer is busy. Finish or cancel what it does first.";
    if (!gstudio::g_host.lead()) return "Open this on the regular Jason or Lucia in free roam.";
    const bool character = p && (p->what == mgs::studio::What::Body || p->what == mgs::studio::What::Character);
    const std::string credit = !p ? "FurrVI Studio or VicePeds file" : (p->what == mgs::studio::What::Character ? "VicePeds character: " : "FurrVI Studio project: ") + p->name;
    const auto workshop = furrvi::files(g_dir).workshop;
    close();
    jump(0);
    gstudio::g_open = true;
    if (!p && !workshop.empty()) s.folder = workshop;
    // Twice when the first press only told the importer that another character is edited now (Studio::follow_lead).
    for (int i = 0; i < 2 && (!i || s.page != mgs::ui::Page::Browse); ++i) s.from_local(credit, character);
    if (!p) return "Choose fitted.glb, build\\character.glb or a .character file.";
    s.items = {{p->name, "", p->model, false}};
    s.press(mgs::ui::Item, 0);
    s.plan.label = mgs::label_text(p->name, 40);
    logf("studio project: %s \"%s\" opened in the importer%s", mgs::studio::what_label(p->what), p->name.c_str(), s.note.empty() ? "" : (" - " + s.note).c_str());
    return s.note;
}
std::vector<std::string> studioPlaces()
{
    std::vector<std::string> out;
    for (const auto& p : furrvi_export::places()) out.push_back(p.first);
    return out;
}
std::string studioExport(const std::string& name, const std::string& what, const std::string& id, const std::string& place)
{
    auto& j = furrvi_export::job;
    if (!g_cfg.additem) return "This build has the importers switched off.";
    if (j.on || gstudio::g_studio.run != mgs::ui::Run::None || gstudio::browser::b.open) return "The importer is busy. Finish or cancel what it does first.";
    for (const auto& [label, folder] : furrvi_export::places()) {
        if (label != place) continue;
        std::string why;
        if (!gstudio::g_host.start({"export", "--plugins", mgs::u8(g_dir), what, id, "--to", mgs::u8(folder)}, why)) return "Could not save it: " + why + ".";
        j.on = true, j.percent = 0, j.name = mgs::label_text(name, 40), j.place = label;
        return "Saving " + j.name + "...";
    }
    return "This folder is not there any more. Press Refresh.";
}
int studioExporting(std::string& name)
{
    name = furrvi_export::job.name;
    return furrvi_export::job.on ? furrvi_export::job.percent : -1;
}
void studioExportStop()
{
    if (!furrvi_export::job.on) return;
    furrvi_export::job.on = false;
    gstudio::g_host.cancel();
    g_cc_note = "Stopped. " + furrvi_export::job.name + " was not saved.";
    logf("studio export: stopped by the player");
}
}  // namespace gf

// Every tick: is the file written? Also with F5 closed, so that the helper is free again. What came of it is said on F5, or on
// the Clothes page the next time F5 opens.
void furrvi_export_tick()
{
    auto& j = furrvi_export::job;
    if (!j.on) return;
    std::string step, answer;
    const int done = gstudio::g_host.poll(j.percent, step, answer);  // 0 not yet, 1 written, 2 not, 3 something else ended it
    if (!done) return;
    j.on = false;
    const std::string file = answer.rfind("export ", 0) == 0 ? answer.substr(7) : answer;
    const std::string note = done == 1 ? "Saved as " + file + " in " + j.place + "." : "Could not save " + j.name + (answer.empty() ? "." : ": " + answer);
    if (g_cc.open) g_cc_note = note;
    else gstudio::g_notes.add(note, done != 1);
    logf("studio export: %s", note.c_str());
}

// Before every tick of the importer, which may start the next fit, and before its pages are drawn: is the file that was picked
// finished work? Looked up once per import, also when it was picked in the usual file list.
void furrvi_finished()
{
    using mgs::studio::What;
    namespace ui = mgs::ui;
    auto& s = gstudio::g_studio;
    auto& o = furrvi_import::open;
    if (s.run != ui::Run::None || s.job().empty() || (s.page != ui::Page::Meshes && s.page != ui::Page::Avatar && s.page != ui::Page::Adjust)) return;
    if (o.job != s.job()) {
        o = {};
        o.job = s.job();
        if (furrvi::files(g_dir).on && s.page != ui::Page::Adjust && !s.inspected.parts.empty()) o.is = mgs::studio::open(s.plan.source);
        if (!o.is.ok()) o.is = {};
        o.finished = furrvi_import::keeps_shape(s.plan, nullptr);  // (a saved garment opened again)
        const bool character = o.is.what == What::Body || o.is.what == What::Character;
        if (o.is.ok()) {
            s.plan.label = mgs::label_text(o.is.name, 40);
            logf("studio project: this file is the %s \"%s\"", mgs::studio::what_label(o.is.what), o.is.name.c_str());
            // The launcher does not say where the Workshop is: remembered from the first project picked by hand.
            const auto shop = o.is.what == What::Character ? std::filesystem::path() : o.is.folder.parent_path();
            if (!shop.empty() && furrvi::files(g_dir).workshop.empty() && furrvi::own_drive(mgs::u8(shop))) ini_set("furrvi_workshop", mgs::u8(shop));
        }
        if (character) {
            if (o.is.what == What::Character) s.plan.source = s.job() / "model.glb";  // the helper took it out of the .character file
            if (s.page == ui::Page::Meshes) s.press(ui::AvatarReview, 0);
            s.note = "It is on the game's skeleton already, so Modmee does not fit it again.";
            for (const auto& n : o.is.notes) s.note += " " + n;
        }
        if (o.is.what == What::Garment) {
            s.plan.kind = o.is.kind;
            if (o.is.sex) s.plan.sex = o.is.sex;
            s.plan.parts.clear();
            for (const auto& part : s.inspected.parts) s.plan.parts.push_back(part.index);  // all of it is the garment
            o.finished = furrvi_import::can_keep_shape<mgs::Plan>;
            o.note = s.inspected.notes.size();
            s.inspected.notes.push_back({});
            s.inspected.notes.insert(s.inspected.notes.end(), o.is.notes.begin(), o.is.notes.end());
        }
    }
    if (!o.finished && o.is.what != What::Garment) return;
    const bool body = o.is.what != What::Garment || !o.is.sex || o.is.sex == s.plan.sex, as_it_is = o.finished && body && s.plan.adjust.identity();
    if (o.finished) furrvi_import::keeps_shape(s.plan, &as_it_is);
    if (o.is.what != What::Garment || o.note >= s.inspected.notes.size()) return;
    s.inspected.notes[o.note] = as_it_is ? "Finished in FurrVI Studio: it keeps its shape, without a second fit."
                              : !body    ? std::string("Made for ") + mgs::lead_name(o.is.sex) + " in FurrVI Studio: for " + mgs::lead_name(s.plan.sex) + " it is fitted like any other garment."
                                         : "Made in FurrVI Studio: its type and all its parts are chosen.";
}

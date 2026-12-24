// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: F5 -> Clothes -> Custom clothing. The pages, rows and actions, without game types, so the
// offline replay and the Windows panel test drive the same code as the game. The plugin (garment_studio.inc) is the
// Host: it lists folders, runs the hidden converter, draws rows and equips through the existing additem path.
#pragma once
#include "gs_pipeline.hpp"
#include "gs_gamefiles.hpp"

namespace mgs::ui {

enum Act {
    Open = 2300, Browse, Place, Up, Item, More, Back, Cancel, KindChip, LeadChip, PartToggle, Fit, Slider, Undo, ResetFit, Region,
    RegionReset, Save, Saved, Wear, TakeOff, Edit, Delete, Restore, Reference, ReferenceAuto, Retry, Build, AllParts, ViewTurn, Meshes, Close,
    UseLayered, Models, AvatarReview, AutoRig, AvatarNew,
    LayeredWear, WearNow  // 0.41.2: Clothing fit Layered and Wear in one press; Wear the garment just saved
};
constexpr int FIRST = Open, LAST = WearNow;
inline bool ours(int act) { return act >= FIRST && act <= LAST; }
constexpr int PREVIEW_PIC = 90;  // a help row with this picture draws the preview image (row key: its version)
constexpr int WHEEL_TRACK = 8;  // region colour wheels: tracks 8..15 (material_colours.inc studioFirst)

struct Row {
    int kind = 0;  // 0 button, 1 slider, 2 heading, 4 help, 6 list line, 7 chips ("label\x1fa|b", value "01")
    std::string text, value;
    int act = 0, arg = 0;
    float frac = 0, base = -1;
    bool changed = false, on = false;
    int pic = -1;
    uint32_t key = 0;
    int region_wheel = -1;  // a colour wheel and RGB sliders for this region go here
};

struct Host {
    virtual ~Host() = default;
    virtual bool characters_ready(){return true;}
    virtual double now() = 0;
    virtual int lead() = 0;           // the regular lead in the editor: 1 Jason, 2 Lucia, 0 none
    virtual uint64_t identity() = 0;  // actor, lead and load together: a change makes waiting work stale
    virtual bool free_to_wear(std::string& why) = 0;
    virtual fs::path plugins() = 0;
    virtual fs::path game() = 0;
    virtual std::vector<std::pair<std::string, fs::path>> places() = 0;
    virtual bool start(const std::vector<std::string>& args, std::string& why) = 0;
    virtual void cancel() = 0;
    virtual int poll(int& pct, std::string& step, std::string& answer) = 0;  // 0 running, 1 OK, 2 failed, 3 none
    virtual bool worn(const lib::Entry& e) = 0;
    virtual bool equip(const lib::Entry& e, std::string& why) = 0;  // added and put on when F5 closes
    virtual bool take_off(const lib::Entry& e, std::string& why) = 0;
    virtual void changed() = 0;  // rows or the preview changed
    // Read-only folders that may hold the decoded game files already (an AutoFit converter's fitsrc beside the
    // modmee.ini import_conv converter). Asked rarely (on open and with the Game files page).
    virtual std::vector<fs::path> reference_hints() { return {}; }
    // The Clothes page's Clothing fit: 1 Layered (imports can be worn: the additem path adds them as layers),
    // 0 Classic, 2 Solo. use_layered: the player's own choice of Layered, as the Clothing fit row makes it.
    virtual int clothing_mode() { return 1; }
    virtual bool use_layered(std::string& why)
    {
        why = "not available here";
        return false;
    }
    // The game folder the player chose (it holds packs.rpf): kept as modmee.ini game_dir=, used before any folder Vodka
    // reports (0.41.2); not kept when the game runs from another folder that holds packs.rpf (why says which).
    virtual bool set_game_dir(const fs::path& dir, std::string& why)
    {
        (void)dir;
        why = "not available here";
        return false;
    }
    // 0.42.3: reading and hashing the saved garments and the game files, which took 45 to 130 ms of the game's own thread
    // (at Custom clothing, at each F5 open on that page and every 30 s there). true: the host runs the work on a thread of
    // its own; what it read is taken over in a later tick. The work reads files, reference_hints() and game(), nothing
    // else. false: the studio does it here and now, as until 0.42.2.
    virtual bool beside(std::function<void()> work)
    {
        (void)work;
        return false;
    }
};

enum class Page { Home, Browse, Meshes, Adjust, Reference, Working, Avatar };
enum class Run { None, Inspect, Fit, Save, Build, Reference, Remove, Restore, Avatar };
enum class For { Garment, ReferenceFolder, Vicerpf, GameFolder };

struct Listing {
    std::string name, what;
    fs::path path;
    bool folder = false;
};

class Studio {
public:
    // ---- state the plugin and tests can read
    Page page = Page::Home;
    Run run = Run::None;
    int pct = 0;
    std::string step, note;
    bool note_bad = false;
    Plan plan;
    pipe::Inspected inspected;
    bool fitted = false, exact = false;
    Fitted fit;                   // the last exact fit
    std::vector<V3> shown;        // what the preview draws (the fit, re-adjusted while a slider moves)
    uint32_t preview_version = 1;
    float view_yaw = 20;
    int region = -1;              // the region whose colour is being edited
    std::vector<lib::Entry> saved;
    int expanded = -1;            // the saved garment whose actions are shown
    std::string wear_now;         // 0.41.2: the garment just saved (Home offers Wear now until the next press)
    bool refs_ready = false;
    bool refs_known = false;      // false: the game files are still being checked for the first time (Host::beside)
    bool saved_known = false;     // false: this lead's garments are still being read for the first time
    std::string refs_status;
    fs::path folder;
    For browsing = For::Garment;
    std::vector<Listing> items;
    size_t first_item = 0;
    std::string fit_notes;

    explicit Studio(Host& h) : h_(h) {}

    // ---------------------------------------------------------------- rows
    void rows(const std::function<void(const Row&)>& out)
    {
        auto row = [&](int kind, const std::string& text, int act = 0, int arg = 0, const std::string& value = {}) {
            Row r;
            r.kind = kind, r.text = text, r.act = act, r.arg = arg, r.value = value;
            out(r);
        };
        follow_lead();  // (never another lead's unsaved fit, even before the first tick)
        const int lead = h_.lead();
        if (page == Page::Home) {
            row(2, "Custom clothing");
            if (!lead) {
                row(4, "Open this on Lucia or Jason in free roam.");
                row(0, "Back to the wardrobe", Close);
                return;
            }
            row(0, "Browse Models", Models, 0, "Sketchfab / VRoid Hub");
            row(0, "Import a garment file", Browse, 0, "GLB, glTF, VRM, OBJ, FBX");
            if (!note.empty())
                row(4, note);
            if (refs_known)  // (else the check is on its way: a few pictures)
                row(4, refs_ready ? "Game files ready: saved garments can be worn." : "Game files not set up: garments can be fitted, previewed and saved. Wearing them needs the game files.");
            row(0, "Game files", Reference, 0, !refs_known ? "..." : refs_ready ? "Ready" : "Set up");
            if (h_.clothing_mode() != 1) {
                // the additem path adds an import as a layer: Classic and Solo refuse it (wear.inc wd_additive)
                row(4, std::string("Wearing needs Clothing fit: Layered (it is ") + (h_.clothing_mode() == 2 ? "Solo" : "Classic") +
                           " now). Choose Layered in the Clothing fit row above, or here.");
                row(0, "Use Layered fit", UseLayered, 0, "Saved in modmee.ini by the editor");
            }
            listed(lead);
            for (size_t i = 0; i < saved.size() && !wear_now.empty(); ++i)
                if (saved[i].id == wear_now && saved[i].ok && !h_.worn(saved[i]) && (saved[i].has_kit() || refs_ready))
                    row(0, h_.clothing_mode() == 1 ? "Wear now" : "Switch to Layered and wear now", WearNow, int(i),
                        label_text(saved[i].label, 40) + " on " + lead_name(lead));
            row(2, std::string("Saved for ") + lead_name(lead));
            if (!saved_known)
                row(4, "...");
            else if (saved.empty())
                row(4, "No saved garments yet.");
            for (size_t i = 0; i < saved.size() && i < 64; ++i) {
                const auto& e = saved[i];
                Row r;
                r.kind = 6, r.act = Saved, r.arg = int(i);
                r.text = e.ok ? e.label : e.id + " (damaged)";
                r.value = e.ok ? std::string(kind_label(e.kind)) + (e.has_kit() ? "" : " - no kit yet") + (h_.worn(e) ? " - worn" : "") : e.problem;
                r.on = h_.worn(e);
                out(r);
                if (expanded != int(i))
                    continue;
                if (!e.credit.empty()) row(4,e.credit);
                if (e.ok) {
                    if (h_.worn(e))
                        row(0, "Take off", TakeOff, int(i), lead_name(lead));
                    else if (h_.clothing_mode() != 1)  // 0.41.2: one press instead of a refusal (the additem path needs Layered)
                        row(0, "Switch to Layered and wear", LayeredWear, int(i), "Clothing fit: Layered, saved in modmee.ini");
                    else
                        row(0, "Wear", Wear, int(i), e.has_kit() ? "Close F5 to put it on" : refs_ready ? "Builds its kit first" : "Needs the game files");
                    row(0, "Edit the fit", Edit, int(i), e.source_name);
                    if (!e.has_kit() && refs_ready)
                        row(0, "Build its kit now", Build, int(i));
                    if (!e.has_kit() && !refs_ready) {
                        row(4, "To wear it in the game, set up Game files once.");
                        row(0, "Game files", Reference, 0, "Set up");
                    }
                }
                row(0, "Delete", Delete, int(i), "Can be put back this session");
            }
            row(0, "Put back the last deleted", Restore);
            row(0, "Back to the wardrobe", Close);
            return;
        }
        if (page == Page::Avatar) {
            row(2,"Full character   /   "+plan.label);
            row(4,plan.credit);
            size_t textures=0,bound=0;
            for(const auto& part:inspected.parts){textures+=part.picture;bound+=part.skinned;}
            row(4,std::to_string(inspected.parts.size())+" parts   /   "+std::to_string(triangles())+" triangles   /   "+
                std::to_string(inspected.bones)+" bones");
            row(4,std::to_string(textures)+" textured parts   /   "+std::to_string(bound)+" skinned parts");
            row(4,"Source pose and approximate colours. Needs the optional character setup (Playable characters in GARMENT-STUDIO.md).");
            for(const auto& msg:inspected.notes)
                if(msg.find("Static preview")!=std::string::npos||msg.find("not used")!=std::string::npos){
                    row(4,msg);break;
                }
            if(!note.empty())row(4,note);
            for(const auto& msg:inspected.notes)if(msg.starts_with("Character slots "))row(4,msg);
            if(noSlot())row(4,"No free character slot. Existing characters stay intact. Remove one under Models > Your imported characters to import this one.");
            else if(tooLarge())row(4,"This model is too large: at most 500,000 triangles and 256 MiB.");
            else if(!h_.characters_ready())row(4,"Play as needs VISE ABI 1.6 with hooks, script tick and game natives. Check the host before importing.");
            else {
                if(triangles()>65535)row(4,"The game holds 65,535 triangles per character. Modmee brings this one down to 60,000, face and hands last.");
                if(!bound)row(4,"No skinned parts found. Switch to auto-rig only for a full, upright A or T pose.");
                row(0,"Skeleton",AutoRig,0,autoRig?"Auto-rig unskinned":"Use model rig");
                row(4,"Confirm you may adapt this whole model for gameplay. Existing slots stay intact.");
                row(0,"I have permission / Add character",AvatarNew,0,"New slot");
            }
            row(0,"Back to meshes",Back);
            return;
        }
        if (page == Page::Working) {
            const char* what = run == Run::Inspect ? "Reading the file" : run == Run::Fit ? "Fitting" : run == Run::Save ? "Saving" :
                               run == Run::Build ? "Building the kit" : run == Run::Reference ? "Setting up the game files" : "Working";
            row(2, run==Run::Avatar?"Fitting a new character":what);
            row(4, std::to_string(pct) + "% - " + (step.empty() ? std::string("starting") : step));
            row(4, run==Run::Avatar?"Your current character stays active. Use Play as after a normal restart.":"You can keep playing. Nothing is worn until you choose Wear.");
            row(0, "Cancel", Cancel);
            return;
        }
        if (page == Page::Browse) {
            row(2, browsing == For::Garment ? (characterRoute?"Choose a character file":"Choose a garment file") : browsing == For::Vicerpf ? "Choose your vicerpf.exe" :
                   browsing == For::GameFolder ? "Choose the game folder (the one with packs.rpf)" : "Choose a folder of decoded game files");
            if (browsing == For::GameFolder)
                row(4, "With Vodka it is the folder Vodka runs the game from: the one with packs.rpf and game_scarlett_master.exe.");
            row(4, u8(folder).empty() ? std::string("Pick a place.") : label_text(u8(folder), 200));
            if (!note.empty())
                row(4, note);
            const auto places = h_.places();
            for (size_t i = 0; i < places.size(); ++i)
                row(0, places[i].first, Place, int(i), label_text(u8(places[i].second), 60));
            if (!folder.empty() && folder.has_parent_path() && folder.parent_path() != folder)
                row(0, "Up one folder", Up);
            if (browsing == For::ReferenceFolder && !folder.empty())
                row(0, "Use this folder", Item, -1, "Its decoded files are checked");
            if (browsing == For::GameFolder && !folder.empty())
                row(0, "Use this folder", Item, -1, gamefiles::is_game_dir(folder) ? "It holds packs.rpf" : "It must hold packs.rpf");
            const size_t last = std::min(items.size(), first_item + 120);
            for (size_t i = first_item; i < last; ++i)
                row(6, (items[i].folder ? "[ ] " : "") + items[i].name, Item, int(i), items[i].what);
            if (last < items.size())
                row(0, "More", More, 0, std::to_string(items.size() - last) + " more");
            if (items.empty() && !folder.empty())
                row(4, browsing == For::Garment ? "No folders or model files here." : "Nothing to choose here.");
            row(0, "Back", Back);
            return;
        }
        if (page == Page::Reference) {
            row(2, "Game files");
            row(4, "Wearing an import needs three of the game's own garment files and, for the best fit, the lead's body. Modmee ships no game data "
                   "and cannot open the game's archives itself.");
            row(4, refs_status.empty() ? std::string("Not checked yet.") : refs_status);
            for (const auto& hnt : hints_)
                row(4, "AutoFit data beside your converter (read only): " + label_text(u8(hnt), 160));
            row(0, "Look again", ReferenceAuto, 0, hints_.empty() ? "Modmee folder and AutoFit data" : "Including your AutoFit converter's data");
            row(0, "Use a folder of decoded files", Browse, 1, "e.g. the character importer's rig folder");
            row(0, "Read them with my vicerpf.exe", Browse, 2, "Runs hidden, about a minute");
            row(4, game_.empty() ? std::string("Game folder: not found yet (needed for vicerpf).") : "Game folder: " + label_text(u8(game_), 160));
            row(0, "Choose the game folder", Browse, 3, "The one with packs.rpf");
            if (!note.empty())
                row(4, note);
            row(0, "Back", Back);
            return;
        }
        if (page == Page::Meshes) {
            if (!plan.credit.empty()) row(4,plan.credit);
            if (inspected.format=="vrm") {
                if (!note.empty())row(4,note);
                row(4,"Full VRM avatar. Choose a character slot or select only separate clothing meshes you may modify.");
            }
            if(characterFile())row(0,"Import as character",AvatarReview,0,"Review full model");
            row(2, "Garment: " + label_text(u8(plan.source.filename()), 60));
            row(4, std::string("Choose the meshes and the type, then press \"Fit to ") + lead_name(plan.sex) + "\" at the bottom of this page.");
            {
                Row r;
                r.kind = 7, r.act = LeadChip, r.text = std::string("Fit to\x1f") + "Lucia|Jason", r.value = plan.sex == 2 ? "10" : "01";
                out(r);
            }
            for (int half = 0; half < 2; ++half) {
                Row r;
                r.kind = 7, r.act = KindChip, r.arg = half;
                r.text = half ? std::string("\x1fHat|Glasses|Bag|Vest") : std::string("Type\x1fTop|Dress|Bottoms|Shoes");
                r.value = "0000";
                const int k = int(plan.kind) - 4 * half;
                if (k >= 0 && k < 4)
                    r.value[size_t(k)] = '1';
                out(r);
            }
            if (plan.sex != lead)
                row(4, std::string("Fitted to ") + lead_name(plan.sex) + ": it can be saved for " + lead_name(plan.sex) + " and worn by " + lead_name(plan.sex) + " only.");
            row(4, inspected.posable ? "Its bones are recognised: it follows the body's joints." : "No usable bones: it is fitted by its size and place.");
            for (const auto& n : inspected.notes)
                row(4, n);
            row(2, "Meshes");
            row(4, "Leave out the parts that are not the garment, such as a mannequin.");
            for (const auto& p : inspected.parts) {
                Row r;
                r.kind = 6, r.act = PartToggle, r.arg = p.index;
                r.on = std::find(plan.parts.begin(), plan.parts.end(), p.index) != plan.parts.end();
                r.text = std::string(r.on ? "[x] " : "[ ] ") + p.name;
                r.value = std::to_string(p.triangles) + " triangles" + (p.picture ? ", texture" : "") + (p.skinned ? ", rigged" : "") + (p.mannequin ? ", body?" : "");
                r.key = p.rgb;
                out(r);
            }
            if(inspected.format!="vrm") row(0, "Choose all but bodies", AllParts, 1);
            slider(out, "Colours", 10, float(plan.colours), 1, 8, 8, std::to_string(plan.colours) + " at most");
            if (plan.parts.empty())
                row(4, "Choose at least one mesh.");
            else
                row(0, std::string("Fit to ") + lead_name(plan.sex), Fit, 0, fitted ? "Fit again" : "");
            if (fitted)
                row(0, "Back to the fit", Meshes, 1);
            row(0, "Back", Back);
            return;
        }
        if (page == Page::Adjust) {
            if (!plan.credit.empty()) row(4,plan.credit);
            row(2, label_text(plan.label.empty() ? u8(plan.source.filename()) : plan.label, 60));
            row(4, "Change the fit and colours below, then press \"Save as\" at the bottom of this page. Wear it from the next page.");
            {
                Row r;
                r.kind = 4, r.pic = PREVIEW_PIC, r.key = preview_version;
                r.text = exact ? (fit.real_body ? "Preview on the game's body" : "Preview on Modmee's approximate body") : "Preview (updating the exact fit...)";
                out(r);
            }
            slider(out, "Turn the preview", 11, view_yaw, -180, 180, 20, std::to_string(int(view_yaw)) + " degrees");
            if (!note.empty())
                row(4, note);
            if (!fit_notes.empty())
                row(4, fit_notes);
            const auto& a = plan.adjust;
            auto pc = [](float v) { return std::to_string(int(std::lround(v * 100))) + "%"; };
            auto mm = [](float v) { return std::to_string(int(std::lround(v * 1000))) + " mm"; };
            slider(out, "Size", 0, a.size, 0.7f, 1.4f, 1, pc(a.size));
            slider(out, "Width", 1, a.width, 0.7f, 1.4f, 1, pc(a.width));
            slider(out, "Depth", 2, a.depth, 0.7f, 1.4f, 1, pc(a.depth));
            slider(out, "Length", 3, a.length, 0.7f, 1.4f, 1, pc(a.length));
            slider(out, "Left / right", 4, a.offset[0], -0.1f, 0.1f, 0, mm(a.offset[0]));
            slider(out, "Up / down", 5, a.offset[2], -0.15f, 0.15f, 0, mm(a.offset[2]));
            slider(out, "Back / front", 6, -a.offset[1], -0.1f, 0.1f, 0, mm(-a.offset[1]));
            slider(out, "Turn", 7, a.yaw, -45, 45, 0, std::to_string(int(std::lround(a.yaw))) + " degrees");
            slider(out, "Tilt", 8, a.pitch, -30, 30, 0, std::to_string(int(std::lround(a.pitch))) + " degrees");
            slider(out, "Lean", 9, a.roll, -30, 30, 0, std::to_string(int(std::lround(a.roll))) + " degrees");
            if (!undo_.empty())
                row(0, "Undo", Undo, 0, std::to_string(undo_.size()) + " step" + (undo_.size() > 1 ? "s" : ""));
            row(0, "Reset fit", ResetFit);
            row(2, "Fabric colours");
            row(4, "Read from the file's materials and textures, gathered into regions.");
            for (size_t r = 0; r < fit.colours.size(); ++r) {
                Row x;
                x.kind = 6, x.act = Region, x.arg = int(r);
                const auto& c = fit.colours[r];
                x.key = uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2];
                const double total = std::max(1e-9, std::accumulate(fit.region_area.begin(), fit.region_area.end(), 0.0));
                x.text = "Region " + std::to_string(r + 1) + " - " + std::to_string(int(std::lround(100.0 * fit.region_area[r] / total))) + "%";
                x.value = "#" + rgb_hex(x.key) + (plan.region_rgb[r] >= 0 ? " (yours)" : "");
                x.on = region == int(r);
                out(x);
                if (region == int(r)) {
                    Row wheel;
                    wheel.region_wheel = int(r);
                    out(wheel);
                    if (plan.region_rgb[r] >= 0)
                        row(0, "Use the file's colour", RegionReset, int(r));
                }
            }
            row(0, "Save as \"" + label_text(plan.label.empty() ? "Garment" : plan.label, 40) + "\"", Save, 0,
                refs_ready ? std::string("For ") + lead_name(plan.sex) : "Saved; its kit needs the game files");
            if (!refs_ready) {
                row(4, "To wear it in the game, set up Game files once.");
                row(0, "Game files", Reference, 0, "Set up");
            }
            row(0, "Meshes and type", Meshes, 0);
            row(0, "Back", Back);
            return;
        }
    }

    // ---------------------------------------------------------------- events
    void press(int act, int arg, int chip = -1)
    {
        if (follow_lead())
            return;  // (a press on a page of the lead the editor just left: dropped)
        note.clear(), note_bad = false;
        const int lead = h_.lead();
        if (act != WearNow)
            wear_now.clear();  // (offered once, right after the save)
        switch (act) {
        case Open: page = Page::Home; break;
        case Browse:
            pending_credit.clear();expected_hash.clear();characterRoute=false;
            browsing = arg == 3 ? For::GameFolder : arg == 2 ? For::Vicerpf : arg == 1 ? For::ReferenceFolder : For::Garment;
            if (browsing == For::GameFolder && !game_.empty())
                folder = game_;
            if (folder.empty()) {
                const auto p = h_.places();
                if (!p.empty())
                    folder = p.front().second;
            }
            list_folder();
            page = Page::Browse;
            break;
        case Place: {
            const auto p = h_.places();
            if (arg >= 0 && size_t(arg) < p.size())
                folder = p[size_t(arg)].second, list_folder();
            break;
        }
        case Up:
            if (folder.has_parent_path() && folder.parent_path() != folder)
                folder = folder.parent_path(), list_folder();
            break;
        case More: first_item += 120; break;
        case Item:
            if (arg == -1 && browsing == For::ReferenceFolder) {
                start(Run::Reference, {"reference", "--plugins", u8(h_.plugins()), "--from", u8(folder)});
                break;
            }
            if (arg == -1 && browsing == For::GameFolder) {
                choose_game(folder);
                break;
            }
            if (arg < 0 || size_t(arg) >= items.size())
                break;
            if (items[size_t(arg)].folder) {
                folder = items[size_t(arg)].path, list_folder();
                break;
            }
            picked(items[size_t(arg)].path);
            break;
        case AvatarReview:
            if(page==Page::Meshes && characterFile())page=Page::Avatar;
            break;
        case AutoRig:
            if(page==Page::Avatar)autoRig=!autoRig;
            break;
        case AvatarNew:
            if(page==Page::Avatar && run==Run::None && characterFile() && !job_.empty() && !noSlot() && !tooLarge() && h_.characters_ready()){
                write_text_atomic(job_/"credit.txt",plan.credit);
                write_text_atomic(job_/"title.txt",plan.label);
                start(Run::Avatar,{"avatar","--job",u8(job_),"--plugins",u8(h_.plugins()),"--sha",plan.source_sha256,"--rig-mode",autoRig?"static":"skin"});
            }
            break;
        case Back:
            if (page==Page::Avatar) page=Page::Meshes;
            else if (page == Page::Adjust && fitted)
                page = Page::Home;
            else if (page == Page::Browse && browsing != For::Garment)
                page = Page::Reference;
            else if (page == Page::Reference && ref_from_ == Page::Adjust && fitted)
                page = Page::Adjust;
            else
                page = Page::Home;
            region = -1;
            break;
        case Cancel:
            if (run != Run::None) {
                h_.cancel();
                note = run==Run::Avatar?"Cancelled. Check Imported characters before retrying if the slot was being saved.":"Cancelled. Nothing was changed.";
                run = Run::None;
                pending_wear_.clear();  // (a Wear waiting for this kit is not put on by a later build)
                page = back_;
                exact = exact || (fitted && page == Page::Adjust && fit_is_of_plan());
            }
            break;
        case KindChip:
            if (chip >= 0 && chip < 4)
                plan.kind = Kind(arg * 4 + chip);
            break;
        case LeadChip:
            if (chip == 0 || chip == 1)
                plan.sex = chip == 0 ? 2 : 1;
            break;
        case PartToggle: {
            auto it = std::find(plan.parts.begin(), plan.parts.end(), arg);
            if (it != plan.parts.end())
                plan.parts.erase(it);
            else if (arg >= 0 && size_t(arg) < inspected.parts.size())
                plan.parts.push_back(arg), std::sort(plan.parts.begin(), plan.parts.end());
            break;
        }
        case AllParts:
            plan.parts.clear();
            for (const auto& p : inspected.parts)
                if (!p.mannequin)
                    plan.parts.push_back(p.index);
            break;
        case Fit:
            if (plan.parts.empty())
                break;
            if (!fitted)
                plan.adjust = {};
            start_fit();
            break;
        case Meshes:
            if (arg == 1 && fitted)
                page = Page::Adjust;
            else if (!inspected.parts.empty())
                page = Page::Meshes;
            else
                start(Run::Inspect, {"inspect", "--job", u8(job_)});
            break;
        case Undo:
            if (!undo_.empty()) {
                plan.adjust = undo_.back();
                undo_.pop_back();
                adjusted(false);
            }
            break;
        case ResetFit:
            if (!plan.adjust.identity()) {
                remember();
                plan.adjust = {};
                adjusted(false);
            }
            break;
        case Region: region = region == arg ? -1 : arg; break;
        case RegionReset:
            if (arg >= 0 && arg < 8 && size_t(arg) < fit.colours.size()) {
                plan.region_rgb[size_t(arg)] = -1;
                fit.colours[size_t(arg)] = fit.auto_colours[size_t(arg)];
                ++preview_version;
            }
            break;
        case Save:
            if (!fitted || !exact) {
                note = "Wait for the exact fit before saving.";
                break;
            }
            write_plan();
            {
                std::vector<std::string> args{"save", "--job", u8(job_), "--plugins", u8(h_.plugins())};
                // 0.41.2 (a player's second "cubanchain" row): the id is the name and the fit's shape, so a changed fit
                // was saved beside the garment it was edited from. Now it replaces it (to the trash, as a save over the
                // same id does) - unless that one is worn, which stays until it is taken off.
                bool worn = false;
                for (const auto& x : saved)
                    worn |= x.id == editing_ && h_.worn(x);
                if (!editing_.empty() && !worn)
                    args.insert(args.end(), {"--replace", editing_});
                start(Run::Save, args);
            }
            break;
        case Saved: expanded = expanded == arg ? -1 : arg; break;
        case Wear:
        case TakeOff:
        case Edit:
        case Delete:
        case Build: entry_action(act, arg, lead); break;
        case Restore: start(Run::Restore, {"restore", "--plugins", u8(h_.plugins()), "--lead", lib::lead_key(lead ? lead : 2)}); break;
        case Reference:
            ref_from_ = page;
            page = Page::Reference;
            check_refs();
            break;
        case ReferenceAuto: {
            std::vector<std::string> args{"reference", "--plugins", u8(h_.plugins())};
            for (const auto& hnt : hints_)
                if (ref::has_carrier_files(hnt)) {
                    args.insert(args.end(), {"--from", u8(hnt)});
                    break;
                }
            start(Run::Reference, args);
            break;
        }
        case Retry:
            if (!last_args_.empty())
                start(last_run_, last_args_);
            break;
        case LayeredWear:
        case WearNow: {
            wear_now.clear();
            std::string why;
            if (h_.clothing_mode() != 1 && !h_.use_layered(why)) {
                note = "Clothing fit not changed: " + why, note_bad = true;
                break;
            }
            entry_action(Wear, arg, lead);
            break;
        }
        case UseLayered: {
            std::string why;
            if (h_.clothing_mode() == 1)
                break;
            if (h_.use_layered(why))
                note = "Clothing fit is Layered now: saved garments can be worn.";
            else
                note = "Clothing fit not changed: " + why, note_bad = true;
            break;
        }
        }
        h_.changed();
    }
    // a slider: drag (have frac), a step (keys) or its reset
    void slide(int arg, bool have_frac, float frac, int step, bool reset)
    {
        auto pick = [&](float v, float lo, float hi, float def, float unit) {
            if (reset)
                return def;
            const float x = have_frac ? lo + std::clamp(frac, 0.f, 1.f) * (hi - lo) : v + float(step) * unit;
            return std::clamp(std::round(x / unit) * unit, lo, hi);
        };
        if (arg == 10) {
            plan.colours = int(pick(float(plan.colours), 1, 8, 8, 1));
            h_.changed();
            return;
        }
        if (arg == 11) {
            view_yaw = pick(view_yaw, -180, 180, 20, 5);
            ++preview_version;
            h_.changed();
            return;
        }
        if (page != Page::Adjust || !fitted)
            return;
        fit::Adjust a = plan.adjust;
        switch (arg) {
        case 0: a.size = pick(a.size, 0.7f, 1.4f, 1, 0.01f); break;
        case 1: a.width = pick(a.width, 0.7f, 1.4f, 1, 0.01f); break;
        case 2: a.depth = pick(a.depth, 0.7f, 1.4f, 1, 0.01f); break;
        case 3: a.length = pick(a.length, 0.7f, 1.4f, 1, 0.01f); break;
        case 4: a.offset[0] = pick(a.offset[0], -0.1f, 0.1f, 0, 0.002f); break;
        case 5: a.offset[2] = pick(a.offset[2], -0.15f, 0.15f, 0, 0.002f); break;
        case 6: a.offset[1] = -pick(-a.offset[1], -0.1f, 0.1f, 0, 0.002f); break;
        case 7: a.yaw = pick(a.yaw, -45, 45, 0, 1); break;
        case 8: a.pitch = pick(a.pitch, -30, 30, 0, 1); break;
        case 9: a.roll = pick(a.roll, -30, 30, 0, 1); break;
        default: return;
        }
        if (a.size == plan.adjust.size && a.width == plan.adjust.width && a.depth == plan.adjust.depth && a.length == plan.adjust.length &&
            a.offset == plan.adjust.offset && a.yaw == plan.adjust.yaw && a.pitch == plan.adjust.pitch && a.roll == plan.adjust.roll)
            return;
        if (h_.now() - last_change_ > 0.8)
            remember();
        last_change_ = h_.now();
        plan.adjust = a;
        adjusted(true);
        h_.changed();
    }
    // a region's colour from the wheel or its RGB sliders
    void colour(int r, uint32_t rgb)
    {
        if (page != Page::Adjust || r < 0 || r >= 8 || size_t(r) >= fit.colours.size() || rgb > 0xffffff)
            return;
        plan.region_rgb[size_t(r)] = int(rgb);
        fit.colours[size_t(r)] = {uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb)};
        ++preview_version;
        h_.changed();
    }
    uint32_t colour_of(int r) const
    {
        if (r < 0 || size_t(r) >= fit.colours.size())
            return 0x808080;
        const auto& c = fit.colours[size_t(r)];
        return uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2];
    }
    uint32_t file_colour_of(int r) const
    {
        if (r < 0 || size_t(r) >= fit.auto_colours.size())
            return 0x808080;
        const auto& c = fit.auto_colours[size_t(r)];
        return uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2];
    }

    // ---------------------------------------------------------------- every tick
    void tick()
    {
        if (!cleaned_ && run == Run::None) {
            cleaned_ = true;
            clean_jobs();
        }
        follow_lead();
        const int lead = lead_;
        arrived();
        if (h_.now() - refs_at_ > 30)  // (the files are hashed: rarely, and at once after a setup or on the Game files page)
            check_refs();
        if (run != Run::None) {
            std::string answer;
            const int st = h_.poll(pct, step, answer);
            if (st == 0)
                return;
            const Run was = run;
            run = Run::None;
            if (st == 1)
                finished(was, answer);
            else {
                pending_wear_.clear(), wear_built_ = false;
                page = back_;
                note = st == 2 ? "Could not finish: " + answer : "The converter stopped.";
                if (auto_ref_)
                    note = "Your AutoFit converter's game files could not be used: " + (st == 2 ? answer : std::string("the converter stopped")) +
                           ". Open Game files for other ways.";
                note_bad = true;
                auto_ref_ = false;
                if (was == Run::Fit && fitted)
                    page = Page::Adjust, exact = exact || fit_is_of_plan();
            }
            h_.changed();
            return;
        }
        // a Modmee install beside an existing AutoFit converter: its decoded game files are checked into Modmee's own
        // cache once, by themselves (only read there), so the fit uses the game's body and Wear needs no setup step
        if (refs_known && !refs_ready && !hinted_ && lead && page == Page::Home)
            hinted_ = true, auto_reference();
        // an exact fit after the sliders rest
        if (dirty_ && h_.now() - last_change_ > 0.7 && page == Page::Adjust) {
            dirty_ = false;
            start_fit(false);
        }
    }

    // Browser entry points share the normal inspect, mesh selection and save path.
    void from_download(const fs::path& path,const std::string& sha,const std::string& credit,const std::string& title,bool character=false)
    {
        if(run!=Run::None || !lib::hex64s(sha) || !h_.lead()) return;
        browsing=For::Garment;
        expected_hash=sha;characterRoute=character;
        pending_credit=credit;
        picked(path);
        plan.label=label_text(title,40);
    }
    void from_local(const std::string& credit,bool character=false)
    {
        press(Browse,0);
        characterRoute=character;
        pending_credit=credit;
    }
    const fs::path& job() const { return job_; }
    bool reading() const { return list_ || refs_; }  // something Host::beside took is on its way
    const std::vector<fit::Adjust>& undo_stack() const { return undo_; }

private:
    Host& h_;
    fs::path job_;
    std::vector<fit::Adjust> undo_;
    double last_change_ = -100, listed_at_ = -100, refs_at_ = -100;
    std::string pending_credit,expected_hash;
    bool characterRoute=false,autoRig=false,reviewSource=false;
    size_t triangles() const{
        size_t count=0;
        for(const auto& part:inspected.parts)count+=size_t(part.triangles);
        return count;
    }
    bool tooLarge() const{return inspected.size>src::MODEL_LIMIT||triangles()>src::CHARACTER_TRIANGLES;}
    bool noSlot()const{
        return std::any_of(inspected.notes.begin(),inspected.notes.end(),[](const std::string& s){
            return s.starts_with("Character slots 8/8")||s.starts_with("Character slots unavailable");
        });
    }
    bool characterFile() const{
        auto e=lower(u8(plan.source.extension()));
        return reviewSource && !plan.credit.empty() && (e==".vrm"||e==".glb"||e==".gltf"||e==".character");
    }
    bool dirty_ = false;
    int lead_ = 0, listed_lead_ = 0;
    Page back_ = Page::Home;
    Page ref_from_ = Page::Home;   // the page Game files was opened from (Back returns to an open fit)
    fs::path game_;                // the game folder as last found (with the files' check)
    Run last_run_ = Run::None;
    std::vector<std::string> last_args_;
    std::string pending_wear_;
    bool wear_built_ = false;      // its kit is made: it goes on with the list that knows the kit
    bool reference_done_ = false;  // a game files setup ended: its note waits for the check
    // What was read beside the game. The work fills its own object and sets done last; only the newest one is taken over.
    struct Work {
        std::string failed;
        std::atomic<bool> done{false};
        virtual ~Work() = default;
    };
    struct ListWork : Work {
        int lead = 0;
        std::vector<lib::Entry> saved;
    };
    struct RefWork : Work {
        std::vector<fs::path> hints;
        fs::path game;
        bool ready = false;
        std::string status;
    };
    std::shared_ptr<ListWork> list_;
    std::shared_ptr<RefWork> refs_;
    std::string editing_;  // 0.41.2: the saved garment whose fit is open (Edit the fit): its Save replaces it
    std::vector<fs::path> hints_;  // Host::reference_hints, read with the files' check
    std::set<std::string> tried_;  // hint folders already offered to the converter this session
    bool auto_ref_ = false;        // the running reference job is the automatic one
    bool cleaned_ = false;         // earlier sessions' job folders removed (first tick)
    bool hinted_ = false;          // the folders of the last check were looked through (auto_reference): not every tick

    // The lead in the editor, followed at every tick, press and build of the rows (whichever comes first): a session - an
    // unsaved fit, a running job, a queued Wear - belongs to the lead it was made for. When another lead takes over it is
    // closed: the job cancelled (not a game files setup: that is no lead's), its waiting refit, open region and queued
    // Wear dropped. true: a lead was left (a press made for that lead's page is not applied).
    bool follow_lead()
    {
        const int lead = h_.lead();
        if (lead == lead_)
            return false;
        const bool left = lead_ != 0;
        // A new playable slot is independent of the editor lead. Keep polling even
        // across a lead change instead of terminating an in-progress publication.
        if (run != Run::None && run != Run::Reference && run != Run::Avatar) {
            h_.cancel(), run = Run::None;
            pending_wear_.clear();
            if (page == Page::Working)
                page = Page::Home;
        }
        if (left && run != Run::Avatar && page != Page::Home && page != Page::Reference) {
            page = Page::Home, note = "The editor changed lead: your unsaved fit was closed.";
            note_bad = false;
        }
        if (left)
            region = -1, dirty_ = false, pending_wear_.clear(), wear_built_ = false, ref_from_ = Page::Home;
        lead_ = lead;
        listed_at_ = -100;
        expanded = -1;
        h_.changed();
        return left;
    }

    void auto_reference()
    {
        for (const auto& hnt : hints_) {
            const std::string key = u8(hnt);
            if (key.empty() || tried_.count(key) || !ref::has_carrier_files(hnt))
                continue;
            tried_.insert(key);
            auto_ref_ = true;
            start(Run::Reference, {"reference", "--plugins", u8(h_.plugins()), "--from", key});
            if (run != Run::Reference)
                auto_ref_ = false;
            return;
        }
    }

    void slider(const std::function<void(const Row&)>& out, const std::string& text, int arg, float v, float lo, float hi, float def, const std::string& value)
    {
        Row r;
        r.kind = 1, r.text = text, r.value = value, r.act = Slider, r.arg = arg;
        r.frac = hi > lo ? (std::clamp(v, lo, hi) - lo) / (hi - lo) : 0;
        r.base = hi > lo ? (def - lo) / (hi - lo) : -1;
        r.changed = v != def;
        out(r);
    }
    // the saved garments: read (and their files checked) once, again only after a change or for another lead
    void listed(int lead)
    {
        if (listed_at_ >= 0 && listed_lead_ == lead)
            return;
        if (listed_lead_ != lead)  // (never another lead's garments while this one's are read)
            saved.clear(), saved_known = false;
        listed_at_ = h_.now();
        listed_lead_ = lead;
        list_ = std::make_shared<ListWork>();
        list_->lead = lead;
        read(list_, [plugins = h_.plugins()](ListWork& w) { w.saved = lib::list(plugins, w.lead); });
        list_arrived();
    }
    void check_refs()
    {
        refs_at_ = h_.now();
        refs_ = std::make_shared<RefWork>();
        read(refs_, [h = &h_, plugins = h_.plugins(), lead = h_.lead() ? h_.lead() : 2](RefWork& w) {
            w.hints = h->reference_hints();
            w.game = h->game();
            const ref::Set s = ref::load(plugins, fs::path(), lead);
            w.ready = s.has_carrier();
            w.status = w.ready ? std::string("Ready: the garment carrier") + (s.has_body() ? " and " + std::string(lead_name(lead)) + "'s body" : " (the body is approximate)") + "."
                               : "Not set up.";
            if (!w.ready && !s.notes.empty())
                w.status += " " + label_text(s.notes.front(), 120);
        });
        refs_arrived();
    }
    // Work that only reads files: on the host's own thread where it has one, else here and now.
    template <class W, class F> void read(const std::shared_ptr<W>& w, F f)
    {
        const auto job = [w, f] {
            try {
                f(*w);
            } catch (const std::exception& e) {
                w->failed = e.what();
            } catch (...) {
                w->failed = "unknown";
            }
            w->done = true;
        };
        if (!h_.beside(job))
            job();
    }
    // What was read is taken over on the game's thread. A failure is thrown there, as when it was read there.
    void arrived()
    {
        list_arrived();
        refs_arrived();
    }
    void list_arrived()
    {
        if (!list_ || !list_->done)
            return;
        const auto w = std::move(list_);
        list_.reset();
        if (!w->failed.empty()) {
            wear_built_ = false, pending_wear_.clear();
            fail(w->failed);
        }
        if (w->lead != listed_lead_)
            return;
        const std::string open = expanded >= 0 && expanded < int(saved.size()) ? saved[size_t(expanded)].id : std::string();
        saved = std::move(w->saved);
        saved_known = true;
        expanded = -1;
        for (size_t i = 0; i < saved.size() && !open.empty(); ++i)
            if (saved[i].id == open)
                expanded = int(i);
        h_.changed();
        if (wear_built_ && listed_at_ >= 0) {  // Wear on a garment without its kit: the kit is made and in this list
            wear_built_ = false;
            const std::string id = std::exchange(pending_wear_, {});
            for (size_t i = 0; i < saved.size(); ++i)
                if (saved[i].id == id) {
                    entry_action(Wear, int(i), h_.lead());
                    break;
                }
        }
    }
    void refs_arrived()
    {
        if (!refs_ || !refs_->done)
            return;
        const auto w = std::move(refs_);
        refs_.reset();
        if (!w->failed.empty()) {
            if (std::exchange(reference_done_, false))
                auto_ref_ = false, page = page == Page::Working ? Page::Home : page;
            fail(w->failed);
        }
        const bool same = refs_known && refs_ready == w->ready && refs_status == w->status && hints_ == w->hints && game_ == w->game;
        hints_ = std::move(w->hints), game_ = std::move(w->game);
        refs_ready = w->ready, refs_status = std::move(w->status), refs_known = true;
        if (std::exchange(reference_done_, false)) {
            if (auto_ref_) {
                auto_ref_ = false;
                note = refs_ready ? "Game files found with your AutoFit converter and checked: fits use the game's body, saved garments can be worn."
                                  : "Your AutoFit converter's game files do not match this game version. Open Game files for other ways.";
                page = Page::Home;
            } else {
                note = refs_ready ? "Game files ready." : "The game files were not found or do not match this game version.";
                page = Page::Reference;
            }
            note_bad = !refs_ready;
            h_.changed();
        } else if (!same)
            h_.changed();
    }
    void list_folder()
    {
        items.clear();
        first_item = 0;
        std::error_code ec;
        if (folder.empty() || !fs::is_directory(folder, ec))
            return;
        if (is_link(folder)) {
            note = "That folder is a link to somewhere else: choose the real folder.";
            return;
        }
        std::vector<Listing> dirs, files;
        size_t seen = 0;
        for (auto it = fs::directory_iterator(folder, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            if (++seen > 5000)
                break;
            const fs::path p = it->path();
            const std::string name = u8(p.filename());
            if (name.empty() || name[0] == '.' || is_link(p))
                continue;
            std::error_code e2;
            if (it->is_directory(e2)) {
                dirs.push_back({name, "", p, true});
                continue;
            }
            if (!it->is_regular_file(e2))
                continue;
            const std::string ext = lower(u8(p.extension()));
            const bool want = browsing == For::Garment ? (ext == ".glb" || ext == ".gltf" || ext == ".vrm" || ext == ".obj" || ext == ".fbx" || ext == ".stl" || ext == ".ply")
                            : browsing == For::Vicerpf ? lower(name) == "vicerpf.exe" || ext == ".exe"
                            : browsing == For::GameFolder ? lower(name) == "packs.rpf"
                                                       : false;
            if (!want && !(browsing == For::Garment && ext == ".character" && !pending_credit.empty()))  // (VicePeds: whole characters)
                continue;
            const uintmax_t size = it->file_size(e2);
            char b[48];
            snprintf(b, sizeof b, size >= (1u << 20) ? "%.1f MB" : "%.0f KB", size >= (1u << 20) ? double(size) / 1048576.0 : std::ceil(double(size) / 1024.0));
            files.push_back({name, std::string(b) + ", " + (ext.size() > 1 ? ext.substr(1) : ext), p, false});
        }
        auto by = [](const Listing& a, const Listing& b) { return lower(a.name) < lower(b.name); };
        std::sort(dirs.begin(), dirs.end(), by);
        std::sort(files.begin(), files.end(), by);
        items = std::move(files);
        items.insert(items.begin(), dirs.begin(), dirs.end());
    }
    // old job folders of earlier sessions go (only inside our jobs folder). Called on the studio's first tick, before
    // it has started any converter, so it never removes the folder of a running job.
    void clean_jobs()
    {
        std::error_code ec;
        const fs::path jobs = lib::jobs_dir(h_.plugins());
        if (!fs::is_directory(jobs, ec) || is_link(jobs))
            return;
        std::vector<fs::path> old;
        for (auto it = fs::directory_iterator(jobs, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            if (it->is_directory(ec) && !is_link(it->path()) && it->path() != job_)
                old.push_back(it->path());
        for (const auto& p : old)
            if (inside(jobs, p))
                fs::remove_all(p, ec);
    }
    void new_job()
    {
        std::error_code ec;
        const fs::path jobs = lib::jobs_dir(h_.plugins());
        fs::create_directories(jobs, ec);
        job_ = jobs / ("j" + lib::stamp());
        fs::create_directories(job_, ec);
    }
    // The game folder the player chose: checked for packs.rpf, then kept (modmee.ini game_dir=).
    void choose_game(const fs::path& dir)
    {
        const fs::path g = gamefiles::chosen_game_dir(dir);
        if (g.empty()) {
            note = "That folder has no packs.rpf. Choose the folder the game runs from (with Vodka, the folder Vodka runs the game from).";
            note_bad = true;
            return;
        }
        std::string why;
        if (!h_.set_game_dir(g, why)) {
            note = "Game folder not saved: " + why, note_bad = true;
            return;
        }
        check_refs();
        note = "Game folder saved: " + label_text(u8(g), 120) + ". Now choose Read them with my vicerpf.exe.";
        page = Page::Reference;
    }
    void picked(const fs::path& p)
    {
        if (browsing == For::Vicerpf) {
            game_ = h_.game();
            if (game_.empty()) {
                note = gamefiles::NOT_FOUND, note_bad = true;
                page = Page::Reference;
                return;
            }
            start(Run::Reference, {"reference", "--plugins", u8(h_.plugins()), "--vicerpf", u8(p), "--game", u8(game_)});
            return;
        }
        if (browsing == For::GameFolder) {
            choose_game(p.parent_path());
            return;
        }
        if (browsing != For::Garment)
            return;
        new_job();
        write_text_atomic(job_ / "source.txt", u8(p) + "\n");
        plan = Plan{};
        plan.source = p;
        plan.credit=pending_credit;
        reviewSource=!pending_credit.empty();
        plan.sex = h_.lead() ? h_.lead() : 2;
        plan.label = label_text(u8(p.stem()), 40);
        fitted = exact = dirty_ = false;
        undo_.clear();
        region = -1;
        inspected = {};
        autoRig=false;
        if(characterRoute&&!characterFile()){
            note="Choose a permitted GLB, glTF or VRM character.";return;
        }
        if(characterFile())
            start(Run::Inspect,{"inspect","--job",u8(job_),"--avatar-preview","yes","--plugins",u8(h_.plugins())});
        else start(Run::Inspect, {"inspect", "--job", u8(job_)});
    }
    void write_plan()
    {
        if (job_.empty())  // (never a plan.txt outside a job folder of our own)
            fail("no garment is open: pick its file again");
        write_text_atomic(job_ / "plan.txt", plan.text());
    }
    // Edit opens a saved garment in a new job folder: its fit, its picture and its preview go along, because Save takes
    // them from there. (Up to 0.42.0 they stayed behind: a new colour could only be saved after a slider had moved, and
    // not at all once the original file was gone.)
    void take_along(const fs::path& from)
    {
        std::error_code ec;
        for (const char* name : {"fit.mgf", "preview.png", picnote::PICTURE_NAME})
            if (fs::is_regular_file(from / name, ec))
                write_file_atomic(job_ / name, read_file(from / name, 64 << 20, "saved garment"));
        const std::string line = "shape_key " + plan.shape_key() + "\n";
        std::string t = fs::is_regular_file(from / "fit.txt", ec) ? read_text(from / "fit.txt", 1 << 20) : std::string();
        if (t.find(line) == std::string::npos)  // (a saved plan and its fit belong together: lib::save)
            t = line + t;
        write_text_atomic(job_ / "fit.txt", t);
    }
    // does the last finished fit in the job folder belong to the plan as it stands? (after a fit that failed or was cancelled)
    bool fit_is_of_plan() const
    {
        try {
            return !job_.empty() && read_text(job_ / "fit.txt", 1 << 20).find("shape_key " + plan.shape_key() + "\n") != std::string::npos;
        } catch (const Error&) {
            return false;
        }
    }
    void start_fit(bool show = true)
    {
        write_plan();
        if (show)
            start(Run::Fit, {"fit", "--job", u8(job_), "--plugins", u8(h_.plugins())});
        else {
            std::string why;
            if (run == Run::None && h_.start({"fit", "--job", u8(job_), "--plugins", u8(h_.plugins())}, why))
                run = Run::Fit, back_ = Page::Adjust, pct = 0, step.clear();
        }
    }
    void start(Run r, const std::vector<std::string>& args)
    {
        if (run != Run::None) {
            note = "One thing at a time: wait or cancel first.";
            return;
        }
        std::string why;
        last_run_ = r, last_args_ = args;
        if (!h_.start(args, why)) {
            note = "The converter did not start: " + why;
            note_bad = true;
            return;
        }
        back_ = page == Page::Working ? back_ : page;
        run = r, pct = 0, step.clear();
        page = Page::Working;
    }
    void finished(Run was, const std::string& answer)
    {
        switch (was) {
        case Run::Avatar:
            page=Page::Home;
            note="New slot saved. After a normal restart open F5 > Character > Imported characters > Play as.";
            break;
        case Run::Inspect:
            editing_.clear();  // (a new file: a new garment)
            try {
                inspected = pipe::parse_inspect(read_text(job_ / "inspect.txt", 1 << 20));
                if (!expected_hash.empty() && expected_hash!=inspected.sha256)
                    fail("Downloaded file changed. Search again.");
                expected_hash.clear();
                if(!inspected.credit.empty() && plan.credit.find(inspected.credit)==std::string::npos)
                    plan.credit+=(plan.credit.empty()?"":" / ")+inspected.credit;
                plan.source_sha256 = inspected.sha256;
                plan.source_size = inspected.size;
                plan.kind = inspected.kind;
                plan.parts.clear();
                for (const auto& p : inspected.parts)
                    if (!p.mannequin && inspected.format!="vrm")
                        plan.parts.push_back(p.index);
                page = characterRoute && characterFile()?Page::Avatar:Page::Meshes;
            } catch (const Error& e) {
                note = e.what(), note_bad = true, page = Page::Home;
            }
            break;
        case Run::Fit:
            try {
                const auto txt = read_text(job_ / "fit.txt", 1 << 20);
                if (txt.find("shape_key " + plan.shape_key() + "\n") == std::string::npos) {
                    dirty_ = true;  // (the sliders moved on while it ran: fit again)
                    page = Page::Adjust;
                    break;
                }
                Fitted f = mgf_read(read_file(job_ / "fit.mgf", 64 << 20, "fitted garment"));
                for (size_t r = 0; r < f.colours.size(); ++r)
                    if (plan.region_rgb[r] >= 0)
                        f.colours[r] = {uint8_t(plan.region_rgb[r] >> 16), uint8_t(plan.region_rgb[r] >> 8), uint8_t(plan.region_rgb[r])};
                for (size_t r = f.colours.size(); r < 8; ++r)
                    plan.region_rgb[r] = -1;
                fit = std::move(f);
                shown = fit.pos;
                fitted = exact = true;
                fit_notes.clear();
                for (const auto& line : split(txt, '\n'))
                    if (line.rfind("note ", 0) == 0 && fit_notes.size() < 400)
                        fit_notes += (fit_notes.empty() ? "" : " ") + line.substr(5) + ".";
                ++preview_version;
                page = Page::Adjust;
            } catch (const Error& e) {
                note = e.what(), note_bad = true, page = Page::Meshes;
            }
            break;
        case Run::Save: {
            const auto w = words(answer);
            const auto nokit = answer.find(" nokit ");  // "save <id> nokit <why>" (helper_main.cpp)
            note = "Saved for " + std::string(lead_name(plan.sex)) +
                   (w.size() > 2 && w[2] == "kit" ? "."
                    : refs_ready && nokit != std::string::npos
                        ? ", but its kit was not made: " + label_text(answer.substr(nokit + 7), 160) + ". Open it and choose Build its kit now."
                        : ". Its kit is made once the game files are set up.");
            note_bad = w.size() > 2 && w[2] != "kit" && refs_ready;
            if (w.size() > 1)
                wear_now = w[1];  // 0.41.2: Home offers Wear now for it
            editing_.clear();
            page = Page::Home;
            listed_at_ = -100;
            fitted = exact = false;
            break;
        }
        case Run::Build:
            note = "Kit ready.";
            page = Page::Home;
            listed_at_ = -100;
            if (!pending_wear_.empty() && h_.lead()) {
                wear_built_ = true;
                listed(h_.lead());
            }
            break;
        case Run::Reference:
            reference_done_ = true;  // (the note and the page follow with the check: refs_arrived)
            check_refs();
            break;
        case Run::Remove:
            note = "Deleted. Put back the last deleted brings it back.";
            page = Page::Home;
            listed_at_ = -100, expanded = -1;
            break;
        case Run::Restore:
            note = "Put back.";
            page = Page::Home;
            listed_at_ = -100;
            break;
        default: break;
        }
    }
    void remember()
    {
        if (undo_.empty() || !(undo_.back().size == plan.adjust.size && undo_.back().width == plan.adjust.width &&
                               undo_.back().depth == plan.adjust.depth && undo_.back().length == plan.adjust.length &&
                               undo_.back().offset == plan.adjust.offset && undo_.back().yaw == plan.adjust.yaw &&
                               undo_.back().pitch == plan.adjust.pitch && undo_.back().roll == plan.adjust.roll))
            undo_.push_back(plan.adjust);
        if (undo_.size() > 64)
            undo_.erase(undo_.begin());
    }
    void adjusted(bool sliding)
    {
        shown = fit.pos;
        readjust(shown, fit.centre, fit.adjust, plan.adjust);
        exact = false;
        dirty_ = true;
        if (!sliding)
            last_change_ = h_.now() - 1;
        ++preview_version;
    }
    void entry_action(int act, int arg, int lead)
    {
        if (arg < 0 || size_t(arg) >= saved.size())
            return;
        const lib::Entry e = saved[size_t(arg)];
        std::string why;
        if (act == Delete) {
            if (h_.worn(e) && !h_.take_off(e, why)) {
                note = "Take it off first: " + why;
                return;
            }
            start(Run::Remove, {"remove", "--plugins", u8(h_.plugins()), "--lead", lib::lead_key(e.sex), "--id", e.id});
            return;
        }
        if (!e.ok) {
            note = "This saved garment is damaged: " + e.problem;
            return;
        }
        if (act == Build) {
            start(Run::Build, {"build", "--entry", u8(e.dir), "--plugins", u8(h_.plugins())});
            return;
        }
        if (act == TakeOff) {
            note = h_.take_off(e, why) ? "It comes off when F5 closes." : "Not taken off: " + why;
            return;
        }
        if (act == Edit) {
            try {
                expected_hash.clear();characterRoute=false;reviewSource=false;
                plan = parse_plan(read_text(e.dir / "plan.txt", 1 << 16));
                fit = mgf_read(read_file(e.dir / "fit.mgf", 64 << 20, "fitted garment"));
                shown = fit.pos;
                fitted = exact = true;
                dirty_ = false;
                fit_notes.clear();
                undo_.clear();
                region = -1;
                inspected = {};
                new_job();
                write_text_atomic(job_ / "source.txt", u8(plan.source) + "\n");
                take_along(e.dir);
                std::error_code ec;
                const bool source = fs::is_regular_file(plan.source, ec);
                if (!source)
                    note = "The original file was moved: you can recolour and save, not refit.";
                else if (!fs::is_regular_file(job_ / picnote::PICTURE_NAME, ec)) {
                    // (saved before 0.42.1, or its picture could not be made then: the notes of the new fit say which)
                    note = "This garment has no picture of its own yet, so it is fitted again now. Save as keeps the new fit, Back leaves the old one.";
                    exact = false, dirty_ = true, last_change_ = h_.now() - 1;
                }
                editing_ = e.id;
                ++preview_version;
                page = Page::Adjust;
            } catch (const Error& x) {
                note = x.what(), note_bad = true;
            }
            return;
        }
        // Wear: only on the lead it was made for, in the same session state, with its kit
        if (e.sex != lead) {
            note = std::string("This garment was fitted to ") + lead_name(e.sex) + ".";
            return;
        }
        if (h_.clothing_mode() != 1) {
            note = "Wearing needs Clothing fit: Layered. Choose Switch to Layered and wear, or Use Layered fit.";
            note_bad = true;
            return;
        }
        if (!h_.free_to_wear(why)) {
            note = "Not now: " + why;
            return;
        }
        if (!e.has_kit()) {
            if (!refs_ready) {
                note = "Wearing needs the game files: open Game files.";
                return;
            }
            pending_wear_ = e.id;
            start(Run::Build, {"build", "--entry", u8(e.dir), "--plugins", u8(h_.plugins())});
            return;
        }
        note = h_.equip(e, why) ? "Close F5 to put it on " + std::string(lead_name(lead)) + "." : "Not worn: " + why;
        note_bad = note.rfind("Not", 0) == 0;
    }
};

}  // namespace mgs::ui

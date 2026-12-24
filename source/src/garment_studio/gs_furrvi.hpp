// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee: models finished in FurrVI Studio's Workshop, and VicePeds characters, for Modmee's own importers.
//
// A Workshop project is a folder: a body has build\character.glb, a garment has fitted.glb. A VicePeds .character file
// can hold the model its importer made. Both programs put the model on the game's own skeleton, so nothing is fitted a
// second time here. Everything in this file only reads, except copy_source() and with_joints(), which write into the
// import's own job folder. In the game only small files and headers are read; whole models are for the helper program.
//
// Formats only, no code of either program: NOTICE-furrvi-viceped.md.
#pragma once
#include "gs_garment.hpp"
#include "gs_json.hpp"
#include "../furrvi_looks.hpp"

namespace mgs::studio {

inline constexpr uint64_t kSmall = 1u << 20;                    // a project's own text files
inline constexpr uint64_t kModel = uint64_t(128) << 20;         // the largest model Modmee's importers take
inline constexpr uint64_t kCharacter = uint64_t(512) << 20;     // a .character file: the finished game model is in it too
inline constexpr size_t kProjects = 200, kEntries = 2000;       // shown from one folder, looked at in it

enum class What { None, Body, Garment, Picture, Face, Character };
inline const char* what_label(What w)
{
    static const char* const s[] = {"", "Body", "Garment", "Picture", "Face", "Custom Body"};
    return s[std::clamp(int(w), 0, 5)];
}

struct Project {
    What what = What::None;
    fs::path folder;                 // the project's folder (a .character file's own folder)
    fs::path model;                  // the file Modmee's importer opens
    std::string name;                // as the player sees it
    int sex = 0;                     // 1 Jason, 2 Lucia, 0 unknown
    Kind kind = Kind::Top;           // garments
    std::string host;                // the game piece a garment was made from
    std::string problem;             // why it cannot be opened, in one sentence; empty: it can
    std::vector<std::string> notes;  // worth knowing, but no reason to stop
    bool ok() const { return what != What::None && problem.empty() && !model.empty(); }
};

// ---------------------------------------------------------------- names and paths out of other programs' files
// One name in a folder: no way up, no drive, no second stream, no device.
inline bool plain_name(const std::string& s)
{
    if (s.empty() || s.size() > 200 || s.back() == '.' || s.back() == ' ')
        return false;
    for (const char c : s)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F || strchr("/\\:*?\"<>|", c))
            return false;
    std::string stem = lower(s.substr(0, s.find('.')));
    while (!stem.empty() && stem.back() == ' ')
        stem.pop_back();
    for (const char* device : {"con", "prn", "aux", "nul", "conin$", "conout$"})
        if (stem == device)
            return false;
    if (stem.rfind("com", 0) == 0 || stem.rfind("lpt", 0) == 0) {
        const std::string n = stem.substr(3);
        if ((n.size() == 1 && n[0] >= '0' && n[0] <= '9') || n == "\xC2\xB9" || n == "\xC2\xB2" || n == "\xC2\xB3")
            return false;
    }
    return true;
}
// A path written inside a project, from the project's folder down. Empty: it does not stay in it.
inline fs::path below(const fs::path& root, const std::string& written)
{
    if (written.empty() || written.size() > 260)
        return {};
    fs::path at = root;
    for (size_t a = 0;;) {
        const size_t b = written.find_first_of("/\\", a);
        const std::string part = written.substr(a, b == std::string::npos ? b : b - a);
        if (!plain_name(part))
            return {};
        at /= from_u8(part);
        if (is_link(at))
            return {};
        if (b == std::string::npos)
            return at;
        a = b + 1;
    }
}
// Any text of theirs before a player reads it.
inline std::string said(const std::string& s, size_t n = 48) { return furrvi::shown(s, n); }
inline bool file_at(const fs::path& p)
{
    std::error_code ec;
    return !is_link(p) && fs::is_regular_file(p, ec);
}
inline int sex_of(const std::string& s)
{
    const std::string k = lower(s);
    return k == "lucia" || k == "female" ? 2 : k == "jason" || k == "male" ? 1 : 0;
}

// ---------------------------------------------------------------- the first bytes of a file
struct Head {
    std::vector<uint8_t> bytes;
    uint64_t size = 0;
};
inline Head head_of(const fs::path& p, uint64_t limit, size_t want, const char* what)
{
    std::error_code ec;
    if (!file_at(p))
        fail(std::string("The ") + what + " is missing or is a link.");
    Head h;
    h.size = fs::file_size(p, ec);
    if (ec)
        fail(std::string("The ") + what + " cannot be read.");
    if (h.size > limit)
        fail(std::string("The ") + what + " is larger than " + std::to_string(limit >> 20) + " MB.");
    std::ifstream f(p, std::ios::binary);
    h.bytes.resize(size_t(std::min<uint64_t>(h.size, want)));
    if (!h.bytes.empty() && !f.read(reinterpret_cast<char*>(h.bytes.data()), std::streamsize(h.bytes.size())))
        fail(std::string("The ") + what + " cannot be read.");
    return h;
}
// The header of a .glb: is it whole? (The model itself is judged by the importer.)
inline void check_glb(const fs::path& p)
{
    const Head h = head_of(p, kModel, 20, "model");
    const Bytes b(h.bytes);
    if (h.size < 20 || memcmp(b.p, "glTF", 4) || b.u32(4) != 2)
        fail("The model is not a .glb file (glTF 2.0).");
    if (b.u32(8) != h.size)
        fail("The model file is incomplete. Build it again in FurrVI Studio.");
    if (b.u32(16) != 0x4E4F534Au || !b.u32(12) || b.u32(12) > h.size - 20)
        fail("The model file is damaged. Build it again in FurrVI Studio.");
}
// The picture sheet beside a built body ("FTEX"). Modmee takes the pictures inside the model, so a bad sheet is a note.
inline std::string tex_problem(const fs::path& p)
{
    try {
        const Head h = head_of(p, uint64_t(80) << 20, 20, "picture sheet");
        const Bytes b(h.bytes);
        if (h.size < 20 || memcmp(b.p, "FTEX", 4))
            return "not a picture sheet";
        if (b.u16(4) != 2)
            return "from another version";
        const uint64_t w = b.u32(8), t = b.u32(12), n = b.u32(16);
        if (!w || !t || w > 4096 || t > 4096 || n > 4096)
            return "damaged";
        return h.size == 20 + n * 24 + w * t * 4 ? "" : "incomplete";
    } catch (const Error&) {
        return "unreadable";
    }
}

// ---------------------------------------------------------------- .character (VicePeds)
struct Packed {
    int sex = 0;
    std::string name, sha256;
    uint64_t at = 0, bytes = 0;  // the importer's own model inside the file; 0 bytes: the file has none
};
inline Packed character_head(const fs::path& p)
{
    Head h = head_of(p, kCharacter, 16, "character file");
    if (h.size < 16 || memcmp(h.bytes.data(), "GTA6CHAR", 8))
        fail("This is not a VicePeds character.");
    const uint32_t format = Bytes(h.bytes).u32(8), n = Bytes(h.bytes).u32(12);
    if (format != 1 && format != 2)
        fail("This character comes from another version of VicePeds. Update Modmee, or save it again there.");
    if (!n || n > kSmall || n > h.size - 16)
        fail("The character file is damaged or incomplete.");
    h = head_of(p, kCharacter, 16 + size_t(n), "character file");
    const json::Value j = json::parse(reinterpret_cast<const char*>(h.bytes.data()) + 16, n);
    if (!j.is_obj())
        fail("The character file is damaged or incomplete.");
    Packed r;
    r.sex = format == 2 ? 2 : 1;
    r.name = said(j["name"].str());
    const json::Value& part = j["parts"]["source"];
    if (!part.is_arr())
        return r;
    const uint64_t base = (16 + uint64_t(n) + 15) / 16 * 16;
    const long long at = part[size_t(0)].index(), bytes = part[size_t(1)].index();
    uint64_t unused = 0;
    const std::string sha = lower(part[size_t(2)].str());
    if (at < 0 || bytes < 20 || at % 16 || base > h.size || uint64_t(at) > h.size - base || uint64_t(bytes) > h.size - base - uint64_t(at) || sha.size() != 64)
        fail("The character file is damaged or incomplete.");
    for (size_t i = 0; i < 64; i += 16)
        if (!parse_hex(sha.substr(i, 16), unused))
            fail("The character file is damaged or incomplete.");
    if (uint64_t(bytes) > kModel)
        fail("The model in this character is larger than 128 MB.");
    r.at = base + uint64_t(at), r.bytes = uint64_t(bytes), r.sha256 = sha;
    return r;
}
// The model out of a .character file, written to `to` only when it is byte for byte what the file says it holds.
inline void copy_source(const fs::path& from, const fs::path& to, const Job& job = {})
{
    const Packed p = character_head(from);
    if (!p.bytes)
        fail("This character holds only the finished game model. Save it again in the VicePeds importer (1.0.4 or newer).");
    std::ifstream in(from, std::ios::binary);
    in.seekg(std::streamoff(p.at));
    std::vector<uint8_t> d(size_t(p.bytes));
    Sha256 sum;
    for (size_t at = 0; at < d.size();) {
        job.check();
        const size_t k = std::min(d.size() - at, size_t(4) << 20);
        if (!in.read(reinterpret_cast<char*>(d.data() + at), std::streamsize(k)))
            fail("The character file is damaged or incomplete.");
        sum.update(d.data() + at, k);
        at += k;
    }
    if (sum.hex() != p.sha256)
        fail("The model in this character is damaged: its checksum does not match.");
    write_file_atomic(to, d);
}

// ---------------------------------------------------------------- Workshop projects
// Which kind of clothing. The game's piece names say it: "shoesflipflops_fr1_007_low_fh", "cs_rafa_jacketbomber_mr1_000_…":
// the word before the body, and it starts with the type.
inline Kind kind_of(const std::string& host)
{
    std::string w = lower(host);
    w = w.substr(0, std::min({w.find("_mr1_"), w.find("_fr1_"), w.size()}));
    if (const size_t cut = w.rfind('_'); cut != std::string::npos)
        w = w.substr(cut + 1);
    auto starts = [&](std::initializer_list<const char*> list) {
        return std::any_of(list.begin(), list.end(), [&](const char* s) { return w.rfind(s, 0) == 0; });
    };
    if (starts({"shoe", "boot", "sneaker", "heel", "sandal", "flipflop", "loafer", "slipper"}))
        return Kind::Shoes;
    if (starts({"jeans", "pants", "shorts", "skirt", "trouser", "legging", "tights", "undies", "chino", "jogger", "sweatpant", "capri", "cargo", "swimtrunk", "boxer", "brief"}))
        return Kind::Bottom;
    if (starts({"dress", "jumpsuit", "romper", "overall", "coverall", "swimsuit", "bodysuit", "onesie", "wetsuit"}))
        return Kind::Full;
    if (starts({"backpack", "bag", "handbag", "purse", "fannypack", "satchel"}))
        return Kind::Bag;
    if (starts({"specs", "glasses", "sunglasses", "goggles"}))
        return Kind::Glasses;
    if (starts({"hat", "cap", "beanie", "helmet", "visor"}))
        return Kind::Hat;
    return Kind::Top;
}
inline json::Value small_json(const fs::path& p)
{
    const std::string s = read_text(p, kSmall);
    const size_t bom = s.rfind("\xEF\xBB\xBF", 0) == 0 ? 3 : 0;
    json::Value v = json::parse(s.data() + bom, s.size() - bom);
    if (!v.is_obj())
        fail("not a project file");
    return v;
}
inline constexpr const char* kUnreadable = "This project's files are damaged. Open it in FurrVI Studio once and try again.";

inline void body(const json::Value& j, Project& p)
{
    p.what = What::Body;
    p.sex = sex_of(j["character"].str());
    const long long version = j["version"].index();
    if (version != 1) {
        p.problem = version > 1 ? "This project comes from a newer FurrVI Studio (version " + std::to_string(version) + "). Update Modmee, or choose its character.glb yourself."
                                : kUnreadable;
        return;
    }
    const fs::path build = below(p.folder, "build");
    fs::path model = build / "character.glb";
    if (build.empty() || !file_at(model)) {
        p.problem = "Not built yet. Build this body in FurrVI Studio first.";
        return;
    }
    if (const fs::path run = build / "runtime.txt"; file_at(run)) {
        std::map<std::string, std::string> says;
        for (const auto& line : split(read_text(run, 4096), '\n'))
            if (const size_t eq = line.find('='); eq != std::string::npos)
                says.emplace(trim(line.substr(0, eq)), trim(line.substr(eq + 1)));
        if (const auto format = says.find("format"); format != says.end() && format->second != "1") {
            p.problem = "This body was built by a newer FurrVI Studio. Update Modmee.";
            return;
        }
        if (const int sex = sex_of(says["character"]))
            p.sex = sex;
        if (!says["glb"].empty()) {
            model = below(p.folder, says["glb"]);
            if (model.empty() || lower(u8(model.extension())) != ".glb") {
                p.problem = "This project points to a file outside its own folder, so Modmee does not open it.";
                return;
            }
            if (!file_at(model)) {
                p.problem = "Not built yet. Build this body in FurrVI Studio first.";
                return;
            }
        }
        if (!says["tex"].empty()) {
            const fs::path tex = below(p.folder, says["tex"]);
            const std::string bad = tex.empty() ? "outside the project" : tex_problem(tex);
            if (!bad.empty())
                p.notes.push_back("Its picture sheet is " + bad + "; Modmee uses the pictures inside the model.");
        }
    }
    check_glb(model);
    if (const fs::path note = build / "build.json"; file_at(note)) {
        const json::Value b = small_json(note);
        std::error_code ec;
        const long long bytes = b["pack"]["bytes"].index();
        if (b["version"].index() > 1)
            p.notes.push_back("Its build notes come from a newer FurrVI Studio.");
        else if (bytes >= 0 && uint64_t(bytes) != fs::file_size(model, ec))
            p.notes.push_back("The model changed after FurrVI Studio built it.");
    }
    p.model = model;
}
inline void garment(const json::Value* project, Project& p)
{
    p.what = What::Garment;
    const fs::path fitted = p.folder / "fitted.glb", facts = p.folder / "fit.json";
    if (!file_at(fitted) || !file_at(facts)) {
        p.problem = "Not fitted yet. Fit this garment in FurrVI Studio first.";
        if (project)
            p.sex = sex_of((*project)["body"].str());
        return;
    }
    const json::Value j = small_json(facts);
    if (const std::string name = said(j["name"].str()); !name.empty())
        p.name = name;
    p.host = said(j["host"]["id"].str(), 120);
    p.kind = kind_of(p.host);
    // The Studio fits on Lucia unless the file says otherwise. The game piece's own name says which body it is for.
    const std::string body = j["body"].str();
    p.sex = body.empty() ? 2 : sex_of(body);
    const int host = p.host.find("_mr1_") != std::string::npos ? 1 : p.host.find("_fr1_") != std::string::npos ? 2 : 0;
    if (host && p.sex != host)
        p.sex = host;
    if (!p.sex) {
        p.problem = "This garment was made for a character Modmee does not dress.";
        return;
    }
    check_glb(fitted);
    p.model = fitted;
}
inline void character(const fs::path& file, Project& p)
{
    p.what = What::Character;
    p.folder = file.parent_path();
    const Packed c = character_head(file);
    p.sex = c.sex;
    if (!c.name.empty())
        p.name = c.name;
    if (!c.bytes) {
        p.problem = "It holds only the finished game model. Save it again in the VicePeds importer (1.0.4 or newer).";
        return;
    }
    p.model = file;
}
// What lies at `picked`: a project's folder, a .character file, or a finished model inside a project. Never throws.
inline Project open(const fs::path& picked)
{
    Project p;
    p.folder = picked;
    p.name = said(u8(picked.stem()));
    try {
        std::error_code ec;
        if (is_link(picked))
            return p;
        fs::path given;
        if (fs::is_regular_file(picked, ec)) {
            const std::string name = lower(u8(picked.filename()));
            if (name.size() > 10 && name.compare(name.size() - 10, 10, ".character") == 0) {
                character(picked, p);
                return p;
            }
            const fs::path at = picked.parent_path();
            if (name == "fitted.glb" && file_at(at / "fit.json"))
                p.folder = at;
            else if (name == "character.glb" && lower(u8(at.filename())) == "build" && file_at(at.parent_path() / "project.json"))
                p.folder = at.parent_path();
            else
                return p;
            given = picked;
        } else if (!fs::is_directory(picked, ec))
            return p;
        p.name = said(u8(p.folder.filename()));
        if (is_link(p.folder))
            return p;
        json::Value project;
        const bool has = file_at(p.folder / "project.json");
        if (has) {
            try {
                project = small_json(p.folder / "project.json");
            } catch (const Error&) {
                p.what = What::None;  // (which kind is not known: only the sentence below is shown)
                p.problem = kUnreadable;
                return p;
            }
            if (const std::string name = said(project["name"].str()); !name.empty())
                p.name = name;
        }
        const std::string flow = has ? lower(project["workflow"].str()) : std::string();
        if (flow == "texture") {
            p.what = What::Picture;
            p.sex = sex_of(project["body"].str());
            p.problem = "A picture on one of the game's own pieces: it holds no model to import.";
        } else if (flow == "face") {
            p.what = What::Face;
            p.sex = sex_of(project["character"].str());
            p.problem = "A face made on the game's head: Modmee has no way to put one on.";
        } else if (flow == "body") {
            body(project, p);
            // (the player picked the model itself: a project from a newer Studio does not stand in the way)
            if (!given.empty() && !p.problem.empty()) {
                p.notes.assign(1, p.problem);
                p.problem.clear();
                check_glb(given);
            }
        } else if (file_at(p.folder / "fit.json") || file_at(p.folder / "fitted.glb") || file_at(p.folder / "prepared.glb") ||
                   (has && file_at(p.folder / "source.glb")))
            garment(has ? &project : nullptr, p);
        if (!given.empty() && p.problem.empty())
            p.model = given;
    } catch (const std::exception& e) {
        // (a sentence of ours ends with a full stop; everything else is a detail nobody can act on)
        const std::string why = e.what();
        p.problem = !why.empty() && why.back() == '.' ? why : kUnreadable;
    } catch (...) {
        p.problem = kUnreadable;
    }
    if (!p.problem.empty())
        p.model.clear();
    return p;
}
// The projects and characters in a folder, newest first. Only names and dates: open() reads one when it is shown.
inline std::vector<fs::path> list(const fs::path& folder, bool characters)
{
    std::vector<std::pair<fs::file_time_type, fs::path>> found;
    std::error_code ec;
    if (folder.empty() || is_link(folder) || !fs::is_directory(folder, ec))
        return {};
    size_t seen = 0;
    for (auto it = fs::directory_iterator(folder, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        if (++seen > kEntries)
            break;
        std::error_code e;
        const fs::path p = it->path();
        const std::string name = u8(p.filename());
        if (name.empty() || name[0] == '.')
            continue;
        const bool want = characters ? lower(u8(p.extension())) == ".character" && it->is_regular_file(e)
                                     : it->is_directory(e) && (fs::is_regular_file(p / "project.json", e) || fs::is_regular_file(p / "fit.json", e));
        if (!want || is_link(p))
            continue;
        const auto when = fs::last_write_time(characters ? p : p / (fs::is_regular_file(p / "project.json", e) ? "project.json" : "fit.json"), e);
        found.push_back({e ? fs::file_time_type::min() : when, p});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    if (found.size() > kProjects)
        found.resize(kProjects);
    std::vector<fs::path> r;
    for (auto& f : found)
        r.push_back(std::move(f.second));
    return r;
}

// ---------------------------------------------------------------- a finished character for tools/characters/pack.py
// The joints pack.py cannot do without. FurrVI Studio writes only the joints that carry skin, so one or two of these can
// be missing (the lowest spine joint, mostly). Each is put beside the joint above it, at the game skeleton's distances
// rounded to centimetres; pack.py only needs them as the end of a limb. y up, z forward, the wearer's left on +x.
struct Joint {
    const char* name;
    const char* from;
    V3 off;
};
inline const std::vector<Joint>& main_joints()
{
    static const std::vector<Joint> list = {
        {"pelvis", "", {0, 0, 0}},
        {"spine0", "pelvis", {0, .01f, -.01f}},
        {"spine5", "spine0", {0, .35f, -.05f}},
        {"neck1", "spine5", {0, .14f, .05f}},
        {"head", "neck1", {0, .09f, .03f}},
        {"l_upperarm", "spine5", {.17f, .04f, .03f}},
        {"r_upperarm", "spine5", {-.17f, .04f, .03f}},
        {"l_forearm", "l_upperarm", {.21f, -.19f, .03f}},
        {"r_forearm", "r_upperarm", {-.21f, -.19f, .03f}},
        {"l_hand", "l_forearm", {.15f, -.15f, .15f}},
        {"r_hand", "r_forearm", {-.15f, -.15f, .15f}},
        {"l_thigh", "pelvis", {.09f, -.08f, .01f}},
        {"r_thigh", "pelvis", {-.09f, -.08f, .01f}},
        {"l_calf", "l_thigh", {.03f, -.43f, -.01f}},
        {"r_calf", "r_thigh", {-.03f, -.43f, -.01f}},
        {"l_foot", "l_calf", {.03f, -.42f, -.06f}},
        {"r_foot", "r_calf", {-.03f, -.42f, -.06f}},
    };
    return list;
}
// "SKEL_L_Hand", "Armature|bm_l_hand" -> "l_hand"; "" for any other name
inline std::string game_joint(std::string name)
{
    if (const size_t cut = name.find_last_of(":|"); cut != std::string::npos)
        name = name.substr(cut + 1);
    name = lower(name);
    return name.rfind("skel_", 0) == 0 ? name.substr(5) : name.rfind("bm_", 0) == 0 ? name.substr(3) : std::string();
}
struct Glb {
    std::vector<uint8_t> bytes;
    size_t json = 0;  // length of the JSON chunk; it starts at byte 20
    json::Value doc;
};
inline Glb read_glb(const fs::path& p)
{
    Glb g;
    g.bytes = read_file(p, kModel, "model");
    const Bytes b(g.bytes);
    if (g.bytes.size() < 20 || memcmp(b.p, "glTF", 4) || b.u32(4) != 2 || b.u32(8) != g.bytes.size() || b.u32(16) != 0x4E4F534Au)
        fail("the model is not a whole .glb file");
    g.json = b.u32(12);
    if (g.json > 8u << 20 || g.json > g.bytes.size() - 20)
        fail("the model's JSON is too large");
    g.doc = json::parse(reinterpret_cast<const char*>(g.bytes.data()) + 20, g.json);
    return g;
}
// Is this model on the game's own skeleton? Most of its main joints carry skin under the game's own names, and it has the
// chest or neck joint only this game's skeleton has (GTA V's has other names there).
inline bool on_game_skeleton(const json::Value& doc)
{
    const auto& nodes = doc["nodes"].items();
    for (const auto& skin : doc["skins"].items()) {
        std::set<std::string> have;
        for (const auto& j : skin["joints"].items())
            if (const long long i = j.index(); i >= 0 && size_t(i) < nodes.size())
                if (const std::string n = game_joint(nodes[size_t(i)]["name"].str()); !n.empty())
                    have.insert(n);
        size_t main = 0;
        for (const auto& m : main_joints())
            main += have.count(m.name);
        if (main >= 12 && (have.count("spine5") || have.count("neck1")))
            return true;
    }
    return false;
}
// Where the end of the top-level "nodes" list is in the JSON text; npos: there is none, or more than one.
inline size_t nodes_end(const char* s, size_t n)
{
    size_t depth = 0, end = std::string::npos, list = 0;
    bool text = false, key = false;  // key: the last string at depth 1 was "nodes" and only its colon followed
    size_t from = 0, seen = 0;
    for (size_t i = 0; i < n; ++i) {
        const char c = s[i];
        if (text) {
            if (c == '\\')
                ++i;
            else if (c == '"') {
                text = false;
                key = depth == 1 && i - from == 5 && !memcmp(s + from, "nodes", 5);
            }
            continue;
        }
        if (c == '"') {
            text = true, from = i + 1;
            key = false;
        } else if (c == '[' || c == '{') {
            ++depth;
            if (c == '[' && key && depth == 2)
                list = depth, ++seen;
            key = false;
        } else if (c == ']' || c == '}') {
            if (c == ']' && list && depth == list)
                end = i, list = 0;
            if (depth)
                --depth;
            key = false;
        } else if (c != ':' && c != ' ' && c != '\t' && c != '\r' && c != '\n')
            key = false;
    }
    return seen == 1 ? end : std::string::npos;
}
// The model as pack.py wants it: the file itself when every main joint is there (or when joints are turned or scaled and
// a missing one cannot be placed), else a copy in the job folder with the missing ones added as plain nodes. The copy is
// the same every time, so the same model is still recognised as already imported.
inline fs::path with_joints(const fs::path& src, const fs::path& jobdir)
{
    Glb g = read_glb(src);
    const auto& nodes = g.doc["nodes"].items();
    std::vector<int> parent(nodes.size(), -1);
    for (size_t i = 0; i < nodes.size(); ++i)
        for (const auto& c : nodes[i]["children"].items())
            if (const long long k = c.index(); k >= 0 && size_t(k) < nodes.size())
                parent[size_t(k)] = int(i);
    bool plain = true;
    std::map<std::string, V3> at;
    for (size_t i = 0; i < nodes.size(); ++i) {
        const std::string name = game_joint(nodes[i]["name"].str());
        if (name.empty() || std::none_of(main_joints().begin(), main_joints().end(), [&](const Joint& j) { return name == j.name; }))
            continue;
        if (at.count(name))
            continue;  // the first joint of a name counts, as everywhere else
        V3 w{0, 0, 0};
        size_t steps = 0;
        for (int k = int(i); k >= 0; k = parent[size_t(k)]) {
            if (++steps > nodes.size())
                fail("the model's nodes go in a circle");
            const json::Value& n = nodes[size_t(k)];
            const auto& r = n["rotation"].items();
            const auto& s = n["scale"].items();
            plain = plain && !n.has("matrix") && (r.empty() || (r.size() == 4 && std::fabs(std::fabs(r[3].num()) - 1) < 1e-5)) &&
                    std::all_of(s.begin(), s.end(), [](const json::Value& v) { return std::fabs(v.num() - 1) < 1e-5; });
            const auto& t = n["translation"].items();
            for (size_t a = 0; a < 3 && t.size() == 3; ++a)
                w[a] += float(t[a].num());
        }
        at.emplace(name, w);
    }
    if (!at.count("pelvis")) {
        // (the joint the others hang on: from the spine, or between the legs)
        if (at.count("spine0"))
            at["pelvis"] = sub(at["spine0"], {0, .01f, -.01f});
        else if (at.count("l_thigh") && at.count("r_thigh"))
            at["pelvis"] = add(mid(at["l_thigh"], at["r_thigh"]), {0, .08f, -.01f});
        else
            return src;
    }
    std::string more;
    for (const Joint& j : main_joints()) {
        const bool there = std::any_of(nodes.begin(), nodes.end(), [&](const json::Value& n) { return game_joint(n["name"].str()) == j.name; });
        if (there)
            continue;
        if (!at.count(j.name))
            at[j.name] = add(at[j.from], j.off);
        const V3& p = at[j.name];
        std::string name = j.name;  // (the reader does not mind the case)
        char b[160];
        snprintf(b, sizeof b, ",{\"name\":\"SKEL_%s\",\"translation\":[%.4f,%.4f,%.4f]}", name.c_str(), p[0], p[1], p[2]);
        more += b;
    }
    if (more.empty() || !plain)
        return src;
    const char* text = reinterpret_cast<const char*>(g.bytes.data()) + 20;
    const size_t end = nodes_end(text, g.json);
    // (a key written twice: which one counts differs from reader to reader)
    if (end == std::string::npos || nodes.empty() || std::count(g.doc.keys.begin(), g.doc.keys.end(), "nodes") != 1)
        return src;
    std::string made(text, end);
    made += more;
    made.append(text + end, g.json - end);
    while (made.size() % 4)
        made += ' ';
    std::vector<uint8_t> out(g.bytes.begin(), g.bytes.begin() + 20);
    out.insert(out.end(), made.begin(), made.end());
    out.insert(out.end(), g.bytes.begin() + 20 + ptrdiff_t(g.json), g.bytes.end());
    put(out, 8, uint32_t(out.size()));
    put(out, 12, uint32_t(made.size()));
    const fs::path to = jobdir / "finished.glb";
    write_file_atomic(to, out);
    return to;
}

}  // namespace mgs::studio

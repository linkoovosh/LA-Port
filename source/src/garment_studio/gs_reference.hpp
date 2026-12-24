// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: the decoded game files a kit is built from. Modmee ships no game data and cannot read the
// game's archives itself, so these come from the player's own copy:
//  - Modmee's reference cache (plugins/modmee_garments/reference, made by F5 from one of the sources below),
//  - an existing AutoFit setup (plugins/modmee_conv/fitsrc, read only),
//  - a folder the player points F5 at (e.g. the character importer's rig folder),
//  - or read in F5 with the player's own vicerpf (helper_main.cpp).
// The carrier and Lucia's body pieces are checked against the SHA-256 values the character importer pins
// (tools/characters/gta6imp/autofit.py). Jason's body pieces have no pinned value: they are used only with their
// stored size and when they decode as skinned body meshes.
#pragma once
#include "gs_fitfile.hpp"

namespace mgs::ref {

struct Known {
    const char* name;
    const char* archive;  // inside the game data, for vicerpf
    size_t virt;          // 0: not pinned
    const char* sha256;   // lower case; empty: not pinned
};
inline const std::vector<Known>& known()
{
    static const std::vector<Known> k = {
        {"giletlifevest_mr1_000_regular_c_full_ws20", "packs.rpf/packs/base/models/metapeds_g.rpf", 4256, "b13a75e3c0dab421182d6ff563396c638a6d4814ffa5147df5f1e0e3f5029050"},
        {"giletlifevest_mr1_000_regular_c_full_ws20+hi", "packs.rpf/packs/base/models/metapeds_g.rpf", 3056, "6eeb5e81a2a63fa52e8e672b85a22479a5c4966760e8e0a44cdeeaec200ac1c9"},
        {"giletlifevest_mr1_000_regular_c_full_ws20+lo", "packs.rpf/packs/base/models/metapeds_g.rpf", 2992, "6de9fa3e86ceebdf11a9611b76bc1f2638fb2f657096379043418bebb1852794"},
        {"hand_fr1_000_nude_cull+hi", "packs.rpf/packs/base/models/metapeds_hand.rpf", 4192, "9d662777b702116bc210de75c93999f591dcd4ebaf1fc1574a0fd965b48a49d6"},
        {"feet_fr1_000_nude_cull+hi", "packs.rpf/packs/base/models/metapeds_f.rpf", 3664, "a162728836a34cdabc1cc82e371125087028597037d974089068d4fb1b3e7098"},
        {"player_story000_00_head_fr1_lat_000_m+hi", "packs.rpf/packs/base/models/metapeds_player.rpf", 2432, "f73440d0c7a2900ff606c97b40cda2d940adf43975a384f54e92ff833e5ca3c7"},
        {"hand_mr1_000_nude_cull+hi", "packs.rpf/packs/base/models/metapeds_hand.rpf", 0, ""},
        {"feet_mr1_000_nude_cull+hi", "packs.rpf/packs/base/models/metapeds_f.rpf", 0, ""},
        {"player_story000_01_head_mr1_cau_000_m+hi", "packs.rpf/packs/base/models/metapeds_player.rpf", 0, ""},
    };
    return k;
}
#ifdef MGS_TEST_PINS
// Offline tests only (never in a release build): synthetic stand-ins pinned by the test's own values.
inline std::map<std::string, std::pair<size_t, std::string>>& test_pins()
{
    static std::map<std::string, std::pair<size_t, std::string>> p;
    return p;
}
// "<name> <virtual> <sha256>" lines from the file named by the MGS_TEST_PINS environment variable
inline void load_test_pins()
{
    const char* pins = getenv("MGS_TEST_PINS");
    if (!pins || !*pins)
        return;
    try {
        for (const auto& l : split(read_text(from_u8(pins), 1 << 16), '\n')) {
            const auto w = words(l);
            if (w.size() == 3)
                test_pins()[w[0]] = {size_t(strtoull(w[1].c_str(), nullptr, 10)), w[2]};
        }
    } catch (const Error&) {
    }
}
#endif
inline const Known* known_of(const std::string& name)
{
    for (const auto& k : known())
        if (name == k.name)
            return &k;
    return nullptr;
}
inline bool pinned(const std::string& name, size_t& virt, std::string& sha)
{
#ifdef MGS_TEST_PINS
    if (auto it = test_pins().find(name); it != test_pins().end()) {
        virt = it->second.first, sha = it->second.second;
        return true;
    }
#endif
    const Known* k = known_of(name);
    if (!k || !k->virt)
        return false;
    virt = k->virt, sha = k->sha256;
    return true;
}
inline const char* CARRIER = "giletlifevest_mr1_000_regular_c_full_ws20";
inline const char* const LODS[3] = {"+hi", "", "+lo"};
inline std::array<std::string, 3> body_names(int sex)
{
    if (sex == 2)
        return {"hand_fr1_000_nude_cull+hi", "feet_fr1_000_nude_cull+hi", "player_story000_00_head_fr1_lat_000_m+hi"};
    return {"hand_mr1_000_nude_cull+hi", "feet_mr1_000_nude_cull+hi", "player_story000_01_head_mr1_cau_000_m+hi"};
}

// one usable file: its bytes, its virtual size, where it came from
struct File {
    std::vector<uint8_t> data;
    size_t virt = 0;
    std::string sha256, where;
};

// sizes recorded beside the files: our reference.txt ("<name> <virtual> <sha256>") or AutoFit's toc.jsonl
inline std::map<std::string, std::pair<size_t, std::string>> listing(const fs::path& dir)
{
    std::map<std::string, std::pair<size_t, std::string>> out;
    std::error_code ec;
    const auto ours = dir / "reference.txt";
    if (fs::is_regular_file(ours, ec)) {
        const std::string t = read_text(ours, 1 << 16);
        const auto lines = split(t, '\n');
        if (!lines.empty() && trim(lines[0]) == "Modmee garment reference 1")
            for (size_t i = 1; i < lines.size(); ++i) {
                const auto w = words(lines[i]);
                if (w.size() == 3 && known_of(w[0]) && w[2].size() == 64)
                    out[w[0]] = {size_t(strtoull(w[1].c_str(), nullptr, 10)), w[2]};
            }
    }
    const auto toc = dir / "toc.jsonl";
    if (fs::is_regular_file(toc, ec)) {
        const std::string t = read_text(toc, 8 << 20);
        for (const auto& line : split(t, '\n')) {
            const std::string l = trim(line);
            if (l.empty() || l[0] != '{')
                continue;
            try {
                const auto j = json::parse(l);
                const std::string n = j["name"].str();
                const long long v = j["virtual"].index();
                if (known_of(n) && v > 0 && !out.count(n))
                    out[n] = {size_t(v), std::string()};
            } catch (const Error&) {
            }
        }
    }
    return out;
}

// a structural check for files that carry no pinned value: a drawable with skinned meshes
inline bool plausible(const File& f, const std::string& name)
{
    try {
        zdd::Drawable d(f.data, f.virt, name);
        const auto G = d.geometry(0);
        return G.nv > 100 && G.stream(6) && G.stream(8) && !d.palettes().empty();
    } catch (const Error&) {
        return false;
    }
}

// The first good copy of `name` in the folders, in order. Pinned names must match their pin.
inline std::optional<File> find(const std::string& name, const std::vector<fs::path>& dirs, std::vector<std::string>& notes)
{
    size_t pin_virt = 0;
    std::string pin_sha;
    const bool is_pinned = pinned(name, pin_virt, pin_sha);
    for (const auto& dir : dirs) {
        std::error_code ec;
        const fs::path p = dir / (name + ".zdd");
        if (dir.empty() || !fs::is_regular_file(p, ec))
            continue;
        try {
            File f;
            f.data = read_file(p, 8 << 20, "reference file");
            f.sha256 = sha256_hex(f.data);
            f.where = u8(dir);
            const auto list = listing(dir);
            if (is_pinned) {
                if (f.sha256 != pin_sha) {
                    notes.push_back(name + ": a different game version or a changed file (" + u8(p.filename()) + ")");
                    continue;
                }
                f.virt = pin_virt;
            } else {
                auto it = list.find(name);
                if (it == list.end() || !it->second.first) {
                    notes.push_back(name + ": its size is not recorded beside it");
                    continue;
                }
                f.virt = it->second.first;
                if (!it->second.second.empty() && it->second.second != f.sha256) {
                    notes.push_back(name + ": changed since it was recorded");
                    continue;
                }
                if (!plausible(f, name)) {
                    notes.push_back(name + ": not a skinned body mesh");
                    continue;
                }
            }
            return f;
        } catch (const Error& e) {
            notes.push_back(name + ": " + e.what());
        }
    }
    return std::nullopt;
}

inline std::vector<fs::path> folders(const fs::path& plugins, const fs::path& extra)
{
    std::vector<fs::path> d;
    d.push_back(plugins / "modmee_garments" / "reference");
    if (!extra.empty()) {
        // an AutoFit folder keeps Lucia's body in bodysrc-fr1 inside or beside it (gta6imp/autofit.py)
        d.push_back(extra);
        d.push_back(extra / "bodysrc-fr1");
        if (extra.has_parent_path() && extra.parent_path() != extra)
            d.push_back(extra.parent_path() / "bodysrc-fr1");
    }
    d.push_back(plugins / "modmee_conv" / "fitsrc");
    d.push_back(plugins / "modmee_conv" / "fitsrc" / "bodysrc-fr1");
    return d;
}

// ---------------------------------------------------------------- an existing AutoFit converter's data (read only)
// The value of `key=` in an ini text (the last such line wins, as Modmee's own reader does); quotes taken off.
// Comments (# ;) and [sections] are skipped. Empty: not there.
inline std::string ini_value(const std::string& text, const std::string& key)
{
    std::string out;
    for (const auto& raw : split(text, '\n')) {
        const std::string l = trim(raw);
        if (l.empty() || l[0] == '#' || l[0] == ';' || l[0] == '[')
            continue;
        const auto eq = l.find('=');
        if (eq == std::string::npos || trim(l.substr(0, eq)) != key)
            continue;
        std::string v = trim(l.substr(eq + 1));
        if (v.size() >= 2 && (v.front() == '"' || v.front() == '\'') && v.back() == v.front())
            v = v.substr(1, v.size() - 2);
        out = v;
    }
    return out;
}
// Folders beside a converter (modmee.ini import_conv: its conv.exe, or its folder) that may hold AutoFit's decoded
// game files: <dir>\fitsrc and <dir>\..\fitsrc. Only folders that exist and are not links. Nothing is written there.
inline std::vector<fs::path> converter_hints(const fs::path& conv, const fs::path& base = {})
{
    std::vector<fs::path> out;
    if (conv.empty() || conv.native().size() > 1024)
        return out;
    std::error_code ec;
    fs::path p = conv.is_relative() && !base.empty() ? base / conv : conv;
    p = p.lexically_normal();
    const fs::path dir = fs::is_directory(p, ec) ? p : p.parent_path();
    std::vector<fs::path> want{dir / "fitsrc"};
    if (dir.has_parent_path() && dir.parent_path() != dir)
        want.push_back(dir.parent_path() / "fitsrc");
    for (const auto& w : want)
        if (fs::is_directory(w, ec) && !is_link(w) && std::find(out.begin(), out.end(), w) == out.end())
            out.push_back(w);
    return out;
}
// the three carrier files are there (by name only: they are checked by their SHA-256 when read)
inline bool has_carrier_files(const fs::path& dir)
{
    std::error_code ec;
    for (const char* lod : LODS)
        if (!fs::is_regular_file(dir / (std::string(CARRIER) + lod + ".zdd"), ec))
            return false;
    return true;
}

struct Set {
    std::optional<File> carrier[3];
    std::optional<File> body[3];
    std::vector<std::string> notes;
    bool has_carrier() const { return carrier[0] && carrier[1] && carrier[2]; }
    bool has_body() const { return body[0] && body[1] && body[2]; }
};
inline Set load(const fs::path& plugins, const fs::path& extra, int sex)
{
    Set s;
    const auto dirs = folders(plugins, extra);
    for (int i = 0; i < 3; ++i)
        s.carrier[i] = find(std::string(CARRIER) + LODS[i], dirs, s.notes);
    const auto names = body_names(sex);
    for (int i = 0; i < 3; ++i)
        s.body[i] = find(names[size_t(i)], dirs, s.notes);
    return s;
}

// Why the carrier is missing, naming the file: none of the three is there, or one is there but is not the game's own
// (game 1.0.2.1, checked by its SHA-256).
inline std::string carrier_problem(const std::vector<fs::path>& from)
{
    std::error_code ec;
    for (const char* lod : LODS) {
        const std::string file = std::string(CARRIER) + lod + ".zdd";
        size_t pin_virt = 0;
        std::string pin_sha;
        const bool is_pinned = pinned(std::string(CARRIER) + lod, pin_virt, pin_sha);
        for (const auto& dir : from) {
            const fs::path p = dir / file;
            if (dir.empty() || !fs::is_regular_file(p, ec))
                continue;
            try {
                if (is_pinned && sha256_hex(read_file(p, 8 << 20, "reference file")) != pin_sha)
                    return "found " + file + ", but it is not from game 1.0.2.1 (a different game version or a changed file)";
            } catch (const Error& e) {
                return "found " + file + ", but it could not be read: " + e.what();
            }
        }
    }
    for (const char* lod : LODS) {
        const std::string file = std::string(CARRIER) + lod + ".zdd";
        bool there = false;
        for (const auto& dir : from)
            there = there || (!dir.empty() && fs::is_regular_file(dir / file, ec));
        if (!there)
            return "the garment carrier file " + file + " was not found";
    }
    return "the garment carrier files were found but could not be used";
}

// Copy every usable reference from the folders into Modmee's cache (a new folder, then renamed into place).
inline std::vector<std::string> copy_to_cache(const fs::path& plugins, const std::vector<fs::path>& from, const Job& job)
{
    const fs::path root = plugins / "modmee_garments";
    const fs::path cache = root / "reference";
    std::error_code ec;
    fs::create_directories(root, ec);
    if (is_link(root))
        fail("the Modmee garment folder is a link: refused");
    std::vector<std::string> notes, got;
    std::string listing_text = "Modmee garment reference 1\n";
    const fs::path stage = root / ("reference.new" + unique_tag());
    fs::create_directory(stage, ec);
    if (ec)
        fail("the reference folder could not be made");
    try {
        int n = 0;
        for (const auto& k : known()) {
            job.step(10 + 80 * n++ / int(known().size()), std::string("checking ") + k.name);
            auto f = find(k.name, from, notes);
            if (!f)
                continue;
            write_file_atomic(stage / (std::string(k.name) + ".zdd"), f->data);
            listing_text += std::string(k.name) + " " + std::to_string(f->virt) + " " + f->sha256 + "\n";
            got.push_back(k.name);
        }
        if (std::find(got.begin(), got.end(), std::string(CARRIER) + "+hi") == got.end() ||
            std::find(got.begin(), got.end(), std::string(CARRIER)) == got.end() || std::find(got.begin(), got.end(), std::string(CARRIER) + "+lo") == got.end())
            fail(carrier_problem(from));
        write_text_atomic(stage / "reference.txt", listing_text);
        // the old cache goes aside, the new one takes its place, the old one is deleted after
        const fs::path old = root / ("reference.old" + unique_tag());
        const bool had = fs::exists(cache, ec);
        if (had) {
            if (is_link(cache))
                fail("the reference cache is a link: refused");
            fs::rename(cache, old, ec);
            if (ec)
                fail("the old reference cache is in use");
        }
        fs::rename(stage, cache, ec);
        if (ec) {
            if (had)
                fs::rename(old, cache, ec);
            fail("the reference cache could not be replaced");
        }
        if (had && inside(root, old))
            fs::remove_all(old, ec);
    } catch (...) {
        if (inside(root, stage))
            fs::remove_all(stage, ec);
        throw;
    }
    notes.insert(notes.begin(), std::to_string(got.size()) + " reference files ready");
    return notes;
}

}  // namespace mgs::ref

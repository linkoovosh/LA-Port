// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: saved imports, one folder per garment and lead under plugins/modmee_garments/library.
// An entry is written in a new folder and renamed into place; a replaced or deleted entry goes to the trash folder
// first, so it can be put back (rollback) and nothing is lost by a failed save. The picked source file is never
// copied or changed.
#pragma once
#include "gs_kit.hpp"
#include <ctime>

namespace mgs::lib {

constexpr const char* ENTRY_TITLE = "Modmee garment entry 1";
inline const char* lead_key(int sex) { return sex == 2 ? "lucia" : "jason"; }
inline fs::path root(const fs::path& plugins) { return plugins / "modmee_garments"; }
inline fs::path lead_dir(const fs::path& plugins, int sex) { return root(plugins) / "library" / lead_key(sex); }
inline fs::path trash_dir(const fs::path& plugins) { return root(plugins) / "trash"; }
inline fs::path jobs_dir(const fs::path& plugins) { return root(plugins) / "jobs"; }

struct Entry {
    std::string id, label, kit_name, kit_manifest_sha256;
    int sex = 2;
    Kind kind = Kind::Top;
    std::string credit;
    std::string source_name, source_sha256, plan_sha256, fit_sha256;
    uint64_t created = 0;
    int regions = 1;
    bool real_body = false;
    // filled when listed
    fs::path dir;
    bool ok = false;
    std::string problem;
    bool has_kit() const { return !kit_name.empty(); }
    // the second kit, which shows the garment's own picture (the first one is worn where the game does not take it)
    std::string picture_kit, picture_manifest_sha256;
    bool has_picture() const { return !picture_kit.empty(); }
};
inline std::string entry_text(const Entry& e)
{
    std::string s = std::string(ENTRY_TITLE) + "\n";
    s += "id " + e.id + "\nlabel " + label_text(e.label) + "\nlead " + lead_key(e.sex) + "\nkind " + kind_key(e.kind) + "\n";
    s += "source_name " + label_text(e.source_name, 120) + "\nsource_sha256 " + e.source_sha256 + "\nplan_sha256 " + e.plan_sha256 + "\nfit_sha256 " + e.fit_sha256 + "\n";
    if (!e.credit.empty()) s += "credit " + e.credit + "\n";
    s += "regions " + std::to_string(e.regions) + "\nbody " + (e.real_body ? "reference" : "mannequin") + "\n";
    if (e.has_kit())
        s += "kit " + e.kit_name + " " + e.kit_manifest_sha256 + "\n";
    if (e.has_picture())
        s += "picture_kit " + e.picture_kit + " " + e.picture_manifest_sha256 + "\n";  // (0.42.0 and older do not read this line)
    s += "created " + std::to_string(e.created) + "\nend\n";
    return s;
}
inline bool valid_id(const std::string& id)
{
    return id.size() >= 3 && id.size() <= 48 && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos && id[0] != '-';
}
inline bool hex64s(const std::string& s) { return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos; }
inline Entry parse_entry(const std::string& text)
{
    Entry e;
    const auto lines = split(text, '\n');
    if (lines.empty() || trim(lines[0]) != ENTRY_TITLE)
        fail("not a saved garment");
    bool end = false;
    for (size_t i = 1; i < lines.size(); ++i) {
        const std::string l = trim(lines[i]);
        if (l.empty())
            continue;
        const auto sp = l.find(' ');
        const std::string k = l.substr(0, sp), v = sp == std::string::npos ? "" : l.substr(sp + 1);
        if (k == "end") {
            end = true;
            break;
        }
        if (k == "id")
            e.id = v;
        else if (k == "label")
            e.label = label_text(v);
        else if (k == "lead")
            e.sex = v == "lucia" ? 2 : v == "jason" ? 1 : 0;
        else if (k == "kind") {
            if (!kind_from_key(v, e.kind))
                fail("a saved garment has an unknown kind");
        } else if (k == "source_name")
            e.source_name = v;
        else if (k == "credit" && v.size()<=2400) e.credit=v;
        else if (k == "source_sha256")
            e.source_sha256 = v;
        else if (k == "plan_sha256")
            e.plan_sha256 = v;
        else if (k == "fit_sha256")
            e.fit_sha256 = v;
        else if (k == "regions")
            e.regions = std::clamp(atoi(v.c_str()), 1, 8);
        else if (k == "body")
            e.real_body = v == "reference";
        else if (k == "kit" || k == "picture_kit") {
            const auto w = words(v);
            if (w.size() != 2 || w[0].size() < 3 || w[0].size() > 24 || !hex64s(w[1]) ||
                w[0].find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") != std::string::npos)
                fail("a saved garment has a bad kit line");
            (k == "kit" ? e.kit_name : e.picture_kit) = w[0], (k == "kit" ? e.kit_manifest_sha256 : e.picture_manifest_sha256) = w[1];
        } else if (k == "created")
            e.created = strtoull(v.c_str(), nullptr, 10);
    }
    if (!end || !valid_id(e.id) || !e.sex || !hex64s(e.fit_sha256) || !hex64s(e.plan_sha256))
        fail("a saved garment is incomplete");
    return e;
}

// check one entry folder: its files are there and unchanged
inline Entry check(const fs::path& dir)
{
    Entry e;
    e.dir = dir;
    try {
        if (is_link(dir))
            fail("is a link");
        Entry r = parse_entry(read_text(dir / "entry.txt", 1 << 16));
        r.dir = dir;
        if (u8(dir.filename()) != r.id)
            fail("its folder was renamed");
        const auto fit = read_file(dir / "fit.mgf", 64 << 20, "fitted garment");
        if (sha256_hex(fit) != r.fit_sha256)
            fail("its fitted garment changed");
        (void)mgf_read(fit);
        const auto planText=read_text(dir / "plan.txt", 1 << 16);
        if (!r.credit.empty() || planText.find("\ncredit ")!=std::string::npos) {
            if(sha256_hex(planText)!=r.plan_sha256 || parse_plan(planText).credit!=r.credit ||
               read_text(dir/"CREDIT.txt",4096)!=r.credit+"\nAdapted in Modmee (mesh selection, fitting and colours).\n")
                fail("the model credits changed");
        }
        if (r.has_kit()) {
            const auto man = read_text(dir / ("additem-" + r.kit_name) / "manifest.txt", 1 << 20);
            if (sha256_hex(man) != r.kit_manifest_sha256)
                fail("its kit changed");
        }
        if (r.has_picture()) {  // (not worth the garment: it is worn without)
            const fs::path m = dir / ("additem-" + r.picture_kit) / "manifest.txt";
            std::error_code ec;
            if (!r.has_kit() || !fs::is_regular_file(m, ec) || sha256_hex(read_text(m, 1 << 20)) != r.picture_manifest_sha256)
                r.picture_kit.clear(), r.picture_manifest_sha256.clear();
        }
        r.ok = true;
        return r;
    } catch (const Error& x) {
        e.id = u8(dir.filename());
        e.label = e.id;
        e.problem = x.what();
        return e;
    }
}
inline std::vector<Entry> list(const fs::path& plugins, int sex)
{
    std::vector<Entry> out;
    const fs::path d = lead_dir(plugins, sex);
    std::error_code ec;
    if (!fs::is_directory(d, ec) || is_link(d))
        return out;
    for (auto it = fs::directory_iterator(d, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const std::string n = u8(it->path().filename());
        if (!it->is_directory(ec) || !valid_id(n) || out.size() >= 256)
            continue;
        Entry e = check(it->path());
        e.sex = sex;
        out.push_back(std::move(e));
    }
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return a.created != b.created ? a.created > b.created : a.id < b.id; });
    return out;
}

inline std::string stamp() { return unique_tag(); }
// a folder into the trash (for rollback); the trash keeps what was there
inline fs::path to_trash(const fs::path& plugins, const fs::path& dir, const std::string& tag)
{
    std::error_code ec;
    fs::create_directories(trash_dir(plugins), ec);
    if (!inside(root(plugins), dir) || is_link(dir))
        fail("refused to move a folder outside Modmee's garments");
    const fs::path to = trash_dir(plugins) / (stamp() + "-" + tag);
    fs::rename(dir, to, ec);
    if (ec)
        fail("the saved garment is in use and could not be moved");
    return to;
}

// Make an entry from finished files: plan.txt, fit.mgf, fit.txt (and a kit folder, optional) in `from`.
// replace (0.41.2): the id of the garment this one was edited from (Edit the fit): it goes to the trash once this one is in
// place. Its id is the name and the fit's shape, so a changed fit got a new id and the old entry stayed beside it.
// shown (0.42.1): the second kit, with the garment's own picture; the picture itself lies beside the fit in `from`.
inline Entry save(const fs::path& plugins, const Plan& plan, const fs::path& from, const std::optional<kit::Result>& kit,
                  const std::string& replace = {}, const std::optional<kit::Result>& shown = std::nullopt)
{
    const auto fit = read_file(from / "fit.mgf", 64 << 20, "fitted garment");
    const Fitted f = mgf_read(fit);
    Entry e;
    e.sex = plan.sex;
    e.kind = plan.kind;
    e.label = plan.label.empty() ? std::string("Garment") : plan.label;
    e.credit = plan.credit;
    e.source_name = u8(plan.source.filename());
    e.source_sha256 = plan.source_sha256;
    e.plan_sha256 = sha256_hex(plan.text());
    e.fit_sha256 = sha256_hex(fit);
    e.regions = int(f.colours.size());
    e.real_body = f.real_body;
    e.created = uint64_t(std::time(nullptr));
    e.id = slug(e.label, 24) + "-" + plan.shape_key().substr(0, 8);
    if (kit)
        e.kit_name = kit->name, e.kit_manifest_sha256 = kit->manifest_sha256;
    if (kit && shown)
        e.picture_kit = shown->name, e.picture_manifest_sha256 = shown->manifest_sha256;
    const fs::path dir = lead_dir(plugins, plan.sex);
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (is_link(root(plugins)) || is_link(dir))
        fail("the Modmee garment folder is a link: refused");
    const fs::path stage = dir / ("new-" + stamp());
    fs::create_directory(stage, ec);
    if (ec)
        fail("the saved garment's folder could not be made");
    fs::path old;
    try {
        write_file_atomic(stage / "fit.mgf", fit);
        write_text_atomic(stage / "plan.txt", plan.text());
        if (!e.credit.empty()) write_text_atomic(stage / "CREDIT.txt",e.credit+"\nAdapted in Modmee (mesh selection, fitting and colours).\n");
        if (fs::exists(from / "fit.txt", ec))
            write_text_atomic(stage / "fit.txt", read_text(from / "fit.txt", 1 << 20));
        if (fs::exists(from / "preview.png", ec))
            write_file_atomic(stage / "preview.png", read_file(from / "preview.png", 8 << 20));
        if (kit) {
            // the kit folder moves in whole (same volume)
            fs::rename(kit->dir, stage / kit->dir.filename(), ec);
            if (ec)
                fail("the kit could not be moved into the saved garment");
        }
        if (kit && shown) {
            fs::rename(shown->dir, stage / shown->dir.filename(), ec);
            if (ec)
                fail("the kit with its picture could not be moved into the saved garment");
        }
        // (without the player's colours: for the next change of them)
        if (fs::is_regular_file(from / picnote::PICTURE_NAME, ec))
            write_file_atomic(stage / picnote::PICTURE_NAME, read_file(from / picnote::PICTURE_NAME, picnote::MOST, "picture file"));
        write_text_atomic(stage / "entry.txt", entry_text(e));
        const fs::path final_dir = dir / e.id;
        if (fs::exists(final_dir, ec))
            old = to_trash(plugins, final_dir, std::string(lead_key(plan.sex)) + "-" + e.id);
        fs::rename(stage, final_dir, ec);
        if (ec) {
            if (!old.empty())
                fs::rename(old, final_dir, ec);
            fail("the saved garment could not be put in place");
        }
        e.dir = final_dir;
        e.ok = true;
        if (!replace.empty() && replace != e.id && valid_id(replace)) {
            const fs::path was = dir / replace;
            if (fs::is_directory(was, ec) && !is_link(was)) {
                try {
                    to_trash(plugins, was, std::string(lead_key(plan.sex)) + "-" + replace);
                } catch (const Error&) {
                    // (in use: it stays listed; the new one is saved)
                }
            }
        }
    } catch (...) {
        if (inside(root(plugins), stage))
            fs::remove_all(stage, ec);
        throw;
    }
    return e;
}

inline fs::path remove(const fs::path& plugins, int sex, const std::string& id)
{
    if (!valid_id(id))
        fail("not a saved garment");
    const fs::path d = lead_dir(plugins, sex) / id;
    std::error_code ec;
    if (!fs::is_directory(d, ec))
        fail("that saved garment is not there");
    return to_trash(plugins, d, std::string(lead_key(sex)) + "-" + id);
}
// put the newest trashed entry of this lead back, unless its name is taken again
inline std::string restore_last(const fs::path& plugins, int sex)
{
    std::error_code ec;
    const fs::path t = trash_dir(plugins);
    if (!fs::is_directory(t, ec))
        fail("nothing to put back");
    fs::path best;
    std::string best_name, id;
    // a trashed entry is "<seconds>-<tag>-<lead>-<id>" (to_trash): the lead is the third field exactly, so an id that
    // itself holds "-jason-" never puts Lucia's garment into Jason's library
    const std::string want = std::string(lead_key(sex)) + "-";
    for (auto it = fs::directory_iterator(t, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const std::string n = u8(it->path().filename());
        const auto d1 = n.find('-');
        const auto d2 = d1 == std::string::npos ? std::string::npos : n.find('-', d1 + 1);
        if (d2 == std::string::npos || n.compare(d2 + 1, want.size(), want) != 0 || !it->is_directory(ec))
            continue;
        const std::string candidate = n.substr(d2 + 1 + want.size());
        if (!valid_id(candidate))
            continue;
        if (best_name.empty() || n > best_name)
            best_name = n, best = it->path(), id = candidate;
    }
    if (best.empty())
        fail("nothing to put back");
    const fs::path to = lead_dir(plugins, sex) / id;
    if (fs::exists(to, ec))
        fail("a saved garment of that name exists again");
    fs::create_directories(to.parent_path(), ec);
    fs::rename(best, to, ec);
    if (ec)
        fail("the saved garment could not be put back");
    return id;
}

}  // namespace mgs::lib

// FurrVI Studio's saved looks on F5's Clothes page: a second source of the GTAFits screen (gtafits_ui.inc includes this file
// inside namespace gf). The launcher writes the looks for FurrVI's own F4 menu; Modmee reads the same file (furrvi_looks.hpp)
// and wears a look with the pieces its wardrobe has, as ordinary picks: one Undo step, kept like any other pick. A piece that
// cannot go on is named with the reason.
//
// The page's other parts: the Workshop's projects and VicePeds characters (garment_studio/gs_furrvi.hpp), of which the chosen one
// goes to Modmee's importer, and Modmee's own garments and characters, saved as files the Studio opens (furrvi_workshop.inc).
//
// Without the launcher nothing of this shows: the Clothes page asks every five seconds whether its files are there
// (furrvi_files.hpp, which also has the switches of modmee.ini), and only then has its one row more. The files themselves
// are read when the page opens and on Refresh.
namespace studio {
constexpr size_t kPage = 20;
constexpr int kProject = 100000, kOwn = 200000;  // Select's numbers from here on are projects, Modmee's own things; before: looks
struct Row {
    uint32_t item = 0;      // as the Studio wrote it
    Item put{};             // what goes into the set (0: it cannot go on)
    int kind = -1;          // the wardrobe's kind
    std::string name, why;  // why: the reason it cannot go on, or a remark
    bool chosen = false, own = false, unknown = false;  // unknown: the game's list, as last read, does not have it
};
struct Found {
    std::filesystem::path at;
    bool read = false;  // each is read when its row comes up
    mgs::studio::Project is;
};
struct Own {
    std::string name, about, what, id;  // what, id: for studioExport()
};
struct State {
    furrvi::File file;
    bool work = false, out = false;  // the page shows the projects; what Modmee can save as a file
    int workPage = 0;
    std::vector<Own> own;
    std::vector<std::string> places;  // the player's folders a file can go to
    size_t place = 0;
    std::vector<Found> found;
    std::vector<std::string> garments;  // the Workshop garments the F4 menu knows as installed
    bool opened = false, looked = false;  // the page is open; there was a looks file
    bool all = false, asked = false, extras = false, complete = false, matched = false, listed = false;  // listed: there is such a list
    int page = 0, saved = 1, look = -1, lead = 0, body = 0, missing = 0, listOf = 0;  // listOf: whose looks the list shows
    std::vector<std::string> parts;  // of the look, without a place in the wardrobe: the body itself, for one
    std::string query, error;
    std::vector<size_t> hits;
    std::vector<Row> rows;
} st;
const char* lead_name(int l) { return l == 1 ? "Jason" : l == 2 ? "Lucia" : "this character"; }
int lead_of(const furrvi::Look& l) { return l.who == furrvi::kJason ? 1 : l.who == furrvi::kLucia ? 2 : 0; }
std::string whose(const furrvi::Look& l)
{
    if (!l.body.empty()) return "Custom Body";
    if (const int n = lead_of(l)) return lead_name(n);
    return l.whoName.empty() ? "Someone else" : l.whoName;
}
void filter()
{
    st.query = g_cc.search;
    st.hits.clear();
    st.page = 0;
    st.listOf = lead();
    const auto low = [](std::string s) {
        for (char& c : s)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        return s;
    };
    const auto q = low(st.query);
    for (size_t i = 0; i < st.file.looks.size(); ++i) {
        const auto& l = st.file.looks[i];
        if (!st.all && st.listOf && (lead_of(l) != st.listOf || !l.body.empty())) continue;
        if (!q.empty() && low(l.name).find(q) == std::string::npos) continue;
        st.hits.push_back(i);
    }
    ++revision;
}
// What Modmee can save as a file: the edited character's garments first.
void owned()
{
    st.own.clear();
    st.places = studioPlaces();
    st.place = size_t(std::find(st.places.begin(), st.places.end(), "Documents") - st.places.begin()) % std::max<size_t>(1, st.places.size());
    const int first = lead() == 1 ? 1 : 2;
    for (const int sex : {first, 3 - first})
        for (const auto& e : mgs::lib::list(g_dir, sex))
            if (e.ok) st.own.push_back({e.label, std::string(mgs::kind_label(e.kind)) + " for " + lead_name(sex), "--garment", std::string(mgs::lib::lead_key(sex)) + "/" + e.id});
    for (const auto& [n, name] : mgs::exporting::characters(g_dir)) st.own.push_back({name, "Character", "--character", std::to_string(n)});
}
void read()
{
    const bool all = st.all, again = ui.open && st.opened, work = st.work, out = st.out, looked = st.looked;
    st = {};
    st.all = all;
    st.opened = true;
    ui.detail.clear();
    const auto& from = furrvi::files(g_dir, true);
    for (const auto& p : mgs::studio::list(from.workshop, false)) st.found.push_back({p, false, {}});
    for (const auto& p : mgs::studio::list(from.characters, true)) st.found.push_back({p, false, {}});
    st.work = again ? work : !from.saved && !st.found.empty();
    st.out = again && out && from.studio;
    if (st.out) owned();
    st.looked = from.saved || (again && looked);
    if (!from.saved) {
        if (st.looked) st.error = "FurrVI Studio's looks file is not there any more.";
    } else {
        st.file = furrvi::parse(furrvi::whole(from.looks, furrvi::kMaxBytes));
        const auto installed = furrvi::whole(g_dir / "viper-trainer" / "studio_garments.txt", furrvi::kMaxBytes);
        st.listed = !installed.empty();
        st.garments = furrvi::garments(installed);
        switch (st.file.state) {
        case furrvi::Read::Ok: break;
        case furrvi::Read::Newer: st.error = "This looks file is from a newer FurrVI Studio. Modmee cannot read it yet."; break;
        case furrvi::Read::TooBig: st.error = "This looks file is too large to be FurrVI Studio's."; break;
        case furrvi::Read::NotLooks: st.error = "This file is not a list of FurrVI Studio looks."; break;
        }
        logf("studio looks: %zu read from %s, %d damaged and left out%s", st.file.looks.size(), from.own ? "the file in modmee.ini" : "the FurrVI launcher",
             st.file.skipped, st.error.empty() ? "" : (" - " + st.error).c_str());
    }
    filter();
}
Row find(const furrvi::Look& l, const furrvi::Piece& p)
{
    Row r;
    r.item = p.item;
    r.own = furrvi::not_chosen(l, p.item);
    r.name = furrvi::call(l, p.item);
    const bool named = l.called.count(p.item) != 0;
    if (std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), p.item)) {
        r.why = "a child's piece, Modmee never puts one on";
        return r;
    }
    const auto miss = [&](const char* why) {
        r.why = why;
        return r;
    };
    if (const auto* c = wd_piece_of_item(p.item)) {
        r.kind = c->cat;
        if (!named && c->name) r.name = fullName(*c);
        if (!wd_fits(*c, st.body)) return miss("made for the other body");
        if (!wd_usable(*c) || wd_places(c->h).empty()) return miss("the game does not have this piece loaded");
        r.put = c->h == p.item ? Item{p.item, p.variant ? p.variant : WD_BASE} : Item{c->h, WD_BASE};
    } else if (const auto* x = wd_extra(p.item)) {
        r.kind = x->kind;
        if (!named) r.name = x->label;
        if (!wd_fits_sex(x->sex, st.body)) return miss("made for the other body");
        if (!wd_extra_usable(p.item)) return miss("the game does not take this person's piece now");
        r.put = {p.item, p.variant ? p.variant : x->v};
    } else if (wd_slot(p.item)) {
        r.kind = wd_kind_of(p.item);
        if (r.kind < 0 || r.kind >= WD_N) {
            r.kind = -2;
            return r;
        }
        r.put = {p.item, p.variant ? p.variant : WD_BASE};
    } else {
        r.unknown = true;
        return miss(l.kits.count(p.item) ? "it is in the files of another person of the game, and those are not loaded" : "the game does not know it here. Is it installed?");
    }
    if (wd_hidden_fit(r.put.h)) r.why = "did not stay on last time";
    r.chosen = r.why.empty() && !r.own;
    return r;
}
void match()
{
    ++revision;
    const auto before = std::move(st.rows);
    st.rows.clear();
    st.lead = lead();
    st.body = wd_clothing_body();
    st.extras = g_wd_extra_done;
    st.missing = 0;
    st.parts.clear();
    st.matched = st.look >= 0 && indexed() && st.lead;
    if (!st.matched) return;
    const auto& l = st.file.looks[size_t(st.look)];
    const auto w = furrvi::wanted(l, WD_BASE);
    st.complete = w.complete;
    std::vector<Item> unknown;
    for (const auto& p : w.pieces) {
        auto r = find(l, p);
        if (r.kind == -2) {
            st.parts.push_back(r.name);
            continue;
        }
        if (!r.put.h) {
            ++st.missing;
            if (r.unknown) unknown.push_back({p.item, p.variant});
        } else if (std::any_of(st.rows.begin(), st.rows.end(), [&](const Row& o) { return o.put.h == r.put.h; }))
            continue;  // two parts of one garment
        for (const auto& o : before)
            if (o.item == r.item && o.put == r.put && r.put.h) r.chosen = o.chosen;
        st.rows.push_back(std::move(r));
    }
    // Two pieces of a kind that is worn one at a time: the later one stays selected. `wanted` puts what the player chose in
    // the Studio after what the character wore anyway.
    for (size_t i = st.rows.size(); i-- > 0;)
        if (st.rows[i].chosen && !wd_stack(st.rows[i].kind))
            for (size_t k = 0; k < i; ++k)
                if (st.rows[k].kind == st.rows[i].kind) st.rows[k].chosen = false;
    // A Workshop garment or another person's piece can have come in after the wardrobe was read: have it read once more.
    if (!st.asked && !unknown.empty()) {
        st.asked = true;
        wd_refresh_equipped(unknown);
    }
}
bool compatible()
{
    return st.look >= 0 && st.lead && st.lead == lead() && st.body == wd_clothing_body() && st.file.looks[size_t(st.look)].body.empty() &&
           lead_of(st.file.looks[size_t(st.look)]) == st.lead;
}
int count() { return int(std::count_if(st.rows.begin(), st.rows.end(), [](auto& r) { return r.chosen && r.put.h; })); }
std::string few(const std::vector<std::string>& v)
{
    std::string s;
    for (size_t i = 0; i < v.size() && i < 3; ++i) s += (i ? ", " : "") + v[i];
    return v.size() > 3 ? s + " and " + std::to_string(v.size() - 3) + " more" : s;
}
// The look has a piece for this place, selected or not
bool in_look(int kind)
{
    return std::any_of(st.rows.begin(), st.rows.end(), [&](const Row& r) { return r.put.h && r.kind == kind; });
}
bool free_to_dress()
{
    return compatible() && indexed() && count() && !g_pe.on && !g_wear_cross && !g_cc.cmp && g_cc.open && g_cc.page == P_WD - 3 && !su_tryon_on() &&
           !g_wd_bake_saved && sharing::guard();
}
void wear()
{
    if (!free_to_dress()) {
        g_cc_note = "Character or preview changed. Review again.";
        return;
    }
    std::map<int, std::vector<Item>> rows;
    for (const auto& r : st.rows)
        if (r.chosen && r.put.h) rows[r.kind].push_back(r.put);
    auto next = g_wear;
    for (const auto& [k, row] : rows) su_put(next, k, row);
    wd_drop_stand_in(next, g_wear, rows);
    // The launcher wrote down everything that is on: what the look does not have comes off. Not while a piece is missing,
    // or the character stands there without it, and never the place of a piece that is only not selected.
    int off = 0;
    if (st.complete && !st.missing)
        for (int pg : SU_OUTFIT_PAGES)
            for (int k : WD_PAGES[pg].kinds)
                if (!in_look(k) && wd_can_none(k) && (next.has(k) ? !next.kinds.at(k).empty() : !wd_worn_in(g_wd_seen, k).empty())) {
                    su_put(next, k, {});
                    ++off;
                }
    // Told by the wardrobe's own rules: what is really on with this set. Two pieces it does not wear together: the one that
    // stays off is named and left out of the set.
    const auto worn = wd_merge(g_wd_seen, next);
    std::vector<std::string> left;
    int on = 0;
    WearSet picked;
    for (const auto& r : st.rows) {
        if (!r.put.h) {
            left.push_back(r.name);
            continue;
        }
        if (!r.chosen) continue;
        if (contains(worn, r.put.h) && next.has(r.kind) && wd_item_in(next.kinds.at(r.kind), r.put.h)) {
            picked.kinds[r.kind].push_back(r.put);
            ++on;
        } else {
            left.push_back(r.name);
            if (next.has(r.kind)) std::erase_if(next.kinds.at(r.kind), [&](const Item& i) { return i.h == r.put.h; });
        }
    }
    for (const auto& [k, row] : rows)
        if (next.has(k) && next.kinds.at(k).empty() && !picked.has(k)) {  // nothing of the look in this kind: as it was
            if (g_wear.has(k)) next.kinds[k] = g_wear.kinds.at(k);
            else next.kinds.erase(k);
        }
    if (!on) {
        g_cc_note = "None of these pieces can go on now. Nothing changed.";
        return;
    }
    if (off)
        for (int pg : SU_OUTFIT_PAGES)
            for (int k : WD_PAGES[pg].kinds)
                if (!rows.count(k) && next.has(k) && next.kinds.at(k).empty()) picked.kinds[k];
    const bool same = next.kinds == g_wear.kinds && next.tattoo_off == g_wear.tattoo_off;
    g_wear = std::move(next);
    const auto& l = st.file.looks[size_t(st.look)];
    std::string note = same ? "Already selected." : "Trying " + std::to_string(on) + (on == 1 ? " piece" : " pieces") + " of " + l.name + ".";
    if (!left.empty()) note += " Not on: " + few(left) + ".";
    wd_changed(note + (same ? "" : " Undo before closing F5 to revert."));
    su_mark_outfit(picked);
    logf("studio look: %s on %s: %d pieces on, %d kinds taken off, %zu not on%s", l.name.c_str(), lead_name(st.lead), on, off, left.size(),
         left.empty() ? "" : (": " + few(left)).c_str());
    ++revision;
}
// Kept as one of Modmee's own outfits: clothes and accessories, like every saved outfit.
void keep()
{
    if (!free_to_dress()) {
        g_cc_note = "Character or preview changed. Review again.";
        return;
    }
    WearSet o;
    int n = 0;
    std::vector<std::string> left;
    for (const auto& r : st.rows) {
        if (!r.put.h) left.push_back(r.name);
        else if (r.chosen && su_outfit_kind(r.kind)) o.kinds[r.kind].push_back(r.put), ++n;
    }
    if (!n) {
        g_cc_note = "No clothes or accessories are selected, so there is nothing to keep as an outfit.";
        return;
    }
    if (st.complete && !st.missing)
        for (int pg : SU_OUTFIT_PAGES)
            for (int k : WD_PAGES[pg].kinds)
                if (!in_look(k) && wd_can_none(k)) o.kinds[k];
    const auto label = furrvi::shown(st.file.looks[size_t(st.look)].name, 40);
    const int id = su_outfit_write_new(o, st.body, label);
    if (!id) return;
    g_cc_note = "Saved as outfit " + std::to_string(id) + ": " + label + ". Clothes and accessories only.";
    if (!left.empty()) g_cc_note += " Not in it: " + few(left) + ".";
    logf("studio look: %s saved as outfit %d (%d pieces, %zu not in it)", label.c_str(), id, n, left.size());
}
// ---- the Workshop's projects and VicePeds characters
void sections(CcView& v)
{
    if (furrvi::files(g_dir).studio) cc_row(v, 7, "Show\x1f" "Saved looks|Projects|Export", Filter, 1, st.out ? "001" : st.work ? "010" : "100");
}
void projects(CcView& v)
{
    const auto& from = furrvi::files(g_dir);
    v.fitsList = 52000 + st.workPage;
    v.keys = "Choose what to import   Enter select";
    cc_row(v, 2, from.studio ? "FurrVI Studio   /   Projects" : "VicePeds   /   Characters");
    sections(v);
    cc_row(v, 0, "Back to Clothes", Close);
    cc_row(v, 4, "These are finished already: Modmee takes them as they are and changes nothing in their folders.");
    if (from.studio && from.workshop.empty())
        cc_row(v, 4, "Modmee does not know where your Workshop projects are. Choose the file of one of them, and it lists the others from then on.");
    else if (from.studio && st.found.empty()) cc_row(v, 4, "No projects in your Workshop folder yet.");
    cc_row(v, 0, "Choose a file...", Paste, 2, "fitted.glb, character.glb or .character");
    if (!st.found.empty()) {
        const size_t pages = (st.found.size() + kPage - 1) / kPage;
        cc_row(v, 2, std::to_string(st.found.size()) + (st.found.size() == 1 ? " project" : " projects") +
                         (pages > 1 ? "   /   Page " + std::to_string(st.workPage + 1) + " of " + std::to_string(pages) : ""));
        int reads = 3;  // the game waits meanwhile: a few per frame
        for (size_t n = size_t(st.workPage) * kPage; n < st.found.size() && n < size_t(st.workPage + 1) * kPage; ++n) {
            auto& f = st.found[n];
            if (!f.read && reads > 0) {
                --reads;
                f.is = mgs::studio::open(f.at);
                f.read = true;
            }
            if (!f.read) {
                cc_row(v, 4, "Reading...");
                continue;
            }
            std::string what = mgs::studio::what_label(f.is.what);
            if (f.is.sex) what += std::string(" for ") + lead_name(f.is.sex);
            if (f.is.ok()) {
                cc_row(v, 0, f.is.name, Select, kProject + int(n), what + "   /   Open in the importer", true);
                v.rows.back().pic = 97;
            } else cc_row(v, 4, f.is.name + (what.empty() ? "" : "  /  " + what) + (f.is.problem.empty() ? "  /  Not a project Modmee knows." : "  /  " + f.is.problem));
        }
        if (st.workPage + 1 < int(pages)) cc_row(v, 0, "Next page", Page, st.workPage + 1);
        if (st.workPage) cc_row(v, 0, "Previous page", Page, st.workPage - 1);
    }
    cc_row(v, 0, "Refresh", Refresh);
}
// ---- the other way: Modmee's own garments and characters as files
void exports(CcView& v)
{
    v.fitsList = 54000 + st.workPage;
    v.keys = "Choose what to save as a file   Enter select";
    cc_row(v, 2, "FurrVI Studio   /   Export");
    sections(v);
    cc_row(v, 0, "Back to Clothes", Close);
    cc_row(v, 4, "Saves something you imported as a .glb file, to work on it in FurrVI Studio or Blender. Your import stays as it is, and the credit of its maker goes into the file.");
    std::string name;
    if (const int percent = studioExporting(name); percent >= 0) {
        cc_row(v, 4, "Saving " + name + "... " + std::to_string(percent) + " %");
        cc_row(v, 0, "Stop", Paste, 3);
    }
    if (st.places.empty()) cc_row(v, 4, "Windows does not say where your Documents folder is, so there is no place to save to.");
    else {
        std::string names, flags;
        for (size_t i = 0; i < st.places.size(); ++i) names += (i ? "|" : "") + st.places[i], flags += i == st.place ? '1' : '0';
        cc_row(v, 7, "Save to\x1f" + names, Filter, 2, flags);
    }
    if (st.own.empty()) cc_row(v, 4, "Nothing to save yet. Import a garment or a character first, with Custom clothing or Models.");
    else {
        const size_t pages = (st.own.size() + kPage - 1) / kPage;
        cc_row(v, 2, std::to_string(st.own.size()) + (st.own.size() == 1 ? " import" : " imports") +
                         (pages > 1 ? "   /   Page " + std::to_string(st.workPage + 1) + " of " + std::to_string(pages) : ""));
        for (size_t n = size_t(st.workPage) * kPage; n < st.own.size() && n < size_t(st.workPage + 1) * kPage; ++n) {
            cc_row(v, 0, st.own[n].name, Select, kOwn + int(n), st.own[n].about + "   /   Save as a file", true);
            v.rows.back().pic = 97;
        }
        if (st.workPage + 1 < int(pages)) cc_row(v, 0, "Next page", Page, st.workPage + 1);
        if (st.workPage) cc_row(v, 0, "Previous page", Page, st.workPage - 1);
    }
    cc_row(v, 0, "Refresh", Refresh);
}
void list(CcView& v)
{
    if (st.query != g_cc.search || (!st.all && st.listOf != lead())) filter();
    v.fitsList = 50000 + (st.all ? 1000 : 0) + st.page;
    v.keys = "Choose a look to review   Enter select   Undo reverts a try-on";
    cc_row(v, 2, "FurrVI Studio   /   Saved looks");
    sections(v);
    cc_row(v, 7, "Show\x1f" "This character|All", Filter, 0, st.all ? "01" : "10");
    cc_row(v, 3, g_cc.search, A_SEARCH, 0, "Search your Studio looks");
    cc_row(v, 0, "Back to Clothes", Close);
    if (!st.error.empty()) cc_row(v, 4, st.error);
    else if (st.file.looks.empty()) cc_row(v, 4, "No looks saved in FurrVI Studio yet. Save one there, then press Refresh.");
    else if (st.hits.empty())
        cc_row(v, 4, !st.query.empty() ? "0 matches. Clear the search or choose All." : std::string("No Studio look is made for ") + lead_name(st.listOf) + ". Choose All to see the others.");
    if (st.file.skipped)
        cc_row(v, 4, std::to_string(st.file.skipped) + (st.file.skipped == 1 ? " look in the file is damaged and not listed." : " looks in the file are damaged and not listed."));
    if (st.file.more) cc_row(v, 4, "Only the first " + std::to_string(furrvi::kMaxLooks) + " looks are listed.");
    if (!st.hits.empty()) {
        const size_t pages = (st.hits.size() + kPage - 1) / kPage;
        cc_row(v, 2, std::to_string(st.hits.size()) + (st.hits.size() == 1 ? " look" : " looks") +
                         (pages > 1 ? "   /   Page " + std::to_string(st.page + 1) + " of " + std::to_string(pages) : ""));
        for (size_t n = size_t(st.page) * kPage; n < st.hits.size() && n < size_t(st.page + 1) * kPage; ++n) {
            const auto& l = st.file.looks[st.hits[n]];
            cc_row(v, 0, l.name, Select, int(st.hits[n]), whose(l) + "   /   Review", true);
            v.rows.back().pic = 97;
        }
        if (st.page + 1 < int(pages)) cc_row(v, 0, "Next page", Page, st.page + 1);
        if (st.page) cc_row(v, 0, "Previous page", Page, st.page - 1);
    }
    cc_row(v, 0, "Refresh", Refresh);
}
void review(CcView& v)
{
    // Another character, or the wardrobe has read more pieces since.
    if (st.lead != lead() || st.body != wd_clothing_body() || st.extras != g_wd_extra_done || (!st.matched && indexed() && lead())) match();
    if (st.asked && !g_wd_refresh) {
        st.asked = false;
        match();
        st.asked = false;  // once is enough
    }
    const auto& l = st.file.looks[size_t(st.look)];
    v.fitsList = -(50000 + st.look);
    v.keys = "Pick the pieces to wear   Enter select   Undo reverts a try-on";
    cc_row(v, 2, "FurrVI Studio   /   Review");
    cc_row(v, 0, "Back to looks", Back);
    cc_row(v, 4, whose(l) + "   /   " + l.name);
    const bool good = compatible();
    if (!l.body.empty()) cc_row(v, 4, "This look belongs to the Custom Body " + l.body + ". Only FurrVI's F4 menu puts that body on.");
    else if (!lead_of(l)) cc_row(v, 4, "This look is for " + whose(l) + ", not for Jason or Lucia. Wear it from FurrVI's F4 menu.");
    else if (!good) cc_row(v, 4, std::string("This look is made for ") + lead_name(lead_of(l)) + ". Switch to " + lead_name(lead_of(l)) + " to try it on.");
    else if (!indexed()) cc_row(v, 4, "Waiting for the wardrobe index. Close F5 once in free roam if needed.");
    for (const auto& n : l.needs)
        cc_row(v, 4, "Needs the Workshop garment " + n + (std::find(st.garments.begin(), st.garments.end(), n) != st.garments.end() ? ". It is installed." :
                      st.listed ? ". It is not installed, so the game's own garment shows instead." : ", installed from FurrVI Studio."));
    if (l.printed) cc_row(v, 4, "Has a picture on a garment. It shows once the garment is installed from FurrVI Studio.");
    for (const auto& t : l.lacks) cc_row(v, 4, "The Studio's note: " + t);
    for (const auto& t : l.cannot) cc_row(v, 4, "The Studio's note: " + t);
    if (good && indexed()) {
        for (size_t i = 0; i < st.rows.size(); ++i) {
            const auto& r = st.rows[i];
            if (!r.put.h) {
                cc_row(v, 4, r.name + "  /  Cannot go on: " + r.why);
                continue;
            }
            const bool rival = !r.chosen && !wd_stack(r.kind) && std::any_of(st.rows.begin(), st.rows.end(), [&](const Row& o) { return o.chosen && o.kind == r.kind; });
            std::string hint = r.chosen ? "Selected" : r.own ? "Not chosen in the Studio, yours stays" : rival ? "Off, only one of this kind can be on" : "Off";
            if (!r.why.empty()) hint += " / " + r.why;
            cc_row(v, 0, r.name, Toggle, int(i), hint + "   /   " + WD_SHORT[r.kind], r.chosen);
            v.rows.back().pic = 97;
        }
        if (!st.parts.empty())
            cc_row(v, 4, "Left as the game has it, because the wardrobe has no place for it: " + few(st.parts) + ".");
        if (st.missing) cc_row(v, 4, "What you wear besides stays on, because this look is not complete here.");
        else if (st.complete) cc_row(v, 4, "Clothes and accessories the look does not have come off.");
        if (count()) {
            cc_row(v, 0, "Try on selected", Try, count(), std::to_string(count()) + " of " + std::to_string(st.rows.size()));
            v.rows.back().pic = 82;
            v.rows.back().sub = "FurrVI Studio look";  // the Undo step's name (cc_press)
            cc_row(v, 0, "Save as a Modmee outfit", Paste, 1, "Clothes page, Outfits");
        } else cc_row(v, 4, "No pieces selected.");
    } else if (!l.on.empty() || !l.whole.empty()) {
        std::vector<std::string> names;
        for (const auto& p : furrvi::wanted(l, WD_BASE).pieces)
            if (l.called.count(p.item)) names.push_back(l.called.at(p.item));
        if (!names.empty()) cc_row(v, 4, "Pieces: " + few(names) + ".");
    }
    cc_row(v, 0, "Back to looks", Back);
}
bool rows(CcView& v)
{
    const size_t first = v.rows.size();
    if (st.look >= 0 && size_t(st.look) >= st.file.looks.size()) st.look = -1;
    if (st.look >= 0) review(v);
    else if (st.out) exports(v);
    else if (st.work) projects(v);
    else list(v);
    for (size_t i = first; i < v.rows.size(); ++i) v.rows[i].transaction = revision;
    return true;
}
void press(const CcRow& r, int chip)
{
    const bool looks = !st.work && !st.out;
    switch (r.act) {
    case Filter:
        if (r.arg == 1) {
            const int part = !furrvi::files(g_dir).studio ? 1 : chip >= 0 && chip < 3 ? chip : (st.out ? 0 : st.work ? 2 : 1);
            st.work = part == 1;
            st.out = part == 2;
            st.workPage = 0;
            if (st.out) owned();
            jump();
            break;
        }
        if (r.arg == 2) {
            if (st.out && !st.places.empty()) st.place = chip >= 0 ? std::min(size_t(chip), st.places.size() - 1) : (st.place + 1) % st.places.size(), ++revision;
            break;
        }
        if (!looks) break;
        st.all = chip >= 0 && chip < 2 ? chip == 1 : !st.all;
        filter();
        jump();
        break;
    case Refresh:
        read();
        jump();
        g_cc_note = st.out ? "Imports read again." : st.work ? "Projects read again." : st.error.empty() ? "Looks read again." : st.error;
        break;
    case Page:
        if (!looks) {
            if (r.arg >= 0 && size_t(r.arg) * kPage < (st.out ? st.own.size() : st.found.size())) st.workPage = r.arg, jump(6);
        } else if (r.arg >= 0 && size_t(r.arg) * kPage < st.hits.size()) {
            st.page = r.arg;
            jump(5);
        }
        break;
    case Select:
        if (st.out) {
            const int n = r.arg - kOwn;
            if (n >= 0 && size_t(n) < st.own.size() && st.place < st.places.size())
                g_cc_note = studioExport(st.own[size_t(n)].name, st.own[size_t(n)].what, st.own[size_t(n)].id, st.places[st.place]);
        } else if (st.work) {
            const int n = r.arg - kProject;
            if (n >= 0 && size_t(n) < st.found.size() && st.found[size_t(n)].is.ok()) {
                const auto chosen = st.found[size_t(n)].is;  // (this page closes first)
                g_cc_note = studioImport(&chosen);
            }
        } else if (r.arg >= 0 && std::find(st.hits.begin(), st.hits.end(), size_t(r.arg)) != st.hits.end()) {
            st.saved = g_cc.sel;
            st.look = r.arg;
            st.rows.clear();
            st.asked = false;
            ui.detail = "studio";  // Esc and B go back one level, as for GTAFits
            match();
            jump();
        }
        break;
    case Back:
        st.look = -1;
        st.rows.clear();
        ui.detail.clear();
        jump(st.saved);
        break;
    case Toggle:
        if (looks && compatible() && r.arg >= 0 && size_t(r.arg) < st.rows.size() && st.rows[size_t(r.arg)].put.h) {
            auto& p = st.rows[size_t(r.arg)];
            p.chosen = !p.chosen;
            if (p.chosen && !wd_stack(p.kind))  // one piece of this kind at a time
                for (auto& q : st.rows)
                    if (&q != &p && q.kind == p.kind) q.chosen = false;
            ++revision;
        }
        break;
    case Try:
        if (looks) wear();
        break;
    case Paste:
        if (r.arg == 2) g_cc_note = studioImport(nullptr);
        else if (r.arg == 3) studioExportStop();
        else if (looks) keep();
        break;
    case Close:
        close();
        jump(0);
        break;
    default: break;
    }
}
}  // namespace studio
void studioClose() { studio::st = {}; }

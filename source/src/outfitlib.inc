// ---- Saved outfits: the Clothes and the Jewellery and accessories pages as worn now, one small file each
// (modmee_saved\outfit_<n>.txt). They go on any body of the same sex: Lucia, Jason, a look of either, a person of the world.
// Capacity (12-13): numbers 1..olib::kMax (99,999), the list in pages of olib::kPage. 1..60 stay the places older Modmee
// builds read; a newer outfit can be copied there ("Copy to 1-60"). This is Modmee's own library: GTA's own wardrobe
// keeps its ten outfits per character (wardrobesave.inc) and nothing here writes to it.
#include "outfitlib.h"
constexpr int SU_OUTFIT_PAGES[] = {3, 4};  // WD_PAGES: Clothes, Jewellery and accessories
constexpr int A_OUTFIT_PAGE = 940;         // the Outfits list: another page (arg: the page, 0 the first)
constexpr int A_OUTFIT_COPY = 941;         // the Outfits list: the outfit put on last (arg: its number) copied to a free place 1..60
struct SuOutfit {
    int n = 0, sex = 0, pieces = 0;
    std::string label;
    uint32_t fp = 0;
};
std::vector<SuOutfit> g_su_outfits;  // the readable ones, in number order
double g_su_outfits_at = -1e9;
int g_su_outfit_page[3] = {};        // the page shown, per body (0 any, 1 a woman's, 2 a man's)
struct SuOutfitLast {
    int n = 0;
    uint32_t fp = 0;
} g_su_outfit_last;                  // the outfit put on last (the Copy to 1-60 row)
olib::Store& su_outfit_store()
{
    static olib::Store s;
    s.setDir(g_dir / L"modmee_saved");
    return s;
}
std::filesystem::path su_outfit_file(int n)
{
    return g_dir / L"modmee_saved" / olib::fileName(static_cast<uint32_t>(n));
}
bool su_outfit_kind(int k)
{
    for (int pg : SU_OUTFIT_PAGES)
        for (int x : WD_PAGES[pg].kinds)
            if (x == k)
                return true;
    return false;
}
// The file checked whole first (olib::validate): a damaged one is not read into an outfit at all.
bool su_outfit_read(int n, WearSet& o, int& sex, std::string& label, uint32_t* fp = nullptr, olib::Origin* origin = nullptr)
{
    std::string bytes, why;
    std::filesystem::file_time_type t{};
    olib::Info info;
    if (n < 1 || n > static_cast<int>(olib::kMax) || !olib::readFile(su_outfit_file(n), bytes, t, why) || !olib::validate(bytes, info, why))
        return false;
    sex = info.sex;
    label = info.label;
    if (origin)
        *origin = info.origin;
    for (size_t at = 0; at < bytes.size();) {  // the same line reader as before, a whole line at a time
        size_t e = bytes.find('\n', at);
        if (e == std::string::npos)
            e = bytes.size();
        const std::string line = bytes.substr(at, e - at);
        at = e + 1;
        if (line.rfind("sex ", 0) != 0 && line.rfind("name ", 0) != 0)
            wd_read_line(line.c_str(), o);
    }
    if (fp)
        *fp = olib::fingerprint(bytes);
    return !o.kinds.empty();
}
void su_outfits_scan(bool immediate = false)
{
    auto& s = su_outfit_store();
    // creator.inc calls again while the 3-second timer is due. Keep the
    // previous page live until the last batch. Mutations discard partial work.
    if (!immediate && g_now - g_su_outfits_at > 3.0) {
        static double lastStep = -1e9;
        const bool restart = g_now < lastStep || g_now - lastStep > 3.0;
        lastStep = g_now;
        if (!s.scanStep(restart)) return;
    } else s.scan();
    g_su_outfits.clear();
    g_su_outfits_at = g_now;
    for (const auto& e : s.entries())
        if (e.ok())
            g_su_outfits.push_back(SuOutfit{static_cast<int>(e.n), e.sex, e.pieces, e.label, e.fp});
}
// The fingerprint the list shows for outfit n (0: not listed as a readable outfit).
uint32_t su_outfit_listed(int n)
{
    const olib::Entry* e = n > 0 ? su_outfit_store().find(static_cast<uint32_t>(n)) : nullptr;
    return e && e->ok() ? e->fp : 0;
}
std::string su_outfit_bytes(const WearSet& o, int sex, const std::string& label, olib::Origin origin = olib::Origin::Unsaid)
{
    std::string data = "modmee outfit\nsex " + std::to_string(sex) + "\nname " + label + "\n";  // as wd_write wrote it with fprintf
    if (origin != olib::Origin::Unsaid)
        data += origin == olib::Origin::Worn ? "origin worn\n" : "origin gtafits\n";
    for (const auto& [k, v] : o.kinds) {
        data += "wear " + std::to_string(k);
        for (const auto& x : v) {
            char buf[24];
            snprintf(buf, sizeof buf, " %08x:%08x", x.h, x.v);
            data += buf;
        }
        data += '\n';
    }
    return data;
}
// A new file only: never over an existing one. 0 and a note when it could not be made.
int su_outfit_write_new(const WearSet& o, int sex, const std::string& label, olib::Origin origin = olib::Origin::Unsaid)
{
    auto& s = su_outfit_store();
    s.scan();  // the numbers on disk now, not those of the last list
    uint32_t n = 0;
    const olib::Made m = s.create(su_outfit_bytes(o, sex, label, origin), n);
    su_outfits_scan(true);
    if (m == olib::Made::Ok)
        return static_cast<int>(n);
    g_cc_note = m == olib::Made::Full ? "All " + std::to_string(olib::kMax) + " outfit places are taken: remove one first (select it, press Delete)."
                : m == olib::Made::Bad ? "Nothing to save yet: pick clothes on the Clothes page first."
                                       : "The outfit could not be saved (modmee_saved is not writable).";
    logf("creator: outfit not saved (%d)", static_cast<int>(m));
    return 0;
}
// ui3 (12-19): Replace (a saved outfit's MORE, pressed twice): only over the file that was listed; its old bytes are kept
// in modmee_saved\removed first (olib::Store::replaceAt). False and a note when nothing was replaced.
bool su_outfit_write_over(int n, const WearSet& o, int sex, const std::string& label, olib::Origin origin = olib::Origin::Unsaid)
{
    const uint32_t fp = su_outfit_listed(n);
    std::filesystem::path kept;
    const olib::Made m = fp ? su_outfit_store().replaceAt(static_cast<uint32_t>(n), fp, su_outfit_bytes(o, sex, label, origin), kept) : olib::Made::Exists;
    su_outfits_scan(true);
    const std::string t = "Outfit " + std::to_string(n);
    g_cc_note = m == olib::Made::Ok       ? t + " replaced with what is worn now: " + label + ". The one before is kept in modmee_saved\\removed."
                : m == olib::Made::Exists ? t + " changed on disk since the list was read (or is gone). Nothing replaced."
                : m == olib::Made::Bad    ? "Nothing to save yet: pick clothes on the Clothes page first."
                : m == olib::Made::Verify ? t + " could not be checked after the write. The one before is kept in modmee_saved\\removed."
                                          : t + " could not be replaced (modmee_saved is not writable). It is as it was.";
    logf("creator: outfit %d replace -> %d (kept %s)", n, static_cast<int>(m), kept.empty() ? "-" : kept.filename().string().c_str());
    return m == olib::Made::Ok;
}
// ui3: Copy to a free place 1-60 from a saved outfit's MORE (the file as listed; the original stays)
void su_outfit_copy_listed(int n)
{
    uint32_t to = 0;
    const uint32_t fp = su_outfit_listed(n);
    const olib::Made m = fp && n > static_cast<int>(olib::kClassicMax) ? su_outfit_store().copyClassic(static_cast<uint32_t>(n), fp, to) : olib::Made::Bad;
    su_outfits_scan(true);
    g_cc_note = m == olib::Made::Ok     ? "Outfit " + std::to_string(n) + " copied to outfit " + std::to_string(to) + " (older Modmee builds read 1-60). The original stays."
                : m == olib::Made::Full ? "Places 1-60 are all taken. Nothing copied."
                                        : "Outfit " + std::to_string(n) + " could not be copied. Nothing changed.";
    logf("creator: outfit %d copy to 1-60 (more): %d -> %u", n, static_cast<int>(m), to);
}
void su_outfit_del(int n)
{
    const uint32_t fp = su_outfit_listed(n);
    std::filesystem::path to;
    const olib::Gone g = fp ? su_outfit_store().remove(static_cast<uint32_t>(n), fp, to) : olib::Gone::Changed;
    g_cc_note = g == olib::Gone::Ok      ? "Outfit " + std::to_string(n) + " removed (a copy is kept in modmee_saved\\removed)."
                : g == olib::Gone::Changed ? "Outfit " + std::to_string(n) + " changed on disk since the list was read. Nothing removed."
                                           : "Outfit " + std::to_string(n) + " could not be removed.";
    logf("creator: outfit %d %s", n, g == olib::Gone::Ok ? "moved to modmee_saved\\removed" : g == olib::Gone::Changed ? "changed since listed, kept" : "not removed");
    su_outfits_scan(true);
}
void su_outfit_copy_classic(int n)
{
    if (n <= static_cast<int>(olib::kClassicMax) || n != g_su_outfit_last.n || su_outfit_listed(n) != g_su_outfit_last.fp) {
        g_cc_note = "Put the outfit on first (it changed or the list moved).";
        su_outfits_scan(true);
        return;
    }
    uint32_t to = 0;
    const olib::Made m = su_outfit_store().copyClassic(static_cast<uint32_t>(n), g_su_outfit_last.fp, to);
    su_outfits_scan(true);
    g_cc_note = m == olib::Made::Ok     ? "Outfit " + std::to_string(n) + " copied to outfit " + std::to_string(to) + " (older Modmee builds read 1-60). The original stays."
                : m == olib::Made::Full ? "Places 1-60 are all taken. Nothing copied."
                                        : "Outfit " + std::to_string(n) + " could not be copied. Nothing changed.";
    logf("creator: outfit %d copy to 1-60: %d -> %u", n, static_cast<int>(m), to);
}
void su_outfit_rows(CcView& v, int body, const std::string& who)
{
    const int b = body == 1 || body == 2 ? body : 0;
    const olib::Store::Page pg = su_outfit_store().page(body, g_su_outfit_page[b]);
    g_su_outfit_page[b] = pg.page;
    char buf[96];
    if (pg.total && cc_ui3_on()) {  // ui3: the count as the Character page's strip shows it
        if (pg.pages > 1)
            snprintf(buf, sizeof buf, "Saved outfits  %d - page %d of %d", pg.total, pg.page + 1, pg.pages);
        else
            snprintf(buf, sizeof buf, "Saved outfits  %d", pg.total);
        cc_row(v, 2, buf);
        if (pg.page > 0)
            cc_row(v, 0, "Previous saved outfits", A_OUTFIT_PAGE, pg.page - 1, "page " + std::to_string(pg.page));
    } else if (pg.total) {
        snprintf(buf, sizeof buf, "Saved outfits (%d) - page %d of %d", pg.total, pg.page + 1, pg.pages);
        cc_row(v, 2, pg.pages > 1 ? std::string(buf) : "Saved outfits");
        if (pg.page > 0)
            cc_row(v, 0, "Previous saved outfits", A_OUTFIT_PAGE, pg.page - 1, "page " + std::to_string(pg.page));
    }
    const bool tiles = cc_ui3_on();  // ui3 (12-19): the Character page's slot model - tiles, try on / keep, MORE
    if (tiles) {
        if (!pg.total)
            cc_row(v, 2, "Saved outfits");
        if (g_ui3_try.n && !su_ui3_try_live())
            g_ui3_try = {};  // (changed since: what is on now is the look)
        bool open = false;
        for (const olib::Entry* o : pg.rows)
            open |= static_cast<int>(o->n) == g_ui3_outfit_more;
        if (!open)
            g_ui3_outfit_more = 0;  // (not on this page, or gone)
    }
    auto fold = [&](const olib::Entry& o) {  // ui3: a saved outfit's MORE, under its line
        const int n = static_cast<int>(o.n);
        const bool armed = g_ui3_arm_n == -n && g_now - g_ui3_arm_t < 4.0;
        cc_row(v, 2, "Outfit " + std::to_string(n) + ": more");
        cc_row(v, 0, "Replace with what " + who + " wears now", A_UI3_OUTFIT, 0, armed && g_ui3_arm_op == 0 ? "press again" : "press twice");
        v.rows.back().transaction = g_cc_who;
        if (n > static_cast<int>(olib::kClassicMax)) {
            cc_row(v, 0, "Copy to a free place 1-60", A_UI3_OUTFIT, 5, "older builds");
            v.rows.back().transaction = g_cc_who;
        }
        cc_row(v, 0, "Remove", A_UI3_OUTFIT, 2, armed && g_ui3_arm_op == 2 ? "press again" : "press twice");
        v.rows.back().transaction = g_cc_who;
    };
    int gx = 0;
    const olib::Entry* inLine = nullptr;  // the open outfit, when it is in the line being laid
    auto endLine = [&] {
        if (inLine)
            fold(*inLine);
        inLine = nullptr;
        gx = 0;
    };
    if (tiles) {  // first: a new outfit in the next free place (never over a used one)
        cc_row(v, 8, "Save here", A_OUTFIT_NEW, 0, "New outfit");
        v.rows.back().pic = 6;
        v.rows.back().sub = "New outfit";
        v.rows.back().gx = gx++;
        v.rows.back().transaction = g_cc_who;
    }
    for (const olib::Entry* o : pg.rows) {
        snprintf(buf, sizeof buf, "%d piece%s", o->pieces, o->pieces == 1 ? "" : "s");
        if (tiles) {
            const int n = static_cast<int>(o->n);
            const bool trying = g_ui3_try.n == n && g_ui3_try.page == P_OUTFITS;
            cc_row(v, 8, o->label.empty() ? "Outfit " + std::to_string(n) : o->label, A_OUTFIT, n, trying ? "trying on" : "Outfit " + std::to_string(n),
                   g_ui3_outfit_more == n);
            v.rows.back().pic = 7;
            v.rows.back().sub = buf;
            v.rows.back().gx = gx++;
            v.rows.back().transaction = g_cc_who;
            v.rows.back().outfitFp = o->fp;
            if (n == g_ui3_outfit_more)
                inLine = o;
            if (gx == 4)
                endLine();
            continue;
        }
        cc_row(v, 6, "Outfit " + std::to_string(o->n) + ": " + o->label, A_OUTFIT, static_cast<int>(o->n), buf);
        v.rows.back().outfitFp=o->fp;
    }
    if (tiles && gx)
        endLine();
    if (pg.page + 1 < pg.pages)
        cc_row(v, 0, "More saved outfits", A_OUTFIT_PAGE, pg.page + 1, "page " + std::to_string(pg.page + 2) + " of " + std::to_string(pg.pages));
#ifdef MODMEE_LOCAL_GARMENTS
    if (!g_pe.on && furrvi::files(g_dir).there)  // (furrvi_studio.inc; nothing without FurrVI's launcher)
        cc_row(v, 4, "Your FurrVI Studio looks are on the Clothes page, under FurrVI Studio.");
#endif
    if (g_su_outfit_last.n > static_cast<int>(olib::kClassicMax) && su_outfit_listed(g_su_outfit_last.n) == g_su_outfit_last.fp && g_su_outfit_last.fp)
        cc_row(v, 0, "Copy outfit " + std::to_string(g_su_outfit_last.n) + " to a free place 1-60", A_OUTFIT_COPY, g_su_outfit_last.n, "older builds");
    auto list = [](const std::vector<uint32_t>& ns, int count) {
        std::string s;
        for (uint32_t n : ns)
            s += (s.empty() ? "" : ", ") + std::to_string(n);
        return s + (count > static_cast<int>(ns.size()) ? " and more" : "");
    };
    if (pg.total && pg.hidden)  // #7: say so - an outfit saved on the other body looked lost ("one of my outfits disappeared")
        cc_row(v, 4, std::string(pg.hidden == 1 ? "Not shown here: Outfit " : "Not shown here: Outfits ") + list(pg.hiddenNums, pg.hidden) + (pg.hidden == 1 ? " was" : " were") +
                         " saved on a " + (body == 1 ? "man's" : "woman's") + " body - " + (pg.hidden == 1 ? "it shows" : "they show") + " when " +
                         (body == 1 ? "Jason or a man's look" : "Lucia or a woman's look") + " is on.");
    if (pg.unreadable)
        cc_row(v, 4, std::string(pg.unreadable == 1 ? "Outfit " : "Outfits ") + list(pg.unreadableNums, pg.unreadable) + (pg.unreadable == 1 ? " could not be read" : " could not be read") +
                         " (damaged or not a Modmee outfit). Left as " + (pg.unreadable == 1 ? "it is." : "they are."));
    if (su_outfit_store().refreshing())
        cc_row(v, 4, "Refreshing saved outfits...");
    else if (!pg.total)
        cc_row(v, 4, su_outfit_store().entries().empty() || pg.hidden == 0 ? "No outfits saved yet. Dress " + who + " on the Clothes page, then save it here."
                                                                          : "The saved outfits are all for the other body (a " + std::string(body == 1 ? "man's" : "woman's") + ").");
    if (su_outfit_store().truncated())
        cc_row(v, 4, "modmee_saved has too many outfit files to list them all.");
}
void su_outfit_page(int page)
{
    const int body = wd_clothing_body();  // the body the list is for (su_outfit_rows), a copied body of the other sex included
    g_su_outfit_page[body == 1 || body == 2 ? body : 0] = std::max(0, page);
}

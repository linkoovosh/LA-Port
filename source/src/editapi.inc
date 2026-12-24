// editapi.inc - LinkoArts' fork of Modmee (GPL-3.0-or-later, like Modmee itself): the editor worked from outside.
//
// The window the player sees is LinkoArts' own (its larp menu, GPL-3.0). This is the engine behind it: what F5's panel
// did with its rows and events is asked for here in JSON commands, carried out on the mod's own tick by the same
// functions a click in the panel went through. Modmee's panel, its F5 and its pad combination are off (editor_own_panel=1
// in modmee.ini brings them back for a developer). The agreement with both sides: DOGOVOR-REDAKTOR (LinkoArts).
//
// How the window finds it: core_init puts the table's address in the environment variable MODMEE_EDITOR_API ("%p" hex),
// core_shutdown takes it away (the core is swapped while the game runs). Read the variable before every call.
// Every function may be called from any thread and none of them waits for the game.

namespace editapi {
using namespace modmee::link;

constexpr uint64_t MAGIC = 0x3130544944454D4Dull;  // "MMEDIT01"
constexpr uint32_t VERSION = 1;
constexpr double LOST = 10.0;      // seconds without any call: the window is gone, the editor closes, what was chosen stays
constexpr double LOOK_WAIT = 25.0; // a person's look that is not on after this long is given up

struct Table {
    uint64_t magic;
    uint32_t version;
    uint32_t size;
    int32_t(__cdecl* call)(const char* json, uint32_t len);
    int32_t(__cdecl* poll)(int32_t ticket, char* out, uint32_t cap, uint32_t* len);
    int32_t(__cdecl* state)(char* out, uint32_t cap, uint32_t* len);
    uint32_t(__cdecl* revision)();
};

Desk g_desk;
std::mutex g_state_mx;
std::string g_state = "{\"v\":1,\"rev\":0,\"ready\":\"game\",\"open\":false}";
std::atomic<uint32_t> g_rev{0};
std::atomic<bool> g_called{false};  // since the last tick

// What is being carried out over more than one tick.
struct Job {
    enum Kind { None, Open, Look, Close, Restore } kind = None;
    int32_t ticket = 0;
    double t0 = 0;
    size_t undo = 0;     // steps there were before it
    int person = -1;     // Look: g_people index, -1 a look handed over as text
    bool keep = true;    // Close
    bool giving_back = false;
    std::string code;    // the answer once everything is given back
    int again = 0;       // Look, by chance: how many other people may still be tried instead of one who does not go on
    bool face = false;   // ... and a face of its own on them
    bool start = false;  // Look: the person the visit starts with, no step of the player's
};
struct Visit {
    bool on = false;
    Rules rules;
    uint32_t who = 0;
    CcSnap first;        // the character the visit was opened with
    CcSnap person;       // ... and as they were with the person on, when "a person's look" was switched off
    bool has_person = false;
    Lease lease;
    std::string query;   // as the window typed it
    std::string page, kind;
    int zone = -1;
    std::string sliding; // a slider being dragged: its one undo step stays open
    bool random_face = false;
    bool fresh = false;  // a new character is made: nothing of the one before is taken over
    int shown = 0;       // whose clean start was given: 1 the man's, 2 the woman's
    double dress = 0;    // since when the person to start with is to be put on
} g_visit;
Job g_job;
std::unordered_map<std::string, int> g_slider_page;
std::unordered_map<std::string, std::string> g_fit;  // people tried on this PC: "ok" / "seam"
bool g_fit_read = false;
uint32_t g_lists = 0;
// Another character is played already, and the editor's copy is still of the one before: nothing goes on it.
bool g_swapped = false;
std::string g_code;

// ---- names ----
struct Page {
    const char* id;
    int page;
};
const Page PAGES[] = {{"people", P_PEOPLE}, {"face", P_FACE},        {"hair", P_WD},       {"makeup", P_WD - 1}, {"body", P_BODY},
                      {"skin", P_BODY},     {"tattoo", P_WD - 2},    {"clothes", P_WD - 3}, {"extras", P_WD - 4}, {"fit", P_EXTRA},    {"walk", P_EXTRA}};
const char* const ZONES[] = {"head", "front", "back", "arms", "hands", "legs", "feet", "other"};
static_assert(std::size(ZONES) == modmee::ink::Count);
constexpr int K_TATTOO = 38;

const Page* page_of(const std::string& id)
{
    for (const auto& p : PAGES)
        if (id == p.id) return &p;
    return nullptr;
}
std::string kind_id(int k)
{
    if (k == 31) return "hair";
    if (k == 35) return "brows";
    if (k == 42) return "other_2";
    return k >= 0 && k < WD_N ? slug(WD_SHORT[k]) : std::string();
}
bool kind_ok(int k);
int kind_of(const std::string& id)
{
    for (int k = 0; k < WD_N; ++k)
        if (kind_id(k) == id) return k;
    return -1;
}
int wardrobe_page(int kind)  // which of the five wardrobe pages has it
{
    for (int i = 0; i < WD_NPAGES; ++i)
        for (int k : WD_PAGES[i].kinds)
            if (k == kind) return i;
    return -1;
}
// Taking everything of a kind off must not leave the character without clothes: only what is worn over them, on the
// head, on the hands and feet, and what is painted on.
bool none_ok(int k)
{
    return wd_can_none(k) && k != 0 && k != 1 && !(k >= 6 && k <= 14) && k != 29 && k != 30 && k != 42;
}
// Allowed by who opened the visit, and sits: chest hair on a woman's body grows out of her elbows (seen 23.12).
bool kind_ok(int k) { return g_visit.rules.kind(kind_id(k)) && !(k == 41 && g_cc_who == PERSCHAR_LUCIA); }
std::string piece_id(int arg)
{
    const Item i = wd_arg_item(arg);
    std::string s = id_hex("p:", i.h);
    if (wd_arg_extra(arg) && g_wd_extra[static_cast<size_t>(arg - WD_XARG)].stock) s += id_hex(":", i.v);  // one of its styles
    return s;
}
uint32_t piece_hash(const std::string& id)
{
    uint32_t h = 0;
    return id.size() >= 10 && hex_of(id.substr(0, 10), "p:", h) ? h : 0;
}

// ---- the names the player reads (plugins/linkoarts_names.ru.tsv, made by tools/ru/make.py) ----
struct Words {
    bool read = false, any = false;
    std::unordered_map<std::string, std::string> of;
} g_words;
std::string lower_utf8(const std::string& s)
{
    std::wstring w(s.size() + 1, L'\0');
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    if (n <= 0) return {};
    CharLowerBuffW(w.data(), static_cast<DWORD>(n));
    for (int i = 0; i < n; ++i)
        if (w[static_cast<size_t>(i)] == 0x0451) w[static_cast<size_t>(i)] = 0x0435;  // the letters e and yo are one for a search
    std::string o(static_cast<size_t>(n) * 4, '\0');
    const int m = WideCharToMultiByte(CP_UTF8, 0, w.data(), n, o.data(), static_cast<int>(o.size()), nullptr, nullptr);
    o.resize(m > 0 ? static_cast<size_t>(m) : 0);
    return o;
}
std::string path_utf8(const std::wstring& w)
{
    std::string o(w.size() * 4 + 1, '\0');
    const int m = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), o.data(), static_cast<int>(o.size()), nullptr, nullptr);
    o.resize(m > 0 ? static_cast<size_t>(m) : 0);
    return o;
}
const std::string* word(const std::string& key)
{
    if (!g_words.read) {
        g_words.read = true;
        if (FILE* f = _wfopen((g_dir / L"linkoarts_names.ru.tsv").c_str(), L"rb")) {
            char line[2048];
            while (fgets(line, sizeof line, f)) {
                std::string s = line;
                while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
                const auto tab = s.find('\t');
                if (tab != std::string::npos && tab && s[0] != '#') g_words.of.emplace(s.substr(0, tab), s.substr(tab + 1));
            }
            fclose(f);
        }
        g_words.any = g_words.of.size() > 1000;
        logf("editor entry: %zu Russian names%s", g_words.of.size(), g_words.any ? "" : ": linkoarts_names.ru.tsv is missing, the window gets the English ones");
    }
    const auto it = g_words.of.find(key);
    return it == g_words.of.end() || it->second.empty() ? nullptr : &it->second;
}
// The names are Russian unless a language of Modmee's was chosen (op_setting): then its pack's, or the game's English ones.
bool names_ru() { return g_cfg.names != "pack"; }
const std::string* shown(const std::string& english)
{
    if (names_ru()) return word(english);
    if (g_ui_language.packs.empty()) ui_lang_init();
    const auto it = g_ui_language.labels.find(english);
    return it == g_ui_language.labels.end() || it->second.empty() ? nullptr : &it->second;
}
struct Named {
    std::string title, var;    // as the game has them (English)
    std::string local, lvar;   // as the player reads them; empty without the file
};
std::string g_not_loaded;  // the piece the game refused after it was chosen, until the next one is
const char* str_at(uint16_t i) { return i < std::size(wd::STR) ? wd::STR[i] : ""; }
int place_in_kind(int arg)  // 1, 2, 3 ... among the pieces of its kind: the number of one without a name
{
    static std::unordered_map<int, int> at;
    static size_t extras = ~size_t(0);
    if (extras != g_wd_extra.size()) {
        extras = g_wd_extra.size();
        at.clear();
        int n[WD_N]{};
        for (size_t i = 0; i < std::size(wd::PIECES); ++i)
            if (wd::PIECES[i].cat < WD_N) at[static_cast<int>(i)] = ++n[wd::PIECES[i].cat];
        for (const auto& kind : g_wd_extra_kind)
            for (const uint32_t e : kind)
                if (e < g_wd_extra.size() && g_wd_extra[e].kind >= 0 && g_wd_extra[e].kind < WD_N)
                    at[WD_XARG + static_cast<int>(e)] = ++n[g_wd_extra[e].kind];
    }
    const auto it = at.find(arg);
    return it == at.end() ? 0 : it->second;
}
Named piece_named(int arg)
{
    Named n;
    const int k = wd_arg_kind(arg);
    const auto* p = wd_arg_extra(arg) ? wd_find(wd_arg_item(arg).h) : &wd::PIECES[arg];  // (a style of a catalogue's piece has its name)
    if (p) n.title = str_at(p->name), n.var = p->var ? str_at(p->var) : "";
    const WdExtra* x = p ? nullptr : &g_wd_extra[static_cast<size_t>(arg - WD_XARG)];
    if (x && x->like >= 0 && wd::PIECES[x->like].name) {  // one more colour of a piece the shops have: its name, "variant No. 2"
        n.title = str_at(wd::PIECES[x->like].name), n.var = "Variant " + std::to_string(x->nth);
        if (names_ru()) n.lvar = "\xD0\xB2\xD0\xB0\xD1\x80\xD0\xB8\xD0\xB0\xD0\xBD\xD1\x82 \xE2\x84\x96" + std::to_string(x->nth);
    }
    word("");
    const std::string kind = std::to_string(k);
    if (!names_ru()) {
        if (const std::string* w = shown(n.title); w && !n.title.empty()) n.local = *w;
        if (const std::string* w = shown(n.var); w && !n.var.empty()) n.lvar = *w;
    } else if (g_words.any) {
        const std::string* one = word("one|" + kind);
        if (!n.title.empty())
            if (const std::string* w = word(kind + "|" + n.title)) n.local = *w;
        if (!n.var.empty() && n.lvar.empty()) {
            const std::string* v = word("c" + kind + "|" + n.var);
            if (!v) v = word("c|" + n.var);
            if (v) n.lvar = *v;
        }
        if (n.local.empty()) n.local = (one ? *one : std::string("\xD0\x92\xD0\xB5\xD1\x89\xD1\x8C")) + " \xE2\x84\x96" + std::to_string(place_in_kind(arg));  // "Thing No."
    }
    if (n.title.empty()) n.title = wd_arg_label(arg);
    return n;
}
std::string person_local(int i)
{
    if (i < 0 || i >= static_cast<int>(g_people.size())) return {};
    const auto& id = g_people[static_cast<size_t>(i)].first;
    if (!names_ru()) {
        const std::string* w = shown(g_people[static_cast<size_t>(i)].second);
        return w ? *w : std::string();
    }
    if (const std::string* w = word("m|" + id)) return *w;
    if (!g_words.any) return {};
    // "Woman No. 12", never the model's name
    return std::string(cc_sex(id, cc_tag(id)) == 1 ? "\xD0\x96\xD0\xB5\xD0\xBD\xD1\x89\xD0\xB8\xD0\xBD\xD0\xB0" : "\xD0\x9C\xD1\x83\xD0\xB6\xD1\x87\xD0\xB8\xD0\xBD\xD0\xB0") + " \xE2\x84\x96" + std::to_string(i + 1);
}
// The part of a kind a piece belongs to ("Tops" are T-shirts, tanks, crop tops ...), by the end of its English name.
struct Part {
    int kind;
    const char *end, *id, *local;
};
#include "piece_parts.inc"
const Part* part_of(int arg)
{
    const int k = wd_arg_kind(arg);
    const auto* p = wd_arg_extra(arg) ? wd_find(wd_arg_item(arg).h) : &wd::PIECES[arg];
    if (!p)
        if (const int like = g_wd_extra[static_cast<size_t>(arg - WD_XARG)].like; like >= 0) p = &wd::PIECES[like];
    const std::string_view name = p ? str_at(p->name) : "";
    const Part* other = nullptr;
    for (const Part& x : PARTS) {
        if (x.kind != k) continue;
        if (!*x.end) return other ? other : &x;  // (the last one of a kind: everything else)
        const std::string_view end = x.end;
        if (name.size() >= end.size() && name.substr(name.size() - end.size()) == end) return &x;
    }
    return other;
}
// Every word typed is somewhere in the name, in any order. `low`: already in small letters.
bool found_in(const std::string& text, const std::string& low)
{
    const std::string t = lower_utf8(text);
    for (size_t a = 0; a < low.size();) {
        size_t b = low.find(' ', a);
        if (b == std::string::npos) b = low.size();
        if (b > a && t.find(low.substr(a, b - a)) == std::string::npos) return false;
        a = b + 1;
    }
    return true;
}
bool piece_found(int arg, const std::string& low)
{
    if (low.empty()) return true;
    const Named n = piece_named(arg);
    return found_in(n.local + " " + n.lvar + " " + n.title + " " + n.var, low);
}
void put_names(Object& o, const Named& n)
{
    o.str("title", n.title);
    if (!n.local.empty()) o.str("local", n.local);
    if (!n.var.empty()) o.str("var", n.var);
    if (!n.lvar.empty()) o.str("var_local", n.lvar);
}
void put_title(Object& o, const char* key, const char* local, const std::string& english)
{
    o.str(key, english);
    if (const std::string* w = shown(english)) o.str(local, *w);
}

// ---- the panel's rows, asked for a page ----
CcView build_page(int page, int kind, int zone, const std::string& query)
{
    const int at = cc_is_wd(page) ? cc_wd_index(page) : -1;
    const bool moved = g_cc.page != page || (at >= 0 && kind >= 0 && g_wd_sel[at] != kind);
    if (moved || g_cc.search != query) {
        if (at < 0 || !g_sup.active() || g_sup.page != page || moved) su_prev_back("the window asked for another list");
        g_cc.sel = 0, ++g_cc.top;
    }
    g_cc.page = page;
    if (at >= 0 && kind >= 0) g_wd_sel[at] = kind;
    if (moved) {
        CcView turn;
        cc_build(turn);  // the panel's own memory of the page before empties the search here, not on the rows below
    }
    g_cc.search = query;
    CcView v;
    cc_build(v);
    if (kind == K_TATTOO && g_ink_groups.area() != zone) {
        g_ink_groups.area() = zone;
        v = CcView{};
        cc_build(v);
    }
    cc_try_marks(v);  // a piece only tried on: the marks say what is worn
    return v;
}
// The same without moving the editor (its camera follows the page).
CcView peek_page(int page, int kind, int zone, const std::string& query)
{
    if (g_cc.page == page && (kind < 0 || !cc_is_wd(page) || g_wd_sel[cc_wd_index(page)] == kind) && g_cc.search == query)
        return build_page(page, kind, zone, query);
    const int was = g_cc.page, sel = g_cc.sel, ink = g_ink_groups.area();
    const int at = cc_is_wd(page) ? cc_wd_index(page) : -1, was_kind = at >= 0 ? g_wd_sel[at] : 0;
    const std::string search = g_cc.search;
    const uint32_t top = g_cc.top;
    g_cc.page = page;
    if (at >= 0 && kind >= 0) g_wd_sel[at] = kind;
    CcView turn, v;
    cc_build(turn);
    g_cc.search = query;
    if (kind == K_TATTOO) g_ink_groups.area() = zone;
    cc_build(v);
    cc_try_marks(v);
    if (at >= 0) g_wd_sel[at] = was_kind;
    g_cc.page = was;
    CcView back;
    cc_build(back);
    g_cc.search = search, g_cc.sel = sel, g_cc.top = top;
    g_ink_groups.area() = ink;
    return v;
}
// The game's index holds clothes without a name; whose body they are cut for is told by their mesh (core/make.hpp), and of
// some by nothing. A man's shirt on a woman lets the body through: that is not offered at all. What only sits badly is
// there with every cut asked for (setting "cuts"), and says so.
modmee::make::Sits sits(int arg)
{
    const int k = wd_arg_kind(arg);
    const WdExtra* x = wd_arg_extra(arg) ? &g_wd_extra[static_cast<size_t>(arg - WD_XARG)] : nullptr;
    const bool upper = (k >= 0 && k <= 9) || k == 29;
    return modmee::make::sits(wd_garment(k), upper, !x || x->sex || x->stock || x->model || x->cut, x ? x->sex : wd::PIECES[arg].sex, wd_clothing_body());
}
// A person of the game by the number of their model; empty: not in the list.
const std::string& model_name(uint64_t model)
{
    static const std::string none;
    static std::unordered_map<uint64_t, std::string> of;
    static size_t read = 0;
    if (read != g_people.size()) {
        read = g_people.size(), of.clear();
        for (const auto& p : g_people) of.emplace(vise::game::model_hash64(p.first.c_str()), p.first);
    }
    const auto it = of.find(model);
    return it == of.end() ? none : it->second;
}
#include "service_pieces.inc"
bool wd_garment_or_hat(int k) { return wd_garment(k) || (k >= 17 && k <= 19); }
bool undressed(const std::string& model);
bool uniform_of(const std::string& model);
// A piece of the police, the medics or the firemen: only for their people and the staff (rules.service). The shops' clothes
// are nobody's uniform, whatever is written on them.
bool service_piece(int arg)
{
    if (!wd_arg_extra(arg) || !wd_garment_or_hat(wd_arg_kind(arg))) return false;
    static std::unordered_set<uint32_t> theirs;   // the pieces, and the meshes of them
    static std::unordered_set<uint64_t> meshes;
    static size_t read = ~size_t(0);
    if (read != g_wd_extra.size()) {
        read = g_wd_extra.size(), theirs.clear(), meshes.clear();
        for (const uint32_t h : SERVICE_PIECES) theirs.insert(h);
        for (const auto& x : g_wd_extra)
            if (x.model && uniform_of(model_name(x.model))) theirs.insert(x.h);
        for (const uint32_t h : theirs)
            if (const auto* e = g_wd_make.find(h); e && e->mesh && g_wd_make.kin(h).named < 0 && wd_garment_or_hat(wd_kind_of(h))) meshes.insert(e->mesh);
    }
    const uint32_t h = wd_arg_item(arg).h;
    if (theirs.count(h)) return true;
    const auto* e = g_wd_make.find(h);
    return e && meshes.count(e->mesh);
}
bool locked(int arg) { return !g_visit.rules.service && service_piece(arg); }
bool offered(int arg)
{
    if (wd_arg_extra(arg))
        if (const uint64_t m = g_wd_extra[static_cast<size_t>(arg - WD_XARG)].model; m && wd_garment(wd_arg_kind(arg)) && undressed(model_name(m))) return false;
    const auto s = sits(arg);
    if (s == modmee::make::Sits::Uneven && g_wd_wear_any) return wd_garment_arg(arg, wd_clothing_body()) == arg;  // (else the same piece has a cut of its own for this body)
    return s == modmee::make::Sits::Well;
}
bool is_piece(const CcRow& r) { return r.act == A_WD_PIECE && (r.kind == 6 || r.kind == 0) && wd_arg_ok(r.arg) && (r.on || offered(r.arg)); }
// How many pieces of a kind the window can show now.
int offered_count(int k)
{
    static std::unordered_map<int, int> had;
    static std::array<size_t, 5> of{};
    size_t off = 0;
    for (const auto& [h, state] : g_wd_extra_off) off = off * 31 + (g_now < state.until ? h : 1);
    const std::array<size_t, 5> now{g_wd_extra.size(), static_cast<size_t>(wd_ui_sex()), static_cast<size_t>(wd_clothing_body()), g_wd_wear_any, off};
    if (of != now) of = now, had.clear();
    const auto it = had.find(k);
    if (it != had.end()) return it->second;
    int n = 0;
    const int sex = wd_ui_sex();
    for (const uint16_t i : wd_kind_list(k)) n += (k == 19 || wd_fits(wd::PIECES[i], sex)) && wd_usable(wd::PIECES[i]) && offered(i);
    if (static_cast<size_t>(k) < g_wd_extra_kind.size())
        for (const uint32_t x : g_wd_extra_kind[static_cast<size_t>(k)]) n += wd_extra_visible(g_wd_extra[x], sex) && offered(WD_XARG + static_cast<int>(x));
    return had[k] = n;
}
int row_of_piece(const CcView& v, const std::string& id)
{
    for (size_t i = 0; i < v.rows.size(); ++i)
        if (is_piece(v.rows[i]) && piece_id(v.rows[i].arg) == id) return static_cast<int>(i);
    return -1;
}
// The row of a piece on its own page, wherever the editor is now. `v`: that page.
int find_piece(const std::string& id, CcView& v)
{
    const uint32_t h = piece_hash(id);
    if (!h) return -1;
    const int k = wd_kind_of(h), at = k >= 0 ? wardrobe_page(k) : -1;
    if (at < 0 || !kind_ok(k)) return -1;
    const bool here = g_cc.page == P_WD - at && g_wd_sel[at] == k;
    if (here) {
        v = build_page(P_WD - at, k, k == K_TATTOO ? g_visit.zone : -1, g_cc.search);
        if (const int i = row_of_piece(v, id); i >= 0) return i;
    }
    if (k == K_TATTOO) g_visit.zone = -1;
    v = build_page(P_WD - at, k, -1, "");
    return row_of_piece(v, id);
}
bool hover_ok(int arg)  // tried on by resting on it; else only by a click
{
    const int k = wd_arg_kind(arg);
    if (k == 32 || (wd_stack(k) && k != 23 && !wd_additive(k))) return false;
    return !wd_arg_extra(arg) || !g_wd_extra[static_cast<size_t>(arg - WD_XARG)].model;
}
uint32_t portrait_key(const std::string& model) { return static_cast<uint32_t>(vise::game::model_hash64(model.c_str())); }
std::string portrait(uint32_t key)
{
    return key && !g_su_thumb_dir.empty() && tb_have(SU_TB_PORTRAIT, key) == 1 ? path_utf8(tb_path(SU_TB_PORTRAIT, key)) : std::string();
}
std::string picture(uint32_t key)
{
    if (!key || g_su_thumb_dir.empty() || !g_cfg.stock_cards) return {};  // (stock_cards: "Local item pictures")
    for (const uint32_t folder : {g_tbl.cur, static_cast<uint32_t>(tb_body())})
        if ((folder || !g_tbl.cur) && tb_have(folder, key) == 1) return path_utf8(tb_path(folder, key));
    return {};
}

// ---- readiness and the state ----
const char* ready_code()
{
    if (g_load_screen || g_load_now) return "game";
    if (!g_cc.loaded || !real_player_ptr() || !lookapi::story_who(g_cc_who) || g_cc_who != g_who_played) return "no_player";
    if (g_wd_unavailable) return "failed";
    if (!g_wd_slots_done || !wd_kits_ready() || !g_wd_extra_done) return "wardrobe";
    return "ok";
}
bool look_settled()
{
    return !lc_unconfirmed() && !full_pending(g_cc_who) && g_bc_want.load() == -1 && !(g_cc_who == PERSCHAR_JASON && ol_busy());
}
// The copy stands but the editor had to let go of it: a change now would go on the played one behind it, and be told as
// the player's own look. Nothing is taken, read or saved until the copy is gone or a new one is there.
bool copy_lost() { return g_doll.st == CcDoll::On && g_doll.who && !g_subj.on && !g_pe.on; }
int load_step() { return g_sul.on ? std::max(1, g_sul.step) : 0; }
const char* view_name()
{
    static const char* const N[] = {"face", "top", "body", "legs", "feet", "hands", "hat"};
    return g_ccam_behind ? "back" : g_ccam.view >= 0 && g_ccam.view < 7 ? N[g_ccam.view] : "free";
}
std::string shots_json();  // (below, with the pictures)
std::string look_mark();
// Modmee's own window is on the screen (plugin.cpp, own_window).
bool own_open() { return g_cc.open && !g_ed_on && !g_visit.on && g_cfg.own_panel; }
std::string mark_now();  // (the player's own while other people are on for their portraits)
// Where on the picture the chosen part of the body is (shares of its width and height): the window draws a line to it.
const char* part_bone()
{
    const std::string &p = g_visit.page, &k = g_visit.kind;
    const auto is = [&](std::initializer_list<const char*> of) { return std::any_of(of.begin(), of.end(), [&](const char* x) { return k == x; }); };
    if (p == "tattoo") return k == "head" ? "skel_head" : k == "arms" ? "skel_r_forearm" : k == "hands" ? "skel_r_hand" : k == "legs" ? "skel_r_calf" : k == "feet" ? "skel_r_foot" : "skel_spine3";
    if (is({"shoes", "socks"})) return "skel_r_foot";
    if (is({"pants", "shorts", "skirts", "leggings"})) return "skel_r_thigh";
    if (is({"watches", "bracelets", "rings", "gloves", "nails"})) return "skel_r_hand";
    if (is({"necklaces"})) return "skel_neck1";
    if (is({"hats", "helmets", "masks", "glasses", "headphones", "grills", "piercings"})) return "skel_head";
    if (p == "people" || p == "face" || (p == "hair" && k != "chest_hair") || p == "makeup") return "skel_head";
    return "skel_spine3";
}
bool part_at(double& x, double& y)
{
    if (!g_cv.on.load() || load_step()) return false;
    const uintptr_t pp = cc_doll_ptr() ? cc_doll_ptr() : player_ptr();
    StSkel s;
    if (!pp || !site_ok(S_BONE_ID_TO_IDX) || !site_ok(S_SKEL_WORLD_POS) || !st_open(pp, s)) return false;
    const int b = un_bone_idx(s.obj, st_bone_id(part_bone()));
    StV4 w;
    if (b < 0 || !st_world_pos(s.obj, b, w)) return false;
    View v;
    v.target[0] = g_cv.tx, v.target[1] = g_cv.ty, v.target[2] = g_cv.tz;
    v.head = g_cv.head, v.pitch = g_cv.pitch, v.dist = g_cv.dist, v.side = g_cv.side, v.fov = g_cv.fov;
    const float at[3] = {w.x, w.y, w.z};
    return on_picture(v, g_ccui.aspect.load(), at, x, y);
}
// The points on the body (creator.inc CG_REGIONS), on the page "body": where each is on the picture and the sliders a
// pull of it moves: sideways, up and down. Another pull of the same point (its "more") moves the other two.
std::string control_id(uint32_t more, uint32_t less)
{
    if (!more || !cg_has(more)) return {};
    char b[24];
    snprintf(b, sizeof b, less ? "s:body.p%08x" : "s:body.c%08x", more);
    return b;
}
std::string points_json()
{
    std::vector<std::string> out;
    CgPub p;
    {
        std::lock_guard<std::mutex> lk(g_ccui.mx);
        p = g_ccui.grab;
    }
    for (int k = 0; p.on && k < p.n && k < g_cg_shown; ++k) {
        if (!p.ok[k] || p.x[k] < 0 || p.x[k] > 1 || p.y[k] < 0 || p.y[k] > 1) continue;
        const CgRegion& g = CG_REGIONS[g_cg_map[k]];
        Object o;
        o.str("id", "g:" + std::to_string(g_cg_map[k])).str("part", slug(g.name));
        put_title(o, "title", "local", g.name);
        o.real("x", std::round(p.x[k] * 200) / 200).real("y", std::round(p.y[k] * 200) / 200);
        o.str("side", control_id(g.hm, g.hl)).str("up", control_id(g.vm, g.vl)).str("side2", control_id(g.am, g.al)).str("up2", control_id(g.bm, g.bl));
        out.push_back(o.done());
    }
    return array(out);
}
void refresh_state()
{
    const char* ready = ready_code();
    {  // did any list change
        static uint64_t was = 0;
        uint64_t s = 1469598103934665603ull;
        const auto mix = [&](uint64_t x) { s = (s ^ x) * 1099511628211ull; };
        mix(g_wd_gen), mix(g_cc_who), mix(static_cast<uint64_t>(cc_look_now() + 9)), mix(g_wear_cross), mix(g_wd_extra_done);
        mix(g_fit.size()), mix(static_cast<uint64_t>(wd_body_sex())), mix(ready[0]), mix(g_visit.on), mix(load_step() != 0);
        for (const auto& t : g_cc_hair.t) mix(t.on);
        if (!g_sup.active())
            for (const Item& i : g_wd_seen) mix(static_cast<uint64_t>(i.h) << 32 | i.v);
        if (!g_sup.active() && s != was) was = s, ++g_lists;
    }
    Object o;
    o.num("v", 1).str("engine", "linkoarts-editor").str("modmee", CORE_VERSION).str("ready", ready);
    if (!strcmp(ready, "wardrobe")) o.num("ready_done", static_cast<long long>(g_wd_read)).num("ready_all", static_cast<long long>(std::size(wd::PIECES)));
    const bool own = own_open();  // what is made in Modmee's own window is kept like what is made in ours: the mod reads the same words
    o.yes("open", own || (g_cc.open && g_visit.on));
    if (own) o.yes("own", true).yes("busy", g_sup.active() || g_ed_people || g_pe.on || !look_settled() || wd_copy_asking()).str("look", g_cc.cmp ? "" : mark_now());
    o.str("who", g_cc_who == PERSCHAR_LUCIA ? "lucia" : g_cc_who == PERSCHAR_JASON ? "jason" : "");
    const int body = wd_body_sex();
    o.str("body", body == 1 ? "female" : body == 2 ? "male" : "");
    if (g_visit.on) {
        o.num("load", load_step()).str("page", g_visit.page).str("kind", g_visit.kind);
        o.yes("busy", g_job.kind != Job::None || g_visit.dress > 0 || g_ed_people || g_swapped || copy_lost() || !look_settled() || wd_copy_asking());
        o.str("trying", g_sup.active() && wd_arg_ok(g_sup.piece) ? piece_id(g_sup.piece) : "");
        o.num("undo", static_cast<long long>(g_cc_undo.size())).num("redo", static_cast<long long>(g_cc_redo.size()));
        if (!g_not_loaded.empty()) o.str("not_loaded", g_not_loaded);
        o.yes("compare", g_cc.cmp);
        o.str("look", g_cc.cmp ? "" : mark_now());  // another number: the look was changed, its text is worth reading
        o.raw("cam", Object().str("view", view_name()).real("turn", std::round(std::remainder(g_ccam.head - 180.f, 360.f)))
                         .real("tilt", std::round(g_ccam.pitch)).real("dist", std::round(g_ccam.dist * 100.f) / 100.f).done());
    }
    if (double x, y; g_visit.on && part_at(x, y)) o.raw("at", Object().real("x", std::round(x * 100) / 100).real("y", std::round(y * 100) / 100).done());
    if (g_visit.on && g_visit.page == "body" && !g_cc.cmp) o.raw("points", points_json());
    o.raw("shots", shots_json());
    o.num("pics", g_tb_gen).num("lists", g_lists).str("code", g_code);
    const std::string s = o.done();
    std::lock_guard<std::mutex> lock(g_state_mx);
    static std::string was;
    if (s == was) return;
    was = s;
    const uint32_t rev = g_rev.load() + 1;
    g_state = "{\"rev\":" + std::to_string(rev) + "," + s.substr(1);
    g_rev.store(rev);
}

// A visit lives while its window does: by the window's own commands and by revision(), which it reads every frame. Another
// asker (the multiplayer mod: "from":"mod", and state() without revision()) does not keep a visit whose window is gone.
int32_t __cdecl api_call(const char* json, uint32_t len)
{
    if (!json || std::string_view(json, len).find("\"from\":\"mod\"") == std::string_view::npos) g_called = true;
    return g_desk.push(json, len);
}
int32_t __cdecl api_poll(int32_t ticket, char* out, uint32_t cap, uint32_t* len) { return g_desk.poll(ticket, out, cap, len); }
int32_t __cdecl api_state(char* out, uint32_t cap, uint32_t* len)
{
    std::lock_guard<std::mutex> lock(g_state_mx);
    if (len) *len = static_cast<uint32_t>(g_state.size());
    if (!out || cap < g_state.size()) return -2;
    memcpy(out, g_state.data(), g_state.size());
    return 1;
}
uint32_t __cdecl api_revision() { g_called = true; return g_rev.load(); }
const Table g_table{MAGIC, VERSION, sizeof(Table), &api_call, &api_poll, &api_state, &api_revision};

// ---- undo: what is one deed for the player is one step ----
void one_step(size_t before)  // every step made since `before` steps becomes the first of them
{
    if (g_cc_undo.size() > before + 1) g_cc_undo.erase(g_cc_undo.begin() + static_cast<std::ptrdiff_t>(before) + 1, g_cc_undo.end());
    g_cc_undo_key = 0;
}
void new_step()  // the look and everything on it, as it is now
{
    if (g_cc_undo.size() >= 60) g_cc_undo.erase(g_cc_undo.begin());
    g_cc_undo.push_back(cc_snap_take());
    full_snapshot(g_cc_undo.back());
    g_cc_redo.clear();
    g_cc_undo_key = 0;
}

// ---- what other players cannot see: offered and kept, with "only_me" said ----
bool face_net(int c) { return FS_CTLS[c].mesh < 0 && !FS_CTLS[c].toggle; }
// Settings no window offers (docs/settings.tsv says why) do not come along with a person or an old look either.
void not_offered_clean()
{
    bool any = false;
    for (int c = 0; c < JG_HEIGHT; ++c)
        if (g_jg_v[c] != JG_CTLS[c].def) g_jg_v[c] = JG_CTLS[c].def, any = true;
    if (any) g_jg_dirty = true, cc_touch();
}

namespace straight = modmee::straight;
// ---- a calm pose, the head and the eyes straight ahead (a face that looks away cannot be set up) ----
float g_head_pitch = 0;
struct Hold {
    uintptr_t actor = 0;
    uint32_t set = 0;            // the clothes it was taken in (shoes stand otherwise)
    double since = 0, at = 0;    // waiting since; the last step
    int step = 0;                // 0 not held, 1 held, 2 the head is turned, 3 the eyes too
} g_hold;
bool bone_look(const StSkel& s, const char* name, float facing, int& bone, straight::Quat& world, straight::Head& h)
{
    bone = un_bone_idx(s.obj, st_bone_id(name));
    StV4 w{};
    if (bone < 0 || !st_world_rot(s.obj, bone, w)) return false;
    world = {w.x, w.y, w.z, w.w};
    h = straight::read(world, facing);
    return h.ok;
}
bool bone_ahead(const StSkel& s, const char* name, float facing, float pitch)
{
    int bone = -1;
    straight::Quat world, local, now;
    straight::Head h;
    if (!bone_look(s, name, facing, bone, world, h) || !editor_pose::held_bone(bone, now, false)) return false;
    logf("editor pose: %s stands %.0f degrees to the left, %.0f up, %.0f to the side", name, h.yaw, h.pitch, h.roll);
    return straight::ahead(straight::mul(world, straight::back(now)), h, facing, pitch, local) && editor_pose::held_bone(bone, local, true);
}
void pose_tick()
{
    const uintptr_t p = g_visit.on && g_visit.page != "walk" ? cc_pose_target() : 0;
    StSkel s;
    float em[8] = {};
    if (!p || !site_ok(S_BONE_ID_TO_IDX) || !site_ok(S_SKEL_WORLD_POS) || !site_ok(S_SKEL_WORLD_ROT) || !st_open(p, s) || !s.emtx ||
        !safe_read(s.emtx, em, sizeof em)) {
        if (g_hold.step) editor_pose::stop();
        g_hold = Hold{};
        return;
    }
    if (p != g_hold.actor || g_wd_gen != g_hold.set || !look_settled() || wd_copy_asking()) {
        if (g_hold.step) editor_pose::stop();
        g_hold = Hold{p, g_wd_gen, g_now, g_now, 0};
        return;
    }
    // Of itself the character crosses the arms, scratches, looks about: none of it on the editor's own copy.
    static vise::NativeHandle quiet{};
    if (p == g_subj.ptr && !same_h(quiet, g_subj.h)) {
        vise::NativeCall nc{};
        nc.push_handle(g_subj.h);
        nc.push_bool(false);
        const bool ok = call(0x66DA58F19C8C2ECBULL, nc);  // PED::SET_PED_CAN_PLAY_AMBIENT_ANIMS
        logf("editor pose: the copy stands without movements of its own%s", ok ? "" : " - the game did not take it");
        quiet = g_subj.h;
    }
    if (g_hold.step && editor_pose::apart()) {
        logf("editor pose: the game moved the arms away from the held pose, held anew");
        editor_pose::stop();
        g_hold = Hold{p, g_wd_gen, g_now, g_now, 0};
        return;
    }
    const float facing = std::atan2(em[1], em[0]) + 1.5707963f;
    if (!editor_pose::active.load()) {
        g_hold.step = 0;
        if (g_now - g_hold.since < 0.8) return;
        int bone = -1;
        straight::Quat q;
        straight::Head h;
        const bool seen = bone_look(s, "skel_head", facing, bone, q, h);
        const auto height = [&](const char* n, float& z) {
            StV4 w;
            const int b = un_bone_idx(s.obj, st_bone_id(n));
            return b >= 0 && st_world_pos(s.obj, b, w) && (z = w.z, std::isfinite(z));
        };
        float hip = 0, l = 0, r = 0;
        const bool arms = height("skel_pelvis", hip) && height("skel_l_hand", l) && height("skel_r_hand", r) && std::max(l, r) < hip + 0.03f;
        const bool calm = seen && arms && std::fabs(h.yaw) < 25 && std::fabs(h.pitch - g_head_pitch) < 25 && std::fabs(h.roll) < 15;
        if (!calm && (!seen || !arms || g_now - g_hold.since < 8.0)) return;  // the next moment is a better one
        g_hold.since = g_hold.at = g_now;
        if (editor_pose::start(p)) g_hold.step = 1;
        return;
    }
    if (g_hold.step < 1 || g_hold.step > 2 || g_now - g_hold.at < 0.15) return;
    g_hold.at = g_now;
    if (g_hold.step == 1)
        bone_ahead(s, "skel_head", facing, g_head_pitch);
    else
        for (const char* eye : {"fb_l_eyeball", "fb_r_eyeball"}) bone_ahead(s, eye, facing, 0);
    ++g_hold.step;
}

// ---- ready people ----
void fit_read()
{
    if (g_fit_read) return;
    g_fit_read = true;
    std::string t;
    lookapi::read_all(lookapi::scratch(L"linkoarts_people.txt"), t);
    for (size_t a = 0; a < t.size();) {
        size_t b = t.find('\n', a);
        if (b == std::string::npos) b = t.size();
        const std::string line = t.substr(a, b - a);
        if (const auto sp = line.find(' '); sp != std::string::npos) g_fit[line.substr(0, sp)] = line.substr(sp + 1);
        a = b + 1;
    }
}
void fit_note(const std::string& who, const char* fit)
{
    fit_read();
    if (g_fit[who] == fit) return;
    g_fit[who] = fit;
    ++g_lists;
    std::string t;
    for (const auto& [n, f] : g_fit) t += n + " " + f + "\n";
    lookapi::write_all(lookapi::scratch(L"linkoarts_people.txt"), t);
}
std::string fit_of(const std::string& name)
{
    fit_read();
    const auto it = g_fit.find((g_cc_who == PERSCHAR_JASON ? "j:" : "l:") + name);
    return it == g_fit.end() ? "new" : it->second;
}
// The game's crowd has dancers with next to nothing on: never offered, whoever asks.
bool undressed(const std::string& model)
{
    for (const char* w : {"dancer", "stripper", "nude", "naked", "topless"})
        if (model.find(w) != std::string::npos) return true;
    return false;
}
// A service gives its uniform itself: nobody walks out of the editor in one.
bool service(const std::string& model)
{
    for (const char* w : {"cop", "police", "sheriff", "swat", "trooper", "ranger", "army", "soldier", "marine", "paramedic", "medic", "ems", "fire", "guard", "prison", "inmate", "coastg"})
        if (const size_t at = model.find(w); at != std::string::npos && (at == 0 || model[at - 1] == '_')) return true;
    return false;
}
// Whose clothes are a uniform nobody else may wear: the police, the medics, the firemen, the coast guard.
bool uniform_of(const std::string& model)
{
    for (const char* w : {"cop", "police", "sheriff", "swat", "trooper", "paramedic", "medic", "ems", "firefighter", "fireman", "coastg"})
        if (const size_t at = model.find(w); at != std::string::npos && (at == 0 || !isalpha(static_cast<unsigned char>(model[at - 1])) || (*w == 's' && w[1] == 'w'))) return true;
    return false;
}
// `all`: everyone the engine can put on, not only the ordinary people the first page begins with
std::vector<int> people_for_us(bool all = false)
{
    std::vector<int> out;
    cc_people_hashes();  // (the list is read here)
    const int body = g_cc_who == PERSCHAR_LUCIA ? 1 : 2;  // a look of the other sex does not sit on this one
    const auto& only = g_visit.rules.people;
    word("");  // (the names are read)
    const auto add = [&](int i) {
        const auto& name = g_people[static_cast<size_t>(i)].first;
        if (undressed(name) || service(name)) return;
        if (cc_sex(name, cc_tag(name)) == body && fit_of(name) != "seam") out.push_back(i);
    };
    if (!only.empty()) {  // the order it was asked in
        for (const auto& id : only)
            for (size_t i = 0; i < g_people.size(); ++i)
                if (id == "m:" + g_people[i].first) { add(static_cast<int>(i)); break; }
    } else
        for (size_t i = 0; i < g_people.size(); ++i)  // nobody said whom: the people looked at one by one (tools/ru/people.tsv)
            if (!g_words.any || word("m|" + g_people[i].first)) add(static_cast<int>(i));
    if (all) {  // the chosen ones first, then the rest
        const std::unordered_set<int> had(out.begin(), out.end());
        for (size_t i = 0; i < g_people.size(); ++i)
            if (!had.count(static_cast<int>(i))) add(static_cast<int>(i));
    }
    return out;
}
int person_of(const std::string& id)
{
    for (int i : people_for_us(true))
        if (id == "m:" + g_people[static_cast<size_t>(i)].first) return i;
    return -1;
}
// The person is on: is it a whole body, with the parts that person has. "" or why not.
std::string look_fault(int person)
{
    const auto worn = exists(g_subj.h) ? capture(g_subj.h) : capture(real_player_ped());
    if (worn.empty()) return {};  // could not be read: nothing known against it
    const auto& source = g_cc_who == PERSCHAR_JASON ? g_ol.items : g_src_items;
    if (person >= 0 && cc_look_now() != person) return "another look is on";
    if (story_body::bodyless(g_cc_who, worn)) return "no head, torso or legs";
    if (cc_look_now() == -1 || source.empty()) return {};
    int have = 0;
    for (const uint32_t place : {story_body::head, story_body::upper, story_body::lower})
        have += std::any_of(source.begin(), source.end(), [&](const Item& i) { return story_body::model_slot(i.h) == place; });
    if (have && have < 3) return "that person has no " + std::string(have == 2 ? "whole body" : "body") + " of their own";
    if (!story_body::retains_model(source, worn)) return "a body part of that person did not go on";
    return {};
}

// ---- sliders ----
struct Slider {
    std::string id, part, label;
    CcRow row;
    double lo = 0, hi = 1, def = 0;
    const char* unit = "";
    bool net = true;
    int page = 0;
};
bool slider_from(const CcRow& r, int page, const std::string& ours, Slider& s)
{
    if (r.kind != 1 || r.rest) return false;
    const int c = r.arg;
    char b[24];
    s.row = r, s.page = page, s.label = r.text;
    switch (r.act) {
    case A_FS:
        if (ours != "face" || c < 0 || c >= FS_N || FS_CTLS[c].toggle) return false;
        s.id = std::string("s:face.") + FS_CTLS[c].key;
        s.part = slug(FS_CTLS[c].sect);
        s.lo = FS_CTLS[c].lo, s.hi = FS_CTLS[c].hi;
        s.unit = cc_fs_scale(c) ? "%" : "m";
        s.net = face_net(c);
        return true;
    case A_SIZE:
        if (ours != "body") return false;
        s.id = "s:body.size", s.part = "whole", s.lo = cc_size_floor(), s.hi = CC_MAX_SIZE, s.unit = "x";
        s.def = s.lo + std::max(0.f, r.base) * (s.hi - s.lo);
        return true;
    case A_FAT:
    case A_MUSCLE:
        if (ours != "body") return false;
        s.id = r.act == A_FAT ? "s:body.fat" : "s:body.muscle", s.part = "whole";
        s.lo = CC_MACRO_LO[r.act - A_FAT], s.hi = CC_MACRO_HI[r.act - A_FAT];
        return true;
    case A_PAIR:
    case A_CTL: {
        if (ours != "body" || page < 0 || page >= static_cast<int>(g_cc_groups.size())) return false;
        s.part = slug(g_cc_groups[static_cast<size_t>(page)].c_str());
        if (r.act == A_PAIR) {
            if (c < 0 || c >= static_cast<int>(std::size(CC_PAIRS))) return false;
            float lo = 0, hi = 0;
            cg_pair_range(CC_PAIRS[c].m, CC_PAIRS[c].l, lo, hi);
            snprintf(b, sizeof b, "s:body.p%08x", CC_PAIRS[c].m);
            s.lo = lo, s.hi = hi;
        } else {
            if (c < 0 || c >= static_cast<int>(g_cc_ctls.size())) return false;
            const uint32_t id = g_cc_ctls[static_cast<size_t>(c)].id;  // only one with a name a person can read
            if (std::none_of(std::begin(CC_NAMES), std::end(CC_NAMES), [&](const CcName& x) { return x.id == id; })) return false;
            snprintf(b, sizeof b, "s:body.c%08x", g_cc_ctls[static_cast<size_t>(c)].id);
            s.lo = CC_MIN_CTL, s.hi = CC_MAX_CTL;
            s.def = s.lo + std::max(0.f, r.base) * (s.hi - s.lo);
        }
        s.id = b;
        return true;
    }
    case A_SKIN:
    case A_WARMTH:
        if (ours != "skin") return false;
        s.id = r.act == A_SKIN ? "s:skin.tone" : "s:skin.warm", s.part = "skin", s.lo = -100, s.hi = 100, s.unit = "%";
        return true;
    case regional_ui::adjust:  // all of the fat or of the muscle moved from where each part is
        if (ours != "body" || c < 0 || c > 1) return false;
        s.id = c ? "s:body.more_muscle" : "s:body.more_fat", s.part = "whole", s.lo = -1, s.hi = 1;
        return true;
    case A_FINISH: {
        if (c < 0 || c >= finish::Count || ours != (c < finish::Fit ? "body" : c == finish::Fit ? "fit" : "skin")) return false;
        static const char* const K[] = {"waist", "hip_l", "hip_r", "thigh_l", "thigh_r", "calf_l", "calf_r", "chest_l", "chest_r", "follow",
                                        "definition", "stretch", "cellulite", "tan", "match"};
        static_assert(std::size(K) == finish::Count);
        s.id = "s:" + ours + ".f_" + K[c], s.part = c < finish::Fit ? "bones" : c == finish::Fit ? "fit" : "surface";
        s.lo = finish::low(c), s.hi = finish::high(c, g_cc_who == PERSCHAR_JASON), s.def = finish::normal(c);
        s.unit = c == finish::Tier ? "step" : "%", s.net = false;
        return true;
    }
    case A_CF:
        if (c < 0 || c >= CF_N || ours != (c < CF_AXIAL ? "fit" : "body")) return false;
        s.id = "s:" + ours + (c < CF_AXIAL ? "." : ".b_") + CF_CTLS[c].key, s.part = c < CF_AXIAL ? "fit" : "bones";
        s.lo = CF_CTLS[c].lo, s.hi = FIT_HI, s.unit = "cm", s.net = false;
        return true;
    case A_JG:
        if (ours != "body" || c != JG_HEIGHT) return false;
        s.id = "s:body.rear_height", s.part = "bones", s.lo = JG_CTLS[c].lo, s.hi = JG_CTLS[c].hi, s.def = JG_CTLS[c].def, s.unit = "mm", s.net = false;
        return true;
    case A_WET:
        if (ours != "skin") return false;
        s.id = "s:skin.wet", s.part = "skin", s.lo = 0, s.hi = 100, s.unit = "%", s.net = false;
        return true;
    default:
        return false;
    }
}
std::vector<int> slider_pages(const std::string& ours)
{
    if (ours == "face") return {P_FACE};
    if (ours == "skin") return {P_BODY};
    if (ours == "fit") return {P_BODY, P_EXTRA};
    if (ours == "hair") return {};
    std::vector<int> p{P_BODY, P_EXTRA};
    for (size_t i = 0; i < g_cc_groups.size(); ++i)
        if (g_cc_groups[i] != CC_UNNAMED) p.push_back(static_cast<int>(i));
    return p;
}
std::vector<Slider> sliders_of(const std::string& ours, int only = 1 << 30)
{
    std::vector<Slider> out;
    for (int pg : slider_pages(ours)) {
        if (only != 1 << 30 && pg != only) continue;
        const CcView v = peek_page(pg, -1, -1, "");
        for (const auto& r : v.rows) {
            Slider s;
            if (!slider_from(r, pg, ours, s)) continue;
            g_slider_page[s.id] = pg;
            out.push_back(std::move(s));
        }
    }
    const auto own_row = [&](Slider& s, int act, int arg, double v, bool changed) {
        s.row.kind = 1, s.row.act = act, s.row.arg = arg, s.row.changed = changed, s.row.frac = static_cast<float>(share(v, s.lo, s.hi));
    };
    if (ours == "hair") {
        Slider s;
        s.id = "s:hair.streaks", s.part = "hair", s.label = "Streaks", s.unit = "%", s.lo = 0, s.hi = 100, s.net = true, s.page = P_WD;
        own_row(s, A_HC, 6, g_cc_hair.t[0].streak, g_cc_hair.t[0].streak != 0);
        out.push_back(std::move(s));
    }
    return out;
}
// A row is worked where it lives: some of the editor's own checks ask which page is open or which piece is chosen.
void put_row(const Slider& s, bool have, float frac, bool reset)
{
    const int was = g_cc.page;
    if (s.row.act == A_FINISH || s.row.act == regional_ui::adjust) g_cc.page = P_BODY;
    cc_set_row(s.row, have, frac, 0, reset);
    g_cc.page = was;
}
bool slider_find(const std::string& id, Slider& s)
{
    const std::string ours = id.rfind("s:face.", 0) == 0 ? "face" : id.rfind("s:skin.", 0) == 0 ? "skin" : id.rfind("s:body.", 0) == 0 ? "body"
                             : id.rfind("s:fit.", 0) == 0 ? "fit" : id.rfind("s:hair.", 0) == 0 ? "hair" : "";
    if (ours.empty() || !g_visit.rules.page(ours)) return false;
    const auto known = g_slider_page.find(id);
    for (auto& x : sliders_of(ours, known != g_slider_page.end() ? known->second : 1 << 30))
        if (x.id == id) { s = std::move(x); return true; }
    return false;
}
int marks_zone(const std::string& id)
{
    return id == "s:skin.marks_face" ? 0 : id == "s:skin.marks_body" ? 1 : id == "s:skin.marks_legs" ? 2 : -1;
}
void marks_set(int zone, bool on)
{
    const int was = g_cc_marks, now = on ? was & ~(1 << zone) : was | 1 << zone;
    if (was == now) return;
    CcRow r;
    r.kind = 7, r.act = A_MARKS, r.arg = zone;
    cc_press(r, on ? 0 : 1);
}

// ---- the commands ----
using Fields = Json;

// ---- own colours: a worn piece's dye, the iris ----
int hsv_of(const Fields& j, char what)
{
    const char key[2] = {what, 0};
    return std::clamp(static_cast<int>(std::lround(j.num(key))), 0, what == 'h' ? 359 : 100);
}
int rgb_of(const Fields& j)
{
    const auto c = su_hsv(static_cast<float>(hsv_of(j, 'h')), static_cast<float>(hsv_of(j, 's')) / 100, static_cast<float>(hsv_of(j, 'v')) / 100);
    const auto b = [](float x) { return static_cast<int>(std::lround(std::clamp(x, 0.f, 1.f) * 255)); };
    return b(c.r) << 16 | b(c.g) << 8 | b(c.b);
}
// The worn pieces of a kind whose material has a colour of its own (garment_rgb.inc): a set of the shop can be several.
std::vector<const clothing_rgb::Snapshot*> dyeable(int kind)
{
    std::vector<const clothing_rgb::Snapshot*> out;
    if (clothing_rgb::fault) return out;
    const WearSet& w = g_sup.active() ? g_sup.saved : wd_cur();
    const auto& on = w.has(kind) ? w.kinds.at(kind) : g_wd_seen;
    for (const auto& s : clothing_rgb::worn) {
        bool ours = wd_kind_of(s.g.item) == kind;
        for (const Item& i : on) {
            if (ours) break;
            const auto* p = wd_find(i.h);
            const size_t n = p ? static_cast<size_t>(p - wd::PIECES) : ~size_t(0);
            ours = p && p->cat == kind && n < g_wd_kits.size() &&
                   std::any_of(g_wd_kits[n].items.begin(), g_wd_kits[n].items.end(), [&](uint32_t h) { return h == s.g.item; });
        }
        if (ours && clothing_rgb::uniqueMatch(clothing_rgb::worn, s)) out.push_back(&s);
    }
    return out;
}
const ownlook::Dye* dye_of(const clothing_rgb::Snapshot& s)
{
    for (const auto& d : ownlook::dyes(g_cc_who))
        if (d.item == s.g.item && d.place == s.g.place) return &d;
    return nullptr;
}
void dye_set(int kind, int rgb)
{
    for (const auto* s : dyeable(kind)) ownlook::dye_put(g_cc_who, s->g.item, s->g.place, rgb);
    cc_touch();
}
void iris_set(int rgb)
{
    ownlook::iris_put(g_cc_who, rgb);
    cc_touch();
}
std::string colour_json(bool on, int rgb, bool only_me)
{
    material_rgb::Colour c;
    c.read(rgb < 0 ? 0x808080 : rgb);
    return Object().yes("on", on).num("h", c.h).num("s", c.s).num("v", c.v).yes("only_me", only_me).done();
}

std::string op_pages()
{
    std::vector<std::string> out;
    const WearSet& worn = g_sup.active() ? g_sup.saved : wd_cur();
    for (const auto& p : PAGES) {
        if (!g_visit.rules.page(p.id)) continue;
        Object o;
        o.str("id", p.id);
        bool changed = false;
        if (cc_is_wd(p.page)) {
            const int at = cc_wd_index(p.page);
            std::vector<std::string> kinds;
            if (at == 2) {
                for (const char* z : ZONES) kinds.push_back(Object().str("id", z).num("n", -1).done());
                changed = worn.has(K_TATTOO);
            } else {
                const auto ks = wd_page_kinds(at, wd_ui_sex());
                const bool there = g_wd_extra_done;
                for (size_t i = 0; i < ks.size(); ++i) {
                    if (!kind_ok(ks[i])) continue;
                    const bool ch = worn.has(ks[i]) || hc_kind_on(ks[i]);
                    changed = changed || ch;
                    kinds.push_back(Object().str("id", kind_id(ks[i])).num("n", there ? offered_count(ks[i]) : -1).yes("changed", ch).done());
                }
            }
            if (kinds.empty()) continue;
            o.raw("kinds", array(kinds));
            if (at == 0) {
                Object colours;
                static const char* const T[] = {"hair", "beard"};  // the eyebrows and the chest hair share the beard's
                for (int t = 0; t < 2; ++t)
                    colours.raw(T[t], Object().yes("on", g_cc_hair.t[t].on).num("h", g_cc_hair.t[t].h).num("s", g_cc_hair.t[t].s).num("v", g_cc_hair.t[t].v).yes("only_me", false).done());
                if (const auto& c = g_cc_hair.t[0]; c.on) colours.raw("hair_tips", Object().yes("on", c.tip).num("h", c.th).num("s", c.ts).num("v", c.tv).yes("only_me", false).done());
                o.raw("colours", colours.done());
            } else if (at == 3 || at == 4) {  // a kind is there while what is worn of it can be dyed
                Object colours;
                for (int k : wd_page_kinds(at, wd_ui_sex()))
                    if (const auto s = dyeable(k); !s.empty() && kind_ok(k)) {
                        const auto* d = dye_of(*s.front());
                        colours.raw(kind_id(k).c_str(), colour_json(d != nullptr, d ? static_cast<int>(d->rgb) : clothing_rgb::baseColour(*s.front()), true));
                    }
                o.raw("colours", colours.done());
            }
        } else if (p.page == P_PEOPLE)
            changed = cc_look_now() != -1, o.num("n", static_cast<long long>(people_for_us().size()));
        else if (p.page == P_FACE) {
            const int iris = ownlook::iris_of(g_cc_who);
            changed = iris >= 0 || std::any_of(g_fs_v, g_fs_v + FS_N, [](float x) { return x != 0; });
            if (g_cc_who == g_who_played) o.raw("colours", Object().raw("iris", colour_json(iris >= 0, iris < 0 ? iris_live::DEFAULT_RGB : iris, true)).done());
        } else if (!strcmp(p.id, "fit"))
            changed = g_finish.v[finish::Fit] != finish::normal(finish::Fit) || std::any_of(g_cf_v, g_cf_v + CF_AXIAL, [](float x) { return x != 0; });
        else if (!strcmp(p.id, "walk"))
            changed = g_walk_pick.rfind("walkstyle 0", 0) != 0;
        else if (!strcmp(p.id, "skin"))
            changed = g_cc_skin || g_cc_warmth || g_cc_marks;
        else
            changed = g_cc_size > 0 || !g_cc_over.empty();
        out.push_back(o.yes("changed", changed).done());
    }
    return Object().yes("ok", true).raw("pages", array(out)).done();
}
std::string op_people(const Fields& j)
{
    const std::string low = lower_utf8(j.str("q"));
    static const char* const AGE[] = {"", "young", "middle", "older"};
    static const char* const TONE[] = {"", "white", "latin", "black", "east_asian", "middle_eastern", "south_asian"};
    std::vector<int> all;
    for (int i : people_for_us(j.yes("all")))
        if (low.empty() || found_in(person_local(i) + " " + g_people[static_cast<size_t>(i)].second, low)) all.push_back(i);
    const int from = std::max(0, static_cast<int>(j.num("from"))), count = std::clamp(static_cast<int>(j.num("count", 60)), 1, 400);
    const int on = cc_look_now();
    long long on_at = -1;
    std::vector<std::string> out;
    for (size_t n = 0; n < all.size(); ++n) {
        const auto& p = g_people[static_cast<size_t>(all[n])];
        if (all[n] == on) on_at = static_cast<long long>(n);
        if (static_cast<int>(n) < from || static_cast<int>(n) >= from + count) continue;
        Object o;
        o.str("id", "m:" + p.first);
        o.str("title", p.second);
        if (const auto w = person_local(all[n]); !w.empty()) o.str("local", w);
        o.str("sex", g_cc_who == PERSCHAR_LUCIA ? "female" : "male");
        if (const PTag* t = cc_tag(p.first))
            o.str("age", t->age < std::size(AGE) ? AGE[t->age] : "").str("tone", t->skin < std::size(TONE) ? TONE[t->skin] : "");
        out.push_back(o.yes("on", all[n] == on).str("fit", fit_of(p.first)).str("pic", portrait(portrait_key(p.first))).done());
    }
    Object r;
    r.yes("ok", true).num("total", static_cast<long long>(all.size())).num("on_at", on_at);
    if (g_visit.rules.own) r.yes("own", true).yes("own_on", on == -1);
    return r.raw("items", array(out)).done();
}
// The walks: the character's own, the game's styles, a person's. A walk is seen in the world, once the window is closed.
std::string walk_id(const walk::Pick& k)
{
    char b[40];
    if (!k.kind) return "k:own";
    snprintf(b, sizeof b, k.kind == 1 ? "k:m%016llx" : "k:s%08llx", static_cast<unsigned long long>(k.kind == 1 ? k.model : k.style));
    return b;
}
std::string op_walks(const Fields& j)
{
    const std::string low = lower_utf8(j.str("q")), now = walk_id(walk::pick());
    std::vector<std::string> all;
    const auto add = [&](const std::string& id, const std::string& title, const std::string& local) {
        if (!low.empty() && !found_in(local + " " + title, low)) return;
        Object o;
        o.str("id", id).str("title", title);
        if (!local.empty()) o.str("local", local);
        all.push_back(o.yes("on", id == now).yes("only_me", true).done());
    };
    const std::string* own = shown("Own walk");
    const std::string* style = shown("Walk");
    add("k:own", "Own walk", own ? *own : "");
    const auto& st = walk::styles();
    for (size_t i = 0; i < st.size(); ++i) {
        char b[24];
        snprintf(b, sizeof b, "k:s%08x", st[i]);
        add(b, "Walk " + std::to_string(i + 1), style ? *style + " \xE2\x84\x96" + std::to_string(i + 1) : "");
    }
    for (int i : people_for_us()) {
        char b[32];
        snprintf(b, sizeof b, "k:m%016llx", static_cast<unsigned long long>(vise::game::model_hash64(g_people[static_cast<size_t>(i)].first.c_str())));
        add(b, g_people[static_cast<size_t>(i)].second, person_local(i));
    }
    const size_t from = static_cast<size_t>(std::max(0, static_cast<int>(j.num("from")))), count = static_cast<size_t>(std::clamp(static_cast<int>(j.num("count", 60)), 1, 400));
    std::vector<std::string> out;
    for (size_t i = from; i < all.size() && i < from + count; ++i) out.push_back(all[i]);
    return Object().yes("ok", true).str("page", "walk").num("total", static_cast<long long>(all.size())).raw("items", array(out)).done();
}
std::string op_keep_walk(const std::string& id)
{
    if (!g_visit.rules.page("walk")) return fail("denied");
    if (id == "k:own") return walk_own_press(), g_cc_undo_key = 0, fine();
    walk::Pick k;
    std::string why = "gone";
    if (id.rfind("k:s", 0) == 0) {
        const auto& st = walk::styles();
        for (size_t i = 0; i < st.size(); ++i)
            if (id == id_hex("k:s", st[i])) why = walk::pick_of(walk::A_DATA, static_cast<int>(i), k);
    } else
        for (int i : people_for_us()) {
            char b[32];
            snprintf(b, sizeof b, "k:m%016llx", static_cast<unsigned long long>(vise::game::model_hash64(g_people[static_cast<size_t>(i)].first.c_str())));
            if (id == b) why = walk::pick_of(walk::A_PERSON, i, k);
        }
    if (!why.empty()) return fail(why == "gone" ? "gone" : "not_fit");
    walk::choose(k, true, "a walk");
    g_cc_undo_key = 0;
    return fine();
}
struct Card {
    size_t first = 0, count = 0;
};
// The colour a card shows: the one worn, else the first.
size_t shown_of(const CcView& v, const Card& c)
{
    for (size_t i = c.first; i < c.first + c.count; ++i)
        if (v.rows[i].on) return i;
    return c.first;
}
std::vector<Card> cards_of(const CcView& v, const std::string& low)
{
    std::vector<Card> out;
    for (size_t i = 0; i < v.rows.size(); ++i) {
        const CcRow& r = v.rows[i];
        if (!is_piece(r)) continue;
        if (r.pic == 51 && !out.empty() && out.back().first + out.back().count == i) {
            ++out.back().count;
            continue;
        }
        out.push_back({i, 1});
    }
    if (!low.empty())
        std::erase_if(out, [&](const Card& c) {  // one of its colours is enough
            for (size_t i = c.first; i < c.first + c.count; ++i)
                if (piece_found(v.rows[i].arg, low)) return false;
            return true;
        });
    return out;
}
std::string rgb_hex(const SuCol& c)
{
    const auto b = [](float x) { return static_cast<int>(std::lround(std::clamp(x, 0.f, 1.f) * 255)); };
    char s[8];
    snprintf(s, sizeof s, "%02x%02x%02x", b(c.r), b(c.g), b(c.b));
    return s;
}
// The colour a piece's name says: for a swatch before there is a picture.
void put_colour(Object& o, const Named& n)
{
    SuCol a{}, b{};
    bool two = false;
    if (n.var.empty() || !su_var_cols(n.var, a, b, two)) return;
    o.str("rgb", rgb_hex(a));
    if (two) o.str("rgb2", rgb_hex(b));
}
// What a card says of a piece besides its picture.
void put_piece(Object& o, int arg)
{
    o.str("id", piece_id(arg));
    const Named n = piece_named(arg);
    put_names(o, n);
    put_colour(o, n);
    if (const Part* p = part_of(arg)) {
        o.str("sub", p->id);
        if (names_ru()) o.str("sub_local", p->local);
    }
    if (sits(arg) != modmee::make::Sits::Well) o.yes("fit", false);
    if (locked(arg)) o.str("lock", "service");
}
std::string style_json(const CcRow& r)
{
    Object o;
    put_piece(o, r.arg);
    return o.yes("on", r.on).yes("hover", hover_ok(r.arg)).str("pic", picture(wd_arg_item(r.arg).h)).done();
}
std::string op_items(const Fields& j)
{
    const std::string id = j.str("page", g_visit.page);
    const Page* p = page_of(id);
    if (!p) return fail("bad");
    if (!g_visit.rules.page(id)) return fail("denied");
    const bool stay = !j.yes("peek");
    if (p->page == P_PEOPLE) {
        if (stay) g_visit.page = id, g_visit.kind.clear(), build_page(P_PEOPLE, -1, -1, "");
        return op_people(j);
    }
    if (id == "walk") {
        if (stay) g_visit.page = id, g_visit.kind.clear(), build_page(P_EXTRA, -1, -1, "");
        return op_walks(j);
    }
    if (!cc_is_wd(p->page)) return fail("bad");
    const int at = cc_wd_index(p->page);
    const auto kinds = wd_page_kinds(at, wd_ui_sex());
    std::string kid = j.str("kind");
    int kind = -1, zone = -1;
    if (at == 2) {
        kind = K_TATTOO;
        for (int z = 0; z < modmee::ink::Count; ++z)
            if (kid == ZONES[z]) zone = z;
        if (!kid.empty() && zone < 0) return fail("bad");
    } else {
        if (kid.empty())
            for (int k : kinds)
                if (kind < 0 && kind_ok(k)) kind = k;
        if (!kid.empty()) kind = kind_of(kid);
        if (kind < 0 || std::find(kinds.begin(), kinds.end(), kind) == kinds.end()) return fail("bad");
        kid = kind_id(kind);
    }
    if (!kind_ok(kind)) return fail("denied");
    const std::string q = j.str("q");
    if (kind == 32) g_hc_game_list = true;  // the game's own colours, not Modmee's wheel
    const CcView v = stay ? build_page(p->page, kind, zone, "") : peek_page(p->page, kind, zone, "");
    if (stay) g_visit.page = id, g_visit.kind = kid, g_visit.zone = zone, g_visit.query = q;
    auto cards = cards_of(v, lower_utf8(q));
    std::vector<std::string> subs;
    for (const Part& x : PARTS) {
        if (x.kind != kind) continue;
        const auto same = std::find_if(std::begin(PARTS), std::end(PARTS), [&](const Part& y) { return y.kind == kind && !strcmp(y.id, x.id); });
        if (same != &x) continue;  // (told with the first of its names)
        long long all = 0;
        for (const Card& c : cards)
            if (const Part* p = part_of(v.rows[c.first].arg); p && !strcmp(p->id, x.id)) ++all;
        if (!all) continue;
        Object o;
        o.str("id", x.id);
        if (names_ru()) o.str("local", x.local);
        subs.push_back(o.num("n", all).done());
    }
    if (const std::string sub = j.str("sub"); !sub.empty())
        std::erase_if(cards, [&](const Card& c) { const Part* p = part_of(v.rows[c.first].arg); return !p || sub != p->id; });
    const int from = std::max(0, static_cast<int>(j.num("from"))), count = std::clamp(static_cast<int>(j.num("count", 60)), 1, 400);
    long long on_at = -1;
    std::vector<std::string> out;
    for (size_t n = 0; n < cards.size(); ++n) {
        const Card& c = cards[n];
        const size_t shown = shown_of(v, c);
        const CcRow& r = v.rows[shown];
        if (r.on && on_at < 0) on_at = static_cast<long long>(n);
        if (static_cast<int>(n) < from || static_cast<int>(n) >= from + count) continue;
        Object o;
        put_piece(o, r.arg);
        out.push_back(o.str("kind", kind_id(wd_arg_kind(r.arg))).yes("on", r.on).yes("hover", hover_ok(r.arg)).str("pic", picture(wd_arg_item(r.arg).h))
                          .str("group", "g" + piece_id(v.rows[c.first].arg).substr(1)).num("styles", static_cast<long long>(c.count)).done());
    }
    const WearSet& worn = g_sup.active() ? g_sup.saved : wd_cur();
    Object r;
    r.yes("ok", true).str("page", id).str("kind", kid).num("total", static_cast<long long>(cards.size())).num("on_at", on_at);
    r.yes("none", none_ok(kind)).yes("none_on", worn.has(kind) && worn.kinds.at(kind).empty());
    r.yes("own_on", !worn.has(kind));
    if (subs.size() > 1) r.raw("subs", array(subs));
    return r.raw("items", array(out)).done();
}
std::string op_styles(const Fields& j)
{
    std::string group = j.str("group");
    if (group.rfind("g:", 0) != 0) return fail("bad");
    group[0] = 'p';
    CcView v;
    const int at = find_piece(group, v);
    if (at < 0) return fail("gone");
    std::vector<std::string> out;
    for (size_t i = static_cast<size_t>(at); i < v.rows.size() && is_piece(v.rows[i]) && (i == static_cast<size_t>(at) || v.rows[i].pic == 51); ++i)
        out.push_back(style_json(v.rows[i]));
    return Object().yes("ok", true).raw("items", array(out)).done();
}
std::string op_sliders(const Fields& j)
{
    const std::string id = j.str("page", g_visit.page);
    if (id != "face" && id != "body" && id != "skin" && id != "fit" && id != "hair") return fail("bad");
    if (!g_visit.rules.page(id)) return fail("denied");
    if (!j.yes("peek") && id != "hair") g_visit.page = id, g_visit.kind.clear(), build_page(page_of(id)->page, -1, -1, "");
    std::vector<std::string> out;
    for (const auto& s : sliders_of(id)) {
        Object o;
        o.str("id", s.id).str("part", s.part);
        put_title(o, "title", "local", s.label);
        out.push_back(o.real("v", s.lo + s.row.frac * (s.hi - s.lo)).real("lo", s.lo).real("hi", s.hi).real("def", s.def).str("unit", s.unit)
                          .yes("changed", s.row.changed).yes("net", s.net).yes("only_me", !s.net).done());
    }
    if (id == "skin") {
        static const char* const M[] = {"s:skin.marks_face", "s:skin.marks_body", "s:skin.marks_legs"};
        for (int z = 0; z < 3; ++z) {
            Object o;
            o.str("id", M[z]).str("part", "marks");
            put_title(o, "title", "local", z == 0 ? "Freckles and moles: face" : z == 1 ? "Freckles and moles: upper body" : "Freckles and moles: legs");
            out.push_back(o.num("v", g_cc_marks >> z & 1 ? 0 : 1).num("lo", 0).num("hi", 1).num("def", 1).str("unit", "switch").yes("changed", g_cc_marks >> z & 1).yes("net", true).done());
        }
    }
    return Object().yes("ok", true).raw("items", array(out)).done();
}
std::string op_try(const Fields& j)
{
    const std::string id = j.str("id");
    CcView v;
    const int at = find_piece(id, v);
    if (at < 0) return fail(piece_hash(id) ? "gone" : "click");  // people, "nothing" and "own" go on by a click only
    const CcRow r = v.rows[static_cast<size_t>(at)];
    if (locked(r.arg)) return fail("denied");
    if (g_sup.active() && g_sup.piece == r.arg) return fine();
    if (!hover_ok(r.arg)) {
        su_prev_back("off to a piece that is only clicked");
        return fail("click");
    }
    if (r.on) {  // what is worn anyway
        su_prev_back("back on the worn piece");
        return fine();
    }
    g_cc.sel = at;
    su_preview_layers(v, at);
    return g_sup.active() && g_sup.piece == r.arg ? fine() : fail("not_fit");
}
// A piece without an owner goes on only while the game has it in memory: asked of an outfit of our own, not of the one worn.
bool in_memory(int arg)
{
    if (!wd_arg_extra(arg) || g_wd_extra[static_cast<size_t>(arg - WD_XARG)].model) return true;  // (an owner is called in for theirs)
    const Item i = wd_arg_item(arg);
    if (wd_find(i.h)) return true;
    const uint32_t c = coll_new();
    if (!coll_valid(c)) return true;  // cannot be asked now
    const bool ok = coll_insert(c, i.h, i.v);
    coll_release(c);
    if (!ok) wd_extra_refused(i.h);
    return ok;
}
// The last piece chosen: refused by the game after all, the one before it is worn again and the window is told.
struct Asked {
    uint32_t h = 0;
    int kind = -1;
    uint32_t gen = 0;
    size_t undo = 0;
    double at = -100;
} g_asked;
void asked_tick()
{
    if (!g_asked.h) return;
    if (g_asked.gen != g_wd_gen || g_now - g_asked.at > 30.0) return g_asked = Asked{}, void();  // something else was chosen since
    if (wd_extra_usable(g_asked.h)) return;
    const Asked was = g_asked;
    g_asked = Asked{};
    g_not_loaded = id_hex("p:", was.h);
    logf("editor entry: the game refused %08x, what was worn before it goes on again", was.h);
    if (g_cc_undo.size() == was.undo && was.undo) cc_undo(false), g_cc_redo.clear();
}
std::string op_keep_piece(const std::string& id)
{
    CcView v;
    const int at = find_piece(id, v);
    if (at < 0) return fail("gone");
    const CcRow r = v.rows[static_cast<size_t>(at)];
    const int k = wd_arg_kind(r.arg);
    const bool tried = g_sup.active() && g_sup.piece == r.arg;
    if (r.on && !tried && !none_ok(k)) return fine();  // worn already; a second click never undresses
    if (!r.on && locked(r.arg)) return fail("denied");
    if (!r.on && !in_memory(r.arg)) return fail("not_loaded");  // what is worn stays
    g_not_loaded.clear();
    const auto gen = g_wd_gen;
    g_cc.sel = at;
    cc_press(r, -1);
    not_offered_clean();
    g_cc_undo_key = 0;
    if (gen == g_wd_gen && !tried && !r.on) return fail("not_fit");
    if (!r.on) g_asked = Asked{wd_arg_item(r.arg).h, k, g_wd_gen, g_cc_undo.size(), g_now};
    const WearSet& w = wd_cur();
    return Object().yes("ok", true).yes("on", w.has(k) && wd_item_in(w.kinds.at(k), wd_arg_item(r.arg).h)).done();
}
std::string op_keep_kind(const std::string& id)  // "o:hats" nothing of it, "w:hats" the character's (or the look's) own
{
    const int k = kind_of(id.substr(2));
    if (k < 0 || !kind_ok(k)) return fail("bad");
    const bool none = id[0] == 'o';
    if (none && !none_ok(k)) return fail("denied");
    CcRow r;
    r.kind = 6, r.act = none ? A_WD_NONE : A_WD_OWN, r.arg = k;
    cc_press(r, -1);
    g_cc_undo_key = 0;
    return fine();
}
void job(Job::Kind kind, int32_t ticket)
{
    g_job = Job{};
    g_job.kind = kind, g_job.ticket = ticket, g_job.t0 = g_now, g_job.undo = g_cc_undo.size();
}
// false: answered at once (`out`); true: a job answers later
bool op_keep(const Request& q, std::string& out)
{
    const std::string id = q.json.str("id");
    if (id.rfind("p:", 0) == 0) return out = op_keep_piece(id), false;
    if (id.rfind("o:", 0) == 0 || id.rfind("w:", 0) == 0) return out = op_keep_kind(id), false;
    if (id.rfind("k:", 0) == 0) return out = op_keep_walk(id), false;
    if (id.rfind("m:", 0) != 0) return out = fail("bad"), false;
    if (!g_visit.rules.page("people")) return out = fail("denied"), false;
    su_prev_back("a person was picked");
    if (id == "m:own") {
        if (!g_visit.rules.own) return out = fail("denied"), false;
        if (cc_look_now() == -1) return out = fine(), false;
        job(Job::Look, q.ticket);
        new_step();
        cc_pick_person(-1);
        return true;
    }
    const int i = person_of(id);
    if (i < 0) return out = fail("gone"), false;
    // (the one on already as well: all of them again, whatever was changed since or left of an earlier character)
    if (g_cc_who == PERSCHAR_JASON && ol_pick_blocked()) return out = fail("busy"), false;
    g_visit.dress = 0;
    job(Job::Look, q.ticket);
    g_job.person = i;
    CcRow r;
    r.kind = 6, r.act = A_PERSON, r.arg = i, r.text = g_people[static_cast<size_t>(i)].second;
    cpy_everything(r);
    return true;
}
std::string op_set(const Fields& j)
{
    const bool end = j.yes("end", true);
    std::vector<std::pair<std::string, double>> want;
    if (const Json* list = j.get("list"); list && list->type == Json::Type::Array)
        for (const auto& x : list->items) want.emplace_back(x.str("id"), x.num("v"));
    else
        want.emplace_back(j.str("id"), j.num("v"));
    if (want.empty()) return fail("bad");
    std::string key;
    for (const auto& [id, v] : want) key += id + ";";
    const size_t before = g_cc_undo.size();
    const bool going = g_visit.sliding == key && !g_cc_undo.empty();
    if (going) g_cc_undo_at = g_now;  // held longer than the editor merges by itself: still the same movement
    std::string bad;
    for (const auto& [id, value] : want) {
        if (const int z = marks_zone(id); z >= 0) {
            marks_set(z, value >= 0.5);
            continue;
        }
        Slider s;
        if (!slider_find(id, s)) { bad = "gone"; continue; }
        if (s.row.act == A_FS && cc_face_wait()) { bad = "busy"; continue; }
        put_row(s, true, share(value, s.lo, s.hi), false);
    }
    // one movement is one step, however long it is held: what this value added goes, the step its first value made stays
    if (going) {
        if (g_cc_undo.size() > before) g_cc_undo.erase(g_cc_undo.begin() + static_cast<std::ptrdiff_t>(before), g_cc_undo.end());
    } else if (g_cc_undo.size() > before + 1)
        one_step(before);
    if (end) g_cc_undo_key = 0;
    g_visit.sliding = end ? std::string() : key;
    return bad.empty() ? fine() : fail(bad.c_str());
}
// A pull of a point: `dx`, `dy` are shares of the picture's height since the last command, `more` the point's other two.
std::string op_pull(const Fields& j)
{
    const std::string id = j.str("id");
    int k = -1;
    for (int i = 0; i < g_cg_shown; ++i)
        if (id == "g:" + std::to_string(g_cg_map[i])) k = i;
    if (k < 0) return fail("gone");
    if (!g_visit.rules.page("body")) return fail("denied");
    float x = 0.5f, mid = 0.5f;
    {
        std::lock_guard<std::mutex> lk(g_ccui.mx);
        x = g_ccui.grab.x[k], mid = g_ccui.grab.cx;
    }
    const bool more = j.yes("more"), end = j.yes("end", true);
    const std::string key = "pull." + id + (more ? "+" : "");
    const size_t before = g_cc_undo.size();
    const bool going = g_visit.sliding == key && !g_cc_undo.empty();
    if (going) g_cc_undo_at = g_now;
    constexpr float WHOLE = 4.f;  // a pull over half of the picture's height is the slider from its middle to its end
    CcEv e{};
    e.a = k;
    const double dx = std::clamp(j.num("dx"), -1.0, 1.0), dy = std::clamp(j.num("dy"), -1.0, 1.0);
    if (dx != 0) e.type = more ? 11 : 8, e.f = static_cast<float>(x < mid ? -dx : dx) * WHOLE, cg_event(e);  // away from the body is more
    if (dy != 0) e.type = more ? 12 : 9, e.f = static_cast<float>(-dy) * WHOLE, cg_event(e);                  // up is more
    if (going) {
        if (g_cc_undo.size() > before) g_cc_undo.erase(g_cc_undo.begin() + static_cast<std::ptrdiff_t>(before), g_cc_undo.end());
    } else if (g_cc_undo.size() > before + 1)
        one_step(before);
    if (end) g_cc_undo_key = 0;
    g_visit.sliding = end ? std::string() : key;
    return fine();
}
std::string op_reset(const Fields& j)
{
    const size_t before = g_cc_undo.size();
    if (const std::string id = j.str("id"); !id.empty()) {
        if (const int z = marks_zone(id); z >= 0) return marks_set(z, true), fine();
        Slider s;
        if (!slider_find(id, s)) return fail("gone");
        put_row(s, false, 0, true);
        g_cc_undo_key = 0;
        return fine();
    }
    const std::string id = j.str("page", g_visit.page);
    const Page* p = page_of(id);
    if (!p || !g_visit.rules.page(id)) return fail("bad");
    if (id == "walk") {
        walk_own_press();
    } else if (id == "face" || id == "body" || id == "skin" || id == "fit") {
        for (const auto& s : sliders_of(id))
            if (s.row.changed) put_row(s, false, 0, true);
        if (id == "face") iris_set(-1);
        if (id == "skin")
            for (int z = 0; z < 3; ++z) marks_set(z, true);
    } else if (cc_is_wd(p->page)) {
        new_step();
        for (int k : WD_PAGES[cc_wd_index(p->page)].kinds)
            if (kind_ok(k) && wd_cur().has(k)) {
                CcRow r;
                r.kind = 6, r.act = A_WD_OWN, r.arg = k;
                cc_press(r, -1);
            }
        for (int k : WD_PAGES[cc_wd_index(p->page)].kinds) dye_set(k, -1);
    } else
        return fail("bad");
    one_step(before);
    return fine();
}
std::string op_colour(const Fields& j)
{
    const std::string of = j.str("for");
    if (of == "iris" || of == "hair_tips" || (of != "hair" && of != "beard" && of != "brows")) {
        const int kind = kind_of(of), rgb = j.yes("off") ? -1 : rgb_of(j);
        if (of == "iris" ? !g_visit.rules.page("face") : of == "hair_tips" ? !g_visit.rules.page("hair") : kind < 0) return fail(kind < 0 ? "bad" : "denied");
        if (kind >= 0 && !g_visit.rules.kind(of)) return fail("denied");
        const std::string key = "colour." + of;
        const bool end = j.yes("end", true), going = g_visit.sliding == key && !g_cc_undo.empty();
        if (of == "iris" && !end) return fine();  // (its texture is made on the disk: once, when the button is let go)
        if (kind >= 0 && dyeable(kind).empty()) return fail("not_fit");
        if (!going) new_step();
        if (of == "iris") iris_set(rgb);
        else if (kind >= 0) dye_set(kind, rgb);
        else {
            auto& c = g_cc_hair.t[0];
            if (!c.on && rgb >= 0) return fail("no_base");  // the hair's own colour first
            c.tip = rgb >= 0;
            if (rgb >= 0) c.th = hsv_of(j, 'h'), c.ts = hsv_of(j, 's'), c.tv = hsv_of(j, 'v');
            cc_touch();
        }
        g_visit.sliding = end ? std::string() : key;
        return fine();
    }
    const int t = of == "hair" ? 0 : of == "beard" || of == "brows" ? 1 : -1;
    if (t < 0) return fail("bad");
    if (!g_visit.rules.page("hair")) return fail("denied");
    if (j.yes("off")) {
        hc_wheel_default(t, t ? 34 : 32);
        g_cc_undo_key = 0;
        return fine();
    }
    const int h = std::clamp(static_cast<int>(std::lround(j.num("h"))), 0, 359), s = std::clamp(static_cast<int>(std::lround(j.num("s"))), 0, 100),
              v = std::clamp(static_cast<int>(std::lround(j.num("v"))), 0, 100);
    g_hc_mode = HcMode::Base;
    const std::string key = "colour." + of;
    const size_t before = g_cc_undo.size();
    const bool going = g_visit.sliding == key && !g_cc_undo.empty(), end = j.yes("end", true);
    if (going) g_cc_undo_at = g_now;
    if (!su_hc_paint(t, h, s, v, A_HC)) return fail("busy");
    if (going && g_cc_undo.size() > before) g_cc_undo.erase(g_cc_undo.begin() + static_cast<std::ptrdiff_t>(before), g_cc_undo.end());
    if (end) g_cc_undo_key = 0;
    g_visit.sliding = end ? std::string() : key;
    return fine();
}
std::string op_cam(const Fields& j)
{
    if (const Json* c = j.get("clear"); c && c->type == Json::Type::Array && c->items.size() == 4) {
        float r[4];
        for (int i = 0; i < 4; ++i) r[i] = static_cast<float>(c->items[static_cast<size_t>(i)].number);
        std::pair<HWND, long> best{nullptr, 0};
        EnumWindows(cc_enum, reinterpret_cast<LPARAM>(&best));
        RECT w{};
        if (best.first && GetClientRect(best.first, &w) && w.bottom > 0) g_ccui.aspect.store(static_cast<float>(w.right) / static_cast<float>(w.bottom));
        g_ed_ratio = free_ratio(r, g_ccui.aspect.load());
    }
    if (const std::string view = j.str("view"); !view.empty()) {
        static const char* const N[] = {"face", "top", "body", "legs", "feet", "hands", "hat"};
        int at = view == "back" ? 2 : -1;
        for (int i = 0; i < 7; ++i)
            if (view == N[i]) at = i;
        if (at < 0) return fail("bad");
        cc_view_touched();
        cc_cam_fly();
        const bool lead = j.yes("lead");
        g_ed_lead |= lead;
        cc_cam_view(view == "back" && lead ? 1 : at);
        if (view == "back") g_ccam.head = 0, g_ccam_behind = true;
    }
    const float turn = static_cast<float>(j.num("turn")), tilt = static_cast<float>(j.num("tilt")), zoom = static_cast<float>(j.num("zoom"));
    if (turn != 0 || tilt != 0) cc_cam_turn(turn, tilt);
    if (zoom != 0) cc_cam_zoom(std::clamp(zoom, -10.f, 10.f));
    return fine();
}
std::string op_light(const Fields& j)
{
    const double k = j.num("k", 0.0);
    g_ed_light = k > 0 ? static_cast<float>(std::clamp(k, 0.3, 64.0)) : 0.f;
    return fine();
}
// The place of this visit: looked for once, so that a change of the sex or a portrait does not move it.
struct SunnyPlace {
    bool asked = false;
    vise::Vec3 of{};
    sunny::Spot at;
} g_sunny;
std::string op_text()
{
    if (!look_settled() || lookapi::places_unread()) return fail("busy");
    std::string text;
    if (!lookapi::whole_text(L"linkoarts_editor.txt", text)) return fail("file");
    const int look = cc_look_now();
    if (look == -3 || (look == -1 && g_full_model)) return fail("no_look");  // somebody's body without a name: a server would refuse it
    Object base;
    base.str("person", look >= 0 ? g_people[static_cast<size_t>(look)].first : "");
    base.str("head", look >= 0 || cc_head_now() >= 0 || g_wear.face.on() ? "other" : "own").str("body", look >= 0 ? "other" : "own");
    return Object().yes("ok", true).str("text", text).raw("base", base.done()).done();
}
// What the editor has set, as one number: it changes with any change of the look, without a file being written.
std::string look_mark()
{
    uint64_t s = 1469598103934665603ull;
    const auto mix = [&](uint64_t x) { s = (s ^ x) * 1099511628211ull; };
    const auto real = [&](float x) { mix(static_cast<uint64_t>(std::lround(x * 10000.f))); };
    for (const auto& name : {cc_look_name(), cc_head_name()}) {
        for (const char c : name) mix(static_cast<uint8_t>(c));
        mix(0xff);
    }
    real(g_cc_size);
    for (const int x : {g_cc_skin, g_cc_warmth, g_cc_wet, g_cc_marks, g_cc_zone[0], g_cc_zone[1], g_cc_zone[2]}) mix(static_cast<uint64_t>(x + 1000));
    mix(g_cc_head);
    uint64_t any = 0;  // (no order in this one)
    for (const auto& [id, v] : g_cc_over) any += (static_cast<uint64_t>(id) << 20 | static_cast<uint64_t>(std::lround(v * 10000.f) & 0xfffff)) * 0x9e3779b97f4a7c15ull;
    mix(any);
    for (int c = 0; c < FS_N; ++c) real(g_fs_v[c]);
    for (int c = 0; c < CF_N; ++c) real(g_cf_v[c]);
    for (int c = 0; c < JG_N; ++c) real(g_jg_v[c]);
    for (const int x : g_finish.v) mix(static_cast<uint64_t>(x) + 31);
    for (const auto& [id, v] : g_cm_v) {
        mix(id);
        for (const float x : v) real(x * 10);
    }
    for (const char c : g_walk_pick) mix(static_cast<uint8_t>(c));
    mix(static_cast<uint64_t>(ownlook::iris_of(g_cc_who) + 2));
    for (const auto& d : ownlook::dyes(g_cc_who)) mix(static_cast<uint64_t>(d.item) << 24 ^ d.place), mix(d.rgb);
    mix(g_full_model);
    for (const auto& t : g_cc_hair.t)
        for (const int x : {int(t.on), t.h, t.s, t.v, int(t.tip), t.th, t.ts, t.tv, t.streak}) mix(static_cast<uint64_t>(x));
    for (const auto& [k, v] : su_wear_for_file().kinds) {
        mix(static_cast<uint64_t>(k) + 7777);
        for (const Item& i : v) mix(static_cast<uint64_t>(i.h) << 32 | i.v);
    }
    for (const auto& [k, v] : g_wear_alt.kinds) {  // the set for a body of the other sex: written too
        mix(static_cast<uint64_t>(k) + 9999);
        for (const Item& i : v) mix(static_cast<uint64_t>(i.h) << 32 | i.v);
    }
    char b[20];
    snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(s));
    return b;
}
// What is on the played character itself against what the editor has set; asked with no window open.
std::string op_worn(const Fields& j)
{
    if (const char* r = ready_code(); strcmp(r, "ok")) return fail(!strcmp(r, "no_player") ? "no_player" : "loading");
    if (g_visit.on || !look_settled() || load_step() || lookapi::places_unread()) return fail("busy");
    const auto worn = capture(real_player_ped());
    if (worn.empty()) return fail("busy");
    std::vector<std::string> off;
    const auto note = [&](const std::string& what) {
        if (const std::string q = quote(what); !what.empty() && std::find(off.begin(), off.end(), q) == off.end()) off.push_back(q);
    };
    if (story_body::bodyless(g_cc_who, worn)) note("body");
    const auto& source = g_cc_who == PERSCHAR_JASON ? g_ol.items : g_src_items;
    if (cc_look_now() != -1 && !source.empty() && !story_body::retains_model(source, worn)) note("body");
    if (g_full_model && cc_look_now() != -1) {  // a person taken whole: their clothes are part of the look (picked or taken off since: below)
        const auto theirs = [&](int k) { return k >= 0 && k <= 30 && !g_wear.has(k) && !g_wear.was.count(k); };
        for (const Item& i : lookapi::theirs_missing(source, worn, g_wear))
            if (const int k = wd_kind_of(i.h); theirs(k) && !in(zt::CHILD_ITEMS, i.h)) note(kind_id(k));
        for (const Item& i : worn)
            if (const int k = wd_kind_of(i.h); theirs(k) && !wd_item_in(source, i.h)) note(kind_id(k));
    }
    if (!g_wear.empty()) {
        const auto want = wd_merge(worn, g_wear);
        for (const Item& i : want)
            if (!wd_item_in(worn, i.h)) note(kind_id(wd_kind_of(i.h)));
        for (const Item& i : worn)
            if (!wd_item_in(want, i.h)) note(kind_id(wd_kind_of(i.h)));
    }
    Object o;
    o.yes("ok", true).str("who", g_cc_who == PERSCHAR_LUCIA ? "lucia" : "jason").str("mark", mark_now()).raw("off", array(off));
    if (j.yes("text")) {
        std::string text;
        if (!lookapi::whole_text(L"linkoarts_worn.txt", text)) return fail("file");
        o.str("text", text);
    }
    return o.done();
}
#ifdef LINKOARTS_PROBE
// What stands in the editor, for a probe: whose body, and how many of the pieces on it only a woman, only a man can wear.
std::string op_sexes()
{
    int hers = 0, his = 0;
    std::vector<std::string> odd;
    const auto worn = capture(player_ped());
    const uint32_t head = story_body::inspect(worn).h.h;  // the story's two have heads of their own
    for (const Item& i : worn) {
        const auto* p = wd_find(i.h);
        const auto* x = p ? nullptr : wd_extra(i.h);
        const int sex = p ? p->sex : x ? x->sex : 0;
        hers += sex == 2, his += sex == 1;
        if (sex == (g_cc_who == PERSCHAR_LUCIA ? 1 : 2)) odd.push_back(quote(kind_id(wd_kind_of(i.h))));
    }
    return Object().yes("ok", true).str("body", g_cc_who == PERSCHAR_LUCIA ? "female" : "male").num("hers", hers).num("his", his)
        .str("person", cc_look_name()).str("hero", head == 0x144e6ee3u ? "lucia" : head == 0x1ffa54dcu ? "jason" : "").num("pieces", static_cast<long long>(worn.size()))
        // one body in the picture: the copy stands and is worked on, and the played one behind it is not drawn
        .yes("copy", g_doll.st == CcDoll::On && !copy_lost()).yes("played_seen", cc_q(0x805BFB3500369134ULL, real_player_ped()) == 1 && cc_q(0x1880CDE50DEC38DBULL, real_player_ped()) == 1)
        .yes("sunny", g_sunny.at.found).real("away", std::hypot(g_sunny.at.x - g_sunny.of.x, g_sunny.at.y - g_sunny.of.y)).num("rays", g_sunny.at.rays)
        .raw("odd", array(odd)).done();
}
#endif
// Is this text the look of a body of the other sex than the one played
bool of_other_body(const std::string& text)
{
    look_body::Count c;
    WearSet set;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        std::string line = text.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.rfind("look ", 0) == 0 && line.size() > 5) c.person = cc_sex(line.substr(5), cc_tag(line.substr(5)));
        else wd_read_line(line.c_str(), set);
    }
    for (const auto& [kind, pieces] : set.kinds)
        for (const Item& i : pieces) {
            const auto* p = wd_find(i.h);
            const auto* x = p ? nullptr : wd_extra(i.h);
            const int sex = p ? p->sex : x ? x->sex : 0;  // the catalog's way: 1 men, 2 women
            c.hers += sex == 2, c.his += sex == 1;
        }
    const int played = g_cc_who == PERSCHAR_LUCIA ? 1 : g_cc_who == PERSCHAR_JASON ? 2 : 0;
    if (!look_body::other(c, played)) return false;
    logf("editor entry: a look of a %s body (person %d, pieces hers %d, his %d) is not put on the other one", played == 1 ? "man's" : "woman's",
         c.person, c.hers, c.his);
    return true;
}
bool op_wear(const Request& q, std::string& out)
{
    const std::string text = q.json.str("text");
    if (text.empty()) return out = fail("bad"), false;
    // A look's text does not say whose body it was made on: who sends it does, and it never goes on the other.
    const std::string body = q.json.str("body");
    // The character played, not the person their look sits on: of some people the sex is not known.
    if (!body.empty() && !lookapi::story_who(g_cc_who)) return out = fail("busy"), false;
    if (!body.empty() && body != (g_cc_who == PERSCHAR_LUCIA ? "female" : "male")) return out = fail("not_fit"), false;
    if (body.empty() && of_other_body(text)) return out = fail("not_fit"), false;
    if (g_cc_who == PERSCHAR_JASON && ol_pick_blocked()) return out = fail("busy"), false;
    const auto file = lookapi::scratch(L"linkoarts_editor_wear.txt");
    if (!lookapi::write_all(file, text)) return out = fail("file"), false;
    su_prev_back("a saved look");
    g_visit.dress = 0;
    job(Job::Look, q.ticket);
    const bool on = cc_wear_path(file, "Your saved look");
    std::error_code ec;
    std::filesystem::remove(file, ec);
    if (on) return true;
    g_job = Job{};
    return out = fail("seam"), false;
}
// `again`: how many more are tried when this one does not go on
bool random_person(int32_t ticket, bool face, int again, std::string& out)
{
    const auto ppl = people_for_us();
    if (ppl.empty()) return out = fail("gone"), false;
    int i = ppl[static_cast<size_t>(cc_rand(0, 0.9999f) * static_cast<float>(ppl.size())) % ppl.size()];
    if (i == cc_look_now() && ppl.size() > 1) i = ppl.front() == i ? ppl.back() : ppl.front();
    Request r;
    r.ticket = ticket, r.op = "keep";
    r.json.type = Json::Type::Object;
    Json id;
    id.type = Json::Type::String, id.text = "m:" + g_people[static_cast<size_t>(i)].first;
    r.json.fields.emplace_back("id", id);
    const bool later = op_keep(r, out);
    g_visit.random_face = later && face;
    if (later) g_job.again = again, g_job.face = face;
    return later;
}
// "all": a person, then a face and a body of its own on them
bool op_random(const Request& q, std::string& out)
{
    std::string what = q.json.str("what", "all");
    if (what == "page") what = g_visit.page;
    static const std::pair<const char*, int> DRESS[] = {{"hair", 0}, {"makeup", 1}, {"tattoo", 2}, {"clothes", 3}, {"extras", 4}};
    if (what != "all" && !g_visit.rules.page(what)) return out = fail("denied"), false;
    su_prev_back("random");
    const size_t before = g_cc_undo.size();
    if (what == "all" || what == "people") return random_person(q.ticket, what == "all", 3, out);
    if (what == "face") {
        if (cc_face_wait()) return out = fail("busy"), false;
        cc_random_face();
        not_offered_clean();
    } else if (what == "body")
        cc_random_body();
    else if (const auto d = std::find_if(std::begin(DRESS), std::end(DRESS), [&](const auto& x) { return what == x.first; }); d != std::end(DRESS)) {
        CcRow r;
        r.act = A_SURPRISE_WD, r.arg = d->second;
        cc_press(r, -1);
    } else if (what == "skin") {
        for (const char* id : {"s:skin.tone", "s:skin.warm"})
            if (Slider s; slider_find(id, s)) cc_set_row(s.row, true, share(cc_rand(-40.f, 40.f), s.lo, s.hi), 0, false);
    } else
        return out = fail("bad"), false;
    one_step(before);
    return out = fine(), false;
}
void put_first()  // the character as the visit was opened with
{
    su_prev_back("everything back");
    lc_cancel();
    cc_snap_put(g_visit.first, true);
}

// ---- Modmee's own settings (its page F5 > Settings), for the window's "more settings" ----
// The size of the menu and the pad's buttons are the window's. "Naked" is not handed out. What is chosen here is kept in
// modmee.ini on this PC; the look a server keeps does not change with it, but for "person", which is an edit of the look.
constexpr const char* SETTINGS[] = {"person", "salon", "cuts", "layers", "pictures", "language", "language_scan"};
std::string setting_now(const std::string& id)
{
    const auto on = [](bool x) { return std::string(x ? "on" : "off"); };
    if (id == "person") return on(cc_look_now() != -1);
    if (id == "salon") return on(g_cfg.custom_looks);
    if (id == "cuts") return g_wd_wear_any ? "all" : "fits";
    if (id == "layers") return on(g_stack_clothes);
    if (id == "pictures") return on(g_cfg.stock_cards != 0);
    if (id == "language") return names_ru() ? "ru" : g_ui_language.code.empty() ? "en" : g_ui_language.code;
    return {};
}
// Why it cannot be moved now; empty: it can.
std::string setting_fixed(const std::string& id)
{
    if (id != "person") return {};
    if (cc_look_now() != -1) return g_visit.rules.own ? "" : "server";  // a character there is always somebody's look
    return g_visit.has_person ? "" : "no_person";
}
std::string op_settings()
{
    if (g_ui_language.packs.empty()) ui_lang_init();
    std::vector<std::string> out;
    const auto choice = [](const std::string& id, const std::string& title) { return Object().str("id", id).str("title", title).done(); };
    for (const std::string id : SETTINGS) {
        Object o;
        o.str("id", id).str("value", setting_now(id));
        if (id == "cuts")
            o.str("kind", "choice").raw("choices", array({choice("fits", "Fits body"), choice("all", "All clothes")}));
        else if (id == "language") {
            std::vector<std::string> all{choice("ru", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9")};
            for (const auto& p : g_ui_language.packs) all.push_back(choice(p.code.empty() ? "en" : p.code, p.name));
            o.str("kind", "choice").raw("choices", array(all));
        } else
            o.str("kind", id == "language_scan" ? "button" : "switch");
        const std::string why = setting_fixed(id);
        o.yes("can", why.empty()).str("why", why);
        if (id == "layers") o.yes("only_me", true);  // the layers above the first are drawn on this PC only
        out.push_back(o.done());
    }
    std::vector<std::string> authors;  // (as on Modmee's own page of settings: they are to be named wherever it is shown)
    for (const char* a : {"Modmee Character Editor (GPL-3.0)", "worldsmith by worldsmithh", "Thanks to the WorldSmith contributors", "Research by KLVS and Z-ROX",
                          "Importers build on VicePeds by FrosttysBots (MIT)"})
        authors.push_back(quote(a));
    return Object().yes("ok", true).raw("settings", array(out)).raw("authors", array(authors)).done();
}
// false: answered at once (`out`); true: a job answers later
bool op_setting(const Request& q, std::string& out)
{
    const std::string id = q.json.str("id"), want = q.json.str("value");
    if (std::find(std::begin(SETTINGS), std::end(SETTINGS), id) == std::end(SETTINGS)) return out = fail("bad"), false;
    if (g_ui_language.packs.empty()) ui_lang_init();
    const auto told = [&] { return Object().yes("ok", true).str("id", id).str("value", setting_now(id)).done(); };
    const auto no = [&](const char* code) { return Object().yes("ok", false).str("err", code).str("value", setting_now(id)).done(); };  // (what stands)
    if (id == "language_scan") {
        const std::string had = g_ui_language.code;
        g_words = Words{};
        word("");
        g_ui_language.scan();
        g_ui_language.load(g_ui_language.known(had) ? had : std::string());
        ++g_lists;
        return out = Object().yes("ok", true).str("id", id).num("found", static_cast<long long>(g_ui_language.packs.size()) - 1).done(), false;
    }
    const bool on = want == "on", is_switch = id != "cuts" && id != "language";
    if (is_switch && !on && want != "off") return out = no("bad"), false;
    if (id == "cuts" && want != "fits" && want != "all") return out = no("bad"), false;
    if (id == "language" && want != "ru" && want != "en" && !g_ui_language.known(want)) return out = no("gone"), false;
    if (want == setting_now(id)) return out = told(), false;
    if (const std::string why = setting_fixed(id); !why.empty()) return out = no(why == "server" ? "denied" : why.c_str()), false;
    if (id == "person") {
        if (g_cc_who == PERSCHAR_JASON && ol_pick_blocked()) return out = no("busy"), false;
        su_prev_back("a person's look");
        g_visit.dress = 0;
        if (on) {  // the same person, with everything that was on them
            job(Job::Restore, q.ticket);
            new_step();
            lc_cancel();
            cc_snap_put(g_visit.person, true);
            one_step(g_job.undo);
            return true;
        }
        g_visit.person = cc_snap_take();
        full_snapshot(g_visit.person);
        g_visit.has_person = true;
        job(Job::Look, q.ticket);
        new_step();
        cc_pick_person(-1);
        return true;
    }
    if (id == "layers")
        wd_layer_mode(on ? 1 : 0);
    else {
        if (id == "salon") ini_set("custom_looks", on ? "1" : "0");
        if (id == "cuts") ini_set("editor_any_cut", want == "all" ? "1" : "0");
        if (id == "pictures") ini_set("stock_cards", on ? "2" : "0");
        if (id == "language") {
            ini_set("editor_names", want == "ru" ? "ru" : "pack");
            if (want != "ru") ini_set("language", want);
        }
        load_cfg(true);
        if (id == "language" && want != "ru") g_ui_language.load(want == "en" ? std::string() : want);
        if (id == "cuts") g_clothcolour = {};
        if (id == "pictures") ++g_tb_gen;
    }
    ++g_lists;
    if (setting_now(id) != want) return out = no("file"), false;  // modmee.ini cannot be written
    logf("editor entry: setting '%s' -> %s", id.c_str(), want.c_str());
    return out = told(), false;
}

// The cards' pictures, taken while the window hides what goes on in its free part.
struct Shots {
    int all = 0, left = 0;
    double next = 0, t0 = 0;
    std::string err;
} g_shots;
void shots_off(const char* why);
void job(Job::Kind kind, int32_t ticket);
std::string shots_json()
{
    return Object().yes("on", g_ed_shots).num("done", g_shots.all - g_shots.left).num("all", g_shots.all)
        .str("err", !mm_tc_frames() ? "no_frame" : g_shots.err).done();
}
int shots_left()
{
    CcView v;
    cc_build(v);
    std::unordered_set<uint32_t> seen;
    int n = 0;
    for (const auto& r : v.rows)
        n += is_piece(r) && r.key && seen.insert(r.key).second && tb_need(r.key, wd_arg_kind(r.arg)) == 1;
    return n;
}
// Portraits of the ready people: each goes on the editor's copy, whole, and their face is taken; the character as it was
// comes back at the end with its undo steps. Nothing is saved meanwhile (g_ed_people). Someone who does not sit without
// seams is found on the way (look_fault) and leaves the list.
struct People {
    std::vector<int> left;
    std::unordered_set<int> again;  // did not go on once: asked once more, after the others
    int now = -1, phase = 0;
    double t = 0, ready = -1, last = 0;
    uint32_t ticket = 0;
    CcSnap was;
    std::vector<CcSnap> undo, redo;
    CcCam cam;
    std::string mark;
} g_ppl;
std::string mark_now() { return g_ed_people ? g_ppl.mark : look_mark(); }
bool people_begin()
{
    g_ppl = People{};
    for (int i : people_for_us())
        if (tb_have(SU_TB_PORTRAIT, portrait_key(g_people[static_cast<size_t>(i)].first)) == 2) g_ppl.left.push_back(i);
    if (g_ppl.left.empty()) return false;
    g_ppl.mark = look_mark();
    g_ppl.t = g_now;
    g_ppl.was = cc_snap_take();
    full_snapshot(g_ppl.was);
    g_ppl.undo = g_cc_undo, g_ppl.redo = g_cc_redo;
    g_ppl.cam = g_ccam;
    g_ed_people = true;
    cc_cam_view(0);
    return true;
}
void people_end()
{
    if (!g_ed_people) return;
    lc_cancel();
    if (g_job.kind == Job::Look && !g_job.ticket) g_job = Job{};
    if (g_ppl.now >= 0) {
        cc_snap_put(g_ppl.was, true);
        if (g_job.kind == Job::None) job(Job::Restore, 0);
    }
    g_cc_undo = std::move(g_ppl.undo), g_cc_redo = std::move(g_ppl.redo), g_cc_undo_key = 0;
    g_ccam.view = g_ppl.cam.view, g_ccam.head = g_ppl.cam.head, g_ccam.pitch = g_ppl.cam.pitch, g_ccam.dist = g_ppl.cam.dist;
    g_ccam.lift = g_ppl.cam.lift, g_ccam.low = g_ppl.cam.low;
    g_ed_people = false;
    g_ppl = People{};
}
void people_tick()
{
    People& P = g_ppl;
    const auto next = [&] { P.phase = 0, P.ticket = 0; };
    if (P.phase == 0) {
        if (copy_lost()) {
            if (g_now - P.t > 60.0) g_shots.err = "late", shots_off("the copy did not come back in 60 s");
            return;
        }
        if (g_job.kind != Job::None || !look_settled()) return;
        if (P.left.empty()) return shots_off("all the people there");
        if (g_cc_who == PERSCHAR_JASON && ol_pick_blocked()) return;
        P.now = P.left.front(), P.left.erase(P.left.begin());
        g_shots.left = static_cast<int>(P.left.size()) + 1;
        P.t = g_now, P.ready = -1, P.phase = 1;
        job(Job::Look, 0);
        g_job.person = P.now;
        CcRow r;
        r.kind = 6, r.act = A_PERSON, r.arg = P.now, r.text = g_people[static_cast<size_t>(P.now)].second;
        cpy_everything(r);
        return;
    }
    const std::string& model = g_people[static_cast<size_t>(P.now)].first;
    const uint32_t key = portrait_key(model);
    if (P.phase == 1) {
        if (g_job.kind != Job::None) return;  // going on, or being given back
        if (cc_look_now() != P.now || (P.ready < 0 && g_now - P.t > 20.0)) {
            const bool more = fit_of(model) != "seam" && P.again.insert(P.now).second;
            logf("editor entry: no portrait of %s: not on (%s)%s", model.c_str(), fit_of(model).c_str(), more ? ", once more after the others" : "");
            if (more) return P.left.push_back(P.now), next();
            tb_set_have(SU_TB_PORTRAIT, key, 3);
            return next();
        }
        if (!tb_ready() || !(g_subj.on || g_pe.on)) {
            P.ready = -1;
            if (g_now - P.t > 60.0) g_shots.err = "late", shots_off("no copy to take a picture of for 60 s");
            return;
        }
        if (P.ready < 0) P.ready = g_now;
        if (g_now - P.ready < std::max(0.6, static_cast<double>(g_tbt.cam_settle))) return;
        const bool ahead = g_hold.step == 3 && g_hold.actor == cc_pose_target() && g_now - g_hold.at > 0.15;
        if (!ahead && g_now - P.ready < 12.0) return;  // the head and the eyes are turned to the camera first
        if (!ahead) logf("editor entry: the portrait of %s is taken as they stand: the pose is not held (step %d)", model.c_str(), g_hold.step);
        TbItem it;
        it.key = key, it.name = model;
        if (!tb_shoot_one(it, 0, 0, SU_TB_PORTRAIT, P.ticket)) {
            if (tb_have(SU_TB_PORTRAIT, key) == 3) next();
            return;  // (busy: asked again)
        }
        P.phase = 2, P.last = g_now;
        return;
    }
    if (!tb_grabbed(P.ticket) && g_now - P.last < 10.0) return;
    logf("editor entry: portrait of %s in %.1f s", model.c_str(), g_now - P.t);
    next();
}
void shots_off(const char* why)
{
    if (!g_ed_shots) return;
    if (g_ed_people) {
        people_end();
        g_ed_shots = false;
        ++g_lists;
        logf("editor entry: portraits: %s, %d of %d done", why, g_shots.all - g_shots.left, g_shots.all);
        return;
    }
    tb_stop(why);
    g_tbr.want = false;
    CcView v;
    cc_build(v);
    tb_tick(v);  // its last look at the asks still out, before the gate shuts
    g_ed_shots = g_ed_cards = false;
    g_ed_card_keys.clear();
    logf("editor entry: pictures: %s, %d of %d taken", why, g_shots.all - g_shots.left, g_shots.all);
}
std::string op_shots(const Fields& j)
{
    if (!j.yes("on")) return shots_off("the window stopped them"), fine();
    if (!mm_tc_frames()) return g_shots.err = "no_frame", fail("no_frame");
    const Page* p = page_of(j.str("page", g_visit.page));
    if (!p || !g_visit.rules.page(p->id)) return fail("bad");
    if (!strcmp(p->id, "people")) {
        if (g_ed_shots) shots_off("asked again");
        if (g_job.kind != Job::None) return fail("busy");
        su_prev_back("portraits");
        g_shots = Shots{};
        g_ed_shots = people_begin();
        g_shots.all = g_shots.left = static_cast<int>(g_ppl.left.size());
        return Object().yes("ok", true).num("all", g_shots.all).done();
    }
    if (g_ed_people) shots_off("other pictures");
    if (!cc_is_wd(p->page)) return fail("bad");
    const int kind = p->page == P_WD - 2 ? K_TATTOO : kind_of(j.str("kind", g_visit.kind));
    if (kind < 0 || wardrobe_page(kind) != cc_wd_index(p->page) || !kind_ok(kind)) return fail("bad");
    su_prev_back("pictures");
    const CcView v = build_page(p->page, kind, -1, "");
    g_ed_card_keys.clear();
    if ((g_ed_cards = j.yes("cards")))
        for (const Card& c : cards_of(v, "")) g_ed_card_keys.insert(v.rows[shown_of(v, c)].key);
    g_visit.page = p->id, g_visit.kind = kind == K_TATTOO ? "" : kind_id(kind), g_visit.zone = -1;
    g_shots = Shots{};
    g_shots.t0 = g_now;
    g_tb_off = g_tb_all = false;
    g_ed_shots = true;
    g_shots.all = g_shots.left = shots_left();
    return Object().yes("ok", true).num("all", g_shots.all).done();
}
void shots_tick()
{
    if (!g_ed_shots || g_now < g_shots.next) return;
    g_shots.next = g_now + 0.25;
    if (!mm_tc_frames()) return g_shots.err = "no_frame", shots_off("LinkoArts gives no frames any more");
    if (g_ed_people) return people_tick();
    if (!cc_is_wd(g_cc.page)) return shots_off("another page");
    if (!g_tbl.cur) {  // the look is not known yet: what is missing cannot be said
        if (g_now - g_shots.t0 > 20.0) g_shots.err = "late", shots_off("the look was not read in 20 s");
        return;
    }
    const int left = shots_left();
    if (left != g_shots.left) g_shots.t0 = g_now;
    g_shots.left = left;
    g_shots.all = std::max(g_shots.all, left);
    if (!left) return shots_off("all there");
    if (g_now - g_shots.t0 > 45.0) g_shots.err = "late", shots_off("no new one in 45 s");
}
// Other players' bodies: skin tone and hair colour (edpeers.inc). No visit is needed.
std::string op_peers(const Fields& j)
{
    std::vector<EdPeer> now;
    if (const Json* list = j.get("list"); list && list->type == Json::Type::Array)
        for (const auto& x : list->items) {
            if (now.size() >= ED_PEERS_MOST) break;
            const std::string at = x.str("ped");
            EdPeer e;
            e.ped = static_cast<uintptr_t>(std::strtoull(at.c_str(), nullptr, 16));
            if (e.ped < 0x10000 || e.ped == real_player_ptr() || !(e.model = sk_model_of(e.ped)) || model_child(e.model)) continue;
            e.skin = sk_pair(static_cast<int>(std::clamp(x.num("tone"), -100.0, 100.0)), static_cast<int>(std::clamp(x.num("warm"), -100.0, 100.0)));
            for (const auto& line : x.list("hair"))
                if (line.size() < 1024) hc_read_line(line.c_str(), e.hair);
            for (int t = 2; t < HC_N; ++t) e.hair.t[t] = HcCol{};
            size_t lines = 0;
            for (const auto& line : x.list("lines"))
                if (++lines <= ED_LINES && line.size() < 256) e.line(line);
            now.push_back(std::move(e));
        }
    for (const auto& was : g_ed_peers)  // no longer named: the game's own comes back
        if (std::none_of(now.begin(), now.end(), [&](const EdPeer& e) { return e.ped == was.ped; })) g_sk_clear[was.model] = g_now + 20.0;
    g_ed_peers = std::move(now);
    g_ed_peers_at = g_now;
    return Object().yes("ok", true).num("n", static_cast<long long>(g_ed_peers.size())).done();
}

// ---- opening and closing ----
// Who the visit starts with. The engine remembers the person last worn on this PC, but neither whose clothes nor whose
// hair: on another character, or on the one of the other sex, that is somebody's head and body in the game's own clothes.
// A new character starts with a person whole; so does one whose person came without their clothes and with none picked.
bool start_due(bool followed)
{
    const int bit = g_cc_who == PERSCHAR_LUCIA ? 2 : 1;
    if (g_visit.fresh && !(g_visit.shown & bit)) return true;
    return followed && cc_look_now() >= 0 && g_full_model != lc_model() && g_wear.empty();
}
void start_tick()
{
    if (g_visit.dress <= 0 || g_job.kind != Job::None) return;
    if (g_now - g_visit.dress > 15.0) {
        g_visit.dress = 0;
        logf("editor entry: the person to start with could not be put on in 15 s");
        return;
    }
    if (load_step() || g_swapped || copy_lost() || g_cc.cmp || g_doll.st != CcDoll::On || !look_settled() || wd_copy_asking()) return;
    const auto all = people_for_us();
    int i = cc_look_now();
    if (std::find(all.begin(), all.end(), i) == all.end()) i = all.empty() ? -1 : all.front();
    g_visit.dress = 0;
    if (i < 0) return;
    Request r;
    r.op = "keep", r.json.type = Json::Type::Object;
    Json id;
    id.type = Json::Type::String, id.text = "m:" + g_people[static_cast<size_t>(i)].first;
    r.json.fields.emplace_back("id", id);
    std::string out;
    logf("editor entry: the visit starts with %s, whole", g_people[static_cast<size_t>(i)].first.c_str());
    if (op_keep(r, out)) g_job.start = true;
}
void begin_visit(bool followed = false)
{
    g_visit.dress = start_due(followed) ? g_now : 0;
    g_visit.shown |= g_cc_who == PERSCHAR_LUCIA ? 2 : 1;
    g_visit.on = true;
    g_visit.who = g_cc_who;
    g_visit.sliding.clear();
    g_cc_undo.clear(), g_cc_redo.clear(), g_cc_undo_key = 0;
    g_slider_page.clear();
    g_finish_open = true;  // the rows of proportions and of the skin's finish are among the page's
    g_visit.has_person = false;  // (another character may be played now)
    g_visit.first = cc_snap_take();
    full_snapshot(g_visit.first);
    g_cmp_first = &g_visit.first;
}
void end_visit()
{
    g_sunny = SunnyPlace{};
    shots_off("the window closed");
    g_shots = Shots{};
    g_visit = Visit{};
    g_ed_ratio = 0, g_ed_light = 0;
    g_cmp_first = nullptr;
    g_ed_on = g_ed_lead = false;
    own_window::opened(false);
}
bool op_open(const Request& q, std::string& out)
{
    if (const char* r = ready_code(); strcmp(r, "ok")) return out = fail(!strcmp(r, "no_player") ? "no_player" : "loading"), false;
    g_visit.rules = Rules::from(q.json.get("rules"));
    g_visit.page = q.json.str("page", "people");
    if (!page_of(g_visit.page) || !g_visit.rules.page(g_visit.page)) {
        g_visit.page.clear();
        for (const auto& p : PAGES)
            if (g_visit.page.empty() && g_visit.rules.page(p.id)) g_visit.page = p.id;
        if (g_visit.page.empty()) return out = fail("bad"), false;
    }
    if (g_visit.on) return out = fine(), false;  // new rules for the same visit
    if (own_open()) return out = fail("busy"), false;  // Modmee's own window is open: one at a time
    g_visit.fresh = q.json.yes("fresh"), g_visit.shown = 0;
    g_visit.lease.renew(g_now);
    g_ed_on = true;
    own_window::opened(true);
    tb_init();
    job(Job::Open, q.ticket);
    return true;
}
void answer(std::string text)
{
    const int32_t t = g_job.ticket;
    g_job = Job{};
    if (t) g_desk.finish(t, std::move(text));
}
void job_tick()
{
    const double age = g_now - g_job.t0;
    switch (g_job.kind) {
    case Job::None:
        return;
    case Job::Open:
        if (!g_cc.open) {
            if (age > 8.0) {
                logf("editor entry: could not open in 8 s");
                end_visit();
                return answer(fail("busy"));
            }
            if (!g_subj.on && !ch_hold()) tk_game_sample();
            cc_remember_entry();
            cc_toggle();
            return;
        }
        begin_visit();
        if (const Page* p = page_of(g_visit.page)) g_cc.page = p->page;
        logf("editor entry: opened on '%s' (%s)", g_visit.page.c_str(), g_visit.rules.net ? "a server's rules" : "single player");
        return answer(fine());
    case Job::Look: {
        if (age < 0.4 || (!look_settled() && age < LOOK_WAIT) || (load_step() && age < LOOK_WAIT)) return;
        if (g_job.giving_back) {
            g_cc_redo.clear();
            if (g_job.again > 0) {  // by chance: somebody else instead
                const int32_t ticket = g_job.ticket;
                const int again = g_job.again - 1;
                const bool face = g_job.face;
                g_job = Job{};
                std::string out;
                if (!random_person(ticket, face, again, out)) g_desk.finish(ticket, std::move(out));
                return;
            }
            return answer(fail(g_job.code.c_str()));
        }
        const std::string fault = age >= LOOK_WAIT && !look_settled() ? std::string("not on in time") : look_fault(g_job.person);
        const std::string name = g_job.person >= 0 ? g_people[static_cast<size_t>(g_job.person)].first : std::string();
        if (!fault.empty()) {
            const bool refused = g_job.person >= 0 && g_people_refused.count(cc_people_hashes()[static_cast<size_t>(g_job.person)]);  // the engine's own check: never again
            const bool late = !refused && (fault == "not on in time" || fault == "another look is on");
            logf("editor entry: %s is not kept: %s", name.empty() ? "the look" : name.c_str(), fault.c_str());
            if (!name.empty() && !late) fit_note((g_cc_who == PERSCHAR_JASON ? "j:" : "l:") + name, "seam");
            g_visit.random_face = false;
            lc_cancel();
            const size_t before = g_job.undo;
            if (g_cc_undo.size() > before) {
                one_step(before);
                cc_undo(false);
            }
            g_job.giving_back = true, g_job.code = late ? "late" : "seam", g_job.t0 = g_now;
            return;
        }
        if (!name.empty()) fit_note((g_cc_who == PERSCHAR_JASON ? "j:" : "l:") + name, "ok");
        if (g_visit.random_face) {
            g_visit.random_face = false;
            if (!cc_face_wait()) cc_random_face();
            cc_random_body();
        }
        not_offered_clean();
        one_step(g_job.undo);
        if (g_job.start) {
            g_visit.first = cc_snap_take();
            full_snapshot(g_visit.first);
            g_cc_undo.clear(), g_cc_redo.clear(), g_cc_undo_key = 0;
        }
        return answer(fine());
    }
    case Job::Restore:
        if (age < 0.4 || (!look_settled() && age < LOOK_WAIT)) return;
        return answer(fine());
    case Job::Close: {
        if (!g_cc.open) {
            end_visit();
            return answer(fine());
        }
        if (!look_settled() && age < LOOK_WAIT) return;
        if (!g_job.keep && !g_job.giving_back) {
            put_first();
            g_job.giving_back = true;
            return;
        }
        if (g_job.giving_back && age < 0.4) return;
        if (cc_face_wait() && age < LOOK_WAIT) return;
        const bool now = g_wd_close_fit.take(g_job.undo != ~size_t(0));  // a piece still going on is not cut short
        g_job.undo = ~size_t(0);
        if (!now && age < LOOK_WAIT) return;
        cc_toggle();
        if (!g_cc.open) {
            logf("editor entry: closed, %s", g_job.keep ? "kept" : "everything given back");
            end_visit();
            return answer(fine());
        }
        if (age > LOOK_WAIT) return answer(fail("busy"));
        return;
    }
    }
}

// A character of an older server as a text of today (old_look.inc): nothing is put on or written, the window may be shut.
std::string op_old_look(const Fields& j)
{
    if ((!g_wd_slots_done || !g_wd_extra_done) && !g_wd_unavailable || g_cc_ctls.empty() || g_people.empty()) return fail("loading");
    old_look::Given g;
    const uint64_t model = strtoull(j.str("model").c_str(), nullptr, 16);
    for (const auto& [name, label] : g_people)
        if (model && vise::game::model_hash64(name.c_str()) == model) g.person = name;
    if (g.person.empty()) return fail("gone");
    g.body = j.str("body"), g.text = j.str("text");
    for (const std::string& word : j.list("wear"))
        if (Item i; old_look::piece(word, i) && !in(zt::CHILD_ITEMS, i.h)) g.worn.push_back(i);
    if (g.text.empty()) {
        std::vector<std::filesystem::path> files{cc_char_file_of(PERSCHAR_LUCIA), cc_char_file_of(PERSCHAR_JASON)};
        for (int n = 1; n <= 40; ++n) files.push_back(cc_slot_file(n));
        for (const auto& file : files) {
            FILE* f = _wfopen(file.c_str(), L"rb");
            if (!f) continue;
            std::string profile(256 * 1024, '\0');
            profile.resize(fread(profile.data(), 1, profile.size(), f));
            fclose(f);
            if (g.own = old_look::own_lines(g, profile); g.own.empty()) continue;
            logf("editor entry: %ls is of the same character: its face and colours are taken", file.filename().c_str());
            break;
        }
    }
    const std::string text = old_look::compose(g,
        [](uint32_t h) { const auto* x = wd_extra(h); return x ? static_cast<int>(x->kind) : -1; },
        [](uint32_t h) { const auto* p = wd_find(h); return p ? static_cast<int>(p->cat) : -1; },
        [](uint32_t h) { return wd_kind_of(h); },
        [](uint32_t id) { return std::any_of(g_cc_ctls.begin(), g_cc_ctls.end(), [&](const CcCtl& c) { return c.id == id && !cc_hidden(c); }); },
        [](uint32_t h) {
            // The clothes a new game gives them; their bodies are story_body's, and orig.inc keeps what this PC's save had.
            constexpr uint32_t GIVEN[] = {0x18cd978du, 0x4f4a1246u, 0x6539db49u, 0xc3705dc9u, 0xdaf6ac13u, 0xdc09f658u,
                                          0x5f119040u, 0x683e9b0au, 0x6f26d753u, 0xafec22c6u, 0xf454bfe1u};
            const auto is = [&](const auto& i) { return i.h == h; };
            const auto &l = orig_read(PERSCHAR_LUCIA), &j = orig_read(PERSCHAR_JASON);
            return std::find(std::begin(GIVEN), std::end(GIVEN), h) != std::end(GIVEN) ||
                   std::any_of(std::begin(story_body::lucia), std::end(story_body::lucia), is) ||
                   std::any_of(std::begin(story_body::jason), std::end(story_body::jason), is) ||
                   std::any_of(l.before.begin(), l.before.end(), is) || std::any_of(l.deflt.begin(), l.deflt.end(), is) ||
                   std::any_of(j.before.begin(), j.before.end(), is) || std::any_of(j.deflt.begin(), j.deflt.end(), is);
        });
    const int sex = cc_sex(g.person, cc_tag(g.person));
    logf("editor entry: a character of an older server: %s, %zu pieces, a text of %zu bytes - made one of %zu bytes", g.person.c_str(), g.worn.size(), g.text.size(), text.size());
    return Object().yes("ok", true).str("text", text).str("body", sex == 1 ? "female" : sex == 2 ? "male" : "").done();
}
#ifdef LINKOARTS_OWN_WINDOW
// The server lets this account have Modmee's own window, or no more: then it closes as its key would close it.
std::string op_own_window(const Fields& j)
{
    const bool on = j.yes("allow");
    if (on != own_window::allowed) {
        if (!on && own_open()) cc_toggle();
        own_window::allowed = g_cfg.own_panel = on;
        own_window::rules();
        logf("editor entry: Modmee's own window is %s", on ? "allowed" : "off");
    }
    return Object().yes("ok", true).yes("allow", on).done();
}
#endif
void carry_out(const Request& q)
{
    std::string out;
    const std::string& op = q.op;
    const auto done = [&](std::string s) { g_desk.finish(q.ticket, std::move(s)); };
    if (op == "ping") return done(fine());
    if (op == "peers") return done(op_peers(q.json));
    if (op == "worn") return done(op_worn(q.json));
    if (op == "old_look") return done(op_old_look(q.json));
#ifdef LINKOARTS_OWN_WINDOW
    if (op == "own_window") return done(op_own_window(q.json));
#endif
#ifdef LINKOARTS_PROBE
    if (op == "sexes") return done(op_sexes());
#endif
    if (op == "open") {
        if (g_job.kind != Job::None) return done(fail("busy"));
        if (!op_open(q, out)) done(out);
        return;
    }
    if (!g_visit.on || !g_cc.open) return done(fail("closed"));
    if (op == "close") {
        if (g_job.kind == Job::Close) return done(fail("busy"));
        shots_off("the window closes");
        if (g_job.kind != Job::None) g_desk.finish(g_job.ticket, fail("closed"));  // what was going on is taken along or given back
        cc_cmp(false);
        su_prev_back("the window closed");
        job(Job::Close, q.ticket);
        g_job.keep = q.json.yes("keep", true);
        return;
    }
    if (op == "cam") return done(g_ed_people ? fail("busy") : op_cam(q.json));
    if (op == "light") return done(op_light(q.json));
    if (load_step() || g_visit.who != g_cc_who || g_swapped || copy_lost()) return done(fail("busy"));  // (what is asked now is meant for the one played now)
    if (op == "pages") return done(op_pages());
    if (op == "settings") return done(op_settings());
    if (op == "text" && g_ed_people) return done(fail("busy"));  // somebody else is on for their portrait
    if (op == "shots") return done((g_job.kind != Job::None && !g_ed_people) || g_cc.cmp ? fail("busy") : op_shots(q.json));
    if (op != "styles" && op != "sliders" && op != "text" && !(op == "items" && q.json.yes("peek"))) shots_off(("asked for " + op).c_str());
    if (op == "items") return done(op_items(q.json));
    if (op == "styles") return done(op_styles(q.json));
    if (op == "sliders") return done(op_sliders(q.json));
    if (op == "untry") return su_prev_back("the mouse went off"), done(fine());
    if (op == "compare") {
        if (g_job.kind != Job::None) return done(fail("busy"));
        su_prev_back("compare");
        if (q.json.yes("on") == g_cc.cmp) return done(fine());
        job(Job::Restore, q.ticket);  // another person may have to go on: the answer comes when they stand there
        cc_cmp(q.json.yes("on"));
        return;
    }
    if (g_job.kind != Job::None || g_cc.cmp) return done(fail("busy"));
    if (op != "set" && op != "colour" && op != "pull") g_visit.sliding.clear();
    if (op == "try") return done(op_try(q.json));
    if (op == "keep") {
        if (!op_keep(q, out)) done(out);
        return;
    }
    if (op == "set") return done(op_set(q.json));
    if (op == "pull") return done(op_pull(q.json));
    if (op == "reset") return done(op_reset(q.json));
    if (op == "colour") return done(op_colour(q.json));
    if (op == "text") return done(op_text());
    if (op == "setting") {
        if (!op_setting(q, out)) done(out);
        return;
    }
    if (op == "wear") {
        if (!op_wear(q, out)) done(out);
        return;
    }
    if (op == "random") {
        if (!op_random(q, out)) done(out);
        return;
    }
    if (op == "undo" || op == "redo") {
        const bool redo = op == "redo";
        if ((redo ? g_cc_redo : g_cc_undo).empty()) return done(fine());
        su_prev_back("undo");
        cc_undo(redo);
        job(Job::Restore, q.ticket);
        return;
    }
    if (op == "restore") {
        new_step();
        put_first();
        one_step(g_cc_undo.size() - 1);
        job(Job::Restore, q.ticket);
        return;
    }
    done(fail("bad"));
}

// The window takes the mouse and the keys, so the game takes the player for gone and starts its idle camera: its black
// bars lie over the picture.
void idle_cam_off()
{
    static double next = 0, asked = -1;
    static bool said = false;
    if ((!g_visit.on && !own_open()) || g_now < next) return;
    next = g_now + 0.25;
    vise::NativeCall ic{};
    const bool idle = call(0x7A1B32DF74B52D9AULL, ic) && ic.return_i32() != 0;  // CAMERA::IS_CINEMATIC_IDLE_CAM_RENDERING
    if (!idle) {
        if (asked >= 0) logf("editor entry: the game's idle camera is off %.2f s after it was asked to go", g_now - asked);
        asked = -1, said = false;
        return;
    }
    if (asked < 0) asked = g_now;
    if (!said && g_now - asked > 5.0) said = true, logf("editor entry: the game's idle camera does not go");
    if (said) return;
    vise::NativeCall off{};
    call(0x2C3F3E766539A5C9ULL, off);  // CAMERA::_TRIGGER_CINEMATIC_CAM_EXIT
}
// The played character was changed under the open window (a man or a woman was chosen): the editor's copy is theirs from
// then on. While a copy stands, the engine does not look at who is played, so it is asked for here.
void follow_played()
{
    static uint32_t seen = 0;
    static double since = 0;
    g_swapped = false;
    const uint32_t who = g_visit.on && g_cc.open && g_subj.on && !g_pe.on && g_job.kind != Job::Close ? played_character() : 0;
    if (!lookapi::story_who(who) || who == g_subj.real_who || !story_model(who, real_player_ptr())) {
        seen = 0;
        return;
    }
    g_swapped = true;
    if (seen != who) seen = who, since = g_now;
    if (g_now - since < 0.5) return;
    shots_off("another character is played");
    if (g_job.kind != Job::None || g_cc.cmp || g_doll.st != CcDoll::On || ol_busy()) return;  // what is going on ends first
    logf("editor entry: %08x is played now, not %08x: the editor's copy goes with them", who, g_subj.real_who);
    const uint32_t was = std::exchange(g_subj.real_who, who);
    cc_who_ask(who == PERSCHAR_LUCIA ? 1 : 2);
    if (g_doll.want_who != who) g_subj.real_who = was;  // not now: asked again
}
// The visit: called by cc_tick where the panel's clicks are carried out. Only there the script that owns the editor's copy
// is sure to be the one running, and a copy may be touched from no other.
void work()
{
    if (g_visit.on && !g_cc.open && g_job.kind != Job::Close) {  // the editor closed itself (a load, the character gone)
        logf("editor entry: the editor closed by itself");
        if (g_job.ticket) g_desk.finish(g_job.ticket, fail("closed"));
        g_job = Job{};
        end_visit();
    }
    idle_cam_off();
    follow_played();
    if (g_visit.on && g_visit.who != g_cc_who && !load_step() && lookapi::story_who(g_cc_who) && g_job.kind == Job::None) {
        logf("editor entry: another character is played, the visit goes on with them");
        begin_visit(true);
    }
    if (g_visit.on && g_job.kind != Job::Close && g_visit.lease.lost(g_now, LOST)) {
        logf("editor entry: no call for %.0f s, the window is gone: closed, what was chosen stays", LOST);
        shots_off("the window is gone");
        if (g_job.ticket) g_desk.finish(g_job.ticket, fail("closed"));
        cc_cmp(false);
        su_prev_back("the window is gone");
        job(Job::Close, 0);
    }
    if (g_cc.open && !g_visit.on && g_job.kind == Job::None && !g_cfg.own_panel) {  // opened late, for a window that gave up
        logf("editor entry: opened with nobody asking any more: closed");
        cc_toggle();
    }
    job_tick();
    if (g_visit.on) asked_tick();
    if (g_visit.on) start_tick();
    if (g_visit.on) shots_tick();
    pose_tick();
    Request q;
    for (int n = 0; n < 8 && g_desk.take(q, g_now); ++n) {
        carry_out(q);
        if (g_job.kind != Job::None && g_job.ticket == q.ticket) break;  // (the desk knows one long one at a time)
    }
}
// Every tick of the mod, whatever script runs it: nothing here touches the editor's copy.
void tick()
{
    if (g_called.exchange(false) || g_load_screen || g_load_now) g_visit.lease.renew(g_now);
    if (!g_ed_peers.empty() && g_now - g_ed_peers_at > ED_PEERS_KEEP) {
        for (const auto& e : g_ed_peers) g_sk_clear[e.model] = g_now + 20.0;
        g_ed_peers.clear();
    }
    ed_peers_tick();
    if (!g_visit.on && g_job.kind == Job::None && strcmp(ready_code(), "ok")) {  // cc_tick may not run at all yet: answered here
        Request q;
        for (int n = 0; n < 8 && g_desk.take(q, g_now); ++n) carry_out(q);
    }
    refresh_state();
}

void publish()
{
    char v[32];
    snprintf(v, sizeof v, "%p", static_cast<const void*>(&g_table));
    SetEnvironmentVariableA("MODMEE_EDITOR_API", v);
    logf("editor entry: version %u at %s (MODMEE_EDITOR_API)", VERSION, v);
}
void withdraw()
{
    SetEnvironmentVariableA("MODMEE_EDITOR_API", nullptr);
    g_desk.clear("closed");
}

}  // namespace editapi

// The editor's copy goes to the sunny place near by and looks into the light; with none near it stays in the played
// character's own place. Told from the script the copy is made in: the rays are natives.
float ed_into_light(vise::Vec3& pos)
{
    auto& k = editapi::g_sunny;
    if (!k.asked || std::hypot(k.of.x - pos.x, k.of.y - pos.y) > 3.f || std::fabs(k.of.z - pos.z) > 3.f) {
        k.asked = true, k.of = pos;
        k.at = sunny::find({pos.x, pos.y, pos.z + 1.f}, [](const sunny::P& a, const sunny::P& b, sunny::P* at) {
            return tb_ray(a.data(), b.data(), at ? at->data() : nullptr);
        });
        if (k.at.found)
            logf("stand-in: a sunny place %.1f m away (%d rays, %d with no answer)", std::hypot(k.at.x - pos.x, k.at.y - pos.y), k.at.rays, k.at.mute);
        else
            logf("stand-in: no sunny place near (%d rays, %d with no answer) - in the played character's own place", k.at.rays, k.at.mute);
    }
    if (k.at.found) pos.x = k.at.x, pos.y = k.at.y, pos.z += k.at.up;
    return sunny::SOUTH;
}
float ed_lamp()
{
    if (!g_ed_on) return 1.f;
    if (g_ed_light > 0) return g_ed_light;
    static double next = -1;
    static int hour = 12;
    if (g_now >= next || g_now < next - 2.0) {  // the mod makes it noon a moment after the window opens
        vise::NativeCall nc{};
        if (call(0x3D4E6E6637D30DF7ULL /* GET_CLOCK_HOURS */, nc)) hour = nc.return_i32();
        next = g_now + 1.0;
    }
    return sunny::lamp(hour, editapi::g_sunny.at.found);
}

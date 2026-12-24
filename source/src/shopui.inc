// ------------------------------------------------------------------------------------------------
// The editor drawn the way the game's own shops are drawn (branch shop-ui): a see-through panel on the left over
// the live picture, the categories as a strip of tabs (LB / RB), one list with a white bar on the chosen row, a
// counter under it, what is going on at the panel's foot and the buttons to press at the bottom right.
// The character stands in the open part of the screen, where the game's picture shows (the editor's camera puts
// them there: cc_lay().hx0 .. hx1).
//
// Drawn with Direct2D + DirectWrite into a 32-bit bitmap with its own see-through-ness (premultiplied alpha) and
// handed to the window with UpdateLayeredWindow: the panel can be half see-through, its words are smooth, and
// where nothing is drawn (alpha 0) the mouse goes on to the window below (turning the view, the body dots).
// The same picture can be written to a PNG (su_save_png): pictures of the editor without the game in front.
//
// Panel thread only (everything here keeps state for the one panel). Needs: CcRow, CcView, CcWin g_ccw, cc_px,
// cc_w, cc_chips, cc_ev - nothing of the game.
// ------------------------------------------------------------------------------------------------
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")

std::vector<std::string> su_chips_of(const CcRow& r);  // creator.inc: the choices of a row of choices or an option row
bool su_row_deletable(const CcRow& r);                 // creator.inc: the row can be removed (a saved character: Delete / a click)
// ---- the layout (also what the editor's camera aims into: the open part, hx0 .. hx1) ----
struct CcLay {
    int head, foot, tabw, tabh, cx, cw, top, bot;
    int hx0, hx1;   // the open part: the game's picture with the character
    int pw;         // the panel's width
    int tab_y, sub_y, list_x0, list_x1, cnt_y, note_y, prompt_y;
    bool subs;      // the chosen category has parts (Body): a second, smaller strip
    int kind_y;     // ui3: the page's kinds strip (Clothes: Tops...) - under the group's strip when a page has both
    bool both;      // ui3: the group's pages strip and the page's kinds strip, one above the other
    int chip_y;     // ui1: the "wearing now" chips stand here (when there are any), the list under them
    bool chips;
};
// the tab index -> top level index (a tab whose name starts with a space is a part of the one before it)
inline bool su_is_sub(const std::string& t) { return !t.empty() && t[0] == ' '; }
int su_group_of(const CcView& v, int tab)
{
    int g = -1;
    for (int i = 0; i <= tab && i < static_cast<int>(v.tabs.size()); ++i)
        if (!su_is_sub(v.tabs[i]))
            g = i;
    return g;
}
bool su_group_has_subs(const CcView& v, int g)
{
    return g >= 0 && g + 1 < static_cast<int>(v.tabs.size()) && su_is_sub(v.tabs[g + 1]);
}
// subs: the chosen category has parts (a second strip). The game thread's camera calls cc_lay() (no parts: it only
// wants hx0 / hx1, which do not depend on them) and must never read the panel's view; the panel thread uses su_lay().
int su_rail_w() { return cc_px(96); }  // ui1 snap 2b: the categories' rail (the panel's left edge)
CcLay su_lay_of(bool subs, bool chips = false, bool both = false)
{
    CcLay L{};
    const int W = std::max(1, g_ccw.W), H = std::max(1, g_ccw.H);
    // ui1 snap 2b: wider, for a grid of picture cards; the categories are a rail of
    // icons down the left edge, so the parts' strip and the list move up into the old strip's place
    L.pw = std::clamp(W * 37 / 100, cc_px(640), cc_px(860));
    L.head = cc_px(132);
    L.tab_y = cc_px(124);
    L.subs = subs;
    L.sub_y = L.tab_y;
    L.both = subs && both;  // ui3: Hair and beard (kinds) is also the first page of HAIR (Makeup, Tattoos): both strips
    L.kind_y = L.both ? L.sub_y + cc_px(36) : L.sub_y;
    L.top = (L.subs ? L.kind_y + cc_px(44) : L.tab_y + cc_px(4));
    L.chips = chips;  // ui1: a line of "wearing now" chips over the list
    L.chip_y = L.top;
    if (chips)
        L.top += cc_px(46);
    L.list_x0 = su_rail_w() + cc_px(28);
    L.list_x1 = L.pw - cc_px(34);
    L.cx = L.list_x0;
    L.cw = L.list_x1 - L.list_x0;
    L.foot = cc_px(118);
    L.note_y = H - cc_px(96);
    L.cnt_y = L.note_y - cc_px(44);
    L.bot = L.cnt_y - cc_px(14);
    L.prompt_y = H - cc_px(64);
    L.tabw = L.pw;  // (old name: the left part that is not the game's picture)
    L.tabh = cc_px(34);
    L.hx0 = L.pw;
    L.hx1 = W;
    return L;
}
CcLay cc_lay() { return su_lay_of(false); }
CcLay su_lay()  // panel thread only
{
    const CcView& v = g_ccw.v;
    const bool grp = su_group_has_subs(v, su_group_of(v, v.tab));
    return su_lay_of(!v.kinds.empty() || grp, !v.worn.empty(), v.ui3 && !v.kinds.empty() && grp);
}
int su_help_h(const std::string& t);  // a line of help: as many lines as its words need (below)
bool su_help_ready();                 // its font is there (before that every help line counts as one line)
// ui1 snap 2b: the piece cards' grid - SU_GRID_COLS a line, each a square picture with its name and styles under it
constexpr int SU_GRID_COLS = 3;
struct SuGrid {
    float gap, cw, pic, h;
};
SuGrid su_grid()
{
    const CcLay L = cc_lay();
    SuGrid g{};
    g.gap = static_cast<float>(cc_px(12));
    const int cols=g_ccw.v.card_style ? 2 : SU_GRID_COLS;
    g.cw = (static_cast<float>(L.list_x1 - L.list_x0) - g.gap * (cols - 1)) / cols;
    g.pic = g.cw - static_cast<float>(cc_px(14));
    g.h = g.pic + static_cast<float>(cc_px(14 + 58));
    return g;
}
int su_measure_line(const std::vector<CcRow>& rows, size_t first);
int su_card_line_h()
{
    const SuGrid g = su_grid();
    return static_cast<int>(g.h + g.gap);
}
inline bool su_is_card(const CcRow& r) { return r.kind == 6 && (r.pic == 50 || r.pic == 51 || r.pic == 52); }
// ui3 (12-19): a place of the Character page's strip of saved characters (kind 8, gx its column: 4 to a line; pic 3 used, 6 empty)
inline bool su_is_tile(const CcRow& r) { return r.kind == 8 && r.gx >= 0; }
int cc_row_h(const CcRow& r)
{
    static const float HGT[10] = {52, 66, 44, 56, 30, 50, 50, 54, 84, 56};  // ui1: 8 a card (Character page), 9 a row of filter chips
    if (r.kind == 6 && r.pic == 50)  // ui1 snap 2: a piece card, the first of its line in the grid: the line's height
        return su_card_line_h();
    if (r.kind == 6 && (r.pic == 51 || r.pic == 52))  // one more style of it (a swatch on the card); a card further along the line
        return 0;
    if (su_is_tile(r))  // ui3: a place of the strip - the first of its line of 4 carries the line's height
        return r.gx == 0 ? cc_px(128) : 0;
    if (r.kind==4 && r.pic==98) return cc_px(334);
    if (r.kind==0 && r.pic==99) return cc_px(50);
    if (r.kind==0 && r.pic==96) return cc_px(142);
    if (r.kind==0 && r.pic==97) return cc_px(67);
    if (r.kind==5 && r.pic==22) return cc_px(72);  // hair controls and the four strand ramps
    if (r.kind==7 && r.pic==60) return cc_px(240);
    if (r.kind == 4 && r.pic == 30)  // the colour wheel
        return cc_px(250);
    if (r.kind == 4 && r.pic == 90)  // Garment Studio: the preview picture
        return cc_px(340);
    if (r.kind == 4 && r.pic == 40)  // an empty list
        return cc_px(170);
    if (r.kind == 4)
        return su_help_h(r.text);
    return cc_px(HGT[r.kind >= 0 && r.kind < 10 ? r.kind : 0]);
}
// Panel thread only. All geometry consumers share this measurement.
const modmee::panel::Layout& su_layout()
{
    static modmee::panel::Layout layout;
    struct Key {
        uint32_t ver;
        size_t count;
        float scale;
        int width,height;
        int cardStyle;
        bool open,fonts;
        bool operator==(const Key&) const = default;
    };
    static Key prior{};
    const auto& w=g_ccw;
    const auto& rows=w.v.rows;
    const Key key{w.v.ver,rows.size(),w.s,w.W,w.H,w.v.card_style,w.v.open,su_help_ready()};
    if (!(prior==key)) {
        layout.build(static_cast<int>(rows.size()),[&](int i){
            const auto& r=rows[i];
            return r.kind==6 && r.pic==50 ? su_measure_line(rows,i) : cc_row_h(r);
        });
        prior=key;
    }
    return layout;
}
int cc_row_y(int i) { return su_layout().top(i); }
// ui1 snap 2: the card a row is drawn in (a style of a piece card is drawn as a swatch of the card's first line)
int su_card_head(const CcView& v, int i)
{
    while (i > 0 && i < static_cast<int>(v.rows.size()) && v.rows[i].kind == 6 && v.rows[i].pic == 51)
        --i;
    return i;
}
// where row i's line starts in the list: a card further along a line of the grid stands at the top of the line
int su_row_top(const CcView&, int i) { return su_layout().top(i); }
int su_row_hh(const CcView&, int i) { return su_layout().extent(i); }
// the last line of the card that starts at row i
int su_card_end(const CcView& v, int i)
{
    int e = i;
    while (e + 1 < static_cast<int>(v.rows.size()) && v.rows[e + 1].kind == 6 && v.rows[e + 1].pic == 51)
        ++e;
    return e;
}
// Use the exact same swatch for the painter and the stock-first capture queue.
int su_card_shown(const CcView& v, int i, int end)
{
    if (v.sel >= i && v.sel <= end) return v.sel;
    for (int q=i; q<=end; ++q)
        if (v.rows[q].on) return q;
    return i;
}
void cc_track(const CcLay& L, int& x0, int& x1)  // a slider's bar, left and right end
{
    x0 = L.list_x0 + cc_px(18);
    x1 = L.list_x1 - cc_px(18);
}
// motion (panel thread): the list glides to where it should stand, and the chosen row's white bar slides over from the
// last one, as a shop's menu does. w.scroll is where the list should be; g_sua.scroll is where it is drawn (and clicked).
struct SuAnim {
    float scroll = 0, bar_y = -1, bar_h = 0;  // bar: in the list's own pixels (scroll not taken off)
    double t = 0;       // (these times: su_motion_ms)
    bool busy = false;  // still moving: the panel is drawn again next time round
    bool over = false;  // what moves is not (only) the list: the whole picture is drawn again
    ULONGLONG again = 0;  // nothing moves, but the picture is another one from this moment on (GetTickCount64; 0: never)
    bool covered = false;  // a curtain hangs or RESET waits for its second press: no row is lit under a mouse that rests
    double page_t = 0;  // a new page came: its list fades and rises in (160 ms)
    float rise = 0;        // how far below its place the list is drawn now (the fade's rise): clicks follow it
    // ui1: the loading curtain over the picture - on at once (nothing half made may show), off in 220 ms once the copy is calm
    float curtain = 0;
    double curtain_t = 0;
    int load = 0, load_slot = 0, load_ms = 0;  // what the card said last (it stays on the card while the curtain fades)
    std::string load_who, load_how;
    uint32_t load_key = 0;  // ui2: the portrait of the one coming in
} g_sua;
bool g_su_still = false;
// The clock of the menu's own movement, in ms. GetTickCount64 goes in steps of 15.6 ms: a list that was drawn every 15 ms
// stood still in one picture and went two steps in the next. smooth_motion=0: that clock, as before.
constexpr double SU_STEP_MS = 7;  // from one picture of a movement to the next
// A picture that took long to draw is not followed at once by the next one: at most half of this thread's time goes into
// them, and the wait is never longer than the 15 ms of before.
double su_step_ms(double cost) { return std::max(SU_STEP_MS, std::min(2 * cost, cost + 15)); }
double su_motion_ms()
{
    if (!g_cfg.smooth_motion)
        return static_cast<double>(GetTickCount64());
    static double per = 0;
    LARGE_INTEGER t{};
    if (per == 0) {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        per = f.QuadPart > 0 ? 1000.0 / static_cast<double>(f.QuadPart) : 0;
    }
    if (per == 0 || !QueryPerformanceCounter(&t))
        return static_cast<double>(GetTickCount64());
    return static_cast<double>(t.QuadPart) * per;
}
// Wait for the next picture of a movement, or for a message. A wait of 15 ms ends at a step of Windows' clock, up to
// 16 ms late; this timer keeps the time. false: there is no such timer (before Windows 10 1803), nothing was waited.
bool su_pace(HANDLE timer, double ms)
{
    LARGE_INTEGER due{};
    due.QuadPart = -static_cast<LONGLONG>(std::clamp(ms, 0.5, 15.0) * 10000.0);  // in 100 ns, from now
    if (!timer || !SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
        return false;
    MsgWaitForMultipleObjects(1, &timer, FALSE, 15, QS_ALLINPUT);
    return true;
}
// The picture is another one from this moment on though nothing moves: a spinner's next dot, a question that runs out.
void su_again_at(ULONGLONG t)
{
    if (!g_sua.again || t < g_sua.again)
        g_sua.again = t;
}
int su_scroll_now() { return static_cast<int>(std::lround(g_sua.scroll - g_sua.rise)); }
bool cc_sbar(const CcLay& L, int& bh, int& by)
{
    const int total = cc_row_y(static_cast<int>(g_ccw.v.rows.size())), room = L.bot - L.top;
    if (total <= room || room <= 0)
        return false;
    bh = std::max(cc_px(30), room * room / total);
    by = L.top + (room - bh) * std::clamp(su_scroll_now(), 0, total - room) / std::max(1, total - room);
    return true;
}
int cc_sbar_scroll(const CcLay& L, int bh, int y)
{
    const int total = cc_row_y(static_cast<int>(g_ccw.v.rows.size())), room = L.bot - L.top;
    const long long span = std::max(0, total - room);
    return static_cast<int>(std::clamp(static_cast<long long>(y - L.top) * span / std::max(1, room - bh), 0LL, span));
}

// ---- names on the strip: short, in capitals ----
std::string su_upper(std::string s)
{
    for (char& c : s)
        if (c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 32);
    return s;
}
std::string su_tab_name(const std::string& raw, bool shortname)
{
    std::string t = raw;
    while (!t.empty() && t[0] == ' ')
        t.erase(0, 1);
    size_t k = 0;  // "3  Hair and beard": the number goes
    while (k < t.size() && t[k] >= '0' && t[k] <= '9')
        ++k;
    if (k && k + 1 < t.size() && t[k] == ' ')
        t = t.substr(t.find_first_not_of(' ', k));
    if (!shortname)
        return t;
    static const std::pair<const char*, const char*> SHORT[] = {
        {"Someone's look", "Look"}, {"Hair and beard", "Hair"}, {"Makeup and nails", "Makeup"}, {"Jewellery and accessories", "Accessories"},
        {"Fit and motion", "Fit & motion"}, {"Saved characters", "Saved"}, {"More sliders", "More"}, {"Belly and waist", "Belly"},
        {"Hips and butt", "Hips"}, {"Arms and shoulders", "Arms"}, {"Neck and head", "Neck"}, {"Choose who to edit", "People"},
        {"Their look", "Their look"}};
    for (const auto& p : SHORT)
        if (t == p.first)
            return su_upper(p.second);
    return su_upper(t);
}

// ---- Direct2D / DirectWrite: made once per panel thread, the bitmap per size ----
enum SuFont { SF_EYEBROW, SF_TITLE, SF_SUB, SF_TAB, SF_SUBTAB, SF_ROW, SF_ROW_B, SF_VALUE, SF_HEAD, SF_HELP, SF_PROMPT, SF_GLYPH, SF_ICON, SF_COUNT, SF_NOTE, SF_HELPW, SF_NOTEW, SF_EMOJI, SF_BIGICON, SF_RAIL, SF_RAILT, SF_CARD, SF_CARD_B, SF_STYLE, SF_N };
struct SuGfx {
    ID2D1Factory* f = nullptr;
    IDWriteFactory* dw = nullptr;
    ID2D1DCRenderTarget* rt = nullptr;
    IDWriteTextFormat* fmt[SF_N] = {};
    IDWriteInlineObject* ell[SF_N] = {};
    float fmt_s = 0;
    HDC mem = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ old = nullptr;
    void* bits = nullptr;
    int W = 0, H = 0;
    bool ok = false;
} g_su;
template <class T> void su_rel(T*& p)
{
    if (p)
        p->Release();
    p = nullptr;
}
// Garment Studio (garment_studio.inc): the private preview of a fitted garment. The game thread draws it into these
// pixels (premultiplied BGRA); the panel thread turns them into a bitmap of its own render target.
struct SuStudioPicture {
    std::mutex mu;
    uint32_t version = 0;  // the game thread's latest picture
    int w = 0, h = 0;
    std::vector<uint32_t> bgra;
    uint32_t shown = 0;  // panel thread: the picture in bm
    ID2D1Bitmap* bm = nullptr;
    ID2D1RenderTarget* owner = nullptr;
} g_su_studio;
// ---- ui1 snap 2 / ui2: a card's picture, from <g_su_thumb_dir><body>\<key>.png - a capture of the piece on the
// editor's copy (thumbs.inc), one folder per body (female, male, other) and one for the characters' portraits. Looked for
// once, again 10 s later while it is missing, and at once when the game says a new picture was taken (CcView::tgen).
// Bitmaps belong to the render target (freed with it).
std::wstring g_su_thumb_dir;  // set by the game (the mod's folder\modmee_thumbs\) or the harness; empty: no pictures
constexpr int SU_TB_PORTRAIT = 9;  // the portraits' folder
const wchar_t* su_tb_folder(int body) { return body == 1 ? L"female" : body == 2 ? L"male" : body == SU_TB_PORTRAIT ? L"portraits" : L"other"; }
struct SuThumb {
    ID2D1Bitmap* bm = nullptr;
    ULONGLONG tried = 0;
};
std::unordered_map<uint64_t, SuThumb> g_su_thumbs;
// Keep decoded local pictures separate from failed reads. A scrolling page
// of missing art should neither evict the visible cards nor retry every frame.
std::unordered_map<uint64_t, ULONGLONG> g_su_missing;
uint64_t g_su_visit = 0;
int g_su_thumbs_have = 0;
void su_trim_local()
{
    if (g_su_thumbs.size() <= 96) return;
    auto old = std::min_element(g_su_thumbs.begin(),g_su_thumbs.end(),
        [](const auto& a,const auto& b){return a.second.tried < b.second.tried;});
    old->second.bm->Release();
    --g_su_thumbs_have;
    g_su_thumbs.erase(old);
}
uint32_t g_su_tgen_seen = 0;
int g_su_tbody = 0;  // the body of the view being drawn (su_render sets it)
uint32_t g_su_tlook = 0;  // ui2 B2: the look whose pictures go first (thumbs.inc: modmee_thumbs\looks\<look>\; 0: none)
// ui2 B2: the cards on the screen (rows lo..hi of n, the variants of the last one included), for thumbs.inc's queue
struct SuVis {
    std::atomic<int> lo{-1}, hi{-1}, n{-1}, gen{0};
} g_su_vis;
void (*g_su_log)(const char*) = nullptr;  // the game's log (the harness: none)
#include "stockcards.inc"
std::unordered_map<uint64_t, SuThumb> g_stock_thumbs;
void su_thumbs_free()
{
    for (auto& [k, t] : g_su_thumbs)
        if (t.bm)
            t.bm->Release();
    for (auto& [k,t] : g_stock_thumbs)
        su_rel(t.bm);
    g_stock_thumbs.clear();
    g_su_thumbs.clear();
    g_su_missing.clear();
    g_su_visit = 0;
    g_su_thumbs_have = 0;
}
void su_thumbs_gen(uint32_t gen)  // new pictures were taken: the missing ones are looked for again at once
{
    if (gen == g_su_tgen_seen)
        return;
    g_su_tgen_seen = gen;
    g_su_missing.clear();
}
ID2D1Bitmap* su_decode(ID2D1RenderTarget* rt, SuThumb& t, const wchar_t* f, BYTE* bytes, DWORD n)
{
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* wf = nullptr;
    IWICStream* stream = nullptr;
    UINT width = 0, height = 0;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* fr = nullptr;
    IWICFormatConverter* cv = nullptr;
    IWICBitmap* mem = nullptr;
    // decoded into memory first, then the file is let go of (r301, 12-11 in game: the card's bitmap made straight from the
    // converter kept every picture shown open in the game - 17 files after one page, never closed: a shown picture could
    // not be taken again or removed)
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wf))) &&
        (bytes ? SUCCEEDED(wf->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromMemory(bytes,n)) &&
                 SUCCEEDED(wf->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand,&dec)) :
                 SUCCEEDED(wf->CreateDecoderFromFilename(f, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) &&
        SUCCEEDED(dec->GetFrame(0, &fr)) &&
        (!bytes || (SUCCEEDED(fr->GetSize(&width,&height)) && width == 192 && height == 192)) &&
        SUCCEEDED(wf->CreateFormatConverter(&cv)) &&
        SUCCEEDED(cv->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeMedianCut)) &&
        SUCCEEDED(wf->CreateBitmapFromSource(cv, WICBitmapCacheOnLoad, &mem))) {
        su_rel(cv);
        su_rel(fr);
        su_rel(dec);
        if (SUCCEEDED(rt->CreateBitmapFromWicBitmap(mem, nullptr, &t.bm)))
            ++g_su_thumbs_have;
    }
    su_rel(mem);
    su_rel(cv);
    su_rel(fr);
    su_rel(dec);
    su_rel(stream);
    su_rel(wf);
    if (SUCCEEDED(co))
        CoUninitialize();
    return t.bm;
}
ID2D1Bitmap* su_thumb(ID2D1RenderTarget* rt, uint32_t key, int body)
{
    if (!key || g_su_thumb_dir.empty() || !rt)
        return nullptr;
    const uint64_t id = static_cast<uint64_t>(body) << 32 | key;
    if (auto it=g_su_thumbs.find(id);it!=g_su_thumbs.end()) {
        it->second.tried=++g_su_visit;
        return it->second.bm;
    }
    const ULONGLONG now = GetTickCount64();
    if (auto it=g_su_missing.find(id);it!=g_su_missing.end() && now-it->second<10000)
        return nullptr;
    wchar_t f[MAX_PATH];
    if (static_cast<uint32_t>(body) >= 16)  // ui2 B2: a look's own folder (thumbs.inc tb_dir)
        swprintf(f, MAX_PATH, L"%lslooks\\%08x\\%08x.png", g_su_thumb_dir.c_str(), static_cast<uint32_t>(body), key);
    else
        swprintf(f, MAX_PATH, L"%ls%ls\\%08x.png", g_su_thumb_dir.c_str(), su_tb_folder(body), key);
    SuThumb t;
    if (GetFileAttributesW(f) == INVALID_FILE_ATTRIBUTES || !su_decode(rt,t,f,nullptr,0)) {
        if (g_su_missing.size()>=4096) g_su_missing.erase(g_su_missing.begin());
        g_su_missing[id]=now;
        return nullptr;
    }
    g_su_missing.erase(id);
    t.tried=++g_su_visit;
    g_su_thumbs.emplace(id,t);
    su_trim_local();
    return t.bm;
}
ID2D1Bitmap* su_stock_thumb(ID2D1RenderTarget* rt, uint32_t key, int body)
{
    if (!rt || !key || body < 0 || body > 2) return nullptr;
    auto pack = g_stock.load();
    auto* img = pack ? pack->find(body,key) : nullptr;
    if (!img) return nullptr;
    // A complete wardrobe would consume hundreds of MB as D2D bitmaps. Retain a few screens.
    const auto id = StockCards::id(body,key);
    if (g_stock_thumbs.size() >= 96 && !g_stock_thumbs.count(id)) {
        auto old = std::min_element(g_stock_thumbs.begin(),g_stock_thumbs.end(),
            [](const auto& a,const auto& b) { return a.second.tried < b.second.tried; });
        if (old->second.bm) --g_su_thumbs_have;
        su_rel(old->second.bm);
        g_stock_thumbs.erase(old);
    }
    auto& t = g_stock_thumbs[id];
    t.tried = GetTickCount64();
    if (!t.bm && !su_decode(rt,t,nullptr,pack->data.data()+img->offset,img->bytes))
        img->failed.store(true);  // allow the ordinary captured path again
    return t.bm;
}
// ui2 B2: a card's picture - the look's own first, else the body's (an older look's, shown until the new one is taken)
ID2D1Bitmap* su_thumb_lk(ID2D1RenderTarget* rt, uint32_t key, int body, uint32_t look)
{
    const int mode = g_stock_mode.load();
    if (mode == 2)
        if (auto* bm = su_stock_thumb(rt,key,body)) return bm;
    if (look >= 16)
        if (ID2D1Bitmap* bm = su_thumb(rt, key, static_cast<int>(look)))
            return bm;
    if (auto* bm = su_thumb(rt,key,body)) return bm;
    return mode == 1 ? su_stock_thumb(rt,key,body) : nullptr;
}
void su_free_fmt()
{
    for (int i = 0; i < SF_N; ++i) {
        su_rel(g_su.ell[i]);
        su_rel(g_su.fmt[i]);
    }
    g_su.fmt_s = 0;
}
void su_free_surface()
{
    if (g_su.mem) {
        if (g_su.old) SelectObject(g_su.mem,g_su.old);
        DeleteDC(g_su.mem);
    }
    if (g_su.dib) DeleteObject(g_su.dib);
    g_su.mem=nullptr;
    g_su.dib=nullptr;
    g_su.old=nullptr;
    g_su.bits=nullptr;
    g_su.W=g_su.H=0;
}
void su_free()
{
    su_thumbs_free();
    su_rel(g_su_studio.bm);
    g_su_studio.owner = nullptr;
    g_su_studio.shown = 0;
    su_free_fmt();
    su_rel(g_su.rt);
    su_free_surface();
    su_rel(g_su.dw);
    su_rel(g_su.f);
    g_su.ok = false;
}
bool su_init()
{
    if (g_su.ok)
        return true;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_su.f)) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&g_su.dw)))) {
        su_free();
        return false;
    }
    D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 0, 0,
                                                                   D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT);
    if (FAILED(g_su.f->CreateDCRenderTarget(&p, &g_su.rt))) {
        su_free();
        return false;
    }
    g_su.ok = true;
    return true;
}
bool su_fonts(float s)
{
    if (g_su.fmt_s == s && g_su.fmt[0])
        return true;
    su_free_fmt();
    struct D {
        const wchar_t* fam;
        DWRITE_FONT_WEIGHT w;
        DWRITE_FONT_STRETCH st;
        float px;
    };
    // Bahnschrift (in every Windows 10/11): the narrow, tall capitals of a game menu. Segoe UI for the list's words.
    const D d[SF_N] = {
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_NORMAL, 15},     // eyebrow
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STRETCH_CONDENSED, 44},       // title
        {L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 17},           // subtitle
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_CONDENSED, 21},  // tab
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_CONDENSED, 17},  // sub tab
        {L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 20},           // row
        {L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_NORMAL, 20},        // row, chosen
        {L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16},           // value
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_NORMAL, 15},     // heading
        {L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 15},           // help
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_CONDENSED, 21},  // prompt
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STRETCH_NORMAL, 14},          // the letter on a button
        {L"Segoe MDL2 Assets", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16},  // icons
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 19},        // counter
        {L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_NORMAL, 18},        // the note
        {L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 15.5f},        // help, wrapped over lines
        {L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_NORMAL, 17},        // the note, wrapped over two lines
        {L"Segoe UI Emoji", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 64},     // ui1 snap 2: a card's stand-in picture (drawn in one colour)
        {L"Segoe MDL2 Assets", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 40},  // ui1 snap 2: an empty list's picture
        {L"Segoe UI Emoji", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 27},     // ui1 snap 2b: a category's icon on the rail
        {L"Bahnschrift", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_CONDENSED, 12.5f},  // ui1 snap 2b: its name under it
        {L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 17},
        {L"Segoe UI", DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_NORMAL, 17},
        {L"Segoe UI", DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 15.5f},
    };
    for (int i = 0; i < SF_N; ++i) {
        if (FAILED(g_su.dw->CreateTextFormat(d[i].fam, nullptr, d[i].w, DWRITE_FONT_STYLE_NORMAL, d[i].st, d[i].px * s, L"en-us", &g_su.fmt[i]))) {
            su_free_fmt();
            return false;
        }
        if (i == SF_HELPW || i == SF_NOTEW || i == SF_CARD || i == SF_CARD_B || i == SF_STYLE) {  // words wrap; no "..."
            g_su.fmt[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
            g_su.fmt[i]->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            continue;
        }
        g_su.fmt[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        g_su.fmt[i]->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if (SUCCEEDED(g_su.dw->CreateEllipsisTrimmingSign(g_su.fmt[i], &g_su.ell[i]))) {
            DWRITE_TRIMMING tr{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            g_su.fmt[i]->SetTrimming(&tr, g_su.ell[i]);
        }
    }
    g_su.fmt_s = s;
    return true;
}
bool su_target(int W, int H)
{
    if (W<=0 || H<=0) return false;
    if (g_su.dib && g_su.W==W && g_su.H==H) return true;
    // Resize transaction. Do not release the last valid bitmap until
    // both allocation and selection of its replacement have succeeded.
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;  // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC sdc = GetDC(nullptr);
    if (!sdc) return false;
    HDC mem=CreateCompatibleDC(sdc);
    void* bits=nullptr;
    HBITMAP dib=mem ? CreateDIBSection(sdc,&bi,DIB_RGB_COLORS,&bits,nullptr,0) : nullptr;
    ReleaseDC(nullptr,sdc);
    HGDIOBJ old=dib && bits ? SelectObject(mem,dib) : nullptr;
    if (!old || old==HGDI_ERROR) {
        if (mem) DeleteDC(mem);
        if (dib) DeleteObject(dib);
        return false;
    }
    su_free_surface();
    g_su.mem=mem;
    g_su.dib=dib;
    g_su.bits=bits;
    g_su.old=old;
    g_su.W = W, g_su.H = H;
    return true;
}

// ---- drawing helpers ----
struct SuCol {
    float r, g, b, a;
};
constexpr SuCol SU_WHITE{1, 1, 1, 1}, SU_INK{0.06f, 0.065f, 0.08f, 1}, SU_DIM{1, 1, 1, 0.56f}, SU_FAINT{1, 1, 1, 0.32f}, SU_GOLD{1.f, 0.80f, 0.26f, 1},
                 SU_GOLD_INK{0.62f, 0.42f, 0.02f, 1}, SU_LINE{1, 1, 1, 0.085f}, SU_PINK{1.f, 0.42f, 0.60f, 1}, SU_TEAL{0.36f, 0.93f, 0.80f, 1};
inline SuCol su_a(SuCol c, float a) { return {c.r, c.g, c.b, c.a * a}; }
struct SuDraw {
    ID2D1RenderTarget* rt;
    ID2D1SolidColorBrush* br = nullptr;
    explicit SuDraw(ID2D1RenderTarget* r) : rt(r) { rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &br); }
    ~SuDraw() { su_rel(br); }
    ID2D1SolidColorBrush* b(SuCol c)
    {
        br->SetColor(D2D1::ColorF(c.r, c.g, c.b, c.a));
        return br;
    }
    void rect(float x, float y, float w, float h, SuCol c) { rt->FillRectangle(D2D1::RectF(x, y, x + w, y + h), b(c)); }
    void round(float x, float y, float w, float h, float r, SuCol c) { rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), r, r), b(c)); }
    void frame(float x, float y, float w, float h, float r, SuCol c, float th)
    {
        rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x + th / 2, y + th / 2, x + w - th / 2, y + h - th / 2), r, r), b(c), th);
    }
    void dot(float cx, float cy, float r, SuCol c) { rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), b(c)); }
    void ring(float cx, float cy, float r, SuCol c, float th) { rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), b(c), th); }
    void line(float x0, float y0, float x1, float y1, SuCol c, float th) { rt->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x1, y1), b(c), th); }
    void diamond(float cx, float cy, float r, SuCol c)
    {
        ID2D1PathGeometry* g = nullptr;
        ID2D1GeometrySink* k = nullptr;
        ID2D1Factory* f = nullptr;
        rt->GetFactory(&f);
        if (f && SUCCEEDED(f->CreatePathGeometry(&g)) && SUCCEEDED(g->Open(&k))) {
            k->BeginFigure(D2D1::Point2F(cx, cy - r), D2D1_FIGURE_BEGIN_FILLED);
            const D2D1_POINT_2F p[3] = {D2D1::Point2F(cx + r, cy), D2D1::Point2F(cx, cy + r), D2D1::Point2F(cx - r, cy)};
            k->AddLines(p, 3);
            k->EndFigure(D2D1_FIGURE_END_CLOSED);
            k->Close();
            rt->FillGeometry(g, b(c));
        }
        su_rel(k);
        su_rel(g);
        su_rel(f);
    }
    // words in a box; align 0 left, 1 middle, 2 right; returns nothing (one line, "..." when too long)
    void text(SuFont f, const std::string& s, float x, float y, float w, float h, SuCol c, int align = 0, bool translate=true)
    {
        if (s.empty() || w <= 1 || !g_su.fmt[f])
            return;
        const std::wstring ws = cc_w(s,translate);
        g_su.fmt[f]->SetTextAlignment(align == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER : align == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
        rt->DrawText(ws.c_str(), static_cast<UINT32>(ws.size()), g_su.fmt[f], D2D1::RectF(x, y, x + w, y + h), b(c), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void wtext(SuFont f, const wchar_t* s, float x, float y, float w, float h, SuCol c, int align = 1)
    {
        if (!g_su.fmt[f])
            return;
        g_su.fmt[f]->SetTextAlignment(align == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER : align == 2 ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
        rt->DrawText(s, static_cast<UINT32>(wcslen(s)), g_su.fmt[f], D2D1::RectF(x, y, x + w, y + h), b(c));
    }
};
float su_width(SuFont f, const std::string& s, bool translate=true)
{
    if (s.empty() || !g_su.fmt[f])
        return 0;
    const std::wstring ws = cc_w(s,translate);
    IDWriteTextLayout* tl = nullptr;
    float w = 0;
    if (SUCCEEDED(g_su.dw->CreateTextLayout(ws.c_str(), static_cast<UINT32>(ws.size()), g_su.fmt[f], 4000.f, 200.f, &tl))) {
        DWRITE_TEXT_METRICS m{};
        if (SUCCEEDED(tl->GetMetrics(&m)))
            w = m.widthIncludingTrailingWhitespace;
    }
    su_rel(tl);
    return w;
}

// Keep the insertion point visible while a name is being typed. User text
// must be measured verbatim, even if it happens to match a translated label.
std::string su_name_tail(SuFont font,const std::string& text,float room)
{
    if (su_width(font,text,false)<=room) return text;
    size_t lo=0,hi=text.size();
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        size_t start=mid;
        while (start<text.size() && (text[start]&0xc0)==0x80) ++start;
        if (su_width(font,"..."+text.substr(start),false)<=room) hi=mid;
        else lo=start+1;
    }
    while (lo<text.size() && (text[lo]&0xc0)==0x80) ++lo;
    return "..."+text.substr(lo);
}

// a name too long for its room that ends in a number ("Look target + look target reference 3", "Against All Odds 2"):
// cut in the middle so the number stays ("Look target + look tar... 3"); names cut at the end looked all the same
std::string su_keep_tail(SuFont f, const std::string& t, float room)
{
    const size_t sp = t.rfind(' ');
    if (sp == std::string::npos || sp + 1 >= t.size() || t.size() - sp > 4)
        return t;
    for (size_t i = sp + 1; i < t.size(); ++i)
        if (t[i] < '0' || t[i] > '9')
            return t;
    static std::map<std::string, std::string> memo;
    static float memo_s = 0;
    if (memo_s != g_ccw.s || memo.size() > 600)
        memo.clear(), memo_s = g_ccw.s;
    const std::string key = std::to_string(static_cast<int>(f)) + "|" + std::to_string(static_cast<int>(room)) + "|" + t;
    if (const auto it = memo.find(key); it != memo.end())
        return it->second;
    std::string out = t;
    room -= 2.f;  // (a hair under the room: the drawing must not cut it again at the end)
    if (room > 0 && su_width(f, t) > room) {
        const std::string tail = "\xE2\x80\xA6" + t.substr(sp);  // "... 3"
        size_t lo = 0, hi = sp;  // the longest start that fits with the tail
        while (lo < hi) {
            const size_t mid = lo + (hi - lo + 1) / 2;
            if (su_width(f, t.substr(0, mid) + tail) <= room)
                lo = mid;
            else
                hi = mid - 1;
        }
        while (lo > 0 && (static_cast<unsigned char>(t[lo]) & 0xC0) == 0x80)
            --lo;  // (not inside a UTF-8 letter)
        std::string start = t.substr(0, lo);
        while (!start.empty() && start.back() == ' ')
            start.pop_back();
        out = start.empty() ? t : start + tail;
    }
    memo[key] = out;
    return out;
}
bool su_help_ready() { return g_su.dw && g_su.fmt[SF_HELPW]; }
// Keep imported names intact when composing the Models help lines. Exact translations win.
std::string su_help_text(const std::string& t)
{
    const auto& lang = g_ui_language;
    if (lang.labels.empty() || lang.labels.count(t)) return lang.display(t);
    const std::string slots = "/8 imported character slots used";
    if (!t.empty() && t[0] >= '0' && t[0] <= '8' && t.compare(1, slots.size(), slots) == 0) {
        const auto end = t.ends_with(" Remove one to import another character.") ||
                         t.ends_with(" Import as character lets you choose one to replace.") ? t.rfind(". ") : std::string::npos;
        const auto prefix = t.substr(0, 1 + slots.size());
        const auto rest = t.substr(prefix.size(), end == std::string::npos ? end : end - prefix.size());
        return lang.display(prefix) + rest + (end == std::string::npos ? "" : ". " + lang.display(t.substr(end + 2)));
    }
    const auto sep = t.rfind("   /   ");
    if (sep != std::string::npos) return t.substr(0, sep + 7) + lang.display(t.substr(sep + 7));
    const std::string removed = " removed. Restart the game to free slot ";
    const auto at = t.rfind(removed);
    if (at != std::string::npos && at + removed.size() + 2 == t.size() && t.back() == '.') {
        const auto suffix = t.substr(at + 1);
        return t.substr(0, at + 1) + lang.display(suffix);
    }
    return t;
}
// a line of help, wrapped to the list's width: its height (remembered per text and width)
int su_help_h(const std::string& t)
{
    const int one = cc_px(30);
    if (t.empty() || !g_su.dw || !g_su.fmt[SF_HELPW] || g_ccw.W <= 0)
        return one;
    static std::map<std::string, int> memo;
    static float memo_s = 0;
    static int memo_w = 0;
    const CcLay L = su_lay_of(false);
    const int width = L.list_x1 - L.list_x0 - cc_px(8);
    if (memo_s != g_ccw.s || memo_w != width || memo.size() > 400)
        memo.clear(), memo_s = g_ccw.s, memo_w = width;
    if (const auto it = memo.find(t); it != memo.end())
        return it->second;
    const std::wstring ws = cc_w(su_help_text(t), false);
    IDWriteTextLayout* tl = nullptr;
    int h = one;
    if (SUCCEEDED(g_su.dw->CreateTextLayout(ws.c_str(), static_cast<UINT32>(ws.size()), g_su.fmt[SF_HELPW], static_cast<float>(width), 2000.f, &tl))) {
        DWRITE_TEXT_METRICS m{};
        if (SUCCEEDED(tl->GetMetrics(&m)))
            h = std::max(one, static_cast<int>(std::ceil(m.height)) + cc_px(12));
    }
    su_rel(tl);
    memo[t] = h;
    return h;
}
// an option row's value box ("<  CHOICE  >"): as wide as its longest choice needs
float su_opt_vw(const CcRow& r)
{
    static std::map<std::string, float> memo;  // (by the row's text and the scale: the choices do not change often)
    static float memo_s = 0;
    if (memo_s != g_ccw.s || memo.size() > 400)
        memo.clear(), memo_s = g_ccw.s;
    if (const auto it = memo.find(r.text); it != memo.end())
        return it->second;
    const auto k = r.text.find('\x1f');
    float m = 0;
    for (const auto& c : cc_chips(k == std::string::npos ? std::string() : r.text.substr(k + 1)))
        m = std::max(m, su_width(SF_TAB, su_upper(c)));
    const float w = std::clamp(m + 70.f * g_ccw.s, 120.f * g_ccw.s, 260.f * g_ccw.s);
    if (m > 0)  // (no width yet when the fonts are not made: not kept)
        memo[r.text] = w;
    return w;
}
// all the option rows of a page share the widest one's box, so their arrows stand in one line as in a shop's menu -
// when every row's name still fits beside it; otherwise (0) each box is as wide as its own choices
float su_opt_vw_page(const CcView& v)
{
    static std::map<std::string, float> lab;  // the names' widths (bold, as the chosen row has it)
    static float lab_s = 0;
    if (lab_s != g_ccw.s || lab.size() > 400)
        lab.clear(), lab_s = g_ccw.s;
    float w = 0, need = 0;
    for (const auto& r : v.rows)
        if (r.kind == 7) {
            w = std::max(w, su_opt_vw(r));
            const std::string t = r.text.substr(0, r.text.find('\x1f'));
            auto it = lab.find(t);
            if (it == lab.end()) {
                const float lw = su_width(SF_ROW_B, t);
                if (lw <= 0)
                    return 0;
                it = lab.emplace(t, lw).first;
            }
            need = std::max(need, it->second);
        }
    const CcLay L = su_lay();
    const float room = static_cast<float>(L.list_x1 - L.list_x0) - 18 * g_ccw.s - 34 * g_ccw.s;
    return need + w <= room ? w : 0.f;
}
// ---- what the bottom hint bar says: from the chosen row. ui1 (12-11): each hint shows the keyboard / mouse key AND the pad
// button (the one used last first); too long for the room: only the one used last, as before
struct SuPrompt {
    std::string key;  // keyboard / mouse: the key's name; '|' between keys that do the same ("Enter|Click"); empty: none
    std::string label;
    int ev = 0, a = 0;  // what a click on it sends (0: nothing)
    float f = 0;
    std::string pad;  // pad: "A" "B" "X" "Y" "LB" "RB" "RS" "LBRB" "DPAD_LR" "A_HOLD"; empty: the pad has none
};
bool su_pad(const CcView& v) { return v.keys.rfind("Pad:", 0) == 0; }
std::vector<SuPrompt> su_prompts(const CcView& v)
{
    std::vector<SuPrompt> p;
    auto add = [&](const std::string& kb, const char* pad, const std::string& label, int ev = 0, int a = 0, float f = 0) { p.push_back({kb, label, ev, a, f, pad}); };
    const CcRow* r = v.sel >= 0 && v.sel < static_cast<int>(v.rows.size()) ? &v.rows[v.sel] : nullptr;
    const bool search = std::any_of(v.rows.begin(), v.rows.end(), [](const CcRow& x) { return x.kind == 3; });
    const std::string LR = "\xE2\x86\x90 \xE2\x86\x92";
    if (r) {
        if (r->naming) {
            add("Enter","A","Save name",4,v.sel,102.f);
            add("Esc","B","Cancel",4,v.sel,101.f);
            return p;
        }
        if (r->kind == 1) {
            add(LR + "|Drag", "DPAD_LR", "Adjust");
            if (r->changed)
                add("Del|Right click", "A_HOLD", "Reset", 3, v.sel);
        } else if (r->kind == 5 || r->kind == 7 || r->kind == 9)
            add(LR + "|Click", "DPAD_LR", "Change");
        else if (r->modelTile)
            add("Enter|Click","A","Review",4,v.sel,-1.f);
        else if (r->kind == 6 && r->value == "trying on")  // a shop's try-on: the button keeps it
            add("Enter|Click", "A", "Keep", 4, v.sel, -1.f);
        else if (r->kind == 0 && r->value == "press again")  // a reset: the second press does it
            add("Enter|Click", "A", "Confirm", 4, v.sel, -1.f);
        else if (r->pic==81||r->pic==82||r->pic==83)
            add("Enter|Click", "A", r->pic==81?"Select":r->pic==82?"Play":v.busy?"Cancel":"Back",4,v.sel,-1.f);
        else if (su_is_tile(*r))  // ui3: a place of the strip of saved characters
            add("Enter|Click", "A", r->value == "trying on" ? "Keep" : r->pic == 3 || r->pic == 7 ? "Try on" : "Save here", 4, v.sel, -1.f);
        else if (r->kind == 8)  // ui1: a card of the Character page
            add("Enter|Click", "A", r->on ? "Editing" : r->pic == 2 ? "Choose" : r->pic == 3 ? "Put on" : "Switch", 4, v.sel, -1.f);
        else if (r->kind == 0 || r->kind == 6)
            add("Enter|Click", "A", !v.enter.empty() ? v.enter : r->on ? "Selected" : "Select", 4, v.sel, -1.f);
        if (!v.kinds.empty() && r->kind != 1 && r->kind != 5 && r->kind != 7 && r->kind != 9) {  // sideways goes through the kinds strip
            const int nk = static_cast<int>(v.kinds.size());
            add(LR, "DPAD_LR", r->wk==38?"Area":"Category", 24, (std::max(v.kind, 0) + 1) % nk);
        }
        if (r->copyFace) add("Ctrl+F","X","Copy face",4,v.sel,104.f);  // Copy face (face_copy_ui.inc)
        if (su_is_tile(*r) && (r->pic == 3 || r->pic == 7) && !r->naming)
            add("Menu", "X", r->on ? "Close more" : "More", 35, (r->pic == 7 ? 1000000 : 100) + r->arg);  // ui3: its MORE (35: editor_input::MoreFold)
        if (r->copyClothes) add("Ctrl+C","","Copy clothes",4,v.sel,103.f);
        if (r->shareable && !r->naming) {
            add("F2", "", "Rename", 4, v.sel, 101.f);
            add("Ctrl+C", "", "Share", 4, v.sel, 102.f);
        }
        if (!r->naming && su_row_deletable(*r))  // (the keyboard only: a slip of a pad button must not remove a saved character)
            add("Del", "", "Remove", 23, v.sel);
    }
    if (search)
        add("A-Z", "", "Search");
    const bool card=r && r->wk>=0 && r->pic>=50 && r->pic<=52 && v.kinds.size()>1;
    if(card && su_pad(v)) add("", "LBRB", r->wk==38?"Area":"Category");
    else add("PgUp|PgDn", "LBRB", "Page");
    add("Drag", "RS", "Rotate");
    // (another key set with editor_key= in the .ini closes the editor too: named here, since no other line on screen does)
    if(v.modelBack>=0&&v.modelBack<int(v.rows.size()))
        add("Esc","B",v.rows[v.modelBack].text=="Cancel"?"Cancel":"Back",4,v.modelBack,-1.f);
    else if (v.ui3 && !v.esc.empty() && v.esc != "Close")  // ui3: Back / Clear / Cancel / Stop - one step of the back chain
        add("Esc", "B", v.esc, editor_input::Back);
    else add(g_cfg.editor_vk != 0x74 ? "Esc|" + g_cfg.editor_key : std::string("Esc"), "B", "Close", 5);
    return p;
}

// ---- the picture ----
struct SuHot {  // where things were drawn, for the mouse (panel thread)
    struct Box {
        float x0, y0, x1, y1;
        int kind, i;  // kind: 1 tab, 2 who, 3 header button (0 dots, 1 hold: before, 2 redo, 3 undo, 4 surprise, ui1: 5 reset, 6 wear,
                      // 7 save look), 4 view button, 5 close, 6 prompt, 7 a kind of the kinds strip, ui1: 8 a wearing-now chip's x
                      // (i: the chip), 9 a filter chip (i: row * 16 + chip)
    };
    std::vector<Box> boxes;
    std::vector<SuPrompt> prompts;
    float strip_x0 = 0, strip_x1 = 0;
    int hover_prompt = -1;
} g_suh;
int su_hit_box(int x, int y, int* idx)
{
    for (const auto& b : g_suh.boxes)
        if (x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1) {
            if (idx)
                *idx = b.i;
            return b.kind;
        }
    return 0;
}

void su_icon_key(SuDraw& d, const std::string& key, float x, float cy, float s, float& w_out, bool dark_bg = false)
{
    // a pad button (round, its letter in the middle) or a key (a cap with its name)
    const float h = 30 * s;
    const SuCol fg = SU_WHITE, ink = SU_INK;
    auto round_btn = [&](const char* t, float xx) {
        d.dot(xx + h / 2, cy, h / 2, fg);
        d.text(SF_GLYPH, t, xx, cy - h / 2, h, h, ink, 1);
    };
    if (key == "A" || key == "B" || key == "X" || key == "Y") {
        round_btn(key.c_str(), x);
        w_out = h;
    } else if (key == "A_HOLD") {
        round_btn("A", x);
        d.ring(x + h / 2, cy, h / 2 + 3 * s, su_a(fg, 0.7f), 2 * s);
        w_out = h + 3 * s;
    } else if (key == "LB" || key == "RB" || key == "RS" || key == "LBRB") {
        float xx = x;
        const char* ks[2] = {key == "LBRB" ? "LB" : key.c_str(), key == "LBRB" ? "RB" : nullptr};
        for (const char* k : ks) {
            if (!k)
                continue;
            const float bw = 40 * s;
            d.round(xx, cy - h / 2 + 2 * s, bw, h - 4 * s, 7 * s, fg);
            d.text(SF_GLYPH, k, xx, cy - h / 2, bw, h, ink, 1);
            xx += bw + 6 * s;
        }
        w_out = xx - x - 6 * s;
    } else if (key == "DPAD_LR") {
        const float bw = h;
        d.dot(x + bw / 2, cy, h / 2, fg);
        d.wtext(SF_ICON, L"\xE76B", x, cy - h / 2, bw / 2 + 2 * s, h, ink, 2);   // chevron left
        d.wtext(SF_ICON, L"\xE76C", x + bw / 2 - 2 * s, cy - h / 2, bw / 2, h, ink, 0);  // chevron right
        w_out = bw;
    } else {
        const float tw = su_width(SF_GLYPH, key) + 18 * s;
        const float bw = std::max(h, tw);
        d.round(x, cy - h / 2 + 1 * s, bw, h - 2 * s, 6 * s, dark_bg ? su_a(fg, 0.95f) : su_a(fg, 0.94f));
        d.text(SF_GLYPH, key, x, cy - h / 2, bw, h, ink, 1);
        w_out = bw;
    }
}

// ---- ui1 (12-11) helpers ----
// keyboard / mouse keys of a hint ("Enter|Click": two caps with a thin "/" between): their width, and drawn
float su_keys_w(const std::string& keys, float s)
{
    float w = 0;
    int n = 0;
    for (const auto& k : cc_chips(keys)) {
        if (k.empty())
            continue;
        w += std::max(30 * s, su_width(SF_GLYPH, k) + 18 * s) + (n++ ? 16 * s : 0);
    }
    return w;
}
float su_keys_draw(SuDraw& d, const std::string& keys, float x, float cy, float s)
{
    float x0 = x;
    int n = 0;
    for (const auto& k : cc_chips(keys)) {
        if (k.empty())
            continue;
        if (n++) {
            d.text(SF_GLYPH, "/", x, cy - 15 * s, 16 * s, 30 * s, su_a(SU_WHITE, 0.45f), 1);
            x += 16 * s;
        }
        float kw = 0;
        su_icon_key(d, k, x, cy, s, kw);
        x += kw;
    }
    return x - x0;
}
float su_pad_w(const std::string& k, float s)
{
    if (k.empty())
        return 0;
    return k == "LBRB" ? 86 * s : (k == "A" || k == "B" || k == "X" || k == "Y" || k == "DPAD_LR") ? 30 * s : k == "A_HOLD" ? 33 * s : 40 * s;
}
// a turning ring of dots (the note's spinner): phase 0..7 is the lit one
void su_spin(SuDraw& d, float cx, float cy, float r, int phase, float s, SuCol lit = SU_GOLD)
{
    for (int k = 0; k < 8; ++k) {
        const int age = (phase - k + 16) % 8;
        const float a = 6.2831853f * k / 8.f;
        const float dr = std::min(0.25f * r, 4.f * s);  // (a dot keeps its size on a big ring)
        d.dot(cx + std::sin(a) * r, cy - std::cos(a) * r, age == 0 ? dr * 1.3f : dr, age == 0 ? lit : su_a(SU_WHITE, age < 3 ? 0.55f : 0.2f));
    }
}
int su_spin_phase()
{
    if (g_su_still)
        return 2;
    const ULONGLONG t = GetTickCount64();
    if (g_cfg.panel_dirty)
        su_again_at((t / 100 + 1) * 100);  // the next dot: ten pictures a second, not every picture there can be
    return static_cast<int>((t / 100) % 8);
}
// a card's picture: a round badge with the initials, in the character's own colour (no game picture: cheap and never wrong)
std::string su_initials(const std::string& n)
{
    std::string out;
    bool start = true;
    for (char c : n) {
        if (c == ' ' || c == '-' || c == ',' || c == ':')
            start = true;
        else if (start) {
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
                out += static_cast<char>(toupper(static_cast<unsigned char>(c)));
            start = false;
            if (out.size() == 2)
                break;
        }
    }
    return out.empty() ? std::string("?") : out;
}
SuCol su_name_col(const std::string& n)
{
    uint32_t h = 2166136261u;
    for (char c : n)
        h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    const float hue = static_cast<float>(h % 360u) / 60.f;
    const float x = 1.f - std::fabs(std::fmod(hue, 2.f) - 1.f);
    float r = 0, g = 0, b = 0;
    if (hue < 1) r = 1, g = x; else if (hue < 2) r = x, g = 1; else if (hue < 3) g = 1, b = x;
    else if (hue < 4) g = x, b = 1; else if (hue < 5) r = x, b = 1; else r = 1, b = x;
    return {0.45f + 0.45f * r, 0.45f + 0.45f * g, 0.45f + 0.45f * b, 1};  // soft: never louder than the panel's own pink / gold
}
SuCol su_pic_col(int pic, const std::string& name)
{
    return pic == 0 ? SU_PINK : pic == 1 ? SU_TEAL : pic == 2 ? SU_GOLD : pic == 5 ? su_a(SU_WHITE, 0.9f) : su_name_col(name);
}
// ui2: a character's picture - their portrait (a face picture taken on the editor's copy, modmee_thumbs\portraits\) in a
// circle; until it is taken, a quiet silhouette in their colour (no initials: owner 12-11 "real face pictures")
ID2D1Layer* su_clip_round(ID2D1RenderTarget* rt, float x, float y, float w, float h, float r, ID2D1RoundedRectangleGeometry*& g);
void su_clip_pop(ID2D1RenderTarget* rt, ID2D1Layer*& ly, ID2D1RoundedRectangleGeometry*& g);
void su_avatar(SuDraw& d, int pic, const std::string& name, float cx, float cy, float r, float s, bool dark, uint32_t key = 0)
{
    const SuCol c = su_pic_col(pic, name);
    if (ID2D1Bitmap* bm = key && pic != 2 && pic != 5 ? su_thumb(d.rt, key, SU_TB_PORTRAIT) : nullptr) {
        ID2D1RoundedRectangleGeometry* g = nullptr;
        ID2D1Layer* ly = su_clip_round(d.rt, cx - r, cy - r, 2 * r, 2 * r, r, g);
        const D2D1_SIZE_F bs = bm->GetSize();
        const float side = std::min(bs.width, bs.height);
        d.dot(cx, cy, r, {0.10f, 0.11f, 0.13f, 1});
        d.rt->DrawBitmap(bm, D2D1::RectF(cx - r, cy - r, cx + r, cy + r), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                         D2D1::RectF((bs.width - side) / 2, (bs.height - side) / 2, (bs.width + side) / 2, (bs.height + side) / 2));
        su_clip_pop(d.rt, ly, g);
        d.ring(cx, cy, r, su_a(c, 0.9f), 2 * s);
        return;
    }
    d.dot(cx, cy, r, dark ? su_a(c, 0.95f) : su_a(c, 0.9f));
    d.ring(cx, cy, r, su_a(SU_INK, 0.35f), 1.5f * s);
    if (pic == 2)  // anyone: a person
        d.wtext(SF_ICON, L"\xE716", cx - r, cy - r, 2 * r, 2 * r, SU_INK);
    else if (pic == 5)  // the nearest: a place mark
        d.wtext(SF_ICON, L"\xE707", cx - r, cy - r, 2 * r, 2 * r, SU_INK);
    else {  // no portrait yet: a head-and-shoulders silhouette (the bake or the next save takes it)
        d.dot(cx, cy - r * 0.22f, r * 0.30f, su_a(SU_INK, 0.55f));
        ID2D1RoundedRectangleGeometry* g = nullptr;
        ID2D1Layer* ly = su_clip_round(d.rt, cx - r, cy - r, 2 * r, 2 * r, r, g);
        d.rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy + r * 0.78f), r * 0.62f, r * 0.50f), d.b(su_a(SU_INK, 0.55f)));
        su_clip_pop(d.rt, ly, g);
    }
}
// a style of a piece: the wardrobe tells same-named pieces apart by a number at the end ("Hawaiian Shirt  2") - such a run of
// rows is drawn as one piece with its styles (ui1: "variations grouped"); the rows stay rows (Up/Down, the pad, the counter)
// ui1: any colour (haircol.inc) - its presets (a row of swatches, pic 20) and its sliders drawn as colour tracks
// (pic 10 + which: 0 hue, 1 strength, 2 brightness, 3..5 the same for the tips)
struct SuHcPreset {
    const char* name;
    int h, s, v;
};
constexpr SuHcPreset SU_HC_PRESETS[] = {{"Black", 220, 25, 12}, {"Dark brown", 24, 60, 24}, {"Auburn", 12, 72, 42}, {"Copper", 18, 82, 70}, {"Blonde", 42, 50, 86},
                                        {"Platinum", 45, 10, 96}, {"Silver", 210, 4, 72}, {"Rose", 340, 50, 86}, {"Teal", 178, 70, 58}};
constexpr int SU_HC_NPRESET = static_cast<int>(sizeof SU_HC_PRESETS / sizeof SU_HC_PRESETS[0]);
std::string su_hc_preset_text()
{
    std::string t;
    for (int i = 0; i < SU_HC_NPRESET; ++i)
        t += (i ? "|" : "") + std::string(SU_HC_PRESETS[i].name);
    return t;
}
SuCol su_hsv(float h, float sv, float vv, float a = 1.f)
{
    const float S = std::clamp(sv, 0.f, 1.f), V = std::clamp(vv, 0.f, 1.f);
    const float hh = std::fmod(std::fmod(h, 360.f) + 360.f, 360.f) / 60.f;
    const int i = static_cast<int>(hh) % 6;
    const float f = hh - std::floor(hh), p = V * (1 - S), q = V * (1 - S * f), t = V * (1 - S * (1 - f));
    const float tab[6][3] = {{V, t, p}, {q, V, p}, {p, V, t}, {p, q, V}, {t, p, V}, {V, p, q}};
    return SuCol{tab[i][0], tab[i][1], tab[i][2], a};
}
// the colour the any-colour sliders of this page stand at (root: base 0, tips: base 3): hue 0..360, strength and brightness 0..1
void su_hc_now(const CcView& v, int base, float& h, float& sv, float& vv)
{
    h = 20, sv = 0.8f, vv = 0.6f;
    for (const CcRow& r : v.rows)
        if (int a = 0, b = 0, c = 0; base == 0 && r.kind == 4 && r.pic == 30 && sscanf(r.var.c_str(), "%d,%d,%d", &a, &b, &c) == 3)  // B2: the wheel row carries it
            h = static_cast<float>(a), sv = b / 100.f, vv = c / 100.f;
    for (const CcRow& r : v.rows)
        if (r.kind == 1 && r.pic >= 10 + base && r.pic <= 12 + base) {
            const int k = r.pic - 10 - base;
            (k == 0 ? h : k == 1 ? sv : vv) = k == 0 ? r.frac * 359.f : r.frac;
        }
}
bool su_style_of(const std::string& t, std::string& base, int& n)
{
    const size_t at = t.rfind("  ");
    if (at == std::string::npos || at == 0 || at + 2 >= t.size() || t.size() - at > 5)
        return false;
    int v = 0;
    for (size_t i = at + 2; i < t.size(); ++i) {
        if (t[i] < '0' || t[i] > '9')
            return false;
        v = v * 10 + (t[i] - '0');
    }
    base = t.substr(0, at), n = v;
    return true;
}
// the run of styles row i is in: [a, b] and its place k (1-based); false when it stands alone
bool su_style_run(const CcView& v, int i, int& a, int& b, std::string& base)
{
    int n = 0;
    if (v.rows[i].kind != 6 || !su_style_of(v.rows[i].text, base, n))
        return false;
    a = b = i;
    std::string o;
    int m = 0;
    while (a > 0 && i - a < 64 && v.rows[a - 1].kind == 6 && su_style_of(v.rows[a - 1].text, o, m) && o == base)
        --a;
    while (b + 1 < static_cast<int>(v.rows.size()) && b - i < 64 && v.rows[b + 1].kind == 6 && su_style_of(v.rows[b + 1].text, o, m) && o == base)
        ++b;
    return b > a;
}

// ---- ui1 snap 2: piece cards ----
// a card's kind in words (the wardrobe's 43 kinds, as the strip names them)
const char* su_kind_word(int k)
{
    static const char* const N[43] = {"Top", "Shirt", "Sweatshirt", "Hoodie", "Jacket", "Vest", "Bra", "Bodysuit", "Dress", "Coverall", "Pants", "Shorts",
                                      "Skirt", "Bikini", "Leggings", "Shoes", "Socks", "Hat", "Helmet", "Mask", "Glasses", "Headphones", "Necklace", "Watch",
                                      "Bracelet", "Ring", "Gloves", "Bag", "Armor", "Outfit", "Clothing", "Hairstyle", "Hair colour", "Beard", "Beard colour",
                                      "Eyebrows", "Makeup", "Nails", "Tattoo", "Piercing", "Grill", "Chest hair", "Other"};
    return k >= 0 && k < 43 ? N[k] : "Piece";
}
// its stand-in picture until a capture of it exists: the kind's emoji, drawn in one colour (Segoe UI Emoji's outlines)
const wchar_t* su_kind_glyph(int k)
{
    static const wchar_t* const G[43] = {
        L"\U0001F455", L"\U0001F454", L"\U0001F455", L"\U0001F9E5", L"\U0001F9E5", L"\U0001F9BA", L"\U0001F459", L"\U0001FA71", L"\U0001F457", L"\U0001F97C",
        L"\U0001F456", L"\U0001FA73", L"\U0001F457", L"\U0001F459", L"\U0001F456", L"\U0001F45F", L"\U0001F9E6", L"\U0001F9E2", L"⛑", L"\U0001F3AD",
        L"\U0001F576", L"\U0001F3A7", L"\U0001F4FF", L"⌚", L"\U0001F48E", L"\U0001F48D", L"\U0001F9E4", L"\U0001F45C", L"\U0001F9BA", L"\U0001F458",
        L"\U0001F3F7", L"\U0001F487", L"\U0001F3A8", L"\U0001F9D4", L"\U0001F3A8", L"\U0001F441", L"\U0001F484", L"\U0001F485", L"\U0001F409", L"\U0001F48E",
        L"\U0001F601", L"\U0001F9D4", L"\U0001F3F7"};
    return k >= 0 && k < 43 ? G[k] : L"\U0001F3F7";
}
// a colour named in a style's name ("Light Pink", "Black & Gray", "Faded Black"): up to two; false when none is known
bool su_var_cols(const std::string& var, SuCol& a, SuCol& b, bool& two)
{
    struct W {
        const char* w;
        float r, g, bb;
    };
    static const W C[] = {{"black", .07f, .07f, .08f},  {"white", .95f, .95f, .93f},   {"ivory", .96f, .94f, .86f},  {"cream", .95f, .91f, .80f},
                          {"gray", .55f, .56f, .58f},   {"grey", .55f, .56f, .58f},    {"silver", .76f, .77f, .80f}, {"red", .80f, .13f, .15f},
                          {"burgundy", .50f, .10f, .17f}, {"maroon", .45f, .08f, .12f}, {"wine", .45f, .10f, .18f},   {"pink", .95f, .55f, .70f},
                          {"rose", .90f, .50f, .58f},   {"coral", .97f, .50f, .42f},   {"orange", .96f, .52f, .12f}, {"apricot", .98f, .72f, .52f},
                          {"peach", .98f, .76f, .62f},  {"yellow", .98f, .85f, .20f},  {"gold", .85f, .68f, .25f},   {"mustard", .82f, .65f, .12f},
                          {"lime", .65f, .85f, .20f},   {"green", .20f, .60f, .30f},   {"olive", .45f, .47f, .22f},  {"khaki", .70f, .66f, .46f},
                          {"sage", .60f, .68f, .56f},   {"mint", .62f, .90f, .76f},    {"teal", .10f, .55f, .55f},   {"turquoise", .20f, .78f, .76f},
                          {"aqua", .35f, .85f, .88f},   {"blue", .18f, .38f, .80f},    {"navy", .10f, .14f, .34f},   {"denim", .25f, .38f, .58f},
                          {"cobalt", .10f, .28f, .70f}, {"purple", .48f, .25f, .66f},  {"violet", .55f, .35f, .78f}, {"lilac", .76f, .64f, .86f},
                          {"lavender", .78f, .72f, .90f}, {"plum", .45f, .20f, .40f},   {"magenta", .85f, .20f, .62f}, {"brown", .42f, .27f, .16f},
                          {"chocolate", .33f, .20f, .12f}, {"tan", .78f, .64f, .46f},   {"beige", .86f, .80f, .66f},  {"camel", .76f, .60f, .40f},
                          {"taupe", .55f, .49f, .43f},  {"sand", .84f, .76f, .58f},    {"charcoal", .22f, .23f, .25f}, {"ocher", .80f, .55f, .15f},
                          {"cedar", .55f, .32f, .22f},  {"rust", .66f, .30f, .14f},    {"bronze", .66f, .46f, .24f}, {"copper", .72f, .42f, .24f},
                          {"camo", .40f, .43f, .28f},   {"leopard", .80f, .62f, .34f}, {"stone", .70f, .68f, .62f}};
    std::string l;
    for (char c : var)
        l += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    float mul = 1.f, add = 0.f;
    if (l.find("light") != std::string::npos || l.find("pale") != std::string::npos || l.find("pastel") != std::string::npos || l.find("powder") != std::string::npos)
        add = 0.32f;
    if (l.find("dark") != std::string::npos || l.find("deep") != std::string::npos || l.find("midnight") != std::string::npos)
        mul = 0.55f;
    if (l.find("faded") != std::string::npos || l.find("stained") != std::string::npos || l.find("heather") != std::string::npos)
        add += 0.10f, mul *= 0.92f;
    // the colours in the order they are named ("White & Red": white first)
    std::vector<std::pair<size_t, const W*>> got;
    for (const W& c : C) {
        size_t at = 0;
        while ((at = l.find(c.w, at)) != std::string::npos) {
            const bool start = at == 0 || !(l[at - 1] >= 'a' && l[at - 1] <= 'z');
            if (start) {
                got.emplace_back(at, &c);
                break;
            }
            ++at;
        }
    }
    if (got.empty())
        return false;
    std::sort(got.begin(), got.end());
    auto mk = [&](const W* c) {
        auto f = [&](float x) { return std::clamp(x * mul + (1.f - x * mul) * add, 0.f, 1.f); };
        return SuCol{f(c->r), f(c->g), f(c->bb), 1.f};
    };
    a = mk(got[0].second);
    two = got.size() > 1 && got[1].second != got[0].second;
    b = two ? mk(got[1].second) : a;
    return true;
}
inline float su_lum(SuCol c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }
// the kinds' own tint for a card with no colour in its name (clothes slate, hair warm, skin art violet, jewellery gold)
SuCol su_kind_tint(int k)
{
    if (k >= 31 && k <= 35 || k == 41)
        return {0.36f, 0.27f, 0.20f, 1};
    if (k >= 36 && k <= 38)
        return {0.34f, 0.22f, 0.40f, 1};
    if (k >= 22 && k <= 25 || k == 39 || k == 40)
        return {0.42f, 0.36f, 0.20f, 1};
    return {0.22f, 0.26f, 0.32f, 1};
}
// a rounded clip (pushed as a layer; pop with su_clip_pop)
ID2D1Layer* su_clip_round(ID2D1RenderTarget* rt, float x, float y, float w, float h, float r, ID2D1RoundedRectangleGeometry*& g)
{
    g = nullptr;
    ID2D1Layer* ly = nullptr;
    if (!g_su.f || FAILED(g_su.f->CreateRoundedRectangleGeometry(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), r, r), &g)) || FAILED(rt->CreateLayer(&ly))) {
        su_rel(g);
        return nullptr;
    }
    rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), g), ly);
    return ly;
}
void su_clip_pop(ID2D1RenderTarget* rt, ID2D1Layer*& ly, ID2D1RoundedRectangleGeometry*& g)
{
    if (ly)
        rt->PopLayer();
    su_rel(ly);
    su_rel(g);
}
// ui2: a None / Default card's picture - a quiet tile with its sign (no piece in it: nothing to photograph)
void su_card_tag(SuDraw& d, const CcRow& r, float x, float y, float sz, float s)
{
    const bool none = r.tag == 1;
    d.rect(x, y, sz, sz, none ? SuCol{0.085f, 0.09f, 0.11f, 1} : SuCol{0.09f, 0.085f, 0.075f, 1});
    for (int q = 0; q < 6; ++q)
        d.rect(x, y + q * sz / 12, sz, sz / 12, su_a(SU_WHITE, 0.05f - q * 0.008f));
    const float cx = x + sz / 2, cy = y + sz * 0.46f, rr = sz * 0.22f;
    d.dot(cx, cy, rr, su_a(none ? SU_WHITE : SU_GOLD, 0.08f));
    d.ring(cx, cy, rr, su_a(none ? SU_WHITE : SU_GOLD, 0.55f), 2.5f * s);
    if (none)  // a ring with a stroke through it
        d.line(cx - rr * 0.70f, cy + rr * 0.70f, cx + rr * 0.70f, cy - rr * 0.70f, su_a(SU_WHITE, 0.55f), 2.5f * s);
    else  // back to how it was
        d.wtext(SF_BIGICON, L"\xE7A7", cx - rr, cy - rr, 2 * rr, 2 * rr, SU_GOLD, 1);
    d.text(SF_SUBTAB, none ? "NOTHING" : "ORIGINAL", x, cy + rr + 10 * s, sz, 22 * s, su_a(none ? SU_WHITE : SU_GOLD, 0.6f), 1);
}
// ui2: a card whose picture is being taken - a dark tile, a turning ring and the words (never a made-up picture)
void su_card_taking(SuDraw& d, const CcRow& r, float x, float y, float sz, float s)
{
    d.rect(x, y, sz, sz, {0.075f, 0.08f, 0.10f, 1});
    for (int q = 0; q < 6; ++q)
        d.rect(x, y + q * sz / 12, sz, sz / 12, su_a(SU_WHITE, 0.04f - q * 0.006f));
    const float cx = x + sz / 2, cy = y + sz * 0.44f;
    su_spin(d, cx, cy, sz * 0.10f, su_spin_phase(), s * 1.1f);
    if (r.ps == 1)
        d.text(SF_VALUE, "Taking picture", x, cy + sz * 0.10f + 12 * s, sz, 22 * s, su_a(SU_WHITE, 0.55f), 1);
}
// a card's picture: the capture of the piece on the editor's copy (ui2: taken by thumbs.inc, one folder per body). Until
// it is there the card says its picture is being taken; the old colour / kind stand-in is only drawn when no picture
// could be taken at all (ps 2: a last resort, and the game's log says so each time a card first falls back to it)
std::unordered_map<uint32_t, char> g_su_standin_said;
void su_card_pic(SuDraw& d, ID2D1RenderTarget* rt, const CcRow& r, float x, float y, float sz, float s)
{
    ID2D1RoundedRectangleGeometry* g = nullptr;
    ID2D1Layer* ly = su_clip_round(rt, x, y, sz, sz, 8 * s, g);
    if (r.tag)
        su_card_tag(d, r, x, y, sz, s);
    else if (ID2D1Bitmap* bm = su_thumb_lk(rt, r.key, g_su_tbody, g_su_tlook)) {
        const D2D1_SIZE_F bs = bm->GetSize();
        const float side = std::min(bs.width, bs.height);  // the middle square of the capture
        const D2D1_RECT_F src = D2D1::RectF((bs.width - side) / 2, (bs.height - side) / 2, (bs.width + side) / 2, (bs.height + side) / 2);
        d.rect(x, y, sz, sz, {0.10f, 0.11f, 0.13f, 1});
        rt->DrawBitmap(bm, D2D1::RectF(x, y, x + sz, y + sz), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, src);
    } else if (r.ps == 1)
        su_card_taking(d, r, x, y, sz, s);
    else {  // the last resort (crash-safe): no picture taken of this piece (ps 2: none could be; 0: no capture asked for it)
        if (g_su_log && r.ps == 2 && !g_su_standin_said[r.key]) {
            g_su_standin_said[r.key] = 1;
            char lb[160];
            snprintf(lb, sizeof lb, "ui2: card %08x (%s, kind %d) drawn with the stand-in - no picture could be taken", r.key, r.text.c_str(), r.wk);
            g_su_log(lb);
        }
        SuCol a{}, b{};
        bool two = false;
        const bool named = su_var_cols(r.var, a, b, two);
        if (!named) {  // no colour in its name: its kind's tint, turned a little by its name, so a page of them is not one card over and over
            a = b = su_kind_tint(r.wk);
            uint32_t hsh = 2166136261u;
            for (char c : r.text)
                hsh = (hsh ^ static_cast<uint8_t>(c)) * 16777619u;
            const float tw = (static_cast<float>(hsh % 1000) / 1000.f - 0.5f) * 0.22f;
            a = b = SuCol{std::clamp(a.r + tw, 0.f, 1.f), std::clamp(a.g - tw * 0.4f, 0.f, 1.f), std::clamp(a.b - tw, 0.f, 1.f), 1};
        }
        d.rect(x, y, sz, sz, a);
        if (two)
            d.rect(x + sz / 2, y, sz / 2, sz, b);
        // light from the top: a white veil that thins out downwards
        for (int q = 0; q < 6; ++q)
            d.rect(x, y + q * sz / 12, sz, sz / 12, su_a(SU_WHITE, 0.10f - q * 0.016f));
        d.rect(x, y + sz * 0.72f, sz, sz * 0.28f, su_a(SU_INK, 0.16f));
        const float lum = two ? (su_lum(a) + su_lum(b)) / 2 : su_lum(a);
        const SuCol gc = lum > 0.62f ? su_a(SU_INK, 0.78f) : su_a(SU_WHITE, 0.92f);
        d.wtext(SF_EMOJI, su_kind_glyph(r.wk), x, y + 2 * s, sz, sz - 4 * s, gc, 1);
    }
    su_clip_pop(rt, ly, g);
    d.frame(x, y, sz, sz, 8 * s, su_a(SU_WHITE, 0.16f), 1 * s);
}
// ---- ui1 snap 2: the colour wheel's place on the screen (for the mouse) and what the mouse is doing with it ----
struct SuWheel {
    int row = -1, t = 0;
    float cx = 0, cy = 0, r0 = 0, r1 = 0;  // the hue ring: centre, inner and outer radius
    float qx = 0, qy = 0, qs = 0;          // the strength / brightness square
    int drag = 0;                          // 0 none, 1 the ring, 2 the square
    int h = 0, sv = 0, vv = 0;             // the colour while the mouse has it (drawn from here until the game says the same)
    bool mine = false;                     // the colour above is newer than what the view says
    ULONGLONG sent = 0, let_go = 0;
} g_suwh;
// Window-thread state. The game validates both the garment and the edit
// session again before accepting input from either wheel.
constexpr int SU_CUSTOM = 18;
constexpr int SU_IRIS = 19;
uint32_t g_custom_hover = 0, g_custom_drag = 0, g_wheel_session = 0;
void su_send_wheel(const CcView& v, bool finish)
{
    const auto& w = g_suwh;
    const int hsv = w.h << 14 | w.sv << 7 | w.vv;
    if (w.t == SU_CUSTOM) {
        if (w.row >= 0 && w.row < static_cast<int>(v.rows.size()) && v.rows[w.row].dye_item == g_custom_drag &&
            v.dye_session == g_wheel_session && v.rows[w.row].dye_rgb >= 0)
            cc_ev(32,w.row,static_cast<float>(hsv));
    } else if (w.t != 17 || v.dye_session == g_wheel_session)
        cc_ev(29, w.t << 24 | hsv, finish ? 1.f : 0.f);
}
// ---- ui1 snap 2: the any-colour wheel - a hue ring, a strength/brightness square in it, the colour now, the last ones used ----
// The mouse drags on it (creator.inc's wndproc: at most one write every 100 ms, a last one on letting go); the pad and the
// keys keep the sliders under it. Drawn from the mouse's own colour while it holds it, else from the page's sliders.
int su_wheel_pack(int t, float h, float sv, float vv)
{
    const int hh = std::clamp(static_cast<int>(std::lround(h)) % 360, 0, 359), ss = std::clamp(static_cast<int>(std::lround(sv * 100)), 0, 100),
              vv2 = std::clamp(static_cast<int>(std::lround(vv * 100)), 0, 100);
    return (t & 0xff) << 24 | hh << 14 | ss << 7 | vv2;
}
std::vector<std::array<int, 3>> su_wheel_recent(const std::string& t)  // "h,s,v;h,s,v"
{
    std::vector<std::array<int, 3>> out;
    size_t at = 0;
    while (at < t.size() && out.size() < 8) {
        const size_t e = t.find(';', at);
        const std::string one = t.substr(at, e == std::string::npos ? std::string::npos : e - at);
        int a = 0, b = 0, c = 0;
        if (sscanf(one.c_str(), "%d,%d,%d", &a, &b, &c) == 3)
            out.push_back({a, b, c});
        if (e == std::string::npos)
            break;
        at = e + 1;
    }
    return out;
}
void su_draw_wheel(SuDraw& d, ID2D1RenderTarget* rt, const CcView& v, const CcRow& r, int row, float x, float y, float wdt, float rh, float s, float lt, float lb, bool compact = false)
{
    float h, sv, vv;
    if (compact) {
        h = float(r.dye_h); sv = r.dye_s / 100.f; vv = r.dye_v / 100.f;
    } else su_hc_now(v, 0, h, sv, vv);
    const int track = compact ? SU_CUSTOM : r.arg;
    if ((g_suwh.mine || g_suwh.drag) && (g_suwh.t != track || g_suwh.row != row ||
        ((compact || track == 17) && v.dye_session != g_wheel_session) || (compact && r.dye_item != g_custom_drag))) {
        g_suwh.mine = false;
        if (g_suwh.drag) {
            g_suwh.drag = 0;
            ReleaseCapture();
        }
    }
    if (g_suwh.mine && g_suwh.row == row) {
        const bool caught = std::fabs(h - g_suwh.h) < 1.5f && std::fabs(sv * 100 - g_suwh.sv) < 1.5f && std::fabs(vv * 100 - g_suwh.vv) < 1.5f;
        if (!g_suwh.drag && (caught || GetTickCount64() - g_suwh.let_go > 1500))
            g_suwh.mine = false;
        else
            h = static_cast<float>(g_suwh.h), sv = g_suwh.sv / 100.f, vv = g_suwh.vv / 100.f;
    }
    const float R1 = (rh - (compact ? 12 : 28) * s) / 2, R0 = R1 - (compact ? 13 : 20) * s;
    const float cx = compact ? x + wdt/2 : x + 18*s + R1, cy = y + rh/2;
    const float qs = (R0 - 8 * s) * 1.41f, qx = cx - qs / 2, qy = cy - qs / 2;
    g_suwh.row = row, g_suwh.t = compact ? SU_CUSTOM : r.arg, g_suwh.cx = cx, g_suwh.cy = cy, g_suwh.r0 = R0, g_suwh.r1 = R1, g_suwh.qx = qx, g_suwh.qy = qy, g_suwh.qs = qs;
    d.round(x, y + 6 * s, wdt, rh - 12 * s, 14 * s, su_a(SU_WHITE, 0.035f));
    // the hue ring: thin arcs, each a little longer than its share so no seam shows
    const int N = 180;
    const float rm = (R0 + R1) / 2, step = 6.2831853f / N;
    for (int k = 0; k < N; ++k) {
        const float a0 = k * step - step * 0.6f, a1 = (k + 1) * step + step * 0.6f;
        d.line(cx + rm * std::cos(a0), cy + rm * std::sin(a0), cx + rm * std::cos(a1), cy + rm * std::sin(a1), su_hsv(k * 360.f / N + 1, 1, 1), R1 - R0);
    }
    const float ha = h * 0.01745329f;
    d.dot(cx + rm * std::cos(ha), cy + rm * std::sin(ha), (R1 - R0) / 2 + 3 * s, SU_WHITE);
    d.dot(cx + rm * std::cos(ha), cy + rm * std::sin(ha), (R1 - R0) / 2 - 1 * s, su_hsv(h, 1, 1));
    // the square: white to the hue across (strength), then down to black (brightness)
    {
        const SuCol hue = su_hsv(h, 1, 1);
        ID2D1GradientStopCollection* st = nullptr;
        ID2D1LinearGradientBrush* gb = nullptr;
        const D2D1_GRADIENT_STOP g1[2] = {{0.f, D2D1::ColorF(1, 1, 1, 1)}, {1.f, D2D1::ColorF(hue.r, hue.g, hue.b, 1)}};
        if (SUCCEEDED(rt->CreateGradientStopCollection(g1, 2, &st)) &&
            SUCCEEDED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(qx, 0), D2D1::Point2F(qx + qs, 0)), st, &gb)))
            rt->FillRectangle(D2D1::RectF(qx, qy, qx + qs, qy + qs), gb);
        su_rel(gb);
        su_rel(st);
        const D2D1_GRADIENT_STOP g2[2] = {{0.f, D2D1::ColorF(0, 0, 0, 0)}, {1.f, D2D1::ColorF(0, 0, 0, 1)}};
        if (SUCCEEDED(rt->CreateGradientStopCollection(g2, 2, &st)) &&
            SUCCEEDED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, qy), D2D1::Point2F(0, qy + qs)), st, &gb)))
            rt->FillRectangle(D2D1::RectF(qx, qy, qx + qs, qy + qs), gb);
        su_rel(gb);
        su_rel(st);
        const float mx = qx + sv * qs, my = qy + (1 - vv) * qs;
        d.ring(mx, my, 8 * s, vv > 0.6f && sv < 0.4f ? SU_INK : SU_WHITE, 2.5f * s);
    }
    auto box = [&](float x0, float y0, float x1, float y1, int k, int idx) {
        const float a = std::max(y0, lt), b = std::min(y1, lb);
        if (b > a)
            g_suh.boxes.push_back({x0, a, x1, b, k, idx});
    };
    box(qx, qy, qx + qs, qy + qs, 12, row);  // (before the ring's box: the square is inside it)
    box(cx - R1 - 4 * s, cy - R1 - 4 * s, cx + R1 + 4 * s, cy + R1 + 4 * s, 11, row);
    if (compact) return;
    // the colour now, big, and the last ones used
    const float rx = cx + R1 + 26 * s, rw = x + wdt - 16 * s - rx;
    // B2 (owner 12-11): whether any colour is on (the wheel row's 4th number; no number: the old pages, on)
    int on = 1;
    {
        int a = 0, b2 = 0, c = 0;
        if (sscanf(r.var.c_str(), "%d,%d,%d,%d", &a, &b2, &c, &on) != 4)
            on = 1;
    }
    if (g_suwh.mine && g_suwh.row == row)
        on = 1;  // (being picked: it is on)
    if (v.sel == row)  // chosen (the keys and the pad work it): a gold edge
        d.frame(x + 1 * s, y + 7 * s, wdt - 2 * s, rh - 14 * s, 14 * s, su_a(SU_GOLD, 0.85f), 2 * s);
    const bool material = r.arg >= 16;
    const std::string label = material ? su_upper(r.text) : r.arg == 2 ? "LOWER HAIR" : r.arg ? "BEARD & BROWS" : su_upper(r.text.substr(0,r.text.find(" - ")));
    d.text(SF_HEAD,label,rx,y+22*s,rw,20*s,su_a(SU_WHITE,0.7f));
    // Keep the exact RGB value entered on the sliders even when integer HSV
    // rounds to a nearby shade. While dragging, follow the cursor immediately.
    const auto colour = material && !(g_suwh.mine && g_suwh.row == row) ?
        SuCol{float(r.key >> 16 & 255)/255, float(r.key >> 8 & 255)/255, float(r.key & 255)/255, 1} : su_hsv(h,sv,vv);
    if (on && (!r.arg || material)) {
        char hex[12];
        snprintf(hex,sizeof hex,"#%02X%02X%02X",unsigned(colour.r*255.f+.5f),
                 unsigned(colour.g*255.f+.5f),unsigned(colour.b*255.f+.5f));
        d.text(SF_VALUE,hex,rx,y+22*s,rw,20*s,SU_DIM,2);
    }
    if (on)
        d.round(rx, y + 46 * s, rw, 64 * s, 10 * s, colour);
    else {  // off: the game's own colour - no made-up swatch for it
        d.round(rx, y + 46 * s, rw, 64 * s, 10 * s, su_a(SU_WHITE, 0.06f));
        d.text(SF_VALUE, "The game's own", rx, y + 46 * s, rw, 64 * s, su_a(SU_WHITE, 0.7f), 1);
    }
    d.frame(rx, y + 46 * s, rw, 64 * s, 10 * s, su_a(SU_WHITE, 0.25f), 1 * s);
    char b[48];
    snprintf(b, sizeof b, "%d\xC2\xB0  %d%%  %d%%", static_cast<int>(std::lround(h)), static_cast<int>(std::lround(sv * 100)), static_cast<int>(std::lround(vv * 100)));
    {  // (12-19 ui3: at 1280 the words ran under the Default pill; where the wheel draws no RECENT block they go under it)
        const std::string info = on ? std::string(b) : std::string("pick on the wheel");
        const bool below = v.ui3 && !compact && !material && (r.arg == 0 || r.arg == 1) && r.value.empty() &&
                           su_width(SF_VALUE, info) > rw - 100 * s;
        d.text(SF_VALUE, info, rx, y + (below ? 142 : 114) * s, rw, 22 * s, SU_DIM);
    }
    {  // B2: Default - any colour off, the game's own colour (Home on the keys)
        const float dw = 92 * s, dh = 24 * s, dx = rx + rw - dw, dy = y + 113 * s;
        d.round(dx, dy, dw, dh, 12 * s, on ? su_a(SU_WHITE, 0.10f) : su_a(SU_GOLD, 0.22f));
        d.frame(dx, dy, dw, dh, 12 * s, on ? su_a(SU_WHITE, 0.30f) : su_a(SU_GOLD, 0.8f), 1 * s);
        d.text(SF_VALUE, "Default", dx, dy, dw, dh, on ? SU_WHITE : SU_GOLD, 1);
        box(dx, dy, dx + dw, dy + dh, 14, r.arg);
    }
    if (material) return;
    if (v.ui3 && !compact && (r.arg == 0 || r.arg == 1) && r.value.empty())
        return;  // ui3: the hair's and beard's colours used last are a row of their own above the wheel (hc_rows)
    const auto rec = su_wheel_recent(r.value);
    d.text(SF_HEAD, "RECENT", rx, y + 144 * s, rw, 20 * s, su_a(SU_WHITE, 0.5f));
    if (rec.empty())
        d.text(SF_VALUE, "none yet", rx, y + 166 * s, rw, 28 * s, su_a(SU_WHITE, 0.35f));
    const float sw = 30 * s, gp = 8 * s;
    for (size_t k = 0; k < rec.size(); ++k) {
        const float sx = rx + static_cast<float>(k % 4) * (sw + gp), sy = y + 168 * s + static_cast<float>(k / 4) * (sw + gp);
        d.round(sx, sy, sw, sw, 7 * s, su_hsv(static_cast<float>(rec[k][0]), rec[k][1] / 100.f, rec[k][2] / 100.f));
        d.frame(sx, sy, sw, sw, 7 * s, su_a(SU_WHITE, 0.22f), 1 * s);
        box(sx, sy, sx + sw, sy + sw, 13, row * 16 + static_cast<int>(k));
    }
}
// ---- ui1 snap 2b: the categories' rail - an icon and a short name for each, down the panel's left edge ----
const wchar_t* su_tab_glyph(const std::string& raw)
{
    std::string l = su_tab_name(raw, false);
    for (char& c : l)
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    auto has = [&](const char* w) { return l.find(w) != std::string::npos; };
    if (has("saved"))
        return L"⭐";
    if (has("choose") || has("people"))
        return L"\U0001F465";
    if (has("character"))
        return L"\U0001F464";
    if (has("look"))
        return L"\U0001F3AD";
    if (has("face"))
        return L"\U0001F642";
    if (has("hair"))
        return L"\U0001F487";
    if (has("makeup"))
        return L"\U0001F484";
    if (has("tattoo"))
        return L"\U0001F409";
    if (has("clothes"))
        return L"\U0001F455";
    if (has("jewel") || has("accessor"))
        return L"\U0001F48D";
    if (has("fit") || has("motion"))
        return L"\U0001F3C3";
    if (has("body"))
        return L"\U0001F9CD";
    if (has("more") || has("slider"))
        return L"\U0001F39A";
    return L"●";
}
void su_rail(SuDraw& d, const CcView& v, const CcWin& w, int now_tab, float s, float H)
{
    const float RW = static_cast<float>(su_rail_w());
    d.rect(0, 0, RW, H, {0.022f, 0.025f, 0.034f, 1});
    d.rect(RW - 1, 0, 1, H, su_a(SU_WHITE, 0.06f));
    std::vector<int> tops;
    for (int i = 0; i < static_cast<int>(v.tabs.size()); ++i)
        if (!su_is_sub(v.tabs[i]))
            tops.push_back(i);
    const int nt = static_cast<int>(tops.size());
    if (!nt)
        return;
    const bool pad = su_pad(v);
    // the keys at its ends (the category before / after), clickable
    const auto it = std::find(tops.begin(), tops.end(), now_tab);
    const int k = it == tops.end() ? 0 : static_cast<int>(it - tops.begin());
    float bw = 0;
    const float kx = RW / 2 - (pad ? 15 : 25) * s;
    su_icon_key(d, pad ? "LB" : "PgUp", kx, 30 * s, s, bw);
    g_suh.boxes.push_back({0, 12 * s, RW, 48 * s, 1, tops[(k + nt - 1) % nt]});
    su_icon_key(d, pad ? "RB" : "PgDn", kx, H - 30 * s, s, bw);
    g_suh.boxes.push_back({0, H - 48 * s, RW, H - 12 * s, 1, tops[(k + 1) % nt]});
    const float y0 = 58 * s, room = H - y0 - 62 * s, ch = std::min(80 * s, room / nt);
    for (int q = 0; q < nt; ++q) {
        const int t = tops[q];
        const float y = y0 + q * ch;
        const bool on = t == now_tab, hov = w.hover_tab == t && !on;
        bool chg = t < static_cast<int>(v.tab_changed.size()) && v.tab_changed[t];
        for (int j = t + 1; j < static_cast<int>(v.tabs.size()) && su_is_sub(v.tabs[j]); ++j)
            chg = chg || (j < static_cast<int>(v.tab_changed.size()) && v.tab_changed[j]);
        if (on) {
            d.round(9 * s, y + 3 * s, RW - 18 * s, ch - 6 * s, 12 * s, SU_WHITE);
            d.round(0, y + ch * 0.22f, 4 * s, ch * 0.56f, 2 * s, SU_PINK);
        } else if (hov)
            d.round(9 * s, y + 3 * s, RW - 18 * s, ch - 6 * s, 12 * s, su_a(SU_WHITE, 0.09f));
        if(su_tab_name(v.tabs[t],false)=="Models"){
            const float mx=RW*.5f,my=y+ch*.34f,a=ch*.18f;
            auto ink=on?SU_INK:SU_WHITE;
            for(int sign:{-1,1}){
                float dx=a*sign;
                d.line(mx,my-a,mx+dx,my-a*.5f,ink,2*s);
                d.line(mx,my,mx+dx,my-a*.5f,ink,2*s);
                d.line(mx+dx,my-a*.5f,mx+dx,my+a*.5f,ink,2*s);
                d.line(mx,my+a,mx+dx,my+a*.5f,ink,2*s);
            }
            d.line(mx,my,mx,my+a,ink,2*s);
        }else d.wtext(SF_RAIL, su_tab_glyph(v.tabs[t]), 0, y + 5 * s, RW, ch * 0.58f, on ? SU_INK : su_a(SU_WHITE, hov ? 1.f : 0.82f), 1);
        d.text(SF_RAILT, su_tab_name(v.tabs[t], true), 4 * s, y + ch * 0.60f, RW - 8 * s, ch * 0.30f, on ? SU_INK : su_a(SU_WHITE, hov ? 0.9f : 0.55f), 1);
        if (chg)
            d.diamond(RW - 22 * s, y + 15 * s, 4 * s, on ? SU_GOLD_INK : SU_GOLD);
        g_suh.boxes.push_back({0, y, RW, y + ch, 1, t});
    }
}
// Use the same translated string for layout and painting. Some DirectWrite
// implementations allow a single long word to overflow a wrapping layout.
// Add line breaks only at shaping cluster boundaries in such words.
struct SuCardLabel {
    std::wstring text;
    int height = 0;
};
SuCardLabel su_card_label(SuFont font, const std::string& text, float width)
{
    if (text.empty()) return {};
    SuCardLabel label{cc_w(text), cc_px(24)};
    if (!g_su.dw || !g_su.fmt[font] || width < 1) return label;
    static float lastWidth = 0, scale = 0;
    static std::map<std::pair<int, std::wstring>, SuCardLabel> cache;
    if (width != lastWidth || g_ccw.s != scale || cache.size() > 16384) {
        cache.clear();
        lastWidth = width;
        scale = g_ccw.s;
    }
    auto key = std::make_pair(int(font), label.text);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    IDWriteTextLayout* layout = nullptr;
    auto measure = [&](DWRITE_TEXT_METRICS& m) {
        return SUCCEEDED(g_su.dw->CreateTextLayout(label.text.c_str(), UINT32(label.text.size()),
                         g_su.fmt[font], width, 8192.f, &layout)) && SUCCEEDED(layout->GetMetrics(&m));
    };
    DWRITE_TEXT_METRICS m{};
    bool ok = measure(m);
    if (ok && m.width > width) {
        std::vector<DWRITE_CLUSTER_METRICS> groups(label.text.size());
        UINT32 count = 0;
        if (SUCCEEDED(layout->GetClusterMetrics(groups.data(), UINT32(groups.size()), &count))) {
            std::wstring wrapped;
            float used = 0;
            size_t pos = 0;
            for (UINT32 i = 0; i < count; ++i) {
                const auto& g = groups[i];
                if (used > 0 && !g.isWhitespace && used + g.width > width - 1) {
                    wrapped += L'\n';
                    used = 0;
                }
                wrapped.append(label.text, pos, g.length);
                pos += g.length;
                used = g.canWrapLineAfter || g.isWhitespace || g.isNewline ? 0 : used + g.width;
            }
            if (pos == label.text.size() && wrapped.size() > pos) {
                label.text = std::move(wrapped);
                su_rel(layout);
                ok = measure(m);
            }
        }
    }
    su_rel(layout);
    if (!ok) return label;
    label.height = int(std::ceil(m.height)) + 1;
    cache.emplace(std::move(key), label);
    return label;
}
int su_caption_h(SuFont font, const std::string& text, float width)
{
    return su_card_label(font, text, width).height;
}
std::string su_caption(const CcRow& r)
{
    return r.var.empty() ? std::string(su_kind_word(r.wk)) : r.var;
}
int su_title_h(const CcRow& r, float width)
{
    return std::max(su_caption_h(SF_CARD, r.text, width), su_caption_h(SF_CARD_B, r.text, width));
}
int su_measure_line(const std::vector<CcRow>& rows, size_t first)
{
    if(rows[first].modelTile)return cc_px(161);
    const SuGrid g = su_grid();
    const float s = g_ccw.s, width = g.cw - 20*s;
    float height = g.h;
    // Reserve the tallest style of each card, including the selected font.
    // Swatches have their own line, even when the entire width is needed.
    for (size_t i = first; i < rows.size() && su_is_card(rows[i]) && (i == first || rows[i].pic != 50);) {
        const auto& r = rows[i++];
        int sub = su_caption_h(SF_STYLE, su_caption(r), width);
        const auto start = i;
        while (i < rows.size() && su_is_card(rows[i]) && rows[i].pic == 51) {
            sub = std::max(sub, su_caption_h(SF_STYLE, su_caption(rows[i]), width));
            ++i;
        }
        height = std::max(height, g.pic + (i > start ? 56 : 28)*s + su_title_h(r, width) + sub);
    }
    return int(std::ceil(height + g.gap));
}
// ---- ui3 (12-19): a place of the Character page's strip of saved characters - its portrait, its name, TRYING ON; an empty place:
// a thin frame, a plus and SAVE HERE. A used place's MORE (the ... at its top right) is a box of its own (kind 24, i: the place).
void su_draw_tile(SuDraw& d, const CcView& v, const CcWin& w, int i, float LX0, float LW, float y, float lh, float s, float lt, float lb)
{
    const CcRow& r = v.rows[i];
    const float gap = 8 * s, tw = (LW - 3 * gap) / 4, x = LX0 + static_cast<float>(r.gx) * (tw + gap);
    const float y0 = y + 4 * s, th = lh - 8 * s, rr = 10 * s;
    const bool sel = i == v.sel, hov = !sel && i == w.hover_row, used = r.pic == 3 || r.pic == 7, trying = r.value == "trying on";
    auto box = [&](float x0, float y0b, float x1, float y1, int kind, int idx) {
        const float a = std::max(y0b, lt), b = std::min(y1, lb);
        if (b > a)
            g_suh.boxes.push_back({x0, a, x1, b, kind, idx});
    };
    const SuCol fg = sel ? SU_INK : SU_WHITE, fgd = sel ? su_a(SU_INK, 0.62f) : SU_DIM;
    if (sel)
        d.round(x, y0, tw, th, rr, SU_WHITE);
    else if (used)
        d.round(x, y0, tw, th, rr, su_a(SU_WHITE, hov ? 0.14f : 0.06f));
    else {
        if (hov)
            d.round(x, y0, tw, th, rr, su_a(SU_WHITE, 0.08f));
        d.frame(x, y0, tw, th, rr, su_a(SU_WHITE, 0.22f), 1 * s);
    }
    if (trying && !sel)
        d.frame(x, y0, tw, th, rr, SU_PINK, 2 * s);
    const float ar = std::min(24 * s, tw * 0.26f), acx = x + tw / 2, acy = y0 + 12 * s + ar;
    if (r.pic == 7) {  // a saved outfit: its number in a disc
        d.dot(acx, acy, ar, sel ? su_a(SU_INK, 0.12f) : su_a(SU_TEAL, 0.22f));
        d.text(SF_SUBTAB, std::to_string(r.arg), acx - ar, acy - 10 * s, 2 * ar, 20 * s, sel ? SU_INK : SU_WHITE, 1);
    } else if (used)
        su_avatar(d, 3, r.text, acx, acy, ar, s, sel, r.key);
    else {
        d.ring(acx, acy, ar, su_a(sel ? SU_INK : SU_TEAL, 0.55f), 1.5f * s);
        d.wtext(SF_ICON, L"\xE710", acx - ar, acy - ar, 2 * ar, 2 * ar, sel ? SU_INK : SU_TEAL);
    }
    const float ty = acy + ar + 8 * s;
    d.text(SF_SUBTAB, su_upper(used ? r.text : std::string("Save here")), x + 6 * s, ty, tw - 12 * s, 20 * s, used ? fg : (sel ? SU_INK : SU_TEAL), 1);
    if (trying) {
        const std::string t = "TRYING ON";
        const float pw = std::min(tw - 12 * s, su_width(SF_SUBTAB, t) + 14 * s), px = x + (tw - pw) / 2, py = ty + 22 * s;
        d.round(px, py, pw, 18 * s, 9 * s, sel ? SU_INK : SU_PINK);
        d.text(SF_SUBTAB, t, px, py, pw, 18 * s, SU_WHITE, 1);
    } else
        d.text(SF_VALUE, used || !r.sub.empty() ? r.sub : std::string("Empty"), x + 6 * s, ty + 20 * s, tw - 12 * s, 20 * s, fgd, 1);
    if (used) {  // its MORE: before the place's own box (the first box hit wins)
        const float mb = 22 * s, mx = x + tw - mb - 5 * s, my = y0 + 5 * s;
        const bool lit = r.on;  // (its fold is open)
        d.round(mx, my, mb, mb, 6 * s, lit ? (sel ? SU_INK : SU_WHITE) : su_a(fg, 0.10f));
        d.wtext(SF_ICON, L"\xE712", mx, my, mb, mb, lit ? (sel ? SU_WHITE : SU_INK) : su_a(fg, 0.8f));
        box(mx, my, mx + mb, my + mb, 24, (r.pic == 7 ? 1000000 : 100) + r.arg);  // (MoreFold's a: an outfit / a place)
    }
    box(x, y0, x + tw, y0 + th, 10, i);
}
// ---- ui1 snap 2b: a piece card of the grid - its picture, a badge when on, its name, its styles as swatches ----
void su_draw_card(SuDraw& d, ID2D1RenderTarget* rt, const CcView& v, const CcWin& w, int i, float x, float y, const SuGrid& G, float s, float lt, float lb)
{
    const int e = su_card_end(v, i), m = e - i + 1;
    const bool sel = v.sel >= i && v.sel <= e;
    const bool hov = !sel && w.hover_row >= i && w.hover_row <= e;
    int worn = -1, trying = -1;
    for (int q = i; q <= e; ++q) {
        if (v.rows[q].on && worn < 0)
            worn = q;
        if (v.rows[q].value == "trying on")
            trying = q;
    }
    const int shown = su_card_shown(v,i,e);
    const CcRow& r = v.rows[i];
    const CcRow& sr = v.rows[shown];
    const float cw = G.cw, ch = G.h, rr = 12 * s;
    auto box = [&](float x0, float y0, float x1, float y1, int idx) {
        const float a = std::max(y0, lt), b = std::min(y1, lb);
        if (b > a)
            g_suh.boxes.push_back({x0, a, x1, b, 10, idx});
    };
#ifdef MODMEE_LOCAL_GARMENTS
    if(r.modelTile){
        d.round(x,y,cw,ch,rr,sel?SU_WHITE:su_a(SU_WHITE,hov?.15f:.065f));
        const float px=x+5*s,py=y+5*s,pw=cw-10*s,ph=ch-61*s;
        d.round(px,py,pw,ph,8*s,{.105f,.125f,.155f,1});
        bool shownImage=false;
        if(auto p=r.outfitPhoto;p&&p->w&&p->h&&p->pixels.size()==size_t(p->w)*p->h){
            ID2D1Bitmap* bitmap=nullptr;
            auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
            if(SUCCEEDED(rt->CreateBitmap(D2D1::SizeU(p->w,p->h),p->pixels.data(),p->w*4,&props,&bitmap))){
                float k=std::min(pw/p->w,ph/p->h),left=px+(pw-p->w*k)*.5f,top=py+(ph-p->h*k)*.5f;
                rt->DrawBitmap(bitmap,D2D1::RectF(left,top,left+p->w*k,top+p->h*k),r.modelGone?.32f:1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                su_rel(bitmap);shownImage=true;
            }
        }
        if(r.modelGone){  // 12-19: removed, its slot frees after a restart - dimmed, REMOVED across it (Enter opens it: Keep)
            const float by=py+ph*.5f-15*s;
            d.rect(px,by,pw,30*s,su_a(SU_INK,.82f));
            d.text(SF_SUBTAB,"REMOVED",px,by,pw,30*s,SU_GOLD,1);
        }else if(!shownImage)d.text(SF_HELP,"No image",px,py,pw,ph,SU_DIM,1);
        d.text(SF_VALUE,r.text,x+8*s,py+ph+1*s,cw-16*s,26*s,sel?SU_INK:r.modelGone?SU_DIM:SU_WHITE);
        d.text(SF_HELP,r.var,x+8*s,py+ph+26*s,cw-16*s,22*s,sel?su_a(SU_INK,.78f):r.modelGone?SU_GOLD:SU_TEAL);
        if(r.rest){
            d.round(px+4*s,py+4*s,80*s,23*s,4*s,SU_INK);
            d.text(SF_HELP,"Limited",px+4*s,py+4*s,80*s,23*s,SU_GOLD,1);
        }
        box(x,y,x+cw,y+ch,i);return;
    }
#endif
    d.round(x, y, cw, ch, rr, sel ? su_a(SU_WHITE, 0.13f) : hov ? su_a(SU_WHITE, 0.085f) : su_a(SU_WHITE, 0.04f));
    const float px = x + 7 * s, py = y + 7 * s, ps = G.pic;
    su_card_pic(d, rt, sr, px, py, ps, s);
    if ((sel || hov) && !sr.sub.empty()) {  // what it takes the place of: a band over the picture's foot
        std::string t = sr.sub;
        t[0] = static_cast<char>(toupper(static_cast<unsigned char>(t[0])));
        // (12-19: a card with a CUSTOM colour pill at its foot gets the band just above the pill; it was drawn under it)
        const float by = py + ps - 32 * s - (sr.dye_item && ps >= 92 * s ? 35 * s : 0.f);
        ID2D1RoundedRectangleGeometry* g = nullptr;
        ID2D1Layer* ly = su_clip_round(rt, px, py, ps, ps, 8 * s, g);
        d.rect(px, by, ps, 32 * s, su_a(SU_INK, 0.86f));
        d.wtext(SF_ICON, L"\xE8AB", px + 6 * s, by, 22 * s, 32 * s, SU_GOLD, 1);
        d.text(SF_VALUE, t, px + 30 * s, by, ps - 38 * s, 32 * s, SU_GOLD);
        su_clip_pop(rt, ly, g);
    }
    if (trying >= 0 || worn >= 0) {  // ON NOW (gold, a tick) or TRYING ON (pink)
        const bool t = trying >= 0;
        const std::string b = t ? "TRYING ON" : "ON NOW";
        const float bh = 24 * s, bw = su_width(SF_SUBTAB, b) + (t ? 20 : 38) * s;
        d.round(px + 8 * s, py + 8 * s, bw, bh, bh / 2, t ? SU_PINK : SU_GOLD);
        if (!t)
            d.wtext(SF_ICON, L"\xE73E", px + 15 * s, py + 8 * s, 16 * s, bh, SU_INK, 1);
        d.text(SF_SUBTAB, b, px + 8 * s + (t ? 0 : 18 * s), py + 8 * s, bw - (t ? 0 : 18 * s), bh, t ? SU_WHITE : SU_INK, 1);
    }
    if (sel)
        d.frame(x, y, cw, ch, rr, SU_WHITE, 2.5f * s);
    else if (hov)
        d.frame(x, y, cw, ch, rr, su_a(SU_WHITE, 0.45f), 1.5f * s);
    else if (worn >= 0)
        d.frame(x, y, cw, ch, rr, su_a(SU_GOLD, 0.7f), 1.5f * s);
    const float ty = py + ps + 7 * s;
    const float width = cw - 20*s;
    const float title = float(su_title_h(r, width));
    const SuFont font = sel ? SF_CARD_B : SF_CARD;
    const auto name = su_card_label(font, r.text, width);
    const auto style = su_card_label(SF_STYLE, su_caption(sr), width);
    d.wtext(font, name.text.c_str(), x + 10*s, ty, width, title, sel || hov ? SU_WHITE : su_a(SU_WHITE, 0.9f), 0);
    d.wtext(SF_STYLE, style.text.c_str(), x + 10*s, ty + title + 3*s, width, float(style.height), SU_DIM, 0);
    const float lh = 24*s, ly = y + ch - 33*s;
    if (m > 1) {  // its styles: a swatch each (the colour its name says; else its first letter), the shown one ringed
        const int capacity = std::clamp(int((width / s - 34) / 24), 1, 6);
        const int nshow = m <= 6 && m * 24*s <= width ? m : std::min(m, capacity);
        float sx = x + 10 * s;
        for (int q = 0; q < nshow; ++q) {
            const int ri = i + q;
            const CcRow& qr = v.rows[ri];
            const float rad = 8.5f * s, cx = sx + rad + 2 * s, cyy = ly + lh / 2;
            SuCol a{}, b{};
            bool two = false;
            if (su_var_cols(qr.var, a, b, two)) {
                d.dot(cx, cyy, rad, a);
                if (two)
                    d.dot(cx + rad * 0.45f, cyy + rad * 0.45f, rad * 0.5f, b);
                d.ring(cx, cyy, rad, su_a(SU_WHITE, 0.28f), 1 * s);
            } else {
                d.dot(cx, cyy, rad, su_a(SU_WHITE, 0.13f));
                const std::string lt2 = qr.var.empty() || static_cast<unsigned char>(qr.var[0]) >= 128 || qr.var.rfind("Style ", 0) == 0 ? std::to_string(q + 1) : qr.var.substr(0, 1);
                d.text(SF_VALUE, lt2, cx - rad, cyy - rad - 1 * s, 2 * rad, 2 * rad, su_a(SU_WHITE, 0.9f), 1);
            }
            if (ri == shown)
                d.ring(cx, cyy, rad + 3.2f * s, SU_WHITE, 1.8f * s);
            if (qr.on)
                d.dot(cx + rad * 0.8f, cyy - rad * 0.8f, 3.2f * s, SU_GOLD);
            box(cx - rad - 3 * s, cyy - rad - 4 * s, cx + rad + 3 * s, cyy + rad + 4 * s, ri);
            sx += 2 * rad + 7 * s;
        }
        if (m > nshow) {
            const float more=std::min(42*s,x+cw-sx-3*s);
            d.round(sx,ly,more,lh,lh/2,su_a(SU_GOLD,.18f));
            d.text(SF_VALUE, "+" + std::to_string(m - nshow), sx, ly, more, lh, SU_GOLD,1);
            if(std::min(ly+lh,lb)>std::max(ly,lt))
                g_suh.boxes.push_back({sx,std::max(ly,lt),sx+more,std::min(ly+lh,lb),20,shown});
        }
    }
    if (sr.dye_item && ps >= 92*s) {
        const bool ready = sr.dye_rgb >= 0;
        const bool active = g_custom_hover == sr.dye_item || (g_suwh.drag && g_custom_drag == sr.dye_item);
        const float w0 = std::min(ps - 8*s, 108*s), h0 = 27*s;
        const float x0 = px + (ps - w0)/2, y0 = py + ps - h0 - 4*s;
        if (active && ready) {
            d.round(px,py,ps,ps,8*s,su_a(SU_INK,.98f));
            if (ps >= 110*s)
                su_draw_wheel(d,rt,v,sr,shown,px,py,ps,ps-h0-5*s,s,lt,lb,true);
        }
        const auto rgb = sr.dye_rgb;
        const SuCol tint{float(rgb >> 16 & 255)/255, float(rgb >> 8 & 255)/255, float(rgb & 255)/255, 1};
        d.round(x0,y0,w0,h0,h0/2,active ? SU_GOLD : su_a(SU_INK,.96f));
        d.frame(x0,y0,w0,h0,h0/2,active ? SU_GOLD : su_a(SU_WHITE,.52f),s);
        if (ready) d.dot(x0+15*s,y0+h0/2,7*s,tint);
        else for (int j=0;j<12;++j) {
            const float a = float(j)*6.2831853f/12;
            d.dot(x0+(15+4*std::cos(a))*s,y0+h0/2+4*std::sin(a)*s,3*s,su_hsv(j*30.f,1,1));
        }
        d.ring(x0+15*s,y0+h0/2,7*s,SU_WHITE,1.2f*s);
        d.text(SF_SUBTAB,"CUSTOM",x0+23*s,y0,w0-27*s,h0,active ? SU_INK : SU_WHITE,1);
        if (std::min(y0+h0,lb) > std::max(y0,lt))
            g_suh.boxes.push_back({x0,std::max(y0,lt),x0+w0,std::min(y0+h0,lb),18,shown});
    }
    if (sr.favorite_key && !(g_suwh.drag && g_custom_drag)) {
        // The star belongs to the displayed swatch, not the first row of the card.
        const float size=31*s, sx=px+ps-size-4*s;
        const bool badge=trying>=0 || worn>=0;
        const float sy=py+((badge && ps<148*s) ? 36 : 4)*s;
        const float top=std::max(sy,lt), bottom=std::min(sy+size,lb);
        d.round(sx,sy,size,size,size/2,su_a(SU_INK,.90f));
        d.wtext(SF_ICON,sr.favorite ? L"\xE735" : L"\xE734",sx,sy,size,size,
                sr.favorite ? SU_GOLD : SU_WHITE,1);
        if (bottom>top) g_suh.boxes.push_back({sx,top,sx+size,bottom,19,shown});
    }
    box(x, y, x + cw, y + ch, shown);  // (after the swatches: the first box under the mouse wins)
}
// an empty list: a big quiet picture and its line of words (never a blank page)
// Garment Studio: the preview picture in its row, kept to its proportions, its caption under it
void su_draw_studio(SuDraw& d, const CcRow& r, float x, float y, float wdt, float h, float s)
{
    auto& p = g_su_studio;
    {
        std::lock_guard<std::mutex> lk(p.mu);
        if (p.w > 0 && p.h > 0 && p.bgra.size() == size_t(p.w) * size_t(p.h) && (p.shown != p.version || p.owner != d.rt || !p.bm)) {
            su_rel(p.bm);
            const auto props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            if (SUCCEEDED(d.rt->CreateBitmap(D2D1::SizeU(UINT32(p.w), UINT32(p.h)), p.bgra.data(), UINT32(p.w) * 4, &props, &p.bm)))
                p.shown = p.version, p.owner = d.rt;
        }
    }
    const float cap = 26 * s, ph = h - cap - 8 * s;
    d.round(x, y + 4 * s, wdt, ph, 4 * s, su_a(SU_WHITE, 0.05f));
    if (p.bm && ph > 0) {
        const auto sz = p.bm->GetSize();
        const float k = std::min(wdt / std::max(1.f, sz.width), ph / std::max(1.f, sz.height));
        const float bw = sz.width * k, bh = sz.height * k;
        d.rt->DrawBitmap(p.bm, D2D1::RectF(x + (wdt - bw) / 2, y + 4 * s + (ph - bh) / 2, x + (wdt + bw) / 2, y + 4 * s + (ph + bh) / 2), 1.f,
                         D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    d.text(SF_NOTE, r.text, x + 4 * s, y + h - cap - 2 * s, wdt - 8 * s, cap, su_a(SU_WHITE, 0.6f), 1);
}
void su_draw_empty(SuDraw& d, const CcRow& r, float x, float y, float wdt, float h, float s)
{
    d.round(x, y + 8 * s, wdt, h - 16 * s, 14 * s, su_a(SU_WHITE, 0.035f));
    d.frame(x, y + 8 * s, wdt, h - 16 * s, 14 * s, su_a(SU_WHITE, 0.08f), 1 * s);
    d.dot(x + wdt / 2, y + 58 * s, 30 * s, su_a(SU_PINK, 0.14f));
    d.wtext(SF_BIGICON, L"\xE721", x, y + 28 * s, wdt, 60 * s, SU_PINK, 1);
    if (IDWriteTextFormat* f = g_su.fmt[SF_HELPW]) {  // the words, centred, over as many lines as they need
        const std::wstring ws = cc_w(r.text);
        f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        d.rt->DrawText(ws.c_str(), static_cast<UINT32>(ws.size()), f, D2D1::RectF(x + 24 * s, y + 98 * s, x + wdt - 24 * s, y + h - 12 * s), d.b(su_a(SU_WHITE, 0.72f)));
        f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    }
}
// false when nothing was drawn: the DC would not bind, or the device went away (the next frame makes a new one)
bool su_paint_into(const CcView& v, CcWin& w, int W, int H, int cols)
{
    ID2D1DCRenderTarget* rt = g_su.rt;
    const RECT rc{0, 0, cols > 0 && cols < W ? cols : W, H};  // cols: nothing right of them is drawn, the last picture stays there
    if (FAILED(rt->BindDC(g_su.mem, &rc))) {
        su_free();
        return false;
    }
    const float s = w.s;
    rt->BeginDraw();
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt->Clear(D2D1::ColorF(0, 0, 0, 0));
    SuDraw d(rt);
    g_suh.boxes.clear();
    g_sua.over = g_sua.covered = false, g_sua.again = 0;
    if (v.import_id && !v.model_edit && v.inline_load && v.rows.size()==3) {
        // Preserve the viewer and request ticket, with just one input target.
        g_sua.busy=false;
        const float width=std::min(528.f*s,float(W)-24*s);
        const SuCol accent=v.busy?SU_TEAL:SU_GOLD;
        d.round(12*s,12*s,width,234*s,14*s,su_a(SU_INK,.98f));
        d.dot(65*s,66*s,31*s,su_name_col(v.base));
        d.text(SF_TAB,su_upper(v.base.substr(0,1)),34*s,35*s,62*s,62*s,SU_INK,1);
        d.ring(65*s,66*s,35*s,accent,1.5f*s);
        d.text(SF_EYEBROW,v.rows[0].text,116*s,29*s,width-128*s,24*s,accent);
        d.text(SF_TITLE,su_keep_tail(SF_TITLE,su_upper(v.base),width-128*s),115*s,48*s,width-128*s,48*s,SU_WHITE);
        d.rect(28*s,114*s,width-32*s,1*s,SU_LINE);
        if(v.busy)su_spin(d,50*s,149*s,11*s,su_spin_phase(),s,accent);
        auto msg=v.rows[1].text;
        const float left=v.busy?76*s:31*s,room=width-left-6*s;
        size_t split=msg.size();
        while(split>0&&su_width(SF_SUB,msg.substr(0,split))>room){
            auto pos=msg.rfind(' ',split-1);
            if(pos==std::string::npos)break;
            split=pos;
        }
        const bool wrap=split<msg.size();
        d.text(SF_SUB,msg.substr(0,split),left,(wrap?121:132)*s,room,30*s,SU_WHITE);
        if(wrap)d.text(SF_SUB,msg.substr(split+1),left,147*s,room,30*s,SU_WHITE);
        const auto b=modmee::panel::import_button(s);
        d.round(b.x,b.y,b.w,b.h,8*s,su_a(SU_WHITE,.11f));
        d.text(SF_SUBTAB,v.rows[2].text,b.x,b.y,b.w,b.h,SU_WHITE,1);
        d.text(SF_SUB,v.keys,198*s,b.y,width-204*s,b.h,SU_DIM,2);
        if(FAILED(rt->EndDraw())){su_free();w.dirty=true;return false;}
        return true;
    }
    if (v.import_id && !v.model_edit) {
        // Keep the world and both live previews visible to the right of the F5 card.
        g_sua.busy = false;
        const float width=std::min(452.f*s,0.46f*float(W));
        d.round(12*s,12*s,width,234*s,12*s,su_a(SU_INK,0.97f));
        d.rect(24*s,30*s,3*s,18*s,SU_GOLD);
        d.text(SF_EYEBROW,"MODMEE   /   CHARACTER",36*s,24*s,width-42*s,29*s,SU_GOLD);
        d.text(SF_TITLE,v.base,24*s,57*s,width-25*s,49*s,SU_WHITE,0,false);
        d.text(SF_SUB,v.note,24*s,108*s,width-26*s,32*s,SU_WHITE);
        d.text(SF_SUB,v.keys,24*s,142*s,width-26*s,28*s,SU_DIM);
        const auto b=modmee::panel::import_button(s);
        d.round(b.x,b.y,b.w,b.h,6*s,su_a(SU_WHITE,0.12f));
        d.text(SF_SUBTAB,v.busy?"Cancel   Esc":"Close   Esc",b.x,b.y,b.w,b.h,SU_WHITE,1);
        if (v.busy) for (int k=0;k<8;++k) {
            const float a=6.2831853f*float(k)/8;
            d.dot(width-21*s+std::sin(a)*8*s,39*s-std::cos(a)*8*s,2*s,
                  k==v.busy-1?SU_GOLD:su_a(SU_GOLD,.25f));
        }
        if (FAILED(rt->EndDraw())) { su_free(); w.dirty=true; return false; }
        return true;
    }
    const CcLay L = su_lay();
    const float PW = static_cast<float>(L.pw);
    su_thumbs_gen(v.tgen);  // ui2: new pictures taken - the missing ones are looked for again
    g_su_tbody = v.tbody;
    g_su_tlook = v.tlook;

    // the panel: dark, darker at the left edge, a soft edge to the picture. Solid (12-10 "make it nice"): at 0.86-0.965 the
    // Larp overlay's figures and the minimap still showed through behind the words
    {
        ID2D1LinearGradientBrush* gb = nullptr;
        ID2D1GradientStopCollection* st = nullptr;
        const D2D1_GRADIENT_STOP gs[3] = {{0.f, D2D1::ColorF(0.035f, 0.04f, 0.055f, 1.f)}, {0.78f, D2D1::ColorF(0.05f, 0.055f, 0.075f, 1.f)},
                                          {1.f, D2D1::ColorF(0.06f, 0.065f, 0.085f, 1.f)}};
        if (SUCCEEDED(rt->CreateGradientStopCollection(gs, 3, &st)) &&
            SUCCEEDED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(PW, 0)), st, &gb)))
            rt->FillRectangle(D2D1::RectF(0, 0, PW, static_cast<float>(H)), gb);
        su_rel(gb);
        su_rel(st);
        const D2D1_GRADIENT_STOP gs2[2] = {{0.f, D2D1::ColorF(0, 0, 0, 0.28f)}, {1.f, D2D1::ColorF(0, 0, 0, 0)}};  // the shadow it throws
        if (SUCCEEDED(rt->CreateGradientStopCollection(gs2, 2, &st)) &&
            SUCCEEDED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(PW, 0), D2D1::Point2F(PW + 26 * s, 0)), st, &gb)))
            rt->FillRectangle(D2D1::RectF(PW, 0, PW + 26 * s, static_cast<float>(H)), gb);
        su_rel(gb);
        su_rel(st);
        d.rect(PW - 1, 0, 1, static_cast<float>(H), su_a(SU_WHITE, 0.07f));
    }

    // the head: "MODMEE", whose look it is (big), what is on them
    std::string title = v.base, sub;
    if (const auto c = v.base.find(": "); c != std::string::npos)
        title = v.base.substr(0, c), sub = v.base.substr(c + 2);
    if (v.who == 3 && v.npc.empty())  // choosing who to edit: nobody is in the editor yet
        title = "Any person", sub = "Choose who to edit";
    if (!sub.empty())
        sub[0] = static_cast<char>(toupper(static_cast<unsigned char>(sub[0])));
    const float X0 = static_cast<float>(L.list_x0);
    if(v.modelShelf){
        d.text(SF_EYEBROW,"MODMEE   /   LIBRARY",X0,20*s,PW-X0-36*s,24*s,SU_PINK);
        d.text(SF_TITLE,"MODELS",X0,43*s,PW-X0-36*s,58*s,SU_WHITE);
        // The badge: as wide as its words (12-19: "8/8 USED  ·  4 FREE AFTER RESTART", gold while removals wait for a
        // restart), on two lines at its dot when the title needs the room
        const std::string& st=v.modelStatus;
        const SuCol bc=v.modelWaiting?SU_GOLD:SU_TEAL;
        const float room=std::max(188*s,PW-34*s-(X0+su_width(SF_TITLE,"MODELS")+28*s)),one=su_width(SF_SUBTAB,st)+30*s;
        const size_t dot=st.find("  \xC2\xB7  ");
        if(one<=room||dot==std::string::npos){
            const float ww=std::min(room,std::max(188*s,one)),xx=PW-ww-34*s;
            d.round(xx,46*s,ww,42*s,8*s,su_a(bc,.11f));
            d.text(SF_SUBTAB,st,xx,46*s,ww,42*s,bc,1);
        }else{
            const std::string top=st.substr(0,dot),low=st.substr(dot+6);
            const float ww=std::min(room,std::max({188*s,su_width(SF_SUBTAB,top)+30*s,su_width(SF_SUBTAB,low)+30*s})),xx=PW-ww-34*s;
            d.round(xx,38*s,ww,58*s,8*s,su_a(bc,.11f));
            d.text(SF_SUBTAB,top,xx,40*s,ww,27*s,bc,1);
            d.text(SF_SUBTAB,low,xx,66*s,ww,27*s,bc,1);
        }
    }else{  // ui1 snap 2b: the character card - a portrait, whose look it is (big), what is on them
        const float cy0 = 16 * s, chh = 96 * s;
        d.round(X0 - 10 * s, cy0, PW - X0 - 24 * s, chh, 14 * s, su_a(SU_WHITE, 0.045f));
        const float ar = 34 * s, acx = X0 + 8 * s + ar, acy = cy0 + chh / 2;
        const int ap = v.who == 1 ? 0 : v.who == 2 ? 1 : v.who == 3 ? (v.npc.empty() ? 2 : 4) : 2;
        const bool custom=v.model_edit;
        if(custom){
            d.dot(acx,acy,ar,su_name_col(title));
            d.text(SF_TAB,su_upper(title.substr(0,1)),acx-ar,acy-ar,2*ar,2*ar,SU_INK,1);
        }else su_avatar(d, ap, title.empty() ? "?" : title, acx, acy, ar, s, false, v.who_key);
        d.ring(acx, acy, ar + 4 * s, custom?SU_TEAL:SU_PINK, 2 * s);
        const float tx = acx + ar + 20 * s, tw = PW - tx - 44 * s;
        d.text(SF_EYEBROW, custom?"CUSTOM CHARACTER":"MODMEE  \xC2\xB7  CHARACTER", tx, cy0 + 12 * s, tw, 18 * s, custom?SU_TEAL:SU_PINK);
        d.text(SF_TITLE, su_upper(title.empty() ? "Character" : title), tx - 2 * s, cy0 + 26 * s, tw, 46 * s, SU_WHITE);
        d.text(SF_SUB, sub, tx, cy0 + 68 * s, tw, 22 * s, SU_DIM);
    }

    // ui1 snap 2b: the categories as a rail of icons down the left edge (was a strip of words under the head)
    const int g_now_tab = su_group_of(v, v.tab);
    su_rail(d, v, w, g_now_tab, s, static_cast<float>(H));
    // the page's kinds (Clothes: Tops, Shirts...): a smaller strip that slides to keep the chosen one in the middle,
    // as a shop's racks; arrows at its ends, Left/Right on the list, a click
    if (!v.kinds.empty()) {
        const float ty = static_cast<float>(L.kind_y), th = 30 * s, aw = 28 * s;
        const int nk = static_cast<int>(v.kinds.size()), cur = std::clamp(v.kind, 0, nk - 1);
        const float sx0 = X0 + aw + 4 * s, sx1 = PW - 40 * s - aw - 4 * s, room = sx1 - sx0;
        std::vector<float> kw(nk);
        float total = 0, at = 0;
        auto count_of = [&](int i) {  // ui1: how many pieces the kind has ("HOODIES 42")
            return i < static_cast<int>(v.kind_count.size()) && v.kind_count[i] >= 0 ? std::to_string(v.kind_count[i]) : std::string();
        };
        for (int i = 0; i < nk; ++i) {
            const bool ch = i < static_cast<int>(v.kind_changed.size()) && v.kind_changed[i];
            const std::string cnt = count_of(i);
            kw[i] = su_width(SF_SUBTAB, su_upper(v.kinds[i])) + 24 * s + (ch ? 10 * s : 0) + (cnt.empty() ? 0.f : su_width(SF_VALUE, cnt) + 6 * s);
            if (i == cur)
                at = total;
            total += kw[i];
        }
        // whole kinds only, the chosen one as near the middle as the ends allow; the spaces spread to fill the strip
        int k0 = cur, k1 = cur;
        float used = kw[cur];
        for (bool grew = true; grew;) {
            grew = false;
            if (k1 + 1 < nk && used + kw[k1 + 1] <= room + 0.5f && (k1 - cur <= cur - k0 || k0 == 0 || used + kw[k0 - 1] > room + 0.5f))
                used += kw[++k1], grew = true;
            else if (k0 > 0 && used + kw[k0 - 1] <= room + 0.5f)
                used += kw[--k0], grew = true;
        }
        (void)at;
        (void)total;
        const float spread = (k0 == 0 && k1 == nk - 1) || k1 == k0 ? 0.f : (room - used) / static_cast<float>(k1 - k0 + 1);
        for (int side = 0; side < 2; ++side) {  // the arrows: the kind before / after
            const float ax = side == 0 ? X0 : sx1 + 4 * s;
            const int to = (cur + (side == 0 ? nk - 1 : 1)) % nk;
            const bool hov = w.hover_kind == to;  // (lit with the kind it leads to)
            d.wtext(SF_ICON, side == 0 ? L"\xE76B" : L"\xE76C", ax, ty, aw, th, hov ? SU_WHITE : su_a(SU_WHITE, 0.55f));
            g_suh.boxes.push_back({ax, ty, ax + aw, ty + th, 7, to});
        }
        float x = sx0;
        for (int i = k0; i <= k1; ++i) {
            const float tw = kw[i], ix = x + spread / 2;  // the kind's own cell, in the middle of its share of the strip
            const bool on = i == cur, hov = w.hover_kind == i && !on;
            const bool ch = i < static_cast<int>(v.kind_changed.size()) && v.kind_changed[i];
            const std::string cnt = count_of(i);
            const SuCol kc = on ? SU_WHITE : hov ? su_a(SU_WHITE, 0.85f) : SU_DIM;
            if (cnt.empty())
                d.text(SF_SUBTAB, su_upper(v.kinds[i]), ix, ty, tw - (ch ? 10 * s : 0), th, kc, 1);
            else {  // the name and its count, together in the middle of the cell
                const float nw = su_width(SF_SUBTAB, su_upper(v.kinds[i])), cw = su_width(SF_VALUE, cnt);
                const float x0 = ix + (tw - (ch ? 10 * s : 0) - nw - 6 * s - cw) / 2;
                d.text(SF_SUBTAB, su_upper(v.kinds[i]), x0, ty, nw + 2 * s, th, kc);
                d.text(SF_VALUE, cnt, x0 + nw + 6 * s, ty + 1 * s, cw + 2 * s, th, on ? su_a(SU_WHITE, 0.7f) : su_a(SU_WHITE, 0.4f));
            }
            if (on)
                d.rect(ix + 8 * s, ty + th - 3 * s, tw - 16 * s - (ch ? 10 * s : 0), 3 * s, SU_WHITE);
            if (ch)
                d.diamond(ix + tw - 12 * s, ty + th / 2, 3.5f * s, SU_GOLD);
            g_suh.boxes.push_back({x, ty, x + tw + spread, ty + th, 7, i});
            x += tw + spread;
        }
        d.rect(X0, ty + th, PW - X0 - 40 * s, 1, SU_LINE);
    }
    // the parts of the chosen category (Body: Chest, Belly...): a smaller strip, text only, the chosen one underlined
    if (L.subs && (v.kinds.empty() || L.both)) {  // ui3: also over a page's kinds, so Makeup / Tattoos / Outfits stay one click away
        const float ty = static_cast<float>(L.sub_y), th = 30 * s;
        float x = X0;
        auto item = [&](int i, const std::string& n) {
            const float tw = su_width(SF_SUBTAB, n) + 20 * s;
            if (x + tw > PW - 30 * s)
                return;
            const bool on = i == v.tab, hov = w.hover_tab == i;
            const bool ch = i < static_cast<int>(v.tab_changed.size()) && v.tab_changed[i];
            d.text(SF_SUBTAB, n, x, ty, tw, th, on ? SU_WHITE : hov ? su_a(SU_WHITE, 0.85f) : SU_DIM, 1);
            if (on)
                d.rect(x + 8 * s, ty + th - 3 * s, tw - 16 * s, 3 * s, SU_WHITE);
            if (ch)
                d.diamond(x + tw - 4 * s, ty + 8 * s, 3 * s, SU_GOLD);
            g_suh.boxes.push_back({x, ty, x + tw, ty + th, 1, i});
            x += tw + 4 * s;
        };
        // ui3: the group's first page is a page of its own (Hair and beard, Clothes...), not "all" of the group: its short name
        item(g_now_tab, v.ui3 && g_now_tab >= 0 && g_now_tab < static_cast<int>(v.tabs.size()) ? su_tab_name(v.tabs[g_now_tab], true) : std::string("ALL"));
        for (int i = g_now_tab + 1; i < static_cast<int>(v.tabs.size()) && su_is_sub(v.tabs[i]); ++i)
            item(i, su_tab_name(v.tabs[i], true));
        d.rect(X0, ty + th, PW - X0 - 40 * s, 1, SU_LINE);
    }
    // ui1: "wearing now" - what is on, of this page's kinds, as chips; the x of a chip takes that piece off
    if (L.chips) {
        const float cy0 = static_cast<float>(L.chip_y) + 8 * s, chh = 30 * s, xr = PW - 40 * s;
        d.text(SF_HEAD, "WEARING", X0 + 4 * s, cy0, 90 * s, chh, su_a(SU_WHITE, 0.5f));
        float x = X0 + 94 * s;
        const int nw = static_cast<int>(v.worn.size());
        for (int i = 0; i < nw; ++i) {
            const std::string& t = v.worn[i];
            const float tw = std::min(su_width(SF_VALUE, t), 260 * s), cw = tw + 52 * s;
            const bool last_fit = x + cw <= xr;
            if (!last_fit) {  // the rest: "+2"
                d.text(SF_VALUE, "+" + std::to_string(nw - i), x, cy0, 60 * s, chh, SU_DIM);
                break;
            }
            const bool hov = w.hover_chip == i;
            d.round(x, cy0, cw, chh, chh / 2, su_a(SU_WHITE, 0.09f));
            d.text(SF_VALUE, t, x + 14 * s, cy0, tw + 2 * s, chh, su_a(SU_WHITE, 0.92f));
            const float xx = x + cw - 32 * s;
            d.dot(xx + 13 * s, cy0 + chh / 2, 11 * s, hov ? su_a(SU_PINK, 0.95f) : su_a(SU_WHITE, 0.12f));
            d.wtext(SF_ICON, L"\xE711", xx + 2 * s, cy0, 22 * s, chh, hov ? SU_WHITE : su_a(SU_WHITE, 0.75f));
            g_suh.boxes.push_back({xx - 2 * s, cy0 - 4 * s, xx + 30 * s, cy0 + chh + 4 * s, 8, i});
            x += cw + 8 * s;
        }
    }

    // the list
    const int n = static_cast<int>(v.rows.size());
    const int total = cc_row_y(n), room = L.bot - L.top;
    const bool to_top = v.tab != w.last_tab || v.top != w.last_top, new_page = v.tab != w.last_tab;
    if (v.fitsList<0 && w.lastFits==-v.fitsList) w.fitsScroll=w.scroll;
    const bool restoreFits=v.fitsList>0 && w.lastFits==-v.fitsList;
    w.lastFits=v.fitsList;
    if (to_top)
        w.scroll = 0;
    w.last_top = v.top;
    const int vsel = v.sel >= 0 && v.sel < n ? su_card_head(v, v.sel) : v.sel;  // ui1 snap 2: a style's card stands for it
    if ((to_top || v.sel != w.last_sel) && v.sel >= 0 && v.sel < n && w.drag < 0) {
        const int y0 = su_row_top(v, vsel), h0 = su_row_hh(v, vsel);
        if (to_top && y0 + h0 > room)  // a page opened on a row far down (what is worn): it stands a third of the way down
            w.scroll = y0 - (su_is_card(v.rows[vsel]) ? std::min(room / 3, std::max(0, room - h0)) : room / 3);
        else {
            if (y0 < w.scroll)
                w.scroll = y0 - cc_px(10);
            if (y0 + h0 > w.scroll + room)
                w.scroll = y0 + h0 - room + cc_px(10);
        }
    }
    if(restoreFits)w.scroll=w.fitsScroll;
    w.last_sel = v.sel;
    w.last_tab = v.tab;
    w.scroll = std::clamp(w.scroll, 0, std::max(0, total - room));
    {  // motion: about 45 ms to close most of the gap; a new page, a held scroll bar: at once
        const double tn = su_motion_ms();
        const float dt = g_sua.t ? std::min(0.05f, static_cast<float>(tn - g_sua.t) / 1000.f) : 1.f;
        g_sua.t = tn;
        const float k = 1.f - std::exp(-dt / 0.045f);
        g_sua.busy = false;
        auto glide = [&](float& cur, float to, bool snap) {
            if (snap || g_su_still || std::fabs(to - cur) < 0.5f)
                cur = to;
            else
                cur += (to - cur) * k, g_sua.busy = true;
        };
        glide(g_sua.scroll, static_cast<float>(w.scroll), to_top || w.sdrag >= 0);
        const bool barred = v.sel >= 0 && v.sel < n && v.rows[v.sel].kind != 2 && v.rows[v.sel].kind != 3 && v.rows[v.sel].kind != 4 && !su_is_card(v.rows[v.sel]) &&
                            !su_is_tile(v.rows[v.sel]);  // (ui3: a place of the strip draws its own)
        if (!barred)
            g_sua.bar_y = -1;
        else {
            const bool snap = to_top || g_sua.bar_y < 0;
            glide(g_sua.bar_y, static_cast<float>(cc_row_y(vsel)), snap);
            glide(g_sua.bar_h, static_cast<float>(cc_row_h(v.rows[vsel])) - 1 * s, snap);
        }
    }
    // a new page: its list fades in and rises the last few pixels, as a shop's next rack does
    float ease = 1.f;
    {
        const double tn = su_motion_ms();
        if (new_page)
            g_sua.page_t = tn;
        if (!g_su_still && g_sua.page_t && tn - g_sua.page_t < 160) {
            const float f = static_cast<float>(tn - g_sua.page_t) / 160.f;
            ease = 1.f - (1.f - f) * (1.f - f) * (1.f - f);
            g_sua.busy = true;
        }
    }
    g_sua.rise = (1.f - ease) * 14.f * s;
    const float dsc = g_sua.scroll - g_sua.rise;
    const float LX0 = static_cast<float>(L.list_x0), LX1 = static_cast<float>(L.list_x1), LW = LX1 - LX0;
    rt->PushAxisAlignedClip(D2D1::RectF(0, static_cast<float>(L.top), PW, static_cast<float>(L.bot)), D2D1_ANTIALIAS_MODE_ALIASED);
    ID2D1Layer* fade_layer = nullptr;
    if (ease < 1.f && SUCCEEDED(rt->CreateLayer(&fade_layer)))
        rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), 0.15f + 0.85f * ease), fade_layer);
    if (g_sua.bar_y >= 0) {
        const auto* selected=v.sel>=0&&v.sel<int(v.rows.size())?&v.rows[v.sel]:nullptr;
        const float top=L.top+g_sua.bar_y-dsc;
        if(selected && selected->kind==8 && selected->pic==81)
            d.round(LX0,top+3*s,LW,g_sua.bar_h-6*s,10*s,su_a(SU_WHITE,.97f));
        else if(selected && selected->kind==0 && selected->pic==82)
            d.round(LX0,top,LW,g_sua.bar_h,9*s,SU_WHITE);
        else d.rect(LX0,top,LW,g_sua.bar_h,su_a(SU_WHITE,.97f));
    }
    int x0i = 0, x1i = 0;
    cc_track(L, x0i, x1i);
    const float tx0 = static_cast<float>(x0i), tx1 = static_cast<float>(x1i);
    const bool caret = (GetTickCount64() / 530) % 2 == 0;
    int pickable = 0, pick_at = 0;
    // A page with a list of its own (a heading, then only list lines, help and buttons): the counter is the place in that list, as a
    // shop counts its items ("3 / 79" under "79 PIECES"), and it is not shown on the rows above the list (own, None, the
    // options). Other pages count every row that can be chosen. (12-10: the first piece said "3 / 82", own/None "1 / 2".)
    bool listed = false;
    for (int a = 0; a < n;) {
        int b = a;
        while (b + 1 < n && v.rows[b + 1].kind != 2)
            ++b;
        int lines = 0;
        bool pure = true;
        for (int i = a; i <= b; ++i) {
            const int k = v.rows[i].kind;
            if (k == 6 && v.rows[i].pic == 51)  // ui1 snap 2b: a card's style is not one more piece of the list
                continue;
            if (k == 6)
                ++lines;
            else if (k != 2 && k != 4 && k != 0)  // (a button may close the list: "Give everything on this page back")
                pure = false;
        }
        if (pure && lines > 1) {
            listed = true;
            if (v.sel >= a && v.sel <= b && v.rows[v.sel].kind == 6) {
                pickable = lines, pick_at = 0;
                for (int i = a; i <= v.sel; ++i)
                    pick_at += v.rows[i].kind == 6 && v.rows[i].pic != 51;
            }
        }
        a = b + 1;
    }
    if (!listed)
        for (int i = 0; i < n; ++i) {
            const int k = v.rows[i].kind;
            if (k == 0 || k == 1 || k == 5 || k == 6 || k == 7 || k == 8 || k == 9) {
                ++pickable;
                if (i <= v.sel)
                    pick_at = pickable;
            }
        }
    const float opt_vw = su_opt_vw_page(v);  // the option rows' shared value box
    std::string cut;  // the chosen row's name when it did not fit: the foot shows it whole
    auto fits = [&](bool sel, const std::string& t, float room) {
        if (sel && su_width(SF_ROW_B, t) > room)
            cut = t;
    };
    const SuGrid G = su_grid();
    const auto& layout=su_layout();
    const auto window=layout.visible(static_cast<int>(std::floor(dsc))-1,
                                     static_cast<int>(std::ceil(dsc))+room+1);
    int vis_lo = -1, vis_hi = -1;  // ui2 B2: the cards drawn (thumbs.inc takes their pictures first)
    for (int i=window.first; i<window.end; ++i) {
        const CcRow& r = v.rows[i];
        if (r.kind == 6 && r.pic == 51)  // ui1 snap 2: one more style of a card: a swatch on it
            continue;
        if (r.kind == 6 && (r.pic == 50 || r.pic == 52)) {  // ui1 snap 2b: a piece card, in its place in the grid
            const float yy = static_cast<float>(L.top + su_row_top(v, i)) - dsc;
            auto line = G;
            line.h = float(su_row_hh(v, i)) - line.gap;
            if (yy + line.h < L.top || yy > L.bot)
                continue;
            if (vis_lo < 0)
                vis_lo = i;
            vis_hi = std::max(vis_hi, su_card_end(v, i));
            const float xx = LX0 + static_cast<float>(std::max(0, r.gx)) * (G.cw + G.gap);
            su_draw_card(d, rt, v, w, i, xx, yy, line, s, static_cast<float>(L.top), static_cast<float>(L.bot));
            continue;
        }
        if (su_is_tile(r)) {  // ui3: a place of the strip of saved characters, in its column of the line
            const float yy = static_cast<float>(L.top + layout.top(i)) - dsc, lh = static_cast<float>(layout.extent(i));
            if (yy + lh < L.top || yy > L.bot)
                continue;
            su_draw_tile(d, v, w, i, LX0, LW, yy, lh, s, static_cast<float>(L.top), static_cast<float>(L.bot));
            continue;
        }
        const float y = static_cast<float>(L.top + layout.top(i)) - dsc, rh = static_cast<float>(layout.extent(i));
        if (y + rh < L.top || y > L.bot)
            continue;
        const float cy = static_cast<float>(cc_row_y(i)) + rh / 2;  // drawn as chosen while the sliding bar covers its middle
        const bool sel = g_sua.bar_y >= 0 && cy >= g_sua.bar_y && cy <= g_sua.bar_y + g_sua.bar_h;
        const bool hov = (i == w.hover_row || i == w.drag) && !sel;
        const SuCol fg = sel ? SU_INK : SU_WHITE, fgd = sel ? su_a(SU_INK, 0.62f) : SU_DIM;
        const SuCol mark = sel ? SU_GOLD_INK : SU_GOLD;
        auto bar = [&]() {
            if (hov)
                d.rect(LX0, y, LW, rh - 1 * s, su_a(SU_WHITE, 0.10f));
            if (!sel)
                d.rect(LX0, y + rh - 1 * s, LW, 1 * s, SU_LINE);
        };
#ifdef MODMEE_LOCAL_GARMENTS
        if(r.kind==0 && r.pic==99){
            if(!sel)d.round(LX0,y+2*s,LW,rh-4*s,7*s,su_a(SU_TEAL,hov?.25f:.13f));
            d.text(SF_ROW_B,"+   "+r.text,LX0+12*s,y,LW*.54f,rh,sel?SU_INK:SU_TEAL);
            d.text(SF_VALUE,r.value,LX0+LW*.54f,y,LW*.43f,rh,fg,2);
        }else if(r.kind==4 && r.pic==98){
            if(auto p=r.outfitPhoto){
                ID2D1Bitmap* bm=nullptr;
                auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
                if(SUCCEEDED(rt->CreateBitmap(D2D1::SizeU(p->w,p->h),p->pixels.data(),p->w*4,&props,&bm))){
                    float k=std::min(LW/p->w,(rh-10*s)/p->h),x=LX0+(LW-p->w*k)*.5f,t=y+5*s;
                    rt->DrawBitmap(bm,D2D1::RectF(x,t,x+p->w*k,t+p->h*k),r.modelGone?.32f:1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                    su_rel(bm);
                }
            }
            if(r.modelGone){  // 12-19: an open removed character (its slot frees after a restart)
                const float by=y+rh*.5f-19*s;
                d.rect(LX0,by,LW,38*s,su_a(SU_INK,.82f));
                d.text(SF_TAB,"REMOVED  \xC2\xB7  FREES AFTER RESTART",LX0,by,LW,38*s,SU_GOLD,1);
            }
        }else if(r.kind==0 && r.pic==96){
            bar();
            float pw=158*s,ph=rh-10*s,tx=LX0+pw+15*s;
            d.round(LX0,y+5*s,pw,ph,6*s,su_a(SU_INK,.45f));
            bool shown=false;
            if(auto p=r.outfitPhoto){
                ID2D1Bitmap* bm=nullptr;
                auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
                if(SUCCEEDED(rt->CreateBitmap(D2D1::SizeU(p->w,p->h),p->pixels.data(),p->w*4,&props,&bm))){
                    float k=std::min(pw/p->w,ph/p->h),x=LX0+(pw-p->w*k)/2,t=y+(rh-p->h*k)/2;
                    rt->DrawBitmap(bm,D2D1::RectF(x,t,x+p->w*k,t+p->h*k),1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                    su_rel(bm);shown=true;
                }
            }
            if(!shown)d.text(SF_TAB,r.sub.empty()?std::string("GTAFITS"):r.sub,LX0,y,pw,rh,SU_WHITE,1);
            float tw=LX1-tx-14*s;
            d.text(SF_ROW_B,r.text,tx,y+25*s,tw,42*s,fg);
            d.text(SF_VALUE,r.value,tx,y+67*s,tw,35*s,sel?SU_INK:SU_TEAL);
            fits(i==v.sel,r.text,tw);
            if(r.favorite_key){
                const float size=31*s,sx=LX0+pw-size-4*s,sy=y+9*s;
                const float top=std::max(sy,static_cast<float>(L.top)),bottom=std::min(sy+size,static_cast<float>(L.bot));
                d.round(sx,sy,size,size,size/2,su_a(SU_INK,.90f));
                d.wtext(SF_ICON,r.favorite?L"\xE735":L"\xE734",sx,sy,size,size,r.favorite?SU_GOLD:SU_WHITE,1);
                if(bottom>top)g_suh.boxes.push_back({sx,top,sx+size,bottom,19,i});
            }
        }else if(r.kind==0 && r.pic==97){
            bar();
            d.text(SF_ROW_B,r.text,LX0+12*s,y+1*s,LW-24*s,35*s,fg);
            d.text(SF_VALUE,r.value,LX0+12*s,y+32*s,LW-24*s,31*s,sel?SU_INK:r.on?SU_TEAL:SU_GOLD);
            fits(i==v.sel,r.text,LW-24*s);
        }else
#endif
        if(r.kind==8 && r.pic==81){
            const float mid=y+rh/2,rad=23*s,x=LX0+40*s;
            const bool warn=r.value=="Retry"||r.value=="Check files"||r.value=="Unavailable";
            const SuCol accent=warn?SU_GOLD:SU_TEAL;
            if(!sel)d.round(LX0,y+3*s,LW,rh-6*s,10*s,su_a(r.on?accent:SU_WHITE,hov?.14f:r.on?.10f:.05f));
            if(r.on&&!sel)d.frame(LX0,y+3*s,LW,rh-6*s,10*s,su_a(accent,.7f),1.5f*s);
            d.dot(x,mid,rad,su_name_col(r.text));
            d.text(SF_TAB,su_upper(r.text.substr(0,1)),x-rad,mid-rad,rad*2,rad*2,SU_INK,1);
            const auto badge=su_upper(r.value);
            const float bw=su_width(SF_SUBTAB,badge)+26*s,bx=LX1-16*s-bw,tx=x+rad+16*s;
            d.round(bx,mid-14*s,bw,28*s,14*s,sel?SU_INK:su_a(accent,.12f));
            d.text(SF_SUBTAB,badge,bx,mid-14*s,bw,28*s,accent,1);
            d.text(SF_ROW_B,su_keep_tail(SF_ROW_B,r.text,bx-tx-10*s),tx,y,bx-tx-10*s,rh,fg);
            fits(i==v.sel,r.text,bx-tx-10*s);
        }else if(r.kind==0 && (r.pic==82||r.pic==80||r.pic==83)){
            const bool play=r.pic==82,heading=r.pic==80;
            if(play)d.round(LX0,y+2*s,LW,rh-4*s,8*s,hov?SU_WHITE:SU_TEAL);
            else bar();
            const SuCol ink=play?SU_INK:fg;
            const float vw=su_width(SF_VALUE,r.value)+8*s,tw=LW-vw-73*s;
            d.wtext(SF_ICON,play?L"\xE768":heading?(r.on?L"\xE70E":L"\xE70D"):L"\xE76B",LX0+12*s,y,28*s,rh,ink,1);
            d.text(SF_ROW_B,su_keep_tail(SF_ROW_B,r.text,tw),LX0+48*s,y,tw,rh,ink);
            d.text(SF_VALUE,r.value,LX1-16*s-vw,y,vw,rh,play?su_a(SU_INK,.78f):fgd,2);
            fits(i==v.sel,r.text,tw);
        }else if (r.kind == 1) {  // a slider: its name, its value, a thin bar
            bar();
            float nx = LX0 + 18 * s;
            if (r.changed) {
                d.diamond(nx + 4 * s, y + 22 * s, 4 * s, mark);
                nx += 14 * s;
            }
            const float vw = 150 * s;
            std::string val = r.value;
            if (sel)  // the chosen slider shows it moves sideways
                val = "\xE2\x80\xB9  " + val + "  \xE2\x80\xBA";
            float nw = LX1 - nx - vw - 20 * s;
            if (sel && v.ui3) {  // ui3: the chosen slider's keys as caps left of its number - F3 types one, Del (pad: A held) back to start
                std::vector<const char*> caps;
                if (su_pad(v))
                    caps.push_back("A HOLD");
                else {
                    if (v.keys.rfind("F3", 0) == 0)
                        caps.push_back("F3");
                    caps.push_back("DEL");
                }
                float cx = LX1 - 18 * s - std::min(su_width(SF_VALUE, val), vw) - 10 * s;
                for (auto it = caps.rbegin(); it != caps.rend(); ++it) {
                    const float cw = su_width(SF_SUBTAB, *it) + 14 * s;
                    cx -= cw;
                    d.round(cx, y + 10 * s, cw, 24 * s, 5 * s, su_a(fg, .08f));
                    d.frame(cx, y + 10 * s, cw, 24 * s, 5 * s, su_a(fg, .45f), 1 * s);
                    d.text(SF_SUBTAB, *it, cx, y + 10 * s, cw, 24 * s, fg, 1);
                    cx -= 6 * s;
                }
                nw = std::max(40 * s, std::min(nw, cx - nx - 6 * s));
            }
            d.text(sel ? SF_ROW_B : SF_ROW, su_keep_tail(sel ? SF_ROW_B : SF_ROW, r.text, nw), nx, y + 6 * s, nw, 32 * s, fg);
            fits(i == v.sel, r.text, nw);
            d.text(SF_VALUE, val, LX1 - vw - 18 * s, y + 6 * s, vw, 32 * s, r.changed ? mark : fgd, 2);
            const float by = y + 48 * s, tw = tx1 - tx0, kx = tx0 + tw * std::clamp(r.frac, 0.f, 1.f);
            if (r.pic >= 61 && r.pic <= 63) {
                const int shift = (63-r.pic)*8;
                auto pigment = [](uint32_t x) {
                    return SuCol{float(x >> 16 & 255)/255, float(x >> 8 & 255)/255, float(x & 255)/255, 1};
                };
                const uint32_t mask = 255u << shift;
                for (int j = 0; j < 64; ++j) {
                    const uint32_t c = (r.key & ~mask) | (uint32_t(j*255/63) << shift);
                    d.rect(tx0+tw*float(j)/64, by-4*s, tw/64+.5f, 8*s, pigment(c));
                }
                d.dot(kx, by, 10*s, sel ? SU_INK : SU_WHITE);
                d.dot(kx, by, 7*s, pigment(r.key));
            } else if (r.pic >= 10 && r.pic <= 15) {  // ui1: any colour - the track shows the colours it goes through, the knob the colour now
                float h, sv, vv;
                const int base = r.pic >= 13 ? 3 : 0, k = r.pic - 10 - base;
                su_hc_now(v, base, h, sv, vv);
                std::vector<D2D1_GRADIENT_STOP> gs;
                for (int q = 0; q <= 12; ++q) {
                    const float f = q / 12.f;
                    const SuCol c = k == 0 ? su_hsv(f * 360.f, std::max(sv, 0.55f), std::max(vv, 0.55f)) : k == 1 ? su_hsv(h, f, std::max(vv, 0.3f)) : su_hsv(h, sv, f);
                    gs.push_back({f, D2D1::ColorF(c.r, c.g, c.b, 1.f)});
                }
                ID2D1GradientStopCollection* st = nullptr;
                ID2D1LinearGradientBrush* gb = nullptr;
                if (SUCCEEDED(rt->CreateGradientStopCollection(gs.data(), static_cast<UINT32>(gs.size()), &st)) &&
                    SUCCEEDED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(tx0, 0), D2D1::Point2F(tx1, 0)), st, &gb)))
                    rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(tx0, by - 5 * s, tx1, by + 5 * s), 5 * s, 5 * s), gb);
                su_rel(gb);
                su_rel(st);
                const SuCol now = su_hsv(h, sv, vv);
                const float kr = (sel || i == w.drag) ? 11 * s : 9 * s;
                d.dot(kx, by, kr, sel ? SU_INK : SU_WHITE);
                d.dot(kx, by, kr - 3 * s, now);
                if (r.rest && !sel)
                    d.rect(LX0, y, LW, rh, su_a(SU_INK, 0.55f));
            } else {
            d.round(tx0, by - 2 * s, tw, 4 * s, 2 * s, sel ? su_a(SU_INK, 0.16f) : su_a(SU_WHITE, 0.16f));
            const float bx0 = r.base >= 0 && r.base <= 1 ? tx0 + tw * r.base : tx0;
            if (std::fabs(kx - bx0) > 1)
                d.round(std::min(kx, bx0), by - 2 * s, std::fabs(kx - bx0), 4 * s, 2 * s, r.changed ? mark : fg);
            if (r.base >= 0 && r.base <= 1)
                d.rect(bx0 - 1 * s, by - 6 * s, 2 * s, 12 * s, sel ? su_a(SU_INK, 0.5f) : su_a(SU_WHITE, 0.55f));
            const float kr = (sel || i == w.drag) ? 8 * s : 6 * s;
            d.dot(kx, by, kr, sel ? SU_INK : SU_WHITE);
            if (r.rest && !sel)  // it does nothing on the body shown: dimmed under a veil of the panel's own dark
                d.rect(LX0, y, LW, rh, su_a(SU_INK, 0.55f));
            }
        } else if (r.kind == 2) {  // a heading
            auto heading = su_upper(r.text);
            // Keep exact translations first. Piece counts change with the active filters.
            if (g_ui_language.labels.find(heading) == g_ui_language.labels.end()) {
                const auto n = heading.find_first_not_of("0123456789");
                if (n > 0 && n != std::string::npos &&
                    (heading.compare(n, 7, " PIECE ") == 0 || heading.compare(n, 8, " PIECES ") == 0)) {
                    const auto it = g_ui_language.labels.find("{count}" + heading.substr(n));
                    if (it != g_ui_language.labels.end()) {
                        auto translated = it->second;
                        const auto pos = translated.find("{count}");
                        if (pos != std::string::npos) {
                            translated.replace(pos, 7, heading, 0, n);
                            heading = std::move(translated);
                        }
                    }
                }
            }
            d.text(SF_HEAD, heading, LX0 + 4 * s, y + 12 * s, LW - 8 * s, rh - 14 * s, su_a(SU_WHITE, 0.5f));
            d.rect(LX0 + 4 * s, y + rh - 4 * s, 28 * s, 2 * s, SU_PINK);
        } else if (r.kind == 4 && r.pic == 30) {  // ui1 snap 2: the any-colour wheel
            su_draw_wheel(d, rt, v, r, i, LX0, y, LW, rh, s, static_cast<float>(L.top), static_cast<float>(L.bot));
        } else if (r.kind == 4 && r.pic == 90) {  // Garment Studio: the preview picture
            su_draw_studio(d, r, LX0, y, LW, rh, s);
        } else if (r.kind == 4 && r.pic == 40) {  // ui1 snap 2: an empty list
            su_draw_empty(d, r, LX0, y, LW, rh, s);
        } else if (r.kind == 4) {  // a line of help, over as many lines as it needs
            if (g_su.fmt[SF_HELPW]) {
                const std::wstring ws = cc_w(su_help_text(r.text), false);
                g_su.fmt[SF_HELPW]->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                rt->DrawText(ws.c_str(), static_cast<UINT32>(ws.size()), g_su.fmt[SF_HELPW], D2D1::RectF(LX0 + 4 * s, y + 6 * s, LX0 + 4 * s + (L.list_x1 - L.list_x0 - cc_px(8)), y + rh),
                             d.b(su_a(SU_WHITE, 0.52f)));
            }
        } else if (r.kind == 3) {  // the search box: always ready for typing
            const float bx = LX0, bw = LW, bh = rh - 12 * s, byy = y + 6 * s;
            d.rect(bx, byy, bw, bh, su_a(SU_WHITE, 0.09f));
            d.rect(bx, byy + bh - 2 * s, bw, 2 * s, su_a(SU_WHITE, 0.85f));
            d.wtext(SF_ICON, L"\xE721", bx + 8 * s, byy, 30 * s, bh, su_a(SU_WHITE, 0.8f));
            const float txx = bx + 46 * s;
            if (r.text.empty()) {
                if (caret)
                    d.rect(txx, byy + 12 * s, 2 * s, bh - 24 * s, SU_WHITE);
                d.text(SF_ROW, r.value, txx + 8 * s, byy, bw - 60 * s, bh, su_a(SU_WHITE, 0.42f));
            } else {
                const float tw = su_width(SF_ROW_B, r.text);
                d.text(SF_ROW_B, r.text, txx, byy, bw - 150 * s, bh, SU_WHITE);
                if (caret)
                    d.rect(txx + std::min(tw, bw - 150 * s) + 2 * s, byy + 12 * s, 2 * s, bh - 24 * s, SU_WHITE);
                d.text(SF_PROMPT, "CLEAR", bx + bw - 90 * s, byy, 80 * s, bh, su_a(SU_WHITE, 0.8f), 2);
            }
        } else if (r.kind == 5) {  // a row of choices: pills, the lit one solid
            bar();
            const auto chips = cc_chips(r.text);
            const int nc = static_cast<int>(chips.size());
            const float lab = r.pic == 23 ? SU_HC_RECENT_LAB * s : 0.f;  // ui3: the recent row's caption (the click map in creator.inc skips it too)
            const float gap = 5 * s, cw = (LW - 24 * s - lab - gap * (nc - 1)) / std::max(1, nc), ch = rh - (r.pic==22 ? 40 : 18)*s;
            if (lab > 0)
                d.text(SF_SUBTAB, "RECENT", LX0 + 14 * s, y + 8 * s, lab - 10 * s, ch, sel ? su_a(SU_INK, 0.7f) : su_a(SU_WHITE, 0.55f));
            for (int c = 0; c < nc; ++c) {
                const bool lit = c < static_cast<int>(r.value.size()) && r.value[c] == '1';
                const float bx = LX0 + 12 * s + lab + c * (cw + gap);
                SuCol bg = lit ? (sel ? SU_INK : SU_WHITE) : (sel ? su_a(SU_INK, 0.08f) : su_a(SU_WHITE, 0.08f));
                SuCol tc = lit ? (sel ? SU_WHITE : SU_INK) : (sel ? su_a(SU_INK, 0.8f) : su_a(SU_WHITE, 0.85f));
                if (r.pic == 23) {  // ui3: the colours used last - a swatch each (r.var: "h,s,v;h,s,v..." newest first)
                    int hh = -1, ss = 0, vv = 0;
                    size_t at = 0;
                    for (int q = 0; q < c && at != std::string::npos; ++q)
                        at = r.var.find(';', at), at = at == std::string::npos ? at : at + 1;
                    if (at == std::string::npos || sscanf(r.var.c_str() + at, "%d,%d,%d", &hh, &ss, &vv) != 3)
                        continue;
                    const float cx = bx + cw / 2, cy = y + 8 * s + ch / 2, rr = std::min({cw, ch, 44 * s}) / 2 - 4 * s;
                    if (lit)
                        d.ring(cx, cy, rr + 3 * s, sel ? SU_INK : SU_WHITE, 2.5f * s);
                    d.dot(cx, cy, rr - (lit ? 1.5f * s : 0), su_hsv(static_cast<float>(hh), ss / 100.f, vv / 100.f));
                    d.ring(cx, cy, rr - (lit ? 1.5f * s : 0), su_a(SU_WHITE, 0.25f), 1 * s);
                    continue;
                }
                if (r.pic == 20 && c < SU_HC_NPRESET) {  // ui1: any colour's presets - a swatch each (its name in the foot line)
                    const SuHcPreset& pr = SU_HC_PRESETS[c];
                    const float cx = bx + cw / 2, cy = y + 8 * s + ch / 2, rr = std::min(cw, ch) / 2 - 4 * s;
                    if (lit)
                        d.ring(cx, cy, rr + 3 * s, sel ? SU_INK : SU_WHITE, 2.5f * s);
                    d.dot(cx, cy, rr - (lit ? 1.5f * s : 0), su_hsv(static_cast<float>(pr.h), pr.s / 100.f, pr.v / 100.f));
                    d.ring(cx, cy, rr - (lit ? 1.5f * s : 0), su_a(SU_WHITE, 0.25f), 1 * s);
                    continue;
                }
                d.round(bx, y + 8 * s, cw, ch, 3 * s, bg);
                d.text(SF_SUBTAB, su_upper(chips[c]), bx + 2 * s, y + 8 * s, cw - 4 * s, ch, tc, 1);
                if (r.pic==22 && c==0 && r.var.size()==64*sizeof(uint32_t)) {
                    const float step=(LW-24*s)/16;
                    for (int strand=0;strand<4;++strand) for (int j=0;j<16;++j) {
                        uint32_t p;
                        memcpy(&p,r.var.data()+(strand*16+j)*sizeof p,sizeof p);
                        float rgb[3];
                        hc_unpack(p,rgb);
                        d.rect(LX0+12*s+j*step,y+rh-(26-5*strand)*s,step+0.5f,5*s,SuCol{rgb[0],rgb[1],rgb[2],1.f});
                    }
                }
                if (r.pic == 21 && c >= 1 && c <= 4 && r.var.size() == 64 * sizeof(uint32_t)) {
                    const float step = (cw - 8 * s) / 16;
                    for (int j = 0; j < 16; ++j) {
                        uint32_t p;
                        memcpy(&p, r.var.data() + ((c - 1) * 16 + j) * sizeof p, sizeof p);
                        float rgb[3];
                        hc_unpack(p, rgb);
                        d.rect(bx + 4*s + j*step, y + 8*s + ch - 5*s, step + 0.5f, 4*s, SuCol{rgb[0], rgb[1], rgb[2], 1.f});
                    }
                }
            }
        } else if(r.kind==7 && r.pic==60) {
            bar();
            const float mx=(LX0+LX1)*.5f, my=y+rh*.5f;
            const auto options=cc_chips(r.text.substr(r.text.find('\x1f')+1));
            const int current=static_cast<int>(r.value.find('1'));
            d.dot(mx,my,86*s,su_a(fg,.1f));
            d.dot(mx,my,46*s,SU_INK);
            d.text(SF_TAB,"POSE",mx-45*s,my-18*s,90*s,36*s,SU_GOLD,1);
            const float half=std::min(44.f*s,LW*.098f);
            for(int k=0;k<8 && k<int(options.size());++k) {
                static constexpr int direction[8]={0,1,6,3,2,5,4,7};
                const float a=direction[k]*.785398163f;
                const float x=mx+std::sin(a)*LW*.38f-half;
                const float yy=my-std::cos(a)*83*s-18*s;
                const float t=std::max(yy,float(L.top)), b=std::min(yy+36*s,float(L.bot));
                if(b<=t)continue;
                const bool selected=current==k;
                d.round(x,yy,half*2,36*s,15*s,selected?(sel?SU_INK:SU_GOLD):su_a(fg,.12f));
                d.text(SF_TAB,options[k],x,yy,half*2,36*s,selected?(sel?SU_GOLD:SU_INK):fg,1);
                g_suh.boxes.push_back({x,t,x+half*2,b,21,i*16+k});
            }
        } else if (r.kind == 7) {  // an option: its name, and its choice with arrows (as a shop's option rows)
            bar();
            const auto k = r.text.find('\x1f');
            const std::string lab = k == std::string::npos ? r.text : r.text.substr(0, k);
            const auto chips = cc_chips(k == std::string::npos ? std::string() : r.text.substr(k + 1));
            const int cur = static_cast<int>(r.value.find('1'));
            const std::string val = cur >= 0 && cur < static_cast<int>(chips.size()) ? chips[cur] : std::string("-");
            const float vw = opt_vw > 0 ? opt_vw : su_opt_vw(r), vx = LX1 - vw - 8 * s;
            d.text(sel ? SF_ROW_B : SF_ROW, lab, LX0 + 18 * s, y, vx - LX0 - 26 * s, rh - 8 * s, fg);
            fits(i == v.sel, lab, vx - LX0 - 26 * s);
            d.wtext(SF_ICON, L"\xE76B", vx, y, 26 * s, rh - 8 * s, sel ? SU_INK : su_a(SU_WHITE, 0.55f));
            d.text(SF_TAB, su_upper(val), vx + 26 * s, y, vw - 52 * s, rh - 8 * s, sel ? SU_INK : SU_WHITE, 1);
            d.wtext(SF_ICON, L"\xE76C", vx + vw - 26 * s, y, 26 * s, rh - 8 * s, sel ? SU_INK : su_a(SU_WHITE, 0.55f));
            const int nc = static_cast<int>(chips.size());
            if (nc > 1 && nc <= 8) {  // where the choice is among them: small bars under it
                const float bw = 14 * s, gap = 4 * s, tot = nc * bw + (nc - 1) * gap, bx0 = vx + vw / 2 - tot / 2;
                for (int c = 0; c < nc; ++c)
                    d.rect(bx0 + c * (bw + gap), y + rh - 12 * s, bw, 3 * s, c == cur ? (sel ? SU_INK : SU_WHITE) : (sel ? su_a(SU_INK, 0.2f) : su_a(SU_WHITE, 0.22f)));
            }
        } else if (r.kind == 6) {  // a line of a list: what can be put on
            bar();
            float nx = LX0 + 18 * s;
            const std::string shown = r.value == "trying on" ? std::string("TRYING ON") : r.value;
            const float vw = shown.empty() ? 0 : std::min(LW * 0.42f, su_width(SF_VALUE, shown) + 12 * s);
            const float rw = r.on ? 30 * s : 0;
            int ga = 0, gb = 0;
            std::string gbase;
            if (r.copyClothes) {
                const float bx=LX1-164*s;
                const float fx=r.copyFace ? LX1-286*s : bx;  // Copy face: its button left of Copy clothes
                d.text(sel ? SF_ROW_B : SF_ROW, r.text, nx, y, fx - nx - 12*s, rh, fg,0,false);
                fits(i==v.sel, r.text, fx - nx - 12*s);
                if (r.copyFace) {
                    d.round(fx,y+5*s,114*s,rh-10*s,7*s,su_a(fg,0.13f));
                    d.text(SF_SUBTAB,"Copy face",fx,y,114*s,rh,fg,1);
                }
                d.round(bx,y+5*s,150*s,rh-10*s,7*s,su_a(fg,0.13f));
                d.text(SF_SUBTAB,"Copy clothes",bx,y,150*s,rh,fg,1);
            } else if (r.shareable) {
                const bool cf = r.copyFace && !r.naming;  // Copy face: a third button, left of Rename / Share
                const float width = LX1 - nx - (cf ? 332 : 226) * s;
                if (cf) {
                    const float bx = LX1 - 322 * s;
                    d.round(bx,y+5*s,99*s,rh-10*s,7*s,su_a(fg,0.13f));
                    d.text(SF_SUBTAB,"Copy face",bx,y,99*s,rh,fg,1);
                }
                const auto font=sel ? SF_ROW_B : SF_ROW;
                const auto title=r.naming ? su_name_tail(font,r.text,width-4*s) : r.text;
                d.text(font, title, nx, y, width, rh, fg,0,false);
                if (!r.naming) fits(i == v.sel, r.text, width);
                for (int b = 0; b < 2; ++b) {
                    const float bx = LX1 - (216 - 106*b)*s;
                    const auto label = r.naming ? (b ? "Save" : "Cancel") : (b ? "Share" : "Rename");
                    d.round(bx,y+5*s,99*s,rh-10*s,7*s,b ? SU_GOLD : su_a(fg,0.13f));
                    d.text(SF_SUBTAB,label,bx,y,99*s,rh,b ? SU_INK : fg,1);
                }
            } else if (su_style_run(v, i, ga, gb, gbase)) {  // ui1: one piece in several styles - drawn as one group, a dot per style
                const int m = gb - ga + 1, k = i - ga + 1;
                const bool worn_any = [&] {
                    for (int q = ga; q <= gb; ++q)
                        if (v.rows[q].on || v.rows[q].value == "trying on")
                            return true;
                    return false;
                }();
                // the group's spine: a line down its left side (gold when one of its styles is on)
                d.rect(LX0 + 6 * s, y + (k == 1 ? 10 * s : 0), 3 * s, rh - (k == 1 ? 10 * s : 0) - (k == m ? 10 * s : 0), worn_any ? su_a(mark, 0.9f) : (sel ? su_a(SU_INK, 0.3f) : su_a(SU_WHITE, 0.22f)));
                const float dr = 6.5f * s, dg = 19 * s;
                const int shown_dots = std::min(m, 8);
                const float dots_w = m <= 8 ? shown_dots * dg : su_width(SF_VALUE, "00 / 00") + 8 * s;
                const float dx1 = LX1 - vw - rw - 22 * s;  // the dots end here
                const float dx0 = dx1 - dots_w;
                if (k == 1) {
                    d.text(sel ? SF_ROW_B : SF_ROW, gbase, nx, y, dx0 - nx - 90 * s, rh, fg);
                    fits(i == v.sel, gbase, dx0 - nx - 90 * s);
                    d.text(SF_VALUE, std::to_string(m) + " STYLES", dx0 - 92 * s, y, 84 * s, rh, fgd, 2);
                } else {
                    d.text(sel ? SF_ROW_B : SF_ROW, "Style " + std::to_string(k), nx + 22 * s, y, dx0 - nx - 30 * s, rh, sel ? fg : su_a(SU_WHITE, 0.78f));
                }
                if (m <= 8) {
                    for (int q = 0; q < m; ++q) {
                        const float cx = dx0 + q * dg + dg / 2, cyy = y + rh / 2;
                        const bool me = q + 1 == k, on_q = v.rows[ga + q].on;
                        const SuCol dc = sel ? SU_INK : SU_WHITE;
                        if (me)
                            d.dot(cx, cyy, dr, dc);
                        else
                            d.ring(cx, cyy, dr - 1 * s, su_a(dc, on_q ? 0.9f : 0.4f), 1.6f * s);
                        if (on_q && !me)
                            d.dot(cx, cyy, 2.5f * s, mark);
                    }
                } else {
                    char kb[24];
                    snprintf(kb, sizeof kb, "%d / %d", k, m);
                    d.text(SF_VALUE, kb, dx0, y, dots_w, rh, fgd, 2);
                }
            } else {
                d.text(sel ? SF_ROW_B : SF_ROW, r.text, nx, y, LX1 - nx - vw - rw - 26 * s, rh, fg, 0, r.localizeListLabel);
                fits(i == v.sel, r.text, LX1 - nx - vw - rw - 26 * s);
            }
            if (!r.shareable && !r.copyClothes && !r.value.empty())
                d.text(SF_VALUE, shown, LX1 - vw - rw - 16 * s, y, vw, rh, (r.value == "trying on" || r.value.rfind("press again", 0) == 0) ? mark : fgd, 2);
            if (r.on) {  // worn now: a tick in a ring, as the shops mark what you have on
                const float cxx = LX1 - 22 * s, cy = y + rh / 2;
                d.dot(cxx, cy, 11 * s, sel ? SU_INK : SU_WHITE);
                d.wtext(SF_ICON, L"\xE73E", cxx - 11 * s, cy - 11 * s, 22 * s, 22 * s, sel ? SU_WHITE : SU_INK);
            }
        } else if (r.kind == 8) {  // ui1: a card of the Character page - picture, name, what it is, a badge
            const bool loading = r.frac >= 1.f;
            if (!sel)
                d.round(LX0, y + 4 * s, LW, rh - 8 * s, 8 * s, hov ? su_a(SU_WHITE, 0.12f) : su_a(SU_WHITE, 0.045f));
            if (r.on && !sel)  // the one in the editor: a white edge
                d.frame(LX0, y + 4 * s, LW, rh - 8 * s, 8 * s, su_a(SU_WHITE, 0.55f), 2 * s);
            const float ar = 26 * s, acx = LX0 + 18 * s + ar, acy = y + rh / 2;
            su_avatar(d, r.pic, r.text, acx, acy, ar, s, sel, r.key);
            if (loading)
                su_spin(d, acx, acy, ar + 9 * s, su_spin_phase(), s * 1.3f, sel ? SU_GOLD_INK : SU_GOLD);
            const float tx = acx + ar + 20 * s;
            // the badge at the right: EDITING (the one in the editor), LOADING, or an arrow
            std::string badge = loading ? "LOADING" : r.on ? "EDITING" : "";
            const float bw = badge.empty() ? 30 * s : su_width(SF_SUBTAB, badge) + 26 * s;
            const float bx = LX1 - 16 * s - bw;
            if (!badge.empty()) {
                const SuCol bg = loading ? (sel ? SU_INK : su_a(SU_GOLD, 0.18f)) : (sel ? SU_INK : SU_WHITE);
                const SuCol tc = loading ? (sel ? SU_GOLD : SU_GOLD) : (sel ? SU_WHITE : SU_INK);
                d.round(bx, acy - 14 * s, bw, 28 * s, 14 * s, bg);
                d.text(SF_SUBTAB, badge, bx, acy - 14 * s, bw, 28 * s, tc, 1);
            } else
                d.wtext(SF_ICON, L"\xE76C", bx, y, bw, rh, sel ? SU_INK : su_a(SU_WHITE, 0.6f));
            const SuCol nc = r.rest && !sel ? su_a(SU_WHITE, 0.4f) : fg;
            d.text(SF_TAB, su_upper(r.text), tx, y + 12 * s, bx - tx - 12 * s, 32 * s, nc);
            fits(i == v.sel, r.text, bx - tx - 12 * s);
            d.text(SF_VALUE, r.value, tx, y + 42 * s, bx - tx - 12 * s, 28 * s, r.rest && !sel ? su_a(SU_WHITE, 0.32f) : fgd);
        } else if (r.kind == 9) {  // ui1: filter chips - "SHOW  [FITS THIS BODY] [IN THIS LOOK] [BOTH SEXES]   142 hidden"
            bar();
            const auto k = r.text.find('\x1f');
            const std::string lab = k == std::string::npos ? std::string() : r.text.substr(0, k);
            const auto chips = cc_chips(k == std::string::npos ? r.text : r.text.substr(k + 1));
            float cx = LX0 + 18 * s;
            if (!lab.empty()) {
                d.text(SF_HEAD, su_upper(lab), cx, y, 80 * s, rh, sel ? su_a(SU_INK, 0.6f) : su_a(SU_WHITE, 0.5f));
                cx += su_width(SF_HEAD, su_upper(lab)) + 16 * s;
            }
            const std::string& hid = v.hidden;  // what the filter leaves out, in words ("142 for women hidden")
            const float hw = hid.empty() ? 0 : su_width(SF_VALUE, hid) + 10 * s;
            const float chh = rh - 22 * s;
            for (int c = 0; c < static_cast<int>(chips.size()); ++c) {
                const std::string t = su_upper(chips[c]);
                const bool lit = c < static_cast<int>(r.value.size()) && r.value[c] == '1';
                const float cw = su_width(SF_SUBTAB, t) + 30 * s + (lit ? 20 * s : 0);
                if (cx + cw > LX1 - hw - 8 * s)
                    break;
                const SuCol bg = lit ? (sel ? SU_INK : SU_WHITE) : su_a(sel ? SU_INK : SU_WHITE, 0.0f);
                const SuCol tc = lit ? (sel ? SU_WHITE : SU_INK) : (sel ? su_a(SU_INK, 0.85f) : su_a(SU_WHITE, 0.85f));
                d.round(cx, y + 11 * s, cw, chh, chh / 2, bg);
                if (!lit)
                    d.frame(cx, y + 11 * s, cw, chh, chh / 2, sel ? su_a(SU_INK, 0.35f) : su_a(SU_WHITE, 0.3f), 1.5f * s);
                if (lit)
                    d.wtext(SF_ICON, L"\xE73E", cx + 8 * s, y + 11 * s, 16 * s, chh, tc, 1);
                d.text(SF_SUBTAB, t, cx + (lit ? 18 * s : 0), y + 11 * s, cw - (lit ? 18 * s : 0), chh, tc, 1);
                if (y + 11 * s >= L.top && y + 11 * s + chh <= L.bot)  // (a row half under the strip: not clickable there)
                    g_suh.boxes.push_back({cx, y + 11 * s, cx + cw, y + 11 * s + chh, 9, i * 16 + c});
                cx += cw + 8 * s;
            }
            if (!hid.empty())
                d.text(SF_VALUE, hid, LX1 - hw - 6 * s, y, hw, rh, fgd, 2);
        } else {  // a button: a line with an arrow
            bar();
            float nx = LX0 + 18 * s;
            if (r.on) {
                d.diamond(nx + 4 * s, y + rh / 2, 4 * s, mark);
                nx += 14 * s;
            }
            const bool conf = r.value == "press again";  // a reset waiting to be confirmed
            const std::string shown = conf ? std::string("PRESS AGAIN") : r.value;      // else what it is about ("for faster looks")
            const float vw = shown.empty() ? 0 : std::min(su_width(SF_VALUE, shown) + 12 * s, (LX1 - nx) * 0.42f);
            d.text(sel ? SF_ROW_B : SF_ROW, su_keep_tail(sel ? SF_ROW_B : SF_ROW, r.text, LX1 - nx - 50 * s - vw), nx, y, LX1 - nx - 50 * s - vw, rh, fg);
            fits(i == v.sel, r.text, LX1 - nx - 50 * s - vw);
            if (!shown.empty())
                d.text(SF_VALUE, shown, LX1 - 50 * s - vw, y, vw, rh, conf ? mark : fgd, 2);
            d.wtext(SF_ICON, L"\xE76C", LX1 - 40 * s, y, 24 * s, rh, sel ? SU_INK : su_a(SU_WHITE, 0.6f));
        }
    }
    if (g_su_vis.lo.load() != vis_lo || g_su_vis.hi.load() != vis_hi || g_su_vis.n.load() != n) {
        g_su_vis.lo.store(vis_lo), g_su_vis.hi.store(vis_hi), g_su_vis.n.store(n);
        g_su_vis.gen.fetch_add(1);
    }
    if (fade_layer) {
        rt->PopLayer();
        su_rel(fade_layer);
    }
    rt->PopAxisAlignedClip();
    if (int bh = 0, by = 0; cc_sbar(L, bh, by)) {  // the scroll bar: a thin line right of the list
        const bool lit = w.hover_sbar || w.sdrag >= 0;
        const float sx = PW - 22 * s;
        d.rect(sx, static_cast<float>(L.top), (lit ? 6 : 3) * s, static_cast<float>(room), su_a(SU_WHITE, 0.10f));
        d.rect(sx, static_cast<float>(by), (lit ? 6 : 3) * s, static_cast<float>(bh), su_a(SU_WHITE, lit ? 0.95f : 0.7f));
    }
    if (pickable > 1) {  // "4 / 11"
        char b[32];
        snprintf(b, sizeof b, "%d  /  %d", std::max(1, pick_at), pickable);
        d.text(SF_COUNT, b, LX0 + 4 * s, static_cast<float>(L.cnt_y), 200 * s, 30 * s, SU_DIM);
    }
    // the panel's foot: a line, the note (what just happened), a turning ring while something is busy
    d.rect(LX0, static_cast<float>(L.note_y - 8 * s), LW, 1 * s, su_a(SU_WHITE, 0.14f));
    {
        float nx = LX0 + 4 * s;
        if (v.busy) {
            const float cx = nx + 10 * s, cy = L.note_y + 22 * s;
            for (int k = 0; k < 8; ++k) {
                const int age = ((v.busy - 1) - k + 8) % 8;
                const float a = 6.2831853f * k / 8.f;
                d.dot(cx + std::sin(a) * 8 * s, cy - std::cos(a) * 8 * s, (age == 0 ? 2.6f : 2.f) * s, age == 0 ? SU_GOLD : su_a(SU_WHITE, age < 3 ? 0.55f : 0.2f));
            }
            nx += 30 * s;
        }
        const std::string note = v.busy && v.note.empty() ? std::string("Working on the look...") : v.note;
        // what the chosen row does, or its whole name (not when the note already says it: then the note has both lines)
        const std::string desc = !v.desc.empty() ? v.desc : note.find(cut) == std::string::npos ? cut : std::string();
        // the note in the wrapping font, in whole lines only (12-10 review: measured in one font and drawn in another, and a
        // last line showed cut through its letters); returns the height it took
        auto note2 = [&](UINT32 lines) -> float {
            if (note.empty() || !g_su.fmt[SF_NOTEW] || !g_su.dw)
                return 0.f;
            const std::wstring wn = cc_w(note);
            IDWriteTextLayout* tl = nullptr;
            float h = 0;
            if (SUCCEEDED(g_su.dw->CreateTextLayout(wn.c_str(), static_cast<UINT32>(wn.size()), g_su.fmt[SF_NOTEW], LX1 - nx, 400.f, &tl))) {
                DWRITE_TEXT_METRICS m{};
                if (SUCCEEDED(tl->GetMetrics(&m)) && m.lineCount > 0) {
                    {  // the height of the lines shown, line by line (review: one taller line, e.g. a fallback font, is not the average)
                        DWRITE_LINE_METRICS lm[8]{};
                        UINT32 got = 0;
                        if (SUCCEEDED(tl->GetLineMetrics(lm, 8, &got)))  // (more than 8 lines: not filled, the average below)
                            for (UINT32 i = 0; i < std::min({got, lines, 8u}); ++i)
                                h += lm[i].height;
                        if (h <= 0)
                            h = m.height / static_cast<float>(m.lineCount) * static_cast<float>(std::min(m.lineCount, lines));
                    }
                    tl->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    if (m.lineCount > lines) {  // more than fits: the last line shown ends in "..."
                        IDWriteInlineObject* ell = nullptr;
                        if (SUCCEEDED(g_su.dw->CreateEllipsisTrimmingSign(tl, &ell))) {
                            DWRITE_TRIMMING tr{DWRITE_TRIMMING_GRANULARITY_WORD, 0, 0};
                            tl->SetTrimming(&tr, ell);
                            tl->SetMaxHeight(h + 0.5f);
                        }
                        su_rel(ell);
                    }
                    rt->PushAxisAlignedClip(D2D1::RectF(nx, static_cast<float>(L.note_y), LX1, L.note_y + 4 * s + h), D2D1_ANTIALIAS_MODE_ALIASED);
                    rt->DrawTextLayout(D2D1::Point2F(nx, L.note_y + 4 * s), tl, d.b(su_a(SU_WHITE, 0.92f)));
                    rt->PopAxisAlignedClip();
                }
            }
            su_rel(tl);
            return h;
        };
        if (!desc.empty() && g_su.fmt[SF_HELPW]) {  // under the note (in its place when there is none)
            float nh = 0;
            if (!note.empty() && su_width(SF_NOTE, note) <= LX1 - nx)
                d.text(SF_NOTE, note, nx, static_cast<float>(L.note_y) - 4 * s, LX1 - nx, 34 * s, su_a(SU_WHITE, 0.92f));
            else
                nh = note2(2);  // too long for one line: two, the description under them
            const std::wstring ws = cc_w(desc);
            g_su.fmt[SF_HELPW]->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            const float dy = note.empty() ? L.note_y : nh > 0 ? L.note_y + 6 * s + nh : L.note_y + 28 * s;
            rt->PushAxisAlignedClip(D2D1::RectF(LX0, dy, LX1, static_cast<float>(H) - 8 * s), D2D1_ANTIALIAS_MODE_ALIASED);
            rt->DrawText(ws.c_str(), static_cast<UINT32>(ws.size()), g_su.fmt[SF_HELPW], D2D1::RectF(LX0 + 4 * s, dy, LX1, static_cast<float>(H) - 8 * s), d.b(su_a(SU_WHITE, 0.6f)));
            rt->PopAxisAlignedClip();
        } else
            note2(3);  // the note alone: up to three lines (a reset's "Press again to ..." needs them at 1080p)
    }

    // ui1: the loading curtain - while a character comes into the editor its copy is made, dressed and given its look in the
    // open picture: a dark curtain covers it (on at once: nothing half made shows) with who is coming and the real steps,
    // and lifts in 220 ms once the copy is calm. Where it is drawn the mouse stays on the panel (clicks there do nothing).
    {
        const double tn = su_motion_ms();
        const float dt = g_sua.curtain_t ? std::min(0.1f, static_cast<float>(tn - g_sua.curtain_t) / 1000.f) : 1.f;
        g_sua.curtain_t = tn;
        if (v.load > 0) {
            g_sua.curtain = 1.f;
            g_sua.load = v.load, g_sua.load_slot = v.load_slot, g_sua.load_ms = v.load_ms, g_sua.load_who = v.load_who, g_sua.load_how = v.load_how, g_sua.load_key = v.load_key;
        } else if (g_sua.curtain > 0) {
            g_sua.curtain = g_su_still ? 0.f : std::max(0.f, g_sua.curtain - dt / 0.22f);
            // Keep the last confirmed step while fading. A timeout did not make a copy.
        }
        if (g_sua.curtain > 0) {
            g_sua.covered = true;
            if (!g_cfg.panel_dirty || v.load <= 0)
                g_sua.busy = g_sua.over = true;  // it fades (while it stands only its spinner turns: su_spin_phase)
            const float ca = g_sua.curtain * g_sua.curtain * (3 - 2 * g_sua.curtain);
            ID2D1Layer* lay = nullptr;
            const bool layered = ca < 1.f && SUCCEEDED(rt->CreateLayer(&lay));
            if (layered)
                rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), ca), lay);
            {
                ID2D1LinearGradientBrush* gb = nullptr;
                ID2D1GradientStopCollection* st = nullptr;
                const D2D1_GRADIENT_STOP gs[2] = {{0.f, D2D1::ColorF(0.05f, 0.055f, 0.075f, 1.f)}, {1.f, D2D1::ColorF(0.025f, 0.028f, 0.04f, 1.f)}};
                if (SUCCEEDED(rt->CreateGradientStopCollection(gs, 2, &st)) &&
                    SUCCEEDED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(0, static_cast<float>(H))), st, &gb)))
                    rt->FillRectangle(D2D1::RectF(PW, 0, static_cast<float>(W), static_cast<float>(H)), gb);
                su_rel(gb);
                su_rel(st);
            }
            const float mx = (PW + W) / 2.f, cw = 620 * s, chh = 506 * s, cx0 = mx - cw / 2, cy0 = H * 0.47f - chh / 2;
            const int slot_pic = g_sua.load_slot == 1 ? 0 : g_sua.load_slot == 2 ? 1 : 4;
            {  // a soft glow of the character's colour behind the card
                ID2D1RadialGradientBrush* rb = nullptr;
                ID2D1GradientStopCollection* st = nullptr;
                const SuCol gc = su_pic_col(slot_pic, g_sua.load_who);
                const D2D1_GRADIENT_STOP gs[2] = {{0.f, D2D1::ColorF(gc.r, gc.g, gc.b, 0.10f)}, {1.f, D2D1::ColorF(gc.r, gc.g, gc.b, 0.f)}};
                if (SUCCEEDED(rt->CreateGradientStopCollection(gs, 2, &st)) &&
                    SUCCEEDED(rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(mx, cy0 + 120 * s), D2D1::Point2F(0, 0), 520 * s, 520 * s), st, &rb)))
                    rt->FillRectangle(D2D1::RectF(PW, cy0 - 420 * s, static_cast<float>(W), cy0 + 660 * s), rb);
                su_rel(rb);
                su_rel(st);
            }
            d.round(cx0, cy0, cw, chh, 14 * s, su_a(SU_WHITE, 0.045f));
            d.frame(cx0, cy0, cw, chh, 14 * s, su_a(SU_WHITE, 0.09f), 1.5f * s);
            const float ar = 46 * s, acy = cy0 + 30 * s + ar + 12 * s;
            su_avatar(d, slot_pic, g_sua.load_who, mx, acy, ar, s, true, g_sua.load_key);
            if (g_sua.load < 4)
                su_spin(d, mx, acy, ar + 16 * s, su_spin_phase(), s * 1.5f);
            else
                d.ring(mx, acy, ar + 14 * s, su_a(SU_GOLD, 0.9f), 3 * s);
            float yy = acy + ar + 30 * s;
            d.text(SF_EYEBROW, g_sua.load < 4 ? "LOADING INTO THE EDITOR" : "READY", cx0, yy, cw, 20 * s, SU_PINK, 1);
            yy += 22 * s;
            d.text(SF_TITLE, su_upper(g_sua.load_who.empty() ? std::string("Character") : g_sua.load_who), cx0 + 20 * s, yy, cw - 40 * s, 50 * s, SU_WHITE, 1);
            yy += 50 * s;
            if (!g_sua.load_how.empty())
                d.text(SF_SUB, g_sua.load_how, cx0 + 20 * s, yy, cw - 40 * s, 24 * s, SU_DIM, 1);
            yy += 40 * s;
            // the steps, as the copy goes through them (creator.inc: made, dressed, its look on, calm)
            static const char* const done_n[4] = {"Copy made", "Dressed", "Look put on", "Ready"};
            static const char* const now_n[4] = {"Making the copy", "Dressing", "Putting the look on", "Ready"};
            const float sx = cx0 + 150 * s, sh = 34 * s;
            for (int k = 0; k < 4; ++k) {
                const int stp = k + 1;
                const bool done = stp < g_sua.load || g_sua.load == 4, now = stp == g_sua.load && g_sua.load < 4;
                const float cyy = yy + k * sh + sh / 2;
                if (done) {
                    d.dot(sx + 11 * s, cyy, 11 * s, SU_GOLD);
                    d.wtext(SF_ICON, L"\xE73E", sx, cyy - 11 * s, 22 * s, 22 * s, SU_INK);
                } else if (now)
                    su_spin(d, sx + 11 * s, cyy, 9 * s, su_spin_phase(), s);
                else
                    d.ring(sx + 11 * s, cyy, 9 * s, su_a(SU_WHITE, 0.25f), 1.5f * s);
                d.text(now ? SF_ROW_B : SF_ROW, now ? now_n[k] : done_n[k], sx + 36 * s, cyy - sh / 2, cw - 200 * s, sh,
                       done ? su_a(SU_WHITE, 0.85f) : now ? SU_WHITE : su_a(SU_WHITE, 0.32f));
            }
            yy += 4 * sh + 18 * s;
            {  // how far: a thin bar
                const float bw = cw - 120 * s, bx = cx0 + 60 * s;
                const float f = g_sua.load >= 4 ? 1.f : (std::clamp(g_sua.load, 1, 3) - 0.5f) / 4.f;
                d.round(bx, yy, bw, 4 * s, 2 * s, su_a(SU_WHITE, 0.12f));
                d.round(bx, yy, bw * f, 4 * s, 2 * s, SU_GOLD);
            }
            yy += 18 * s;
            const std::string foot = g_sua.load < 4 && g_sua.load_ms > 6000 ? "Taking longer than usual: the game is still loading this body."
                                                                              : "The picture shows once the copy is ready.";
            d.text(SF_HELP, foot, cx0 + 20 * s, yy, cw - 40 * s, 24 * s, su_a(SU_WHITE, 0.45f), 1);
            if (layered)
                rt->PopLayer();
            su_rel(lay);
        }
    }

    // ui2: the bake curtain - while the pieces of a page are put on the editor's copy one by one and photographed, the
    // open picture is covered (the capture takes the game's own window, never this one) with how far it is and what is
    // being photographed. Any key, click or Esc stops it; the outfit goes back as it was in one write.
    // rel31 (owner 12-11 16:30, "it shouldn't block the view of the character in game ... so people still see what
    // they're doing"): the rack's bake does not touch the editor's copy, so he stays in view - only a small pill at the
    // top of the picture says how far it is (any input pauses it; the camera is on him again in the same frame).
    if (v.bake_n > 0 && v.bake_rack) {
        g_sua.covered = true;
        if (!g_cfg.panel_dirty)  // (its spinner asks for the next picture: su_spin_phase)
            g_sua.busy = true;
        const float pw = 460 * s, ph = 46 * s, px = (PW + W) / 2.f - pw / 2, py = 92 * s;
        d.round(px, py, pw, ph, ph / 2, su_a(SU_INK, 0.72f));
        d.frame(px, py, pw, ph, ph / 2, su_a(SU_WHITE, 0.10f), 1.f * s);
        const float ar = 11 * s, acx = px + 26 * s, acy = py + ph / 2 - 3 * s;
        d.wtext(SF_ICON, L"\xE722", acx - ar, acy - ar, 2 * ar, 2 * ar, SU_GOLD, 1);  // a camera
        su_spin(d, acx, acy, ar + 5 * s, su_spin_phase(), s * 0.9f);
        char nb[40];
        snprintf(nb, sizeof nb, "%d / %d", std::clamp(v.bake_i, 0, v.bake_n), v.bake_n);
        d.text(SF_HELP, "Taking card pictures" + (v.bake_kind.empty() ? std::string() : "  \xC2\xB7  " + v.bake_kind) + "   " + nb, px + 50 * s, py + 6 * s, pw - 66 * s, 24 * s,
               su_a(SU_WHITE, 0.85f), 0);
        const float bw = pw - 66 * s, bx = px + 50 * s, f = std::clamp(static_cast<float>(v.bake_i) / std::max(1, v.bake_n), 0.f, 1.f);
        d.round(bx, py + ph - 13 * s, bw, 3 * s, 1.5f * s, su_a(SU_WHITE, 0.12f));
        d.round(bx, py + ph - 13 * s, bw * f, 3 * s, 1.5f * s, SU_GOLD);
    } else if (v.bake_n > 0) {
        g_sua.covered = true;
        if (!g_cfg.panel_dirty)
            g_sua.busy = true;  // (its spinner turns)
        {
            ID2D1LinearGradientBrush* gb = nullptr;
            ID2D1GradientStopCollection* st = nullptr;
            const D2D1_GRADIENT_STOP gs[2] = {{0.f, D2D1::ColorF(0.05f, 0.055f, 0.075f, 0.97f)}, {1.f, D2D1::ColorF(0.025f, 0.028f, 0.04f, 0.97f)}};
            if (SUCCEEDED(rt->CreateGradientStopCollection(gs, 2, &st)) &&
                SUCCEEDED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(0, static_cast<float>(H))), st, &gb)))
                rt->FillRectangle(D2D1::RectF(PW, 0, static_cast<float>(W), static_cast<float>(H)), gb);
            su_rel(gb);
            su_rel(st);
        }
        const float mx = (PW + W) / 2.f, cw = 640 * s, chh = 400 * s, cx0 = mx - cw / 2, cy0 = H * 0.47f - chh / 2;
        {  // a soft gold glow behind the card
            ID2D1RadialGradientBrush* rb = nullptr;
            ID2D1GradientStopCollection* st = nullptr;
            const D2D1_GRADIENT_STOP gs[2] = {{0.f, D2D1::ColorF(SU_GOLD.r, SU_GOLD.g, SU_GOLD.b, 0.08f)}, {1.f, D2D1::ColorF(SU_GOLD.r, SU_GOLD.g, SU_GOLD.b, 0.f)}};
            if (SUCCEEDED(rt->CreateGradientStopCollection(gs, 2, &st)) &&
                SUCCEEDED(rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(mx, cy0 + 110 * s), D2D1::Point2F(0, 0), 480 * s, 480 * s), st, &rb)))
                rt->FillRectangle(D2D1::RectF(PW, cy0 - 380 * s, static_cast<float>(W), cy0 + 620 * s), rb);
            su_rel(rb);
            su_rel(st);
        }
        d.round(cx0, cy0, cw, chh, 14 * s, su_a(SU_WHITE, 0.045f));
        d.frame(cx0, cy0, cw, chh, 14 * s, su_a(SU_WHITE, 0.09f), 1.5f * s);
        const float ar = 40 * s, acy = cy0 + 34 * s + ar;
        d.dot(mx, acy, ar, su_a(SU_GOLD, 0.16f));
        d.wtext(SF_BIGICON, L"\xE722", mx - ar, acy - ar, 2 * ar, 2 * ar, SU_GOLD, 1);  // a camera
        su_spin(d, mx, acy, ar + 14 * s, su_spin_phase(), s * 1.5f);
        float yy = acy + ar + 28 * s;
        d.text(SF_EYEBROW, "TAKING PICTURES" + (v.bake_kind.empty() ? std::string() : "  \xC2\xB7  " + su_upper(v.bake_kind)), cx0, yy, cw, 20 * s, SU_PINK, 1);
        yy += 24 * s;
        char nb[40];
        snprintf(nb, sizeof nb, "%d / %d", std::clamp(v.bake_i, 0, v.bake_n), v.bake_n);
        d.text(SF_TITLE, nb, cx0 + 20 * s, yy, cw - 40 * s, 50 * s, SU_WHITE, 1);
        yy += 52 * s;
        d.text(SF_SUB, v.bake_what.empty() ? std::string("Getting ready") : v.bake_what, cx0 + 20 * s, yy, cw - 40 * s, 26 * s, SU_DIM, 1);
        yy += 42 * s;
        {
            const float bw = cw - 120 * s, bx = cx0 + 60 * s;
            const float f = v.bake_n ? std::clamp(static_cast<float>(v.bake_i) / v.bake_n, 0.f, 1.f) : 0.f;
            d.round(bx, yy, bw, 5 * s, 2.5f * s, su_a(SU_WHITE, 0.12f));
            d.round(bx, yy, bw * f, 5 * s, 2.5f * s, SU_GOLD);
        }
        yy += 22 * s;
        d.text(SF_HELP, "Cards on screen first, then the ones around them. Scrolling is fine.", cx0 + 20 * s, yy, cw - 40 * s, 24 * s, su_a(SU_WHITE, 0.55f), 1);
        yy += 26 * s;
        d.text(SF_HELP, "A click on a piece or Esc pauses. Your outfit stays exactly as it is.", cx0 + 20 * s, yy, cw - 40 * s, 24 * s, su_a(SU_WHITE, 0.45f), 1);
    }

    // ui1: the top bar over the picture - the look's name and whether it changed (left), Undo / Redo / Reset / Wear /
    // Save look and close (right); under it, at the right: who is in the editor and the view tools
    {
        const float by = 26 * s, bh = 50 * s;
        // the right group, right to left: close, SAVE LOOK, WEAR, RESET, REDO, UNDO
        float x = W - 30 * s;
        const float cwb = bh;
        x -= cwb;
        d.round(x, by, cwb, bh, 8 * s, w.hover_close ? su_a(SU_PINK, 0.85f) : su_a(SU_INK, 0.62f));
        d.wtext(SF_ICON, L"\xE711", x, by, cwb, bh, SU_WHITE);
        g_suh.boxes.push_back({x, by, x + cwb, by + bh, 5, 0});
        x -= 12 * s;
        int wear_row = -1;  // the piece being tried on: WEAR keeps it (as Enter / A on it does)
        for (int i = 0; i < static_cast<int>(v.rows.size()); ++i)
            if ((v.rows[i].kind == 6 || su_is_tile(v.rows[i])) && v.rows[i].value == "trying on")  // (ui3: a saved character tried on)
                wear_row = i;
        const bool armed = w.reset_arm && GetTickCount64() - w.reset_arm < 4000;
        if (armed) {  // (drawn again when the 4 s are up)
            g_sua.covered = true;
            if (g_cfg.panel_dirty)
                su_again_at(w.reset_arm + 4000);
            else
                g_sua.busy = true;
        }
        struct Bb {
            int i;
            const wchar_t* icon;
            std::string label, key;
            bool can, hero;
        };
        const std::string saveLabel = v.model_edit ? "SAVE FIT" : v.npc_session ? "APPLY TO ALL" : "SAVE LOOK";
        std::vector<Bb> bbs;
        if (v.ui3) {
            // ui3 (overhaul 12-19): right to left - the one primary action (SAVE LOOK: a new slot, never over a saved one), KEEP
            // only while a piece is tried on (no dead button), MORE (Reset everything, Surprise me, Body dots), COMPARE (hold),
            // REDO, UNDO. Who is in the editor moved to the Character page; the five view chips to one VIEW button.
            const bool padk = su_pad(v);
            bbs.push_back({7, L"\xE74E", saveLabel, "", v.can_save, true});
            if (wear_row >= 0)
                bbs.push_back({6, L"\xE8FB", "KEEP", padk ? "A" : "Enter", true, false});
            bbs.push_back({8, v.more ? L"\xE70E" : L"\xE712", "MORE", "", true, false});
            bbs.push_back({1, L"\xE890", v.cmp ? "BEFORE" : "COMPARE", padk ? "View" : "hold", v.can_cmp, false});
            bbs.push_back({2, L"\xE7A6", "REDO", padk ? "L3" : "Ctrl+Y", v.can_redo, false});
            bbs.push_back({3, L"\xE7A7", "UNDO", padk ? "Y" : "Ctrl+Z", v.can_undo, false});
        } else
            bbs = {{7, L"\xE74E", saveLabel, "", v.can_save, true},
                   {6, L"\xE8FB", "WEAR", "Enter", wear_row >= 0, false},
                   {5, L"\xE72C", armed ? "PRESS AGAIN" : "RESET", "", v.can_reset, false},
                   {2, L"\xE7A6", "REDO", "Ctrl+Y", v.can_redo, false},
                   {3, L"\xE7A7", "UNDO", "Ctrl+Z", v.can_undo, false}};
        float more_x1 = -1;
        float gx1 = x, gx0 = x;
        std::vector<std::pair<float, float>> spans;
        const auto place = [&] {
            gx0 = x;
            spans.clear();
            for (const Bb& b : bbs) {
                const float lw = su_width(SF_SUBTAB, b.label), kw = b.key.empty() ? 0.f : su_width(SF_GLYPH, b.key) + 14 * s;
                const float bw = 44 * s + lw + (kw > 0 ? kw + 10 * s : 0) + (b.label.empty() ? 0 : 8 * s);
                gx0 -= bw;
                spans.push_back({gx0, bw});
                gx0 -= 6 * s;
            }
            gx0 += 6 * s;
        };
        place();
        // A menu made larger than the window's own size (#93) leaves the bar less room beside the page: first the small key
        // names go, then the words of UNDO and REDO, then those of MORE and COMPARE. Their signs stay.
        for (int step = 0; step < 3 && v.ui3 && s > modmee::panel::window_size(static_cast<int>(H)) * 1.001f && gx0 - 12 * s < PW; ++step) {
            for (Bb& b : bbs)
                if (!step)
                    b.key.clear();
                else if (!b.hero && b.i != 6 && (step == 1) == (b.i == 2 || b.i == 3))
                    b.label.clear();
            place();
        }
        d.round(gx0 - 6 * s, by, gx1 - gx0 + 12 * s, bh, 8 * s, su_a(SU_INK, 0.62f));
        for (size_t k = 0; k < bbs.size(); ++k) {
            const Bb& b = bbs[k];
            const float bx = spans[k].first, bw = spans[k].second, bty = by + 7 * s, bth = bh - 14 * s;
            const bool hov = w.hover_btn == b.i && b.can;
            const bool lit = (b.i == 1 && v.cmp && v.ui3) || (b.i == 8 && v.more);  // ui3: COMPARE held, MORE open
            const bool hero = (b.hero && b.can) || lit, warn = b.i == 5 && armed;
            const SuCol bg = hero ? (hov && !lit ? SU_GOLD : SU_WHITE) : warn ? su_a(SU_PINK, 0.85f) : hov ? su_a(SU_WHITE, 0.2f) : su_a(SU_WHITE, 0.0f);
            const SuCol c = hero ? SU_INK : warn ? SU_WHITE : b.can ? su_a(SU_WHITE, 0.92f) : su_a(SU_WHITE, 0.3f);
            if (b.i == 8)
                more_x1 = bx + bw;
            d.round(bx, bty, bw, bth, 5 * s, bg);
            d.wtext(SF_ICON, b.icon, bx + 10 * s, bty, 22 * s, bth, c);
            const float lw = su_width(SF_SUBTAB, b.label);
            d.text(SF_SUBTAB, b.label, bx + 38 * s, bty, lw + 4 * s, bth, c);
            if (!b.key.empty()) {  // its key, small
                const float kx = bx + 38 * s + lw + 10 * s, kw = su_width(SF_GLYPH, b.key) + 14 * s;
                d.round(kx, bty + 7 * s, kw, bth - 14 * s, 4 * s, b.can ? su_a(SU_WHITE, 0.16f) : su_a(SU_WHITE, 0.07f));
                d.text(SF_GLYPH, b.key, kx, bty + 7 * s, kw, bth - 14 * s, b.can ? su_a(SU_WHITE, 0.8f) : su_a(SU_WHITE, 0.3f), 1);
            }
            g_suh.boxes.push_back({bx, by, bx + bw, by + bh, 3, b.i});
        }
        // the left group: the look's name, a mark when it changed
        {
            std::string look = v.base, who_n;
            if (const auto c = look.find(": "); c != std::string::npos)
                who_n = look.substr(0, c), look = look.substr(c + 2);
            bool unsaved = false;
            for (const char* tag : {" - not saved yet", " - saved"})
                if (const auto at = look.find(tag); at != std::string::npos) {
                    unsaved = std::string(tag) == " - not saved yet";
                    look.erase(at);
                }
            if (v.who == 3 && v.npc.empty())
                look = "Choose who to edit";
            if (!look.empty())
                look[0] = static_cast<char>(toupper(static_cast<unsigned char>(look[0])));
            bool changed = unsaved;
            for (size_t i = 0; i < v.tab_changed.size(); ++i)
                changed = changed || v.tab_changed[i];
            const float lx0 = PW + 30 * s, room = gx0 - 6 * s - 24 * s - lx0;
            // ui3: one header status - whose look it is (pink), its name, and one chip: BEFORE (compare held), TRYING ON (a piece
            // is only previewed: Enter / A or KEEP keeps it), NOT SAVED / SAVED (a person's draft), EDITED (changed from the base)
            const std::string eyebrow = v.ui3 && !who_n.empty() ? su_upper(who_n) : "LOOK";
            const float ew = su_width(SF_HEAD, eyebrow) + 18 * s;
            std::string tag = unsaved ? "NOT SAVED" : changed ? "CHANGED" : "";
            SuCol tagc = SU_GOLD;
            if (v.ui3) {
                const bool saved = v.base.find(" - saved") != std::string::npos;
                tag = v.cmp ? "BEFORE" : wear_row >= 0 ? "TRYING ON" : unsaved ? "NOT SAVED" : changed ? "EDITED" : saved ? "SAVED" : "";
                tagc = v.cmp ? SU_WHITE : wear_row >= 0 ? SU_TEAL : saved && !changed ? su_a(SU_WHITE, 0.75f) : SU_GOLD;
            }
            const float tgw = tag.empty() ? 0 : su_width(SF_SUBTAB, tag) + 36 * s;
            const float nw = std::min(su_width(SF_TAB, look) + 4 * s, std::max(0.f, room - ew - tgw - 44 * s));
            const float gw = 20 * s + ew + nw + (tgw > 0 ? tgw + 12 * s : 0) + 20 * s;
            if (room > 160 * s) {
                d.round(lx0, by, gw, bh, 8 * s, su_a(SU_INK, 0.62f));
                d.text(SF_HEAD, eyebrow, lx0 + 20 * s, by, ew, bh, SU_PINK);
                d.text(SF_TAB, look, lx0 + 20 * s + ew, by, nw, bh, SU_WHITE);
                if (!tag.empty()) {
                    const float tx = lx0 + 20 * s + ew + nw + 12 * s;
                    d.round(tx, by + 11 * s, tgw, bh - 22 * s, (bh - 22 * s) / 2, su_a(tagc, 0.16f));
                    d.diamond(tx + 14 * s, by + bh / 2, 4.5f * s, tagc);
                    d.text(SF_SUBTAB, tag, tx + 24 * s, by + 11 * s, tgw - 28 * s, bh - 22 * s, tagc);
                }
            }
        }
        // under the bar, right: who is in the editor (LUCIA | JASON | ANY PERSON), the one loading with its spinner
        // (ui3: not here - who is on the Character page; Body dots and Surprise me are in MORE; before is COMPARE)
        if (!v.ui3) {
        const float hy = by + bh + 14 * s, hh = 38 * s;
        float wx = W - 30 * s;
        const char* names[3] = {"LUCIA", "JASON", nullptr};
        const std::string any = v.model_edit ? "CUSTOM MODEL" : v.who == 3 && !v.npc.empty() ? su_upper(v.npc) : "ANY PERSON";
        float ww[3];
        const int ld = v.load > 0 && v.load < 4 ? v.load_slot - 1 : -1;
        for (int i = 0; i < 3; ++i)
            ww[i] = su_width(SF_TAB, i == 2 ? any : names[i]) + 30 * s + (i == ld ? 26 * s : 0);
        const float segw = ww[0] + ww[1] + ww[2];
        wx -= segw;
        d.round(wx - 4 * s, hy - 4 * s, segw + 8 * s, hh + 8 * s, 6 * s, su_a(SU_INK, 0.62f));
        float sx = wx;
        for (int i = 0; i < 3; ++i) {
            const bool lit = v.model_edit ? i==2 : v.who == i + 1, can = v.model_edit ? (lit || i+1==v.who) : (lit || v.swap == 1 || i == 2);
            const bool hov = w.hover_who == i && can && !lit;
            d.round(sx, hy, ww[i], hh, 4 * s, lit ? SU_WHITE : hov ? su_a(SU_WHITE, 0.16f) : su_a(SU_WHITE, 0.0f));
            float tx = sx;
            if (i == ld) {
                su_spin(d, sx + 20 * s, hy + hh / 2, 7 * s, su_spin_phase(), s, lit ? SU_GOLD_INK : SU_GOLD);
                tx += 22 * s;
            }
            d.text(SF_TAB, i == 2 ? any : names[i], tx, hy, ww[i] - (tx - sx), hh, lit ? SU_INK : can ? su_a(SU_WHITE, 0.92f) : su_a(SU_WHITE, 0.35f), 1);
            g_suh.boxes.push_back({sx, hy, sx + ww[i], hy + hh, 2, i});
            sx += ww[i];
        }
        // the view tools, left of it: body dots, hold for before, surprise me
        float tx = wx - 16 * s;
        const float ty = hy, th = hh;
        struct Tb {
            int i;
            const wchar_t* icon;
            const char* label;
            bool lit, can;
        };
        const Tb tbs[3] = {{0, L"\xE7C9", v.grab > 0 ? "DOTS ON" : "DOTS OFF", v.grab > 0, v.grab >= 0},
                           {1, L"\xE890", "HOLD: BEFORE", v.cmp, v.can_cmp},
                           {4, L"\xE8B1", "SURPRISE ME", false, v.can_surprise}};  // 12-10: a whole random character (Shuffle icon)
        for (const Tb& t : tbs) {
            if ((t.i == 0 && v.grab < 0) || (t.i == 4 && !v.can_surprise))
                continue;
            const float bw = su_width(SF_SUBTAB, t.label) + 44 * s;
            tx -= bw;
            const bool hov = w.hover_btn == t.i && t.can;
            d.round(tx, ty, bw, th, 4 * s, t.lit ? SU_WHITE : hov ? su_a(SU_WHITE, 0.2f) : su_a(SU_INK, 0.55f));
            const SuCol c = t.lit ? SU_INK : t.can ? su_a(SU_WHITE, 0.9f) : su_a(SU_WHITE, 0.3f);
            d.wtext(SF_ICON, t.icon, tx + 8 * s, ty, 22 * s, th, c);
            d.text(SF_SUBTAB, t.label, tx + 34 * s, ty, bw - 40 * s, th, c);
            g_suh.boxes.push_back({tx, ty, tx + bw, ty + th, 3, t.i});
            tx -= 8 * s;
        }
        }  // (!v.ui3)
        if (v.ui3 && v.more && more_x1 > 0) {  // ui3: the More fold under MORE (Esc / B or a click elsewhere closes it)
            struct Mi {
                int i;
                const wchar_t* icon;
                std::string label;
                bool can;
            };
            std::vector<Mi> mi;
            mi.push_back({5, L"\xE72C", armed ? "PRESS AGAIN TO RESET" : "RESET EVERYTHING (PRESS TWICE)", v.can_reset});
            if (v.can_surprise)
                mi.push_back({4, L"\xE8B1", "SURPRISE ME: A RANDOM CHARACTER", true});
            if (v.grab >= 0)
                mi.push_back({0, L"\xE7C9", v.grab > 0 ? "BODY DOTS: ON" : "BODY DOTS: OFF", true});
            float fw = 0;
            for (const Mi& m : mi)
                fw = std::max(fw, su_width(SF_SUBTAB, m.label) + 76 * s);
            const float rh = 46 * s, fx = std::max(PW + 20 * s, more_x1 - fw), fy = by + bh + 8 * s;
            d.round(fx, fy, fw, rh * mi.size() + 12 * s, 8 * s, su_a(SU_INK, 0.94f));
            d.round(fx, fy, 4 * s, rh * mi.size() + 12 * s, 2 * s, SU_PINK);
            float yy = fy + 6 * s;
            for (const Mi& m : mi) {
                const bool hov = w.hover_btn == m.i && m.can, warn = m.i == 5 && armed, on = m.i == 0 && v.grab > 0;
                d.round(fx + 8 * s, yy, fw - 14 * s, rh, 5 * s, warn ? su_a(SU_PINK, 0.85f) : on ? SU_WHITE : hov ? su_a(SU_WHITE, 0.16f) : su_a(SU_WHITE, 0.f));
                const SuCol c = on ? SU_INK : m.can ? SU_WHITE : su_a(SU_WHITE, 0.3f);
                d.wtext(SF_ICON, m.icon, fx + 18 * s, yy, 24 * s, rh, c);
                d.text(SF_SUBTAB, m.label, fx + 52 * s, yy, fw - 62 * s, rh, c);
                g_suh.boxes.push_back({fx, yy, fx + fw, yy + rh, 3, m.i});
                yy += rh;
            }
        }
    }
    // bottom right: the views (face, upper body, whole body) and the buttons to press
    {
        const float py = static_cast<float>(L.prompt_y), ph = 40 * s;
        g_suh.prompts = su_prompts(v);
        // ui1: each hint shows its keyboard / mouse keys AND its pad button, the device used last first; when that does not
        // fit, only the device used last (as before)
        const bool padf = su_pad(v);
        auto first_of = [&](const SuPrompt& p) { return padf ? (p.pad.empty() ? 1 : 0) : (p.key.empty() ? 0 : 1); };  // 0 pad, 1 keys
        auto part_w = [&](const SuPrompt& p, int which) { return which == 0 ? su_pad_w(p.pad, s) : su_keys_w(p.key, s); };
        auto hint_w = [&](const SuPrompt& p, bool both) {
            const int f = first_of(p);
            float kw = part_w(p, f);
            const float ow = part_w(p, 1 - f);
            if (both && ow > 0 && kw > 0)
                kw += 22 * s + ow;
            return kw + 10 * s + su_width(SF_PROMPT, su_upper(p.label));
        };
        bool both = true;
        {
            float tot = 0;
            for (const SuPrompt& p : g_suh.prompts)
                tot += hint_w(p, true) + 26 * s;
            both = tot <= W - PW - 80 * s;
        }
        float x = W - 34 * s;
        std::vector<float> xs(g_suh.prompts.size());
        for (int i = static_cast<int>(g_suh.prompts.size()) - 1; i >= 0; --i) {
            const SuPrompt& p = g_suh.prompts[i];
            x -= hint_w(p, both);
            xs[i] = x;
            x -= 26 * s;
        }
        // a dark band behind the buttons so they read over any picture
        const float band_x = (xs.empty() ? W : xs[0]) - 22 * s;
        {
            ID2D1LinearGradientBrush* gb = nullptr;
            ID2D1GradientStopCollection* st = nullptr;
            const D2D1_GRADIENT_STOP gs[2] = {{0.f, D2D1::ColorF(0, 0, 0, 0)}, {1.f, D2D1::ColorF(0, 0, 0, 0.42f)}};
            const float bx0 = std::max(PW, band_x - 120 * s);
            // its left end fades out too (a hard edge showed over plain sky and walls): a layer whose opacity rises over 160 px
            ID2D1LinearGradientBrush* mb = nullptr;
            ID2D1GradientStopCollection* ms = nullptr;
            ID2D1Layer* lay = nullptr;
            const D2D1_GRADIENT_STOP mg[2] = {{0.f, D2D1::ColorF(0, 0, 0, 0)}, {1.f, D2D1::ColorF(0, 0, 0, 1)}};
            const bool masked = SUCCEEDED(rt->CreateGradientStopCollection(mg, 2, &ms)) &&
                                SUCCEEDED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(bx0, 0), D2D1::Point2F(bx0 + 160 * s, 0)), ms, &mb)) &&
                                SUCCEEDED(rt->CreateLayer(&lay));
            if (masked)
                rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), 1.f, mb), lay);
            if (SUCCEEDED(rt->CreateGradientStopCollection(gs, 2, &st)) &&
                SUCCEEDED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, py - 40 * s), D2D1::Point2F(0, static_cast<float>(H))), st, &gb)))
                rt->FillRectangle(D2D1::RectF(bx0, py - 40 * s, static_cast<float>(W), static_cast<float>(H)), gb);
            if (masked)
                rt->PopLayer();
            su_rel(lay);
            su_rel(mb);
            su_rel(ms);
            su_rel(gb);
            su_rel(st);
        }
        for (size_t i = 0; i < g_suh.prompts.size(); ++i) {
            const SuPrompt& p = g_suh.prompts[i];
            const bool hov = g_suh.hover_prompt == static_cast<int>(i) && p.ev;
            const int f = first_of(p);
            float kx = xs[i];
            auto draw_part = [&](int which, float a) {
                if (which == 0) {
                    float kw = 0;
                    su_icon_key(d, p.pad, kx, py + ph / 2, s, kw);
                    kx += kw;
                } else
                    kx += su_keys_draw(d, p.key, kx, py + ph / 2, s);
                (void)a;
            };
            if (part_w(p, f) > 0)
                draw_part(f, 1.f);
            if (both && part_w(p, 1 - f) > 0 && part_w(p, f) > 0) {
                d.dot(kx + 11 * s, py + ph / 2, 2.5f * s, su_a(SU_WHITE, 0.4f));
                kx += 22 * s;
                draw_part(1 - f, 1.f);
            }
            const float lx = kx + 10 * s, lw = su_width(SF_PROMPT, su_upper(p.label));
            d.text(SF_PROMPT, su_upper(p.label), lx, py, lw + 4 * s, ph, hov ? SU_GOLD : SU_WHITE);
            if (p.ev)
                g_suh.boxes.push_back({xs[i] - 4 * s, py, lx + lw + 4 * s, py + ph, 6, static_cast<int>(i)});
        }
        // the views, above the buttons
        // shop-ui: the shop's framings top to bottom, then the whole body (ids are cc_cam_view's: 0 face, 1 upper, 3 legs, 4 feet, 2 whole)
        const char* vn[5] = {"FACE", "UPPER BODY", "LEGS", "FEET", "WHOLE BODY"};
        const int vid[5] = {0, 1, 3, 4, 2};
        float vx = W - 34 * s;
        const float vy = py - 58 * s, vh = 34 * s;
        float vw[5], tot = 0;
        for (int i = 0; i < 5; ++i)
            vw[i] = su_width(SF_SUBTAB, vn[i]) + 28 * s, tot += vw[i];
        if (v.ui3) {  // ui3: one VIEW button - a click (or R3) goes on to the next framing
            int at = 0;
            while (at < 5 && vid[at] != v.cam)
                ++at;
            const int next = vid[at < 5 ? (at + 1) % 5 : 0];
            const std::string lab = at < 5 ? std::string("VIEW: ") + vn[at] : std::string("VIEW");
            const float bw = su_width(SF_SUBTAB, lab) + 40 * s, bx = W - 34 * s - bw;
            d.round(bx - 4 * s, vy - 4 * s, bw + 8 * s, vh + 8 * s, 6 * s, su_a(SU_INK, 0.55f));
            d.round(bx, vy, bw, vh, 4 * s, w.hover_view == next ? su_a(SU_WHITE, 0.16f) : su_a(SU_WHITE, 0.f));
            d.text(SF_SUBTAB, lab, bx, vy, bw, vh, su_a(SU_WHITE, 0.92f), 1);
            g_suh.boxes.push_back({bx, vy, bx + bw, vy + vh, 4, next});
            if (su_pad(v)) {
                float kw = 0;
                su_icon_key(d, "R3", bx - 64 * s, vy + vh / 2, s, kw);
            }
            vx = static_cast<float>(W);  // (the five chips below are not drawn)
        } else {
            vx -= tot;
            d.round(vx - 4 * s, vy - 4 * s, tot + 8 * s, vh + 8 * s, 6 * s, su_a(SU_INK, 0.55f));
            if (su_pad(v)) {
                float kw = 0;
                su_icon_key(d, "R3", vx - 64 * s, vy + vh / 2, s, kw);
            }
        }
        for (int i = 0; i < 5 && !v.ui3; ++i) {
            const bool lit = v.cam == vid[i], hov = w.hover_view == vid[i] && !lit;
            d.round(vx, vy, vw[i], vh, 4 * s, lit ? SU_WHITE : hov ? su_a(SU_WHITE, 0.16f) : su_a(SU_WHITE, 0.f));
            d.text(SF_SUBTAB, vn[i], vx, vy, vw[i], vh, lit ? SU_INK : su_a(SU_WHITE, 0.9f), 1);
            g_suh.boxes.push_back({vx, vy, vx + vw[i], vy + vh, 4, vid[i]});
            vx += vw[i];
        }
    }
    if (FAILED(rt->EndDraw())) {
        su_free();
        w.dirty = true;  // draw it again on the new device
        return false;
    }
    return true;
}
// draw the view into the bitmap (W x H, the game window's size); false when it could not be drawn. cols: only the columns
// before this one (0: all), for a picture in which only the list moved
bool su_render(const CcView& v, CcWin& w, int W, int H, int cols = 0)
{
    if (!su_init() || !su_target(W, H))
        return false;
    if (!su_fonts(w.s)) return false;
    return su_paint_into(v, w, W, H, cols);
}
// the panel with its soft edge: nothing of the list, its bar or its scroll bar is drawn right of it
int su_list_cols(int W)
{
    const int c = su_lay().pw + cc_px(27);
    return c < W ? c : W;
}
// ---- the bitmap on its way to the screen. The window is as large as the game's, and every redraw handed all of it over:
// 14.7 MB at 2560 x 1440, copied by Windows and sent to the graphics card, for a row that lights up under the mouse. Now
// the picture is compared with the one the window has (core/last_picture.hpp) and only the rectangle that differs goes;
// the same picture does not go at all. A window that moved or changed its size gets everything, and so does it once every
// 5 s in which something changes. Windows refuses a part: everything, as before. panel_dirty=0: always everything.
struct SuShown {
    modmee::LastPicture pic;
    HWND wnd = nullptr;
    int x = 0, y = 0, alpha = -1;
    ULONGLONG whole_at = 0;
    int refused = 0;
} g_sush;
// What the menu's own thread did, for the log line every 5 s (read and set to 0 there, on the script thread)
struct SuCount {
    std::atomic<uint32_t> whole{0}, part{0}, same{0}, faded{0};  // pictures handed over whole, in part, not at all; steps of the fade
    std::atomic<uint64_t> points{0}, us{0};                      // handed over in all; time for drawing and handing over
    std::atomic<uint32_t> longest{0};                            // us, one picture
} g_suct;
void su_count(double ms)
{
    const uint32_t us = static_cast<uint32_t>(std::clamp(ms, 0.0, 1e6) * 1000);
    g_suct.us += us;
    if (us > g_suct.longest.load())
        g_suct.longest = us;
}
bool su_present(HWND wnd, int x, int y, int alpha = 255, bool all = true, int cols = 0);
// true: the window shows the picture now. false: not possible, everything has to go
bool su_present_part(HWND wnd, int x, int y, int alpha, int cols)
{
    SuShown& S = g_sush;
    GdiFlush();  // what GDI still holds back for these points is in them before they are read
    const auto* now = static_cast<const uint32_t*>(g_su.bits);
    if (!now || wnd != S.wnd || x != S.x || y != S.y || !S.pic.fits(g_su.W, g_su.H))
        return false;
    modmee::PicBox box = S.pic.changed(now, g_su.W, g_su.H, cols > 0 ? cols : g_su.W);
    if (box.empty() && alpha == S.alpha) {
        ++g_suct.same;
        return true;
    }
    if (S.refused >= 3 || GetTickCount64() - S.whole_at > 5000)  // (3: this Windows does not take parts)
        return false;
    if (box.empty())
        box = {0, 0, 1, 1};
    HDC sdc = GetDC(nullptr);
    if (!sdc)
        return false;
    POINT dst{x, y}, src{0, 0};
    SIZE sz{g_su.W, g_su.H};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, static_cast<BYTE>(std::clamp(alpha, 0, 255)), AC_SRC_ALPHA};
    const RECT part{box.x0, box.y0, box.x1, box.y1};
    UPDATELAYEREDWINDOWINFO u{};
    u.cbSize = sizeof u;
    u.hdcDst = sdc, u.pptDst = &dst, u.psize = &sz;
    u.hdcSrc = g_su.mem, u.pptSrc = &src;
    u.pblend = &bf, u.dwFlags = ULW_ALPHA, u.prcDirty = &part;
    const BOOL ok = UpdateLayeredWindowIndirect(wnd, &u);
    ReleaseDC(nullptr, sdc);
    if (!ok) {
        ++S.refused;
        return false;
    }
    S.pic.keep(now, g_su.W, g_su.H, box);
    S.alpha = alpha;
    S.refused = 0;
    ++g_suct.part, g_suct.points += static_cast<uint64_t>(box.points());
    return true;
}
// the same picture, more or less see-through (the panel comes up in 180 ms). Its last step goes with the whole picture, as
// every step did before: whatever Windows made of the ones on the way, the panel stands there in full after them.
void su_present_alpha(HWND wnd, int alpha)
{
    BLENDFUNCTION bf{AC_SRC_OVER, 0, static_cast<BYTE>(std::clamp(alpha, 0, 255)), AC_SRC_ALPHA};
    if (alpha < 255 && UpdateLayeredWindow(wnd, nullptr, nullptr, nullptr, nullptr, nullptr, 0, &bf, ULW_ALPHA))
        g_sush.alpha = alpha, ++g_suct.faded;
    else if (alpha < 255 || !su_present(wnd, g_sush.x, g_sush.y, alpha))
        g_ccw.dirty = true;  // (then drawn again)
}
// put the bitmap on the window (it covers the game window: x, y its top left on the screen)
bool su_present(HWND wnd, int x, int y, int alpha, bool all, int cols)
{
    if (!g_su.mem) return false;
    if (g_cfg.panel_dirty && !all && su_present_part(wnd, x, y, alpha, cols)) return true;
    HDC sdc = GetDC(nullptr);
    if (!sdc) return false;
    POINT dst{x, y}, src{0, 0};
    SIZE sz{g_su.W, g_su.H};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, static_cast<BYTE>(std::clamp(alpha, 0, 255)), AC_SRC_ALPHA};
    const BOOL ok=UpdateLayeredWindow(wnd, sdc, &dst, &sz, g_su.mem, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(nullptr, sdc);
    if (ok && g_cfg.panel_dirty && g_su.bits) {
        SuShown& S = g_sush;
        GdiFlush();
        S.pic.keep(static_cast<const uint32_t*>(g_su.bits), g_su.W, g_su.H, {0, 0, g_su.W, g_su.H});
        S.wnd = wnd, S.x = x, S.y = y, S.alpha = alpha, S.whole_at = GetTickCount64();
    } else
        g_sush.pic.forget();
    if (ok)
        ++g_suct.whole, g_suct.points += static_cast<uint64_t>(g_su.W) * g_su.H;
    return ok!=FALSE;
}
// the bitmap as a PNG with its see-through-ness (straight alpha, as a PNG wants it)
bool su_save_png(const std::wstring& path)
{
    if (!g_su.bits || g_su.W <= 0 || g_su.H <= 0)
        return false;
    const int W = g_su.W, H = g_su.H;
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    const uint8_t* s = static_cast<const uint8_t*>(g_su.bits);
    for (size_t i = 0; i < px.size(); i += 4) {
        const uint8_t a = s[i + 3];
        px[i + 3] = a;
        for (int c = 0; c < 3; ++c)
            px[i + c] = a ? static_cast<uint8_t>(std::min(255, s[i + c] * 255 / a)) : 0;
    }
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* wf = nullptr;
    IWICStream* st = nullptr;
    IWICBitmapEncoder* en = nullptr;
    IWICBitmapFrameEncode* fr = nullptr;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wf))) && SUCCEEDED(wf->CreateStream(&st)) &&
        SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) && SUCCEEDED(wf->CreateEncoder(GUID_ContainerFormatPng, nullptr, &en)) &&
        SUCCEEDED(en->Initialize(st, WICBitmapEncoderNoCache)) && SUCCEEDED(en->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) &&
        SUCCEEDED(fr->SetSize(W, H))) {
        WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
        if (SUCCEEDED(fr->SetPixelFormat(&pf)) && pf == GUID_WICPixelFormat32bppBGRA &&
            SUCCEEDED(fr->WritePixels(H, W * 4, static_cast<UINT>(px.size()), px.data())) && SUCCEEDED(fr->Commit()) && SUCCEEDED(en->Commit()))
            ok = true;
    }
    su_rel(fr);
    su_rel(en);
    su_rel(st);
    su_rel(wf);
    if (SUCCEEDED(co))
        CoUninitialize();
    return ok;
}
// the mouse: what is under (x, y) in the list (row index or -1)
int su_row_at(const CcLay& L, int x, int y)
{
    if (x < L.list_x0 || x >= L.list_x1 || y < L.top || y >= L.bot)
        return -1;
    return su_layout().hit(y-L.top+su_scroll_now());
}

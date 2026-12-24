// ui2 build B2 (12-11; owner: "make it absolutely faster and load what you're looking at and around it first", "show it on
// the character I have"): WHEN and HOW the card pictures and the portraits are taken. thumbcap.cpp takes them (one frame of
// the game's own window, cut into one square per piece, written as PNGs; one capture session for the whole visit); the
// editor's painter (shopui.inc su_thumb_lk) shows them.
//  1. VISIBLE FIRST: the cards on the screen (shopui.inc publishes g_su_vis), then the card lines just above and below,
//     then the rest of the page, then the page's other styles, then (idle only) the neighbouring kinds. Re-ordered as the
//     list scrolls or the page changes.
//  2. Browsing does not stop it. Only a click on a row (a try-on, a pick) or Esc pauses it; it goes on g_tbt.resume s after
//     the last input (over a try-on only once that has been in view g_tbt.tryon_show s).
//  3. THE RACK: g_tbt.n copies of the one in the editor stand side by side g_tbt.up m above the editor's copy, each in what
//     the editor's copy wears with one piece of the queue on; one frame takes the pictures of all copies in view. The
//     editor's copy itself is never re-dressed, so nothing has to be put back; the rack goes when the editor closes (or
//     another character comes in). Prefetch: each copy already has its next piece asked of the game while the current one
//     is photographed. n 0, a person of the world, or a rack that could not be made: build B's way on the editor's copy
//     (with the queue, prefetch and readiness of B2; the exact list goes back in one write at the end).
//  4. READINESS: a piece counts as on once the copy is read back wearing it (or g_tbt.seen_wait s after it went on), then
//     g_tbt.floor s more; the camera g_tbt.cam_frames drawn pictures where it was asked to be.
//  5. Pictures are kept PER LOOK: modmee_thumbs\looks\<look>\ (and a copy in the body's folder). Another hair, beard,
//     brows, look, colour or body is another look: its pictures are taken again in the background while the body's
//     folder shows meanwhile; the newest g_tbt.looks_keep looks stay on disk.
// Nothing here is put on the played character, and nothing runs while the editor is closed (modmee-intercept-rule).
// tb_view_for (which view a piece is taken in). Logs: "ui2 B2:" lines (per piece and per picture, before/after times).
extern "C" uint32_t mm_tc_ask_n(HWND hwnd, int n, const float* cx, const float* cy, const float* half, int out, const wchar_t* const* paths,
                                const wchar_t* const* paths2, bool window_only);  // thumbcap.cpp
extern "C" int mm_tc_poll_n(uint32_t id, char* why, int n, uint32_t* mask, float* wait_ms, float* total_ms);
extern "C" void mm_tc_stop();
void tc_stop() { mm_tc_stop(); }
extern "C" uint32_t mm_tc_cover_begin(HWND hwnd, HWND below, const wchar_t* text, int flags);  // VIEWCOVER (thumbcap.cpp)
extern "C" void mm_tc_cover_end();
extern "C" void mm_tc_cover_tail(int ms);  // TWITCH fix (thumbcap.cpp): ms the still stays after the camera is back
extern "C" int mm_tc_cover_tail_get();
extern "C" int mm_tc_cover_state(char* why, int n, float* ms, int* w, int* h);

// ================= TUNING: speed, readiness, framing =================
constexpr int TB_SIDE = 192;  // the PNG's side (px); the cards draw it scaled
// LinkoArts (fork): pictures are taken when the window outside asks for them, from LinkoArts' frame (thumbcap.cpp).
extern "C" bool mm_tc_frames();
bool tb_capture_blocked() { return !g_ed_shots; }
bool tb_studio_only() { return !g_ed_shots; }
struct TbTune {
    int n = 6;                 // RACK: copies side by side (0: none - one piece at a time on the editor's copy, build B's way); at most 8
    int prefetch = 1;          // PREFETCH: pieces asked of the game ahead (rack: per copy; one-copy way: the next ones in the queue)
    double floor = 0.15;       // READINESS: s a piece must have been on (read back) and its copy in view before the grab
    double seen_wait = 0.5;    // READINESS: s after a piece went on: taken even when the copy is not read back wearing it
    double piece_max = 8.0;    // READINESS: s a piece may take to load before it is skipped (logged; its card keeps no picture)
    double cam_settle = 1.0;   // READINESS (one-copy way): s after the camera went to another view (it glides there)
    double cam_max = 1.5;      // READINESS (rack): s at most to wait for the camera to stand where it was asked
    int cam_frames = 2;        // READINESS (rack): pictures drawn with the camera in place before the grab
    double cam_first = 0.8;    // READINESS (rack): s the camera is on the rack, come from the editor's own view, before its first grab
                               // (12-11 in game: the first group of every bake was dark or black - the view had not taken the
                               // rack's light yet; 2 of 5 and 3 of 5 written, the others black or a dark room without the copy)
    double resume = 0.8;       // PAUSE: s with no key, click or mouse move after a pause before it goes on
    double input_rest = 2.0;   // PAUSE (rel31, owner 12-11 16:30): s with no editor input at all (keys, mouse, pad, panel) before it goes on
    // SLICES (rel31, owner 12-11 16:30: "never a 12 s frozen still"): the camera is on the rack for one group at a time,
    // then back on him; slice_ask 0 = as before (it stays on the rack from group to group)
    double slice_ask = 0.3;    // SLICES: s at most on the rack (frame not in hand by then: back on him, the group again later; an
                               // ask still out is thrown away). After 3 such tries on one group it gets a 4x longer slice
    double slice_back = 0.35;  // SLICES: s at least back on him between two slices
    int slice_frames = 2;      // SLICES: live frames of him at least between two slices
    double slice_settle = 0.12;  // SLICES: s on the rack before the grab (instead of cam_first; black squares are taken again)
    double tryon_show = 3.0;   // PAUSE (rack): s a tried-on piece stays in view before the pictures go on over it
    double retake_idle = 1.5;  // s with no input before the neighbouring kinds and an older look's pictures are taken
    double page_rest = 0.3;    // s a page must be open before its pictures start
    float spacing = 1.1f;      // RACK: m between neighbouring copies
    float up = 12.f;           // RACK: m above the editor's copy
    float fov = 20.f;          // RACK FRAMING: the camera's angle on the rack (deg, up and down); small = copies seen square on
    float margin = 1.12f;      // RACK FRAMING: a copy's least square (TB_RACK_MIN_M) x this
    int min_px = 200;          // RACK FRAMING: each copy's square at least this many pixels of the window (else fewer per picture)
    float lamp_range = 2.0f;   // RACK: each copy's own lamps (key + fill): their range, m
    float lamp_k = 1.0f;       // RACK: their strength, x the editor's lamps
    int near_lines = 2;        // VISIBLE FIRST: card lines above and below the screen that count as near
    int looks_keep = 12;       // per look: look folders kept on disk (the oldest go)
    double skin_gap = 1.5;     // CRASH GUARD (g4q, 12-11): s at least between two skin-layer pieces put on one rack copy
    double skin_any = 0.12;    // CRASH GUARD: s at least between two skin-layer put-ons anywhere on the rack (one copy at a time)
} g_tbt;
// RACK FRAMING per view (cc_cam_view's ids: 0 face, 1 upper body, 2 whole body, 3 legs, 4 feet): the camera's pitch (deg,
// from above) and a copy's least half square (m). A view whose square is wider than the copies' spacing uses every 2nd or
// 3rd copy (tb_stride) and hides the ones in between while it is photographed.
const float TB_RACK_PITCH[5] = {0.f, 0.f, 2.f, 6.f, 12.f};
const float TB_RACK_MIN_M[5] = {0.20f, 0.40f, 0.98f, 0.55f, 0.28f};
struct TbBone {
    const char* name;
    float lift;  // metres up from the bone (the face's middle sits above skel_head; the soles below the foot bones)
};
struct TbFrame {
    TbBone b[6];
    float pad;       // the bones' box on screen x pad = the square
    float min_half;  // one-copy way: half the square's side at least this much of the window's height
};
// FRAMING per camera view: the bones whose box is the square
const TbFrame TB_FRAME[5] = {
    {{{"skel_head", 0.13f}, {"skel_head", -0.05f}, {"skel_neck1", 0.f}}, 1.9f, 0.08f},
    {{{"skel_head", 0.14f}, {"skel_pelvis", -0.05f}, {"skel_l_upperarm", 0.f}, {"skel_r_upperarm", 0.f}}, 1.10f, 0.14f},
    {{{"skel_head", 0.20f}, {"skel_l_foot", -0.08f}, {"skel_r_foot", -0.08f}, {"skel_pelvis", 0.f}}, 1.06f, 0.22f},
    {{{"skel_pelvis", 0.15f}, {"skel_l_foot", -0.08f}, {"skel_r_foot", -0.08f}, {"skel_l_calf", 0.f}, {"skel_r_calf", 0.f}}, 1.10f, 0.16f},
    {{{"skel_l_calf", 0.f}, {"skel_r_calf", 0.f}, {"skel_l_foot", -0.08f}, {"skel_r_foot", -0.08f}, {"skel_l_toe0", 0.f}, {"skel_r_toe0", 0.f}}, 1.25f, 0.09f},
};
// FRAMING: the view (and side) a piece is taken in - its kind's own view (cc_kind_view), tattoos by their body area
int tb_view_for(int kind, int arg, bool& behind)
{
    behind = false;
    if (kind == 38 && arg >= 0 && arg < static_cast<int>(std::size(wd::PIECES))) {
        const char* a = su_tattoo_area(static_cast<uint16_t>(arg));
        if (a && !strcmp(a, "Face"))
            return 0;
        if (a && !strcmp(a, "Back"))
            return behind = true, 1;
        if (a && (!strcmp(a, "Chest") || !strcmp(a, "Stomach")))
            return 1;
        return 2;  // arms, legs, hands, feet: the whole body
    }
    return std::clamp(cc_kind_view(kind), 0, 4);
}
// READINESS (the editor's copy): it stands there dressed in what is picked now and its look is through - the loading
// curtain's own signal (ui1.inc su_load_step: the put-on of the current gen done, no look machine at work)
bool tb_ready() { return g_cc.open && su_load_step() == 4 && cc_doll_ptr(); }
// READINESS (tqb1 12-11): the mod's own colour (Any colour, haircol.inc) paints every hairstyle and hair colour the copy
// wears (and beard, eyebrows, chest hair) - a picture then shows that colour, not the piece's. Those kinds wait while it is on.
bool tb_own_colour(int kind)
{
    switch (kind) {
    case 31: case 32:
        return g_cc_hair.t[0].on;  // hairstyle, hair colour
    case 33: case 34: case 35: case 41:
        return g_cc_hair.t[1].on;  // beard, beard colour, eyebrows, chest hair
    default:
        return false;
    }
}
// B2 (owner 12-11 06:48): the hair and beard colour pages are the colour wheel only - no cards there, no pictures
bool tb_no_pictures(int kind) { return kind == 32 || kind == 34; }
// FRAMING (tqb1 12-11): the game's cash readout stays in the window's top right while the editor is open; a square that
// reaches into that corner is moved out of it the shorter way: left, or down.
constexpr float TB_HUD_X = 0.89f, TB_HUD_Y = 0.085f;  // the corner's left edge (of the width) and bottom (of the height)
// =================================================================

constexpr uint32_t TB_PK_LUCIA = 0x7CA00001u, TB_PK_JASON = 0x7CA00002u;  // portraits' keys (people: their file key)
uint32_t tb_slot_key(bool jason, int n) { return 0x7CB00000u | (jason ? 0x100u : 0u) | static_cast<uint32_t>(n & 0xFF); }
uint32_t tb_who_key()
{
    if (g_pe.on)
        return g_pe.who;
    return g_cc_who == PERSCHAR_JASON ? TB_PK_JASON : TB_PK_LUCIA;
}
int tb_body() { const int s = wd_body_sex(); return s == 1 || s == 2 ? s : 0; }
// a picture folder: 0..15 a body's (shopui.inc su_tb_folder: 1 female, 2 male, 0 other, 9 the portraits); 16 and up a look's
std::wstring tb_dir(uint32_t fid)
{
    wchar_t f[MAX_PATH];
    if (fid < 16)
        swprintf(f, MAX_PATH, L"%ls%ls\\", g_su_thumb_dir.c_str(), su_tb_folder(static_cast<int>(fid)));
    else
        swprintf(f, MAX_PATH, L"%lslooks\\%08x\\", g_su_thumb_dir.c_str(), fid);
    return f;
}
std::wstring tb_path(uint32_t fid, uint32_t key)
{
    wchar_t f[24];
    swprintf(f, 24, L"%08x.png", key);
    return tb_dir(fid) + f;
}
// what is known of a picture: 1 on disk, 3 could not be taken this session (absent: missing). A folder is read once (one
// directory listing, not a file look-up per card).
std::unordered_map<uint64_t, int8_t> g_tb_have;
std::unordered_set<uint32_t> g_tb_scanned;
uint32_t g_tb_gen = 1;  // CcView::tgen: a new picture landed - the painter looks for the missing ones again
void tb_scan(uint32_t fid)
{
    if (!g_tb_scanned.insert(fid).second)
        return;
    WIN32_FIND_DATAW fd;
    const HANDLE h = FindFirstFileW((tb_dir(fid) + L"*.png").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        wchar_t* end = nullptr;
        const unsigned long k = wcstoul(fd.cFileName, &end, 16);
        if (k && end && end - fd.cFileName == 8 && !_wcsicmp(end, L".png"))
            g_tb_have.emplace(static_cast<uint64_t>(fid) << 32 | static_cast<uint32_t>(k), static_cast<int8_t>(1));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
int tb_have(uint32_t fid, uint32_t key)
{
    if (!key || g_su_thumb_dir.empty())
        return 1;  // nothing to take
    tb_scan(fid);
    const auto it = g_tb_have.find(static_cast<uint64_t>(fid) << 32 | key);
    return it == g_tb_have.end() ? 2 : it->second;
}
void tb_set_have(uint32_t fid, uint32_t key, int8_t h)
{
    tb_scan(fid);
    if (h == 2)
        g_tb_have.erase(static_cast<uint64_t>(fid) << 32 | key);
    else
        g_tb_have[static_cast<uint64_t>(fid) << 32 | key] = h;
}

// ---- PER LOOK: who, the copy's model, the look, the body, the hair / beard / brows pieces it wears, any colour
struct TbLook {
    uint32_t cur = 0;   // the look adopted: its folder (0: none yet - nothing is taken)
    uint32_t cand = 0;  // the one read last
    double cand_since = 0, next = 0;
    int adopted = 0;
} g_tbl;
modmee::Maintenance g_tb_cleaner;
void tb_join() { g_tb_cleaner.stop(); }
void tb_looks_prune(uint32_t keep_now)
{
    const std::wstring root = g_su_thumb_dir + L"looks";
    const int keep = std::max(1, g_tbt.looks_keep);
    g_tb_cleaner.start([root,keep,keep_now](std::stop_token stop) {
        std::error_code ec;
        std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> dirs;
        for (auto it = std::filesystem::directory_iterator(root, ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
            if (stop.stop_requested()) return;
            const std::filesystem::directory_entry& e = *it;
            const std::wstring nm = e.path().filename().wstring();
            std::error_code ec2;
            if (!e.is_directory(ec2) || nm.size() != 8 || nm.find_first_not_of(L"0123456789abcdef") != std::wstring::npos)
                continue;  // only the look folders this file makes
            if (wcstoul(nm.c_str(), nullptr, 16) == keep_now)
                continue;
            dirs.push_back({e.last_write_time(ec2), e.path()});
        }
        if (static_cast<int>(dirs.size()) < keep)
            return;
        std::sort(dirs.begin(), dirs.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (size_t i = static_cast<size_t>(keep - 1); i < dirs.size(); ++i) {
            std::error_code ec3;
            if (stop.stop_requested()) return;
            std::filesystem::remove_all(dirs[i].second, ec3);
        }
    });
}
uint32_t tb_look_sig()  // the editor's copy's own script only (its pieces are read)
{
    const CcDoll& d = g_doll;
    if (d.st != CcDoll::On || !d.h.valid())
        return 0;
    uint32_t h = 2166136261u;
    auto mix = [&](uint64_t x) {
        for (int i = 0; i < 8; ++i)
            h = (h ^ static_cast<uint8_t>(x >> (i * 8))) * 16777619u;
    };
    mix(tb_who_key());
    mix(cc_doll_model_of(d));
    mix(static_cast<uint64_t>(cc_look_now() + 2));
    mix(static_cast<uint64_t>(tb_body()));
    std::vector<uint32_t> hs;
    for (const Item& x : capture(d.h)) {
        const int k = wd_kind_of(x.h);
        if (k == 31 || k == 32 || k == 33 || k == 34 || k == 35 || k == 41)
            hs.push_back(x.h);
    }
    std::sort(hs.begin(), hs.end());
    for (uint32_t x : hs)
        mix(x);
    for (int t = 0; t < 2; ++t) {
        const HcCol& c = g_cc_hair.t[t];
        mix(c.on ? 1u + static_cast<uint64_t>(c.h / 10) * 10000u + static_cast<uint64_t>(c.s / 10) * 100u + static_cast<uint64_t>(c.v / 10) : 0u);
        if (c.on && c.mapped)
            for (const auto& row : c.colours.px)
                for (int j : {0, 5, 10, 15})
                    mix(row[j]);
    }
    return h < 16 ? h + 16 : h;
}

// ---- the camera and the bones on the screen
struct TbProj {
    float cam[3] = {}, f[3] = {}, r[3] = {}, u[3] = {};
    float th = 0, tw = 0, aspect = 1;
};
bool tb_proj(TbProj& P)  // the rendered camera: coord, rot, fov (as the dots, cg_tick)
{
    vise::NativeCall c1{}, c2{}, c3{};
    c2.push_i32(2);
    if (!call(0x13D4BE90ACAD1FDAULL, c1) || !call(0x7A22D9359FD97A42ULL, c2) || !call(0xE1AF7095FB508868ULL, c3))
        return false;
    const vise::Vec3 cam = c1.return_vec3(), rot = c2.return_vec3();
    const float fov = c3.return_f32();
    P.aspect = std::max(0.1f, g_ccui.aspect.load());
    const float rk = g_cg_rad ? 1.f : 0.0174532925f, rx = rot.x * rk, rz = rot.z * rk;
    const float f[3] = {-std::sin(rz) * std::cos(rx), std::cos(rz) * std::cos(rx), std::sin(rx)};
    const float r[3] = {std::cos(rz), std::sin(rz), 0.f};
    for (int i = 0; i < 3; ++i)
        P.f[i] = f[i], P.r[i] = r[i];
    P.u[0] = r[1] * f[2] - r[2] * f[1], P.u[1] = r[2] * f[0] - r[0] * f[2], P.u[2] = r[0] * f[1] - r[1] * f[0];
    P.cam[0] = cam.x, P.cam[1] = cam.y, P.cam[2] = cam.z;
    P.th = std::tan(std::clamp(fov * g_cg_fovk, 5.f, 150.f) * 0.5f * 0.0174532925f), P.tw = P.th * P.aspect;
    if (g_cg_hfov)
        P.tw = P.th, P.th = P.tw / P.aspect;
    return std::isfinite(P.th + P.cam[0] + P.cam[1] + P.cam[2]);
}
// the view's bones of a body in the world (with their lifts): false when fewer than 2 could be read
bool tb_bones(uintptr_t pp, int view, std::vector<std::array<float, 3>>& out)
{
    out.clear();
    StSkel s;
    if (!pp || !site_ok(S_BONE_ID_TO_IDX) || !site_ok(S_SKEL_WORLD_POS) || !st_open(pp, s))
        return false;
    for (const TbBone& b : TB_FRAME[std::clamp(view, 0, 4)].b) {
        if (!b.name)
            continue;
        const int bi = un_bone_idx(s.obj, st_bone_id(b.name));
        StV4 w;
        if (bi < 0 || !st_world_pos(s.obj, bi, w) || !std::isfinite(w.x + w.y + w.z))
            continue;
        out.push_back({w.x, w.y, w.z + b.lift});
    }
    return out.size() >= 2;
}
// where a body faces (radians, as g_ccam.face: the camera in front of it sits along (cos, sin))
bool tb_facing(uintptr_t pp, float& face)
{
    StSkel s;
    float em[8] = {};
    if (!pp || !st_open(pp, s) || !s.emtx || !safe_read(s.emtx, em, sizeof em) || !std::isfinite(em[0] + em[1]) || std::fabs(em[0]) + std::fabs(em[1]) < 1e-4f)
        return false;
    face = std::atan2(em[1], em[0]) + 1.5707963f;
    return true;
}
// the square to crop round a body (x, y: 0..1 of the window's client area; half: of its height). min_m / max_m: the
// square's least / most half side in metres (0: build B's min_half of the view).
bool tb_frame_on(const TbProj& P, uintptr_t pp, int view, float min_m, float max_m, float& cx, float& cy, float& half, std::string& why)
{
    const TbFrame& F = TB_FRAME[std::clamp(view, 0, 4)];
    std::vector<std::array<float, 3>> bs;
    if (!tb_bones(pp, view, bs))
        return why = "the copy's skeleton could not be read", false;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, zs = 0;
    int n = 0;
    for (const auto& w : bs) {
        const float d[3] = {w[0] - P.cam[0], w[1] - P.cam[1], w[2] - P.cam[2]};
        const float z = d[0] * P.f[0] + d[1] * P.f[1] + d[2] * P.f[2];
        if (!(z > 0.05f))
            continue;
        const float sx = 0.5f + 0.5f * (d[0] * P.r[0] + d[1] * P.r[1] + d[2] * P.r[2]) / (z * P.tw);
        const float sy = 0.5f - 0.5f * (d[0] * P.u[0] + d[1] * P.u[1] + d[2] * P.u[2]) / (z * P.th);
        if (!std::isfinite(sx + sy))
            continue;
        x0 = std::min(x0, sx), x1 = std::max(x1, sx), y0 = std::min(y0, sy), y1 = std::max(y1, sy);
        zs += z, ++n;
    }
    if (n < 2)
        return why = "fewer than 2 of the view's bones are on the screen", false;
    const float z = zs / static_cast<float>(n), m2h = 1.f / (2.f * z * P.th);  // metres at that depth -> parts of the height
    cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
    half = std::max((x1 - x0) * P.aspect, y1 - y0) * 0.5f * F.pad;
    half = std::max(half, min_m > 0 ? min_m * m2h : F.min_half);
    if (max_m > 0)
        half = std::min(half, max_m * m2h);
    half = std::clamp(half, 0.01f, 0.5f);
    if (cx + half / P.aspect > TB_HUD_X && cy - half < TB_HUD_Y) {  // out of the cash readout's corner
        const float left = (cx + half / P.aspect - TB_HUD_X) * P.aspect, down = TB_HUD_Y - (cy - half);  // both in heights
        if (left <= down)
            cx = TB_HUD_X - half / P.aspect;
        else
            cy = TB_HUD_Y + half;
    }
    if (cx < 0.f || cx > 1.f || cy < 0.f || cy > 1.f)
        return why = "the copy is off the screen", false;
    return true;
}
HWND g_tb_wnd = nullptr;
HWND tb_game_wnd()
{
    if (g_tb_wnd && IsWindow(g_tb_wnd))
        return g_tb_wnd;
    std::pair<HWND, long> best{nullptr, 0};
    EnumWindows(&cc_enum, reinterpret_cast<LPARAM>(&best));
    return g_tb_wnd = best.first;
}
int tb_wnd_h()
{
    RECT rc{};
    const HWND w = tb_game_wnd();
    return w && GetClientRect(w, &rc) && rc.bottom > 100 ? static_cast<int>(rc.bottom) : 1080;
}

// ---- the pictures asked of the taker (one frame each, one square per piece)
struct TbItem {
    int arg = -1;  // the piece's row arg (wd_arg_*); -1: a portrait
    uint32_t key = 0;
    int kind = -1;
    std::string name;
    double pri = 0;   // the queue's order (lower first)
    bool retake = false;  // an older look's picture is there (body folder): taken again for this look
};
struct TbTicket {
    uint32_t id = 0;
    double t = 0;
    std::vector<TbItem> items;  // one per square, in order
    uint32_t look = 0, body = 0;  // the folders: the look's (0: none) and the body's (a copy); a portrait: body SU_TB_PORTRAIT, no look
    bool grabbed = false, done = false;
    int group = 0;
    bool voided = false;  // rel31: the camera left the rack before the frame was in hand - what it wrote is thrown away
};
std::vector<TbTicket> g_tb_tix;
const TbTicket* tb_ticket(uint32_t id)
{
    for (const TbTicket& t : g_tb_tix)
        if (t.id == id)
            return &t;
    return nullptr;
}
bool tb_grabbed(uint32_t id)  // the frame is in hand (or the ask is over): the copies may change
{
    const TbTicket* t = tb_ticket(id);
    return !t || t->grabbed || t->done;
}
bool tb_in_flight_ticket(uint32_t key)
{
    for (const TbTicket& t : g_tb_tix)
        if (!t.done)
            for (const TbItem& i : t.items)
                if (i.key == key)
                    return true;
    return false;
}
// one ask: false when the taker is busy (asked again next tick)
uint32_t tb_ask(const std::vector<TbItem>& items, const std::vector<float>& cx, const std::vector<float>& cy, const std::vector<float>& half, uint32_t look,
                uint32_t body, int group)
{
    if (tb_capture_blocked())
        return 0;  // final common gate, including passive picture requests
    const HWND game = tb_game_wnd();
    if (!game || items.empty())
        return 0;
    std::vector<std::wstring> p1, p2;
    std::vector<const wchar_t*> a1, a2;
    for (const TbItem& i : items) {
        p1.push_back(tb_path(look ? look : body, i.key));
        p2.push_back(look ? tb_path(body, i.key) : std::wstring());
    }
    for (size_t i = 0; i < items.size(); ++i)
        a1.push_back(p1[i].c_str()), a2.push_back(look ? p2[i].c_str() : nullptr);
    const uint32_t id = mm_tc_ask_n(game, static_cast<int>(items.size()), cx.data(), cy.data(), half.data(), TB_SIDE, a1.data(), a2.data(), tb_studio_only());
    if (!id)
        return 0;
    TbTicket t;
    t.id = id, t.t = g_now, t.items = items, t.look = look, t.body = body, t.group = group;
    g_tb_tix.push_back(std::move(t));
    return id;
}
int g_tb_taken = 0, g_tb_failed = 0;  // this visit
std::unordered_map<uint64_t, int> g_tb_again;  // (folder << 32 | piece): times a rack square was taken again after a black one
void tb_mark(const TbTicket& t, size_t i, bool ok)
{
    const uint32_t k = t.items[i].key;
    if (t.look)
        tb_set_have(t.look, k, ok ? 1 : 3);
    if (ok || !t.look)
        tb_set_have(t.body, k, ok ? 1 : 3);
    (ok ? g_tb_taken : g_tb_failed)++;
}
void tb_poll_all()
{
    for (TbTicket& t : g_tb_tix) {
        if (t.done)
            continue;
        char wb[256] = {};
        uint32_t mask = 0;
        float wait = 0, total = 0;
        const int st = mm_tc_poll_n(t.id, wb, sizeof wb, &mask, &wait, &total);
        if (st == 2) {
            t.grabbed = true;
            continue;
        }
        if (st == 0) {
            if (g_now - t.t > 6.0) {
                t.done = t.grabbed = true;
                for (size_t i = 0; i < t.items.size(); ++i)
                    tb_mark(t, i, false);
                logf("ui2 B2: picture ask %u - no answer in 6 s (%zu pieces left without a picture)", t.id, t.items.size());
            }
            continue;
        }
        t.done = t.grabbed = true;
        if (t.voided) {  // rel31: the frame may show the editor's own view: nothing of it stays, the pieces wait for a retake
            int thrown = 0;
            for (size_t i = 0; i < t.items.size(); ++i) {
                const uint32_t k = t.items[i].key;
                if (tb_in_flight_ticket(k))
                    continue;  // (asked again meanwhile: that ask's picture is the one that stays)
                if (st == 1 && (mask >> i & 1u)) {
                    std::error_code ec;
                    std::filesystem::remove(tb_path(t.look ? t.look : t.body, k), ec);
                    if (t.look)
                        std::filesystem::remove(tb_path(t.body, k), ec);
                    ++thrown;
                }
                tb_set_have(t.look ? t.look : t.body, k, 2);
                if (t.look)
                    tb_set_have(t.body, k, 2);
            }
            ++g_tb_gen;
            logf("ui2 B2: picture ask %u (group %d) thrown away - the camera went back on him before its frame was in hand (%d written, %zu pieces wait for a retake)", t.id,
                 t.group, thrown, t.items.size());
            continue;
        }
        int ok = 0, again = 0;
        for (size_t i = 0; i < t.items.size(); ++i) {
            const bool g = st == 1 && (mask >> i & 1u);
            // a rack square that came back black (its copy not drawn in that frame - 12-11 in game: the first group of a
            // bake, 1 to 3 of 5): taken again, twice at most, instead of the card keeping no picture
            if (!g && t.group) {
                const uint64_t rk = static_cast<uint64_t>(t.look ? t.look : t.body) << 32 | t.items[i].key;
                if (int& n = g_tb_again[rk]; n < 2) {
                    ++n, ++again;
                    tb_set_have(t.look ? t.look : t.body, t.items[i].key, 2);
                    continue;
                }
            }
            tb_mark(t, i, g);
            ok += g;
        }
        ++g_tb_gen;
        logf("ui2 B2: picture ask %u%s - %d of %zu written (frame after %.0f ms, all in %.0f ms; %s)%s", t.id, t.group ? (" (group " + std::to_string(t.group) + ")").c_str() : "",
             ok, t.items.size(), wait, total, wb, again ? (" - " + std::to_string(again) + " taken again (black in the frame)").c_str() : "");
    }
    g_tb_tix.erase(std::remove_if(g_tb_tix.begin(), g_tb_tix.end(), [](const TbTicket& t) { return t.done && g_now - t.t > 0.5; }), g_tb_tix.end());
}

// ---- THE RACK: copies of the one in the editor, side by side above it
struct TbPut {
    TbItem it;
    WdPut put;
    int st = 0;  // 1 asked of the game, 3 on, 4 read back on it (or seen_wait), -1 refused / failed
    double t_ask = 0, t_on = 0, t_seen = 0, t_check = 0;
    bool late = false;  // taken though the copy was not read back wearing it
};
struct TbCopy {
    int st = 0;  // 0 to be made, 1 asked of the game, 2 in the world (set up from its own script next), 3 standing, 9 not used (faces away)
    SpawnTask task;
    vise::NativeHandle h{};
    uintptr_t owner = 0, ptr = 0;
    double at = 0, shown_at = -1;
    bool vis = false, want_vis = true, dressed = false;
    float face = 0;
    std::deque<TbPut> q;  // its put-ons: the front one is on (or going on), the one behind is asked ahead
    double skin_at = -100;  // CRASH GUARD: when its last skin-layer piece went on
};
struct TbRack {
    bool want = false;   // wanted (set by the bake; the editor's close or another character lets it go)
    bool failed = false; // could not be made this visit: the one-copy way
    int n = 0;
    uint64_t model = 0;
    uint32_t who = 0;
    float c[3] = {}, face = 0, dir[2] = {};
    bool placed = false;
    std::vector<TbCopy> cp;
    int refused = 0;
    double t0 = 0, ask_at = 0;
    double skin_any_at = -100;  // CRASH GUARD: the last skin-layer put-on on any copy
    uint32_t skin_held = 0;     // CRASH GUARD: put-ons held back by it (for the log)
    uint32_t rehid = 0;         // copies found hidden by something else just before their picture (shown again)
    std::string env_last;
    std::vector<Item> base;  // what the editor's copy wears (read in its script): each copy wears it with its one piece
    double base_at = -10;
    uint32_t base_gen = 0;
    int said = 0;
} g_tbr;
bool tb_rack_way() { return g_tbt.n > 0 && !g_tbr.failed && !g_pe.on; }
// CRASH GUARD (g4q): the kinds the game paints into the body's skin (beard, brows, makeup, nails, chest hair)
bool tb_skin_kind(int k) { return k == 33 || k == 35 || k == 36 || k == 37 || k == 41; }
int tb_rack_standing()
{
    int n = 0;
    for (const TbCopy& c : g_tbr.cp)
        n += c.st == 3;
    return n;
}
void tb_rack_env()
{
    std::string v;
    char b[96];
    for (const TbCopy& c : g_tbr.cp)
        if (c.h.valid() && (c.st == 2 || c.st == 3 || c.st == 9)) {
            snprintf(b, sizeof b, "%llx %llx %llx %llx;", static_cast<unsigned long long>(c.h.lo), static_cast<unsigned long long>(c.h.hi),
                     static_cast<unsigned long long>(c.owner), static_cast<unsigned long long>(g_tbr.model));
            v += b;
        }
    if (v == g_tbr.env_last)
        return;
    g_tbr.env_last = v;
    SetEnvironmentVariableA("MODMEE_RACK_LIVE", v.empty() ? nullptr : v.c_str());
}
// a copy is let go of: deleted from inside its own game script by the editor's orphan loop (creator.inc cc_orphan_tick)
void tb_copy_go(TbCopy& c)
{
    for (TbPut& p : c.q)
        p.put.drop();
    c.q.clear();
    if (c.h.valid() && (c.st == 2 || c.st == 3 || c.st == 9))
        cc_orphan_add(c.h, c.owner, g_tbr.model, 0.0, true, c.ptr);
    if (c.ptr)
        doll_forget(c.ptr);
    c = TbCopy{};
}
struct TbGroup;
void tb_groups_clear(const char* why);
// every tick, after the orphan loop (creator.inc cc_tick)
// a line between two points meets something of the world (a roof, a wall, a tree): the rack's room check. -1 = no answer.
int tb_ray(const float a[3], const float b[3], float* at = nullptr)
{
    vise::NativeCall nc{};
    nc.push_vec3(vise::Vec3{a[0], a[1], a[2]});
    nc.push_vec3(vise::Vec3{b[0], b[1], b[2]});
    nc.push_i32(-1);
    nc.push_handle(player_ped());
    nc.push_i32(4);
    if (!call(0x5CE1AA79C886F927ULL, nc))  // START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE
        return -1;
    const int32_t shape = nc.return_i32();
    if (shape == 0)
        return -1;
    alignas(16) int64_t did = 0;
    alignas(16) float c[4] = {0, 0, 0, 0};
    alignas(16) float n[4] = {0, 0, 0, 0};
    alignas(16) uint64_t e[2] = {0, 0};
    vise::NativeCall r{};
    r.push_i32(shape);
    r.push_u64(reinterpret_cast<uint64_t>(&did));
    r.push_u64(reinterpret_cast<uint64_t>(c));
    r.push_u64(reinterpret_cast<uint64_t>(n));
    r.push_u64(reinterpret_cast<uint64_t>(e));
    r.push_bool(false);
    if (!call(0xAEF704E212175383ULL, r) || r.return_i32() != 2)  // GET_SHAPE_TEST_RESULT: 2 = ready
        return -1;
    if (at)
        at[0] = c[0], at[1] = c[1], at[2] = c[2];
    return static_cast<int32_t>(did) != 0 ? 1 : 0;
}
// The rack's room (owner 12-11: a card showed a wooden ceiling and wall and no one - the rack stood inside a building's
// upper floor 12 m above the editor's copy). The space the rack's pictures can show - along the line of copies, in front of
// and behind it, from below the feet to above the head - is crossed by rays; the first height with nothing in it is taken.
// Returns how many rays met something at the height taken (0 = clear); 'tries' the heights looked at.
int tb_rack_room(const vise::Vec3& p, const float dir[2], int n, float& up, int& tries, int& noans)
{
    const float base = g_tbt.up;
    const float cand[] = {base, base + 8.f, base + 20.f, base + 35.f, base + 60.f, base + 100.f};
    const float perp[2] = {dir[1], -dir[0]};
    const float half = 0.5f * static_cast<float>(std::max(1, n) - 1) * g_tbt.spacing + 1.2f;
    int best = 1 << 30;
    float best_up = base;
    tries = 0, noans = 0;
    for (float u : cand) {
        if (u > 200.f)
            break;
        ++tries;
        const float z = p.z + u;
        int hits = 0;
        for (float s = -half; s <= half + 0.01f && hits == 0; s += 1.0f)      // along the line of copies
            for (float t = -5.f; t <= 5.01f && hits == 0; t += 1.25f) {       // in front of it and behind it
                const float x = p.x + dir[0] * s + perp[0] * t, y = p.y + dir[1] * s + perp[1] * t;
                const float a[3] = {x, y, z + 2.2f}, b[3] = {x, y, z - 1.8f};
                const int r = tb_ray(a, b);
                noans += r < 0;
                hits += r > 0;
            }
        for (float t = -3.75f; t <= 3.76f && hits == 0; t += 1.25f)  // a wall between the vertical lines
            for (float dz : {-0.9f, 0.f, 1.0f}) {
                const float a[3] = {p.x - dir[0] * half + perp[0] * t, p.y - dir[1] * half + perp[1] * t, z + dz};
                const float b[3] = {p.x + dir[0] * half + perp[0] * t, p.y + dir[1] * half + perp[1] * t, z + dz};
                const int r = tb_ray(a, b);
                noans += r < 0;
                hits += r > 0;
            }
        if (hits < best)
            best = hits, best_up = u;
        if (hits == 0)
            break;
    }
    up = best_up;
    return best;
}
void tb_rack_tick()
{
    TbRack& R = g_tbr;
    static bool started = false;
    if (!started) {  // copies an earlier load of the mod left standing: deleted from their own scripts by the orphan loop
        started = true;
        char v[1024] = {};
        const DWORD n = GetEnvironmentVariableA("MODMEE_RACK_LIVE", v, sizeof v);
        int found = 0;
        if (n > 0 && n < sizeof v) {
            const char* s = v;
            unsigned long long lo = 0, hi = 0, ow = 0, mo = 0;
            int used = 0;
            while (found < 16 && sscanf(s, "%llx %llx %llx %llx;%n", &lo, &hi, &ow, &mo, &used) == 4 && used > 0) {
                vise::NativeHandle h{};
                h.lo = lo, h.hi = hi;
                cc_orphan_add(h, static_cast<uintptr_t>(ow), mo, 0.0, false);
                ++found;
                s += used;
                used = 0;
            }
        }
        SetEnvironmentVariableA("MODMEE_RACK_LIVE", nullptr);
        if (found) {
            cc_env_resync();
            logf("ui2 B2: %d picture-rack copy(ies) an earlier load of the mod made may still stand - each is deleted from inside its own game script", found);
        }
    }
    const CcDoll& d = g_doll;
    const bool keep = R.want && !R.failed && g_cc.open && d.st == CcDoll::On && d.h.valid() && (R.cp.empty() || (cc_doll_model_of(d) == R.model && d.who == R.who));
    if (!keep) {
        if (R.cp.empty())
            return;
        // let go of: a copy still on its way is waited for (it would come in and stand unseen for good)
        bool waiting = false;
        int gone = 0;
        for (TbCopy& c : R.cp) {
            if (c.st == 1) {
                vise::NativeHandle h{};
                const int r = spawn_poll(c.task, h, 15.0);
                if (r == 0) {
                    waiting = true;
                    continue;
                }
                if (r > 0 && exists(h))
                    c.h = h, c.owner = c.task.prog, c.st = 2, c.ptr = ped_ptr_by_handle(h);
                else
                    c.st = 0;
            }
            if (c.h.valid())
                ++gone;
            tb_copy_go(c);
        }
        if (gone) {
            cc_env_resync();
            logf("ui2 B2: picture rack - %d copies let go of (%s)", gone, !g_cc.open ? "the editor closed" : R.failed ? "it could not be made" : "another character or no rack wanted");
        }
        if (!waiting) {
            R.cp.clear();
            R.placed = false;
            R.base.clear();
            R.base_gen = 0;
        }
        tb_rack_env();
        tb_groups_clear("the rack went");
        return;
    }
    // where it stands: a line across the way the editor's copy faces, g_tbt.up m above it
    if (R.cp.empty()) {
        const uintptr_t dp = cc_doll_ptr();
        float face = 0;
        const vise::Vec3 p = coords_of(d.h);
        if (!dp || !tb_facing(dp, face) || (p.x == 0 && p.y == 0 && p.z == 0))
            return;
        R.n = std::clamp(g_tbt.n, 1, 8);
        R.model = cc_doll_model_of(d), R.who = d.who;
        R.face = face, R.dir[0] = -std::sin(face), R.dir[1] = std::cos(face);
        float up = g_tbt.up;
        int tries = 0, noans = 0;
        const int hits = tb_rack_room(p, R.dir, R.n, up, tries, noans);
        R.c[0] = p.x, R.c[1] = p.y, R.c[2] = p.z + up;
        R.cp.assign(static_cast<size_t>(R.n), TbCopy{});
        R.placed = true, R.refused = 0, R.t0 = g_now, R.ask_at = g_now, R.said = 0;
        logf("ui2 B2: picture rack - %d copies of model %016llx to stand %.1f m above the editor's copy, %.2f m apart; room: %s (%d height%s looked at%s)", R.n,
             static_cast<unsigned long long>(R.model), up, g_tbt.spacing, hits == 0 ? "nothing in the way" : "SOMETHING IN THE WAY at every height - the least crowded taken",
             tries, tries == 1 ? "" : "s", noans ? (", " + std::to_string(noans) + " rays without an answer").c_str() : "");
    }
    // made one at a time
    bool asking = false;
    for (size_t i = 0; i < R.cp.size(); ++i) {
        TbCopy& c = R.cp[i];
        if (c.st != 1)
            continue;
        asking = true;
        vise::NativeHandle h{};
        const int r = spawn_poll(c.task, h, 15.0);
        if (r == 0)
            break;
        if (r < 0 || !exists(h)) {
            ++R.refused;
            logf("ui2 B2: picture rack - copy %zu was refused or timed out (answer %d; %d refusals)", i, r, R.refused);
            c = TbCopy{};
            R.ask_at = g_now;
        } else {
            c.h = h, c.owner = c.task.prog, c.st = 2, c.at = g_now;
            c.ptr = ped_ptr_by_handle(h);
            if (c.ptr)
                g_editor_peds[c.ptr] = 0;  // the editor's own: never one of Lucia's copies in the world
            tb_rack_env();
        }
        asking = false;
        break;
    }
    if (R.refused >= 2 || (tb_rack_standing() == 0 && g_now - R.t0 > 20.0)) {
        R.failed = true;
        logf("ui2 B2: picture rack - %s: the pictures are taken one at a time on the editor's copy this visit",
             R.refused >= 2 ? "the game refused the copies twice" : "no copy stood after 20 s");
        return;
    }
    if (!asking)
        for (size_t i = 0; i < R.cp.size(); ++i) {
            TbCopy& c = R.cp[i];
            if (c.st != 0)
                continue;
            const float off = (static_cast<float>(i) - 0.5f * static_cast<float>(R.n - 1)) * g_tbt.spacing;
            const vise::Vec3 pos{R.c[0] + R.dir[0] * off, R.c[1] + R.dir[1] * off, R.c[2]};
            const std::string why = (prog_frequent() || g_now - R.ask_at > 2.0) ? spawn_ped(R.model, pos, 0.f, c.task) : std::string("waiting for a busy script");
            if (why.empty())
                c.st = 1, R.ask_at = g_now;
            break;
        }
    // in each copy's own script: set up, shown / hidden, its put-on, read back
    for (size_t i = 0; i < R.cp.size(); ++i) {
        TbCopy& c = R.cp[i];
        if ((c.st != 2 && c.st != 3) || !in_owner_script(c.owner))
            continue;
        if (!exists(c.h)) {
            logf("ui2 B2: picture rack - copy %zu disappeared", i);
            if (c.ptr)
                doll_forget(c.ptr);
            for (TbPut& p : c.q)
                p.put.drop();
            c = TbCopy{};
            tb_rack_env();
            continue;
        }
        if (c.st == 2) {
            ent_call(nat::FREEZE_ENTITY_POSITION, c.h, 1);
            ent_call(nat::SET_ENTITY_INVINCIBLE, c.h, 1);
            ent_call(nat::SET_ENTITY_COMPLETELY_DISABLE_COL, c.h, 0, 1);
            if (!c.ptr)
                c.ptr = ped_ptr_by_handle(c.h);
            if (c.ptr)
                g_editor_peds[c.ptr] = 0;
            float face = R.face;
            const bool read = c.ptr && tb_facing(c.ptr, face);
            c.face = face;
            const float off = std::fabs(std::remainder(face - R.face, 6.2831853f)) * 57.29578f;
            const vise::Vec3 at = coords_of(c.h);
            c.st = read && off <= 20.f ? 3 : 9;
            logf("ui2 B2: picture rack - copy %zu stands at %.1f %.1f %.1f after %.2f s, faces %.0f deg (the editor's copy %.0f)%s", i, at.x, at.y, at.z,
                 g_now - c.task.started, face * 57.29578f, R.face * 57.29578f, c.st == 9 ? " - NOT used: it does not face the same way" : "");
            continue;
        }
        const bool want_vis = c.dressed && c.want_vis;
        if (want_vis != c.vis) {
            ent_call(0x37B27ED0E86B4B03ULL, c.h, want_vis ? 1 : 0);  // SET_ENTITY_VISIBLE (a copy made this way arrives unseen)
            c.vis = want_vis;
            if (want_vis)
                c.shown_at = g_now;
        }
        if (c.q.empty())
            continue;
        TbPut& p = c.q.front();
        // CRASH GUARD (g4q, 12-11): the game died twice inside the rack, both times on skin-layer kinds (08:38 Nails, 09:30
        // Makeup: Larp "a host command list did not close - a command recorded into it was invalid"; 2 of 78 such groups,
        // 0 of ~1836 others). Makeup is almost never read back as on (taken after seen_wait), so the rack changed it on 3
        // copies every ~0.45 s while the game was still re-making their skin. Now: a skin-layer piece goes on a copy only
        // g_tbt.skin_gap s after its last one, and on one copy at a time (g_tbt.skin_any). A guard, not a proven fix.
        const bool skin = tb_skin_kind(p.it.kind);
        if (p.st == 1 && skin && request_loaded(p.put.req) &&
            (g_now - c.skin_at < g_tbt.skin_gap || g_now - R.skin_any_at < g_tbt.skin_any)) {
            ++R.skin_held;
            continue;
        }
        if (p.st == 1) {
            if (request_loaded(p.put.req)) {
                if (skin)
                    c.skin_at = R.skin_any_at = g_now;
                const bool ok = stream_apply(c.h,p.put.coll,p.put.req);
                p.put.drop();
                p.st = ok ? 3 : -1, p.t_on = g_now;
                if (ok && !c.dressed)
                    c.dressed = true;  // shown from the next tick on
            } else if (g_now - p.t_ask > g_tbt.piece_max) {
                p.put.drop();
                p.st = -1;
            }
        } else if (p.st == 3 && g_now - p.t_check >= 0.1) {
            p.t_check = g_now;
            if (contains(capture(c.h), p.it.key))
                p.st = 4, p.t_seen = g_now;
            else if (g_now - p.t_on >= g_tbt.seen_wait)
                p.st = 4, p.t_seen = g_now, p.late = true;
        }
    }
}
// what the editor's copy wears, read in its own script (not while a piece is only tried on: the rack wears the picked list)
void tb_rack_base()
{
    TbRack& R = g_tbr;
    const CcDoll& d = g_doll;
    if (d.st != CcDoll::On || !d.h.valid() || !in_owner_script(d.owner) || su_tryon_on() || su_load_step() != 4)
        return;
    if (!R.base.empty() && R.base_gen == g_wd_gen && g_now - R.base_at < 1.0)
        return;
    if (!R.base.empty() && R.base_gen == g_wd_gen && g_now - R.base_at < 5.0)
        return;  // (the same list: looked at again now and then)
    auto b = capture(d.h);
    if (b.empty())
        return;
    if (d.who != PERSCHAR_LUCIA)
        ol_refill(b);  // a look is on him: reading him back leaves some of its pieces out (the head among them)
    R.base = std::move(b), R.base_at = g_now, R.base_gen = g_wd_gen;
}

// ---- the groups: up to g_tbt.n pieces of one view, each on its own copy, photographed in one frame
struct TbMember {
    int copy = -1;
    TbItem it;
};
struct TbGroup {
    int no = 0;
    int view = 0, stride = 1;
    bool behind = false;
    std::vector<TbMember> m;
    double t_form = 0, t_ready = -1, t_cam = -1;
    uint32_t ticket = 0;
};
std::deque<TbGroup> g_tbg;  // [0] in front: its pieces are on (or going on); [1] the next one, asked meanwhile
int g_tbg_no = 0;
bool tb_in_flight(uint32_t key)
{
    for (const TbGroup& g : g_tbg)
        for (const TbMember& m : g.m)
            if (m.it.key == key)
                return true;
    return tb_in_flight_ticket(key);
}
void tb_groups_clear(const char* why)
{
    if (g_tbg.empty())
        return;
    size_t n = 0;
    for (const TbGroup& g : g_tbg)
        n += g.m.size();
    for (TbCopy& c : g_tbr.cp) {
        for (TbPut& p : c.q)
            p.put.drop();
        c.q.clear();
    }
    g_tbg.clear();
    logf("ui2 B2: %zu pieces on their way on the rack dropped (%s)", n, why);
}
int tb_stride(int view)
{
    const float S = 2.f * TB_RACK_MIN_M[std::clamp(view, 0, 4)] * g_tbt.margin;
    return std::max(1, static_cast<int>(std::ceil(S / (0.9f * std::max(0.3f, g_tbt.spacing)))));
}
// RACK FRAMING: the most copies of a view in one frame, each square still at least g_tbt.min_px pixels high
int tb_group_max(int view)
{
    const float th = std::tan(std::clamp(g_tbt.fov, 5.f, 90.f) * 0.5f * 0.0174532925f), tw = th * std::max(0.5f, g_ccui.aspect.load());
    const float S = 2.f * TB_RACK_MIN_M[std::clamp(view, 0, 4)] * g_tbt.margin;
    const int k = tb_stride(view), H = tb_wnd_h();
    int best = 1;
    for (int G = 2; G <= 8; ++G) {
        const float ext = static_cast<float>((G - 1) * k) * g_tbt.spacing + S;
        const float d = std::max(ext / (0.8f * 2.f * tw), S / (0.8f * 2.f * th));
        if (S / (2.f * d * th) * static_cast<float>(H) < static_cast<float>(g_tbt.min_px))
            break;
        best = G;
    }
    return best;
}
// one more group from the head of the queue (the next view's pieces on the copies with room)
bool tb_group_form(const std::vector<TbItem>& q)
{
    TbRack& R = g_tbr;
    if (R.base.empty() || g_tbg.size() >= static_cast<size_t>(1 + std::max(0, g_tbt.prefetch)))
        return false;
    const TbItem* head = nullptr;
    for (const TbItem& it : q)
        if (it.arg >= 0 && !tb_in_flight(it.key)) {
            head = &it;
            break;
        }
    if (!head)
        return false;
    TbGroup g;
    g.view = tb_view_for(head->kind, head->arg, g.behind);
    g.stride = tb_stride(g.view);
    const int gmax = tb_group_max(g.view);
    // the copies: every stride-th from the offset with the most room (the next group of a wide view uses the ones between)
    std::vector<int> best;
    int best_score = -1;
    for (int o = 0; o < g.stride; ++o) {
        std::vector<int> mem;
        int score = 0;
        for (int i = o; i < static_cast<int>(R.cp.size()) && static_cast<int>(mem.size()) < gmax; i += g.stride) {
            const TbCopy& c = R.cp[static_cast<size_t>(i)];
            if (c.st != 3 || c.q.size() >= 2)
                continue;
            mem.push_back(i);
            score += 10 - static_cast<int>(c.q.size()) * 3;
        }
        if (score > best_score)
            best_score = score, best = mem;
    }
    if (best.empty())
        return false;
    size_t mi = 0;
    for (const TbItem& it : q) {
        if (mi >= best.size())
            break;
        if (it.arg < 0 || tb_in_flight(it.key))
            continue;
        bool behind = false;
        if (tb_view_for(it.kind, it.arg, behind) != g.view || behind != g.behind)
            continue;
        // what the copy wears: the editor's copy's list, with this piece in its kind and what is worn over it off
        WearSet w;
        w.kinds[it.kind] = {wd_arg_item(it.arg)};
        for (int c : su_covers(it.kind))
            if (c != it.kind && wd_can_none(c))
                w.kinds[c].clear();
        TbPut p;
        p.it = it;
        std::string refused;
        if (!p.put.ask(wd_merge(R.base, w), &refused)) {
            logf("ui2 B2: picture of %s (%08x) not taken - the game refused its pieces (%s)", it.name.c_str(), it.key, refused.c_str());
            tb_set_have(g_tbl.cur ? g_tbl.cur : static_cast<uint32_t>(tb_body()), it.key, 3);
            if (g_tbl.cur && !it.retake)
                tb_set_have(static_cast<uint32_t>(tb_body()), it.key, 3);
            ++g_tb_failed;
            continue;
        }
        p.st = 1, p.t_ask = g_now;
        TbCopy& c = R.cp[static_cast<size_t>(best[mi])];
        c.q.push_back(std::move(p));
        g.m.push_back({best[mi], it});
        ++mi;
    }
    if (g.m.empty())
        return false;
    g.no = ++g_tbg_no, g.t_form = g_now;
    g_tbg.push_back(std::move(g));
    return true;
}
// the camera on the rack's front group (tb_cam_over writes it into the view each tick)
struct TbCamOver {
    bool on = false;
    float t[3] = {}, head = 0, pitch = 0, dist = 3.f, nearc = 0.05f, farc = 0;
    float ease0 = -1;
    int n = 0;
    float lx[8] = {}, ly[8] = {}, lz[8] = {};
    int group = 0;
    bool placed = false;
    uint32_t f0 = 0;
    double set_at = 0;
    double on_at = 0;  // when it came on the rack from the editor's own view (cam_first counts from here)
    // rel31: back on him (tb_cam_back) - when, the view's frame count then, and the slices' times this bake
    double back_at = -10;
    uint32_t back_f0 = 0;
    int slices = 0, caps = 0, cap_group = 0, cap_n = 0, said = 0;
    double away_sum = 0, away_max = 0;
} g_tbc;
bool tb_slicing() { return g_tbt.slice_ask > 0; }
void tb_cam_back(const char* why)  // the camera back on him (the editor's own view) from the next frame on
{
    TbCamOver& C = g_tbc;
    if (!C.on)
        return;
    const double away = g_now - C.on_at;
    C.on = false, C.placed = false;
    C.back_at = g_now, C.back_f0 = g_cv.frames.load();
    ++C.slices, C.away_sum += away, C.away_max = std::max(C.away_max, away);
    for (TbTicket& t : g_tb_tix)  // an ask whose frame is not in hand yet would get his view: thrown away (tb_poll_all)
        if (!t.done && !t.grabbed && t.group && !t.voided) {
            t.voided = true;
            logf("ui2 B2: picture ask %u (group %d) - its frame was not in hand when the camera went back on him (%s): thrown away", t.id, t.group, why);
        }
    if (C.said++ < 40)
        logf("ui2 B2: slice %d - the camera back on him (%s) after %.2f s on the rack", C.slices, why, away);
}
// VIEWCOVER (owner 12-11 14:32, "stop taking pictures from blocking the viewport"): before the camera leaves the
// editor's own view for the rack, a still frame of that view goes over the game's picture (thumbcap.cpp's cover window,
// click-through, under Modmee's own windows) and stays until the camera is back. view_cover=0: as before.
struct TbCover {
    int st = 0;  // 0 none, 1 asked (the camera waits), 2 up, -1 the camera went without one
    double t0 = 0;
} g_tbv;
struct VcHold {  // VIEWCOVER hold (viewcover.h, below)
    bool on = false, asked = false;  // held; its own cover asked (not the rack's)
    double t0 = 0, max = 2.5;
    std::string why;
    uint32_t vin = 0;  // the view's input count at the hold
} g_vch;
bool tb_cover_hold()  // true: the editor's view stays this tick (its cover is on its way)
{
    if (tb_capture_blocked() || !g_cfg.view_cover || g_tbv.st == 2 || g_tbv.st == -1)
        return false;
    static int said = 0;
    char why[160] = {};
    if (g_tbv.st == 0) {
        const HWND game = tb_game_wnd();
        const HWND below = g_cgw.catch_w ? g_cgw.catch_w : g_cc_wnd.load();
        g_tbv.t0 = g_now;
        if (g_vch.on && g_vch.asked)  // a hold's cover (viewcover.h) is coming or up: the rack goes under it
            ;
        else if (!game || !mm_tc_cover_begin(game, below, L"Taking card pictures - moves when you do", 0)) {
            mm_tc_cover_state(why, sizeof why, nullptr, nullptr, nullptr);
            if (said++ < 8)
                logf("ui2 B2: no view cover (%s) - the camera goes to the rack as before", game ? why : "no game window");
            g_tbv.st = -1;
            return false;
        }
        g_tbv.st = 1;
    }
    float ms = 0;
    int w = 0, h = 0;
    const int st = mm_tc_cover_state(why, sizeof why, &ms, &w, &h);
    if (st == 2) {
        if (said++ < 8)
            logf("ui2 B2: view cover up (%dx%d, %.0f ms after the ask) - the camera goes to the rack", w, h, ms);
        g_tbv.st = 2;
        return false;
    }
    if (st == -1 || g_now - g_tbv.t0 > 0.8) {
        if (said++ < 8)
            logf("ui2 B2: no view cover (%s) - the camera goes to the rack as before", st == -1 ? why : "not up within 0.8 s");
        mm_tc_cover_end();
        g_tbv.st = -1;
        return false;
    }
    return true;
}
void tb_cover_off()  // the camera is back on the editor's view (or the editor closed): the cover goes
{
    if (g_vch.on && (g_tbv.st == 1 || g_tbv.st == 2))
        g_vch.asked = true;  // a hold keeps it (viewcover.h): from now on the hold's cover
    else if (g_tbv.st != 0 && !g_vch.on)
        mm_tc_cover_end();
    g_tbv = TbCover{};
}
// ---- VIEWCOVER hold (viewcover.h; owner 12-11 14:52): the view stays still while a caller re-dresses the copy
void vc_end(const char* by)
{
    if (!g_vch.on)
        return;
    logf("view cover: held %.2f s (%s), released by %s", g_now - g_vch.t0, g_vch.why.c_str(), by);
    g_vch.on = false;
    if (g_tbv.st != 1 && g_tbv.st != 2)  // (the rack's cover stays while the camera is on the rack)
        mm_tc_cover_end();
}
void vc_hold(const char* why, double max_s)
{
    if (tb_capture_blocked() || !g_cfg.view_cover || !g_cc.open)
        return;
    const double cap = max_s > 0 ? std::min(max_s, 15.0) : 2.5;
    if (g_vch.on) {
        g_vch.why = why ? why : "";
        g_vch.max = std::max(g_vch.max, g_now - g_vch.t0 + cap);
        return;
    }
    g_vch = VcHold{};
    g_vch.on = true, g_vch.t0 = g_now, g_vch.max = cap, g_vch.why = why ? why : "";
    g_vch.vin = g_tb_view_in.load(std::memory_order_relaxed);
    if (g_tbv.st == 1 || g_tbv.st == 2)  // the rack's cover is coming or up (a still of the view from before the rack): shared
        return;
    const HWND game = tb_game_wnd();
    const HWND below = g_cgw.catch_w ? g_cgw.catch_w : g_cc_wnd.load();
    g_vch.asked = game && mm_tc_cover_begin(game, below, nullptr, 1);
    if (!g_vch.asked) {
        char w[160] = {};
        mm_tc_cover_state(w, sizeof w, nullptr, nullptr, nullptr);
        logf("view cover: no hold for %s (%s)", g_vch.why.c_str(), game ? w : "no game window");
        g_vch.on = false;
    }
}
void vc_release(const char* why)
{
    (void)why;
    vc_end("done");
}
bool vc_held() { return g_vch.on; }
void vc_tick()  // tb_tick, every tick
{
    if (!g_vch.on)
        return;
    if (tb_capture_blocked())
        return vc_end("FIX3 clean");
    if (!g_cc.open)
        return vc_end("close");
    if (g_tb_view_in.load(std::memory_order_relaxed) != g_vch.vin)
        return vc_end("input");
    if (g_now - g_vch.t0 >= g_vch.max)
        return vc_end("cap");
    char w[160] = {};
    if (g_vch.asked && g_tbv.st == 0 && mm_tc_cover_state(w, sizeof w, nullptr, nullptr, nullptr) == -1) {
        logf("view cover: no hold for %s (%s)", g_vch.why.c_str(), w);
        g_vch.on = false;
        mm_tc_cover_end();
    }
}
void cc_input_poll();
void tb_cam_over()  // creator.inc cc_cam_tick, just before the view goes on: the rack's framing over the editor's own
{
    if (g_tbc.on && tb_studio_only())
        tb_cam_back("camera kept on character");
    {  // rel31 (owner 12-11 16:30): any editor input - the camera is back on him in this very frame (tb_tick pauses the bake)
        static uint32_t seen = 0;
        cc_input_poll();
        const uint32_t ai = g_tb_any_in.load(std::memory_order_relaxed);
        if (ai != seen) {
            seen = ai;
            tb_cam_back("editor input");
        }
    }
    const bool hold = g_tbc.on && tb_cover_hold();  // VIEWCOVER: the editor's view until its cover is up
    if (hold)
        g_tbc.set_at = g_tbc.on_at = g_now, g_tbc.placed = false;
    else if (!g_tbc.on)
        tb_cover_off();  // (thumbcap's cover end waits for frames with his view before it hides the still)
    if (!g_tbc.on || hold) {
        if (g_tbc.ease0 >= 0) {
            g_cv.ease = g_tbc.ease0;
            g_tbc.ease0 = -1;
        }
        g_cvr.n.store(0, std::memory_order_relaxed);
        return;
    }
    if (g_tbc.ease0 < 0)
        g_tbc.ease0 = g_cv.ease.load();
    g_cv.ease = 1.f;
    g_cv.tx = g_tbc.t[0], g_cv.ty = g_tbc.t[1], g_cv.tz = g_tbc.t[2];
    g_cv.head = g_tbc.head, g_cv.pitch = g_tbc.pitch, g_cv.dist = g_tbc.dist;
    g_cv.fov = std::clamp(g_tbt.fov, 5.f, 90.f);
    g_cv.side = 0.f, g_cv.nearc = g_tbc.nearc, g_cv.farc = g_tbc.farc;
    const int n = std::clamp(g_tbc.n, 0, 8);
    for (int i = 0; i < n; ++i)
        g_cvr.x[i].store(g_tbc.lx[i]), g_cvr.y[i].store(g_tbc.ly[i]), g_cvr.z[i].store(g_tbc.lz[i]);
    g_cvr.range.store(g_tbt.lamp_range), g_cvr.k.store(g_tbt.lamp_k);
    g_cvr.n.store(n, std::memory_order_relaxed);
}
// the framing of a group: false when its copies' bones cannot be read
bool tb_group_frame(const TbGroup& g)
{
    if (tb_studio_only())
        return false;
    std::vector<std::array<float, 3>> cs;
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    for (const TbMember& m : g.m) {
        std::vector<std::array<float, 3>> bs;
        if (!tb_bones(g_tbr.cp[static_cast<size_t>(m.copy)].ptr, g.view, bs))
            return false;
        float a[3] = {1e9f, 1e9f, 1e9f}, b[3] = {-1e9f, -1e9f, -1e9f};
        for (const auto& p : bs)
            for (int i = 0; i < 3; ++i)
                a[i] = std::min(a[i], p[i]), b[i] = std::max(b[i], p[i]);
        cs.push_back({0.5f * (a[0] + b[0]), 0.5f * (a[1] + b[1]), 0.5f * (a[2] + b[2])});
        for (int i = 0; i < 3; ++i)
            lo[i] = std::min(lo[i], cs.back()[i]), hi[i] = std::max(hi[i], cs.back()[i]);
    }
    const int v = std::clamp(g.view, 0, 4);
    const float S = 2.f * TB_RACK_MIN_M[v] * g_tbt.margin;
    const float h = g_tbr.cp[static_cast<size_t>(g.m.front().copy)].face + (g.behind ? 3.1415927f : 0.f);
    const float p = TB_RACK_PITCH[v] * 0.0174532925f;
    const float r[2] = {-std::sin(h), std::cos(h)};  // the picture's right, along the rack
    float s0 = 1e9f, s1 = -1e9f;
    float t[3] = {0, 0, 0};
    for (const auto& c : cs)
        for (int i = 0; i < 3; ++i)
            t[i] += c[i] / static_cast<float>(cs.size());
    for (const auto& c : cs) {
        const float s = (c[0] - t[0]) * r[0] + (c[1] - t[1]) * r[1];
        s0 = std::min(s0, s), s1 = std::max(s1, s);
    }
    const float th = std::tan(std::clamp(g_tbt.fov, 5.f, 90.f) * 0.5f * 0.0174532925f), tw = th * std::max(0.5f, g_ccui.aspect.load());
    const float wid = (s1 - s0) + S, tall = (hi[2] - lo[2]) + S;
    const float d = std::max({wid / (0.8f * 2.f * tw), tall / (0.8f * 2.f * th), 1.2f});
    TbCamOver& C = g_tbc;
    C.t[0] = t[0], C.t[1] = t[1], C.t[2] = t[2];
    C.head = h, C.pitch = p, C.dist = d;
    C.nearc = g_ccam_near > 0 ? std::max(0.05f, d - std::max(g_ccam_near, 0.5f * S + 0.3f)) : 0.05f;
    C.farc = g_ccam_far > 0 ? d + g_ccam_far : 0.f;
    C.n = std::min(static_cast<int>(cs.size()), 8);
    for (int i = 0; i < C.n; ++i)
        C.lx[i] = cs[static_cast<size_t>(i)][0], C.ly[i] = cs[static_cast<size_t>(i)][1], C.lz[i] = cs[static_cast<size_t>(i)][2];
    C.group = g.no, C.placed = false, C.set_at = g_now;
    if (!C.on)
        C.on_at = g_now;
    C.on = true;
    return true;
}
// READINESS (rack): the camera stands where the framing put it, and cam_frames pictures were drawn there
bool tb_cam_ready()
{
    TbCamOver& C = g_tbc;
    if (!C.on)
        return false;
    vise::NativeCall c1{};
    if (!C.placed && call(0x13D4BE90ACAD1FDAULL, c1)) {
        const vise::Vec3 at = c1.return_vec3();
        const float o[3] = {std::cos(C.pitch) * std::cos(C.head), std::cos(C.pitch) * std::sin(C.head), std::sin(C.pitch)};
        const float e[3] = {C.t[0] + o[0] * C.dist - at.x, C.t[1] + o[1] * C.dist - at.y, C.t[2] + o[2] * C.dist - at.z};
        if (e[0] * e[0] + e[1] * e[1] + e[2] * e[2] < 0.25f * 0.25f)
            C.placed = true, C.f0 = g_cv.frames.load();
    }
    const bool settled = g_now - C.on_at >= (tb_slicing() ? g_tbt.slice_settle : g_tbt.cam_first);  // the view has the rack's light (the first group of a bake)
    if (C.placed)
        return settled && g_cv.frames.load() - C.f0 >= static_cast<uint32_t>(std::max(1, g_tbt.cam_frames));
    if (g_now - C.set_at > g_tbt.cam_max) {
        static int said = 0;
        if (said++ < 5)
            logf("ui2 B2: the camera did not stand where it was asked within %.1f s - the picture is taken all the same", g_tbt.cam_max);
        C.placed = true, C.f0 = g_cv.frames.load() - static_cast<uint32_t>(g_tbt.cam_frames);
        return settled;
    }
    return false;
}

// ---- the bake: on while the curtain is up
struct TbBake {
    bool on = false;
    int mode = 0;          // 1 one piece at a time on the editor's copy, 2 the rack
    bool all = false;
    std::string kind_name;
    int body = 0;
    uint32_t owner = 0;
    bool cross = false, pe = false;
    WearSet saved;         // the exact list before the bake (one-copy way): back in one write at the end
    bool changed = false;  // the list was touched by the bake
    bool pe_dirty = false, subj_changed = false;
    std::string note;
    CcCam cam;             // the camera before the bake
    bool behind = false, cam_moved = false;
    std::vector<TbItem> pre;  // taken on the editor's copy first (portraits)
    bool pre_only = false;    // a saved character's portrait: nothing after it
    // one piece at a time
    TbItem one;
    int phase = 0;  // 0 the next one, 1 waiting until it is ready, 2 its picture on its way
    double t = 0, ready_since = -1, seen_at = -1, cam_at = -10, check_at = 0, t_on = 0;
    int view = -1;
    uint32_t ticket = 0;
    bool from_pre = false;
    WearSet ours;          // the list as the bake left it (a change by anything else is noticed)
    // counts
    double t0 = 0;
    int taken0 = 0, failed0 = 0, done = 0;
    // TIMING (r301): the piece cards on the screen that had no picture when it began (-1: not counted yet), how many
    // cards were on the screen, since when they were missing; one TIMING line per bake (all have one, or at its end)
    int vis0 = -1, vis_cards = 0, vis_left = 0;
    uint32_t vis_left_keys[6] = {};  // the last tick's cards on the screen still without a picture (the first 6)
    double vis_need_at = -1;
    bool timed = false;
    std::string what;
} g_tb;
std::vector<std::pair<WdPut, uint32_t>> g_tb_pref;  // PREFETCH (one-copy way): the next pieces asked of the game ahead
double g_tb_pref_at = 0;
bool tb_busy() { return g_tb.on; }
// the story character's file gets the list from before the bake (creator.inc su_wear_for_file), never a piece only baked
const WearSet* tb_file_set()
{
    return g_tb.on && g_tb.changed && !g_tb.pe && !g_pe.on && g_tb.owner == g_cc_who && g_tb.cross == g_wear_cross ? &g_tb.saved : nullptr;
}
bool tb_same_owner() { return g_tb.pe == g_pe.on && g_tb.owner == su_set_owner() && (g_pe.on || g_tb.cross == g_wear_cross); }
double g_tb_pause_at = -10;   // the last pause (a click on a row, Esc, a try-on given back)
double g_tb_any_at = -10;     // rel31: the last editor input of any kind (creator.inc g_tb_any_in)
double g_tb_esc_at = -10;
bool g_tb_off = false;
bool g_tb_all = false;
double g_tb_sup_since = -1;   // since when a piece is tried on
double tb_idle()
{
    LASTINPUTINFO li{sizeof li};
    return GetLastInputInfo(&li) ? static_cast<double>(GetTickCount() - li.dwTime) / 1000.0 : 0.0;
}
bool tb_set_same(const WearSet& a, const WearSet& b)
{
    auto same = [](const std::map<int, std::vector<Item>>& x, const std::map<int, std::vector<Item>>& y) {
        if (x.size() != y.size())
            return false;
        for (auto i = x.begin(), j = y.begin(); i != x.end(); ++i, ++j)
            if (i->first != j->first || i->second != j->second)
                return false;
        return true;
    };
    return a.tattoo_off == b.tattoo_off && same(a.kinds, b.kinds) && same(a.was, b.was);
}
// TIMING (r301): the piece cards on the screen now and how many of them still miss their picture (tb_need 1: none for
// this look or body; an older look's picture shows meanwhile and does not count). The old count read the queue's band
// 0 (rebuilt only on a change or every 2 s) and logged only when it reached 0 while the bake ran: in game 12-11 (rack, Tops,
// 75 pictures, then the editor closed) it never came, cause not pinned down. Now the cards' own state is read each tick,
// and the bake's end logs the line when it did not come before (with the cards still without a picture).
struct TbVis {
    int cards = 0, missing = 0;
    uint32_t left[6] = {};
    bool known = false;  // the page's rows on the screen are known (shopui's visible range is for these rows)
};
TbVis tb_vis(const CcView& v);
double g_tb_vis_need_at = -1;  // since when cards on the screen miss pictures (-1: none miss)
void tb_timing_line(const char* how)
{
    TbBake& b = g_tb;
    if (b.timed || b.pre_only)
        return;
    b.timed = true;
    const double secs = g_now - b.t0;
    const int took = g_tb_taken - b.taken0;
    char each[48] = "";
    if (took > 0)
        snprintf(each, sizeof each, " = %d ms each", static_cast<int>(secs * 1000.0 / took));
    char way[48] = "one at a time";
    if (b.mode == 2)
        snprintf(way, sizeof way, "rack of %d copies", g_tbr.n);
    if (b.vis0 < 0)
        logf("ui2 B2: TIMING %s - the cards on the screen were not counted (no clothes cards on the screen); %d pictures in %.2f s%s (%s)", how, took, secs, each, way);
    else if (b.vis0 == 0)
        logf("ui2 B2: TIMING %s - none of the %d cards on the screen was missing a picture when this bake began; %d pictures in %.2f s%s (%s)", how, b.vis_cards, took, secs,
             each, way);
    else
        logf("ui2 B2: TIMING %s - %d of the %d cards on the screen were missing a picture: %.2f s after the bake began, %.2f s after they were first missing; %d pictures taken "
             "by then%s (%s)",
             how, b.vis0, b.vis_cards, secs, b.vis_need_at >= 0 ? g_now - b.vis_need_at : secs, took, each, way);
}
// the end of a bake (or a pause): the exact list back in one write (one-copy way), the camera as it was. The rack stays
// (and keeps its next pieces on their way); the bake goes on by itself after a pause (tb_tick).
void tb_stop(const char* why)
{
    if (!g_tb.on)
        return;
    TbBake& b = g_tb;
    b.on = false;
    g_tb_pause_at = g_now;
    g_wd_bake_saved = nullptr;  // rv7e (wear_ui.inc): the set from before the bake is the set again (just below)
    tb_cam_back(why);           // the editor's own view again (tb_cam_over)
    const bool same = tb_same_owner();
    const bool outside = b.changed && same && !tb_set_same(wd_cur(), b.ours);  // changed meanwhile by something else
    if (b.changed && same && !outside) {
        wd_cur() = b.saved;
        ++g_wd_gen;
        cc_touch();
        if (!g_pe.on) {
            wd_cancel_preview();
            g_wd_changed_in_subj = b.subj_changed;  // looked at, given back: no change of the visit
        } else
            g_pe.dirty = b.pe_dirty;
    }
    g_cc_note = b.note;
    if (b.cam_moved) {
        g_ccam = b.cam;
        g_ccam_behind = b.behind;
    }
    for (auto& [p, k] : g_tb_pref)
        p.drop();
    g_tb_pref.clear();
    ++g_tb_gen;
    if (!b.timed && !b.pre_only) {
        char how[200];
        if (b.vis0 > 0) {
            int n = snprintf(how, sizeof how, "the bake stopped (%s) with %d cards on the screen still without a picture:", why, b.vis_left);
            for (int i = 0; i < std::min(b.vis_left, 6) && n > 0 && n < static_cast<int>(sizeof how) - 10; ++i)
                n += snprintf(how + n, sizeof how - static_cast<size_t>(n), " %08x", b.vis_left_keys[i]);
        } else
            snprintf(how, sizeof how, "the bake stopped (%s)", why);
        tb_timing_line(how);
    }
    const double secs = g_now - b.t0;
    const int took = g_tb_taken - b.taken0;
    logf("ui2 B2: pictures (%s) %s (%s): %d taken, %d not, in %.1f s%s%s", b.mode == 2 ? "rack" : "one at a time", b.pre_only ? "portrait" : "bake", why, took,
         g_tb_failed - b.failed0, secs, took > 0 ? (" = " + std::to_string(static_cast<int>(secs * 1000.0 / took)) + " ms each").c_str() : "",
         b.changed ? (outside ? "; the list was changed meanwhile by something else - kept as it is" : same ? "; the list that was on is back" : "; another character now - nothing given back") : "");
    if (g_tbc.slices > 0)
        logf("ui2 B2: slices this bake: %d, on the rack %.2f s on average, %.2f s at most; %d times back before the picture (slice_ask %.2f s)", g_tbc.slices,
             g_tbc.away_sum / g_tbc.slices, g_tbc.away_max, g_tbc.caps, g_tbt.slice_ask);
    g_tbc.slices = g_tbc.caps = 0, g_tbc.away_sum = g_tbc.away_max = 0;
    b.pre.clear();
    b.ticket = 0;
}
bool tb_begin(int mode, std::vector<TbItem> pre, bool pre_only, const char* why)
{
    if (tb_studio_only())  // only offscreen work may borrow a copy, never the player camera
        return false;
    if (g_tb.on || !g_cc.open || g_cc.cmp)
        return false;
    if (mode == 1 || !pre.empty())
        su_prev_back("taking pictures");  // the editor's copy is dressed: a try-on ends first (its list back)
    TbBake b;
    b.on = true, b.mode = mode, b.all = g_tb_all;
    b.body = tb_body();
    b.owner = su_set_owner(), b.cross = g_wear_cross, b.pe = g_pe.on;
    b.saved = wd_cur();
    b.pe_dirty = g_pe.dirty, b.subj_changed = g_wd_changed_in_subj;
    b.note = g_cc_note;
    b.cam = g_ccam, b.behind = g_ccam_behind;
    b.pre = std::move(pre), b.pre_only = pre_only;
    b.t0 = g_now, b.taken0 = g_tb_taken, b.failed0 = g_tb_failed;
    b.vis_need_at = g_tb_vis_need_at;
    const int k = cc_is_wd(g_cc.page) ? g_wd_sel[cc_wd_index(g_cc.page)] : -1;
    b.kind_name = pre_only ? "portrait" : g_tb_all ? "every kind" : k >= 0 && k < WD_N ? WD_SHORT[k] : "this page";
    g_tb = std::move(b);
    logf("ui2 B2: pictures (%s) begin for %s (%ls, look %08x): %s", tb_studio_only() ? "offscreen" : mode == 2 ? "rack" : "one at a time",
         wd_who().c_str(), su_tb_folder(g_tb.body), g_tbl.cur, why);
    return true;
}
// the camera to the view a picture is taken in (one-copy way; the end puts the player's view back)
void tb_cam(int view, bool behind)
{
    if (tb_studio_only())
        return;
    if (g_ccam.view == view && std::fabs(std::remainder(g_ccam.head - (behind ? 0.f : 180.f), 360.f)) < 25.f && std::fabs(g_ccam.lift) < 0.01f)
        return;
    cc_cam_view(view);
    if (behind)
        g_ccam.head = 0.f;
    g_tb.cam_moved = true;
    g_tb.cam_at = g_now;
}
bool tb_cam_front(bool behind)
{
    const float d = std::fabs(std::remainder(g_ccam.head - (behind ? 0.f : 180.f), 360.f));
    return d < 25.f;
}

// ---- the queue: VISIBLE FIRST
std::vector<TbItem> g_tbq;
struct TbQKey {
    std::string page;
    int vis_gen = -1, rows = -1;
    uint32_t gen = 0, look = 0;
    bool idle = false, all = false;
    double at = -10;
    int selected = -1;
} g_tbq_k;
std::string tb_page_id()
{
    const int k = cc_is_wd(g_cc.page) ? g_wd_sel[cc_wd_index(g_cc.page)] : -1;
    return std::to_string(g_cc.page) + "/" + std::to_string(k) + "/" + std::to_string(tb_body()) + "/" + std::to_string(su_set_owner()) + (g_wear_cross ? "x" : "") +
           "/" + g_cc.search;
}
// 0 nothing to take, 1 missing, 2 an older look's picture only
int tb_need(uint32_t key, int kind)
{
    if (g_ed_cards && !g_ed_card_keys.count(key)) return 0;  // LinkoArts (fork)
    if (!key || tb_no_pictures(kind) || tb_own_colour(kind) || g_wd_copy_skip.has(key))
        return 0;
    const uint32_t body = static_cast<uint32_t>(tb_body());
    if (g_cfg.stock_cards == 2 && su_stock_has(body,key))
        return 0;
    const int bh = tb_have(body, key);
    if (!g_tbl.cur)
        return bh == 2 ? 1 : 0;
    const int lh = tb_have(g_tbl.cur, key);
    if (lh != 2)
        return 0;
    return bh == 1 ? 2 : bh == 3 ? 0 : 1;
}
TbVis tb_vis(const CcView& v)
{
    TbVis t;
    if (!g_cc.open || !cc_is_wd(g_cc.page))
        return t;
    const int lo = g_su_vis.lo.load(), hi = g_su_vis.hi.load();
    if (g_su_vis.n.load() != static_cast<int>(v.rows.size()) || lo < 0 || hi < lo)
        return t;
    t.known = true;
    std::unordered_set<uint32_t> seen;
    for (int i = lo; i <= hi && i < static_cast<int>(v.rows.size()); ++i) {
        const CcRow& r = v.rows[static_cast<size_t>(i)];
        if (r.act != A_WD_PIECE || !r.key || !wd_arg_ok(r.arg) || !seen.insert(r.key).second)
            continue;
        ++t.cards;
        if (tb_need(r.key, wd_arg_kind(r.arg)) == 1) {
            if (t.missing < 6)
                t.left[t.missing] = r.key;
            ++t.missing;
        }
    }
    return t;
}
void tb_kind_items(int k, int sex, double band, std::vector<TbItem>& out, size_t cap, bool retakes)
{
    if (tb_no_pictures(k) || tb_own_colour(k))
        return;
    auto add = [&](int arg, uint32_t key) {
        const int nd = tb_need(key, k);
        if (!nd || (nd == 2 && !retakes))
            return;
        TbItem it{arg, key, k, wd_arg_label(arg), band + (nd == 2 ? 10e6 : 0) + static_cast<double>(out.size()), nd == 2};
        out.push_back(std::move(it));
    };
    for (uint16_t i : wd_kind_list(k)) {
        if (out.size() >= cap)
            return;
        const wd::Piece& p = wd::PIECES[i];
        if ((k == 19 || wd_fits(p, sex)) && wd_usable(p))
            add(static_cast<int>(i), p.h);
    }
    if (static_cast<size_t>(k) < g_wd_extra_kind.size())
        for (uint32_t xi : g_wd_extra_kind[static_cast<size_t>(k)]) {
            if (out.size() >= cap)
                return;
            const WdExtra& x = g_wd_extra[xi];
            if (!x.stock && !x.back && (k == 19 || wd_fits_sex(x.sex, sex)))
                add(WD_XARG + static_cast<int>(xi), x.h);
        }
}
bool tb_stock_page(const CcView& v)
{
    if (g_cfg.stock_cards != 2 || !cc_is_wd(g_cc.page) || !g_stock.load()) return false;
    const int body = tb_body();
    return std::any_of(v.rows.begin(), v.rows.end(), [&](const CcRow& r) {
        return r.act == A_WD_PIECE && r.key && su_stock_has(body,r.key);
    });
}
void tb_queue(const CcView& v)
{
    if(tb_capture_blocked()){
        g_tbq.clear();
        g_tbq_k={}; // re-enabling pictures must reconsider the visible page immediately
        return;
    }
    const std::string pid = tb_page_id();
    const int vg = g_su_vis.gen.load(std::memory_order_relaxed);
    const bool idle = tb_idle() >= g_tbt.retake_idle;
    TbQKey& K = g_tbq_k;
    const int selected = g_cfg.stock_cards == 2 ? v.sel : -1;
    if (K.page == pid && K.vis_gen == vg && K.selected == selected && K.rows == static_cast<int>(v.rows.size()) && K.gen == g_tb_gen && K.look == g_tbl.cur && K.idle == idle &&
        K.all == g_tb_all && g_now - K.at < 2.0)
        return;
    K = TbQKey{pid, vg, static_cast<int>(v.rows.size()), g_tb_gen, g_tbl.cur, idle, g_tb_all, g_now, selected};
    g_tbq.clear();
    if (!g_cc.open || g_su_thumb_dir.empty() || !g_tbl.cur)
        return;
    const bool wd = cc_is_wd(g_cc.page);
    const int pi = wd ? cc_wd_index(g_cc.page) : -1, sel = wd ? g_wd_sel[pi] : -1;
    if (wd && hc_wheel_only(sel) && !g_tb_all)
        return;  // the colour wheel's page: nothing to show pictures of, and the copy stays in view
    // the page's cards: on the screen, near, the rest, the other styles
    if (wd) {
        int lo = g_su_vis.lo.load(), hi = g_su_vis.hi.load();
        if (g_su_vis.n.load() != static_cast<int>(v.rows.size()) || lo < 0)
            lo = hi = std::clamp(v.sel, 0, std::max(0, static_cast<int>(v.rows.size()) - 1));
        // head cards' numbers, and the visible ones'
        std::vector<int> head(v.rows.size(), -1);
        int nh = 0, hlo = 1 << 30, hhi = -1;
        for (size_t i = 0; i < v.rows.size(); ++i) {
            const CcRow& r = v.rows[i];
            if (r.kind == 6 && (r.pic == 50 || r.pic == 52)) {
                head[i] = nh++;
                if (static_cast<int>(i) >= lo && static_cast<int>(i) <= hi)
                    hlo = std::min(hlo, head[i]), hhi = std::max(hhi, head[i]);
            }
        }
        if (hhi < 0)
            hlo = hhi = 0;
        const int near_n = std::max(0, g_tbt.near_lines) * SU_GRID_COLS;
        std::unordered_set<uint32_t> seen;
        // GUESS: an unseen missing piece must not start a rack while browsing pictured stock.
        // Manual "all" remains exhaustive. A visible import keeps the normal capture path.
        const bool visible_only = !g_tb_all && tb_stock_page(v);
        int last_head = 0;
        for (size_t i = 0; i < v.rows.size(); ++i) {
            const CcRow& r = v.rows[i];
            if (head[i] >= 0)
                last_head = head[i];
            if (visible_only) {
                const int row = static_cast<int>(i);
                if (row < lo || row > hi) continue;
                const int first = su_card_head(v,row);
                if (su_card_shown(v,first,su_card_end(v,first)) != row) continue;
            }
            if (r.act != A_WD_PIECE || !r.key || !wd_arg_ok(r.arg) || !seen.insert(r.key).second)
                continue;
            const int k = wd_arg_kind(r.arg), nd = tb_need(r.key, k);
            if (!nd || (nd == 2 && !idle))
                continue;
            const int j = head[i] >= 0 ? head[i] : last_head;
            const int dist = j < hlo ? hlo - j : j > hhi ? j - hhi : 0;
            double band = r.pic == 51 ? 3 : dist == 0 ? 0 : dist <= near_n ? 1 : 2;
            const double pri = (nd == 2 ? 10 : 0) * 1e6 + band * 1e6 + (band == 0 ? j : dist * 2 + (j < hlo ? 1 : 0));
            g_tbq.push_back({r.arg, r.key, k, r.text + (r.var.empty() || r.pic == 51 ? "" : " " + r.var), pri, nd == 2});
        }
    }
    // the neighbouring kinds (the page's other kinds by their distance on the strip, then the pages either side): only
    const bool page_left = std::any_of(g_tbq.begin(), g_tbq.end(), [](const TbItem& i) { return !i.retake; });
    // Never start a background rack for another category over a stock page.
    if ((idle && !page_left && wd && !tb_stock_page(v)) || g_tb_all) {
        const int sex = wd_ui_sex();
        std::vector<int> ks;
        auto push = [&](int k) {
            if (k != sel && std::find(ks.begin(), ks.end(), k) == ks.end())
                ks.push_back(k);
        };
        if (wd) {
            const auto mine = wd_page_kinds(pi, sex);
            const int at = static_cast<int>(std::find(mine.begin(), mine.end(), sel) - mine.begin());
            for (int dd = 1; dd < static_cast<int>(mine.size()); ++dd)
                for (int s : {at + dd, at - dd})
                    if (s >= 0 && s < static_cast<int>(mine.size()))
                        push(mine[static_cast<size_t>(s)]);
            for (int dp : {1, -1})
                if (pi + dp >= 0 && pi + dp < WD_NPAGES)
                    for (int k : wd_page_kinds(pi + dp, sex))
                        push(k);
        }
        if (g_tb_all)
            for (int p = 0; p < WD_NPAGES; ++p)
                for (int k : wd_page_kinds(p, sex))
                    push(k);
        double band = 4e6;
        for (int k : ks) {
            const size_t before = g_tbq.size();
            tb_kind_items(k, sex, band, g_tbq, before + 400, idle);
            band += 1e4;
            if (g_tbq.size() - before >= 48 && !g_tb_all)
                break;  // enough for now (the queue is built again as it goes)
            if (g_tbq.size() > 4000)
                break;
        }
    }
    std::stable_sort(g_tbq.begin(), g_tbq.end(), [](const TbItem& a, const TbItem& b) { return a.pri < b.pri; });
}

// ---- outside the bake: a tried-on piece and the face view (on the editor's copy)
struct TbWatch {
    uint32_t key = 0;
    double ready_since = -1;
    int view = -1;
    float head = 0;
    uint32_t ticket = 0;
} g_tb_w;
bool tb_shoot_one(const TbItem& it, int view, uint32_t look, uint32_t body, uint32_t& ticket)
{
    TbProj P;
    float cx = 0, cy = 0, half = 0;
    std::string why = "the camera could not be read";
    if (!tb_proj(P) || !tb_frame_on(P, cc_doll_ptr(), view, 0, 0, cx, cy, half, why)) {
        logf("ui2 B2: picture of %s (%08x) not taken - %s", it.name.c_str(), it.key, why.c_str());
        if (look)
            tb_set_have(look, it.key, 3);
        else
            tb_set_have(body, it.key, 3);
        ++g_tb_failed;
        return false;
    }
    ticket = tb_ask({it}, {cx}, {cy}, {half}, look, body, 0);
    if (!ticket)
        return false;
    logf("ui2 B2: taking the picture of %s (%08x, view %d) on the editor's copy - square at %.3f %.3f, half %.3f of the height", it.name.c_str(), it.key, view, cx, cy, half);
    return true;
}
void tb_watch(const CcView& v)
{
    if (tb_capture_blocked()) {
        g_tb_w = TbWatch{};
        return;
    }
    if (tb_studio_only() && (g_sul.on || vc_held() || g_now - g_tb_any_at < 0.25))
        return;
    if (g_tb_w.ticket && !tb_grabbed(g_tb_w.ticket))
        return;
    g_tb_w.ticket = 0;
    if (!g_cc.open || g_cc.cmp || g_su_thumb_dir.empty() || g_tbc.on) {
        g_tb_w = TbWatch{};
        return;
    }
    int arg = -1;
    if (su_tryon_on() && g_sup.piece >= 0)
        arg = g_sup.piece;
    else if (v.sel >= 0 && v.sel < static_cast<int>(v.rows.size()) && v.rows[v.sel].act == A_WD_PIECE && v.rows[v.sel].on)
        arg = v.rows[v.sel].arg;
    TbItem it;
    uint32_t look = 0, body = 0;
    int view = -1;
    bool behind = false;
    if (arg >= 0 && wd_arg_ok(arg) && g_tbl.cur && !(wd_arg_extra(arg) && g_wd_extra[arg - WD_XARG].stock)) {
        const int k = wd_arg_kind(arg);
        const uint32_t h = wd_arg_item(arg).h;
        const WearSet& w = wd_cur();
        if (tb_need(h, k) && ((w.has(k) && wd_marked(w.kinds.at(k), wd_arg_item(arg))) || (!w.has(k) && wd_marked(wd_worn_in(g_wd_seen, k), wd_arg_item(arg))))) {
            it = TbItem{arg, h, k, wd_arg_label(arg)};
            look = g_tbl.cur, body = static_cast<uint32_t>(tb_body());
            view = tb_view_for(k, arg, behind);
        }
    }
    if (!it.key && !tb_stock_page(v) && g_ccam.view == 0 && tb_who_key() && tb_have(SU_TB_PORTRAIT, tb_who_key()) == 2)
        it = TbItem{-1, tb_who_key(), -1, wd_who() + "'s portrait"}, look = 0, body = SU_TB_PORTRAIT, view = 0;
    if (!it.key || g_ccam.view != view || !tb_cam_front(behind) || std::fabs(g_ccam.lift) > 0.01f || !tb_ready()) {
        g_tb_w = TbWatch{};
        return;
    }
    if (g_tb_w.key != it.key || g_tb_w.view != g_ccam.view || std::fabs(g_tb_w.head - g_ccam.head) > 0.5f)  // (a new view: the camera glides there first)
        g_tb_w = TbWatch{it.key, g_now, g_ccam.view, g_ccam.head};
    if (g_now - g_tb_w.ready_since < g_tbt.cam_settle * 0.5 + 0.4)
        return;
    if (it.arg >= 0) {
        if (tb_in_flight(it.key) || !in_owner_script(g_doll.owner))
            return;
        if (!contains(capture(g_doll.h), it.key)) {
            g_tb_w.ready_since = g_now;  // avoid a read every tick when the preview isn't dressed yet
            return;
        }
    }
    uint32_t t = 0;
    tb_shoot_one(it, view, look, body, t);
    g_tb_w = TbWatch{};
    g_tb_w.ticket = t;
}

// ---- the bake's steps
void tb_pref_tick()  // PREFETCH (one-copy way): the next pieces of the queue asked of the game, so they are in memory when their turn comes
{
    for (auto it = g_tb_pref.begin(); it != g_tb_pref.end();)
        if (g_now - it->first.at > 10.0 || it->first.st != 1)
            it->first.drop(), it = g_tb_pref.erase(it);
        else
            ++it;
    if (static_cast<int>(g_tb_pref.size()) >= std::max(0, g_tbt.prefetch) || g_now - g_tb_pref_at < 0.2)
        return;
    g_tb_pref_at = g_now;
    for (const TbItem& it : g_tbq) {
        if (it.arg < 0 || it.key == g_tb.one.key || std::any_of(g_tb_pref.begin(), g_tb_pref.end(), [&](const auto& p) { return p.second == it.key; }))
            continue;
        WdPut p;
        if (p.ask({wd_arg_item(it.arg)}, nullptr))
            g_tb_pref.push_back({p, it.key});
        break;
    }
}
// one piece (or a portrait) on the editor's copy: true when its turn is over
bool tb_one_step()
{
    TbBake& b = g_tb;
    TbItem& it = b.one;
    const bool portrait = it.arg < 0;
    bool behind = false;
    const int view = portrait ? 0 : tb_view_for(it.kind, it.arg, behind);
    const uint32_t look = portrait ? 0 : g_tbl.cur, body = portrait ? SU_TB_PORTRAIT : static_cast<uint32_t>(b.body);
    if (b.phase == 0) {  // on with it: the list from before plus this piece, what is worn over it off
        if (!portrait) {
            WearSet& w = wd_cur();
            if (b.changed)
                w = b.saved;
            const int k = it.kind;
            const bool on_already = k == 38 ? wd_item_in(wd_tattoos(g_wd_seen, w), it.key)
                                            : wd_item_in(w.has(k) ? w.kinds.at(k) : wd_worn_in(g_wd_seen, k), it.key);
            for (int c : su_covers(k)) {
                const bool worn = w.has(c) ? !w.kinds.at(c).empty() : !wd_worn_in(g_wd_seen, c).empty();
                if (worn && wd_can_none(c))
                    w.kinds[c].clear();
            }
            if (!on_already)
                wd_press(A_WD_PIECE, it.arg, -1);
            ++g_wd_gen;
            b.changed = true;
            b.ours = wd_cur();
            g_wd_bake_saved = &b.saved;  // rv7e: the close list (wear_ui.inc) takes the list from before the bake meanwhile
        }
        tb_cam(view, behind);
        b.view = view;
        b.phase = 1, b.t = g_now, b.ready_since = -1, b.seen_at = -1, b.check_at = 0;
        b.what = portrait ? it.name : it.name;
        return false;
    }
    if (b.phase == 1) {
        const bool ready = tb_ready();
        if (!ready)
            b.ready_since = -1, b.seen_at = -1;
        else if (b.ready_since < 0)
            b.ready_since = g_now;
        if (ready && !portrait && b.seen_at < 0 && g_now - b.check_at >= 0.1 && in_owner_script(g_doll.owner)) {
            b.check_at = g_now;
            if (contains(capture(g_doll.h), it.key))
                b.seen_at = g_now;
        }
        if (ready && b.seen_at < 0 && (portrait || g_now - b.ready_since >= g_tbt.seen_wait))
            b.seen_at = g_now;
        if (ready && !portrait && g_wd_copy_skip.has(it.key)) {
            logf("ui2 B2: picture of %s (%08x) not taken - the copy does not show it", it.name.c_str(), it.key);
            tb_set_have(look ? look : body, it.key, 3);
            ++g_tb_failed;
            return true;
        }
        if (g_now - b.t > g_tbt.piece_max) {
            logf("ui2 B2: picture of %s (%08x) not taken - not ready after %.0f s (step %d)", it.name.c_str(), it.key, g_tbt.piece_max, su_load_step());
            tb_set_have(look ? look : body, it.key, 3);
            ++g_tb_failed;
            return true;
        }
        if (!ready || b.seen_at < 0 || g_now - b.seen_at < g_tbt.floor || g_now - b.cam_at < g_tbt.cam_settle)
            return false;
        b.t_on = g_now;
        if (!tb_shoot_one(it, view, look, body, b.ticket))
            return b.ticket == 0 && tb_have(look ? look : body, it.key) == 3;  // (busy: asked again next tick)
        b.phase = 2;
        return false;
    }
    if (b.phase == 2) {
        if (!tb_grabbed(b.ticket))
            return false;
        logf("ui2 B2: one-copy piece %s (%08x): ready after %.2f s, frame in hand %.2f s after it was asked for - %.2f s in all", it.name.c_str(), it.key, b.t_on - b.t,
             g_now - b.t_on, g_now - b.t);
        ++b.done;
        return true;
    }
    return true;
}
void tb_bake_step(const CcView& v)
{
    TbBake& b = g_tb;
    const char* why = !g_cc.open ? "the editor closed" : !tb_same_owner() ? "another character" : tb_body() != b.body ? "another body" : g_cc.cmp ? "compare is on" : nullptr;
    if (why) {
        tb_stop(why);
        return;
    }
    if (b.mode == 1 && b.changed && !tb_set_same(wd_cur(), b.ours)) {
        tb_stop("the list was changed by something else");
        return;
    }
    // the editor's copy first: the portraits
    if (b.one.key || !b.pre.empty()) {
        if (!b.one.key) {
            b.one = b.pre.front();
            b.pre.erase(b.pre.begin());
            b.phase = 0, b.from_pre = true;
        }
        if (tb_one_step()) {
            b.one = TbItem{}, b.phase = 0;
            if (b.pre.empty() && b.pre_only) {
                tb_stop("the portrait is taken");
                return;
            }
        }
        return;
    }
    if (b.mode == 1) {  // one piece at a time on the editor's copy
        tb_pref_tick();
        const TbItem* next = nullptr;
        for (const TbItem& it : g_tbq)
            if (it.arg >= 0 && !tb_in_flight(it.key) && (!it.retake || tb_idle() >= g_tbt.retake_idle || b.all)) {
                next = &it;
                break;
            }
        if (!next) {
            tb_stop(g_tbq.empty() ? "all taken" : "the rest waits for a pause in the browsing");
            return;
        }
        b.one = *next, b.phase = 0, b.from_pre = false;
        for (auto it = g_tb_pref.begin(); it != g_tb_pref.end(); ++it)
            if (it->second == b.one.key) {
                it->first.drop();
                g_tb_pref.erase(it);
                break;
            }
        b.what = b.one.name;
        return;
    }
    // the rack: the front group's pieces are on and read back -> the camera on them -> one frame -> the next group
    if (g_tbg.empty()) {
        tb_cam_back("no group ready");
        if (g_tbq.empty() || !tb_rack_standing() || g_tbr.base.empty()) {
            tb_stop(g_tbq.empty() ? "all taken" : !tb_rack_standing() ? "the rack has no copy standing" : "the rack has no list to wear yet");
            return;
        }
        static double waited = 0;
        if (b.what != "waiting") {
            b.what = "waiting", waited = g_now;
        } else if (g_now - waited > 3.0) {
            tb_stop("no piece of the queue could go on the rack");
            return;
        }
        return;
    }
    TbGroup& g = g_tbg.front();
    // the pieces that went wrong drop out of the group
    for (size_t i = 0; i < g.m.size();) {
        TbCopy& c = g_tbr.cp[static_cast<size_t>(g.m[i].copy)];
        const bool mine = !c.q.empty() && c.q.front().it.key == g.m[i].it.key;
        if (c.st != 3 || !mine || c.q.front().st < 0) {
            if (mine && c.q.front().st < 0) {
                logf("ui2 B2: picture of %s (%08x) not taken - it did not go on its copy in %.0f s", g.m[i].it.name.c_str(), g.m[i].it.key, g_tbt.piece_max);
                tb_set_have(g_tbl.cur, g.m[i].it.key, 3);
                ++g_tb_failed;
            }
            if (mine)
                c.q.pop_front();
            g.m.erase(g.m.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }
    if (g.m.empty()) {
        g_tbg.pop_front();
        return;
    }
    // shown: the group's copies (and, for a wide view, not the ones between them)
    if (g.stride > 1) {
        std::vector<bool> in(g_tbr.cp.size(), false);
        for (const TbMember& m : g.m)
            in[static_cast<size_t>(m.copy)] = true;
        for (size_t i = 0; i < g_tbr.cp.size(); ++i)
            g_tbr.cp[i].want_vis = in[i];
    } else
        for (TbCopy& c : g_tbr.cp)
            c.want_vis = true;
    if (tb_slicing() && g_tbc.on && g_tbc.group == g.no && g_now - g_tbc.on_at > g_tbt.slice_ask * (g_tbc.cap_group == g.no && g_tbc.cap_n >= 3 ? 4.0 : 1.0) &&
        !(g.ticket && tb_grabbed(g.ticket))) {
        // SLICES (rel31): the frame not in hand within the slice - back on him; an ask still out is thrown away
        // (tb_cam_back) and the group is taken again after slice_back (a 4x longer slice after 3 tries)
        if (g_tbc.cap_group != g.no)
            g_tbc.cap_group = g.no, g_tbc.cap_n = 0;
        ++g_tbc.cap_n, ++g_tbc.caps;
        tb_cam_back(g_tbc.cap_n > 3 ? "slice cap (long slice)" : "slice cap");
        g.ticket = 0, g.t_cam = -1;  // (a thrown-away ask: asked again in the next slice)
        return;
    }
    if (g.ticket) {  // asked: the copies are free once the frame is in hand
        if (!tb_grabbed(g.ticket))
            return;
        double t_on = 0, t_seen = 0;
        for (const TbMember& m : g.m) {
            TbCopy& c = g_tbr.cp[static_cast<size_t>(m.copy)];
            if (!c.q.empty() && c.q.front().it.key == m.it.key) {
                const TbPut& p = c.q.front();
                t_on = std::max(t_on, p.t_on - p.t_ask), t_seen = std::max(t_seen, p.t_seen - p.t_ask);
                logf("ui2 B2: rack piece %s (%08x) on copy %d: asked->on %.2f s, ->read back %.2f s%s, ->frame in hand %.2f s", m.it.name.c_str(), m.it.key, m.copy, p.t_on - p.t_ask,
                     p.t_seen - p.t_ask, p.late ? " (not read back: taken after seen_wait)" : "", g_now - p.t_ask);
                c.q.pop_front();
            }
        }
        b.done += static_cast<int>(g.m.size());
        logf("ui2 B2: rack group %d (%s, view %d, every %d copy): %zu pieces - ready %.2f s after it was formed, camera %.2f s, frame in hand %.2f s; %.2f s per piece", g.no,
             g.m.front().it.kind >= 0 && g.m.front().it.kind < WD_N ? WD_SHORT[g.m.front().it.kind] : "?", g.view, g.stride, g.m.size(), g.t_ready - g.t_form,
             g.t_cam - g.t_ready, g_now - g.t_cam, (g_now - g.t_form) / static_cast<double>(g.m.size()));
        if (g_tbr.skin_held) {
            logf("ui2 B2: skin-layer guard (g4q): %u ticks a put-on waited (at least %.2f s per copy, %.2f s between copies)", g_tbr.skin_held, g_tbt.skin_gap,
                 g_tbt.skin_any);
            g_tbr.skin_held = 0;
        }
        g_tbg.pop_front();
        g_tbc.placed = false;
        if (tb_slicing())
            tb_cam_back("slice done");
        return;
    }
    // ready: every piece read back on its copy, floor s since then, the copy in view floor s
    for (const TbMember& m : g.m) {
        TbCopy& c = g_tbr.cp[static_cast<size_t>(m.copy)];
        const TbPut& p = c.q.front();
        if (p.st != 4 || g_now - p.t_seen < g_tbt.floor || !c.vis || g_now - c.shown_at < g_tbt.floor)
            return;
        // 12-11 (owner 15:05 UTC: cards of the sky with no person): the copy must really be drawn, not only shown by
        // us - something else may have hidden it (the editor's "everyone else out of the picture" did, every 0.5 s).
        // Shown again from its own script (tb_rack_tick) and waited for, instead of a picture of the empty rack.
        const int vis = cc_q(0x805BFB3500369134ULL, c.h);  // IS_ENTITY_VISIBLE
        if (vis == 0) {
            static int said = 0;
            if (said++ < 20)
                logf("ui2 B2: rack copy %d was hidden by something else before its picture (%s) - shown again, its picture waits", m.copy, m.it.name.c_str());
            c.vis = false;  // tb_rack_tick shows it again (and floor s from then)
            ++g_tbr.rehid;
            return;
        }
    }
    if (g.t_ready < 0 || !g_tbc.on) {
        // SLICES (rel31): back on him at least slice_back s and slice_frames live frames before the next slice
        if (tb_slicing() && (g_now - g_tbc.back_at < g_tbt.slice_back || g_cv.frames.load() - g_tbc.back_f0 < static_cast<uint32_t>(std::max(1, g_tbt.slice_frames))))
            return;
        if (g.t_ready < 0)
            g.t_ready = g_now;
        if (!tb_group_frame(g)) {
            logf("ui2 B2: rack group %d - its copies' bones could not be read: the rack is not used this visit", g.no);
            g_tbr.failed = true;
            tb_groups_clear("the rack failed");
            tb_stop("the rack failed");
            return;
        }
        b.what.clear();
        for (const TbMember& m : g.m)
            b.what += (b.what.empty() ? "" : ", ") + m.it.name;
        b.kind_name = g.m.front().it.kind >= 0 && g.m.front().it.kind < WD_N ? WD_SHORT[g.m.front().it.kind] : "pieces";
    }
    if (!tb_cam_ready())
        return;
    TbProj P;
    if (!tb_proj(P))
        return;
    std::vector<TbItem> items;
    std::vector<float> cx, cy, hf;
    const int v4 = std::clamp(g.view, 0, 4);
    const float max_m = 0.47f * static_cast<float>(g.stride) * g_tbt.spacing;
    for (const TbMember& m : g.m) {
        float x = 0, y = 0, h = 0;
        std::string why;
        if (!tb_frame_on(P, g_tbr.cp[static_cast<size_t>(m.copy)].ptr, g.view, TB_RACK_MIN_M[v4] * g_tbt.margin, max_m, x, y, h, why)) {
            logf("ui2 B2: rack piece %s (%08x) on copy %d not taken - %s", m.it.name.c_str(), m.it.key, m.copy, why.c_str());
            tb_set_have(g_tbl.cur, m.it.key, 3);
            ++g_tb_failed;
            continue;
        }
        items.push_back(m.it), cx.push_back(x), cy.push_back(y), hf.push_back(h);
    }
    g.t_cam = g_now;
    if (items.empty()) {
        g.ticket = 0xFFFFFFFFu;  // (no such ask: tb_grabbed says yes - the group ends)
        return;
    }
    g.ticket = tb_ask(items, cx, cy, hf, g_tbl.cur, static_cast<uint32_t>(b.body), g.no);
}

// ---- cc_publish: before su_prev_tick (which does not run while the bake does) and after the rows are built
void tb_init()  // cc_ui_start, before the panel's thread: where the pictures are and the log
{
    if (g_su_thumb_dir.empty())
        g_su_thumb_dir = (g_dir / L"modmee_thumbs").wstring() + L"\\";
    g_su_log = [](const char* s) { logf("%s", s); };
    su_stock_init(g_cfg.stock_cards);
}
void tb_look_tick()
{
    TbLook& L = g_tbl;
    if (g_now < L.next || !in_owner_script(g_doll.owner) || su_tryon_on() || su_load_step() != 4 || (g_tb.on && g_tb.mode == 1) || g_tb.one.key)
        return;
    L.next = g_now + 0.5;
    const uint32_t s = tb_look_sig();
    if (!s)
        return;
    if (s != L.cand)
        L.cand = s, L.cand_since = g_now;
    if (s == L.cur || g_now - L.cand_since < (L.cur ? 2.0 : 0.5))
        return;
    const uint32_t was = L.cur;
    L.cur = s;
    ++L.adopted;
    ++g_tb_gen;
    if (g_tb.on && g_tb.mode == 2)
        tb_groups_clear("another look");
    tb_scan(s);
    size_t have = 0;
    for (const auto& [k, h] : g_tb_have)
        have += (k >> 32) == s && h == 1;
    logf("ui2 B2: the look is %08x now (was %08x): %zu pictures of it on disk already; the others are taken again in the background", s, was, have);
    tb_looks_prune(s);
}
void tb_tick(const CcView& v)
{
    if (tb_capture_blocked()) {
        // No camera, actor scans, directory scans, capture queue or pruning.
        if (g_stock_mode.load()!=g_cfg.stock_cards) {
            su_stock_init(g_cfg.stock_cards);
            ++g_tb_gen;
        }
        if (su_stock_poll()) ++g_tb_gen;
        return;
    }
    tb_poll_all();
    if (g_ed_people) return;  // LinkoArts (fork): the portraits have a tick of their own (editapi.inc)
    vc_tick();  // VIEWCOVER hold
    if (!g_cc.open) {
        if (g_tb.on)
            tb_stop("the editor closed");
        g_tbr.want = false;
        g_tb_off = false, g_tb_all = false;
        g_tbc.on = false;
        tb_cover_off();  // VIEWCOVER
        g_tb_sup_since = -1;
        return;
    }
    {  // VIEWCOVER-2: input on the character view pauses the pictures; the camera is back at once (creator.inc cc_view_touched)
        static uint32_t seen = 0;
        const uint32_t vi = g_tb_view_in.load(std::memory_order_relaxed);
        if (vi != seen) {
            seen = vi;
            if (g_tb.on && g_cfg.view_cover)
                tb_stop("the view was used");
        }
    }
    {  // rel31 (owner 12-11 16:30): any editor input pauses the pictures; they go on input_rest s after the last
        static uint32_t seen = 0;
        const uint32_t ai = g_tb_any_in.load(std::memory_order_relaxed);
        if (ai != seen) {
            seen = ai, g_tb_any_at = g_now;
            if (g_tb.on)
                tb_stop("editor input");
        }
    }
    if (su_tryon_on()) {
        if (g_tb_sup_since < 0)
            g_tb_sup_since = g_now;
    } else
        g_tb_sup_since = -1;
    tb_look_tick();
    if (g_stock_mode.load() != g_cfg.stock_cards) {
        su_stock_init(g_cfg.stock_cards);
        g_tbq_k = {};
        tb_stop("picture settings changed");
        tb_groups_clear("picture settings changed");
    }
    tb_queue(v);
    if (g_tbq.empty() && !g_tb_all && tb_stock_page(v)) {
        tb_stop("stock pictures");
        tb_groups_clear("stock pictures");
        g_tbr.want = false;
        return;
    }
    {  // TIMING: since when the cards on the screen miss pictures, and the bake's line once they all have one
        static std::string vis_page;
        const TbVis tv = tb_vis(v);
        const std::string pid = tb_page_id();
        if (pid != vis_page)
            vis_page = pid, g_tb_vis_need_at = -1;
        if (tv.known) {
            if (tv.missing == 0)
                g_tb_vis_need_at = -1;
            else if (g_tb_vis_need_at < 0)
                g_tb_vis_need_at = g_now;
        }
        if (g_tb.on && !g_tb.pre_only && !g_tb.timed && tv.known) {
            g_tb.vis_left = tv.missing;
            std::copy(std::begin(tv.left), std::end(tv.left), std::begin(g_tb.vis_left_keys));
            if (g_tb.vis0 < 0) {
                g_tb.vis0 = tv.missing, g_tb.vis_cards = tv.cards;
                if (g_tb.vis_need_at < 0 && tv.missing)
                    g_tb.vis_need_at = g_tb_vis_need_at;
            } else if (tv.missing == 0 && g_tb.vis0 > 0)
                tb_timing_line("all the cards on the screen have their pictures");
        }
    }
    if (tb_studio_only()) {
        if (g_tb.on)
            tb_stop("camera kept on character");
        g_tbr.want = false;
        if (!g_tb_off)
            tb_watch(v);
        return;
    }
    const bool rack = tb_rack_way();
    if (rack && g_tbr.want)
        tb_rack_base();
    if (rack && g_tbr.want && !g_tb_off)  // PREFETCH: the rack's pieces go on while the bake is paused too
        while (tb_group_form(g_tbq)) {
        }
    if (g_tb.on) {
        tb_bake_step(v);
        return;
    }
    tb_watch(v);
    // the bake begins (or goes on after a pause)
    if (g_tb_off || g_cc.cmp || g_su_thumb_dir.empty() || !g_tbl.cur || !tb_ready())
        return;
    static std::string page;
    static double page_at = 0;
    if (tb_page_id() != page)
        page = tb_page_id(), page_at = g_now;
    const bool eligible = std::any_of(g_tbq.begin(), g_tbq.end(), [&](const TbItem& i) { return !i.retake || tb_idle() >= g_tbt.retake_idle || g_tb_all; });
    if (!eligible)
        return;
    if (g_now - page_at < g_tbt.page_rest)
        return;
    if (g_now - g_tb_pause_at < g_tbt.resume || (g_now - g_tb_pause_at < 30.0 && tb_idle() < g_tbt.resume))
        return;
    if (g_now - g_tb_any_at < g_tbt.input_rest)  // rel31: 2 s with no editor input at all (the pad is not in tb_idle)
        return;
    if (rack) {
        g_tbr.want = true;
        if (su_tryon_on() && (g_tb_sup_since < 0 || g_now - g_tb_sup_since < g_tbt.tryon_show))
            return;
        // the curtain goes up once the first group is ready to be photographed (or the portrait is missing)
        const uint32_t pk = tb_who_key();
        const bool portrait = pk && tb_have(SU_TB_PORTRAIT, pk) == 2 && !su_tryon_on();
        bool front_ready = false;
        if (!g_tbg.empty()) {
            front_ready = true;
            for (const TbMember& m : g_tbg.front().m) {
                const TbCopy& c = g_tbr.cp[static_cast<size_t>(m.copy)];
                front_ready = front_ready && !c.q.empty() && c.q.front().st == 4;
            }
        }
        if (!front_ready && !portrait) {
            if (g_tbr.said++ == 0 && !tb_rack_standing())
                logf("ui2 B2: pictures wait for the rack (%d of %d copies standing)", tb_rack_standing(), g_tbr.n);
            return;
        }
        std::vector<TbItem> pre;
        if (portrait)
            pre.push_back({-1, pk, -1, "the portrait"});
        tb_begin(2, std::move(pre), false, portrait ? "the portrait first, then the rack" : "the rack's first pieces are on");
        return;
    }
    if (su_tryon_on())
        return;  // (one-copy way: the copy itself would be re-dressed under the try-on)
    std::vector<TbItem> pre;
    const uint32_t pk = tb_who_key();
    if (pk && tb_have(SU_TB_PORTRAIT, pk) == 2)
        pre.push_back({-1, pk, -1, "the portrait"});
    tb_begin(1, std::move(pre), false, "missing pictures on the page");
}
// a row pressed (creator.inc cc_press_do): a pause (the one-copy way's list back first), except that the rack's pictures
// go on under a page, kind or search change (owner 12-11: browsing does not stop them; the rack has its own camera). A
// portrait on the editor's copy in between is paused too: the page change moves that camera.
void tb_on_press(int act)
{
    (void)act;  // rel31 (owner 12-11 16:30): page, kind and search changes pause the rack too - he is in view while browsing
    tb_stop("a row was pressed");
}
// Esc while the curtain is up: a pause (a second Esc within 2 s closes the editor as always)
bool tb_esc()
{
    if (!g_tb.on) 
        return false;
    if (g_now - g_tb_esc_at < 2.0)
        return false;
    g_tb_esc_at = g_now;
    tb_stop("Esc");
    return true;
}
// A queue entry is only a candidate. The game can sit on this page indefinitely
// with pictures off, the camera busy, or a different piece being captured.
int tb_card_status(int body,int look,uint32_t key)
{
    if(body==1 || look==1)return 0;
    if(tb_capture_blocked())return 0;
    if(body==3 || look==3)return 2;
    return tb_in_flight_ticket(key) ? 1 : 0;
}
// the view's picture fields: keys of the Character page's cards, the portraits, each card's state, the curtain
void tb_fill(CcView& v)
{
    const int body = tb_body();
    v.tbody = body;
    v.tlook = g_tbl.cur;
    v.tgen = g_tb_gen;
    v.who_key = tb_who_key();
    v.load_key = g_sul.on ? (g_sul.slot == 2 ? TB_PK_JASON : g_sul.slot == 1 ? TB_PK_LUCIA : g_pe.who) : 0;
    const bool jason = g_cc_who == PERSCHAR_JASON;
    bool missing=false;
    for (CcRow& r : v.rows) {
        if (r.kind == 8) {  // the Character page
            if (r.act == A_WHO_CARD)
                r.key = r.arg == 1 ? TB_PK_LUCIA : r.arg == 2 ? TB_PK_JASON : r.arg == 3 && r.on && g_pe.on ? g_pe.who : 0;
            else if (r.act == A_SLOT)
                r.key = tb_slot_key(jason, r.arg);
            continue;
        }
        if (r.act != A_WD_PIECE || !r.key)
            continue;
        if (tb_capture_blocked()) {
            // The painter resolves only visible swatches, including old PNGs.
            r.ps = 0;
            missing |= g_cfg.stock_cards && !g_stock.load();
            continue;
        }
        if (g_cfg.stock_cards && su_stock_has(body,r.key)) {
            r.ps = 0;
            continue;
        }
        const int bh = tb_have(static_cast<uint32_t>(body), r.key), lh = g_tbl.cur ? tb_have(g_tbl.cur, r.key) : 2;
        r.ps=tb_card_status(bh,lh,r.key);
        missing|=bh!=1 && lh!=1;
    }
    if(missing && tb_capture_blocked() && cc_is_wd(g_cc.page))
        v.keys="Local pictures   Run Build pictures in the installer with the game closed   Insert stars a style";
    if (g_tb.on) {
        const int left = static_cast<int>(std::count_if(g_tbq.begin(), g_tbq.end(), [](const TbItem& i) { return !i.retake; }));
        v.bake_n = std::max(1, g_tb.done + left + static_cast<int>(g_tb.pre.size()) + (g_tb.one.key ? 1 : 0));
        v.bake_i = std::min(g_tb.done, v.bake_n);
        v.bake_kind = g_tb.kind_name;
        v.bake_rack = g_tb.mode == 2 && !g_tb.one.key;
        v.bake_what = g_tb.one.key ? g_tb.one.name : g_tb.what == "waiting" ? std::string("Getting the next pieces ready") : g_tb.what;
    }
}
// a saved character: its portrait (the face view for a moment, behind the curtain)
void tb_after_slot_save(int n)
{
    const uint32_t k = tb_slot_key(g_cc_who == PERSCHAR_JASON, n);
    tb_set_have(SU_TB_PORTRAIT, k, 2);  // (a place used again: the old face goes)
    if (tb_capture_blocked())
        return;
    if (g_tb.on || g_su_thumb_dir.empty() || !tb_ready())
        return;
    tb_begin(1, {TbItem{-1, k, -1, "the saved character's portrait"}}, true, "a character was saved");
}

// ------------------------------------------------------------------------------------------------
// clothmesh.inc - the shape of a piece of clothing the character wears: tighter around the body, per region.
// A garment's points are kept in the same kind of vertex block as the protagonists' heads (facemesh.inc: u32 0x4042,
// stream table, base f32x3 at +0x60, step f32x3 at +0x70, 8-byte position words from +0x80), with +0x6C = 1 for clothing:
// slot 0 = model Z (up), slot 1 = X (side), slot 2 = Y (front-back; the body looks to -Y). Model Z = 0 is about the
// waistband. A point can only lie inside the block's own box (base .. base + step * the largest word): tighter always
// fits, looser and longer leave the box.
//
// What is written, and only after these checks:
//  - the block is found from the person's own appearance (entity +0x28 -> handler +0x150 -> +0x30 the pieces, 0x50 bytes
//    each, up to three models 0x18 apart, one per level of detail), at most two steps from that piece's model inside the
//    game's resource memory - the same way as the face code finds the head the body wears;
//  - it is a clothing block (+0x6C = 1), 64 KiB aligned, its box is of a body's size and centred on the body's middle;
//  - a level of detail with two candidate blocks, a block that two pieces reach, or levels of one piece whose boxes do not
//    agree: nothing of that piece is written (logged);
//  - right before EVERY write the block still holds exactly the header and the words we read (or last wrote) - a block
//    the game freed keeps its header for a while and its memory is handed to other objects (12-10, two crashes).
// Every level of detail of the piece is written. The game's own words come back when the value goes to 0, when the piece
// is taken offand when this DLL unloads. A piece worn again gets its shape again.
// The shape is in the item's own data: EVERYONE who wears the same item at the same time shows it too.
// ------------------------------------------------------------------------------------------------
enum { CM_ALL, CM_CHEST, CM_WAIST, CM_HIPS, CM_SLEEVES, CM_LEGS, CM_N };
struct CmCtl {
    const char *key, *label;
};
const CmCtl CM_CTLS[CM_N] = {{"all", "Around the body"}, {"chest", "Chest"}, {"waist", "Waist"}, {"hips", "Hips"}, {"sleeves", "Sleeves"}, {"legs", "Legs"}};
constexpr float CM_LO = -0.030f;  // metres: at most 3 cm tighter
constexpr float CM_HI = 0.020f;   // looser: only where the box allows it
using CmVals = std::array<float, CM_N>;
// the played character's choices: per piece (by the piece's own data, cm_id), metres; saved in the character file
std::map<uint64_t, CmVals> g_cm_v;
bool g_cm_dirty = true;
double g_cm_quiet_until = 0;  // no writes before (a load or a switch moves the pieces' memory)
double g_cm_rows_at = -100;  // g4v 12-11: when the editor last showed the "Shape of the clothes" rows (cm_rows)
void cc_touch();  // creator.inc

struct CmLod {
    uintptr_t at = 0;
    uint32_t n = 0, el = 0, slot = 0;
    uint8_t hdr[0x80] = {};       // the game's own header
    uint8_t hdr_now[0x80] = {};   // what is in now (ours after a box rewrite)
    std::vector<uint64_t> orig, cur;
    bool mine = false;   // cur (and hdr_now) are in the game's memory
};
struct CmPiece {
    uint32_t el = 0;
    uint64_t id = 0;          // the item's own data (highest detail): the key of the saved choices
    std::vector<CmLod> lods;  // highest detail first
    float lo[3] = {}, hi[3] = {};  // model X, Y, Z of the highest detail
    int kind = 0;             // 0 not offered (small), 1 upper body, 2 upper body with sleeves, 3 legs, 4 whole body
    bool regions[CM_N] = {};  // which rows do something on it
    CmVals applied{};
    bool has_applied = false;
    bool unsettled = false;
    double retry_at = 0;
};
std::vector<CmPiece> g_cm;  // the pieces the played body wears now, as far as they could be told beyond doubt
int g_cm_sel = 0;           // the editor's chosen piece (index in the offered ones)
uint64_t g_cm_sel_id = 0;
// Blocks our words are in, by address: a piece found again while ours are still in it starts from the game's words.
struct CmOurs {
    std::vector<uint64_t> orig, cur;
    uint8_t hdr[0x80], hdr_now[0x80];
};
std::map<uintptr_t, CmOurs> g_cm_ours;
// Blocks that still hold words of ours we could not give back (the game changed the block's header around them, or a
// write faulted half way), by address -> a hash of those words. Never taken for the game's own while they are in it.
std::map<uintptr_t, uint64_t> g_cm_lost;

const char* cm_kind_name(int k)
{
    switch (k) {
    case 1: return "upper body";
    case 2: return "upper body with sleeves";
    case 3: return "legs";
    case 4: return "whole body";
    default: return "small piece";
    }
}
// model X, Y, Z of one word (clothing slots: 0 = Z, 1 = X, 2 = Y)
void cm_dec(const CmLod& L, uint64_t q, double* p)
{
    uint32_t a, b, c;
    fm_dec(q, a, b, c);
    float base[3], step[3];
    memcpy(base, L.hdr + 0x60, 12), memcpy(step, L.hdr + 0x70, 12);
    p[0] = double(base[1]) + double(step[1]) * b;
    p[1] = double(base[2]) + double(step[2]) * c;
    p[2] = double(base[0]) + double(step[0]) * a;
}
// a word for model X, Y, Z in the box of header h; out of the box: clamped and counted
uint64_t cm_enc(const uint8_t* h, const double* p, uint32_t& clamped)
{
    float base[3], step[3];
    memcpy(base, h + 0x60, 12), memcpy(step, h + 0x70, 12);
    const double v[3] = {p[2], p[0], p[1]};  // slot order
    const double hi[3] = {16777215.0, 16777215.0, 65535.0};
    uint32_t q[3];
    for (int k = 0; k < 3; ++k) {
        double t = step[k] > 0 ? std::round((v[k] - base[k]) / step[k]) : 0;
        if (t < 0 || t > hi[k]) {
            ++clamped;
            t = t < 0 ? 0 : hi[k];
        }
        q[k] = static_cast<uint32_t>(t);
    }
    return fm_enc(q[0], q[1], q[2]);
}
uint64_t cm_fnv(uint64_t h, const void* p, size_t n)
{
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; ++i)
        h = (h ^ b[i]) * 0x100000001b3ull;
    return h;
}
// the piece's own data: vertex count, box and the game's own words of its highest detail (no address, no runtime bytes)
uint64_t cm_id_of(const CmLod& L)
{
    uint64_t h = 0xcbf29ce484222325ull;
    h = cm_fnv(h, &L.n, 4);
    h = cm_fnv(h, L.hdr + 0x60, 0x1C);  // base, axis mode, step
    return cm_fnv(h, L.orig.data(), L.orig.size() * 8);
}
// The block holds exactly this header and these words (checked right before every write).
bool cm_holds(const CmLod& L, const uint8_t* hdr, const std::vector<uint64_t>& words)
{
    if (!L.at || !L.n || words.size() != L.n)
        return false;
    uint8_t h[0x80];
    if (!fm_copy(h, L.at, sizeof h) || memcmp(h, hdr, sizeof h))
        return false;
    std::vector<uint64_t> now(L.n);
    return fm_copy(now.data(), L.at + 0x80, size_t(L.n) * 8) && !memcmp(now.data(), words.data(), size_t(L.n) * 8);
}
uint64_t cm_hash(const std::vector<uint64_t>& w) { return cm_fnv(0xcbf29ce484222325ull, w.data(), w.size() * 8); }
void cm_lost_put(uintptr_t at, uint64_t h)
{
    if (g_cm_lost.size() >= 256 && !g_cm_lost.count(at))
        g_cm_lost.erase(g_cm_lost.begin());
    g_cm_lost[at] = h;
}
// We stop following a block of ours. If our shape is still in it (only its header was changed by the game), it is
// remembered, so that it is never read as the game's own (that would name the piece anew and stack shapes).
void cm_lose(uintptr_t at, const std::vector<uint64_t>& orig, const std::vector<uint64_t>& cur)
{
    g_cm_ours.erase(at);
    if (cur.empty() || cur == orig)
        return;
    std::vector<uint64_t> now(cur.size());
    if (fm_copy(now.data(), at + 0x80, now.size() * 8) && now == cur)
        cm_lost_put(at, cm_hash(cur));
}
// is this a clothing block (read from the game's memory, at a 64 KiB boundary)? fills n and the header
bool cm_block(uintptr_t at, uint8_t* hdr, uint32_t& n)
{
    if (!at || (at & 0xFFFF) || !fm_copy(hdr, at, 0x80))
        return false;
    FmBlob b;
    uint32_t mode = 0;
    memcpy(&mode, hdr + 0x6C, 4);
    if (mode != 1 || !fm_parse(at, hdr, b) || b.n < 64 || b.n >= 200000)
        return false;
    for (int k = 0; k < 3; ++k)
        if (!std::isfinite(b.base[k]) || !std::isfinite(b.step[k]) || !(b.step[k] > 0) || std::fabs(b.base[k]) > 5.f || b.step[k] > 1e-3f)
            return false;
    n = b.n;
    return true;
}

// ---- finding the pieces the body wears (game thread, reads only; about a millisecond) ----
struct CmCand {
    uint32_t el, slot;
    uintptr_t at;
};
// Every clothing block at most two steps from each piece's models. Returns false when the body could not be read.
bool cm_walk(uintptr_t ped, std::vector<CmCand>& out, std::string& why)
{
    out.clear();
    if (!ped) {
        why = "no body";
        return false;
    }
    if (g_fm_blobs.empty()) {
        why = "the game's resource memory is not known yet (no story head found so far)";
        return false;
    }
    uintptr_t lo = 0, hi = 0;
    if (!fm_res_range(g_fm_blobs[0].at, lo, hi)) {
        why = "the game's resource memory could not be read";
        return false;
    }
    const auto in_res = [&](uint64_t v) { return v >= lo && v < hi && !(v & 7); };
    const auto plain = [](uint64_t v) { return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && !(v & 7); };
    uint64_t handler = 0, app = 0, arr = 0;
    uint32_t cnt = 0;
    if (!fm_copy(&handler, ped + 0x28, 8) || !plain(handler) || !fm_copy(&app, handler + 0x150, 8) || !plain(app) || !fm_copy(&cnt, app + 0x28, 4) ||
        !fm_copy(&arr, app + 0x30, 8) || cnt == 0 || cnt > 64 || !plain(arr)) {
        why = "the body's list of pieces could not be read";
        return false;
    }
    std::vector<uint64_t> el(size_t(cnt) * 10);
    if (!fm_copy(el.data(), arr, el.size() * 8)) {
        why = "the body's list of pieces could not be read";
        return false;
    }
    const auto node = [](uintptr_t at, uint64_t* o) -> size_t {
        if (fm_copy(o, at, 0x400))
            return 0x400 / 8;
        const size_t len = std::min<size_t>(0x1000 - (at & 0xFFF), 0x400) & ~size_t(7);
        return len >= 8 && fm_copy(o, at, len) ? len / 8 : 0;
    };
    uint64_t a[128], b[128];
    uint8_t hdr[0x80];
    for (uint32_t e = 0; e < cnt; ++e)
        for (uint32_t l = 0; l < 3; ++l) {
            const uint64_t model = el[size_t(e) * 10 + size_t(l) * 3];
            if (!in_res(model))
                continue;
            std::unordered_set<uint64_t> seen{model};
            std::vector<uintptr_t> got;
            const auto try_block = [&](uint64_t v) {
                uint32_t n = 0;
                if ((v & 0xFFFF) == 0 && in_res(v) && std::find(got.begin(), got.end(), v) == got.end() && cm_block(v, hdr, n))
                    got.push_back(v);
            };
            const size_t na = node(model, a);
            for (size_t i = 0; i < na && seen.size() < 4000; ++i) {
                if (!in_res(a[i]) || !seen.insert(a[i]).second)
                    continue;
                try_block(a[i]);
                const size_t nb = node(a[i], b);
                for (size_t k = 0; k < nb; ++k)
                    try_block(b[k]);
            }
            for (uintptr_t g : got)
                out.push_back({e, l, g});
        }
    return true;
}
float cm_ss(float e0, float e1, float x)
{
    float t = (x - e0) / (e1 - e0);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}
// region weights by model height (Z = 0 about the waistband; Jason's neck at about 0.56, his ankles at -0.92)
float cm_w_chest(float z) { return cm_ss(0.16f, 0.26f, z) * (1 - cm_ss(0.44f, 0.52f, z)); }
float cm_w_waist(float z) { return cm_ss(0.0f, 0.07f, z) * (1 - cm_ss(0.18f, 0.26f, z)); }
float cm_w_hips(float z) { return cm_ss(-0.26f, -0.16f, z) * (1 - cm_ss(0.0f, 0.07f, z)); }
float cm_w_legs(float z) { return 1 - cm_ss(-0.30f, -0.18f, z); }

// Sorts the walk into pieces; a piece is kept only when it is told beyond doubt. Logs what was left out when `say`.
void cm_build(const std::vector<CmCand>& c, std::vector<CmPiece>& out, bool say, std::vector<std::string>* lines)
{
    out.clear();
    std::map<uintptr_t, std::unordered_set<uint32_t>> owners;  // block -> the pieces that reach it
    for (const CmCand& x : c)
        owners[x.at].insert(x.el);
    std::map<uint32_t, std::vector<CmCand>> by_el;
    for (const CmCand& x : c)
        by_el[x.el].push_back(x);
    for (auto& [e, v] : by_el) {
        char b[300];
        std::string bad;
        std::map<uint32_t, std::vector<uintptr_t>> by_slot;
        for (const CmCand& x : v)
            by_slot[x.slot].push_back(x.at);
        CmPiece P;
        P.el = e;
        for (auto& [s, ats] : by_slot) {
            if (ats.size() != 1) {
                snprintf(b, sizeof b, "level slot %u reaches %zu clothing blocks", s, ats.size());
                bad = b;
                break;
            }
            if (owners[ats[0]].size() != 1) {
                snprintf(b, sizeof b, "its block %p is reached from %zu pieces", reinterpret_cast<void*>(ats[0]), owners[ats[0]].size());
                bad = b;
                break;
            }
            CmLod L;
            L.at = ats[0], L.el = e, L.slot = s;
            if (!cm_block(L.at, L.hdr, L.n)) {
                bad = "a block changed while it was read";
                break;
            }
            L.orig.resize(L.n);
            if (!fm_copy(L.orig.data(), L.at + 0x80, size_t(L.n) * 8)) {
                bad = "a block could not be read";
                break;
            }
            uint8_t again[0x80];
            if (!fm_copy(again, L.at, sizeof again) || memcmp(again, L.hdr, sizeof again)) {
                bad = "a block changed while it was read";
                break;
            }
            memcpy(L.hdr_now, L.hdr, sizeof L.hdr);
            // our own shape still in it: the piece is judged (and named) by the game's own words we kept
            const auto o = g_cm_ours.find(L.at);
            if (o != g_cm_ours.end() && o->second.cur == L.orig && !memcmp(o->second.hdr_now, L.hdr, 0x80) && o->second.orig.size() == L.n) {
                L.cur = L.orig;
                L.orig = o->second.orig;
                memcpy(L.hdr, o->second.hdr, 0x80);
                L.mine = true;
            } else if (o != g_cm_ours.end() && o->second.cur != o->second.orig && o->second.cur == L.orig) {
                bad = "a block holds our shape under a header the game changed - not taken for the game's own";
                break;
            }
            if (!L.mine) {
                const auto lost = g_cm_lost.find(L.at);
                if (lost != g_cm_lost.end()) {
                    if (lost->second == cm_hash(L.orig)) {
                        bad = "a block still holds words of ours that could not be given back - not taken for the game's own";
                        break;
                    }
                    g_cm_lost.erase(lost);  // the game's own words are in it now
                }
            }
            P.lods.push_back(std::move(L));
        }
        if (bad.empty() && P.lods.empty())
            bad = "no clothing block";
        if (bad.empty() && P.lods.size() < 2)
            bad = "only one level of detail found - nothing to check it against";
        if (bad.empty()) {
            std::sort(P.lods.begin(), P.lods.end(), [](const CmLod& x, const CmLod& y) { return x.n > y.n; });
            for (size_t i = 1; i < P.lods.size() && bad.empty(); ++i)
                if (P.lods[i].n == P.lods[i - 1].n)
                    bad = "two levels of detail with the same number of points";
        }
        // the box of every level, model X, Y, Z
        std::vector<std::array<float, 6>> box;
        for (const CmLod& L : P.lods) {
            std::array<float, 6> bb{1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f};
            for (uint32_t i = 0; i < L.n; ++i) {
                double p[3];
                cm_dec(L, L.orig[i], p);
                for (int k = 0; k < 3; ++k)
                    bb[k] = std::min(bb[k], float(p[k])), bb[3 + k] = std::max(bb[3 + k], float(p[k]));
            }
            box.push_back(bb);
        }
        if (bad.empty()) {
            const auto& m = box[0];
            for (int k = 0; k < 3; ++k)
                P.lo[k] = m[k], P.hi[k] = m[3 + k];
            const float wx = P.hi[0] - P.lo[0];
            if (P.lo[2] < -1.2f || P.hi[2] > 1.0f || std::fabs(P.lo[0]) > 1.0f || std::fabs(P.hi[0]) > 1.0f || std::fabs(P.lo[1]) > 0.6f || std::fabs(P.hi[1]) > 0.6f)
                bad = "its box is not of a body's size";
            else if (wx > 0.05f && std::fabs(P.lo[0] + P.hi[0]) / wx > 0.35f)
                bad = "it is not centred on the body's middle";
            for (size_t i = 1; i < box.size() && bad.empty(); ++i)
                for (int k = 0; k < 6; ++k)
                    if (std::fabs(box[i][k] - m[k]) > 0.03f) {
                        bad = "its levels of detail do not have the same box (more than 3 cm apart)";
                        break;
                    }
        }
        if (!bad.empty()) {
            if (say && lines) {
                snprintf(b, sizeof b, "cm piece %u: left alone - %s", e, bad.c_str());
                lines->push_back(b);
            }
            continue;
        }
        P.id = cm_id_of(P.lods[0]);
        const float top = P.hi[2], bot = P.lo[2], half = std::max(std::fabs(P.lo[0]), std::fabs(P.hi[0]));
        const bool upper = top > 0.25f, low = bot < -0.45f;
        P.kind = upper ? (low ? 4 : half > 0.40f ? 2 : 1) : low && top > -0.2f ? 3 : 0;
        if (top - bot < 0.25f || bot > 0.45f || top < -0.7f)
            P.kind = 0;  // shoes, gloves, hats, hair, jewellery: no rows
        // a row is offered where at least 50 points of the piece lie in its region
        int cnt[CM_N] = {};
        const CmLod& L = P.lods[0];
        for (uint32_t i = 0; i < L.n; ++i) {
            double p[3];
            cm_dec(L, L.orig[i], p);
            const float z = float(p[2]);
            cnt[CM_ALL]++;
            cnt[CM_CHEST] += cm_w_chest(z) > 0.5f && std::fabs(p[0]) < 0.25;
            cnt[CM_WAIST] += cm_w_waist(z) > 0.5f;
            cnt[CM_HIPS] += cm_w_hips(z) > 0.5f;
            cnt[CM_SLEEVES] += P.kind == 2 && std::fabs(p[0]) > 0.30 && z > 0.15f;
            cnt[CM_LEGS] += cm_w_legs(z) > 0.5f;
        }
        for (int r = 0; r < CM_N; ++r)
            P.regions[r] = P.kind != 0 && cnt[r] >= 50;
        if (say && lines) {
            std::string lv;
            for (const CmLod& x : P.lods) {
                snprintf(b, sizeof b, "%s%p %u (slot %u)", lv.empty() ? "" : ", ", reinterpret_cast<void*>(x.at), x.n, x.slot);
                lv += b;
            }
            // room left in the box (outward), per axis, in mm: the box is the block's grid
            float base[3], step[3];
            memcpy(base, L.hdr + 0x60, 12), memcpy(step, L.hdr + 0x70, 12);
            const float gx0 = base[1], gx1 = base[1] + step[1] * 16777215.f, gy0 = base[2], gy1 = base[2] + step[2] * 65535.f, gz0 = base[0], gz1 = base[0] + step[0] * 16777215.f;
            std::string rows;
            for (int r = 0; r < CM_N; ++r)
                if (P.regions[r])
                    rows += std::string(rows.empty() ? "" : ", ") + CM_CTLS[r].key;
            snprintf(b, sizeof b, "cm piece %u: %s, id %016llx, levels %s; X %.3f..%.3f Y %.3f..%.3f Z %.3f..%.3f m; box room out X %.1f/%.1f Y %.1f/%.1f Z %.1f/%.1f mm; rows: %s", e,
                     cm_kind_name(P.kind), static_cast<unsigned long long>(P.id), lv.c_str(), P.lo[0], P.hi[0], P.lo[1], P.hi[1], P.lo[2], P.hi[2], std::max(0.f, P.lo[0] - gx0) * 1000.f,
                     std::max(0.f, gx1 - P.hi[0]) * 1000.f, std::max(0.f, P.lo[1] - gy0) * 1000.f, std::max(0.f, gy1 - P.hi[1]) * 1000.f, std::max(0.f, P.lo[2] - gz0) * 1000.f,
                     std::max(0.f, gz1 - P.hi[2]) * 1000.f, rows.empty() ? "none" : rows.c_str());
            lines->push_back(b);
        }
        out.push_back(std::move(P));
    }
}

// ---- the shape: new positions for one level from the game's own (model X, Y, Z per point) ----
// Each region moves the surface towards (negative: away from) the middle of its own slice: a slice 1.5 cm high of the
// body (two slices side by side where the legs are apart), or of the arm along its own line. Moving towards a point
// inside the box never leaves the box, so tighter always fits. A point never comes closer than 30 % of its distance.
struct CmShape {
    uint32_t moved = 0, clamped = 0;
    float most = 0;
};
void cm_shape(const std::vector<double>& P, const CmVals& v, std::vector<double>& Q, CmShape& st)
{
    const size_t n = P.size() / 3;
    Q = P;
    st = CmShape{};
    if (n < 20)
        return;
    double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
    for (size_t i = 0; i < n; ++i)
        for (int k = 0; k < 3; ++k)
            lo[k] = std::min(lo[k], P[3 * i + k]), hi[k] = std::max(hi[k], P[3 * i + k]);
    // the torso's half width: the 80th percentile of |X| in the chest (clamped 12..26 cm); beyond it, the arms
    double shoulder = 0.18;
    {
        std::vector<double> band;
        for (size_t i = 0; i < n; ++i)
            if (P[3 * i + 2] >= 0.25 && P[3 * i + 2] <= 0.42)
                band.push_back(std::fabs(P[3 * i]));
        if (band.size() >= 20) {
            const size_t k = size_t(0.8 * double(band.size() - 1));
            std::nth_element(band.begin(), band.begin() + k, band.end());
            shoulder = std::clamp(band[k], 0.12, 0.26);
        }
    }
    const bool arms = hi[2] > 0.25 && std::max(std::fabs(lo[0]), std::fabs(hi[0])) > shoulder + 0.10;
    std::vector<float> armw(n, 0.f);
    if (arms)
        for (size_t i = 0; i < n; ++i)
            if (P[3 * i + 2] > 0.10)
                armw[i] = static_cast<float>(std::clamp((std::fabs(P[3 * i]) - shoulder) / 0.04, 0.0, 1.0));
    // Below Z 0.10 an arm hanging down (A pose: the forearm and cuff beside the hips) is followed slice by slice (3 cm)
    // from the arm points just above, for as long as it stands apart from the torso by 3 cm or more. Where the two meet,
    // or the trail is lost for two slices, it stops: what is below counts as body (as made, nothing torn apart).
    if (arms)
        for (int side = -1; side <= 1; side += 2) {
            double a = 1e9, b = -1e9;  // the arm's |X| range in the slice above
            for (size_t i = 0; i < n; ++i)
                if (armw[i] >= 1.f && P[3 * i] * side > 0 && P[3 * i + 2] > 0.10 && P[3 * i + 2] <= 0.13)
                    a = std::min(a, std::fabs(P[3 * i])), b = std::max(b, std::fabs(P[3 * i]));
            if (a > b)
                continue;
            int lost = 0;
            for (int s = 0; s < 10 && lost < 2; ++s) {
                const double top = 0.10 - 0.03 * s, bottom = top - 0.03;
                double torso = -1, cmin = 1e9, cmax = -1e9;
                size_t cn = 0;
                for (size_t i = 0; i < n; ++i) {
                    const double z = P[3 * i + 2], x = std::fabs(P[3 * i]);
                    if (P[3 * i] * side <= 0 || z <= bottom || z > top)
                        continue;
                    if (x >= a - 0.04)
                        cmin = std::min(cmin, x), cmax = std::max(cmax, x), ++cn;
                    else
                        torso = std::max(torso, x);
                }
                if (!cn) {
                    ++lost;
                    continue;
                }
                if (torso >= 0 && cmin - torso < 0.03)
                    break;  // the arm meets the body here: not told apart
                lost = 0;
                for (size_t i = 0; i < n; ++i) {
                    const double z = P[3 * i + 2];
                    if (P[3 * i] * side > 0 && z > bottom && z <= top && std::fabs(P[3 * i]) >= a - 0.04)
                        armw[i] = 1.f;
                }
                a = cmin, b = cmax;
            }
        }
    constexpr double SLAB = 0.015;
    // sleeves: per side, slices along the arm's own line (its main direction)
    const float sl = v[CM_ALL] + v[CM_SLEEVES];
    if (arms && sl != 0)
        for (int side = -1; side <= 1; side += 2) {
            std::vector<size_t> idx;
            for (size_t i = 0; i < n; ++i)
                if (armw[i] > 0 && P[3 * i] * side > 0)
                    idx.push_back(i);
            if (idx.size() < 20)
                continue;
            double c[3] = {0, 0, 0};
            for (size_t i : idx)
                for (int k = 0; k < 3; ++k)
                    c[k] += P[3 * i + k];
            for (double& x : c)
                x /= double(idx.size());
            double C[3][3] = {};
            for (size_t i : idx) {
                const double d[3] = {P[3 * i] - c[0], P[3 * i + 1] - c[1], P[3 * i + 2] - c[2]};
                for (int r = 0; r < 3; ++r)
                    for (int s = 0; s < 3; ++s)
                        C[r][s] += d[r] * d[s];
            }
            double ax[3] = {1, 0, 0};  // power iteration, starting along the side
            for (int it = 0; it < 60; ++it) {
                double w[3] = {0, 0, 0};
                for (int r = 0; r < 3; ++r)
                    for (int s = 0; s < 3; ++s)
                        w[r] += C[r][s] * ax[s];
                const double m = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
                if (!(m > 0))
                    break;
                for (int r = 0; r < 3; ++r)
                    ax[r] = w[r] / m;
            }
            std::map<long, std::array<double, 4>> bins;  // slice -> sum x, y, z, count
            const auto slice = [&](size_t i) {
                const double t = (P[3 * i] - c[0]) * ax[0] + (P[3 * i + 1] - c[1]) * ax[1] + (P[3 * i + 2] - c[2]) * ax[2];
                return static_cast<long>(std::floor(t / SLAB));
            };
            for (size_t i : idx) {
                auto& s = bins[slice(i)];
                s[0] += P[3 * i], s[1] += P[3 * i + 1], s[2] += P[3 * i + 2], s[3] += 1;
            }
            for (size_t i : idx) {
                const auto& s = bins[slice(i)];
                const double cb[3] = {s[0] / s[3], s[1] / s[3], s[2] / s[3]};
                const double d[3] = {P[3 * i] - cb[0], P[3 * i + 1] - cb[1], P[3 * i + 2] - cb[2]};
                const double along = d[0] * ax[0] + d[1] * ax[1] + d[2] * ax[2];
                const double rad[3] = {d[0] - along * ax[0], d[1] - along * ax[1], d[2] - along * ax[2]};
                const double r = std::sqrt(rad[0] * rad[0] + rad[1] * rad[1] + rad[2] * rad[2]);
                if (r < 1e-4)
                    continue;
                const double nr = std::max(r + double(sl) * armw[i], 0.3 * r);
                for (int k = 0; k < 3; ++k)
                    Q[3 * i + k] = cb[k] + along * ax[k] + rad[k] * nr / r;
            }
        }
    // the body part: per height slice; where the legs stand apart (no points near the middle), one slice per leg
    const bool body = v[CM_ALL] != 0 || v[CM_CHEST] != 0 || v[CM_WAIST] != 0 || v[CM_HIPS] != 0 || v[CM_LEGS] != 0;
    if (body) {
        std::map<long, std::vector<size_t>> bins;
        for (size_t i = 0; i < n; ++i)
            if (armw[i] < 1.f)
                bins[static_cast<long>(std::floor(P[3 * i + 2] / SLAB))].push_back(i);
        for (auto& [kb, idx] : bins) {
            size_t mid = 0, left = 0, right = 0;
            for (size_t i : idx) {
                const double x = P[3 * i];
                mid += std::fabs(x) < 0.015;
                left += x < 0;
                right += x > 0;
            }
            const bool split = (kb + 0.5) * SLAB < -0.12 && mid * 33 < idx.size() && left >= 8 && right >= 8;
            for (int part = 0; part < (split ? 2 : 1); ++part) {
                double cx = 0, cy = 0;
                size_t m = 0;
                for (size_t i : idx)
                    if (!split || (part == 0) == (P[3 * i] < 0))
                        if (armw[i] == 0.f) {
                            cx += P[3 * i], cy += P[3 * i + 1];
                            ++m;
                        }
                if (!m)
                    for (size_t i : idx)
                        if (!split || (part == 0) == (P[3 * i] < 0)) {
                            cx += P[3 * i], cy += P[3 * i + 1];
                            ++m;
                        }
                if (!m)
                    continue;
                cx /= double(m), cy /= double(m);
                for (size_t i : idx) {
                    if (split && (part == 0) != (P[3 * i] < 0))
                        continue;
                    const float z = static_cast<float>(P[3 * i + 2]);
                    const double d = (double(v[CM_ALL]) + v[CM_CHEST] * cm_w_chest(z) + v[CM_WAIST] * cm_w_waist(z) + v[CM_HIPS] * cm_w_hips(z) + v[CM_LEGS] * cm_w_legs(z)) *
                                     (1.0 - armw[i]);
                    if (d == 0)
                        continue;
                    const double dx = Q[3 * i] - cx, dy = Q[3 * i + 1] - cy, r = std::sqrt(dx * dx + dy * dy);
                    if (r < 1e-4)
                        continue;
                    const double nr = std::max(r + d, 0.3 * r);
                    Q[3 * i] = cx + dx * nr / r;
                    Q[3 * i + 1] = cy + dy * nr / r;
                }
            }
        }
    }
    for (size_t i = 0; i < n; ++i) {
        const double dx = Q[3 * i] - P[3 * i], dy = Q[3 * i + 1] - P[3 * i + 1], dz = Q[3 * i + 2] - P[3 * i + 2];
        const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!std::isfinite(d)) {
            for (int k = 0; k < 3; ++k)
                Q[3 * i + k] = P[3 * i + k];
            continue;
        }
        if (d > 1e-6) {
            ++st.moved;
            st.most = std::max(st.most, static_cast<float>(d));
        }
    }
}
// New words for level L at values v (from the game's own words). hdr: the header the words are for (the game's own,
// or a wider box when looser leaves it and the box switch is on). False: nothing to change.
bool cm_words(const CmLod& L, const CmVals& v, std::vector<uint64_t>& out, uint8_t* hdr, CmShape& st, bool may_widen)
{
    memcpy(hdr, L.hdr, 0x80);
    std::vector<double> P(size_t(L.n) * 3), Q;
    for (uint32_t i = 0; i < L.n; ++i)
        cm_dec(L, L.orig[i], &P[3 * i]);
    cm_shape(P, v, Q, st);
    out = L.orig;
    if (!st.moved)
        return false;
    // the box of the new shape against the block's box (slot order 0 Z, 1 X, 2 Y)
    float base[3], step[3];
    memcpy(base, L.hdr + 0x60, 12), memcpy(step, L.hdr + 0x70, 12);
    const double top[3] = {16777215.0, 16777215.0, 65535.0};
    double need_lo[3] = {base[0], base[1], base[2]}, need_hi[3];
    for (int k = 0; k < 3; ++k)
        need_hi[k] = base[k] + step[k] * top[k];
    bool out_of_box = false;
    for (uint32_t i = 0; i < L.n; ++i) {
        const double s[3] = {Q[3 * i + 2], Q[3 * i], Q[3 * i + 1]};
        for (int k = 0; k < 3; ++k)
            if (s[k] < need_lo[k] || s[k] > need_hi[k]) {
                out_of_box = true;
                need_lo[k] = std::min(need_lo[k], s[k]), need_hi[k] = std::max(need_hi[k], s[k]);
            }
    }
    if (out_of_box && may_widen) {  // a box 5 mm wider than the new shape on the sides it left
        for (int k = 0; k < 3; ++k) {
            const double l = need_lo[k] < base[k] ? need_lo[k] - 0.005 : base[k];
            const double h = need_hi[k] > base[k] + step[k] * top[k] ? need_hi[k] + 0.005 : base[k] + step[k] * top[k];
            const float nb = static_cast<float>(l), ns = static_cast<float>((h - l) / top[k]);
            memcpy(hdr + 0x60 + 4 * k, &nb, 4);
            memcpy(hdr + 0x70 + 4 * k, &ns, 4);
        }
    }
    const bool new_box = memcmp(hdr, L.hdr, 0x80) != 0;
    for (uint32_t i = 0; i < L.n; ++i) {
        const double* q = &Q[3 * i];
        const double* p = &P[3 * i];
        if (!new_box && q[0] == p[0] && q[1] == p[1] && q[2] == p[2])
            continue;  // untouched: the game's own word, bit for bit
        out[i] = cm_enc(hdr, q, st.clamped);
    }
    return true;
}
// Puts words (and the header, when it is not the one in the block) into level L, if it still holds exactly what we left.
bool cm_put(CmLod& L, const std::vector<uint64_t>& words, const uint8_t* hdr, const char* what)
{
    if (!hdr || !L.n || words.size()!=L.n) return false;
    const std::vector<uint64_t>& expect = L.mine ? L.cur : L.orig;
    if (!cm_holds(L, L.mine ? L.hdr_now : L.hdr, expect)) {
        logf("cloth shape: piece %u level %p does not hold what was left in it - nothing written (%s)", L.el, reinterpret_cast<void*>(L.at), what);
        return false;
    }
    const bool hdr_change = memcmp(hdr, L.mine ? L.hdr_now : L.hdr, 0x80) != 0;
    // a wider box: the words for it first, then the box (each in one go; the game draws at most one frame in between)
    if (!fm_write(L.at + 0x80, reinterpret_cast<const uint8_t*>(words.data()), size_t(L.n) * 8) ||
        (hdr_change && (!fm_write(L.at + 0x60, hdr + 0x60, 12) || !fm_write(L.at + 0x70, hdr + 0x70, 12)))) {
        logf("cloth shape: writing piece %u level %p faulted (%s) - what is in it now is never taken for the game's own", L.el, reinterpret_cast<void*>(L.at), what);
        std::vector<uint64_t> now(L.n);
        if (fm_copy(now.data(), L.at + 0x80, size_t(L.n) * 8) && now != L.orig)
            cm_lost_put(L.at, cm_hash(now));
        return false;
    }
    uint8_t hb[0x80];
    memcpy(hb, L.mine ? L.hdr_now : L.hdr, 0x80);
    memcpy(hb + 0x60, hdr + 0x60, 12), memcpy(hb + 0x70, hdr + 0x70, 12);
    const bool back = words == L.orig && !memcmp(hb, L.hdr, 0x80);
    L.cur = words;
    memcpy(L.hdr_now, hb, 0x80);
    L.mine = !back;
    if (!cm_holds(L, L.hdr_now, L.cur)) {
        logf("cloth shape: piece %u level %p changed during readback (%s)", L.el, reinterpret_cast<void*>(L.at), what);
        cm_lose(L.at,L.orig,L.cur);
        L.mine=false;
        return false;
    }
    if (L.mine) {
        CmOurs& o = g_cm_ours[L.at];
        o.orig = L.orig, o.cur = L.cur;
        memcpy(o.hdr, L.hdr, 0x80), memcpy(o.hdr_now, L.hdr_now, 0x80);
    } else
        g_cm_ours.erase(L.at);
    return true;
}
// the game's own words (and box) back into every level of the piece that still holds exactly ours
int cm_give_back(CmPiece& P, const char* why)
{
    int n = 0;
    for (CmLod& L : P.lods) {
        if (!L.mine)
            continue;
        if (cm_put(L, L.orig, L.hdr, why))
            ++n;
        else
            cm_lose(L.at, L.orig, L.cur), L.mine = false;
    }
    P.has_applied = false;
    return n;
}
const CmVals* cm_want(const CmPiece& P)
{
    if (P.kind == 0)
        return nullptr;
    const auto it = g_cm_v.find(P.id);
    return it != g_cm_v.end() ? &it->second : nullptr;
}
// Brings the piece to the wanted shape (all levels); logs once per change.
void cm_apply(CmPiece& P)
{
    static const CmVals zero{};
    const CmVals* w = cm_want(P);
    CmVals v = w ? *w : zero;
    for (int r = 0; r < CM_N; ++r) {
        v[r] = std::clamp(v[r], CM_LO, CM_HI);
        if (!P.regions[r] && P.kind != 0)
            v[r] = 0;
    }
    const bool widen = false;
    if (!widen)
        for (float& x : v)
            x = std::min(x, 0.f);  // looser leaves the box: only with the box switch
    if ((P.has_applied && v==P.applied) || g_now<P.retry_at) return;
    const bool none=v==zero;
    if (none && !P.unsettled && std::none_of(P.lods.begin(),P.lods.end(),[](const auto& l){return l.mine;})) {
        P.applied=v;
        P.has_applied=true;
        return;
    }
    struct Change {
        std::vector<uint64_t> before,after;
        uint8_t oldHeader[0x80]{},header[0x80]{};
        bool needed=false;
    };
    std::vector<Change> plan(P.lods.size());
    int done=0,boxes=0;
    uint32_t moved=0,clamped=0;
    float most=0;
    for (size_t i=0;i<P.lods.size();++i) {
        const auto& L=P.lods[i];
        auto& step=plan[i];
        if (!L.n || L.orig.size()!=L.n) continue; // rejected by preflight below
        step.before=L.mine ? L.cur : L.orig;
        memcpy(step.oldHeader,L.mine ? L.hdr_now : L.hdr,0x80);
        CmShape st{};
        if (none || !cm_words(L,v,step.after,step.header,st,widen)) {
            step.after=L.orig;
            memcpy(step.header,L.hdr,0x80);
        }
        step.needed=step.before!=step.after || memcmp(step.oldHeader,step.header,0x80);
        moved+=st.moved;
        clamped+=st.clamped;
        most=std::max(most,st.most);
        boxes+=memcmp(step.header,L.hdr,0x80)!=0;
    }
    const auto result=modmee::mesh::submit(P.lods.size(),[&](size_t i) {
        const auto& l=P.lods[i];
        return l.orig.size()==l.n && cm_holds(l,l.mine ? l.hdr_now : l.hdr,l.mine ? l.cur : l.orig);
    },[&](size_t i) {
        const auto& step=plan[i];
        if (!step.needed) return true;
        if (!cm_put(P.lods[i],step.after,step.header,none ? "restore" : "shape")) return false;
        ++done;
        return true;
    },[&](size_t i) {
        const auto& step=plan[i];
        return !step.needed || cm_put(P.lods[i],step.before,step.oldHeader,"restore previous shape");
    });
    P.unsettled=result!=modmee::mesh::Outcome::Applied;
    P.has_applied=!P.unsettled;
    if (P.unsettled) {
        P.retry_at=g_now+1.0;
        logf("cloth shape: piece %u not confirmed, result %d",P.el,int(result));
        return;
    }
    P.retry_at=0;
    P.applied=v;
    if (none) return;
    static double next_log = 0;
    if (g_now >= next_log || clamped || boxes) {
        next_log = g_now + 2.0;
        char vals[160] = {};
        size_t o = 0;
        for (int r = 0; r < CM_N && o < sizeof vals - 24; ++r)
            if (v[r] != 0)
                o += static_cast<size_t>(std::max(0, snprintf(vals + o, sizeof vals - o, "%s%s %+.0f mm", o ? ", " : "", CM_CTLS[r].key, v[r] * 1000.f)));
        logf("cloth shape: piece %u (%s) reshaped (%s) - %d of %zu levels written, %u points moved, at most %.1f mm%s%s", P.el, cm_kind_name(P.kind), vals, done, P.lods.size(), moved,
             most * 1000.f, clamped ? ", some points kept inside the box" : "", boxes ? ", box widened" : "");
    }
}
// still what we left there? false: the level was dropped (the game loaded it anew); true and *again: the game put its
// own words back, ours go in again
bool cm_check(CmPiece& P, bool* again)
{
    for (CmLod& L : P.lods) {
        if (cm_holds(L, L.mine ? L.hdr_now : L.hdr, L.mine ? L.cur : L.orig))
            continue;
        if (L.mine && cm_holds(L, L.hdr, L.orig)) {
            L.mine = false;  // the game put its own back
            g_cm_ours.erase(L.at);
            *again = true;
            continue;
        }
        return false;
    }
    return true;
}
bool bs_game_switching();  // bodyswap.inc
// Game thread, every tick: who wears what (once a second), the wanted shapes in, the game's own back where a piece went.
// rest: the editor works on another body (nothing written); open: the editor is open (the list is kept current).
void cm_tick(bool rest, bool open)
{
    static double next_scan = 0, last_tick = 0, next_find = 0;
    static uint32_t who_seen = 0;
    static uintptr_t ped_seen = 0;
    static bool scanned=false;
    static uint32_t load_seen=0;
    const bool gap = last_tick > 0 && g_now - last_tick > 1.0;
    last_tick = g_now;
    if (rest || g_load_now || bs_game_switching() || gap || g_who_played != who_seen || load_seen!=g_load_over_gen) {
        load_seen=g_load_over_gen;
        scanned=false;
        // a load or a switch moves the pieces' memory: nothing is written now, nor for 8 s after; then looked at again
        if (!g_cm.empty() && g_now >= g_cm_quiet_until)
            logf("cloth shape: %s - the clothes are left alone until 8 s after it, then looked at again",
                 rest ? "the editor works on another body" : gap ? "the mod's ticks stopped (a load or a pause)" : "the game switches the played character or loads");
        who_seen = g_who_played;
        g_cm_quiet_until = g_now + 8.0;
        next_scan = 0;
        return;
    }
    if (g_now < g_cm_quiet_until)
        return;
    bool any_want = !g_cm_v.empty() || !g_cm_ours.empty();
    if (!any_want && !open && !g_cm_dirty)
        return;  // nothing chosen, nothing of ours in the game, the editor closed: the walk is not needed
    // g4v 12-11 (owner: light flicker; pictures no tick fell on 9-22 % from the g4k load): with the editor open and nothing
    // chosen, the worn pieces were walked and every level of every piece copied each second - only while the "Shape of
    // the clothes" rows are on the page now
    if (!any_want && open && !g_cm_dirty && g_now - g_cm_rows_at > 2.0)
        return;
    const uintptr_t ped = player_ptr();
    if (g_now >= next_scan || ped != ped_seen || g_cm_dirty) {
        scanned=false;
        next_scan = g_now + 1.0;
        if (g_fm_blobs.empty()) {  // the resource memory is told by a story head: look for one (at most every 10 s)
            if (g_fmf.state.load() == 0 && g_now >= next_find) {
                next_find = g_now + 10.0;
                fm_find_start(false);
            }
            return;
        }
        std::vector<CmCand> c;
        std::string why;
        if (!cm_walk(ped, c, why))
            return;  // the body is not readable this moment: what we hold stays as it is, looked at next second
        std::vector<CmPiece> now;
        cm_build(c, now, false, nullptr);  // blocks that hold our shape are judged by the game's words we kept
        if (!ped || ped!=player_ptr() || load_seen!=g_load_over_gen || who_seen!=g_who_played) return;
        scanned=true;
        ped_seen = ped;
        g_cm_dirty = false;
        const auto same = [](const CmPiece& a, const CmPiece& b) {
            return a.id == b.id && a.lods.size() == b.lods.size() &&
                   std::equal(a.lods.begin(), a.lods.end(), b.lods.begin(), [](const CmLod& x, const CmLod& y) { return x.at == y.at; });
        };
        // pieces no longer worn (or no longer told beyond doubt): the game's own back where ours is still exactly in
        for (CmPiece& old : g_cm)
            if (std::none_of(now.begin(), now.end(), [&](const CmPiece& p) { return same(p, old); }) &&
                std::any_of(old.lods.begin(), old.lods.end(), [](const CmLod& l) { return l.mine; })) {
                const int n = cm_give_back(old, "the piece is no longer worn");
                logf("cloth shape: piece %u (%s) is no longer worn as it was - %d level%s back as the game made it", old.el, cm_kind_name(old.kind), n, n == 1 ? "" : "s");
            }
        // pieces kept: their state carries on; new ones start from what cm_build read
        for (CmPiece& p : now) {
            const auto it = std::find_if(g_cm.begin(), g_cm.end(), [&](const CmPiece& o) { return same(o, p); });
            if (it != g_cm.end()) {
                const uint32_t el = p.el;  // the index in the body's list now (it closes up when a piece goes)
                p = std::move(*it);
                p.el = el;
                for (CmLod& l : p.lods)
                    l.el = el;
                continue;
            }
            if (cm_want(p))
                logf("cloth shape: piece %u (%s, %u points) is worn - its saved shape goes on", p.el, cm_kind_name(p.kind), p.lods[0].n);
        }
        g_cm = std::move(now);
        // blocks of ours that no piece holds any more (the piece went and its levels could not be given back above)
        for (auto o = g_cm_ours.begin(); o != g_cm_ours.end();) {
            const bool held = std::any_of(g_cm.begin(), g_cm.end(), [&](const CmPiece& p) {
                return std::any_of(p.lods.begin(), p.lods.end(), [&](const CmLod& l) { return l.at == o->first && l.mine; });
            });
            if (held) {
                ++o;
                continue;
            }
            const uintptr_t at = o->first;
            const CmOurs gone = std::move(o->second);
            o = g_cm_ours.erase(o);
            cm_lose(at, gone.orig, gone.cur);
        }
        // the editor's choice follows its piece
        if (g_cm_sel_id) {
            int k = 0;
            for (const CmPiece& p : g_cm)
                if (p.kind) {
                    if (p.id == g_cm_sel_id)
                        g_cm_sel = k;
                    ++k;
                }
        }
        // held pieces: still what we left? (the game may put its own words back, or load the piece anew)
        for (size_t i = 0; i < g_cm.size();) {
            bool again = false;
            if (!cm_check(g_cm[i], &again)) {
                // the other levels that still hold exactly ours get the game's own back (else our shape would be taken
                // for the game's own on the next look); the changed one is not touched
                const int n = cm_give_back(g_cm[i], "another level of the piece changed");
                logf("cloth shape: piece %u holds other words now (the game loaded it anew) - nothing written into it, %d level%s back as the game made it, looked at again",
                     g_cm[i].el, n, n == 1 ? "" : "s");
                g_cm.erase(g_cm.begin() + static_cast<std::ptrdiff_t>(i));
                next_scan = 0;
                continue;
            }
            if (again) {
                logf("cloth shape: piece %u has the game's own words again - its shape goes on again", g_cm[i].el);
                g_cm[i].has_applied = false;
            }
            ++i;
        }
    }
    if (!scanned || !ped || ped!=ped_seen) return;
    for (CmPiece& P : g_cm) cm_apply(P);
}
// the pieces the editor offers (with rows)
std::vector<CmPiece*> cm_offered()
{
    std::vector<CmPiece*> v;
    for (CmPiece& p : g_cm)
        if (p.kind)
            v.push_back(&p);
    return v;
}
CmPiece* cm_selected()
{
    auto v = cm_offered();
    if (v.empty())
        return nullptr;
    g_cm_sel = std::clamp(g_cm_sel, 0, static_cast<int>(v.size()) - 1);
    g_cm_sel_id = v[g_cm_sel]->id;
    return v[g_cm_sel];
}
float cm_value(const CmPiece& P, int r)
{
    const auto it = g_cm_v.find(P.id);
    return it != g_cm_v.end() ? it->second[r] : 0.f;
}
void cm_set_value(const CmPiece& P, int r, float v)
{
    CmVals& x = g_cm_v[P.id];
    x[r] = v;
    if (std::all_of(x.begin(), x.end(), [](float f) { return f == 0; }))
        g_cm_v.erase(P.id);
}
float cm_hi()
{
    return 0.f;
}
// character file: "cloth <piece id> <row> <metres>"
void cm_write(FILE* f)
{
    for (const auto& [id, v] : g_cm_v)
        for (int r = 0; r < CM_N; ++r)
            if (v[r] != 0)
                fprintf(f, "cloth %016llx %s %.4f\n", static_cast<unsigned long long>(id), CM_CTLS[r].key, v[r]);
}
bool cm_read_line(const char* line)
{
    unsigned long long id = 0;
    char key[40] = {};
    float v = 0;
    if (sscanf(line, "cloth %llx %39s %f", &id, key, &v) != 3)
        return false;
    if (std::isfinite(v) && id && g_cm_v.size() < 400)
        for (int r = 0; r < CM_N; ++r)
            if (!strcmp(key, CM_CTLS[r].key) && v != 0)
                g_cm_v[id][r] = std::clamp(v, CM_LO, CM_HI);
    return true;
}
void cm_shutdown()
{
    // A reload keeps the game running: the game's own words back first (only where ours are still exactly in).
    int n = 0;
    for (CmPiece& P : g_cm)
        n += cm_give_back(P, "unload");
    if (n)
        logf("cloth shape: %d level%s back as the game made it before the unload", n, n == 1 ? "" : "s");
    if (!g_cm_lost.empty())
        logf("cloth shape: %zu level%s still hold words of ours that could not be given back (the game changed them around ours); "
             "the next load of the mod cannot tell them from the game's own", g_cm_lost.size(), g_cm_lost.size() == 1 ? "" : "s");
    g_cm.clear();
    g_cm_ours.clear();
    g_cm_lost.clear();
}


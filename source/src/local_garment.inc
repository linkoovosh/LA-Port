// Private local wardrobe importer. Only fitted garments from the local
// converter may enter this path. No replacement of an existing item.
#include "garment_picture.inc"  // a garment's own colour picture (garment_picture=1)
namespace ai {
constexpr uintptr_t RVA_MGR = 0x0AB566B0u, RVA_CATS = 0x0AB566C0u, RVA_LOCK = 0x098D4618u, RVA_LOCK_FN = 0x00004B40u,
                    RVA_UNLOCK_FN = 0x04D9DAB0u, RVA_INSERT = 0x03E4A090u, RVA_REMOVE = 0x03E4A410u, RVA_REGISTER = 0x0258E220u,
                    RVA_OBJ_A = 0x0655B740u, RVA_OBJ_C = 0x0655B780u;
constexpr size_t ITEM = 0x58u, STATE = 0xB8u, GROUP = 0xD0u;
constexpr uint32_t BAD_REG = 0x0FFFFFFFu;

// the game's string hash (lower-cased), as mkaddon.py
uint32_t joaat(const char* s)
{
    uint32_t h = 0;
    for (; *s; ++s) {
        h += static_cast<uint8_t>(tolower(static_cast<unsigned char>(*s)));
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
using LockFn = void (*)(void*);
using InsertFn = void (*)(uint8_t, const void*);
using RemoveFn = void (*)(void*, uint8_t, uint32_t);
using RegisterFn = void (*)(uint32_t*, uint32_t);

// --- the game calls, each under SEH (plain data only in these functions: MSVC __try) ---
bool seh_lock(bool on)
{
    auto f = reinterpret_cast<LockFn>(g_base + (on ? RVA_LOCK_FN : RVA_UNLOCK_FN));
    __try {
        f(reinterpret_cast<void*>(g_base + RVA_LOCK));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool seh_insert(const void* rec)
{
    auto f = reinterpret_cast<InsertFn>(g_base + RVA_INSERT);
    __try {
        f(0, rec);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool seh_remove(uint32_t h)
{
    auto f = reinterpret_cast<RemoveFn>(g_base + RVA_REMOVE);
    __try {
        f(reinterpret_cast<void*>(g_base + RVA_MGR), 0, h);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool seh_register(uint32_t raw, uint32_t* out)
{
    auto f = reinterpret_cast<RegisterFn>(g_base + RVA_REGISTER);
    *out = 0xFFFFFFFFu;
    __try {
        f(out, raw);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = 0xFFFFFFFFu;
        return false;
    }
}
bool seh_write64(uintptr_t a, uint64_t v)
{
    if (a < 0x10000)
        return false;
    __try {
        *reinterpret_cast<volatile uint64_t*>(a) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// the list's lock for one scope (recursive: the insert / remove take it again inside)
struct Lock {
    bool held = false;
    Lock() { held = seh_lock(true); }
    ~Lock()
    {
        if (held)
            seh_lock(false);
    }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

// --- the human item list (body type 0) ---
struct Cat {
    uintptr_t dense = 0, groups = 0;
    uint32_t cnt = 0, ngroups = 0;
};
bool cat_read(Cat& c)
{
    uintptr_t cats = 0;
    uint8_t ready = 0;
    return rd(g_base + RVA_CATS, cats) && cats && rd(cats + 0x0C, c.cnt) && rd(cats + 0x10, c.dense) && rd(cats + 0x18, c.ngroups) &&
           rd(cats + 0x20, c.groups) && rd(cats + 0x28, ready) && ready == 1 && c.dense && c.groups && c.ngroups && c.ngroups <= 200000 &&
           (c.ngroups & (c.ngroups - 1)) == 0 && c.cnt && c.cnt <= 1000000;
}
// the dense entry of h (0: none). The game's own probe: group (h >> 7) & (n - 1), control byte h & 0x7f, the next group
// until one with a free place (backward-shift erase: no tombstones). scan: every group (to be sure a hash is NOT there).
uintptr_t cat_find(const Cat& c, uint32_t h, uint16_t* ref = nullptr, bool scan = false)
{
    uint8_t g[GROUP];
    const uint32_t start = (h >> 7) & (c.ngroups - 1);
    const uint8_t ctl = static_cast<uint8_t>(h & 0x7f);
    for (uint32_t i = 0; i < c.ngroups; ++i) {
        const uint32_t gi = scan ? i : (start + i) & (c.ngroups - 1);
        if (!safe_read(c.groups + size_t(gi) * GROUP, g, sizeof g))
            return 0;
        bool free_place = false;
        for (int k = 0; k < 16; ++k) {
            if (g[k] >= 0x80) {
                free_place = true;
                continue;
            }
            if (g[k] != ctl)
                continue;
            uint32_t eh = 0, idx = 0;
            uint16_t rc = 0;
            memcpy(&eh, g + 0x10 + k * 12, 4);
            if (eh != h)
                continue;
            memcpy(&idx, g + 0x10 + k * 12 + 4, 4);
            memcpy(&rc, g + 0x10 + k * 12 + 8, 2);
            if (idx >= c.cnt)
                return 0;
            if (ref)
                *ref = rc;
            return c.dense + size_t(idx) * ITEM;
        }
        if (free_place && !scan)
            return 0;
    }
    return 0;
}

// --- the kit's plan (additem.txt) ---
struct PFile {
    std::string name;  // file name (.zdd)
    uint64_t bytes = 0;
};
struct PMap {
    uint64_t from = 0, to = 0;
    std::string stem;
};
struct PItem {
    std::string tag, label, kit_name;
    uint32_t kit = 0, donor = 0;
    uint8_t sex = 0;
    std::vector<PFile> files;
    std::vector<PMap> map;
    garment_name::Look look;  // the garment's own picture (garment_picture.inc); empty: the donor's, as until 0.42.0
};
// a piece added this session
struct Added {
    std::string name, tag, label, kit_name;
    uint32_t kit = 0, donor = 0, place = 0, v = WD_BASE;
    uint8_t sex = 0;
    int kind = -1;
    bool in_cat = false;
    int states = 0, patched = 0, names = 0;
    std::vector<uint32_t> bumped;  // template entries given one more reference (one remove each)
    struct F {
        std::string stem;
        imp::Meta m;
        uint32_t str = imp::BAD_STR;
        std::string how;
    };
    std::vector<F> files;
    std::filesystem::path live;
    // ADDFIX host route
    struct H {
        uint32_t str = imp::BAD_STR, handle = 0;  // the slot and the game's own handle / resource flag (given back on remove)
        uint8_t rsc = 0;
        std::string stem, base;
    };
    std::vector<H> held;
    std::vector<std::string> host_of;                   // "kit base -> host" (status)
    std::unordered_map<std::string, uint64_t> host_to;  // kit base stem -> the host base name64 the states get
    int mode = 0;                                       // 0 full, 1 plain copy (nothing written), 2 states only
    uint64_t picture = 0;                               // the colour picture its states name when it is one of our own
};
std::vector<Added> g_items;
std::string g_add_why;  // INGAME-IMPORT: the last add's refusal / NOT-added reason (import_ui.inc shows it in F5)
std::unordered_set<uint32_t> g_known;  // every import hash ever added (modmee_garment_known.txt)
bool g_known_read = false;
std::atomic<int> g_gen{0};  // (garment_ahead.inc makes live folders beside the game)
struct Rm {
    int st = 0;  // 1 waiting until the played one no longer wears them
    std::vector<uint32_t> kits;
    vise::NativeHandle me{};
    double t0 = 0, next = 0;
} g_rm;

std::filesystem::path known_file() { return g_dir / L"modmee_garment_known.txt"; }
void known_read()
{
    if (g_known_read)
        return;
    g_known_read = true;
    for (const auto& line : sc_split(sc_read_file(known_file()), '\n')) {
        const std::string l = trim(line);
        if (l.empty() || l[0] == '#')
            continue;
        if (const uint32_t h = static_cast<uint32_t>(strtoul(l.c_str(), nullptr, 16)))
            g_known.insert(h);
    }
    if (!g_known.empty())
        logf("additem: %zu imported piece(s) known from earlier sessions (a saved set holding one goes on without it until it is added again)", g_known.size());
}
void known_add(const Added& a)
{
    known_read();
    if (!g_known.insert(a.kit).second)
        return;
    if (FILE* f = _wfopen(known_file().c_str(), L"ab")) {
        fprintf(f, "%08x %s %s\n", a.kit, a.kit_name.c_str(), a.label.c_str());
        fclose(f);
    }
}
Added* added(uint32_t kit)
{
    for (auto& a : g_items)
        if (a.kit == kit)
            return &a;
    return nullptr;
}
std::filesystem::path plan_dir(const std::string& a)
{
    if (a.find(':') != std::string::npos || a.find('\\') != std::string::npos || a.find('/') != std::string::npos) {
        const std::wstring w = ix_w(a);  // (a path from the converters is UTF-8)
        return w.empty() ? std::filesystem::path(a) : std::filesystem::path(w);
    }
    return imp::kit_dir() / ("additem-" + a);
}
bool plan_read(const std::filesystem::path& dir, std::vector<PItem>& out, std::string& why)
{
    const std::string t = sc_read_file(dir / L"additem.txt");
    if (t.empty()) {
        why = "no additem.txt in the folder (mkaddon.py makes it)";
        return false;
    }
    PItem* cur = nullptr;
    for (const auto& line : sc_split(t, '\n')) {
        const std::string l = trim(line);
        if (l.empty() || l[0] == '#')
            continue;
        const auto sp = l.find(' ');
        const std::string key = l.substr(0, sp), rest = sp == std::string::npos ? std::string() : trim(l.substr(sp + 1));
        if (key == "item") {
            out.emplace_back();
            cur = &out.back();
            cur->tag = rest;
            continue;
        }
        if (key == "end") {
            cur = nullptr;
            continue;
        }
        if (!cur) {
            why = "a line outside item ... end: " + l;
            return false;
        }
        const auto w = sc_split(rest, ' ');
        if (key == "label")
            cur->label = rest;
        else if (key == "kit" && w.size() >= 2)
            cur->kit = static_cast<uint32_t>(strtoul(w[0].c_str(), nullptr, 16)), cur->kit_name = imp::lower(w[1]);
        else if (key == "donor")
            cur->donor = static_cast<uint32_t>(strtoul(rest.c_str(), nullptr, 16));
        else if (key == "sex")
            cur->sex = static_cast<uint8_t>(atoi(rest.c_str()));
        else if (key == "file" && w.size() >= 2)
            cur->files.push_back(PFile{imp::lower(w[0]), strtoull(w[1].c_str(), nullptr, 10)});
        else if (key == "map" && w.size() >= 3)
            cur->map.push_back(PMap{strtoull(w[0].c_str(), nullptr, 16), strtoull(w[2].c_str(), nullptr, 16), imp::lower(w[1])});
    }
    for (const auto& it : out) {
        const char* bad = !it.kit || it.kit_name.rfind("modmee_imp_", 0) != 0 ? "kit line missing or not a modmee_imp_ name" : !it.donor ? "donor line missing" :
                          it.files.empty() ? "no file lines" : it.map.empty() ? "no map lines" : it.sex > 2 ? "sex is 0, 1 or 2" :
                          it.label.empty() ? "no label" : nullptr;
        if (bad) {
            why = "item " + it.tag + ": " + bad;
            return false;
        }
        if (joaat(it.kit_name.c_str()) != it.kit) {  // the hash is the name's (the list is keyed by it)
            char b[160];
            snprintf(b, sizeof b, "item %s: kit %08x is not joaat(%s) = %08x", it.tag.c_str(), it.kit, it.kit_name.c_str(), joaat(it.kit_name.c_str()));
            why = b;
            return false;
        }
    }
    if (out.empty()) {
        why = "no item in additem.txt";
        return false;
    }
    return true;
}

// --- ADDFIX: the host route (header: GUESS H1-H5) ---
constexpr uintptr_t RVA_HANDLES = 0x0ABCC598u, RVA_RSC_BITS = 0x0ABCC5B0u;
struct Host {
    int sex = 0;
    std::string stem;
    uint64_t n[3] = {};  // name64 of the base, +hi, +lo
};
std::vector<Host> g_hosts;
std::unordered_set<std::string> g_host_used;  // host bases serving our files now (until all three slots are given back)
struct HostWait {
    uint32_t str = imp::BAD_STR, handle = 0;
    uint8_t rsc = 0;
    std::string stem, base;
    double t0 = 0, next = 0;
};
std::vector<HostWait> g_host_wait;  // host slots still loaded at remove: given back once not loaded (at most 120 s)
struct Gates {
    int tried = 0, sex = 0, used = 0, refd = 0, copy = 0, joaat = 0, bind = 0, hashdiff = 0, noslot = 0, loaded = 0, slotread = 0, swap = 0, ok = 0;
};
const char* const LOD3[3] = {"", "+hi", "+lo"};

// AutoFit's copy (mine), then the list shipped beside the core (Garment Studio needs no AutoFit setup). Files only.
std::vector<Host> hosts_in(const std::filesystem::path& mine, const std::filesystem::path& core)
{
    std::vector<Host> hosts;
    for (const auto& p : {mine / L"additem-hosts.txt", core / L"additem-hosts.txt"})
        for (const auto& line : sc_split(sc_read_file(p), '\n')) {
            const std::string l = trim(line);
            if (l.empty() || l[0] == '#')
                continue;
            std::vector<std::string> w;
            for (const auto& t : sc_split(l, ' '))
                if (!t.empty())
                    w.push_back(t);
            if (w.size() < 6 || w[0] != "host")
                continue;
            Host h;
            h.sex = atoi(w[1].c_str());
            h.stem = imp::lower(w[2]);
            for (int i = 0; i < 3; ++i)
                h.n[i] = strtoull(w[3 + i].c_str(), nullptr, 16);
            if (h.stem.rfind("cs_",0)!=0 || h.stem.rfind("modmee_", 0) == 0 || h.stem.find('+') != std::string::npos || !h.n[0] || !h.n[1] || !h.n[2])
                continue;
            if (std::none_of(hosts.begin(), hosts.end(), [&](const Host& o) { return o.stem == h.stem; }))
                hosts.push_back(h);
        }
    return hosts;
}
// every drawable / asset name64 the item at p points at now
void refs_item(uintptr_t p, std::unordered_set<uint64_t>& out)
{
    uint32_t ns = 0;
    uintptr_t sp = 0;
    if (!rd(p + 0x08, ns) || !rd(p + 0x10, sp) || !sp || !ns || ns > 64)
        return;
    for (uint32_t k = 0; k < ns; ++k) {
        const uintptr_t s = sp + size_t(k) * STATE;
        uint64_t d = 0;
        if (rd(s + 0x08, d) && d)
            out.insert(d);
        uintptr_t mp = 0;
        uint16_t mc = 0;
        if (!rd(s + 0x30, mp) || !rd(s + 0x38, mc) || !mp || mc > 64)
            continue;
        for (uint16_t e = 0; e < mc; ++e) {
            uintptr_t obj = 0, ovt = 0;
            uint64_t nm = 0;
            if (rd(mp + size_t(e) * 16 + 8, obj) && rd(obj, ovt) && (ovt == g_base + RVA_OBJ_A || ovt == g_base + RVA_OBJ_C) && rd(obj + 8, nm) && nm)
                out.insert(nm);
        }
    }
}
// ... of the whole human list - a host must be none of them
bool refs_read(std::unordered_set<uint64_t>& out, uint32_t* items)
{
    Lock lk;
    Cat c;
    if (!lk.held || !cat_read(c))
        return false;
    *items = c.cnt;
    for (uint32_t i = 0; i < c.cnt; ++i)
        refs_item(c.dense + size_t(i) * ITEM, out);
    return true;
}
// the game's own handle and resource flag of a slot (what SetObjectHandle / SetResourceFlag write; GUESS H5)
bool slot_get(uint32_t str, uint32_t* handle, uint8_t* rsc)
{
    const uint32_t i = str & 0x0FFFFFFFu;
    uintptr_t t = 0, b = 0;
    uint32_t bits = 0;
    if (i == 0x0FFFFFFFu || !rd(g_base + RVA_HANDLES, t) || !t || !rd(g_base + RVA_RSC_BITS, b) || !b || !rd(t + size_t(i) * 4, *handle) ||
        !rd(b + size_t(i >> 5) * 4, bits))
        return false;
    *rsc = static_cast<uint8_t>((bits >> (i & 31u)) & 1u);
    return true;
}
// the type's streaming module: 1 keyed by hash64, 0 by hash32, -1 faulted, -2 no module (status: S1 diagnosis)
int seh_uses64(uint32_t type)
{
    auto get_mod = reinterpret_cast<imp::GetModFn>(g_base + imp::RVA_GET_MODULE);
    __try {
        void* mod = get_mod(type);
        uintptr_t mvt = 0;
        if (!mod || !rd(reinterpret_cast<uintptr_t>(mod), mvt) || !mvt)
            return -2;
        auto u = imp::vfn<imp::ModH64Fn>(mvt, imp::MODVT_H64);
        return u ? (u(mod) ? 1 : 0) : -2;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// manifest.txt (JSON, mkaddon.py): a number field of one stem's record; -1 none
long long manifest_num(const std::string& text, const std::string& stem, const char* key)
{
    const auto at = text.find("\"" + stem + "\"");
    if (at == std::string::npos)
        return -1;
    const auto b = text.find(std::string("\"") + key + "\"", at);
    const auto end = text.find('}', at);
    if (b == std::string::npos || (end != std::string::npos && b > end))
        return -1;
    const auto c = text.find(':', b);
    return c == std::string::npos ? -1 : atoll(text.c_str() + c + 1);
}
// the base joaat inside a live copy: was -> now (GUESS H2); false when the bytes there are not 'was'
bool joaat_set(const std::filesystem::path& f, long long at, uint32_t was, uint32_t now)
{
    FILE* h = _wfopen(f.c_str(), L"r+b");
    if (!h)
        return false;
    uint32_t v = 0;
    bool ok = at >= 16 && _fseeki64(h, at, SEEK_SET) == 0 && fread(&v, 4, 1, h) == 1 && v == was;
    ok = ok && _fseeki64(h, at, SEEK_SET) == 0 && fwrite(&now, 4, 1, h) == 1 && fflush(h) == 0;
    fclose(h);
    return ok;
}
// the held host slots back to the game's own handle (now when not loaded, else waited for in tick)
void host_back(Added& a, const char* why)
{
    int now = 0, wait = 0;
    std::unordered_set<std::string> bases;
    for (const auto& h : a.held) {
        bases.insert(h.base);
        if (imp::seh_loaded(h.str) == 0 && imp::seh_swap(h.str, h.handle, h.rsc)) {
            ++now;
            continue;
        }
        HostWait w;
        w.str = h.str, w.handle = h.handle, w.rsc = h.rsc, w.stem = h.stem, w.base = h.base, w.t0 = g_now, w.next = g_now + 1.0;
        g_host_wait.push_back(w);
        ++wait;
    }
    for (const auto& b : bases)
        if (std::none_of(g_host_wait.begin(), g_host_wait.end(), [&](const HostWait& w) { return w.base == b; }))
            g_host_used.erase(b);
    if (!a.held.empty())
        logf("additem: host slots of '%s' (%s): %d given back to the game's own file, %d still loaded - given back once the game lets go (at most 120 s)",
             a.label.c_str(), why, now, wait);
    a.held.clear();
}
void host_tick()
{
    if (g_host_wait.empty() || !g_base)
        return;
    for (auto it = g_host_wait.begin(); it != g_host_wait.end();) {
        if (g_now < it->next) {
            ++it;
            continue;
        }
        it->next = g_now + 1.0;
        const bool back = imp::seh_loaded(it->str) == 0 && imp::seh_swap(it->str, it->handle, it->rsc);
        if (!back && g_now - it->t0 < 120.0) {
            ++it;
            continue;
        }
        logf("additem: host slot %s %u %s", it->stem.c_str(), it->str,
             back ? "given back to the game's own file" : "still loaded after 120 s - left on our file (nothing in the list points at it; a game restart resets it)");
        const std::string b = it->base;
        it = g_host_wait.erase(it);
        if (std::none_of(g_host_wait.begin(), g_host_wait.end(), [&](const HostWait& w) { return w.base == b; }))
            g_host_used.erase(b);
    }
}
// a kit's name: its folder's, without "additem-"
std::string kit_name_of(const std::filesystem::path& dir)
{
    const std::string n = dir.filename().string();
    return imp::lower(n).substr(n.rfind("additem-", 0) == 0 ? 8 : 0);
}
// why a file of the kit is not taken (empty: all of them are). Files only.
std::string files_bad(const std::filesystem::path& dir, const PItem& it, const std::string& man)
{
    std::error_code ec;
    for (const auto& f : it.files) {
        const auto p = dir / f.name;
        FILE* h = _wfopen(p.c_str(), L"rb");
        unsigned char b[16] = {};
        const size_t n = h ? fread(b, 1, 16, h) : 0;
        if (h)
            fclose(h);
        const uint64_t sz = std::filesystem::file_size(p, ec);
        const std::string stem = imp::lower(p.stem().string());
        const long long mb = man.empty() ? -1 : imp::manifest_bytes(man, stem);
        const char* bad = n != 16 ? "cannot be read" : memcmp(b, "RSC8", 4) ? "no RSC8 header" : (b[5] & 0x1F) != 0x1F ? "not the raw RSC8 form" :
                          ec || sz != f.bytes ? "size differs from additem.txt" : (!man.empty() && mb != static_cast<long long>(sz)) ? "size differs from manifest.txt" :
                          stem.rfind("modmee_imp_", 0) != 0 ? "not a modmee_imp_ name (never a game file's name)" : nullptr;
        if (bad)
            return f.name + ": " + bad;
    }
    return {};
}
// the file sets of a kit: each base with its +hi and +lo. false: why
bool files_bases(const PItem& it, std::vector<std::string>& bases, std::string& why)
{
    std::unordered_set<std::string> have;
    for (const auto& f : it.files)
        have.insert(imp::lower(std::filesystem::path(f.name).stem().string()));
    for (const auto& s : have)
        if (s.find('+') == std::string::npos)
            bases.push_back(s);
    std::sort(bases.begin(), bases.end());
    for (const auto& kb : bases)
        if (!have.count(kb + "+hi") || !have.count(kb + "+lo")) {
            why = kb + ": the kit has not its +hi and +lo (a host serves all three)";
            return false;
        }
    return true;
}
// a new live folder (never re-used: a path is never bound again with other bytes, import_swap.inc R1). Garment
// Studio's kits (under modmee_garments) are bound from its own live folder. Files only; empty: it cannot be made
std::filesystem::path live_folder(const std::filesystem::path& dir, const std::string& name, const std::string& tag)
{
    const auto studio = (g_dir / L"modmee_garments").lexically_normal();
    const auto rel = std::filesystem::path(dir).lexically_normal().lexically_relative(studio);
    const bool ours = !rel.empty() && !rel.is_absolute() && *rel.begin() != L"..";
    const auto live_root = ours ? studio / L"live" : imp::kit_dir() / L"live";
    std::error_code ec;
    std::filesystem::create_directories(live_root, ec);
    for (int tries = 0; tries < 1000; ++tries) {
        wchar_t nm[96];
        swprintf(nm, 96, L"a%03d-%hs-%hs", ++g_gen, name.c_str(), tag.c_str());
        const auto live = live_root / nm;
        if (std::filesystem::exists(live, ec))
            continue;
        // (false without an error: made by the other thread in between)
        if (const bool made = std::filesystem::create_directory(live, ec); made && !ec)
            return live;
        if (ec)
            break;
    }
    return {};
}
// may a host serve a garment for this body now? nullptr: yes, else the gate it stops at
int Gates::*host_gate(const Host& h, uint8_t sex, const std::unordered_set<uint64_t>& refs)
{
    if (h.sex && sex && h.sex != sex)
        return &Gates::sex;
    if (g_host_used.count(h.stem))
        return &Gates::used;
    if (refs.count(h.n[0]) || refs.count(h.n[1]) || refs.count(h.n[2]))
        return &Gates::refd;
    return nullptr;
}
// file i of a kit base (LOD3) in the live folder under the host's name, its base joaat the host's. Files only.
bool host_file(const std::filesystem::path& dir, const std::filesystem::path& live, const std::string& man, const std::string& kb, const std::string& host,
               int i, bool joaat_too, Gates& g, std::string& note)
{
    std::error_code ec;
    const std::string ks = kb + LOD3[i], hs = host + LOD3[i];
    const auto src = dir / (ks + ".zdd"), dst = live / (hs + ".zdd");
    const long long want = man.empty() ? -1 : manifest_num(man, ks, "bytes");
    if (!CopyFileW(src.c_str(), dst.c_str(), TRUE) || (want >= 0 && static_cast<long long>(std::filesystem::file_size(dst, ec)) != want)) {
        ++g.copy;
        note = hs + ": the copy into the live folder failed";
        return false;
    }
    if (joaat_too) {
        const long long at = manifest_num(man, ks, "joaat_at");
        if (at < 0 || !joaat_set(dst, at, joaat(kb.c_str()), joaat(host.c_str()))) {
            ++g.joaat;
            note = ks + ": its base joaat is not at manifest.txt joaat_at (additem_host_joaat=0 skips this)";
            return false;
        }
    }
    return true;
}

#include "garment_ahead.inc"  // import_steps: all of that before F5 closes (it is read in here, namespace ai)

// one kit base (its file + +hi + +lo) onto one host: true = the host's three slots now serve our files
// there: its three files are in the live folder already (garment_ahead.inc)
bool host_try(uintptr_t rs, uintptr_t vt, const std::filesystem::path& dir, const std::filesystem::path& live, const std::string& man, const std::string& kb,
              const Host& h, bool there, Added& a, Gates& g, std::string& note)
{
    Added::F f3[3];
    uint32_t oh[3] = {};
    uint8_t orsc[3] = {};
    for (int i = 0; i < 3; ++i) {
        const std::string hs = h.stem + LOD3[i];
        if (!there && !host_file(dir, live, man, kb, h.stem, i, g_cfg.additem_host_joaat, g, note))
            return false;
        const auto u8 = (live / (hs + ".zdd")).u8string();
        const std::string p = iris_live::pool::streamer_name(std::string(reinterpret_cast<const char*>(u8.data()), u8.size()));
        auto& x = f3[i];
        x.stem = hs;
        if (p.size() > 250 || !imp::seh_bind(rs, vt, p.c_str(), &x.m) || x.m.raw == imp::BAD_RAW || x.m.type >= imp::BAD_TYPE) {
            ++g.bind;
            note = hs + ": RawStreamer did not take the file";
            return false;
        }
        if (x.m.h64 != h.n[i]) {
            ++g.hashdiff;
            char b[200];
            snprintf(b, sizeof b, "%s: the game names it %016llx, the host list %016llx", hs.c_str(), static_cast<unsigned long long>(x.m.h64),
                     static_cast<unsigned long long>(h.n[i]));
            note = b;
            return false;
        }
        uint32_t local = imp::BAD_LOCAL;
        if (!imp::seh_slot(x.m.type, x.m.h32, x.m.h64, &local, &x.str) || local == imp::BAD_LOCAL || x.str == imp::BAD_STR) {
            ++g.noslot;
            note = hs + ": the game has no slot of this name";
            return false;
        }
        if (imp::seh_loaded(x.str) != 0) {
            ++g.loaded;
            note = hs + ": loaded now (someone wears it)";
            return false;
        }
        if (!slot_get(x.str, &oh[i], &orsc[i])) {
            ++g.slotread;
            note = hs + ": its handle cannot be read";
            return false;
        }
    }
    // all three pass: the LOD files first, the base last; a refusal on the way gives the done ones back
    int done = 0;
    for (int i : {1, 2, 0}) {
        if (imp::seh_loaded(f3[i].str) != 0 || !imp::seh_swap(f3[i].str, f3[i].m.raw, f3[i].m.rsc))
            break;
        ++done;
    }
    if (done != 3) {
        for (int j = 0, k = 0; j < 3 && k < done; ++j) {
            const int i = j == 0 ? 1 : j == 1 ? 2 : 0;
            imp::seh_swap(f3[i].str, oh[i], orsc[i]);
            ++k;
        }
        ++g.swap;
        note = h.stem + ": a slot was taken by the game during the swap (given back)";
        return false;
    }
    for (int i : {1, 2, 0}) {
        char b[96];
        snprintf(b, sizeof b, "host %s (game handle %u rsc %u)", h.stem.c_str(), oh[i], orsc[i]);
        f3[i].how = b;
        logf("additem: %s -> host %s raw %u type %u rsc %u h64 %016llx slot %u (game handle %u rsc %u)", (kb + LOD3[i]).c_str(), f3[i].stem.c_str(), f3[i].m.raw,
             f3[i].m.type, f3[i].m.rsc, static_cast<unsigned long long>(f3[i].m.h64), f3[i].str, oh[i], orsc[i]);
        Added::H hh;
        hh.str = f3[i].str, hh.handle = oh[i], hh.rsc = orsc[i], hh.stem = f3[i].stem, hh.base = h.stem;
        a.held.push_back(hh);
        a.files.push_back(std::move(f3[i]));
    }
    g_host_used.insert(h.stem);
    a.host_to[kb] = h.n[0];
    a.host_of.push_back(kb + " -> " + h.stem);
    ++g.ok;
    return true;
}
// the host route of files_in (additem_host=1): every kit base onto its own host; false = refused, every host given back
// made: what was made ready of it (garment_ahead.inc), or nullptr
bool files_host(const std::filesystem::path& dir, const PItem& it, Added& a, uintptr_t rs, uintptr_t vt, const std::string& man, const ahead::Kit* made,
                std::string& why)
{
    g_hosts = made ? made->files->hosts : hosts_in(imp::kit_dir(), g_dir / L"modmee_core");
    if (g_hosts.empty()) {
        why = "additem_host=1 but no host list (kit\\additem-hosts.txt or hosts.txt in the kit folder - hosts.py makes it)";
        return false;
    }
    std::unordered_set<uint64_t> walked;
    uint32_t items = 0;
    int again = -1;  // (-1: the whole list was read now)
    const bool kept = made && ahead::g_names.current(&items, &again);
    if (!kept && !refs_read(walked, &items)) {
        why = "the game's item list is not ready (host check)";
        return false;
    }
    const auto& refs = kept ? ahead::g_names.in_use : walked;
    std::vector<std::string> bases;
    if (!files_bases(it, bases, why))
        return false;
    logf("additem: host route: %zu base(s), %zu host(s) listed, %zu drawable name(s) in use by %u item(s)%s, %zu host(s) in use by earlier adds", bases.size(),
         g_hosts.size(), refs.size(), items, !kept ? "" : again ? (" (" + std::to_string(again) + " read again)").c_str() : " (none changed)", g_host_used.size());
    std::unordered_set<std::string> bad;  // hosts refused for an earlier base of this add (their names are in the live folder)
    for (const auto& kb : bases) {
        Gates g;
        std::string note;
        bool got = false;
        int binds = 0;
        std::vector<const Host*> order;
        for (const auto& h : g_hosts)
            order.push_back(&h);
        const ahead::Copies::One* there = made ? made->copy(kb) : nullptr;
        if (there)  // the one its files are there for comes first
            std::stable_partition(order.begin(), order.end(), [&](const Host* h) { return h->stem == there->host.stem; });
        for (const Host* ph : order) {
            const Host& h = *ph;
            ++g.tried;
            if (bad.count(h.stem)) {
                ++g.used;
                continue;
            }
            if (const auto gate = host_gate(h, it.sex, refs)) {
                ++(g.*gate);
                continue;
            }
            if (++binds > 24)
                break;
            if ((got = host_try(rs, vt, dir, a.live, man, kb, h, there && h.stem == there->host.stem, a, g, note)))
                break;
            bad.insert(h.stem);
            logf("additem: host %s not taken for %s - %s", h.stem.c_str(), kb.c_str(), note.c_str());
        }
        logf("additem: gates %s: tried %d, other sex %d, in use %d, an item points at it %d, copy %d, joaat %d, bind %d, name differs %d, no slot %d, loaded %d, handle unread %d, swap %d -> %s",
             kb.c_str(), g.tried, g.sex, g.used, g.refd, g.copy, g.joaat, g.bind, g.hashdiff, g.noslot, g.loaded, g.slotread, g.swap,
             got ? a.host_of.back().c_str() : "NO HOST");
        if (!got) {
            host_back(a, "no host for every base");
            why = kb + ": no host passed (see the gates line; add hosts to kit\\additem-hosts.txt)";
            return false;
        }
    }
    return true;
}

// the files of one item: checked, copied into a new live folder, bound, given a slot. false: refused (nothing in the list)
// made: what was made ready of it (garment_ahead.inc), or nullptr
bool files_in(const std::filesystem::path& dir, const std::string& name, const PItem& it, Added& a, ahead::Kit* made, std::string& why)
{
    uintptr_t vt = 0;
    const uintptr_t rs = imp::raw_streamer(vt);
    if (!rs) {
        why = "RawStreamer not ready (its vtable is not the 1.0.2.1 one)";
        return false;
    }
    const std::string man = made ? made->files->man : sc_read_file(dir / L"manifest.txt");
    if (const std::string bad = made ? made->files->bad : files_bad(dir, it, man); !bad.empty()) {
        why = bad;
        return false;
    }
    a.live = made && made->copies ? made->copies->live : std::filesystem::path();
    if (a.live.empty())
        a.live = live_folder(dir, name, it.tag);
    if (a.live.empty()) {
        why = "cannot make the live folder";
        return false;
    }
    if (made)
        made->given = true;  // (its folder stays from here on)
    return files_host(dir, it, a, rs, vt, man, made, why);
}

bool cat_in(const PItem& it, Added& a, std::string& why)
{
    Lock lk;
    if (!lk.held) {
        why = "The clothing catalogue is busy.";
        return false;
    }
    Cat c;
    if (!cat_read(c)) {
        why = "the game's item list is not ready";
        return false;
    }
    const uintptr_t dp = cat_find(c, it.donor);
    if (!dp) {
        char b[160];
        snprintf(b, sizeof b, "the donor piece %08x is not in the game's list now (its character's kit is not loaded: add it while %s is played)", it.donor,
                 it.sex == 2 ? "Lucia" : "Jason");
        why = b;
        return false;
    }
    if (cat_find(c, it.kit) || cat_find(c, it.kit, nullptr, true)) {
        char b[96];
        snprintf(b, sizeof b, "%08x is in the game's list already", it.kit);
        why = b;
        return false;
    }
    uint8_t rec[ITEM];
    if (!safe_read(dp, rec, sizeof rec)) {
        why = "the donor entry cannot be read";
        return false;
    }
    // review 12: the donor's own arrays / objects (a write must never land in one of them: an alias = nothing written)
    std::unordered_set<uintptr_t> donor_mem;
    {
        uint32_t dns = 0;
        uintptr_t dsp = 0;
        if (rd(dp + 0x08, dns) && rd(dp + 0x10, dsp) && dsp && dns && dns <= 64) {
            donor_mem.insert(dsp);
            for (uint32_t k = 0; k < dns; ++k) {
                uintptr_t mp = 0, obj = 0;
                uint16_t mc = 0;
                if (!rd(dsp + size_t(k) * STATE + 0x30, mp) || !rd(dsp + size_t(k) * STATE + 0x38, mc) || !mp || mc > 64)
                    continue;
                donor_mem.insert(mp);
                for (uint16_t e = 0; e < mc; ++e)
                    if (rd(mp + size_t(e) * 16 + 8, obj) && obj)
                        donor_mem.insert(obj);
            }
        }
    }
    // A garment's own picture is in the states before the game sees them (as an imported character's is): the game copies
    // these states, not the donor's. Without one the donor's states are copied, picture and all.
    std::vector<uint8_t> own_states;
    if (it.look) {
        uint32_t dns = 0;
        uintptr_t dsp = 0;
        if (!rd(dp + 0x08, dns) || !rd(dp + 0x10, dsp) || !dsp || !dns || dns > 64) {
            why = "the donor's states cannot be read";
            return false;
        }
        own_states.resize(size_t(dns) * STATE);
        if (!safe_read(dsp, own_states.data(), own_states.size())) {
            why = "the donor's states cannot be read";
            return false;
        }
        garment_name::dress(rec, own_states.data(), dns, it.look);
        donor_mem.insert(reinterpret_cast<uintptr_t>(own_states.data()));  // (the game keeps a copy, never ours)
    }
    memcpy(rec, &it.kit, 4);  // KitName: ours; the rest (template, place, states, maps) is the donor's, deep-copied by the game
    const uint32_t cnt0 = c.cnt;
    if (!seh_insert(rec)) {
        why = "the game's insert faulted";
        return false;
    }
    Cat c2;
    uintptr_t p = 0;
    uint32_t got = 0;
    if (!cat_read(c2) || !(p = cat_find(c2, it.kit)) || !rd(p, got) || got != it.kit || c2.cnt != cnt0 + 1) {
        if (p)
            seh_remove(it.kit);
        char b[160];
        snprintf(b, sizeof b, "after the insert the list holds %u entries (was %u) and %s our entry", c2.cnt, cnt0, p ? "has" : "NOT");
        why = b;
        return false;
    }
    a.in_cat = true;
    // our copy: the states' drawables and asset names that are donor drawables -> the import's (GUESS S1)
    std::unordered_map<uint64_t, uint64_t> to;
    for (const auto& m : it.map)
        to[m.from] = m.to;
    uint32_t ns = 0;
    uintptr_t sp = 0;
    rd(p + 0x08, ns);
    rd(p + 0x10, sp);
    a.states = static_cast<int>(ns);
    bool base = false;
    uint32_t first = 0;
    // review 12 gates: states (no drawable read, not a map drawable, alias, write fault), maps (none, bad count, alias),
    // asset objects (unread, other vtable, not a map name, alias, write fault)
    int s_unread = 0, s_other = 0, s_alias = 0, s_wfail = 0, m_none = 0, m_count = 0, m_alias = 0, o_unread = 0, o_vt = 0, o_other = 0, o_alias = 0, o_wfail = 0;
    const bool write_states = a.mode != 1, write_names = a.mode == 0;
    if (sp && donor_mem.count(sp)) {
        seh_remove(it.kit);
        a.in_cat = false;
        why = "the copy's states ARE the donor's array (alias, review 12) - nothing written, taken out again";
        return false;
    }
    if (it.look) {
        garment_picture::Mem mem;
        if (const std::string w = garment_name::check(mem, p, ns, it.look); !w.empty()) {
            seh_remove(it.kit);
            a.in_cat = false;
            why = w + " - taken out again";
            return false;
        }
        a.picture = it.look.picture;
    }
    if (sp && ns && ns <= 64)
        for (uint32_t k = 0; k < ns; ++k) {
            const uintptr_t s = sp + size_t(k) * STATE;
            uint32_t sname = 0;
            uint64_t d = 0;
            if (!rd(s, sname) || !rd(s + 0x08, d)) {
                ++s_unread;
                continue;
            }
            if (!k)
                first = sname;
            base |= sname == WD_BASE;
            if (const auto f = to.find(d); f == to.end())
                ++s_other;
            else if (write_states) {
                if (seh_write64(s + 0x08, f->second)) {
                    ++a.patched;
                    logf("additem:   state %u %08x drawable %016llx -> %016llx", k, sname, static_cast<unsigned long long>(d), static_cast<unsigned long long>(f->second));
                } else
                    ++s_wfail;
            }
            uintptr_t mp = 0;
            uint16_t mc = 0;
            if (!rd(s + 0x30, mp) || !rd(s + 0x38, mc) || !mp) {
                ++m_none;
                continue;
            }
            if (mc > 64) {
                ++m_count;
                continue;
            }
            if (donor_mem.count(mp)) {
                ++m_alias;
                continue;
            }
            for (uint16_t e = 0; e < mc; ++e) {
                uintptr_t obj = 0, ovt = 0;
                uint64_t nm = 0;
                if (!rd(mp + size_t(e) * 16 + 8, obj) || !rd(obj, ovt)) {
                    ++o_unread;
                    continue;
                }
                if ((ovt != g_base + RVA_OBJ_A && ovt != g_base + RVA_OBJ_C) || !rd(obj + 8, nm)) {
                    ++o_vt;
                    continue;
                }
                const auto f = to.find(nm);
                if (f == to.end()) {
                    ++o_other;
                    continue;
                }
                if (donor_mem.count(obj)) {
                    ++o_alias;
                    continue;
                }
                if (!write_names)
                    continue;
                if (seh_write64(obj + 8, f->second))
                    ++a.names;
                else
                    ++o_wfail;
            }
        }
    a.v = base ? WD_BASE : first;
    rd(p + 0x18, a.place);
    logf("additem: gates %08x (%s): %u states (unread %d, not a map drawable %d, alias %d, write fault %d, written %d); maps (none %d, bad count %d, alias %d); "
         "asset objects (unread %d, other vtable %d, not a map name %d, alias %d, write fault %d, written %d); variant %08x place %08x; copy %p donor %p (states %p)",
         it.kit, a.mode == 1 ? "plain: nothing written" : a.mode == 2 ? "states only" : "full", ns, s_unread, s_other, s_alias, s_wfail, a.patched, m_none, m_count,
         m_alias, o_unread, o_vt, o_other, o_alias, o_wfail, a.names, base ? WD_BASE : first, a.place, reinterpret_cast<void*>(p), reinterpret_cast<void*>(dp),
         reinterpret_cast<void*>(sp));
    if (!a.patched && a.mode != 1) {
        seh_remove(it.kit);
        a.in_cat = false;
        char b[200];
        snprintf(b, sizeof b, "none of the %u states of the copy had a donor drawable of the map lines (S1: the layout is not the resource's, or the donor changed) - taken out again",
                 ns);
        why = b;
        return false;
    }
    // the template chain stays while we hold the copy (insert of an existing key = refcount + 1)
    uint32_t tpl = 0;
    rd(p + 0x04, tpl);
    for (int depth = 0; depth < 4 && tpl && tpl != it.kit; ++depth) {
        if (std::find(a.bumped.begin(), a.bumped.end(), tpl) != a.bumped.end())
            break;
        Cat c3;
        const uintptr_t tp = cat_read(c3) ? cat_find(c3, tpl) : 0;
        if (!tp || !seh_insert(reinterpret_cast<const void*>(tp)))
            break;
        a.bumped.push_back(tpl);
        uint32_t next = 0;
        Cat c4;
        const uintptr_t tp2 = cat_read(c4) ? cat_find(c4, tpl) : 0;  // (found again: the dense array may have moved)
        if (!tp2 || !rd(tp2 + 0x04, next))
            break;
        tpl = next;
    }
    return true;
}

// one more card in F5 (wear.inc WdExtra): the kind of its place, first in that kind's list
void list_in(Added& a)
{
    if (a.place)
        g_wd_slot[a.kit] = a.place;
    int k = wd_kind_of(a.donor);
    if (k < 0 || k >= WD_N)
        for (int i = 0; i < static_cast<int>(g_wd_kind_slots.size()) && k < 0; ++i)
            if (std::find(g_wd_kind_slots[i].begin(), g_wd_kind_slots[i].end(), a.place) != g_wd_kind_slots[i].end())
                k = i;
    if (k < 0 || k >= WD_N)
        k = 5;  // GUESS: Vests (the donors are vests)
    a.kind = k;
    uint32_t idx = 0;
    bool found = false;
    for (size_t i = 0; i < g_wd_extra.size(); ++i)
        if (g_wd_extra[i].h == a.kit)
            idx = static_cast<uint32_t>(i), found = true;
    if (!found) {
        idx = static_cast<uint32_t>(g_wd_extra.size());
        g_wd_extra.emplace_back();
    }
    WdExtra& x = g_wd_extra[idx];
    x.h = a.kit, x.v = a.v, x.kind = k, x.sex = a.sex, x.model = 0;
    x.label = a.label;
    x.low = wd_lower(a.label);
    g_wd_extra_of[a.kit] = idx;
    if (g_wd_extra_kind.size() < static_cast<size_t>(WD_N))
        g_wd_extra_kind.resize(WD_N);
    auto& l = g_wd_extra_kind[static_cast<size_t>(k)];
    l.erase(std::remove(l.begin(), l.end(), idx), l.end());
    l.insert(l.begin(), idx);
    g_wd_extra_off.erase(a.kit);
    ++g_wd_gen;
}
void list_out(const Added& a)
{
    const auto it = g_wd_extra_of.find(a.kit);
    if (it == g_wd_extra_of.end())
        return;
    const uint32_t idx = it->second;
    g_wd_extra_of.erase(it);
    for (auto& l : g_wd_extra_kind)
        l.erase(std::remove(l.begin(), l.end(), idx), l.end());
    ++g_wd_gen;
}

// the colour picture a piece of the game's list names in its first state (0: not read)
uint64_t picture_of(uint32_t h)
{
    Lock lk;
    Cat c;
    uint64_t key = 0;
    uintptr_t sp = 0;
    if (const uintptr_t p = lk.held && cat_read(c) ? cat_find(c, h) : 0; p && rd(p + 0x10, sp) && sp)
        rd(sp + 0x10, key);
    return key;
}

// A piece of this session that shows its own picture goes on again: are the picture and its name still there? Asking puts
// back what is missing (a load may start the game's tables anew). false: g_add_why says why, and the plain kit is worn.
bool picture_again(const std::filesystem::path& dir, const Added& a)
{
    garment_name::Look look;
    g_add_why.clear();
    if (!garment_picture::ready(dir, a.label, picture_of(a.donor), look, g_add_why, ahead::picture(dir)))
        return false;
    if (look.picture == a.picture)
        return true;
    garment_picture::seen_on();
    g_add_why = "its kit holds another picture now";
    return false;
}

// f5_ok (INGAME-IMPORT, import_add_open=1 only - GUESS): the add runs with F5 open
void add(const std::string& arg, int mode = 0, bool f5_ok = false)
{
    std::string why;
    if (!g_cfg.additem) {
        logf("additem: off (modmee.ini additem=1 turns it on - private)");
        g_add_why = "additem is off";
        return;
    }
    if (g_cc.open && !f5_ok) {
        logf("additem: close the editor (F5) first");
        g_add_why = "close F5 first";
        return;
    }
    if (g_rm.st) {
        logf("additem: a remove is still waiting - try again in a few seconds");
        g_add_why = "a remove is still waiting";
        return;
    }
    if (!imp::build_ok(why)) {
        logf("additem: refused - %s", why.c_str());
        g_add_why = why;
        return;
    }
    const WdSlice slice{wd_ms, wd_ms()+2.0};
    wd_places_build(slice);
    if (!slice.expired()) wd_extra_build(slice);
    if (!g_wd_slots_done || g_wd_kind_slots.empty() || !g_wd_extra_done) {
        logf("additem: refused - the wardrobe has not read the game's pieces yet (a minute after the game starts; open and close F5 once, then add again)");
        g_add_why = "the wardrobe has not read the game's pieces yet (open and close F5 once)";
        return;
    }
    const auto dir = plan_dir(arg);
    struct Taken {
        std::shared_ptr<ahead::Kit> kit;
        ~Taken()
        {
            if (kit)
                ahead::leave(*kit);  // (a folder the game was given nothing of goes)
        }
    } taken{ahead::take(dir)};
    ahead::Kit* const made = taken.kit && taken.kit->files->plan_ok ? taken.kit.get() : nullptr;
    std::vector<PItem> plan;
    if (made)
        plan = made->files->plan;
    else if (!plan_read(dir, plan, why)) {
        logf("additem: refused, nothing touched - %ls: %s", dir.c_str(), why.c_str());
        g_add_why = why;
        return;
    }
    const std::string name = kit_name_of(dir);
    if(plan.size()!=1 || !wd_additive(wd_kind_of(plan.front().donor)) ||
       wd_find(plan.front().kit) || wd_extra(plan.front().kit) || !g_cfg.additem_host){
        g_add_why="Choose a standalone garment with a known clothing donor in Layered mode.";
        return;
    }
    int ok = 0;
    for (const auto& it : plan) {
        if (Added* old = added(it.kit); old && old->in_cat) {
            logf("additem: %s '%s' (%08x) is in already", it.tag.c_str(), it.label.c_str(), it.kit);
            ++ok;
            continue;
        }
        Added a;
        a.name = name, a.tag = it.tag, a.label = it.label, a.kit_name = it.kit_name, a.kit = it.kit, a.donor = it.donor, a.sex = it.sex, a.mode = mode;
        PItem pit = it;
        // A kit with the garment's own picture: all or nothing. Its cloth is laid out for that picture, so it is refused
        // without it and the caller takes the plain kit (garment_studio.inc).
        if (std::error_code ec; mode == 0 && std::filesystem::exists(dir / mgs::picnote::NOTE_NAME, ec) &&
                                !garment_picture::ready(dir, it.label, picture_of(it.donor), pit.look, why,
                                                        made && made->files->has_picture ? &made->files->picture : nullptr)) {
            logf("additem: %s '%s' NOT added with its own picture, the game's list untouched - %s", it.tag.c_str(), it.label.c_str(), why.c_str());
            g_add_why = why;
            continue;
        }
        if (mode != 1 && !files_in(dir, name, it, a, made, why)) {  // (plain: the copy only, no files - review 12 positive control)
            garment_picture::seen_on();  // (given up without a fault)
            host_back(a, "not added");
            logf("additem: %s '%s' NOT added, the game's list untouched - %s", it.tag.c_str(), it.label.c_str(), why.c_str());
            g_add_why = why;
            continue;
        }
        // ADDFIX: the states point at the host's base (host route), else at the kit's new name
        for (auto& m : pit.map)
            if (const auto h = a.host_to.find(m.stem); h != a.host_to.end())
                m.to = h->second;
        if (!cat_in(pit, a, why)) {
            garment_picture::seen_on();
            host_back(a, "not added");
            logf("additem: %s '%s' NOT added - %s (its files stay bound; nothing points at them)", it.tag.c_str(), it.label.c_str(), why.c_str());
            g_add_why = why;
            continue;
        }
        list_in(a);
        known_add(a);
        std::string tp;
        for (uint32_t t : a.bumped) {
            char b[12];
            snprintf(b, sizeof b, " %08x", t);
            tp += b;
        }
        std::string ho;
        for (const auto& h : a.host_of)
            ho += " " + h;
        logf("additem: ADDED '%s' (%s) as NEW piece %08x %s - copy of %08x, place %08x = %s, variant %08x; %d of %d states and %d asset name(s) point at the import; template(s) kept in:%s; %s%s",
             a.label.c_str(), a.sex == 1 ? "men" : a.sex == 2 ? "women" : "anyone", a.kit, a.kit_name.c_str(), a.donor, a.place,
             a.kind >= 0 && a.kind < WD_N ? WD_SHORT[a.kind] : "?", a.v, a.patched, a.states, a.names, tp.empty() ? " none" : tp.c_str(),
             mode == 1 ? "PLAIN copy (nothing written: draws the donor's look)" : a.held.empty() ? "new-name files" : "host route:", ho.c_str());
        logf("additem: %08x draws %s picture %016llx", a.kit, a.picture ? "its own" : "the donor's", (unsigned long long)(a.picture ? a.picture : picture_of(a.kit)));
        if (Added* old = added(a.kit))
            *old = std::move(a);
        else
            g_items.push_back(std::move(a));
        ++ok;
    }
    logf("additem: %s - %d of %zu piece(s) in. F5 -> Clothes -> 'My imports' (rest on the card to try it on, Enter keeps it)", arg.c_str(), ok, plan.size());
}

// out of the sets of Lucia / Jason (a kind holding only it goes back to their own); true: a set changed
bool sets_out(uint32_t kit)
{
    bool changed = false;
    for (WearSet* w : {&g_wear, &g_wear_alt}) {
        for (auto* m : {&w->kinds, &w->was, &w->base})
            for (auto it = m->begin(); it != m->end();) {
                auto& v = it->second;
                const size_t n = v.size();
                v.erase(std::remove_if(v.begin(), v.end(), [&](const Item& i) { return i.h == kit; }), v.end());
                if (v.size() != n) {
                    changed = true;
                    if (v.empty() && m == &w->kinds) {
                        it = m->erase(it);
                        continue;
                    }
                }
                ++it;
            }
    }
    return changed;
}
// take_off_back: what each import took off when it went on, so that "Take off" gives it back. Until 0.42.2 nothing did: an
// imported top taken off again left the chest bare, over another person's look for good.
struct Under {
    uint32_t kit = 0, who = 0;  // the import, and the character it went on
    uint64_t look = 0;          // whose look they had on (0: their own)
    std::vector<Item> was;      // (empty and known: the place was bare)
    bool known = true;
};
std::vector<Under> g_under;
uint64_t look_now(uint32_t who)
{
    if (who == PERSCHAR_JASON)
        return ol_on() && g_ol.who == who ? g_ol.model : 0;
    return who == PERSCHAR_LUCIA && g_cfg.enabled ? (g_src_active ? g_src_active : g_cfg.src_model) : 0;
}
const Under* under(uint32_t kit, uint32_t who)
{
    for (const auto& u : g_under)
        if (u.kit == kit && u.who == who && u.look == look_now(who))
            return &u;
    return nullptr;
}
// `a` goes on and `gone` goes off for it. An import among them hands on what it had replaced itself: "Take off" gives the
// clothes back, never another import.
void under_note(const Added& a, uint32_t who, const std::vector<Item>& gone)
{
    Under n{a.kit, who, look_now(who), {}};
    for (const auto& i : gone) {
        if (const Under* u = under(i.h, who))
            n.was.insert(n.was.end(), u->was.begin(), u->was.end()), n.known = n.known && u->known;
        else if (added(i.h))
            n.known = false;  // (worn since before this start)
        else
            n.was.push_back(i);
    }
    g_under.erase(std::remove_if(g_under.begin(), g_under.end(), [&](const Under& u) { return u.kit == a.kit && u.who == who; }), g_under.end());
    g_under.push_back(std::move(n));
}
// The clothes that go back on when `a` comes off a body that wears `rest` then: what it had replaced, else (an import from
// before this start) what the look brings along for that place. Nothing when something else covers the place by now.
std::vector<Item> under_back(const Added& a, uint32_t who, const std::vector<Item>& rest)
{
    if (!g_cfg.take_off_back || !a.place)
        return {};
    for (const auto& i : rest)
        if (wd_slot(i.h) == a.place || wd_full_body(wd_kind_of(i.h)))
            return {};
    std::vector<Item> back;
    const Under* u = under(a.kit, who);
    if (u)
        back = u->was;
    if (back.empty() && !(u && u->known)) {
        const std::vector<Item>* look = nullptr;
        if (who == PERSCHAR_LUCIA && g_cfg.enabled && g_stage == Stage::Ready && (src_clothes() || full_pick(who, look_now(who))))
            look = &g_src_items;
        else if (who == PERSCHAR_JASON && look_now(who) && (ol_cross() || full_pick(who, look_now(who))))
            look = &person_cloth(look_now(who));
        if (look)
            for (const auto& i : *look)
                if (wd_slot(i.h) == a.place && ol_clothing(i.h) && !src_never(i.h))
                    back.push_back(i);
    }
    back.erase(std::remove_if(back.begin(), back.end(), [&](const Item& i) { return contains(rest, i.h) || added(i.h) || in(zt::CHILD_ITEMS, i.h); }), back.end());
    if (rest.size() + back.size() > OUTFIT_MAX_ITEMS)
        back.clear();
    return back;
}
// the played one: its pieces now with (on) or without (off) the import in the import's place. without: a piece that goes
// off in the same put-on (0: none). true: a put-on was asked
bool put(const Added& a, bool on, uint32_t without = 0)
{
    const auto me = real_player_ped();
    if (!me.valid())
        return false;
    auto now = capture(me);
    std::vector<Item> w, gone, back;
    for (const auto& i : now)
        if (i.h != a.kit && !(without && i.h == without) && !(on && a.place && wd_slot(i.h) == a.place))
            w.push_back(i);
        else if (on)
            gone.push_back(i);
    if (!on && w.size() == now.size())
        return false;  // not worn
    if (on)
        w.push_back(Item{a.kit, a.v});
    else
        back = under_back(a, g_who_played, w);
    w.insert(w.end(), back.begin(), back.end());
    const bool soft = g_dress_soft;
    g_dress_soft = true;
    bool ok = dress(me, w, on ? "additem: wear" : "additem: off");
    if (!ok && !back.empty()) {  // the game does not take them now: off without them, as before
        logf("additem: the game did not take what '%s' had replaced - it comes off without that", a.label.c_str());
        w.resize(w.size() - back.size()), back.clear();
        ok = dress(me, w, "additem: off");
    }
    g_dress_soft = soft;
    if (on && ok)
        under_note(a, g_who_played, gone);
    for (const auto& i : back)
        logf("additem: '%s' comes off, %08x goes back on in its place", a.label.c_str(), i.h);
    return ok;
}
void remove(const std::string& arg)
{
    if (g_cc.open) {
        logf("additem: close the editor (F5) first");
        return;
    }
    if (g_rm.st) {
        logf("additem: a remove is still waiting");
        return;
    }
    const uint32_t hx = static_cast<uint32_t>(strtoul(arg.c_str(), nullptr, 16));
    std::vector<uint32_t> kits;
    for (const auto& a : g_items)
        if (a.in_cat && (arg.empty() || arg == "all" || a.kit == hx || a.name == arg || a.kit_name == arg))
            kits.push_back(a.kit);
    if (kits.empty()) {
        logf("additem: nothing added of '%s'", arg.c_str());
        return;
    }
    bool sets = false;
    int off = 0;
    for (uint32_t k : kits) {
        Added* a = added(k);
        sets |= sets_out(k);
        list_out(*a);
        off += put(*a, false) ? 1 : 0;
    }
    if (sets) {
        ++g_wd_gen;
        cc_touch();  // the character file is saved without it
        g_wd_keep_kick = g_now;  // the set goes on the played one (without it)
    }
    g_rm = Rm{};
    g_rm.st = 1, g_rm.kits = kits, g_rm.me = real_player_ped(), g_rm.t0 = g_now, g_rm.next = g_now + 0.5;
    logf("additem: removing %zu piece(s): out of F5%s, %d taken off the played one; out of the game's list once he no longer wears them (at most 15 s)", kits.size(),
         sets ? " and the sets" : "", off);
}
// A piece the game did not draw in its own colours, and `now` is worn in its place (garment_studio.inc picture_look): it
// leaves F5's cards, and `now` stands in the sets where it stood. It stays in the game's list until the game ends, as its
// picture does. Taking it out as well (remove) would put a changed set on once more, without the garment, and take a
// piece from the game that the body still wore a moment ago.
void retire(uint32_t kit, const Added& now)
{
    Added* a = added(kit);
    if (!a || a->kit == now.kit)
        return;
    list_out(*a);
    a->kind = -1;  // (no "My imports" row counts it)
    int sets = 0;
    for (WearSet* w : {&g_wear, &g_wear_alt})
        for (auto* m : {&w->kinds, &w->was, &w->base})
            for (auto& [k, v] : *m)
                for (auto& i : v)
                    if (i.h == kit)
                        i = Item{now.kit, now.v}, ++sets;
    if (sets)
        cc_touch();  // the character file is saved with the piece that is worn
    logf("additem: '%s' %08x is out of F5, %08x stands in its place%s", a->label.c_str(), kit, now.kit, sets ? " (in the sets too)" : "");
}
void cat_out(Added& a)
{
    Lock lk;
    Cat c;
    if (!lk.held || !cat_read(c) || !cat_find(c, a.kit)) {
        logf("additem: %08x was no longer in the game's list", a.kit);
        a.in_cat = false;
        return;
    }
    const bool ok = seh_remove(a.kit);
    int t = 0;
    for (uint32_t tpl : a.bumped) {
        Cat c2;
        if (cat_read(c2) && cat_find(c2, tpl) && seh_remove(tpl))
            ++t;
    }
    a.bumped.clear();
    Cat c3;
    const bool gone = cat_read(c3) && !cat_find(c3, a.kit);
    a.in_cat = !gone;
    logf("additem: REMOVED '%s' %08x from the game's list (remove %s, %s; %d template reference(s) given back)", a.label.c_str(), a.kit, ok ? "ok" : "FAULTED",
         gone ? "gone" : "STILL THERE", t);
    if (gone)
        host_back(a, "removed");
}
void tick()
{
    if (!g_known_read)
        known_read();
    garment_picture::tick();
    host_tick();
    if (g_rm.st != 1 || g_now < g_rm.next)
        return;
    g_rm.next = g_now + 0.25;
    if (!g_base) {
        g_rm.st = 0;
        return;
    }
    if (g_cc.open)
        return;  // (the editor's copies: waited out; the time still runs)
    std::vector<Item> now;
    if (g_rm.me.valid())
        now = capture(g_rm.me);
    bool worn = false;
    for (uint32_t k : g_rm.kits)
        worn |= contains(now, k);
    if (worn && g_now - g_rm.t0 < 15.0)
        return;
    for (uint32_t k : g_rm.kits) {
        Added* a = added(k);
        if (!a)
            continue;
        if (contains(now, k))
            logf("additem: '%s' %08x is still worn after 15 s - left in the game's list (out of F5); take it off and 'panel additem remove' again", a->label.c_str(), k);
        else
            cat_out(*a);
    }
    g_rm.st = 0;
}
void wear(const std::string& arg, bool on)
{
    if (!g_cfg.additem) {
        logf("additem: off (modmee.ini additem=1)");
        return;
    }
    if (g_cc.open) {
        logf("additem: close the editor (F5) first");
        return;
    }
    const uint32_t hx = static_cast<uint32_t>(strtoul(arg.c_str(), nullptr, 16));
    const int sex = wd_body_sex();  // 1 a woman's body, 2 a man's
    int n = 0;
    for (const auto& a : g_items) {
        if (!a.in_cat || !(arg.empty() || a.kit == hx || a.name == arg || a.kit_name == arg))
            continue;
        if (on && !wd_fits_sex(a.sex, sex))
            continue;
        const bool ok = put(a, on);
        logf("additem: %s '%s' %08x on the played one - dress %s", on ? "wear" : "off", a.label.c_str(), a.kit, ok ? "asked" : on ? "FAILED" : "not worn");
        ++n;
        if (on)
            break;  // one piece per place
    }
    if (!n)
        logf("additem: no added piece of '%s'%s", arg.c_str(), on ? " for this body" : "");
}
void status()
{
    logf("additem: switch %s, kit folder %ls, %zu piece(s) this session, %zu known, remove %s", g_cfg.additem ? "ON" : "off", imp::kit_dir().c_str(), g_items.size(),
         g_known.size(), g_rm.st ? "WAITING" : "idle");
    logf("additem: host route %s (joaat %s), %zu host(s) in use, %zu slot(s) waiting to go back; .zdd module (type 4) keyed by %s", g_cfg.additem_host ? "ON" : "off",
         g_cfg.additem_host_joaat ? "host's" : "kit's", g_host_used.size(), g_host_wait.size(), [] {
             const int u = g_base ? seh_uses64(4) : -2;
             return u == 1 ? "hash64" : u == 0 ? "hash32" : u == -1 ? "? (faulted)" : "? (no module)";
         }());
    Cat c;
    const bool cr = g_base && cat_read(c);
    for (const auto& a : g_items) {
        uint16_t ref = 0;
        const uintptr_t p = cr ? cat_find(c, a.kit, &ref) : 0;
        logf("additem: '%s' %08x %s (%s) donor %08x place %08x kind %s, in the game's list: %s (refcount %u), %d/%d states, %d names, %zu files in %ls", a.label.c_str(), a.kit,
             a.kit_name.c_str(), a.sex == 1 ? "men" : a.sex == 2 ? "women" : "anyone", a.donor, a.place, a.kind >= 0 && a.kind < WD_N ? WD_SHORT[a.kind] : "?",
             p ? "yes" : "no", ref, a.patched, a.states, a.names, a.files.size(), a.live.c_str());
        for (const auto& f : a.files) {
            const int l = (f.str != imp::BAD_STR && g_base) ? imp::seh_loaded(f.str) : -1;
            logf("additem:   %s slot %u raw %u loaded %d (%s)", f.stem.c_str(), f.str, f.m.raw, l, f.how.c_str());
        }
        for (const auto& h : a.host_of)
            logf("additem:   host %s", h.c_str());
    }
}
}  // namespace ai

void ai_tick()
{
    ai::ahead::tick();
    ai::tick();
    vw_tick();  // vise_wardrobe.inc
}
// insert_items (plugin.cpp): an imported piece of an earlier session that the game's list does not hold now - left out
// of a put-on instead of refusing the whole set (only hashes in modmee_garment_known.txt; nothing else is ever skipped)
bool ai_skip(uint32_t h)
{
    if (ai::g_known.empty() || !ai::g_known.count(h))
        return false;
    const ai::Added* a = ai::added(h);
    return !a || !a->in_cat;
}
// wear_ui.inc: the "My imports" rows of a wardrobe page (one per kind that has an added piece for this body)
void ai_rows(CcView& v, int page, const std::vector<int>& kinds)
{
    if (!g_cfg.additem || ai::g_items.empty())
        return;
    const int sex = wd_clothing_body();
    for (size_t c = 0; c < kinds.size(); ++c) {
        int n = 0;
        std::string names;
        for (const auto& a : ai::g_items)
            if (a.in_cat && a.kind == kinds[c] && wd_fits_sex(a.sex, sex)) {
                ++n;
                if (names.size() < 60)
                    names += (names.empty() ? "" : ", ") + a.label;
            }
        if (n)
            cc_row(v, 6, std::string("My imports - ") + WD_SHORT[kinds[c]], A_AI_MINE, page * 100 + static_cast<int>(c), names);
    }
}

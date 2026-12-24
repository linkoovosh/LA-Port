// Register a verified three-file character kit as a distinct wardrobe item.
namespace ai {
namespace mage { uint32_t activeKit(); }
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
};
std::vector<Added> g_items;
std::string g_add_why;  // INGAME-IMPORT: the last add's refusal / NOT-added reason (import_ui.inc shows it in F5)
std::unordered_set<uint32_t> g_known;  // every import hash ever added (modmee_additem_known.txt)
bool g_known_read = false;
int g_gen = 0;
struct Rm {
    int st = 0;  // 1 waiting until the played one no longer wears them
    std::vector<uint32_t> kits;
    vise::NativeHandle me{};
    double t0 = 0, next = 0;
} g_rm;

std::filesystem::path known_file() { return imp::kit_dir() / L"unused.txt"; }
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
    if (a.find(':') != std::string::npos || a.find('\\') != std::string::npos || a.find('/') != std::string::npos)
        return std::filesystem::path(a);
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
std::vector<HostWait> g_host_wait;  // host slots still loaded at remove: given back once not loaded
struct Gates {
    int tried = 0, sex = 0, used = 0, refd = 0, copy = 0, joaat = 0, bind = 0, hashdiff = 0, noslot = 0, loaded = 0, slotread = 0, swap = 0, ok = 0;
};
const char* const LOD3[3] = {"", "+hi", "+lo"};

void hosts_read(const std::filesystem::path& kit)
{
    g_hosts.clear();
    for (const auto& p : {kit / L"hosts.txt", imp::kit_dir() / L"additem-hosts.txt"})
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
            if (h.stem.empty() || h.stem.rfind("modmee_", 0) == 0 || h.stem.find('+') != std::string::npos || !h.n[0] || !h.n[1] || !h.n[2])
                continue;
            if (std::none_of(g_hosts.begin(), g_hosts.end(), [&](const Host& o) { return o.stem == h.stem; }))
                g_hosts.push_back(h);
        }
}
// every drawable / asset name64 an item of the human list points at now - a host must be none of them
bool refs_read(std::unordered_set<uint64_t>& out, uint32_t* items)
{
    Lock lk;
    Cat c;
    if (!lk.held || !cat_read(c))
        return false;
    *items = c.cnt;
    for (uint32_t i = 0; i < c.cnt; ++i) {
        const uintptr_t p = c.dense + size_t(i) * ITEM;
        uint32_t ns = 0;
        uintptr_t sp = 0;
        if (!rd(p + 0x08, ns) || !rd(p + 0x10, sp) || !sp || !ns || ns > 64)
            continue;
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
#include "rollback.inc"
namespace mage { extern bool shared; bool absent(); }
void host_back(Added& a, const char* why)
{
    int now = 0, wait = 0;
    std::unordered_set<std::string> bases;
    for (const auto& h : a.held) {
        bases.insert(h.base);
        if (restoreOne(h.str,h.handle,h.rsc)) {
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
        logf("additem: host slots of '%s' (%s): %d given back to the game's own file, %d still loaded - given back once the game lets go",
             a.label.c_str(), why, now, wait);
    a.held.clear();
}
void host_tick()
{
    if (g_host_wait.empty() || !g_base || mage::shared ||
        std::none_of(g_host_wait.begin(),g_host_wait.end(),[](const HostWait& w){return g_now>=w.next;}))
        return;
    Lock lk;
    if(!lk.held || !mage::absent()) {
        mage::shared=true;
        logf("AVA: HOLD deferred hosts - catalogue absence unknown. No retry or core swap.");
        return;
    }
    for (auto it = g_host_wait.begin(); it != g_host_wait.end();) {
        if (g_now < it->next) {
            ++it;
            continue;
        }
        it->next = g_now + 1.0;
        const auto held=std::find_if(borrowed.begin(),borrowed.end(),[&](const MageHeld& x){return x.slot==it->str;});
        if(held==borrowed.end() || (!matches(it->str,it->handle,it->rsc) && !matches(it->str,held->raw,held->tag))){
            mage::shared=true;
            logf("AVA: HOLD deferred host %u changed. No retry or core swap.",it->str);
            return;
        }
        const bool back = restoreOne(it->str,it->handle,it->rsc);
        if (!back) {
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
// one kit base (its file + +hi + +lo) onto one host: true = the host's three slots now serve our files
bool host_try(uintptr_t rs, uintptr_t vt, const std::filesystem::path& dir, const std::filesystem::path& live, const std::string& man, const std::string& kb,
              const Host& h, Added& a, Gates& g, std::string& note)
{
    if(h.n[0]!=0x070c150de802d405ULL||h.n[1]!=0x9538037e4ad7f822ULL||h.n[2]!=0x925e9321195a0675ULL)return false;
    Added::F f3[3];
    uint32_t oh[3] = {};
    uint8_t orsc[3] = {};
    std::error_code ec;
    for (int i = 0; i < 3; ++i) {
        const std::string ks = kb + LOD3[i], hs = h.stem + LOD3[i];
        const auto src = dir / (ks + ".zdd"), dst = live / (hs + ".zdd");
        const long long want = man.empty() ? -1 : manifest_num(man, ks, "bytes");
        if (!CopyFileW(src.c_str(), dst.c_str(), TRUE) || (want >= 0 && static_cast<long long>(std::filesystem::file_size(dst, ec)) != want)) {
            ++g.copy;
            note = hs + ": the copy into the live folder failed";
            return false;
        }
        if (g_cfg.additem_host_joaat) {
            const long long at = manifest_num(man, ks, "joaat_at");
            if (at < 0 || !joaat_set(dst, at, joaat(kb.c_str()), joaat(h.stem.c_str()))) {
                ++g.joaat;
                note = ks + ": its base joaat is not at manifest.txt joaat_at (additem_host_joaat=0 skips this)";
                return false;
            }
        }
        const auto u8 = dst.u8string();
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
    Lock lk;
    if(!lk.held || !mage::absent() || !restored() || !g_host_wait.empty())return false;
    for(int i=0;i<3;++i){
        if(oh[i]==f3[i].m.raw && orsc[i]==f3[i].m.rsc)return false;
        for(int j=0;j<i;++j)if((f3[i].str&0x0fffffffu)==(f3[j].str&0x0fffffffu))return false;
    }
    borrowed.clear();
    int done = 0;
    for (int i : {1, 2, 0}) {
        if (imp::seh_loaded(f3[i].str) != 0 || !matches(f3[i].str,oh[i],orsc[i]))break;
        borrowed.push_back({f3[i].str,f3[i].m.raw,oh[i],f3[i].m.rsc,orsc[i]});
        if(!imp::seh_swap(f3[i].str,f3[i].m.raw,f3[i].m.rsc)||!matches(f3[i].str,f3[i].m.raw,f3[i].m.rsc))
            break;
        ++done;
    }
    if (done != 3) {
        if(!mage::absent()){
            mage::shared=true;
            g_host_used.insert(h.stem);
            logf("AVA: HOLD partial host swap - catalogue absence unknown, %zu receipts. No retry or core swap.",borrowed.size());
            return false;
        }
        for(auto& x:borrowed)if(!restoreOne(x.slot,x.prior,x.priorTag)){
            HostWait w;
            w.str=x.slot;w.handle=x.prior;w.rsc=x.priorTag;w.base=h.stem;w.stem=h.stem;
            w.t0=g_now;w.next=g_now+1;g_host_wait.push_back(w);
        }
        ++g.swap;
        note = h.stem + ": partial preview, check restored handles";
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
bool files_host(const std::filesystem::path& dir, const PItem& it, Added& a, uintptr_t rs, uintptr_t vt, const std::string& man, std::string& why)
{
    hosts_read(dir);
    if (g_hosts.empty()) {
        why = "additem_host=1 but no host list (kit\\additem-hosts.txt or hosts.txt in the kit folder - hosts.py makes it)";
        return false;
    }
    std::unordered_set<uint64_t> refs;
    uint32_t items = 0;
    if (!refs_read(refs, &items)) {
        why = "the game's item list is not ready (host check)";
        return false;
    }
    std::vector<std::string> bases;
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
    logf("additem: host route: %zu base(s), %zu host(s) listed, %zu drawable name(s) in use by %u item(s), %zu host(s) in use by earlier adds", bases.size(),
         g_hosts.size(), refs.size(), items, g_host_used.size());
    std::unordered_set<std::string> bad;  // hosts refused for an earlier base of this add (their names are in the live folder)
    for (const auto& kb : bases) {
        Gates g;
        std::string note;
        bool got = false;
        int binds = 0;
        for (const auto& h : g_hosts) {
            ++g.tried;
            if (bad.count(h.stem)) {
                ++g.used;
                continue;
            }
            if (h.sex && it.sex && h.sex != it.sex) {
                ++g.sex;
                continue;
            }
            if (g_host_used.count(h.stem)) {
                ++g.used;
                continue;
            }
            if (refs.count(h.n[0]) || refs.count(h.n[1]) || refs.count(h.n[2])) {
                ++g.refd;
                continue;
            }
            if (++binds > 24)
                break;
            if ((got = host_try(rs, vt, dir, a.live, man, kb, h, a, g, note)))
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

// Bind immutable raw paths in the first import window. Registration,
// texture mounting, requests and catalogue changes wait for selection.
// The slot owns this batch. A process or streamer change invalidates it.
struct RawBatch {
    std::filesystem::path dir;
    std::string manifest;
    uintptr_t owner=0;
    std::map<std::string,imp::Meta> rows;
    bool current(uintptr_t rs,const std::string& man)const{
        return rs&&owner==rs&&rows.size()==3&&!man.empty()&&manifest==man;
    }
    bool read(const std::string& key,uintptr_t vt,imp::Meta& now)const{
        auto it=rows.find(key);
        if(it==rows.end())return false;
        const auto& old=it->second;
        now.raw=old.raw;
        return imp::seh_bind(owner,vt,nullptr,&now)&&now.raw==old.raw&&now.h64==old.h64&&
               now.h32==old.h32&&now.type==old.type&&now.rsc==old.rsc&&now.size==old.size;
    }
} stagedRaw;
// the files of one item: checked, copied into a new live folder, bound, given a slot. false: refused (nothing in the list)
bool files_in(const std::filesystem::path& dir, const std::string& name, const PItem& it, Added& a, std::string& why, bool stageOnly=false)
{
    uintptr_t vt = 0;
    const uintptr_t rs = imp::raw_streamer(vt);
    if (!rs) {
        why = "RawStreamer not ready (its vtable is not the 1.0.2.1 one)";
        return false;
    }
    const std::string man = sc_read_file(dir / L"manifest.txt");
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
        if (bad) {
            why = f.name + ": " + bad;
            return false;
        }
    }
    const bool cached=stagedRaw.current(rs,man);
    if(stagedRaw.owner&&!cached)return false;
    if(cached&&stageOnly)return true;
    // a new live folder (never re-used: a path is never bound again with other bytes, import_swap.inc R1)
    const auto live_root = imp::kit_dir() / L"live";
    std::filesystem::create_directories(live_root, ec);
    std::filesystem::path live;
    if(cached)live=stagedRaw.dir;
    else for (int tries = 0; tries < 1000; ++tries) {
        ++g_gen;
        wchar_t nm[96];
        swprintf(nm, 96, L"a%03d-%hs-%hs", g_gen, name.c_str(), it.tag.c_str());
        live = live_root / nm;
        if (!std::filesystem::exists(live, ec))
            break;
    }
    if (!cached && (!std::filesystem::create_directory(live, ec) || ec)) {
        why = "cannot make the live folder";
        return false;
    }
    a.live = live;
    // ADDFIX2 (GAME6 12-11, GUESS AF2): a kit whose bases lack +hi / +lo (the hi-vis passthrough 'dummy' kit) cannot be served by a
    // host (a host serves all three); before, the host route refused it and 75332e27 vanished. It takes the S1 route (as before ADDFIX).
    bool lods = true;
    {
        std::unordered_set<std::string> have;
        for (const auto& f : it.files)
            have.insert(imp::lower(std::filesystem::path(f.name).stem().string()));
        for (const auto& s : have)
            if (s.find('+') == std::string::npos && (!have.count(s + "+hi") || !have.count(s + "+lo")))
                lods = false;
    }
    if(!lods||it.kit!=mage::activeKit()||it.files.size()!=3||seh_uses64(4)!=1)return false;
    std::unordered_set<uint64_t> taken;
    uint32_t count=0;
    if(!refs_read(taken,&count)||!count)return false;
    // the LOD files (+hi / +lo) first, then the base (GUESS L1: their slots are there when the base is asked for)
    std::vector<const PFile*> order;
    for (const auto& f : it.files)
        if (f.name.find('+') != std::string::npos)
            order.push_back(&f);
    for (const auto& f : it.files)
        if (f.name.find('+') == std::string::npos)
            order.push_back(&f);
    for (const PFile* f : order) {
        const auto src = dir / f->name, dst = live / f->name;
        if ((!cached&&!CopyFileW(src.c_str(), dst.c_str(), TRUE)) || std::filesystem::file_size(dst, ec) != f->bytes || ec) {
            why = "the copy of " + f->name + " into the live folder failed";
            return false;
        }
    }
    RawBatch next;
    if(stageOnly||cached){
        if(!modmee::MeshManifest::verify(dir,it.kit_name+"_whole",[&](const auto& f,const auto& e){
            return modmee::mesh_matches(live/f.filename(),e);
        }))return false;
        if(stageOnly){next.owner=rs;next.dir=live;next.manifest=man;}
    }
    // Check all three retained identities before accepting even the first.
    std::map<std::string,imp::Meta> confirmed;
    if(cached){
        for(auto f:order)if(!stagedRaw.read(f->name,vt,confirmed[f->name]))return false;
        logf("MODEL prepared files verified kit=%08x",it.kit);
    }
    int fresh = 0, repointed = 0, kept = 0;
    // Keep one immutable path per file across async streamer work, even
    // after a later registration fails. No rebinding or name recycling.
    static std::vector<std::unique_ptr<const std::string>> boundPaths;
    for (const PFile* f : order) {
        Added::F x;
        x.stem = imp::lower(std::filesystem::path(f->name).stem().string());
        if(cached)x.m=confirmed.at(f->name);
        else{
            const auto u8 = (live / f->name).u8string();
            boundPaths.push_back(std::make_unique<const std::string>(iris_live::pool::streamer_name(std::string(reinterpret_cast<const char*>(u8.data()),u8.size()))));
            const auto& p=*boundPaths.back();
            if (p.size() > 250) {
                why = "the live path is longer than 250 bytes (vise-vfs's limit): set import_kit to a shorter folder";
                return false;
            }
            if (!imp::seh_bind(rs, vt, p.c_str(), &x.m) || x.m.raw == imp::BAD_RAW || x.m.type >= imp::BAD_TYPE) {
                why = x.stem + ": RawStreamer did not take the file (R1)";
                return false;
            }
        }
        if (x.stem.find('+') == std::string::npos) {  // a base: its hash64 is the name64 the states get
            const auto m = std::find_if(it.map.begin(), it.map.end(), [&](const PMap& pm) { return pm.stem == x.stem; });
            if (m != it.map.end() && m->to != x.m.h64) {
                char b[200];
                snprintf(b, sizeof b, "%s: the game names it %016llx, additem.txt says %016llx - the name64 of the kit is not the game's (nothing added)", x.stem.c_str(),
                         static_cast<unsigned long long>(x.m.h64), static_cast<unsigned long long>(m->to));
                why = b;
                return false;
            }
        }
        uint32_t local = imp::BAD_LOCAL, str = imp::BAD_STR;
        if (!imp::seh_slot(x.m.type, x.m.h32, x.m.h64, &local, &str)) {
            why = x.stem + ": the streaming module call faulted";
            return false;
        }
        logf("RAW stem=%s type=%u h64=%llx localBefore=%x raw=%u bit=%u",x.stem.c_str(),x.m.type,x.m.h64,local,x.m.raw,unsigned(x.m.rsc));
        if(x.m.type!=4||!x.m.rsc||!x.m.h64||taken.count(x.m.h64)||local!=imp::BAD_LOCAL||str!=imp::BAD_STR){
            why="not a fresh private drawable";return false;
        }
        if(stageOnly){
            for(const auto& pair:next.rows)if(pair.second.raw==x.m.raw||pair.second.h64==x.m.h64)return false;
            next.rows.emplace(f->name,x.m);
            continue;
        }
        if (local == imp::BAD_LOCAL) {  // a NEW name: the game's add-on route (GUESS A1)
            uint32_t out = 0;
            if (!seh_register(x.m.raw, &out) || out == BAD_REG || out == 0xFFFFFFFFu) {
                why = x.stem + ": RegisterStreamingFile did not take it (out " + std::to_string(out) + ": resource version or type refused)";
                return false;
            }
            if (!imp::seh_slot(x.m.type, x.m.h32, x.m.h64, &local, &str) || local == imp::BAD_LOCAL || str == imp::BAD_STR) {
                why = x.stem + ": registered, but the module has no slot of the name after it";
                return false;
            }
            logf("REGISTER out=%x local=%x str=%x",out,local,str);
            if(!matches(str,x.m.raw,x.m.rsc)||imp::seh_loaded(str)!=0){why="unexpected raw identity or already loaded";return false;}
            x.how = "new slot";
            ++fresh;
        }else return false;
        x.str = str;
        logf("additem: %s raw %u type %u rsc %u h64 %016llx slot %u (%s)", x.stem.c_str(), x.m.raw, x.m.type, x.m.rsc, static_cast<unsigned long long>(x.m.h64), x.str,
             x.how.c_str());
        a.files.push_back(std::move(x));
    }
    if(stageOnly){
        if(!next.current(rs,man))return false;
        stagedRaw=std::move(next);
        logf("MODEL prepared 3 private files kit=%08x, no stream requests",it.kit);
        return true;
    }
    logf("additem: %s: %zu file(s) in %ls - %d new slot(s), %d re-pointed, %d kept", it.kit_name.c_str(), a.files.size(), live.c_str(), fresh, repointed, kept);
    return true;
}

// A failed insert can leave a live entry. Preserve its receipt and hosts on any uncertainty.
#include "state.inc"
namespace mage { uint32_t activeKit(){return current11().kit;} }
#include "image.inc"
#include "pool.inc"
namespace mage { std::vector<Added::H> heldSlots; bool shared=false; }
#include "ownership.inc"
bool cat_in(const PItem& it, Added& a, std::string& why)
{
    Lock lk;
    Cat c;
    uintptr_t p=0;
    if(!lk.held || mage::shared || mage::receipt.kit || !mage::catalogue(c,it.kit,false,p) || !mage::hosts(a,true)){
        why="catalogue or host preflight failed";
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
    uint8_t rec[ITEM];
    if (!safe_read(dp, rec, sizeof rec)) {
        why = "the donor entry cannot be read";
        return false;
    }
    uint8_t recOrig[ITEM];
    memcpy(recOrig,rec,ITEM);

    const auto arm=mage::selected;
    uintptr_t orig=0;
    alignas(16) static uint8_t saved11[mage::limit11][STATE]{}; auto& scratch=saved11[mage::leg11];
    uint8_t state[STATE]{};
    const auto proof=mage::proof();
    if(!arm||a.mode||!a.held.empty()||!borrowed.empty()||a.files.size()!=3||it.kit!=arm->kit||
       it.kit_name!=arm->stem||it.donor!=mage::donor||it.sex!=2||it.map.size()!=1||
       !rd(dp+16,orig)||!orig||!safe_read(orig,state,STATE)||
       !mage::prepare(*arm,proof,it.map[0].from,it.map[0].to,rec,state,scratch)){
        // read-only diagnostic: which pre-insert condition failed (values as read; rec/state are untouched on failure)
        uint32_t d_item=0,d_par=0,d_n=0,d_place=0,d_flags=0,d_preset=0,d_var=0;uint16_t d_extra=0;uint64_t d_m[4]{};
        memcpy(&d_item,rec,4);memcpy(&d_par,rec+4,4);memcpy(&d_n,rec+8,4);memcpy(&d_place,rec+24,4);
        memcpy(&d_flags,rec+32,4);memcpy(&d_preset,rec+36,4);memcpy(&d_var,state,4);memcpy(d_m,state+8,sizeof d_m);memcpy(&d_extra,state+56,2);
        logf("MAGE pre-insert refused: arm %d mode %d held %zu files %zu kit %08x/%08x stem %d donor %08x sex %u map %zu from %016llx to %016llx orig %llx active %d validate %d | "
             "item %08x parent %08x n %u place %08x tint %08x preset %08x variant %08x maps %016llx %016llx %016llx %016llx extra %04x",
             arm!=nullptr,a.mode,a.held.size(),a.files.size(),it.kit,arm?arm->kit:0u,arm?int(it.kit_name==arm->stem):-1,it.donor,unsigned(it.sex),it.map.size(),
             (unsigned long long)(it.map.empty()?0:it.map[0].from),(unsigned long long)(it.map.empty()?0:it.map[0].to),(unsigned long long)orig,
             arm?int(mage::active(*arm,proof)):-1,int(mage::validate(rec,state)),
             d_item,d_par,d_n,d_place,d_flags,d_preset,d_var,(unsigned long long)d_m[0],(unsigned long long)d_m[1],(unsigned long long)d_m[2],(unsigned long long)d_m[3],unsigned(d_extra));
        {   // read-only hex dump of the donor's item and state as read (identify the +56 field before relaxing anything)
            std::string hx;char b4[4];
            for(size_t i=0;i<STATE;i++){snprintf(b4,sizeof b4,"%02x",state[i]);hx+=b4;if(i%8==7)hx+=i+1<STATE?" ":"";}
            logf("MAGE donor state @%llx: %s",(unsigned long long)orig,hx.c_str());hx.clear();
            for(size_t i=0;i<ITEM;i++){snprintf(b4,sizeof b4,"%02x",rec[i]);hx+=b4;if(i%8==7)hx+=i+1<ITEM?" ":"";}
            logf("MAGE donor item @%llx: %s",(unsigned long long)dp,hx.c_str());
        }
        why="Mage state, image or host mismatch";return false;
    }
    if(arm->preset){
        auto chip=cat_find(c,0xc7b00781u);
        uint32_t parent=0,count=0,preset=0;
        if(!chip||!rd(chip+4,parent)||parent!=mage::donor||!rd(chip+8,count)||count||
           !rd(chip+36,preset)||preset!=arm->preset){why="no matching stock colour variant";return false;}
    }
    // The observed donor has a single root template. Do not attempt an
    // unverified chain or submit incomplete donor arrays to the native call.
    mage::Receipt initial;
    initial.kit=it.kit;
    initial.image=mage::img;
    const auto parent=cat_find(c,mage::parentKit,&initial.refs);
    uint32_t ancestor=0;
    if(!parent || !initial.refs || initial.refs==0xffff || !rd(parent+4,ancestor) || ancestor ||
       !mage::siblingMask(c,it.kit,initial.siblings) ||
       !safe_read(parent,initial.parent.data(),ITEM) || !initial.original.read(dp) ||
       memcmp(initial.original.item.data(),recOrig,ITEM) || memcmp(initial.original.state.data(),state,STATE)){
        why="unverified donor arrays or parent";
        return false;
    }
    logf("MAGE pre-insert %s kit %08x albedo %016llx preset %08x",arm->name,arm->kit,mage::dependency(*arm),arm->preset);
    mage::scratchAddress=uintptr_t(scratch);
    if(!mage::separate(c,dp,initial.original)){
        why="donor storage shared or catalogue arrays unreadable before insert";
        return false;
    }
    auto& r=mage::receipt;
    r=initial;
    r.pending=true; // before the first possibly mutating call, even on SEH failure
    const auto cnt=c.cnt;
    if(!seh_insert(rec)){
        why="insert fault, possible partial registration";
        return false;
    }
    Cat post;
    if(cat_read(post) && post.cnt==cnt && mage::catalogue(post,it.kit,false,p) &&
       post.cnt==cnt && mage::baseline(post,0)){
        r.pending=false;
        why="insert declined, unchanged count and verified absent";
        return false;
    }
    if(!mage::catalogue(post,it.kit,true,p) || post.cnt!=cnt+1 || !mage::baseline(post,0)){
        why="insert count, index, donor or parent mismatch";
        return false;
    }
    uint32_t tpl=0;
    if(!mage::readback(*arm,proof,p,orig,uintptr_t(scratch)) || !rd(p+24,a.place) || a.place!=0x3f50f104u ||
       !rd(p+4,tpl) || tpl!=mage::parentKit || !r.copy.read(p)){
        why="inserted record or arrays unreadable or unequal";
        return false;
    }
    if(!mage::independent(post,p) || !mage::hosts(a,true)){
        why="shared or unequal arrays, unreadable catalogue or changed hosts";
        return false;
    }
    // Reacquire after insert: the dense list can move. Account for exactly
    // one reference. A fault or an unobservable increment is never retried.
    auto tp=cat_find(post,tpl);
    if(!tp || !seh_insert(reinterpret_cast<const void*>(tp))){
        why="template reference increment uncertain";
        return false;
    }
    a.in_cat=true;
    a.bumped.push_back(tpl);
    if(!mage::catalogue(post,it.kit,true,p) || post.cnt!=cnt+1 || !mage::retained(post,p,a) || !mage::independent(post,p)){
        why="template increment or inserted identity not confirmed";
        return false;
    }
    a.states=1;a.patched=1;a.v=WD_BASE;
    logf("MAGE confirmed distinct state %08x albedo %016llx",arm->kit,mage::dependency(*arm));
    return true;
}

// one more card in F5 (wear.inc WdExtra): the kind of its place, first in that kind's list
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
    auto arm=mage::selected;
    if(mage::shared || mage::receipt.kit || !g_host_wait.empty() || !g_host_used.empty())return;
    if(!arm||mode||f5_ok||arg!=std::string(arm->command)+"-f"||!mage::color||
       !g_cfg.additem_host||!g_cfg.additem_host_joaat||!mage::active(*arm,mage::proof()))return;
    const auto dir = plan_dir(arg);
    std::vector<PItem> plan;
    if (!plan_read(dir, plan, why)) {
        logf("additem: refused, nothing touched - %ls: %s", dir.c_str(), why.c_str());
        g_add_why = why;
        return;
    }
    const std::string name = imp::lower(dir.filename().string()).substr(dir.filename().string().rfind("additem-", 0) == 0 ? 8 : 0);
    if(plan.size()!=1)return;
    auto& single=plan.front();
    if(single.kit!=arm->kit||single.kit_name!=arm->stem||single.donor!=mage::donor||
       single.map.size()!=1||single.map.front().from!=mage::source||single.map.front().to!=arm->mesh||
       single.files.size()!=3||single.sex!=2||single.map.front().stem!=single.kit_name+"_whole")return;
    const std::string endings[]={"+hi.zdd",".zdd","+lo.zdd"};
    for(size_t j=0;j<3;j++)if(single.files[j].name!=single.map.front().stem+endings[j])return;
    int ok = 0;
    for (const auto& it : plan) {
        if (Added* old = added(it.kit); old && old->in_cat) {
            logf("additem: %s '%s' (%08x) is in already", it.tag.c_str(), it.label.c_str(), it.kit);
            ++ok;
            continue;
        }
        Added a;
        a.name = name, a.tag = it.tag, a.label = it.label, a.kit_name = it.kit_name, a.kit = it.kit, a.donor = it.donor, a.sex = it.sex, a.mode = mode;
        if (mode != 1 && !files_in(dir, name, it, a, why)) {  // (plain: the copy only, no files - review 12 positive control)
            if(mage::shared){
                g_add_why="host rollback unresolved";
                return;
            }
            if(!a.held.empty())return;
            logf("additem: %s '%s' NOT added, the game's list untouched - %s", it.tag.c_str(), it.label.c_str(), why.c_str());
            g_add_why = why;
            continue;
        }
        mage::heldSlots=a.held;
        PItem pit = it;  // ADDFIX: the states point at the host's base (host route), else at the kit's new name
        for (auto& m : pit.map)
            if (const auto h = a.host_to.find(m.stem); h != a.host_to.end())
                m.to = h->second;
        if (!cat_in(pit, a, why)) {
            g_add_why=why;
            if(!mage::receipt.pending){
                Lock lk;
                if(lk.held && mage::absent() && mage::hosts(a,true)){
                    if(!a.held.empty())return;
                    logf("additem: %08x declined - %s",a.kit,why.c_str());
                    continue;
                }
            }
            mage::quarantine(a,why.c_str());
            if(Added* old=added(a.kit))*old=std::move(a);
            else g_items.push_back(std::move(a));
            continue;
        }
        a.kind = -1;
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
        if (Added* old = added(a.kit))
            *old = std::move(a);
        else
            g_items.push_back(std::move(a));
        ++ok;
    }
    logf("additem: %s - %d of %zu piece(s) in. F5 -> Clothes -> 'My imports' (rest on the card to try it on, Enter keeps it)", arg.c_str(), ok, plan.size());
}

// out of the sets of Lucia / Jason (a kind holding only it goes back to their own); true: a set changed
void remove(const std::string& arg)
{
    if(mage::shared || !mage::selected || mage::selected->kit!=mage::receipt.kit || !mage::receipt.pending)return;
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
        if (a.in_cat && a.kit==mage::receipt.kit && (arg.empty() || arg == "all" || a.kit == hx || a.name == arg || a.kit_name == arg))
            kits.push_back(a.kit);
    if (kits.empty()) {
        logf("additem: nothing added of '%s'", arg.c_str());
        return;
    }
    bool sets = false; int off = 0;
    g_rm = Rm{};
    g_rm.st = 1, g_rm.kits = kits, g_rm.me = real_player_ped(), g_rm.t0 = g_now, g_rm.next = g_now + 0.5;
    logf("additem: removing %zu piece(s): out of F5%s, %d taken off the played one; out of the game's list once he no longer wears them (at most 15 s)", kits.size(),
         sets ? " and the sets" : "", off);
}
void cat_out(Added& a)
{
    if(mage::shared)return;
    Lock lk;
    Cat c;
    uintptr_t p=0;
    if(!lk.held){mage::quarantine(a,"pre-remove lock");return;}
    if(!mage::catalogue(c,a.kit,true,p)){mage::quarantine(a,"pre-remove catalogue");return;}
    if(!mage::retained(c,p,a)){mage::quarantine(a,"pre-remove retained");return;}
    if(!mage::independent(c,p)){mage::quarantine(a,"pre-remove independent");return;}
    // Busy is retriable only before the first remove. Never split a busy trio.
    if(!mage::hosts(a,true)){
        logf("AVA: waiting for all three borrowed hosts before removal");
        return;
    }
    const auto cnt=c.cnt;
    if(!seh_remove(a.kit) || !mage::catalogue(c,a.kit,false,p) || c.cnt+1!=cnt || !mage::baseline(c,1)){
        mage::quarantine(a,"remove fault or absence, donor or parent unconfirmed");
        return;
    }
    if(!seh_remove(mage::parentKit) || !mage::catalogue(c,a.kit,false,p) || c.cnt+1!=cnt ||
       !mage::baseline(c,0) || !mage::hosts(a,true)){
        mage::quarantine(a,"kit absent, template return or final catalogue/host check uncertain");
        return;
    }
    mage::receipt.pending=false;
    a.bumped.clear();
    a.in_cat=false;
    logf("additem: REMOVED %08x, absence and template reference verified",a.kit);
    host_back(a,"removed");
}
void tick()
{
    if(mage::shared)return;
    host_tick();
    if(mage::shared)return;
    if (g_rm.st != 1 || g_now < g_rm.next)
        return;
    g_rm.next = g_now + 0.25;
    if (!g_base) {
        g_rm.st = 0;
        return;
    }
    if (g_cc.open)
        return;  // (the editor's copies: waited out; the time still runs)
    if(!g_rm.me.valid() || !bs_same(g_rm.me,real_player_ped()) || g_subj.on || g_doll.st!=CcDoll::Off ||
       g_cc_release.pending || ch_hold() || g_bs_on || g_pe.on || in_load() || bs_ask(bsn::IS_PLAYER_SWITCH_IN_PROGRESS) ||
       bs_ask(bsn::IS_CUTSCENE_PLAYING) || bs_ask(bsn::IS_SAVE_IN_PROGRESS) || bs_ask(bsn::IS_AUTOSAVE_QUEUED)){
        g_rm.st=0;
        return;
    }
    const auto now=capture(g_rm.me);
    if(now.empty()){g_rm.st=0;return;}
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

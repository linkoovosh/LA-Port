// F5 Face. The editor and the player have separate material bindings.
// Use an actor's local eye material only after verifying isolation and all three
// detail levels. Store selections per character and never alter the outfit.
#include "iris_any.hpp"
#ifndef IRIS_AT
#define IRIS_AT(rva) (g_base + (rva))  // the game's code and data (1.0.2.1)
#endif
namespace iris_live {
constexpr int A_APPLY = 7621, A_RESET = 7622, A_PREVIEW_RGB = 7623, A_RESET_PREVIEW = 7624;
constexpr uint32_t DEFAULT_RGB = 0x6B4A2E;  // the wheel's start (the stock irises are brown-ish); never written as is

// the colour wanted per character (0x1000000 | rgb; 0 = the game's own eyes), read by the dress gate
std::atomic<uint32_t> g_want_lucia{0}, g_want_jason{0};
std::atomic<uint32_t>& want_of(uint32_t who) { return who == PERSCHAR_JASON ? g_want_jason : g_want_lucia; }
std::atomic<uint32_t> g_seen{0};  // seen(): the game dressed the played one in other eyes (counted; the tick looks once)
// ---- the saved colours (plugins/modmee_iris.tsv)
std::vector<iris_any::Saved> g_saved;
std::filesystem::path saved_path() { return g_dir / L"modmee_iris.tsv"; }
int saved_rgb(uint32_t who)  // -1 none
{
    for (const auto& s : g_saved)
        if (s.who == who)
            return int(s.rgb & 0xffffff);
    return -1;
}
void publish_wants()
{
    const int l = saved_rgb(PERSCHAR_LUCIA), j = saved_rgb(PERSCHAR_JASON);
    g_want_lucia.store(l < 0 ? 0 : 0x1000000u | uint32_t(l), std::memory_order_release);
    g_want_jason.store(j < 0 ? 0 : 0x1000000u | uint32_t(j), std::memory_order_release);
}
void saved_load()
{
    g_saved.clear();
    std::error_code ec;
    if (std::filesystem::file_size(saved_path(), ec) <= 4096 && !ec) {
        std::ifstream f(saved_path(), std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        g_saved = iris_any::saved_parse(ss.str());
    }
    publish_wants();
}
bool saved_store()
{
    const std::string text = iris_any::saved_text(g_saved);
    const auto tmp = g_dir / L"modmee_iris.tmp";
    std::error_code ec;
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f)
            return false;
        f.write(text.data(), std::streamsize(text.size()));
        f.close();
        if (!f)
            return false;
    }
    std::filesystem::rename(tmp, saved_path(), ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    publish_wants();
    return true;
}
void saved_set(uint32_t who, int rgb)  // rgb < 0: remove
{
    std::erase_if(g_saved, [&](const iris_any::Saved& s) { return s.who == who; });
    if (rgb >= 0)
        g_saved.push_back({who, uint32_t(rgb)});
}
// Read the story eye catalogue under the game lock.
namespace cat {
constexpr uintptr_t RVA_CATS = 0x0AB566C0u, RVA_LOCK = 0x098D4618u, RVA_LOCK_FN = 0x00004B40u, RVA_UNLOCK_FN = 0x04D9DAB0u;
constexpr size_t GROUP = 0xD0u;
bool seh_lock(uintptr_t lock_at, bool on)
{
    auto f = reinterpret_cast<void (*)(void*)>(IRIS_AT(on ? RVA_LOCK_FN : RVA_UNLOCK_FN));
    __try {
        f(reinterpret_cast<void*>(lock_at));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
struct Lock {
    uintptr_t at;
    bool held = false;
    explicit Lock(uintptr_t a) : at(a) { held = seh_lock(at, true); }
    ~Lock()
    {
        if (held)
            seh_lock(at, false);
    }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};
struct Cat {
    uintptr_t dense = 0, groups = 0;
    uint32_t cnt = 0, ngroups = 0;
};
bool read(Cat& c)
{
    uintptr_t cats = 0;
    uint8_t ready = 0;
    return rd(IRIS_AT(RVA_CATS), cats) && cats && rd(cats + 0x0C, c.cnt) && rd(cats + 0x10, c.dense) && rd(cats + 0x18, c.ngroups) &&
           rd(cats + 0x20, c.groups) && rd(cats + 0x28, ready) && ready == 1 && c.dense && c.groups && c.ngroups && c.ngroups <= 200000 &&
           (c.ngroups & (c.ngroups - 1)) == 0 && c.cnt && c.cnt <= 1000000;
}
// the dense entry of h (0: none; *bad: the table could not be read). The game's own probe (trial_add.inc cat_find).
uintptr_t find(const Cat& c, uint32_t h, uint16_t* ref = nullptr, bool* bad = nullptr)
{
    uint8_t g[GROUP];
    const uint32_t start = (h >> 7) & (c.ngroups - 1);
    const uint8_t ctl = uint8_t(h & 0x7f);
    for (uint32_t i = 0; i < c.ngroups; ++i) {
        const uint32_t gi = (start + i) & (c.ngroups - 1);
        if (!safe_read(c.groups + size_t(gi) * GROUP, g, sizeof g)) {
            if (bad)
                *bad = true;
            return 0;
        }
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
            if (idx >= c.cnt) {
                if (bad)
                    *bad = true;
                return 0;
            }
            if (ref)
                *ref = rc;
            return c.dense + size_t(idx) * iris_any::ITEM;
        }
        if (free_place)
            return 0;
    }
    return 0;
}
}  // namespace cat

// ---- engine: one pool file of ours through the engine's own loader (1.0.2.1). abi() and seh_find() also serve the pools of
// imported characters (characters/pool.inc) and of a garment's own picture (garment_picture.inc).
std::string probe_line();
namespace pool {
constexpr uintptr_t RVA_LOAD = 0x3bdd340, RVA_FIND = 0x4f66ac0, RVA_CHANGE_LOCK = 0x98cc238, RVA_DEVICE = 0x9c3e068,
                    RVA_DSTORAGE = 0x78f5e80, RVA_COUNT = 0x929cf18, RVA_RECORDS = 0x929cf20;
constexpr uintptr_t RVA_SEEN = 0x28c8bf5, RVA_ATTRIBUTES = 0x6793950;  // where its loader asks whether a file is there, and the import it asks
int g_mounts = 0;                // pools mounted by this core (each stays for the game session)
bool g_fault = false;  // the engine faulted once: no more engine calls from this file this session
uintptr_t probe_site=0;
bool sig(uintptr_t off, std::initializer_list<uint8_t> want)
{
    probe_site=off;
    unsigned char b[32]{};
    return want.size() <= sizeof b && safe_read(IRIS_AT(off), b, want.size()) && !memcmp(b, want.begin(), want.size());
}
uintptr_t kept_find();
bool abi()
{
    return sig(RVA_LOAD, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec, 0x88}) &&
           (sig(RVA_FIND, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x80, 0x3d, 0x45, 0x74}) ||
            kept_find()) &&  // the game's, or another mod's jump that keeps the game's
           // 0x1ACD760 = lock(0x98CC238); 0x1ACD7A0(name); ... : the pool-change lock we take, same order
           sig(0x1acd760, {0x56, 0x53, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xce, 0x48, 0x8d, 0x0d, 0xc8, 0xea, 0xdf, 0x07}) &&
           (probe_site = cat::RVA_LOCK_FN, site_ok(S_LOCK_ENTER)) &&  // the game's, or the runner's own lock in its place
           sig(cat::RVA_UNLOCK_FN, {0x48, 0x8b, 0x01, 0xff, 0x49, 0x10, 0x75, 0x2a}) &&
           sig(0x3bdd4a0, {0x48, 0x8b, 0x1d, 0xc1, 0x0b, 0x06, 0x06}) &&  // mov rbx,[game+0x9C3E068] (the global device)
           sig(0x4f66acc, {0x80, 0x3d, 0x45, 0x74, 0x33, 0x04, 0x00}) &&  // cmp byte [game+0x929DF18],0
           sig(0x3bdd36a, {0x8b, 0x05, 0x90, 0xfb, 0x6b, 0x05});          // the loader's own rwlock game+0x929CF00
}
// Another mod can stand in front of the game's find (0.42.1, #124: ExtendedShops.asi, for one picture of its own in the shops).
// The hook library most mods use (MinHook) writes a jump over the first five bytes and keeps the game's code in a block of its
// own near the game:
//   the find   e9 <distance to block + 20>, then the game's own bytes from the sixth on
//   the block  41 57 41 56 41 55, ff 25 0 <the find + 6>    the first three instructions and the way back into the game's code
//   + 20       ff 25 0 <the other mod's function>
// The other mod calls the block whenever it wants the game's answer. Modmee does the same, so its own searches never reach the
// other mod's function. (The game's functions, also the few Modmee calls, go through the hook as they do all the time.) The game
// runs through that block for every texture and the block lies in one page, so all of it is code.
// Returns the block, or 0 for every other form: those are refused as before. lookup_front=0 (modmee.ini): refused, as 0.42.0.
bool g_front = true;  // load_cfg
uintptr_t kept_find()
{
    static constexpr uint8_t own[16] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x80, 0x3d, 0x45, 0x74},
                             far_jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    const uintptr_t find = IRIS_AT(RVA_FIND);
    uint8_t now[16]{}, block[34]{};
    if (!g_front || !safe_read(find, now, sizeof now) || now[0] != 0xe9 || memcmp(now + 5, own + 5, sizeof now - 5))
        return 0;
    int32_t distance = 0;
    memcpy(&distance, now + 1, sizeof distance);
    const uintptr_t at = find + 5 + static_cast<int64_t>(distance) - 20;
    if (at >> 12 != (at + sizeof block - 1) >> 12 || !safe_read(at, block, sizeof block) || memcmp(block, own, 6) ||
        memcmp(block + 6, far_jump, sizeof far_jump) || memcmp(block + 20, far_jump, sizeof far_jump))
        return 0;
    uintptr_t back = 0;
    memcpy(&back, block + 12, sizeof back);
    return back == find + 6 ? at : 0;
}
uintptr_t seh_find(uint64_t k, bool& fault)
{
    const uintptr_t kept = kept_find();  // asked each time: another mod can put its jump there, or take it away, while the game runs
    auto f = reinterpret_cast<uintptr_t (*)(uint64_t)>(kept ? kept : IRIS_AT(RVA_FIND));
    __try {
        return f(k);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fault = true;
        return 0;
    }
}
int seh_load(const char* p)  // 1 ok, 0 refused by the engine, -1 fault
{
    auto f = reinterpret_cast<uint8_t (*)(const char*)>(IRIS_AT(RVA_LOAD));
    __try {
        return f(p) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// The name under which the game finds a file of ours (0.42.2, #135). The game opens our files itself, through its own imports, and
// behind those stands the runner: there G: and T: are drives of the console (the game's own folder and a temp folder), whatever
// drive of the PC has that letter. Modmee's folder on such a drive is not there for the game: its loader said no to every eye
// colour (43 of 43 from T:, none of 39 from C: on the same PC), and it keeps that answer under the file's name until the game is
// closed, so the same name again is no use. \\.\T:\... is the same file for Windows, and neither the game nor the runner makes
// another place of it (read in both). The plain name always goes first, so nothing changes where it works.
// GUESS: the second name was not seen in the game yet, so a copy on another drive comes after it (temp_copy). hidden_drives=0
// (modmee.ini): the plain name only, as 0.42.1.
int g_drives = 1;  // load_cfg. 2: the second name first (a test on any drive)
constexpr size_t NAME_MOST = 255;  // the game cuts a longer name off
std::string device_name(const std::string& path)  // "" for a name without a drive
{
    const size_t at = path.rfind("\\\\?\\", 0) == 0 ? 4 : 0;
    const char d = path.size() > at + 3 ? char(path[at] | 0x20) : 0;
    if (d < 'a' || d > 'z' || path[at + 1] != ':' || (path[at + 2] != '\\' && path[at + 2] != '/'))
        return {};
    return "\\\\.\\" + path.substr(at);
}
bool seh_attributes(uintptr_t call, const wchar_t* name, uint32_t& found, uint32_t& error)
{
    __try {
        SetLastError(0);
        found = uint32_t(reinterpret_cast<DWORD(WINAPI*)(const wchar_t*)>(call)(name));
        error = uint32_t(GetLastError());
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
int seen(const std::string& path, uint32_t& error)  // for the game: 1 there, 0 not there, -1 not to be asked
{
    const uintptr_t was = probe_site;
    const bool known = sig(RVA_SEEN, {0x48, 0x89, 0xf1, 0xff, 0x15, 0x52, 0xad, 0xec, 0x03, 0x83, 0xf8, 0xff});
    probe_site = was;
    uintptr_t call = 0;
    wchar_t name[NAME_MOST + 1]{};
    uint32_t found = 0;
    error = 0;
    if (!known || path.empty() || path.size() > NAME_MOST || !rd(IRIS_AT(RVA_ATTRIBUTES), call) || !call ||
        MultiByteToWideChar(CP_UTF8, 0, path.data(), int(path.size()), name, int(NAME_MOST)) <= 0 || !seh_attributes(call, name, found, error))
        return -1;
    return found != 0xffffffffu;
}
bool hidden(const std::string& path)  // the game has no way to this file by its own name
{
    uint32_t error = 0;
    return path.size() > NAME_MOST || seen(path, error) == 0;
}
// The last way: a copy in Windows' temp folder, on C: as a rule, where the game took every file of the same player (39 of 39). It is
// made only when the game does not see the file itself, and it stays: the game goes on reading it, and later starts use it again.
std::string g_copy;         // the last one's name, "" = it could not be made
uint32_t g_copy_error = 0;  // and why not
std::string temp_copy(const std::string& path)
{
    g_copy.clear();
    std::wstring from(path.size(), 0);  // (never more letters than bytes)
    from.resize(size_t(std::max(0, MultiByteToWideChar(CP_UTF8, 0, path.data(), int(path.size()), from.data(), int(from.size())))));
    const size_t cut = from.find_last_of(L"\\/");
    wchar_t temp[MAX_PATH + 1]{}, folder[24]{};
    const DWORD n = GetTempPathW(MAX_PATH + 1, temp);
    if (!n || n > MAX_PATH || cut == std::wstring::npos) {
        g_copy_error = uint32_t(GetLastError());
        return {};
    }
    uint64_t h = 0xcbf29ce484222325ull;  // a folder of its own for each of ours: the file keeps its name and never meets another one
    for (const wchar_t c : from.substr(0, cut))
        h = (h ^ uint16_t(c)) * 0x100000001b3ull;
    swprintf(folder, 24, L"\\%016llx", (unsigned long long)h);
    std::wstring to = std::wstring(temp) + L"Modmee";
    CreateDirectoryW(to.c_str(), nullptr);
    to += folder;
    CreateDirectoryW(to.c_str(), nullptr);
    to += L"\\" + from.substr(cut + 1);
    WIN32_FILE_ATTRIBUTE_DATA a{}, b{};
    const bool same = GetFileAttributesExW(from.c_str(), GetFileExInfoStandard, &a) && GetFileAttributesExW(to.c_str(), GetFileExInfoStandard, &b) &&
                      a.nFileSizeLow == b.nFileSizeLow && a.nFileSizeHigh == b.nFileSizeHigh && !memcmp(&a.ftLastWriteTime, &b.ftLastWriteTime, sizeof a.ftLastWriteTime);
    if (!same && !CopyFileW(from.c_str(), to.c_str(), FALSE)) {  // (one the game reads from cannot be written: the same file needs no new copy, a newer one gets none)
        g_copy_error = uint32_t(GetLastError());
        return {};
    }
    std::string name(to.size() * 3, 0);
    name.resize(size_t(std::max(0, WideCharToMultiByte(CP_UTF8, 0, to.data(), int(to.size()), name.data(), int(name.size()), nullptr, nullptr))));
    if (name.size() > NAME_MOST) {
        g_copy_error = 206;  // Windows' own number for a name that is too long
        return {};
    }
    return g_copy = name;
}
int load(const std::string& path, uint32_t n0, uint32_t& n1, std::string& used)  // seh_load() with each name; used = the last one tried
{
    const std::string second = g_drives ? device_name(path) : std::string();
    const bool other_first = g_drives == 2 && !second.empty();
    int r = 0;
    n1 = n0;
    for (const std::string& name : {other_first ? second : path, other_first ? path : second}) {
        if (name.empty() || (!used.empty() && name.size() > NAME_MOST))
            continue;
        used = name;
        r = seh_load(name.c_str());
        rd(IRIS_AT(RVA_COUNT), n1);
        if (r || n1 != n0)
            return r;
    }
    if (!g_drives || !hidden(path))
        return r;
    if (const std::string copy = temp_copy(path); !copy.empty()) {
        used = copy;
        r = seh_load(copy.c_str());
        rd(IRIS_AT(RVA_COUNT), n1);
    }
    return r;
}
// Models: the game's streamer takes any name and opens the file later, so there is no answer to go by. Its own question decides.
std::string streamer_name(const std::string& path)
{
    uint32_t error = 0;
    std::string name = g_drives ? device_name(path) : std::string();
    if (name.empty() || name.size() > 250 || (g_drives != 2 && seen(path, error) != 0))
        return path;
    if (seen(name, error) != 1) {
        if (seen(path, error) != 0)
            return path;
        name = temp_copy(path);
        if (name.empty() || name.size() > 250 || seen(name, error) != 1)
            return path;
    }
    logf("model file: handed to the game as %s%s", name.c_str(), g_drives == 2 ? " (hidden_drives=2)" : ", as it does not see the plain name");
    return name;
}
// Why the loader said no, as far as the game's own question tells: the whole of it for the log, the answer for F5 (`plain`: no reason found)
std::string refusal(const std::string& path, const char* plain)
{
    uint32_t e1 = 0, e2 = 0, e3 = 0;
    const std::string second = device_name(path);
    const int one = seen(path, e1), two = second.empty() ? -1 : seen(second, e2);
    const auto word = [](int s, uint32_t e) {
        return s < 0 ? std::string("not asked") : s ? std::string("there") : "not there (Windows error " + std::to_string(e) + ")";
    };
    std::string third;  // (made and tried only when the game does not see the file itself)
    if (g_drives && (one == 0 || path.size() > NAME_MOST))
        third = g_copy.empty() ? "; no copy in the temp folder (Windows error " + std::to_string(g_copy_error) + ")" : "; its copy " + g_copy + " is " + word(seen(g_copy, e3), e3);
    logf("pool file refused: for the game %s is %s; %s is %s%s%s", path.c_str(), word(one, e1).c_str(), second.empty() ? "a second name" : second.c_str(),
         word(two, e2).c_str(), g_drives ? "" : " and was not tried (hidden_drives=0)", third.c_str());
    if (path.size() > NAME_MOST)
        return "the path of Modmee's folder is too long for the game (" + std::to_string(path.size()) + " letters, " + std::to_string(NAME_MOST) + " at most)";
    if (one != 0)
        return plain;
    const char d = second.empty() ? 0 : char(second[4] & ~0x20);
    if (d == 'G' || d == 'T')
        return std::string("the game cannot see drive ") + d + ": (G: and T: are the console's own drives). Move the launcher's folder to another drive";
    return "the game cannot see Modmee's folder";
}
bool resolves(uint64_t key)
{
    bool fault = false;
    const uintptr_t r = seh_find(key, fault);
    if (fault)
        g_fault = true;
    return r != 0;
}
// 1 mounted and the key resolves, 0 refused (why), -1 fault inside the engine
int mount(const std::string& path, uint64_t key, std::string& why)
{
    if (!abi()) {
        why = "other code in the game's pool loader at " + probe_line();
        return 0;
    }
    uintptr_t dev = 0;
    uint32_t n0 = 0;
    if (!rd(IRIS_AT(RVA_DEVICE), dev) || dev != IRIS_AT(RVA_DSTORAGE)) {
        why = "the pool device is not DirectStorage now";
        return 0;
    }
    if (!rd(IRIS_AT(RVA_COUNT), n0) || !n0 || n0 >= 0xe8) {
        why = "pool count " + std::to_string(n0);
        return 0;
    }
    if (g_mounts >= 16) {
        why = "16 iris pools this session already (restart the game for more colours)";
        return 0;
    }
    bool fault = false;
    int load = 0;
    bool before = false, after = false;
    uint32_t n1 = 0;
    std::string used;
    {
        cat::Lock lk(IRIS_AT(RVA_CHANGE_LOCK));
        if (!lk.held) {
            why = "pool-change lock";
            return 0;
        }
        before = seh_find(key, fault) != 0;
        if (!fault && !before) {
            load = pool::load(path, n0, n1, used);
            if (load == 1)
                after = seh_find(key, fault) != 0;
        }
    }
    if (fault || load < 0) {
        g_fault = true;
        logf("IRIS: FAULT inside the engine's pool loader (load %d) - no more iris engine calls this session", load);
        why = "engine fault";
        return -1;
    }
    if (before) {
        why = "our key already resolves before the mount (collision)";
        return 0;
    }
    uintptr_t rec = 0, kp = 0;
    uint32_t rn = 0;
    uint8_t live = 0, mask = 0;
    uint64_t k0 = 0;
    if (n1 == n0 + 1 && rd(IRIS_AT(RVA_RECORDS) + 8ull * n0, rec) && rec) {
        rd(rec + 0x20, rn);
        rd(rec + 0x30, live);
        rd(rec + 0x31, mask);
        if (rd(rec + 0x10, kp) && kp)
            rd(kp, k0);
    }
    logf("IRIS: pool load %d count %u->%u record %llx n %u live %u mask %u key0 %016llx resolves %d (%s)", load, n0, n1,
         (unsigned long long)rec, rn, unsigned(live), unsigned(mask), (unsigned long long)k0, int(after), used.c_str());
    if (load == 1 && n1 >= n0 + 1)
        ++g_mounts;  // registered (the engine keeps it for the session) even if a check below fails
    if (load == 1 && n1 == n0 + 1 && rn == 1 && live == 1 && !mask && k0 == key && after) {
        return 1;
    }
    why = load == 1 ? "mounted, but the record or the key lookup does not match" : refusal(path, "the engine refused the pool file");
    return 0;
}
}  // namespace pool

// What stands where a layout check stopped (pool::probe_site): its bytes and, when they jump away, the file the jump ends in.
// #104's log named the place only, so nobody could tell whose code was there; #124's line in F5 sent the player to the game's
// version and to the renderer, while another mod stood there.
std::string utf8(const std::filesystem::path& p);
struct Probe {
    bool read = false, jump = false;
    std::string bytes, file;  // file: "" = the jump ends in memory of no file
};
Probe probe()
{
    Probe r;
    uint8_t b[17]{}, relay[14]{};
    const uintptr_t at = IRIS_AT(pool::probe_site);
    if (!safe_read(at, b, sizeof b))
        return r;
    r.read = true;
    for (const uint8_t c : b) {
        char t[4];
        snprintf(t, sizeof t, "%02x ", unsigned(c));
        r.bytes += t;
    }
    r.bytes.pop_back();
    static constexpr uint8_t far_jump[] = {0xff, 0x25, 0, 0, 0, 0};  // jmp [rip+0], the address right behind it
    uintptr_t to = 0;
    if (b[0] == 0xe9) {
        int32_t rel = 0;
        memcpy(&rel, b + 1, sizeof rel);
        to = at + 5 + static_cast<int64_t>(rel);
        if (safe_read(to, relay, sizeof relay) && !memcmp(relay, far_jump, sizeof far_jump))
            memcpy(&to, relay + 6, sizeof to);
    } else if (!memcmp(b, far_jump, sizeof far_jump))
        memcpy(&to, b + 6, sizeof to);
    if (!to)
        return r;
    r.jump = true;
    HMODULE m = nullptr;
    wchar_t w[1024]{};
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(to), &m) &&
        m && GetModuleFileNameW(m, w, DWORD(std::size(w) - 1)))
        r.file = utf8(std::filesystem::path(w).filename());
    return r;
}
std::string probe_text()  // for the log
{
    const Probe p = probe();
    if (!p.read)
        return "not readable";
    return p.bytes + (!p.jump ? "" : p.file.empty() ? ", a jump to memory of no file" : ", a jump into " + p.file);
}
std::string probe_line()  // the same with its place
{
    char at[24];
    snprintf(at, sizeof at, "+%llx", (unsigned long long)pool::probe_site);
    return at + (" (" + probe_text() + ")");
}
std::string probe_advice(const std::string& what)  // for the player: what is off, whose change it is, what to do
{
    const Probe p = probe();
    const std::string off = what + " are off: ", unknown = " has changed this part of the game in a way Modmee does not know. ";
    if (p.file.empty())
        return off + "the runner or another mod" + unknown + "Start once without other mods: that shows which one it is. modmee.log names the place.";
    std::string end = p.file.size() > 4 ? p.file.substr(p.file.size() - 4) : "";
    for (char& c : end)
        c = c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c;
    if (end == ".exe")
        return off + "the runner (" + p.file + ")" + unknown + "Update Modmee and the runner. modmee.log names the place.";
    return off + p.file + unknown + "Start the game without " + p.file + " to use them.";
}
// Said once per start, when Modmee first goes past another mod's jump (pool::kept_find): which mod it is.
void note_front()
{
    static bool said = false;
    if (said || !pool::kept_find())
        return;
    said = true;
    pool::probe_site = pool::RVA_FIND;
    logf("IRIS: another mod's jump stands in front of the game's texture find at %s - Modmee calls the game's own code behind it", probe_line().c_str());
}

// Streaming and full-resolution texture bindings.
namespace tex {
constexpr uintptr_t RVA_SLOTS = 0x9c3e108, RVA_FIND_LOCKED = 0x4f66960, RVA_ADDREF = 0xe9be0, RVA_RELEASE = 0x108700, RVA_CHECK = 0x4dab9b0;
struct State {
    uintptr_t entry = 0, obj = 0;
    uint32_t fmt = 0;
    uint8_t pool = 0, moves_a = 0, moves_b = 0, mip_c = 0, mip_e = 0;
    uint16_t slot = 0, refs = 0;
    uint8_t flags_d = 0, flags_f = 0;
    bool read = false;  // the slot could be read (or there is none)
    bool known = true;  // false: the texture code differs from 1.0.2.1 - nothing read
    bool ready() const { return entry && slot && obj && mip_c && mip_e; }  // the rule of game+0x4DAB9B0
    bool idle() const { return !moves_a && !moves_b && !mip_c && !mip_e; }  // nothing streaming for it
};
// Recognize the original TLS read and the supported launcher helper.
bool find_locked_ok()
{
    pool::probe_site=RVA_FIND_LOCKED;
    unsigned char b[17]{};
    if (!safe_read(IRIS_AT(RVA_FIND_LOCKED), b, sizeof b))
        return false;
    static const unsigned char head[5] = {0x56, 0x48, 0x83, 0xec, 0x20}, tail[3] = {0x48, 0x89, 0xce};
    static const unsigned char gs[9] = {0x65, 0x48, 0x8b, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00}, nop4[4] = {0x0f, 0x1f, 0x40, 0x00};
    if (memcmp(b, head, 5) || memcmp(b + 14, tail, 3))
        return false;
    return !memcmp(b + 5, gs, 9) || (b[5] == 0xe8 && !memcmp(b + 10, nop4, 4));
}
// GUESS (0.42.0, #104). Other code can stand in front of the game's locked lookup: for one player the check above refused
// every eye colour from the start on in which he had changed his runner's settings, after two good starts that day; what
// stood there was not logged (it is now). Modmee uses the function for one thing, warm(): find a texture's entry while the
// pools stay as they are. The game's find (+4f66ac0, checked in pool::abi) under the lock the game holds while it loads a
// pool (+98cc238) gives the same entry; pool::mount() asks it that way for every colour. So what stands there is neither
// called nor followed, and every other check stays. iris_own_lookup=0: refuse the colours, as 0.41.2.
bool g_own_lookup = false;  // said once
bool lookup_ok()
{
    if (find_locked_ok())
        return true;
    unsigned char b[17]{};
    if (!g_cfg.iris_own_lookup || !safe_read(IRIS_AT(RVA_FIND_LOCKED), b, sizeof b))
        return false;
    if (!g_own_lookup) {
        g_own_lookup = true;
        logf("IRIS: the locked texture lookup (+%llx) is not the one of 1.0.2.1 now (%s) - Modmee does without it", (unsigned long long)RVA_FIND_LOCKED,
             probe_text().c_str());
    }
    return true;
}
bool abi()
{
    return pool::sig(RVA_ADDREF, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xcb}) &&
           pool::sig(RVA_RELEASE, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xcf, 0x48, 0x8d, 0x0d}) &&
           lookup_ok() &&
           pool::sig(RVA_CHECK, {0x31, 0xc0, 0x81, 0xf9, 0x00, 0x00, 0x00, 0x20, 0x72, 0x57}) &&
           // the check's slot read: mov rdx,[rip+0x4E92712] (= game+0x9C3E108), movzx eax,[rax+rcx*8+6], ... +0xC, +0xE
           pool::sig(0x4dab9ef, {0x48, 0x8b, 0x15, 0x12, 0x27, 0xe9, 0x04, 0x0f, 0xb7, 0x44, 0xc8, 0x06, 0xc1, 0xe0, 0x04, 0x8b, 0x4c, 0x02, 0x0c, 0x0f, 0xb6,
                                 0x44, 0x02, 0x0e}) &&
           pool::sig(0x513fe6c, {0xe8, 0x6f, 0x9d, 0xfa, 0xfa});  // the binder's call of 0xE9BE0
}
State read(uint64_t key)  // memory reads only (+ the lookup the file already uses)
{
    State s;
    // A first read during startup is not a permanent compatibility verdict.
    // Revalidate before lookup, including after renderer changes.
    if (pool::g_fault || !pool::abi() || !abi()) {
        s.known = false;
        return s;
    }
    bool fault = false;
    s.entry = key ? pool::seh_find(key, fault) : 0;
    if (fault)
        pool::g_fault = true;
    uint64_t e = 0;
    if (!s.entry || !rd(s.entry, e))
        return s;
    s.fmt = uint32_t(e) & 0xfff;
    s.pool = uint8_t(e >> 32);
    s.slot = uint16_t(e >> 48);
    uintptr_t base = 0;
    uint8_t b[16]{};
    if (!s.slot) {
        s.read = true;
        return s;
    }
    if (!rd(IRIS_AT(RVA_SLOTS), base) || !base || !safe_read(base + size_t(s.slot) * 16, b, sizeof b))
        return s;
    memcpy(&s.obj, b, 8);
    memcpy(&s.refs, b + 8, 2);
    s.flags_d = b[0xd], s.flags_f = b[0xf];
    s.moves_a = b[0xa], s.moves_b = b[0xb], s.mip_c = b[0xc], s.mip_e = b[0xe];
    s.read = true;
    return s;
}
std::string text(const State& s)
{
    char b[200];
    if (!s.known)
        snprintf(b, sizeof b, "not read (the texture code differs from 1.0.2.1)");
    else if (!s.entry)
        snprintf(b, sizeof b, "no pool entry (the key does not resolve)");
    else if (!s.read)
        snprintf(b, sizeof b, "entry %llx, slot %u not readable", (unsigned long long)s.entry, unsigned(s.slot));
    else if (!s.slot)
        snprintf(b, sizeof b, "format %03x pool %u, slot 0 (never referenced, no texture object) - NOT resident", s.fmt, unsigned(s.pool));
    else
        snprintf(b, sizeof b, "format %03x pool %u, slot %u, object %llx, refs %u, mips %u/%u, moves %u/%u - %s", s.fmt, unsigned(s.pool), unsigned(s.slot),
                 (unsigned long long)s.obj, unsigned(s.refs), unsigned(s.mip_c), unsigned(s.mip_e), unsigned(s.moves_a), unsigned(s.moves_b),
                 s.ready() ? "resident" : "NOT resident");
    return b;
}
uintptr_t seh_find_locked(uint64_t k, bool& fault)
{
    auto f = reinterpret_cast<uintptr_t (*)(uint64_t)>(IRIS_AT(RVA_FIND_LOCKED));
    __try {
        return f(k);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fault = true;
        return 0;
    }
}
bool seh_ref(uintptr_t entry, bool add)
{
    auto f = reinterpret_cast<void (*)(uintptr_t, uint32_t)>(IRIS_AT(add ? RVA_ADDREF : RVA_RELEASE));
    __try {
        f(entry, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// Keep a reference until the matching material is restored or replaced.
// 1 referenced, 0 no entry / other code, -1 fault inside the engine (no more iris engine calls this session)
int warm(uint64_t key, uintptr_t& entry)
{
    entry = 0;
    if (!abi() || pool::g_fault)
        return 0;
    bool fault = false;
    uintptr_t e = 0;
    if (find_locked_ok())
        e = seh_find_locked(key, fault);
    else {  // (lookup_ok() let it pass: never call what stands there)
        if (!g_cfg.iris_own_lookup || !pool::abi())
            return 0;
        cat::Lock lk(IRIS_AT(pool::RVA_CHANGE_LOCK));
        if (lk.held)
            e = pool::seh_find(key, fault);
    }
    if (fault) {
        pool::g_fault = true;
        return -1;
    }
    if (!e)
        return 0;
    if (!seh_ref(e, true)) {
        pool::g_fault = true;
        return -1;
    }
    entry = e;
    return 1;
}
void unwarm(uintptr_t entry)
{
    if (entry && !pool::g_fault && abi() && !seh_ref(entry, false)) {
        pool::g_fault = true;
        logf("IRIS: FAULT giving our texture reference back (entry %llx) - no more iris engine calls this session", (unsigned long long)entry);
    }
}
// R7: the streamer asks for level + 1 units (build 1.0.2.1, 0x4f9a48a -> 0x4f9a600).
// The four-unit eye uses 3 for full resolution. 4 is the no-user sentinel.
// Release the very same demand counter, even if settings changed during the request.
constexpr uint32_t EYE_FULL_LEVEL = 3;
constexpr uint32_t NO_LEVEL = 4;
constexpr uintptr_t RVA_BIND = 0x7b30, RVA_MOVE = 0x4dac460, RVA_BINDINGS = 0x98cc2d0;
bool bind_abi()
{
    return pool::sig(RVA_BIND, {0x56, 0x53, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xce, 0x48, 0x89, 0xd1, 0x44, 0x89, 0xca, 0x44, 0x89, 0xc3}) &&
           pool::sig(RVA_MOVE, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x44, 0x38, 0xc2, 0x74, 0x2e}) &&
           pool::sig(0x4f9a600, {0x8d, 0x41, 0x01, 0x31, 0xd2, 0x80, 0xf9, 0x04, 0x0f, 0xb6, 0xc0, 0x0f, 0x44, 0xc2, 0xc3}) &&
           pool::sig(0x4dac072, {0xe8, 0xb9, 0xba, 0x25, 0xfb});  // the binder's call of 0x7B30
}
bool seh_bind(uint64_t key, uint16_t& index)
{
    auto f = reinterpret_cast<void (*)(uint16_t*, uint64_t, uint32_t, uint32_t)>(IRIS_AT(RVA_BIND));
    __try {
        f(&index, key, EYE_FULL_LEVEL, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool seh_unbind(uintptr_t binding)
{
    auto f = reinterpret_cast<void (*)(uintptr_t, uint32_t, uint32_t)>(IRIS_AT(RVA_MOVE));
    __try {
        f(binding, EYE_FULL_LEVEL, NO_LEVEL);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
uintptr_t binding_at(uint16_t index)  // the binding a 1-based index names (0: none)
{
    uintptr_t base = 0;
    return index && rd(IRIS_AT(RVA_BINDINGS), base) && base ? base + size_t(index - 1) * 16 : 0;
}
// 1 bound (binding = its address), 0 not (switched off / other code), -1 fault (no more iris engine calls)
int bind(uint64_t key, uintptr_t& binding)
{
    binding = 0;
    if (!bind_abi() || pool::g_fault)
        return 0;
    uint16_t index = 0;
    if (!seh_bind(key, index)) {
        pool::g_fault = true;
        return -1;
    }
    binding = binding_at(index);
    return binding ? 1 : 0;
}
void unbind(uintptr_t binding)
{
    if (binding && !pool::g_fault && bind_abi() && !seh_unbind(binding)) {
        pool::g_fault = true;
        logf("IRIS: FAULT giving our texture binding back (%llx) - no more iris engine calls this session", (unsigned long long)binding);
    }
}
}  // namespace tex

// ---- files: the game's own pools (read only) and ours
// Resolve the game data folder independently of the launcher location.
std::filesystem::path path_utf8(const std::string& s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), w.data(), n);
    return std::filesystem::path(w);
}
std::string small_file(const std::filesystem::path& p)
{
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec) || std::filesystem::file_size(p, ec) > 65536 || ec)
        return {};
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
std::string json_string(const std::string& text, const char* key)  // the first "key": "value" (\\ and \/ unescaped)
{
    const std::string k = std::string("\"") + key + "\"";
    size_t at = text.find(k);
    if (at == std::string::npos)
        return {};
    at = text.find(':', at + k.size());
    if (at == std::string::npos)
        return {};
    at = text.find_first_not_of(" \t\r\n", at + 1);
    if (at == std::string::npos || text[at] != '"')
        return {};
    std::string out;
    for (size_t i = at + 1; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '"')
            return out;
        if (c == '\\' && i + 1 < text.size()) {
            const char e = text[++i];
            out += e == 'n' ? '\n' : e == 't' ? '\t' : e;
            continue;
        }
        out += c;
    }
    return {};
}
// A text value of a TOML file: key = 'D:\Games\GTA6' or key = "D:\\Games\\GTA6" under [section]. Made for paths: only \\ and
// \" are escapes in "...", any other backslash stays ("D:\new" names a folder, no line break).
std::string toml_text(const std::string& text, std::string_view section, std::string_view key)
{
    auto trim = [](std::string_view s) {
        const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
        return a == s.npos ? std::string_view{} : s.substr(a, b - a + 1);
    };
    std::string_view rest = text;
    if (rest.starts_with("\xef\xbb\xbf"))
        rest.remove_prefix(3);
    bool inside = false;
    while (!rest.empty()) {
        const size_t end = rest.find('\n');
        std::string_view line = trim(rest.substr(0, end));
        rest = end == rest.npos ? std::string_view{} : rest.substr(end + 1);
        if (line.empty() || line[0] == '#')
            continue;
        if (line[0] == '[') {
            const size_t close = line.find(']');
            inside = close != line.npos && trim(line.substr(1, close - 1)) == section;
            continue;
        }
        const size_t eq = line.find('=');
        if (!inside || eq == line.npos || trim(line.substr(0, eq)) != key)
            continue;
        line = trim(line.substr(eq + 1));
        if (line.empty() || (line[0] != '\'' && line[0] != '"'))
            return {};
        std::string out;
        for (size_t i = 1; i < line.size(); ++i) {
            if (line[i] == line[0])
                return out;
            if (line[0] == '"' && line[i] == '\\' && i + 1 < line.size() && (line[i + 1] == '\\' || line[i + 1] == '"'))
                ++i;
            out += line[i];
        }
        return {};  // (no closing quote)
    }
    return {};
}
// The launcher passes paths.gameDir to the runner as LARP_GAME_DIR.
// Never use a launcher's save or cache directory as a game root.
struct GameRoot {
    std::filesystem::path dir;
    std::string from;  // where the folder is named, for the log
};
std::vector<GameRoot> game_roots()
{
    using Path = std::filesystem::path;
    std::vector<GameRoot> roots;
    auto add = [&](Path p, const std::string& from) {
        p = p.lexically_normal();
        if (!p.empty() && p.is_absolute() && p != p.root_path() &&
            std::none_of(roots.begin(), roots.end(), [&](const GameRoot& r) { return r.dir == p; }))
            roots.push_back({std::move(p), from});
    };
    if (auto* game = _wgetenv(L"LARP_GAME_DIR"); game && *game) add(Path(game), "LARP_GAME_DIR");
    wchar_t p[32768]{};
    const DWORD n = GetModuleFileNameW(nullptr, p, DWORD(std::size(p)));
    if (!n || n >= std::size(p)) return roots;
    const Path exe = Path(p).parent_path();
    auto config = [&](const Path& dir) {
        const auto j = json_string(small_file(dir / L"launcher-config.json"), "gameDir");
        if (!j.empty()) add(path_utf8(j), "launcher-config.json");
    };
    auto text = [&](const Path& file) {
        std::string t = small_file(file);
        if (t.starts_with("\xef\xbb\xbf")) t.erase(0, 3);
        while (!t.empty() && (t.back() == '\n' || t.back() == '\r' || t.back() == ' ')) t.pop_back();
        if (!t.empty()) add(path_utf8(t), "game-dir.txt");
    };
    config(exe);
    text(exe / L"game-dir.txt");
    if (exe != exe.root_path() && exe.parent_path() != exe.root_path()) {
        config(exe.parent_path());
        text(exe.parent_path() / L"game-dir.txt");
    }
    add(exe, "the program's folder");
    add(exe.parent_path(), "the folder above the program");
    if (auto* local = _wgetenv(L"LOCALAPPDATA"); local && *local)
        text(Path(local) / L"CNF-Larp" / L"game-dir.txt");
    if (!g_cfg.iris_find_folder)
        return roots;
    // 0.42.0 (#124): none of these is told where the game is by LMB 0.7 and later. Its launcher keeps the folder (or the
    // game's program in it) as [meta] game_dir in lmb.toml beside itself, one folder above bin\, clears every LARP_*
    // variable and names the game's program on the runner's command line. The studio (gs_gamefiles.hpp) reads that line,
    // the folder the player chose there (modmee.ini game_dir=) and the other launchers' settings. A loaded module's
    // folder is not asked: a mod can carry ped textures of its own there.
#ifdef MODMEE_LOCAL_GARMENTS
    auto in = mgs::gamefiles::windows_inputs(g_dir / L"modmee.ini");
    in.modules.clear();
    for (const auto& place : mgs::gamefiles::places(in))
        add(place.dir, place.from);
#endif
    for (const Path& dir : {exe, exe.parent_path()})
        if (const auto named = toml_text(small_file(dir / L"lmb.toml"), "meta", "game_dir"); !named.empty()) {
            Path game = path_utf8(named);
            std::error_code ec;
            if (std::filesystem::is_regular_file(game, ec))
                game = game.parent_path();
            add(game, "lmb.toml");
        }
    return roots;
}
std::vector<std::filesystem::path> g_pools;
std::map<uint64_t, std::filesystem::path> g_pool_of;
bool g_pools_done = false, pool_denied = false, pool_folder = false;
double pool_retry = 0;
uint64_t pool_failed_key = 0;
std::string pool_error;
void refresh_pools()
{
    g_pools_done = false;
    g_pool_of.clear();
    g_pools.clear();
    pool_error.clear();
    pool_retry = 0;
}
void find_pools()
{
    if (g_pools_done) return;
    g_pools_done = true;
    pool_denied = pool_folder = false;
    const auto t0 = GetTickCount64();
    std::string found, asked;  // which place named the folder; else all that were asked
    using Path = std::filesystem::path;
    using Iter = std::filesystem::directory_iterator;
    auto check = [](const std::error_code& ec) {
        if (ec && ec != std::errc::no_such_file_or_directory && ec != std::errc::not_a_directory)
            pool_denied = true;
    };
    try {
        for (const auto& [root, from] : game_roots()) {
            asked += (asked.empty() ? "" : ", ") + from;
            std::vector<Path> dirs{root / L"data" / L"ttdb" / L"peds"}, other;
            std::error_code ec;
            for (Iter it(root / L"pack", ec), end; !ec && it != end; it.increment(ec)) {
                if (dirs.size() >= 512) break;
                dirs.push_back(it->path() / L"data" / L"ttdb" / L"peds");
            }
            check(ec);
            for (const auto& dir : dirs) {
                ec.clear();
                Iter it(dir, ec), end;
                if (!ec) pool_folder = true;
                for (; !ec && it != end; it.increment(ec)) {
                    std::error_code file_ec;
                    if (!it->is_regular_file(file_ec)) { check(file_ec); continue; }
                    auto name = it->path().filename().u8string();
                    for (auto& ch : name)
                        if (ch >= u8'A' && ch <= u8'Z') ch += 32;
                    if (name.ends_with(u8".ttpf"))
                        (name.starts_with(u8"ttdb_peds") ? g_pools : other).push_back(it->path());
                }
                check(ec);
            }
            g_pools.insert(g_pools.end(),other.begin(),other.end());
            if (!g_pools.empty()) { found = from; break; }
        }
    } catch (const std::filesystem::filesystem_error&) {
        pool_denied = true;
    }
    logf("IRIS: %zu ped texture pools, folder=%d access_error=%d (%llu ms) %s%s",
         g_pools.size(), int(pool_folder), int(pool_denied), (unsigned long long)(GetTickCount64()-t0),
         found.empty() ? "asked: " : "from: ", found.empty() ? asked.c_str() : found.c_str());
}

std::string utf8(const std::filesystem::path& p)  // for log lines and notes only (never throws)
{
    const std::wstring w = p.wstring();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n > 0 ? n : 0), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
// positional reads of a file the game may hold open (shared for read, write and delete)
struct File {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit File(const std::filesystem::path& p)
    {
        h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                        FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    ~File()
    {
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    bool ok() const { return h != INVALID_HANDLE_VALUE; }
    iris_any::ReadAt reader()
    {
        return [this](uint64_t off, void* dst, size_t n) {
            uint8_t* d = static_cast<uint8_t*>(dst);
            while (n) {
                OVERLAPPED o{};
                o.Offset = DWORD(off);
                o.OffsetHigh = DWORD(off >> 32);
                const DWORD want = DWORD(std::min<size_t>(n, 1u << 24));
                DWORD got = 0;
                if (!ReadFile(h, d, want, &got, &o) || got != want)
                    return false;
                d += got;
                off += got;
                n -= got;
            }
            return true;
        };
    }
};
// All of the pool search above and below belongs to the thread that makes the pictures: the preparing one with eye_worker, else the
// script thread. A press only leaves a word that a failed search shall look again.
std::atomic<bool> pools_again{false};
double pool_clock() { return double(GetTickCount64()) * 0.001; }
bool stock_map(uint64_t key, iris_any::Bytes& data, std::string& why)
{
    const bool again = pools_again.exchange(false);
    if (!pool_error.empty()) {
        if (!again && key == pool_failed_key && pool_clock() < pool_retry) { why = pool_error; return false; }
        refresh_pools();
    }
    auto failed = [&]() {
        pool_failed_key = key;
        pool_error = why;
        pool_retry = pool_clock() + 5.0;
        return false;
    };
    find_pools();
    auto it = g_pool_of.find(key);
    if (it == g_pool_of.end()) {
        for (const auto& p : g_pools) {
            File f(p);
            if (!f.ok()) { pool_denied = true; continue; }
            if (iris_any::pool_has(f.reader(), key)) {
                it = g_pool_of.emplace(key, p).first;
                break;
            }
        }
        if (it == g_pool_of.end()) {
            why = pool_denied ? "Cannot read game texture pools. Check folder access and retry Preview."
                : !pool_folder && g_cfg.iris_find_folder ? "Game texture folder not found. Choose it in Custom clothing > Game files, then retry Preview."
                : !pool_folder ? "Game texture folder not found. Check the launcher game directory and retry Preview."
                : g_pools.empty() ? "No ped texture pools in the base game or packs. Retry Preview after loading."
                : "Eye map missing from the available pools. Check the game packs and retry Preview.";
            return failed();
        }
    }
    File f(it->second);
    if (!f.ok()) {
        why = "cannot open " + utf8(it->second.filename()) + " for reading (error " + std::to_string(GetLastError()) + ")";
        return failed();
    }
    if (!iris_any::load_eye(f.reader(), key, data, why)) {
        why += " (" + utf8(it->second.filename()) + ")";
        return failed();
    }
    return true;
}
std::string narrow(const std::filesystem::path& p)  // the engine's loader takes a char path ("" when it cannot be one)
{
    // The game reads it as UTF-8 (+1134909). Up to 0.42.1 it got the letters of Windows' code page: a letter outside English in the
    // folder's name (an umlaut, an accent) made another name of it, and the loader said no as it does on a hidden drive. English
    // letters are the same in both.
    if (pool::g_drives)
        return utf8(p);
    const std::wstring w = p.wstring();
    const int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return {};
    std::string s(size_t(n), '\0');
    BOOL lossy = FALSE;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.c_str(), int(w.size()), s.data(), n, nullptr, &lossy);
    return lossy ? std::string() : s;
}
// our pool file for (stock key, colour) under our key: made once, then read back to be sure
bool own_pool(uint64_t stock_key, uint32_t rgb, uint64_t key, std::filesystem::path& out, std::string& why, bool mounted = false)
{
    std::error_code ec;
    const auto dir = g_dir / L"modmee_iris";
    std::filesystem::create_directories(dir, ec);
    char name[40];
    snprintf(name, sizeof name, "%016llx.ttpf", (unsigned long long)key);
    out = dir / name;
    iris_any::Bytes data;
    // A self-consistent cache file can still hold the wrong tint or stale source pixels.
    // Compare to fresh production bytes. Never replace a file under a registered handle.
    iris_any::Stats st;
    if (!stock_map(stock_key, data, why))
        return false;
    if (!iris_any::recolour(data, rgb, &st) || st.bad || st.changed < 200) {
        why = "the map's blocks do not take the colour (changed " + std::to_string(st.changed) + ", unreadable " + std::to_string(st.bad) + ")";
        return false;
    }
    const iris_any::Bytes pool = iris_any::build_pool(data, key);
    const bool rewrite = std::filesystem::is_regular_file(out, ec);
    if (rewrite && std::filesystem::file_size(out, ec) == pool.size() && !ec) {
        File f(out);
        iris_any::Bytes now(pool.size());
        if (f.ok() && f.reader()(0, now.data(), now.size()) && now == pool)
            return true;
    }
    if (mounted) {
        why = "registered pool missing or stale, keeping current eyes until a fresh session";
        return false;
    }
    const auto tmp = dir / (std::string(name) + ".tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(pool.data()), std::streamsize(pool.size()));
        if (!f) {
            why = "cannot write " + utf8(tmp);
            return false;
        }
    }
    std::filesystem::rename(tmp, out, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        why = "cannot write " + utf8(out);
        return false;
    }
    iris_any::Bytes back;
    File f(out);
    if (!f.ok() || !iris_any::load_eye(f.reader(), key, back, why) || back != data) {
        why = "our pool file does not read back";
        return false;
    }
    if (rewrite)
        logf("IRIS: %s written again with compressed chunks (stale cache), %s, crc %08x", name,
             iris_any::chunks_note(pool).c_str(), iris_any::crc32(pool.data(), pool.size()));
    else
        logf("IRIS: made %s from stock map %016llx: %d blocks recoloured, %d kept, iris middle brightness %.4f, %s, crc %08x", name,
             (unsigned long long)stock_key, st.changed, st.kept, st.pivot, iris_any::chunks_note(pool).c_str(), iris_any::crc32(pool.data(), pool.size()));
    return true;
}
// 0.42.3 (modmee.ini: eye_worker). own_pool() finds and reads the game's texture pool, recolours about 2400 blocks, compresses them
// and writes our file: 25 to 40 ms of one picture, and nothing in it is the game's memory. It runs on the preparing thread
// (core/file_lane.hpp) now, one picture at a time. While it is being made the eyes stay as they are; the tick that asked asks again,
// with everything about the actor and the look read anew, and only then the game is told to load the file.
struct EyeFile {
    uint64_t stock = 0, key = 0;
    uint32_t rgb = 0;
    bool mounted = false, ok = false;
    std::filesystem::path file;
    std::string why;
    uint64_t at = 0;                // when it was finished
    std::atomic<bool> done{false};  // set last: from then on it belongs to the script thread
};
std::shared_ptr<EyeFile> eye_file;
enum class EyeMade { here, later, yes, no };  // here: no thread for it, make it in this tick as up to 0.42.2
bool eye_making() { return eye_file && !eye_file->done.load(std::memory_order_acquire); }
EyeMade eye_beside(uint64_t stock, uint32_t rgb, uint64_t key, bool mounted, std::filesystem::path& file, std::string& why)
{
    if (!g_cfg.eye_worker && !eye_file)
        return EyeMade::here;
    if (eye_making())
        return EyeMade::later;  // another colour may be on its way: this one is next
    if (const auto f = eye_file) {
        eye_file.reset();
        if (f->stock == stock && f->key == key && f->rgb == rgb && f->mounted == mounted && GetTickCount64() - f->at < 2000) {
            file = f->file;
            why = f->why;
            if (f->ok)
                eye_file = f;  // (the eye's drawing may not be complete yet: the caller comes back within a second)
            return f->ok ? EyeMade::yes : EyeMade::no;
        }
    }
    if (!g_cfg.eye_worker)
        return EyeMade::here;
    const auto w = std::make_shared<EyeFile>();
    w->stock = stock, w->rgb = rgb, w->key = key, w->mounted = mounted;
    if (!g_prep.give([w] {
            struct Done {  // on every way out: a picture that is never done keeps every eye colour waiting until the game is started again
                EyeFile& f;
                ~Done()
                {
                    f.at = GetTickCount64();
                    f.done.store(true, std::memory_order_release);
                }
            } over{*w};
            auto make = [&f = *w] { f.ok = own_pool(f.stock, f.rgb, f.key, f.file, f.why, f.mounted); };
            SteadyNote note;
            try {
                if (steady_try(make, note))
                    return;
            } catch (...) {
                steady_plain("an error without a name", note);
            }
            logf("IRIS: the picture of #%06x was stopped by an error: %s", w->rgb, note.text);
            w->why = "An error stopped it. Choose the colour again.";
        }))
        return EyeMade::here;
    eye_file = w;
    return EyeMade::later;
}


// Read the albedo of the exact variant being worn.
uint64_t albedo_of(uint32_t h, uint32_t v)
{
    uint64_t k = 0;
    cat::Lock lk(IRIS_AT(cat::RVA_LOCK));
    cat::Cat c;
    uintptr_t p = 0, sp = 0;
    int32_t n = 0, allocated = 0;
    if (lk.held && cat::read(c) && (p = cat::find(c, h)) && rd(p + 8, allocated) && rd(p + 0x0C, n) && rd(p + 0x10, sp) && sp)
        for (int32_t i = 0; i < n && i < allocated && i < 64 && !k; ++i) {
            uint32_t sv = 0;
            if (rd(sp + size_t(i) * iris_any::STATE, sv) && sv == v)
                rd(sp + size_t(i) * iris_any::STATE + 16, k);
        }
    return k;
}

struct Ask {
    uint32_t who = 0;
    int rgb = -1;
    bool on = false;
    bool drag = false;  // Preview only, never commit a wheel event.
} g_ask, g_preview;
std::string g_note;  // the Face page's status line
bool g_was_on = false;
void say(const std::string& s) { g_note = s; }
double g_look_at = -1;  // < 0: no look due
struct Events {
    bool cc_open = false;
    uint32_t load = 0, who = 0, seen = 0;
} g_events;  // what the tick saw last (F5, load, played one, the gate's sightings)
void look_due(double in)
{
    const double t = g_now + in;
    if (g_look_at < 0 || t < g_look_at)
        g_look_at = t;
}
// What keeps the colour from the played one now, in words for the log and for F5; nullptr: nothing.
const char* world_wait(uint32_t who)
{
    if (g_cc.open || g_subj.on || g_pe.on) return "F5 is not closed all the way yet";
    if (g_load_now || g_load_screen) return "the game is loading";
    if (!who || g_who_played != who || !who_fresh() || !real_player_ptr()) return "the game is changing the character you play";
    if (!clothing_rgb::eligibleWorld()) return "the character is held by the game or by another part of Modmee (a mission, an activity, someone else's body)";
    if (clothing_rgb::busy()) return "another change of the clothes or the body is still running";
    if (coll_valid(g_pending)) return "clothes are still on their way";
    return nullptr;
}
bool world_ok(uint32_t who) { return !world_wait(who); }
std::string hex6(uint32_t rgb)
{
    char b[12];
    snprintf(b, sizeof b, "#%06X", rgb & 0xffffff);
    return b;
}
constexpr int DRAG_MAX = 6;
int g_drag_made = 0;
uint32_t g_primed = 0;
// 0.42.3 (#135: "Jason's colour cannot be changed", and nothing said why). A colour somebody chose waits while F5 or the
// game is busy with something else. It still does, but after WAIT_SAID seconds the log names what it waits for (another
// reason again later, four lines for one colour at most), and the Face page says that it is not on yet.
constexpr double WAIT_SAID = 3;
struct Held {
    double since = -1, next = 0;
    std::string_view told;
    int lines = 0;
    bool tell(std::string_view why)  // true: say it now
    {
        if (since < 0) since = g_now, next = g_now + WAIT_SAID;
        if (g_now < next || told == why || lines >= 4) return false;
        told = why, next = g_now + WAIT_SAID, ++lines;
        return true;
    }
} g_held_f5, g_held_player;
// What the last visit to F5 left undone. The status line belongs to the open editor, so a colour that failed after it was
// closed told nobody: this row stands under the status line until another colour is chosen or the colour is on.
struct Left {
    uint32_t who = 0;
    std::string text;
    bool player = false;  // about the played one after F5 closed (false: an Apply that F5's closing cut off)
} g_left;
void not_taken(const char* what)
{
    logf("IRIS: %s was not taken: page %d, played %08x, shown %08x, person %d, compare %d, rows %d", what, int(g_cc.page), g_who_played, g_cc_who,
         int(g_pe.on || g_npc_browse), int(g_cc.cmp), int(material_rgb::irisOpen));
}
void leave_note(uint32_t who, bool player, const std::string& text)
{
    if (player && g_left.who == who && !g_left.player && !g_left.text.empty()) return;  // (their own Apply says more)
    g_left = {who, text, player};
}

#include "iris_surface.inc"
void tick() { surface::tick(); }

// Dress notifications can arrive on game threads. Only signal the next
// player check. Never touch a material from the outfit callback.
void seen(uint32_t who, const std::vector<Item>& game)
{
    if (!surface::supported(who) || !want_of(who).load(std::memory_order_acquire))
        return;
    for (const auto& i : game)
        if (story_body::place(i.h) == story_body::face) {
            g_seen.fetch_add(1, std::memory_order_acq_rel);
            return;
        }
}

// ---- F5 Face rows
void rows(CcView& v)
{
    material_rgb::irisOpen = false;
    if (g_pe.on || g_npc_browse || g_cc.cmp)
        return;
    const uint32_t who = g_cc_who;
    if (who != PERSCHAR_LUCIA && who != PERSCHAR_JASON)
        return;
    cc_row(v, 2, "IRIS COLOUR");
    if (who != g_who_played) {
        cc_row(v, 4, "Only for the character you play now.");  // (word for word as in the language files)
        cc_row(v, 4, who == PERSCHAR_JASON ? "For Jason's eyes, switch to Jason in the game first." : "For Lucia's eyes, switch to Lucia in the game first.");
        return;
    }
    auto& c = material_rgb::irisColour;
    if (g_primed != who) {
        g_primed = who;
        c.base = DEFAULT_RGB;
        c.reset();
        if (const int s = saved_rgb(who); s >= 0) {
            c.read(s);
            c.edited = true;
        }
        g_note.clear();
    }
    material_rgb::irisOpen = true;
    c.draw(v, "Iris", material_rgb::irisTrack);
    // The wheel quantizes HSV. Preview the exact slider bytes without touching the saved choice.
    cc_row(v, 0, "Preview RGB", A_PREVIEW_RGB, 0, hex6(uint32_t(c.rgb)));
    cc_row(v, 0, "Reset preview", A_RESET_PREVIEW, 0, "Original eyes in the editor only");
    cc_row(v, 0, "Apply to the irises", A_APPLY, 0, hex6(uint32_t(c.rgb)));
    if (saved_rgb(who) >= 0)
        cc_row(v, 0, "Reset irises", A_RESET, 0, "Restore the original colour");
    cc_row(v, 4, !g_note.empty() ? g_note :
           "Release the wheel or select Preview RGB. Apply saves the colour for when F5 closes.");
    if (g_left.who == who && !g_left.text.empty())
        cc_row(v, 4, g_left.text);
}
bool editing()
{
    return g_cc.open && g_cc.page == P_FACE && !g_pe.on && !g_npc_browse && !g_cc.cmp &&
           g_cc_who == g_who_played && surface::supported(g_cc_who) && material_rgb::irisOpen;
}
void let_go()
{
    if (!editing()) { not_taken("the colour of the wheel"); return; }
    g_left = {};
    const int rgb = material_rgb::irisColour.rgb & 0xffffff;
    surface::chosen();
    g_preview = {g_cc_who, rgb, true, true};
    say("Previewing " + hex6(uint32_t(rgb)) + "...");
}
void press(int act)
{
    if (!editing()) { not_taken("a press on the eye colour"); return; }
    g_left = {};
    const uint32_t who = g_cc_who;
    if (act == A_PREVIEW_RGB || act == A_APPLY) pools_again = true;  // (a search that failed looks again at once)
    if (act == A_PREVIEW_RGB) {
        let_go();
    } else if (act == A_RESET_PREVIEW) {
        surface::chosen();
        g_preview = {who, -1, true, true};
        say("Restoring original eyes in the preview. Saved colour unchanged.");
    } else if (act == A_APPLY) {
        // The editor commits this selection only after material readback.
        const int rgb = material_rgb::irisColour.rgb & 0xffffff;
        surface::chosen();
        g_preview = {who, rgb, true, false};
        say("Checking " + hex6(uint32_t(rgb)) + " on this look before saving...");
    } else if (act == A_RESET) {
        saved_set(who, -1);
        if (!saved_store()) {
            saved_load();
            say("Could not save modmee_iris.tsv.");
            return;
        }
        surface::chosen();
        g_ask = g_preview = {who, -1, true};
        material_rgb::irisColour.reset();
        say("Original eyes saved.");
    }
}
}  // namespace iris_live

namespace imp {
constexpr uintptr_t RVA_RS_INST = 0x07BC7FC0u, RVA_RS_VT = 0x0631CDD0u, RVA_GET_MODULE = 0x055AEC90u,
                    RVA_MAKE_IDX = 0x04D9EDB0u, RVA_IS_LOADED = 0x04E51F40u, RVA_SET_HANDLE = 0x05561790u,
                    RVA_SET_RSC = 0x055AEC40u;
constexpr size_t VT_ENTRY_IDX = 0x2A8u, VT_H32 = 0x2B0u, VT_H64 = 0x2B8u, VT_TYPE = 0x2C0u, VT_SIZE = 0x2E8u, VT_IS_RSC = 0x308u;
constexpr size_t MOD_BASE = 0x08u, MODVT_FIND = 0x10u, MODVT_H64 = 0xC8u;
constexpr uint16_t BAD_RAW = 0xFFFFu;
constexpr uint32_t BAD_TYPE = 0xFFu, BAD_LOCAL = 0x3FFFFFu, BAD_STR = 0xFFFFFFFFu;
constexpr DWORD IMAGE_SIZE = 0x0B06D000u, IMAGE_STAMP = 0x6AF783D4u;  // game_scarlett_master.exe 1.0.2.1 (vise-vfs's check)
struct Key { uint32_t kind, pad; uint64_t hash; };

using EntryIdxFn = uint16_t (*)(void*, const char*);
using H32Fn = uint32_t (*)(void*, uint32_t);
using H64Fn = uint64_t (*)(void*, uint32_t);
using TypeFn = uint32_t (*)(void*, uint32_t);
using SizeFn = uint64_t (*)(void*, uint32_t);
using IsRscFn = uint8_t (*)(void*, uint32_t);
using GetModFn = void* (*)(uint32_t);
using ModH64Fn = uint8_t (*)(void*);
using ModFindFn = void (*)(void*, uint32_t*, const Key*);
using MakeIdxFn = uint32_t* (*)(uint32_t, uint32_t*, uint32_t);
using IsLoadedFn = uint8_t (*)(uint32_t);
using SetHandleFn = void (*)(uint32_t*, uint32_t);
using SetRscFn = void (*)(uint32_t, uint8_t);

struct Meta { uint16_t raw = BAD_RAW; uint32_t type = BAD_TYPE, h32 = 0; uint64_t h64 = 0, size = 0; uint8_t rsc = 0; };

template <class F>
F vfn(uintptr_t vt, size_t off)
{
    uintptr_t a = 0;
    return (rd(vt + off, a) && a) ? reinterpret_cast<F>(a) : nullptr;
}
// the RawStreamer instance, only when its vtable is the 1.0.2.1 one (as vise-vfs checks); 0 = not ready / other build
uintptr_t raw_streamer(uintptr_t& vt)
{
    vt = 0;
    uintptr_t inst = 0, v = 0;
    if (!g_base || !rd(g_base + RVA_RS_INST, inst) || !inst || !rd(inst, v) || v != g_base + RVA_RS_VT)
        return 0;
    vt = v;
    return inst;
}
bool build_ok(std::string& why)
{
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!g_base || !safe_read(g_base, &dos, sizeof dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        !safe_read(g_base + static_cast<uintptr_t>(dos.e_lfanew), &nt, sizeof nt)) {
        why = "the game image cannot be read";
        return false;
    }
    if (nt.OptionalHeader.SizeOfImage != IMAGE_SIZE || nt.FileHeader.TimeDateStamp != IMAGE_STAMP) {
        why = "not the 1.0.2.1 game (the addresses are for that one)";
        return false;
    }
    return true;
}
// --- the game calls, each under SEH (plain data only in these functions: MSVC __try) ---
bool seh_bind(uintptr_t rs, uintptr_t vt, const char* path, Meta* m)
{
    auto f_idx = vfn<EntryIdxFn>(vt, VT_ENTRY_IDX);
    auto f_h32 = vfn<H32Fn>(vt, VT_H32);
    auto f_h64 = vfn<H64Fn>(vt, VT_H64);
    auto f_type = vfn<TypeFn>(vt, VT_TYPE);
    auto f_size = vfn<SizeFn>(vt, VT_SIZE);
    auto f_rsc = vfn<IsRscFn>(vt, VT_IS_RSC);
    if (!f_idx || !f_h32 || !f_h64 || !f_type || !f_rsc)
        return false;
    void* self = reinterpret_cast<void*>(rs);
    __try {
        if(path)m->raw = f_idx(self, path); // null path only rereads an existing raw entry
        if (m->raw == BAD_RAW)
            return true;
        m->type = f_type(self, m->raw);
        if (m->type >= BAD_TYPE)
            return true;
        m->h32 = f_h32(self, m->raw);
        m->h64 = f_h64(self, m->raw);
        m->rsc = f_rsc(self, m->raw);
        m->size = f_size ? f_size(self, m->raw) : 0;  // GUESS (+0x2E8 GetEntrySize, rage9 notes): logged only
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m->raw = BAD_RAW;
        return false;
    }
}
bool seh_slot(uint32_t type, uint32_t h32, uint64_t h64, uint32_t* local, uint32_t* str)
{
    *local = BAD_LOCAL, *str = BAD_STR;
    auto get_mod = reinterpret_cast<GetModFn>(g_base + RVA_GET_MODULE);
    auto make_idx = reinterpret_cast<MakeIdxFn>(g_base + RVA_MAKE_IDX);
    __try {
        void* mod = get_mod(type);
        if (!mod)
            return false;
        uintptr_t mvt = 0;
        uint32_t base = 0;
        if (!rd(reinterpret_cast<uintptr_t>(mod), mvt) || !mvt || !rd(reinterpret_cast<uintptr_t>(mod) + MOD_BASE, base))
            return false;
        auto uses64 = vfn<ModH64Fn>(mvt, MODVT_H64);
        auto find = vfn<ModFindFn>(mvt, MODVT_FIND);
        if (!uses64 || !find)
            return false;
        Key k{};
        if (uses64(mod))
            k.kind = 4u, k.hash = h64;
        else
            k.kind = 3u, k.hash = h32;
        find(mod, local, &k);
        if (*local != BAD_LOCAL)
            make_idx(base, str, *local);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *local = BAD_LOCAL, *str = BAD_STR;
        return false;
    }
}
// 1 loaded, 0 not loaded, -1 the call faulted (treated as loaded: fail closed)
int seh_loaded(uint32_t str)
{
    auto f = reinterpret_cast<IsLoadedFn>(g_base + RVA_IS_LOADED);
    __try {
        return f(str) != 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
bool seh_swap(uint32_t str, uint32_t raw, uint8_t rsc)
{
    auto set_h = reinterpret_cast<SetHandleFn>(g_base + RVA_SET_HANDLE);
    auto set_r = reinterpret_cast<SetRscFn>(g_base + RVA_SET_RSC);
    __try {
        uint32_t s = str;
        set_h(&s, raw);
        set_r(str, rsc);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct File {
    std::filesystem::path src, live;
    std::string stem;
    uint64_t bytes = 0;
    Meta m;
    uint32_t local = BAD_LOCAL, str = BAD_STR;
    int loaded = -1;
    std::string state = "new";
};
struct Job {
    int st = 0;  // 0 idle, 1 waiting until the game lets go of the pieces
    bool undo = false;
    std::string step;
    std::vector<File> f;
    std::vector<Item> before, rest;  // worn before the apply / what the take-off asked for
    bool took_off = false;
    vise::NativeHandle me{};
    double t0 = 0, next = 0;
} g_job;
std::vector<File> g_last;  // the last applied set (status, undo)
int g_gen = 0;

std::filesystem::path kit_dir()
{
#ifdef MODMEE_LOCAL_GARMENTS
    return g_dir / L"modmee_conv" / L"kit";
#else
    return std::filesystem::path(g_cfg.import_kit);
#endif
}
std::filesystem::path step_dir(const std::string& a)
{
    if (a.find(':') != std::string::npos || a.find('\\') != std::string::npos || a.find('/') != std::string::npos)
        return std::filesystem::path(a);
    return kit_dir() / ("stream-" + a);
}
// manifest.txt (mkkit.py: JSON {name: {sha256, bytes, ...}}): the bytes of one entry, -1 = not listed
long long manifest_bytes(const std::string& text, const std::string& stem)
{
    const auto at = text.find("\"" + stem + "\"");
    if (at == std::string::npos)
        return -1;
    const auto b = text.find("\"bytes\"", at);
    const auto end = text.find('}', at);
    if (b == std::string::npos || (end != std::string::npos && b > end))
        return -1;
    const auto c = text.find(':', b);
    return c == std::string::npos ? -1 : atoll(text.c_str() + c + 1);
}
std::string lower(std::string s)
{
    for (auto& ch : s)
        ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    return s;
}
// the worn items that are this set's piece: items.txt in the step folder (hex item hashes, or "name N" = every
// wardrobe piece called N), else the crew neck rule (GUESS: the shop crew neck items are wardrobe name 1012)

}

std::vector<std::string> sc_split(const std::string& x, char c){
    std::vector<std::string> r;
    std::istringstream s(x);
    for(std::string t;std::getline(s,t,c);)r.push_back(t);
    return r;
}
std::string sc_read_file(const std::filesystem::path& path){
    std::ifstream in(path);
    return std::string(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
}

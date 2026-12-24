// modmee.asi - the VISE plugin is only this loader. It runs modmee_core.dll (the actual
// mod) from a fresh copy and swaps in a new build whenever that file changes, so the mod can be
// updated while the game runs. VISE itself only loads plugins at game start.
//
// SPDX-License-Identifier: GPL-3.0-or-later
// The core is built on research and data from Z-ROX: credit KLVS and Z-ROX.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <vise.hpp>
#include "vise_compat.hpp"
#include "script_host.hpp"
#include <chrono>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

namespace {

using init_fn = int (*)(const vise_host_api_v1*, const wchar_t*);
using tick_fn = void (*)(double);
using shutdown_fn = void (*)();

const vise_host_api_v1* g_api = nullptr;
vise_handle_t g_tick{};
std::filesystem::path g_dir, g_core_dir, g_core_src;
std::wstring g_base;  // the name of this .asi without the ending: every file of the mod starts with it
bool g_stand_down = false;
bool g_hot = false;  // #18: VISE loaded a copy of this .asi from plugins\.vise-hot (its plugin watch)
HMODULE g_core = nullptr;
std::filesystem::path g_core_copy;
tick_fn g_core_tick = nullptr;
shutdown_fn g_core_shutdown = nullptr;
// ZIP timestamps can be localized on extraction and even land hours in
// the future. They identify changes, never how long a copy has settled.
struct CoreStamp {
    FILETIME modified{};
    DWORD high = 0, low = 0;
    bool operator==(const CoreStamp& b) const {
        return high == b.high && low == b.low && CompareFileTime(&modified, &b.modified) == 0;
    }
};
CoreStamp g_loaded{}, g_candidate{};
bool g_observing = false, g_missing = false;
ULONGLONG g_stable_since = 0, g_retry_after = 0;
ULONGLONG g_next_check = 0;
int g_failures = 0;

void logf(const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (FILE* f = _wfopen((g_dir / (g_base + L".log")).c_str(), L"ab")) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        fprintf(f, "%02d:%02d:%02d.%03d [loader] %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, buf);
        fclose(f);
    }
}

// #18 (12-11): where the mod's files are and the name they start with. With enable_plugin_watch = true VISE 0.4.0
// loads a copy of the .asi, plugins\.vise-hot\modmee.<n>.<pid>.asi: the core, the ini and the log stay in the real
// plugins folder under the real name (before, the loader looked for modmee.<n>.<pid>_core in .vise-hot - no core, and
// the log went into that hidden copy folder).
void set_paths(const std::filesystem::path& self)
{
    g_dir = self.parent_path();
    std::wstring base = self.stem().wstring();
    if (_wcsicmp(g_dir.filename().c_str(), L".vise-hot") == 0) {
        g_hot = true;
        g_dir = g_dir.parent_path();
        for (int k = 0; k < 2; ++k) {  // ".<pid>", then ".<n>"
            const size_t dot = base.rfind(L'.');
            if (dot == std::wstring::npos || dot == 0 || dot + 1 >= base.size() ||
                base.find_first_not_of(L"0123456789", dot + 1) != std::wstring::npos)
                break;
            base.resize(dot);
        }
    }
    g_base = base;
    g_core_dir = g_dir / (g_base + L"_core");
    g_core_src = g_core_dir / (g_base + L"_core.dll");
}

// #18: which VISE this is, for the log: the version from vise-bundle.json next to vise_core.dll (the runner bundle
// ships it; vise_core.dll has no version resource) and the host's ABI against the one this build was made for.
std::string vise_text(const vise_host_api_v1* host)
{
    std::string ver = "version unknown";
    std::filesystem::path core;
    if (HMODULE m = GetModuleHandleW(L"vise_core.dll")) {
        wchar_t p[MAX_PATH] = {};
        if (GetModuleFileNameW(m, p, MAX_PATH))
            core = p;
    }
    if (!core.empty()) {
        if (FILE* f = _wfopen((core.parent_path() / L"vise-bundle.json").c_str(), L"rb")) {
            char b[4096] = {};
            const size_t n = fread(b, 1, sizeof b - 1, f);
            fclose(f);
            b[n] = 0;
            if (const char* v = strstr(b, "\"version\"")) {
                v = strchr(v + 9, '"');
                const char* e = v ? strchr(v + 1, '"') : nullptr;
                if (v && e && e - v < 40)
                    ver = "version " + std::string(v + 1, e);
            }
        } else
            ver = "version unknown (no vise-bundle.json next to vise_core.dll)";
    } else
        ver = "version unknown (vise_core.dll not loaded under that name)";
    char b[512];
    snprintf(b, sizeof b, "VISE %s, host ABI %u.%u (table %u bytes) - this build needs ABI %d.%d+ (%u bytes); vise_core.dll: %ls",
             ver.c_str(), host && host->size>=8 ? host->abi_major : 0u, host && host->size>=8 ? host->abi_minor : 0u,
             host ? host->size : 0u, VISE_ABI_MAJOR, int(modmee::compat::editor_minor),
             modmee::compat::editor_bytes, core.empty() ? L"?" : core.c_str());
    return b;
}

void unload_core()
{
    if (!g_core)
        return;
    if (g_core_shutdown)
        g_core_shutdown();
    FreeLibrary(g_core);
    g_core = nullptr;
    g_core_tick = nullptr;
    g_core_shutdown = nullptr;
    std::error_code ec;
    std::filesystem::remove(g_core_copy, ec);
}

// Loads the current core build from a copy (the build itself stays free to overwrite).
bool load_core(const CoreStamp& expected)
{
    // A paused copy can have the same size and timestamp for several polls.
    // Hold a read handle which excludes writers and replacements through the
    // copy. Keep an already running core intact if the source is still busy.
    HANDLE file = CreateFileW(g_core_src.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        logf("core not readable yet (error %lu)", GetLastError());
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file, &info) ||
        CoreStamp{info.ftLastWriteTime, info.nFileSizeHigh, info.nFileSizeLow} != expected) {
        CloseHandle(file);
        return false;
    }
    wchar_t name[64];
    swprintf(name, 64, L"live_%llu.dll", static_cast<unsigned long long>(GetTickCount64()));
    const auto copy = g_core_dir / name;
    const bool copied = CopyFileW(g_core_src.c_str(), copy.c_str(), TRUE) != 0;
    const DWORD err = copied ? ERROR_SUCCESS : GetLastError();
    CloseHandle(file);
    if (!copied) {
        logf("could not copy the core (error %lu)", err);
        return false;
    }
    HMODULE next = LoadLibraryW(copy.c_str());
    if (!next) {
        logf("could not load the core (error %lu)", GetLastError());
        DeleteFileW(copy.c_str());
        return false;
    }
    auto init = reinterpret_cast<init_fn>(GetProcAddress(next, "core_init"));
    const auto tick = reinterpret_cast<tick_fn>(GetProcAddress(next, "core_tick"));
    const auto shutdown = reinterpret_cast<shutdown_fn>(GetProcAddress(next, "core_shutdown"));
    if (!init || !tick || !shutdown) {
        logf("the core lacks its entry points");
        FreeLibrary(next);
        DeleteFileW(copy.c_str());
        return false;
    }
    unload_core();
    g_core = next;
    g_core_copy = copy;
    g_core_tick = tick;
    g_core_shutdown = shutdown;
    const int st = init(g_api, g_dir.c_str());
    logf("core loaded (%ls), init=%d", g_core_copy.filename().c_str(), st);
    if (st != 0) {
        unload_core();
        return false;
    }
    g_loaded = expected;
    vise::Host(g_api).log(VISE_LOG_INFO, "[modmee] core loaded, init=0");
    return true;
}

// Versions before 0.20.0 were called lucia_mandy.asi, with the core in lucia_mandy_core. Two loaders
// would run the mod twice, so an old one found next to this one is switched off (renamed to .off; a
// loaded file can be renamed, not deleted). If it is already running in this session it keeps the
// session and this loader stands down until the next start of the game.
const wchar_t OLD_ASI[] = L"lucia_mandy.asi";
bool old_running() { return GetModuleHandleW(OLD_ASI) != nullptr; }

void retire_old()
{
    if (g_base == L"lucia_mandy")
        return;  // this is the old one under its old name
    std::error_code ec;
    const auto old = g_dir / OLD_ASI, off = g_dir / L"lucia_mandy.asi.off";
    const bool running = old_running();
    if (std::filesystem::exists(old, ec)) {
        std::filesystem::remove(off, ec);
        const bool ok = MoveFileExW(old.c_str(), off.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
        logf("an older version (lucia_mandy.asi) is installed too: %s", ok ? "switched off (renamed to lucia_mandy.asi.off)"
                                                                            : "could not be renamed - please delete it");
    }
    if (running) {
        g_stand_down = true;
        logf("the older version is already running in this session: this one waits. Start the game once more.");
        return;
    }
    std::filesystem::remove(off, ec);
    if (std::filesystem::exists(g_dir / (g_base + L".log"), ec))
        std::filesystem::remove(g_dir / L"lucia_mandy.log", ec);  // the old loader's last lines; the log went on under the new name
    if (std::filesystem::exists(g_dir / L"lucia_mandy_core", ec)) {
        std::filesystem::remove_all(g_dir / L"lucia_mandy_core", ec);
        logf("removed the older version's folder lucia_mandy_core");
    }
}

void VISE_CALL on_tick(void*, double dt)
{
    if (g_stand_down)
        return;
    // File stability and retry delays are wall time. Some hosts tick with
    // zero game delta. Keep the original delta for the core itself.
    const ULONGLONG now = GetTickCount64();
    if (now >= g_next_check) {
        g_next_check = now + 1000;
        if (g_base != L"lucia_mandy" && old_running()) {
            logf("the older version (lucia_mandy.asi) got loaded as well: this one stops for this session. Delete lucia_mandy.asi and start the game again.");
            unload_core();
            g_stand_down = true;
            return;
        }
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        const bool have = GetFileAttributesExW(g_core_src.c_str(), GetFileExInfoStandard, &fa) != 0;
        if (!have) {
            const DWORD error = GetLastError();
            g_observing = false;
            if (!g_missing) {
                logf("core file unavailable (error %lu) at %ls", error, g_core_src.c_str());
                vise::Host(g_api).log(VISE_LOG_WARN, "[modmee] cannot read the core. Check plugins/modmee_core/modmee_core.dll");
                g_missing = true;
            }
            if (g_core && (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)) {
                logf("core file removed - unloading");
                unload_core();
            }
        } else {
            g_missing = false;
            const CoreStamp current{fa.ftLastWriteTime, fa.nFileSizeHigh, fa.nFileSizeLow};
            if ((g_core && current == g_loaded) || (!current.high && !current.low) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                g_observing = false;
            } else if (!g_observing || g_candidate != current) {
                g_candidate = current;
                g_observing = true;
                g_stable_since = now;
                g_retry_after = 0;
                g_failures = 0;
            } else if (now - g_stable_since >= 1000 && now >= g_retry_after) {
                if (load_core(current)) {
                    g_observing = false;
                } else {
                    ++g_failures;
                    g_retry_after = now + (g_failures < 3 ? 2000 : 30000);
                    if (g_failures == 1)
                        vise::Host(g_api).log(VISE_LOG_WARN, "[modmee] core load failed, retrying. See plugins/modmee.log");
                }
            }
        }
    }
    if (g_core_tick)
        g_core_tick(dt);
}

}  // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    if(g_api)return VISE_ERR_ALREADY_REGISTERED;
    // #18 (12-11, "F5 does nothing", no modmee.log anywhere): the paths first, so a check that fails says which one in
    // modmee.log (before, the loader returned without a word and VISE's list simply had no Modmee)
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&on_tick), &self);
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(self, path, MAX_PATH);
    set_paths(std::filesystem::path(path));
    const vise::Host api(host);
    if (const auto st = modmee::compat::editor(host); st != VISE_OK) {
        logf("NOT STARTED: incompatible or incomplete VISE host (status %d) - %s.", int(st), vise_text(host).c_str());
        return st;
    }
    const bool tick = api.has_capability("script_tick"), natives = api.has_natives();
    if (!tick || !natives) {
        logf("NOT STARTED: this VISE has no %s%s%s - %s. Check VISE in game. The offline host lacks game natives.", tick ? "" : "script_tick",
             !tick && !natives ? " and no " : "", natives ? "" : "natives", vise_text(host).c_str());
        api.log(VISE_LOG_WARN, tick ? "[modmee] not started: VISE has no natives" : "[modmee] not started: VISE has no script_tick");
        return VISE_ERR_NOT_SUPPORTED;
    }
    if (const auto st = vise::fill_info(info, "Modmee Character Editor", "0.4.4", "Modmee (built on KLVS and Z-ROX research)"); st != VISE_OK) {
        logf("NOT STARTED: VISE refused the plugin's name (status %d) - %s", int(st), vise_text(host).c_str());
        return st;
    }
    std::error_code ec;
    info->abi_minor = modmee::compat::editor_minor;
    // the log of a version before 0.20.0 goes on under the new name
    if (g_base != L"lucia_mandy" && !std::filesystem::exists(g_dir / (g_base + L".log"), ec))
        std::filesystem::rename(g_dir / L"lucia_mandy.log", g_dir / (g_base + L".log"), ec);
    std::filesystem::create_directories(g_core_dir, ec);
    // copies left by an earlier session
    for (const auto& e : std::filesystem::directory_iterator(g_core_dir, ec))
        if (e.path().filename().wstring().rfind(L"live_", 0) == 0)
            std::filesystem::remove(e.path(), ec);
    g_api = host;
    logf("---- loader 0.4.4 started; core at %ls%s", g_core_src.c_str(), g_hot ? " (VISE runs this .asi from its plugins\\.vise-hot copy: the files stay here)" : "");
    if (!modmee::compat::models(host))
        logf("Editor available. Imported characters require a VISE host with ABI 1.6 and hooks.");
    logf("%s; this .asi: %ls", vise_text(host).c_str(), path);
    retire_old();
    if (const auto st = api.register_tick(on_tick, nullptr, &g_tick); st != VISE_OK) {
        logf("register_tick failed: %d", int(st));
        g_api=nullptr;
        return st;
    }
    api.log(VISE_LOG_INFO, "[modmee] loader started");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (!host || host != g_api)
        return;
    vise::Host(host).unregister_tick(g_tick);
    unload_core();
    g_api = nullptr;
}

// Use the same core, paths, update checks and shutdown as the VISE entry.
// The host owns the script thread. Never poll or call natives off that thread.
namespace modmee::scripts {
static vise_host_api_v1 bridge{};
static const Host* current=nullptr;
static HMODULE module=nullptr;
static std::chrono::steady_clock::time_point last{};
static void frame(void*){
    if(!current || current->blocked()) {last={};return;}
    auto now=std::chrono::steady_clock::now();
    double dt=last.time_since_epoch().count()?std::chrono::duration<double>(now-last).count():0.;
    last=now;
    on_tick(nullptr,dt>1.?0.:dt);
}
static void VISE_CALL report(void*,vise_log_level_t,vise_str_view_t s){
    if(current && current->log && s.data)current->log(std::string(s.data,s.len).c_str());
}
static vise_status_t VISE_CALL capability(void*,vise_str_view_t s,int32_t* v){
    if(!s.data || !v)return VISE_ERR_INVALID_ARG;
    std::string_view name(s.data,s.len);
    *v=name=="natives" || name=="script_tick";
    return VISE_OK;
}
static vise_status_t VISE_CALL subscribe(void*,vise_tick_fn fn,void* user,vise_handle_t* h){
    if(fn!=on_tick || user || !h || !current || current->tick(module,frame,nullptr)!=0)
        return VISE_ERR_UNAVAILABLE;
    *h={1,1};return VISE_OK;
}
static vise_status_t VISE_CALL unsubscribe(void*,vise_handle_t){
    if(current)current->remove(module);
    return VISE_OK;
}
}
extern "C" __declspec(dllexport) int shvi_plugin_load(const modmee::scripts::Host* api){
    using namespace modmee::scripts;
    if(g_api || current || !supported(api))return -5;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&shvi_plugin_load),&module)) return -6;
    bridge={};bridge.size=modmee::compat::editor_bytes;
    bridge.abi_major=1;bridge.abi_minor=1;bridge.ctx=const_cast<Host*>(api);
    bridge.log=report;bridge.query_capability=capability;
    bridge.register_tick=subscribe;bridge.unregister_tick=unsubscribe;bridge.invoke_native=invoke;
    current=api;last={};
    vise_plugin_info_v1 info{};
    if(vise_plugin_init(&bridge,&info)!=VISE_OK){current=nullptr;return -6;}
    logf("ScriptHook VI host ABI 1.%u, editor only",unsigned(api->minor));
    return 0;
}
extern "C" __declspec(dllexport) void shvi_plugin_unload(){
    using namespace modmee::scripts;
    if(current && g_api==&bridge)vise_plugin_shutdown(&bridge);
    current=nullptr;module=nullptr;
}

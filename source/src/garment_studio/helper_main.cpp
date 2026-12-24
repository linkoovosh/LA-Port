// SPDX-License-Identifier: GPL-3.0-or-later
// modmee_garment.exe - Modmee Garment Studio's hidden converter. F5 starts it without a window, in a job object that
// ends it with the game or on Cancel, and reads its lines:  PROGRESS <pct> <text> | OK <answer> | FAIL <reason>.
//   inspect   --job DIR                    job/source.txt (the picked file) -> job/inspect.txt
//   fit       --job DIR --plugins DIR      job/plan.txt -> job/fit.mgf, fit.txt, preview.png
//   finished  --job DIR --plugins DIR --sex 1|2 --kind top [--parts 0,2] [--colours 8] [--label TEXT] [--credit TEXT]
//                                          a garment already fitted to that body, in one call: job/source.txt ->
//                                          inspect.txt, plan.txt and the fit files, its shape kept as it is; then save
//   save      --job DIR --plugins DIR      the fit (and its kit when the game files are set up) -> a saved garment
//   build     --entry DIR --plugins DIR    a saved garment's kit, made again (after the game files were set up)
//   reference --plugins DIR (--from DIR | --vicerpf EXE --game DIR) [--job DIR]
//   remove    --plugins DIR --lead lucia|jason --id ID
//   restore   --plugins DIR --lead lucia|jason
// This program has no network code, no sign-in and no stored passwords: searching, signing in and downloading are
// modmee_online.exe (models/online_main.cpp). It reads only the picked file (and plainly named files beside it), the plugins
// folder's modmee_garments, and the reference sources it is pointed at. The avatar command creates a fresh numbered
// character slot and module.
#include "gs_pipeline.hpp"
#include "gs_furrvi.hpp"
#include "gs_export.hpp"
#include "gs_gamefiles.hpp"
#include "../models/service.hpp"
#include "../models/wire.hpp"
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <thread>
#ifndef _WIN32
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace mgs;

namespace {
FILE* g_log = nullptr;
void log_line(const std::string& s)
{
    if (!g_log)
        return;
    const auto t = std::time(nullptr);
    char b[32];
    std::strftime(b, sizeof b, "%H:%M:%S ", std::localtime(&t));
    fprintf(g_log, "%s%s\n", b, s.c_str());
    fflush(g_log);
}
void say(const std::string& kind, const std::string& text)
{
    std::string l = kind + " " + text;
    for (auto& c : l)
        if (c == '\r' || c == '\n')
            c = ' ';
    fputs((l + "\n").c_str(), stdout);
    fflush(stdout);
    log_line(l);
}
void open_log(const fs::path& dir)
{
#ifdef _WIN32
    g_log = _wfopen((dir / "conv.log").c_str(), L"ab");
#else
    g_log = fopen((dir / "conv.log").c_str(), "ab");
#endif
}

// ---------------------------------------------------------------- a hidden child process, its output captured
int run_capture(const fs::path& exe, const std::vector<std::string>& args, std::string& out, int timeout_s, const Job* avatar=nullptr)
{
    out.clear();
    int phase=0;
    auto readOutput=[&](const char* data,size_t n){
        auto prev=out.size();
        out.append(data,n);
        if(!avatar)return;
        auto has=[&](const char* s){return out.find(s,prev>32?prev-32:0)!=std::string::npos;};
        if(phase<1&&has("BROWSER_FIT")){phase=1;avatar->step(35,"Mapping bones and baking materials");}
        if(phase<2&&has("BROWSER_READY")){phase=2;avatar->step(90,"Verifying meshes and saving a new slot");}
    };
#ifdef _WIN32
    auto quote = [](const std::wstring& a) {
        if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos)
            return a;
        std::wstring q = L"\"";
        size_t slashes = 0;
        for (wchar_t c : a) {
            if (c == L'\\') {
                ++slashes;
                continue;
            }
            if (c == L'"')
                q.append(slashes * 2 + 1, L'\\');
            else
                q.append(slashes, L'\\');
            slashes = 0;
            q += c;
        }
        q.append(slashes * 2, L'\\');
        return q + L"\"";
    };
    std::wstring cmd = quote(exe.wstring());
    for (const auto& a : args)
        cmd += L" " + quote(from_u8(a).wstring());
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0))
        return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = nul != INVALID_HANDLE_VALUE ? nul : nullptr;
    si.hStdOutput = si.hStdError = wr;
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE)
        CloseHandle(nul);
    if (!ok) {
        CloseHandle(rd);
        return -1;
    }
    // this converter is in F5's job object: a child started here is too, and ends with it
    std::thread reader([&] {
        char b[4096];
        DWORD n = 0;
        while (ReadFile(rd, b, sizeof b, &n, nullptr) && n)
            if (out.size() < (32u << 20))
                readOutput(b,n);
    });
    const DWORD wait = WaitForSingleObject(pi.hProcess, DWORD(timeout_s) * 1000);
    if (wait != WAIT_OBJECT_0)
        TerminateProcess(pi.hProcess, 3);
    WaitForSingleObject(pi.hProcess, 5000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    reader.join();
    CloseHandle(rd);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return wait == WAIT_OBJECT_0 ? int(code) : -2;
#else
    int fd[2];
    if (::pipe(fd))
        return -1;
    const pid_t pid = fork();
    if (pid < 0)
        return -1;
    if (!pid) {
        dup2(fd[1], 1);
        dup2(fd[1], 2);
        close(fd[0]);
        close(fd[1]);
        const int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0)
            dup2(devnull, 0);
        std::vector<std::string> all{exe.string()};
        all.insert(all.end(), args.begin(), args.end());
        std::vector<char*> argv;
        for (auto& a : all)
            argv.push_back(a.data());
        argv.push_back(nullptr);
        execv(exe.c_str(), argv.data());
        _exit(127);
    }
    close(fd[1]);
    std::thread reader([&] {
        char b[4096];
        ssize_t n;
        while ((n = read(fd[0], b, sizeof b)) > 0)
            if (out.size() < (32u << 20))
                readOutput(b,size_t(n));
    });
    int status = 0;
    bool timed_out = false;
    const auto t0 = std::chrono::steady_clock::now();
    for (;;) {
        const pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid)
            break;
        if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(timeout_s)) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            timed_out = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    reader.join();
    close(fd[0]);
    if (timed_out)
        return -2;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

// ---------------------------------------------------------------- an .fbx through the player's Blender (optional)
fs::path find_blender()
{
#ifdef _WIN32
    for (const wchar_t* var : {L"ProgramFiles", L"ProgramW6432"}) {
        wchar_t b[MAX_PATH]{};
        if (!GetEnvironmentVariableW(var, b, MAX_PATH))
            continue;
        const fs::path d = fs::path(b) / L"Blender Foundation";
        std::error_code ec;
        std::vector<fs::path> found;
        for (auto it = fs::directory_iterator(d, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            if (fs::is_regular_file(it->path() / L"blender.exe", ec))
                found.push_back(it->path() / L"blender.exe");
        std::sort(found.begin(), found.end());
        if (!found.empty())
            return found.back();
    }
#endif
    return {};
}
fs::path fbx_to_glb(const fs::path& fbx, const fs::path& job_dir, const Job& job)
{
    const fs::path exe = find_blender();
    if (exe.empty())
        fail("an .fbx needs Blender to read it and Blender is not installed: export the model as .glb");
    job.step(3, "reading the .fbx with Blender (hidden)");
    const fs::path script = job_dir / "fbx2glb.py", out = job_dir / "model.glb";
    write_text_atomic(script,
                      "import sys\nimport bpy\nargs = sys.argv[sys.argv.index('--') + 1:]\n"
                      "bpy.ops.wm.read_factory_settings(use_empty=True)\n"
                      "bpy.ops.import_scene.fbx(filepath=args[0], use_custom_props=False, use_image_search=False)\n"
                      "bpy.ops.export_scene.gltf(filepath=args[1], export_format='GLB', export_yup=True, export_apply=True,\n"
                      "                          export_animations=False, export_skins=True, export_morph=False)\n");
    std::string o;
    const int rc = run_capture(exe, {"-b", "--factory-startup", "--disable-autoexec", "-noaudio", "--python-exit-code", "1", "-P", u8(script), "--", u8(fbx), u8(out)}, o, 600);
    log_line("blender: exit " + std::to_string(rc) + "\n" + o.substr(o.size() > 4000 ? o.size() - 4000 : 0));
    std::error_code ec;
    if (rc != 0 || !fs::is_regular_file(out, ec))
        fail("Blender could not read the .fbx: export the model as .glb");
    return out;
}

// ---------------------------------------------------------------- the game files through the player's vicerpf
// The player's home folder, for messages (gamefiles::mask_home).
std::string home_text()
{
#ifdef _WIN32
    wchar_t b[1024];
    const DWORD n = GetEnvironmentVariableW(L"USERPROFILE", b, 1024);
    return n > 0 && n < 1024 ? u8(fs::path(std::wstring(b, n))) : std::string();
#else
    const char* h = getenv("HOME");
    return h ? std::string(h) : std::string();
#endif
}
// A file the running game keeps open without sharing it cannot be read by another program (Windows only).
bool locked_by_game(const fs::path& f)
{
#ifdef _WIN32
    HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        CloseHandle(h);
        return false;
    }
    const DWORD e = GetLastError();
    return e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION;
#else
    (void)f;
    return getenv("MGS_TEST_LOCKED") != nullptr;
#endif
}
// The same setup from outside the game: a .cmd beside the reference cache that the player double-clicks with the game
// closed (this converter, the same vicerpf and game folder).
std::string outside_cmd(const fs::path& plugins, const fs::path& vicerpf, const fs::path& game)
{
    const fs::path root = plugins / "modmee_garments";
    std::error_code ec;
    fs::create_directories(root, ec);
    if (is_link(root))
        return {};
    std::string self;
#ifdef _WIN32
    wchar_t b[MAX_PATH * 4]{};
    if (const DWORD n = GetModuleFileNameW(nullptr, b, MAX_PATH * 4); n > 0 && n < MAX_PATH * 4)
        self = u8(fs::path(std::wstring(b, n)));
#else
    self = "modmee_garment";
#endif
    if (self.empty())
        return {};
    const fs::path cmd = root / "set-up-game-files.cmd";
    write_text_atomic(cmd, "@echo off\r\nrem Modmee: reads the garment carrier files with your vicerpf while the game is closed.\r\n"
                           "chcp 65001 >nul\r\n\"" + self + "\" reference --plugins \"" + u8(plugins) + "\" --vicerpf \"" + u8(vicerpf) +
                           "\" --game \"" + u8(game) + "\"\r\necho.\r\npause\r\n");
    return u8(cmd);
}
std::vector<std::string> reference_by_vicerpf(const fs::path& plugins, const fs::path& exe, const fs::path& game, const fs::path& job_dir, const Job& job)
{
    namespace gf = gamefiles;
    std::error_code ec;
    if (exe.empty() || !fs::is_regular_file(exe, ec) || is_link(exe))
        fail("choose your vicerpf.exe");
    if (game.empty() || !fs::is_regular_file(game / "packs.rpf", ec))
        fail(std::string("the game folder with packs.rpf was not found. ") + gf::NOT_FOUND);
    const std::string home = home_text();
    {  // its version: old ones lack what this needs
        std::string v;
        const int rc = run_capture(exe, {"--version"}, v, 60);
        log_line("vicerpf --version: exit " + std::to_string(rc) + ": " + gf::mask_home(gf::said(v), home));
        int ver[3];
        if (gf::parse_version(v, ver) && !gf::version_ok(ver))
            fail("your vicerpf is " + gf::version_text(ver) + ": Modmee needs vicerpf " + gf::version_text(gf::VICERPF_MIN) + " or newer (" + gf::VICERPF_URL + ")");
    }
    if (locked_by_game(game / "packs.rpf")) {
        const std::string cmd = outside_cmd(plugins, exe, game);
        log_line("vicerpf: packs.rpf is locked by the running game; outside-the-game file: " + gf::mask_home(cmd, home));
        fail("the running game keeps packs.rpf locked, so vicerpf cannot read it now. Close the game and double-click "
             "set-up-game-files.cmd in plugins\\modmee_garments once; F5 then finds the files");
    }
    const fs::path keys = fs::is_regular_file(game / gf::GAME_EXE, ec) ? game / gf::GAME_EXE : fs::path();
    const fs::path tmp = job_dir / "extract";
    fs::create_directories(tmp, ec);
    std::map<std::string, std::vector<std::string>> by_archive;
    for (const auto& k : ref::known())
        by_archive[k.archive].push_back(k.name);
    std::string toc, first_error;
    int done = 0;
    const int total = int(ref::known().size());
    for (const auto& [archive, names] : by_archive) {
        job.check();
        std::string out;
        const std::string arch = gf::archive_arg(game, archive);
        const int rc = run_capture(exe, gf::ls_args(keys, arch), out, 300);
        std::map<std::string, gf::Row> rows;
        if (rc != 0) {
            // listed or not, each file is tried by its own path below (vicerpf finds it by its hash)
            const std::string why = gf::mask_home(gf::said(out), home);
            log_line("vicerpf: ls " + archive + " exit " + std::to_string(rc) + ": " + gf::mask_home(out.substr(out.size() > 4000 ? out.size() - 4000 : 0), home));
            if (first_error.empty())
                first_error = "vicerpf could not list " + archive + " (exit " + std::to_string(rc) + ")" + (why.empty() ? "" : ": " + why);
            if (gf::locked(why)) {
                const std::string cmd = outside_cmd(plugins, exe, game);
                log_line("vicerpf: outside-the-game file: " + gf::mask_home(cmd, home));
                fail(first_error + ". Close the game and double-click set-up-game-files.cmd in plugins\\modmee_garments once; F5 then finds the files");
            }
        } else
            rows = gf::match_rows(out, names);
        for (const auto& n : names) {
            job.step(5 + 80 * done / total, "reading " + n + " from the game");
            ++done;
            const auto it = rows.find(n);
            if (rc == 0 && it == rows.end()) {
                log_line("vicerpf: " + n + ".zdd not listed in " + archive);
                continue;
            }
            const fs::path x = tmp / ("x" + std::to_string(done));
            fs::remove_all(x, ec);
            std::string o;
            const int rc2 = run_capture(exe, gf::extract_args(keys, arch, n + ".zdd", x), o, 300);
            const fs::path got = rc2 == 0 ? gf::extracted(x, n) : fs::path();
            if (got.empty()) {
                const std::string why = gf::mask_home(gf::said(o), home);
                log_line("vicerpf: extract " + n + ".zdd exit " + std::to_string(rc2) + ": " + why);
                if (first_error.empty())
                    first_error = "vicerpf could not extract " + n + ".zdd (exit " + std::to_string(rc2) + ")" + (why.empty() ? "" : ": " + why);
                continue;
            }
            fs::rename(got, tmp / (n + ".zdd"), ec);
            if (ec) {
                fs::copy_file(got, tmp / (n + ".zdd"), fs::copy_options::overwrite_existing, ec);
                if (ec)
                    continue;
            }
            if (it != rows.end() && it->second.virt > 0)
                toc += "{\"name\":\"" + n + "\",\"type\":\"zdd\",\"virtual\":" + std::to_string(it->second.virt) + "}\n";
        }
    }
    write_text_atomic(tmp / "toc.jsonl", toc);
    std::vector<std::string> notes;
    try {
        notes = ref::copy_to_cache(plugins, {tmp}, job);
    } catch (const Error&) {
        fs::remove_all(tmp, ec);
        if (!first_error.empty())
            fail(first_error);  // vicerpf's own words: the reason the files are missing
        throw;
    }
    fs::remove_all(tmp, ec);
    if (!first_error.empty())
        notes.push_back(first_error);
    return notes;
}

struct Args {
    std::string cmd;
    std::map<std::string, std::string> opt;
    fs::path path(const std::string& k) const
    {
        auto it = opt.find(k);
        return it == opt.end() ? fs::path() : from_u8(it->second);
    }
    std::string get(const std::string& k) const
    {
        auto it = opt.find(k);
        return it == opt.end() ? std::string() : it->second;
    }
};

#include "helper_furrvi.inc"  // characters already on the game's skeleton (FurrVI Studio, VicePeds)

// modmee.ini as it stands ("" without one)
std::string mod_ini(const fs::path& plugins)
{
    std::error_code ec;
    try {
        if (fs::is_regular_file(plugins / "modmee.ini", ec))
            return read_text(plugins / "modmee.ini", 1 << 20);
    } catch (const Error&) {
        log_line("modmee.ini not read");
    }
    return {};
}
// a switch of modmee.ini, read as Modmee itself reads it (plugin.cpp load_cfg); not in the file: `otherwise`
bool ini_on(const fs::path& plugins, const char* key, bool otherwise)
{
    const std::string v = ref::ini_value(mod_ini(plugins), key);
    return v.empty() ? otherwise : v == "1" || v == "true" || v == "on" || v == "yes";
}
// Fit a garment. modmee.ini garment_fit=0 places it the way 0.42.0 did; so does a fit that fails the new way, with a note.
// garment_muscles=0 binds it as 0.42.1 did: to the four strongest joints of the skin, 72 a garment.
pipe::FitOut fit_it(const Plan& plan, const fs::path& plugins, const Job& job)
{
    if (!ini_on(plugins, "garment_fit", true))
        return pipe::fit(plan, plugins, job, true);
    std::string why;
    try {
        return pipe::fit(plan, plugins, job, false, ini_on(plugins, "garment_muscles", true));
    } catch (const Cancelled&) {
        throw;
    } catch (const std::exception& e) {  // (whatever it was: the old way is still there)
        why = reason(e);
    }
    if (plan.finished)
        fail(why);  // (kept as it is: nothing was placed)
    log_line("the fit failed (" + why + "): trying the way of 0.42.0");
    try {
        auto r = pipe::fit(plan, plugins, job, true);
        r.summary += "note fitted the way 0.42.0 did, because this failed: " + label_text(why, 120) + "\n";
        return r;
    } catch (const Error&) {
        fail(why);
    }
}

int run(const Args& a)
{
    Job job;
    job.progress = [](int pct, const std::string& t) { say("PROGRESS", std::to_string(pct) + " " + t); };
    const fs::path plugins = a.path("--plugins"), jobdir = a.path("--job");
    if (!jobdir.empty())
        open_log(jobdir);
    log_line("modmee_garment " + a.cmd);
    try {
        if (const int rc = furrvi_first(a, plugins, jobdir, job); rc >= 0) return rc;
        if (a.cmd=="avatar") {
            // Only the explicit character confirmation can submit this job. Hub previews never have a file.
            auto option=[](const char* key) {
#ifdef _WIN32
                wchar_t path[2048]{};
                auto n=GetEnvironmentVariableW(from_u8(key).c_str(),path,2048);
                return n&&n<2048?fs::path(path):fs::path{};
#else
                const char* p=std::getenv(key);
                return p?fs::path(p):fs::path{};
#endif
            };
            auto python=option("MODMEE_MODEL_PYTHON"),pack=option("MODMEE_CHARACTER_PACK"),rig=option("MODMEE_FR1_RIG");
            if(!python.is_absolute()||!pack.is_absolute()||!rig.is_absolute()||pack.filename()!="pack.py"||
               !fs::is_regular_file(python)||!fs::is_regular_file(pack)||!fs::is_directory(rig)||is_link(pack)||is_link(rig)) {
                log_line("avatar: the character tools are not set up (GARMENT-STUDIO.md, Character import)");
                fail("Character import needs its optional setup (Python with the character tools and six decoded rig files): see Playable characters in GARMENT-STUDIO.md. Garments work without it.");
            }
            const auto src=from_u8(trim(read_text(jobdir/"source.txt",4096)));
            auto info=pipe::parse_inspect(read_text(jobdir/"inspect.txt",1<<20));
            uint64_t n=0;
            auto ext=lower(u8(src.extension()));
            if((ext!=".glb"&&ext!=".gltf"&&ext!=".vrm")||!src.is_absolute()||!jobdir.is_absolute()||info.sha256!=a.get("--sha")||
               pipe::file_sha256(src,n)!=info.sha256||is_link(plugins)||!plugins.is_absolute())
                fail("Reopen the original local avatar first.");
            job.step(15,"Checking the full avatar, rig and free slots");
            std::string output;
            std::vector<std::string> args{"-IB",u8(pack),u8(src),"--rig",u8(rig),"--plugins",u8(plugins),
                "--browser-sha",info.sha256,"--browser-job",u8(jobdir)};
            if(a.get("--rig-mode")=="static")args.push_back("--static");
            // Already on the game's skeleton with its bone names: no bone matching and no second fit.
            if(a.get("--rig-mode")=="finished")args.push_back("--finished");
            // modmee.ini character_limbs=1 (GUESS, off): arms and legs on the game's own joints. Otherwise, and with the
            // pack.py of an earlier release, they go where 0.41.2 placed them.
            if(ref::ini_value(mod_ini(plugins),"character_limbs")=="1"&&pack_takes(pack,"--limbs-on-joints"))args.push_back("--limbs-on-joints");
            int rc=run_capture(python,args,output,600,&job);
            if(rc!=0){
                if(rc==-2)fail("Conversion timed out. Check Imported characters first, then try a simpler mesh.");
                if(output.find("ModuleNotFoundError")!=std::string::npos)
                    fail("Check the tools folder and install NumPy, SciPy and Pillow in the configured Python environment. User-site packages are disabled.");
                auto pos=output.rfind("Import failed - ");
                if(pos!=std::string::npos){
                    auto msg=output.substr(pos+16,220);
                    msg.resize(msg.find_first_of("\n\r")<msg.size()?msg.find_first_of("\n\r"):msg.size());
                    // A reason without readable text (#95: "Import failed - " alone) showed as "Garment".
                    bool readable=false;
                    for(unsigned char c:msg)readable|=(c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z');
                    if(readable&&msg.find_first_of("/\\")==std::string::npos)fail(label_text(msg,180));
                }
                fail("Character import stopped. Check Imported characters and run pack.py --check for details.");
            }
            job.step(100,"Character slot ready");
            say("OK","avatar");
            return 0;
        }
        if (a.cmd == "inspect") {
            fs::path src = from_u8(trim(read_text(jobdir / "source.txt", 4096)));
            fs::path readable = src;
            if (lower(u8(src.extension())) == ".fbx")
                readable = fbx_to_glb(src, jobdir, job);
            src::Source preview;
            const bool review=a.get("--avatar-preview")=="yes";
            std::string text = pipe::inspect(readable, job,review?&preview:nullptr);
            if (readable != src) {
                // the sha256 line stays the .fbx's own (the file the player picked)
                uint64_t size = 0;
                const std::string sha = pipe::file_sha256(src, size);
                const auto at = text.find("source_sha256 ");
                const auto at2 = text.find("source_size ");
                if (at != std::string::npos && at2 != std::string::npos) {
                    text.replace(at + 14, 64, sha);
                    const auto e2 = text.find('\n', at2);
                    text.replace(at2 + 12, e2 - at2 - 12, std::to_string(size));
                }
                text.insert(text.rfind("end\n"), "note read through Blender (its skin and texture may be simplified)\nconverted " + u8(readable) + "\n");
            }
            if(review){
                // Snapshot only. The converter checks and reserves its slot again before writing.
                if(plugins.is_absolute()){
                    int used=models::occupiedSlots(plugins);
                    const std::string status=used<0?"Character slots unavailable. Check the plugin directory.":
                        "Character slots "+std::to_string(used)+"/8 in use or reserved.";
                    text.insert(text.rfind("end\n"),"note "+status+"\n");
                }
                std::string resources;
                for(const auto& [key,value]:preview.resources)resources+=key+" "+value+"\n";
                write_text_atomic(jobdir/"resources.txt",resources);
                try {
                    models::Card card;
                    card.photo=models::renderSource(preview);
                    models::Page page;
                    page.cards.push_back(std::move(card));
                    models::sendPage(page,[](const std::string& line){puts(line.c_str());});
                } catch(const Error&) {
                    text.insert(text.rfind("end\n"),"note Static preview unavailable for this file.\n");
                }
            }
            write_text_atomic(jobdir / "inspect.txt", text);
            job.step(100, "done");
            say("OK", "inspect");
            return 0;
        }
        if (a.cmd == "finished") {
            const fs::path src = from_u8(trim(read_text(jobdir / "source.txt", 4096)));
            if (lower(u8(src.extension())) == ".fbx")
                fail("a finished garment must be a .glb, .gltf, .vrm or .obj file");
            const std::string text = pipe::inspect(src, job);
            write_text_atomic(jobdir / "inspect.txt", text);
            const auto seen = pipe::parse_inspect(text);
            Plan plan;
            plan.source = src, plan.source_sha256 = seen.sha256, plan.source_size = seen.size;
            plan.kind = seen.kind, plan.finished = true;
            if (a.get("--credit").empty())
                plan.credit = seen.credit;
            for (const auto& p : seen.parts)
                if (!p.mannequin)
                    plan.parts.push_back(p.index);
            // the caller's choices pass the plan reader's own checks (the last line of a kind counts)
            std::string lines = plan.text();
            lines.resize(lines.size() - 4);  // without its "end"
            for (const char* key : {"sex", "kind", "parts", "colours", "label", "credit"})
                if (const std::string v = a.get(std::string("--") + key); !v.empty()) {
                    if (v.find_first_of("\r\n") != std::string::npos)
                        fail(std::string("bad value: ") + key);
                    lines += std::string(key) + " " + v + "\n";
                }
            plan = parse_plan(lines + "end\n");
            write_text_atomic(jobdir / "plan.txt", plan.text());
            const std::string sha = pipe::write_fit(fit_it(plan, plugins, job), jobdir);
            job.step(100, "done");
            say("OK", "fit " + sha);
            return 0;
        }
        if (a.cmd == "fit" || a.cmd == "save") {
            Plan plan = parse_plan(read_text(jobdir / "plan.txt", 1 << 16));
            if (lower(u8(plan.source.extension())) == ".fbx") {
                // fit the Blender copy; the picked file's hash was checked when it was converted (inspect)
                const fs::path glb = jobdir / "model.glb";
                std::error_code ec;
                if (!fs::is_regular_file(glb, ec))
                    fail("choose the .fbx again");
                uint64_t size = 0;
                if (pipe::file_sha256(plan.source, size) != plan.source_sha256)
                    fail("the garment file changed since it was chosen: choose it again");
                plan.source = glb;
                plan.source_sha256 = pipe::file_sha256(glb, plan.source_size);
            }
            if (a.cmd == "fit") {
                const auto r = fit_it(plan, plugins, job);
                const std::string sha = pipe::write_fit(r, jobdir);
                job.step(100, "done");
                say("OK", "fit " + sha);
                return 0;
            }
            // save: the existing fit (made from this very plan) and, with the game files set up, its kit
            const std::string fit_txt = read_text(jobdir / "fit.txt", 1 << 20);
            const auto fit_bytes = read_file(jobdir / "fit.mgf", 64 << 20, "fitted garment");
            if (fit_txt.find("shape_key " + plan.shape_key() + "\n") == std::string::npos)
                fail("the fit does not belong to this plan: fit it again");
            Fitted f = mgf_read(fit_bytes);
            // colours chosen after the fit: they do not change the shape
            for (size_t r = 0; r < f.colours.size(); ++r)
                f.colours[r] = plan.region_rgb[r] >= 0 ? std::array<uint8_t, 3>{uint8_t(plan.region_rgb[r] >> 16), uint8_t(plan.region_rgb[r] >> 8), uint8_t(plan.region_rgb[r])}
                                                     : f.auto_colours[r];
            const auto mgf = mgf_write(f);
            write_file_atomic(jobdir / "fit.mgf", mgf);
            const std::string sha = sha256_hex(mgf);
            job.step(10, "building the kit");
            std::string why, plain;
            std::optional<pipe::Kits> kit;
            const fs::path kits = jobdir / "kit";
            std::error_code ec;
            fs::remove_all(kits, ec);
            fs::create_directories(kits, ec);
            kit = pipe::build_kits(f, sha, plan, plugins, jobdir, kits, job, why, plain);
            if (!kit)
                log_line("no kit: " + why);
            else if (!kit->picture)
                log_line("the garment goes on in one plain colour: " + plain);
            job.step(96, "saving");
            const auto e = kit ? lib::save(plugins, plan, jobdir, kit->plain, a.get("--replace"), kit->picture)
                               : lib::save(plugins, plan, jobdir, std::nullopt, a.get("--replace"));
            job.step(100, "done");
            say("OK", "save " + e.id + " " + (kit ? "kit" : "nokit") + (kit ? std::string() : " " + why));
            return 0;
        }
        if (a.cmd == "build") {
            const fs::path entry = a.path("--entry");
            if (!inside(lib::root(plugins), entry))
                fail("not a saved garment");
            lib::Entry e = lib::check(entry);
            if (!e.ok)
                fail("the saved garment is damaged: " + e.problem);
            Plan plan = parse_plan(read_text(entry / "plan.txt", 1 << 16));
            const auto fit_bytes = read_file(entry / "fit.mgf", 64 << 20, "fitted garment");
            const Fitted f = mgf_read(fit_bytes);
            // (a scratch folder among the jobs, never in the library itself; the same volume, so the kit moves by rename)
            const fs::path work = lib::jobs_dir(plugins) / ("build-" + lib::stamp());
            std::error_code ec;
            fs::create_directories(work, ec);
            std::string why, plain;
            std::optional<pipe::Kits> kit;
            try {
                kit = pipe::build_kits(f, sha256_hex(fit_bytes), plan, plugins, entry, work, job, why, plain);
            } catch (...) {
                fs::remove_all(work, ec);
                throw;
            }
            if (!kit) {
                fs::remove_all(work, ec);
                fail(why);
            }
            if (!kit->picture)
                log_line("the garment goes on in one plain colour: " + plain);
            // the old kits (if any) go aside, the new ones in, then the entry line
            std::vector<std::pair<fs::path, fs::path>> moved;
            auto move = [&](const fs::path& from, const fs::path& to) {
                fs::rename(from, to, ec);
                if (!ec)
                    moved.push_back({from, to});
                return !ec;
            };
            for (const std::string& name : {e.kit_name, e.picture_kit})
                if (const fs::path was = entry / ("additem-" + name); !name.empty() && fs::exists(was, ec))
                    move(was, work / ("old-" + name));
            if (!move(kit->plain.dir, entry / kit->plain.dir.filename()) || (kit->picture && !move(kit->picture->dir, entry / kit->picture->dir.filename()))) {
                for (auto m = moved.rbegin(); m != moved.rend(); ++m)
                    fs::rename(m->second, m->first, ec);
                fs::remove_all(work, ec);
                fail("the kit could not be put in place");
            }
            e.kit_name = kit->plain.name, e.kit_manifest_sha256 = kit->plain.manifest_sha256;
            e.picture_kit = kit->picture ? kit->picture->name : "", e.picture_manifest_sha256 = kit->picture ? kit->picture->manifest_sha256 : "";
            write_text_atomic(entry / "entry.txt", lib::entry_text(e));
            fs::remove_all(work, ec);
            say("OK", "build " + e.id);
            return 0;
        }
        if (a.cmd == "reference") {
            std::vector<std::string> notes;
            if (!a.get("--vicerpf").empty())
                notes = reference_by_vicerpf(plugins, a.path("--vicerpf"), a.path("--game"), jobdir.empty() ? lib::jobs_dir(plugins) : jobdir, job);
            else {
                std::vector<fs::path> from = ref::folders(plugins, a.path("--from"));
                notes = ref::copy_to_cache(plugins, from, job);
            }
            for (const auto& n : notes)
                log_line(n);
            say("OK", "reference " + (notes.empty() ? std::string() : notes.front()));
            return 0;
        }
        if (a.cmd == "remove" || a.cmd == "restore") {
            const std::string lead = a.get("--lead");
            if (lead != "lucia" && lead != "jason")
                fail("say which lead");
            const int sex = lead == "lucia" ? 2 : 1;
            if (a.cmd == "remove") {
                lib::remove(plugins, sex, a.get("--id"));
                say("OK", "remove " + a.get("--id"));
            } else
                say("OK", "restore " + lib::restore_last(plugins, sex));
            return 0;
        }
        say("FAIL", "unknown command: the Modmee files are from different versions, install the complete package");
        return 2;
    } catch (const Cancelled&) {
        say("FAIL", "cancelled");
        return 3;
    } catch (const Error& e) {
        say("FAIL", e.what());
        return 1;
    } catch (const std::bad_alloc&) {
        say("FAIL", "the garment needs more memory than allowed: choose fewer meshes or a smaller file");
        return 1;
    } catch (const std::exception& e) {
        say("FAIL", std::string("internal error: ") + e.what());
        return 1;
    }
}
}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    std::vector<std::string> v;
    for (int i = 1; i < argc; ++i)
        v.push_back(u8(fs::path(argv[i])));
#else
int main(int argc, char** argv)
{
    std::vector<std::string> v(argv + 1, argv + argc);
#endif
    if (v.size() == 1 && v[0] == "--version") {
        puts("Modmee Garment Studio 1 (0.42.4)");
        return 0;
    }
#ifdef MGS_TEST_PINS
    // offline tests only: synthetic stand-ins of the game files, pinned by the test's own values
    ref::load_test_pins();
#endif
    Args a;
    if (v.empty()) {
        puts("FAIL usage: modmee_garment <command> [--job DIR] [--plugins DIR] ...");
        return 2;
    }
    a.cmd = v[0];
    for (size_t i = 1; i + 1 < v.size(); i += 2) {
        if (v[i].rfind("--", 0) != 0) {
            puts("FAIL bad arguments");
            return 2;
        }
        a.opt[v[i]] = v[i + 1];
    }
    const int rc = run(a);
    if (g_log)
        fclose(g_log);
    return rc;
}

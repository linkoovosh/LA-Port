// ------------------------------------------------------------------------------------------------
// Optional local garment converter. The setup tool installs an isolated Python environment.
// F5 -> Clothes -> "Import a file..." lists the model files (.glb .gltf .fbx .obj .vrm) of Documents\Modmee\Import,
// a pick -> Jason / Lucia / both -> the converter (conv.exe, a hidden process: CREATE_NO_WINDOW, in a job that dies
// with the game) writes an additem kit -> additem.inc's own add puts it in as a NEW piece -> its card is chosen.
// The game thread never waits: a reader thread takes the converter's lines (PROGRESS <pct> <text> | OK <kit>|<label>|
// <name>|<sex> | FAIL <reason>), the tick reads what it left.
// BUILT, NOT RUN (12-11): GUESS parts are marked. Rows: import_ui_rows.h (tools/uitest draws the same rows).
// ------------------------------------------------------------------------------------------------
namespace iu {

struct Job {  // one converter run (one body); the reader thread writes, the tick reads - under mu
    HANDLE proc = nullptr, job = nullptr, rd = nullptr;
    std::thread th;
    std::mutex mu;
    int pct = 0;
    std::string step, ok, fail, tail;  // tail: the last lines (a reason when there is no FAIL line)
    bool eof = false, cancelled = false;
    double t0 = 0, eof_at = 0;
    std::string sex;  // mr1 / fr1
};
std::unique_ptr<Job> g_job;
IuView g_v;                                 // what the rows show
std::vector<std::filesystem::path> g_files;  // the folder's model files (as listed)
std::filesystem::path g_file;               // the picked one
std::vector<std::string> g_queue;           // bodies still to convert (mr1 / fr1)
int g_n = 0;                                // bodies of this import
struct Ready {
    std::string kit, label, name, sex;  // the converter's OK line
};
std::vector<Ready> g_ready;  // kits waiting for their add (F5 closed, nothing else busy)
double g_scan_at = -100;
struct Sel {
    uint32_t kit = 0;
    int kind = -1;
    double until = 0;
    int tries = 0;  // kind switches tried (at most 3: a kind the page does not keep is not forced again)
} g_sel;           // the card chosen once F5 shows the Clothes page (after an add)
bool g_focus = false;  // the next build chooses the first row of the import (a step just changed)

std::filesystem::path drop_dir()
{
    static std::filesystem::path d;
    if (d.empty()) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &p)) && p && *p)
            d = std::filesystem::path(p) / L"Modmee" / L"Import";
        if (p)
            CoTaskMemFree(p);
        if (d.empty())
            d = g_dir / L"modmee_import";
        std::error_code ec;
        std::filesystem::create_directories(d, ec);
        logf("import-ui: model files are read from %ls%s", d.c_str(), ec ? " (could not be made)" : "");
        g_v.folder = ix_u8(d.wstring());
    }
    return d;
}
// Only use the adjacent converter installed with tools/clothing/setup.py.
std::filesystem::path driver_path()
{
    return g_dir / L"modmee_conv" / L"app" / L"conv.py";
}
std::filesystem::path conv_path()
{
    return g_dir / L"modmee_conv" / L".venv" / L"Scripts" / L"python.exe";
}
bool installed()
{
    std::error_code ec;
    return std::filesystem::is_regular_file(conv_path(), ec) &&
           std::filesystem::is_regular_file(driver_path(), ec) &&
           std::filesystem::is_regular_file(imp::kit_dir() / L"additem-hosts.txt", ec) &&
           std::filesystem::is_regular_file(g_dir / L"modmee_conv" / L"ready.txt", ec);
}
// GUESS (12-11): a core change is on its way - the loader (loader.cpp) copies <base>_core.dll to live_<tick>.dll with
// its write time and loads a new copy once the build's time differs. Newest *_core.dll beside our copy != our copy's time:
// a swap comes (an add now would be undone by the remove-before-a-core-change rule). Not a live_*.dll: no guard.
bool core_swap_pending_now();
bool core_swap_pending()  // (once a second at most: a folder read)
{
    static double at = -100;
    static bool was = false;
    if (g_now - at >= 1.0 || g_now < at)
        at = g_now, was = core_swap_pending_now();
    return was;
}
bool core_swap_pending_now()
{
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&core_swap_pending_now), &m) || !m)
        return false;
    wchar_t b[MAX_PATH * 2]{};
    if (!GetModuleFileNameW(m, b, MAX_PATH * 2))
        return false;
    const std::filesystem::path me(b);
    if (me.filename().wstring().rfind(L"live_", 0) != 0)
        return false;
    WIN32_FILE_ATTRIBUTE_DATA mine{};
    if (!GetFileAttributesExW(me.c_str(), GetFileExInfoStandard, &mine))
        return false;
    std::error_code ec;
    FILETIME newest{};
    bool any = false;
    for (auto it = std::filesystem::directory_iterator(me.parent_path(), ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
        const std::wstring n = it->path().filename().wstring();
        if (n.size() < 10 || _wcsicmp(n.c_str() + n.size() - 9, L"_core.dll") != 0)
            continue;
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        if (GetFileAttributesExW(it->path().c_str(), GetFileExInfoStandard, &fa) && (!any || CompareFileTime(&fa.ftLastWriteTime, &newest) > 0))
            newest = fa.ftLastWriteTime, any = true;
    }
    return any && CompareFileTime(&newest, &mine.ftLastWriteTime) != 0;
}
// a start or an add waits while: a core change comes, additem's remove waits, another import runs
bool busy(std::string& why)
{
    if (in_load() || g_bs_sv || g_bs_sq || g_game_cut || g_bs_on || g_pe.on || g_wear_cross ||
        importSwitch.busy() || imported::visual::live() || !g_stack_clothes ||
        (!g_cc.open && (g_subj.on || wd_copy_asking() || g_wd_keep.st || g_wd_exact.verify_at))) {
        why="Wait for free roam with Layered fit enabled.";
        return true;
    }
    if (ai::g_rm.st) {
        why = "a remove of imported pieces is still waiting (a few seconds).";
        return true;
    }
    if (core_swap_pending()) {
        why = "a new Modmee build is about to load. Try again once it is in.";
        return true;
    }
    return false;
}

void scan()
{
    g_scan_at = g_now;
    const auto dir = drop_dir();
    g_files.clear(), g_v.files.clear(), g_v.folder_bad.clear();
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec))
        std::filesystem::create_directories(dir, ec);
    const DWORD da = GetFileAttributesW(dir.c_str());
    if (da != INVALID_FILE_ATTRIBUTES && (da & FILE_ATTRIBUTE_REPARSE_POINT)) {
        WIN32_FIND_DATAW fd{};  // (as impex.inc: a cloud folder is fine, a link or junction to somewhere else is not)
        const HANDLE fh = FindFirstFileW(dir.c_str(), &fd);
        if (fh != INVALID_HANDLE_VALUE) {
            FindClose(fh);
            if (fd.dwReserved0 == IO_REPARSE_TAG_SYMLINK || fd.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT) {
                g_v.folder_bad = "The Import folder is a link to somewhere else: Modmee reads only a real folder there.";
                return;
            }
        }
    }
    struct F {
        std::filesystem::path p;
        std::wstring key;
        uintmax_t size;
    };
    std::vector<F> got;
    for (auto it = std::filesystem::directory_iterator(dir, ec); !ec && it != std::filesystem::directory_iterator() && got.size() < 200; it.increment(ec)) {
        std::error_code e2;
        if (!it->is_regular_file(e2))
            continue;
        std::wstring ext = it->path().extension().wstring();
        for (auto& c : ext)
            c = (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
        if (ext != L".glb" && ext != L".gltf" && ext != L".fbx" && ext != L".obj" && ext != L".vrm")
            continue;
        const DWORD fa = GetFileAttributesW(it->path().c_str());
        if (fa == INVALID_FILE_ATTRIBUTES || (fa & FILE_ATTRIBUTE_REPARSE_POINT))
            continue;
        std::wstring key = it->path().filename().wstring();
        for (auto& c : key)
            c = (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
        got.push_back({it->path(), key, it->file_size(e2)});
    }
    std::sort(got.begin(), got.end(), [](const F& a, const F& b) { return a.key < b.key; });
    for (const auto& f : got) {
        char sz[48];
        if (f.size >= 1024 * 1024)
            snprintf(sz, sizeof sz, "%.1f MB, ", static_cast<double>(f.size) / (1024.0 * 1024.0));
        else
            snprintf(sz, sizeof sz, "%llu KB, ", static_cast<unsigned long long>((f.size + 1023) / 1024));
        std::string ext = ix_u8(f.p.extension().wstring());
        if (!ext.empty() && ext[0] == '.')
            ext.erase(0, 1);
        for (auto& c : ext)
            c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        g_files.push_back(f.p);
        g_v.files.push_back({ix_u8(f.p.filename().wstring()), sz + ext});
    }
}

// ---- the converter: a hidden process, its lines read on a thread of its own
void read_lines(Job* j)
{
    std::string buf;
    char b[4096];
    DWORD n = 0;
    auto line = [j](std::string l) {
        while (!l.empty() && (l.back() == '\r' || l.back() == '\n' || l.back() == ' '))
            l.pop_back();
        if (l.empty())
            return;
        std::lock_guard<std::mutex> lk(j->mu);
        if (l.rfind("PROGRESS ", 0) == 0) {
            const char* s = l.c_str() + 9;
            char* e = nullptr;
            const long p = strtol(s, &e, 10);
            if (e && e != s) {
                j->pct = static_cast<int>(std::clamp(p, 0L, 100L));
                while (*e == ' ')
                    ++e;
                j->step = std::string(e).substr(0, 120);
            }
        } else if (l.rfind("OK ", 0) == 0)
            j->ok = l.substr(3);
        else if (l.rfind("FAIL ", 0) == 0)
            j->fail = l.substr(5, 400);
        else
            j->tail = l.substr(0, 300);
    };
    while (ReadFile(j->rd, b, sizeof b, &n, nullptr) && n) {
        buf.append(b, n);
        size_t at;
        while ((at = buf.find('\n')) != std::string::npos) {
            line(buf.substr(0, at));
            buf.erase(0, at + 1);
        }
        if (buf.size() > 65536)
            buf.clear();  // (no newline in 64 KB: not ours)
    }
    if (!buf.empty())
        line(buf);
}
void reader(Job* j)  // a thread of its own: an error here (no memory left for a line) would end the game
{
    std::string why;
    try {
        read_lines(j);
    } catch (...) {
        why = "the converter's answer could not be read";
    }
    std::lock_guard<std::mutex> lk(j->mu);
    if (!why.empty() && j->fail.empty())
        j->fail.swap(why);
    j->eof = true;
}

std::string slug(const std::wstring& stem)
{
    std::string s;
    for (wchar_t c : stem) {
        if (s.size() >= 24)
            break;
        if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9'))
            s += static_cast<char>(c);
        else if (c >= L'A' && c <= L'Z')
            s += static_cast<char>(c - L'A' + 'a');
        else if (!s.empty() && s.back() != '-')
            s += '-';
    }
    while (!s.empty() && s.back() == '-')
        s.pop_back();
    return s.empty() ? std::string("model") : s;
}

bool start(const std::string& sex, std::string& why)
{
    const auto exe = conv_path();
    std::error_code ec;
    if (!installed()) {
        why = "Install AutoFit first. See tools/clothing/README.md in the ZIP.";
        return false;
    }
    SYSTEMTIME st;
    GetLocalTime(&st);
    char stamp[40];
    snprintf(stamp, sizeof stamp, "-%s-%04d%02d%02d-%02d%02d%02d", sex.c_str(), st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    const auto out = imp::kit_dir() / L"ingame" / (slug(g_file.stem().wstring()) + stamp);
    std::filesystem::create_directories(out.parent_path(), ec);
    std::wstring cmd = L"\"" + exe.wstring() + L"\" -I -B -X utf8 \"" + driver_path().wstring() +
                       L"\" \"" + g_file.wstring() + L"\" --sex " + std::wstring(sex.begin(), sex.end()) + L" --out \"" + out.wstring() + L"\"";
    {  // the game's own folder holds packs.rpf: the converter reads its fit files from there (once); else its own default
        // (gs_gamefiles.hpp: also under Vodka, where the running program's folder is Vodka's own)
        const auto gd = mgs::gamefiles::find(mgs::gamefiles::windows_inputs(g_dir / MM_BASE L".ini")).dir;
        if (!gd.empty())
            cmd += L" --game \"" + gd.wstring() + L"\"";
    }
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) {
        why = "no pipe for the converter (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    // only these two handles go to the converter (not every inheritable handle the game holds)
    HANDLE list[2] = {wr, nul};
    SIZE_T asz = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &asz);
    std::vector<unsigned char> abuf(asz);
    auto* al = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(abuf.data());
    const bool al_ok = InitializeProcThreadAttributeList(al, 1, 0, &asz) &&
                       UpdateProcThreadAttribute(al, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, list, (nul != INVALID_HANDLE_VALUE ? 2 : 1) * sizeof(HANDLE), nullptr, nullptr);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.StartupInfo.wShowWindow = SW_HIDE;
    si.StartupInfo.hStdInput = nul != INVALID_HANDLE_VALUE ? nul : nullptr;
    si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = wr;
    si.lpAttributeList = al_ok ? al : nullptr;
    PROCESS_INFORMATION pi{};
    std::wstring cl = cmd;
    const std::wstring cwd = exe.parent_path().wstring();
    const BOOL ok = CreateProcessW(exe.c_str(), cl.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW | CREATE_SUSPENDED | (al_ok ? EXTENDED_STARTUPINFO_PRESENT : 0), nullptr, cwd.c_str(),
                                   &si.StartupInfo, &pi);
    const DWORD err = GetLastError();
    if (al_ok)
        DeleteProcThreadAttributeList(al);
    CloseHandle(wr);  // (the converter holds the only write end now: its end is the reader's end of file)
    if (nul != INVALID_HANDLE_VALUE)
        CloseHandle(nul);
    if (!ok) {
        CloseHandle(rd);
        why = "the converter did not start (error " + std::to_string(err) + ")";
        return false;
    }
    auto j = std::make_unique<Job>();
    j->job = CreateJobObjectW(nullptr, nullptr);  // the converter (and its Python) die with the game or a Cancel
    if (j->job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(j->job, JobObjectExtendedLimitInformation, &li, sizeof li);
        if (!AssignProcessToJobObject(j->job, pi.hProcess))
            logf("import-ui: the converter is not in a job (error %lu) - it is stopped by its own handle only", GetLastError());
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    j->proc = pi.hProcess, j->rd = rd, j->t0 = g_now, j->sex = sex;
    Job* jp = j.get();
    j->th = std::thread(reader, jp);
    g_job = std::move(j);
    logf("import-ui: converter started (pid %lu): %ls", pi.dwProcessId, cmd.c_str());
    return true;
}
// stops a run: the job (conv.exe, its Python) ends, the reader sees the end of the pipe; the handles closed
void stop(bool kill)
{
    if (!g_job)
        return;
    Job& j = *g_job;
    if (kill) {
        if (j.job)
            TerminateJobObject(j.job, 2);
        TerminateProcess(j.proc, 2);
    }
    for (int i = 0; i < 200; ++i) {  // (at most 2 s: the pipe closes once the processes are gone)
        {
            std::lock_guard<std::mutex> lk(j.mu);
            if (j.eof)
                break;
        }
        Sleep(10);
    }
    bool eof;
    {
        std::lock_guard<std::mutex> lk(j.mu);
        eof = j.eof;
    }
    if (!eof && j.th.joinable())
        CancelSynchronousIo(j.th.native_handle());
    if (j.th.joinable())
        j.th.join();
    if (j.rd)
        CloseHandle(j.rd);
    if (j.proc)
        CloseHandle(j.proc);
    if (j.job)
        CloseHandle(j.job);
    g_job.reset();
}

// Cancel: the processes end now; the tick closes the run once the pipe ends (the game thread does not wait for it)
void cancel()
{
    if (!g_job)
        return;
    g_job->cancelled = true;
    if (g_job->job)
        TerminateJobObject(g_job->job, 2);
    TerminateProcess(g_job->proc, 2);
}

void done_note(const std::string& s, bool bad)
{
    g_v.last = s, g_v.last_bad = bad;
    g_cc_note = s;
}

// the converter's OK line: "<kit dir>|<label>|<name>|<sex>"
bool parse_ok(const std::string& l, Ready& r)
{
    std::vector<std::string> f;
    size_t a = 0, b;
    while ((b = l.find('|', a)) != std::string::npos)
        f.push_back(l.substr(a, b - a)), a = b + 1;
    f.push_back(l.substr(a));
    if (f.size() < 4 || f[0].empty() || f[2].empty())
        return false;
    r.kit = f[0], r.label = f[1], r.name = imp::lower(f[2]), r.sex = f[3];
    return true;
}

void next_or_idle()
{
    while (!g_queue.empty()) {
        const std::string s = g_queue.front();
        g_queue.erase(g_queue.begin());
        std::string why;
        g_v.job_i = g_n - static_cast<int>(g_queue.size());
        g_v.job_who = s == "fr1" ? "Lucia" : "Jason";
        g_v.pct = 0, g_v.step.clear(), g_v.secs = 0;
        if (start(s, why)) {
            g_v.st = IU_RUN;
            return;
        }
        done_note("Import failed: " + why, true);
        logf("import-ui: %s", why.c_str());
    }
    g_v.st = g_ready.empty() ? IU_IDLE : IU_READY;
    if (!g_ready.empty())
        g_v.ready_label = g_ready.front().label;
    g_focus = true;
}

// additem.inc's own add on a ready kit; the result read back from its list (the piece of that name and body)
void add_ready(bool f5_open)
{
    std::string why;
    if (busy(why))
        return;  // (tried again next tick)
    if (!ai::ahead::want(ai::plan_dir(g_ready.front().kit), 0))
        return;  // (import_steps: its files are being made ready; asked again next tick)
    const Ready r = g_ready.front();
    g_ready.erase(g_ready.begin());
    ai::g_add_why.clear();
    const auto kit=std::filesystem::path(r.kit).lexically_normal();
    const auto root=(imp::kit_dir()/L"ingame").lexically_normal();
    const auto rel=kit.lexically_relative(root);
    if(rel.empty() || rel.is_absolute() || *rel.begin()==L".." || kit.filename().string()!="additem-"+r.name){
        done_note("Import stopped. Unexpected converted folder.",true);
        g_v.st=IU_IDLE;
        return;
    }
    ai::add(r.kit, 0, f5_open);
    const uint8_t sx = r.sex == "fr1" ? 2 : 1;
    const ai::Added* got = nullptr;
    for (const auto& a : ai::g_items)
        if (a.name == r.name && a.in_cat && (a.sex == sx || a.sex == 0))
            got = &a;
    if (got) {
        done_note("Added '" + got->label + "' for " + (sx == 2 ? "Lucia" : "Jason") + ": Clothes - My imports.", false);
        g_sel = Sel{got->kit, got->kind, g_now + 900.0, 0};  // (the card is chosen at the next F5 open within 15 min)
        logf("import-ui: %s added as %08x (kind %d)", r.kit.c_str(), got->kit, got->kind);
    } else {
        done_note("'" + r.label + "' was made but not added: " + (ai::g_add_why.empty() ? std::string("see modmee.log") : ai::g_add_why), true);
        logf("import-ui: %s NOT added - %s", r.kit.c_str(), ai::g_add_why.c_str());
    }
    if (g_v.st == IU_READY && g_ready.empty())
        g_v.st = IU_IDLE;
    else if (!g_ready.empty())
        g_v.ready_label = g_ready.front().label;
}

void tick()
{
    if (g_job) {
        Job& j = *g_job;
        bool eof;
        {
            std::lock_guard<std::mutex> lk(j.mu);
            g_v.pct = j.pct, g_v.step = j.step;
            eof = j.eof;
        }
        g_v.secs = static_cast<int>(g_now - j.t0);
        if (j.cancelled) {
            if (j.eof_at == 0)
                j.eof_at = g_now;  // (here: the cancel's first tick)
            if (eof || g_now - j.eof_at > 5.0) {
                stop(false);
                next_or_idle();
            }
            return;
        }
        if (eof) {
            if (j.eof_at == 0)
                j.eof_at = g_now;
            DWORD code = STILL_ACTIVE;
            GetExitCodeProcess(j.proc, &code);
            if (code == STILL_ACTIVE && g_now - j.eof_at < 5.0)
                return;  // (the pipe closed before the process: its exit code comes next)
            std::string ok, fail, tail;
            {
                std::lock_guard<std::mutex> lk(j.mu);
                ok = j.ok, fail = j.fail, tail = j.tail;
            }
            stop(code == STILL_ACTIVE);
            Ready r;
            if (code == 0 && parse_ok(ok, r)) {
                logf("import-ui: converter OK: %s", ok.c_str());
                g_ready.push_back(r);
                g_v.ready_label = r.label;
            } else {
                const std::string why = !fail.empty() ? fail : !tail.empty() ? tail : "the converter stopped (exit " + std::to_string(code) + ")";
                done_note("Import failed (" + g_v.job_who + "): " + why, true);
                logf("import-ui: converter FAILED (exit %lu): %s", code, why.c_str());
            }
            next_or_idle();
        }
    }
    // a ready kit goes in once F5 is closed (additem refuses while it is open; import_add_open=1: the Add row does it)
    if (!g_ready.empty() && !g_job && !g_cc.open)
        add_ready(false);
}

void shutdown()
{
    stop(true);
}

}  // namespace iu

void iu_tick()
{
    if (!g_cfg.additem)
        return;
    iu::tick();
}
void iu_shutdown()
{
    iu::shutdown();
    vw_shutdown();  // vise_wardrobe.inc
}
// wear_ui.inc: the import's rows on the Clothes page (first, above "My imports")
void iu_rows(CcView& v, int page)
{
    if (!g_cfg.additem || !g_cfg.import_ui || page != 3)
        return;
    IuView& s = iu::g_v;
    iu::drop_dir();
    if (s.st == IU_FILES) {
        if (g_now - iu::g_scan_at > 2.0)
            iu::scan();
        s.conv_missing = iu::installed() ? "" : "See tools/clothing/README.md in the ZIP.";
    }
    if (s.st == IU_BODY)
        s.busy_other = iu::busy(s.busy_why);
    s.add_open = g_cfg.import_add_open;
    iu_rows_build(s, [&v](int kind, const std::string& text, int act, int arg, const std::string& value) {
        cc_row(v, kind, text, act, arg, value);
        if (kind == 4 && act == 0 && text.rfind("Import failed", 0) == 0)
            v.rows.back().pic = 40;  // GUESS: the warning mark the empty-page line uses
    });
}
// creator.inc's cc_press_do: an import row (true: done)
bool iu_press(const CcRow& r, int)
{
    if (r.act < A_IU_START || r.act > A_IU_ADD)
        return false;
    IuView& s = iu::g_v;
    std::string why;
    switch (r.act) {
    case A_IU_START:
        s.st = IU_FILES;
        iu::scan();
        iu::g_focus = true;
        break;
    case A_IU_OPEN: {
        const std::wstring d = iu::drop_dir().wstring();
        std::thread([d] {
            if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) {
                ShellExecuteW(nullptr, L"open", d.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                CoUninitialize();
            }
        }).detach();
        g_cc_note = "The folder opens in Explorer: " + s.folder;
        break;
    }
    case A_IU_FILE:
        if (r.arg < 0 || r.arg >= static_cast<int>(iu::g_files.size()))
            break;
        iu::g_file = iu::g_files[static_cast<size_t>(r.arg)];
        s.file = ix_u8(iu::g_file.filename().wstring());
        s.st = IU_BODY;
        iu::g_focus = true;
        break;
    case A_IU_BODY:
        if (iu::g_job || !iu::g_ready.empty()) {
            g_cc_note = "An import is still on its way: one at a time.";
            break;
        }
        if (iu::busy(why)) {
            g_cc_note = "Not now: " + why;
            break;
        }
        iu::g_queue.clear();
        if (r.arg & 1)
            iu::g_queue.push_back("mr1");
        if (r.arg & 2)
            iu::g_queue.push_back("fr1");
        iu::g_n = static_cast<int>(iu::g_queue.size());
        s.job_n = iu::g_n;
        logf("import-ui: import of %s for %s", s.file.c_str(), r.arg == 3 ? "Jason and Lucia" : r.arg == 2 ? "Lucia" : "Jason");
        iu::next_or_idle();
        break;
    case A_IU_BACK:
        s.st = r.arg == 1 ? IU_FILES : IU_IDLE;
        iu::g_focus = true;
        break;
    case A_IU_CANCEL:
        iu::g_queue.clear();
        iu::g_ready.clear();
        if (iu::g_job) {
            iu::cancel();
            logf("import-ui: cancelled while converting");
        }
        iu::done_note("Import cancelled: nothing was added.", false);
        s.st = IU_IDLE;
        iu::g_focus = true;
        break;
    case A_IU_ADD:  // GUESS (import_add_open=1 only): additem's add with F5 open - its refusal while open is skipped
        if (g_cfg.import_add_open && !iu::g_ready.empty() && !iu::g_job)
            iu::add_ready(true);
        iu::g_focus = true;
        break;
    }
    ++g_cc.top;
    return true;
}
// is a card looked for in the next builds (iu_select counts its tries by them)? rows_once then builds in every tick
bool iu_waits() { return g_cfg.additem && g_cc.open && cc_is_wd(g_cc.page) && (iu::g_focus || iu::g_sel.kit); }
// creator.inc's cc_publish (after su_open_on_worn): the first row of a new import step is chosen; after an add, the
// Clothes page goes to the added piece's kind, narrowed to the imports, and its card is chosen
void iu_select(CcView& v)
{
    if (!g_cfg.additem || !g_cc.open || !cc_is_wd(g_cc.page))
        return;
    const int page = cc_wd_index(g_cc.page);
    if (iu::g_focus && page == 3) {
        iu::g_focus = false;
        int first = -1;
        for (size_t i = 0; i < v.rows.size(); ++i)
            if (v.rows[i].act >= A_IU_START && v.rows[i].act <= A_IU_ADD) {
                if (first < 0)
                    first = static_cast<int>(i);
                if (iu::g_v.st == IU_FILES && v.rows[i].act == A_IU_FILE) {  // (the files: the first file, not "Open the folder")
                    first = static_cast<int>(i);
                    break;
                }
                if (iu::g_v.st != IU_FILES)
                    break;
            }
        if (first >= 0)
            g_cc.sel = v.sel = first;
        return;
    }
    if (!iu::g_sel.kit)
        return;
    if (g_now > iu::g_sel.until) {
        iu::g_sel = {};
        return;
    }
    if (page < 0 || page >= WD_NPAGES)
        return;
    if (iu::g_sel.kind >= 0) {  // only on the page that lists that kind (a hat waits for its page; wd_build resets a kind it does not list)
        const auto kinds = wd_page_kinds(page, wd_ui_sex());
        if (std::find(kinds.begin(), kinds.end(), iu::g_sel.kind) == kinds.end())
            return;
        if (g_wd_sel[page] != iu::g_sel.kind) {  // GUESS: the kind first (the next build lists its pieces)
            if (++iu::g_sel.tries > 3) {
                iu::g_sel = {};
                return;
            }
            g_wd_sel[page] = iu::g_sel.kind;
            g_cc.search = "(import)";
            g_wd_keep_search = true;
            ++g_cc.top;
            return;
        }
    }
    for (size_t i = 0; i < v.rows.size(); ++i)
        if (v.rows[i].act == A_WD_PIECE && wd_arg_item(v.rows[i].arg).h == iu::g_sel.kit) {
            g_cc.sel = v.sel = static_cast<int>(i);
            logf("import-ui: card of %08x chosen", iu::g_sel.kit);
            iu::g_sel = {};
            return;
        }
    if (++iu::g_sel.tries > 120)  // (its kind is shown but not its card for ~2 s of builds - e.g. a search typed since: not chosen)
        iu::g_sel = {};
}

// ------------------------------------------------------------------------------------------------
// garment_studio.inc - F5 -> Clothes -> Custom clothing (Modmee Garment Studio, 0.41.2).
// Inspired by Vice City Studio's outfit editor (DVS-code, GPL-3.0): pick a garment file, choose its meshes, fit it to
// Lucia or Jason, adjust it, see a private preview, save it by name and wear it - all inside F5.
//  - The heavy work runs in modmee_core\modmee_garment.exe: no window, below normal priority, in a job object that
//    ends it with the game, on Cancel or past 2 GiB. The game thread never waits: a reader thread takes its lines.
//  - F5 -> Models starts modmee_core\modmee_online.exe the same way: it alone talks to Sketchfab and VRoid Hub.
//  - The picked file is read where it is (never copied); outputs stay in plugins\modmee_garments.
//  - Wearing uses the existing additem path (local_garment.inc): a NEW wardrobe piece copied from a donor, bound to a
//    spare host slot. The donor, other people wearing it and the game's files are untouched. Only the played lead the
//    garment was fitted to gets it, after F5 closes, with the actor, lead and load checked again.
// The pages and rows are garment_studio/gs_ui.hpp (game-free; tests/garment_studio.py replays them).
// ------------------------------------------------------------------------------------------------
#include "garment_studio/gs_ui.hpp"

bool vw_on();  // vise_wardrobe.inc

static bool browserCharacterHost(){
    return modmee::compat::models(g_host.get()) && g_host.has_natives() && g_host.has_capability("script_tick");
}
namespace gstudio {

// ---------------------------------------------------------------- the hidden converter
struct Runner {
    mgs::models::Reader models;
    HANDLE proc = nullptr, job = nullptr, rd = nullptr;
    HANDLE commit = nullptr;
    bool signingIn = false;
    ULONGLONG deadline = 0;
    std::thread th;
    std::mutex mu;
    int pct = 0;
    std::string step, ok, fail, tail;
    bool eof = false, cancelled = false;
    double t0 = 0, eof_at = 0;
};
std::unique_ptr<Runner> g_run;
gtafits::Picture g_local_avatar;

std::filesystem::path exe_path(bool online) { return g_dir / L"modmee_core" / (online ? L"modmee_online.exe" : L"modmee_garment.exe"); }

void read_lines(Runner* r)
{
    std::string buf;
    char b[4096];
    DWORD n = 0;
    auto line = [r](std::string l) {
        while (!l.empty() && (l.back() == '\r' || l.back() == '\n' || l.back() == ' '))
            l.pop_back();
        if (l.empty())
            return;
        // This packet belongs to the pipe thread until EOF publishes it under mu.
        if(l.starts_with("M ")){
            try {r->models.line(l);} catch(...) {r->models.bad=true;}
            return;
        }
        std::lock_guard<std::mutex> lk(r->mu);
        if (l.rfind("PROGRESS ", 0) == 0) {
            const char* s = l.c_str() + 9;
            char* e = nullptr;
            const long p = strtol(s, &e, 10);
            if (e && e != s) {
                r->pct = int(std::clamp(p, 0L, 100L));
                while (*e == ' ')
                    ++e;
                r->step = std::string(e).substr(0, 120);
            }
        } else if (l.rfind("OK ", 0) == 0)
            r->ok = l.substr(3, 400);
        else if (l.rfind("FAIL ", 0) == 0)
            r->fail = l.substr(5, 400);
        else
            r->tail = l.substr(0, 300);
    };
    while (ReadFile(r->rd, b, sizeof b, &n, nullptr) && n) {
        buf.append(b, n);
        size_t at;
        while ((at = buf.find('\n')) != std::string::npos) {
            line(buf.substr(0, at));
            buf.erase(0, at + 1);
        }
        if (buf.size() > 65536)
            buf.clear();
    }
    if (!buf.empty())
        line(buf);
}
void reader(Runner* r)  // a thread of its own: an error here (no memory left for a line) would end the game
{
    std::string why;
    try {
        read_lines(r);
    } catch (...) {
        why = "the converter's answer could not be read";
    }
    std::lock_guard<std::mutex> lk(r->mu);
    if (!why.empty() && r->fail.empty())
        r->fail.swap(why);
    r->eof = true;
}
void stop(bool kill)
{
    if (!g_run)
        return;
    Runner& r = *g_run;
    if (kill) {
        if (r.job)
            TerminateJobObject(r.job, 2);
        if (r.proc)
            TerminateProcess(r.proc, 2);
    }
    for (int i = 0; i < 200; ++i) {
        {
            std::lock_guard<std::mutex> lk(r.mu);
            if (r.eof)
                break;
        }
        Sleep(10);
    }
    bool eof;
    {
        std::lock_guard<std::mutex> lk(r.mu);
        eof = r.eof;
    }
    if (!eof && r.th.joinable())
        CancelSynchronousIo(r.th.native_handle());
    if (r.th.joinable())
        r.th.join();
    if (r.commit) CloseHandle(r.commit);
    if (r.rd)
        CloseHandle(r.rd);
    if (r.proc)
        CloseHandle(r.proc);
    if (r.job)
        CloseHandle(r.job);
    g_run.reset();
}
std::wstring quote(const std::wstring& a)
{
    if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos)
        return a;
    std::wstring q = L"\"";
    size_t slashes = 0;
    for (wchar_t c : a) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        q.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        q += c;
    }
    q.append(slashes * 2, L'\\');
    return q + L"\"";
}
bool start(const std::vector<std::string>& args, std::string& why)
{
    if (g_run) {
        why = "the converter is still busy";
        return false;
    }
    if(!args.empty() && args[0]=="inspect")g_local_avatar.reset();
    const bool online = !args.empty() && args[0] == "models";
    const auto exe = exe_path(online);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(exe, ec)) {
        why = online ? "modmee_online.exe is missing from plugins\\modmee_core (reinstall this build)"
                     : "modmee_garment.exe is missing from plugins\\modmee_core (reinstall this build)";
        return false;
    }
    std::wstring cmd = quote(exe.wstring());
    for (const auto& a : args)
        cmd += L" " + quote(ix_w(a));
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) {
        why = "no pipe (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    const bool login=args.size()==5 && args[0]=="models" && args[3]=="--mode" && args[4]=="login";
    HANDLE nul = nullptr, commit = nullptr;
    if(login){
        if(!CreatePipe(&nul,&commit,&sa,0)||!SetHandleInformation(commit,HANDLE_FLAG_INHERIT,0)){
            if(nul)CloseHandle(nul);
            if(commit)CloseHandle(commit);
            CloseHandle(rd);CloseHandle(wr);
            why="Could not start sign-in.";return false;
        }
    }else nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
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
    const BOOL ok = (!login||al_ok) && CreateProcessW(exe.c_str(), cl.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW | CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS | (al_ok ? EXTENDED_STARTUPINFO_PRESENT : 0), nullptr,
                                   cwd.c_str(), &si.StartupInfo, &pi);
    const DWORD err = GetLastError();
    if (al_ok)
        DeleteProcThreadAttributeList(al);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE)
        CloseHandle(nul);
    if (!ok) {
        if(commit)CloseHandle(commit);
        CloseHandle(rd);
        why = "it did not start (error " + std::to_string(err) + ")";
        return false;
    }
    auto r = std::make_unique<Runner>();
    r->job = CreateJobObjectW(nullptr, nullptr);
    bool contained = false;
    if (r->job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_JOB_MEMORY | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
        li.JobMemoryLimit = SIZE_T(2) << 30;
        // Only the consent worker needs to start the default browser. Keep
        // the worker contained without terminating a new browser on job close.
        if(login)li.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
        contained = SetInformationJobObject(r->job, JobObjectExtendedLimitInformation, &li, sizeof li) &&
                    AssignProcessToJobObject(r->job, pi.hProcess) != 0;
    }
    if (!contained) {
        if(commit)CloseHandle(commit);
        // never run it outside a job that ends with the game
        TerminateProcess(pi.hProcess, 2);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        if (r->job)
            CloseHandle(r->job);
        CloseHandle(rd);
        why = "it could not be contained (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    // The sign-in window may come to the front over the game (the game is the foreground app now).
    if(login)AllowSetForegroundWindow(pi.dwProcessId);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    // The window gives the player ten minutes (account creation, two-step codes); stop a little after.
    r->commit=commit;r->signingIn=login;r->deadline=GetTickCount64()+615000;
    r->proc = pi.hProcess, r->rd = rd, r->t0 = g_now;
    Runner* rp = r.get();
    r->th = std::thread(reader, rp);
    g_run = std::move(r);
    logf("garment studio: %s started (pid %lu): %s", online ? "online part" : "converter", pi.dwProcessId, args.empty() ? "" : args[0].c_str());
    return true;
}
void cancel()
{
    if (!g_run)
        return;
    g_run->cancelled = true;
    stop(true);
    logf("garment studio: converter cancelled");
}
// 0 running, 1 OK, 2 failed, 3 none
int poll(int& pct, std::string& step, std::string& answer, mgs::models::Page* models=nullptr)
{
    if (!g_run)
        return 3;
    Runner& r = *g_run;
    bool eof;
    {
        std::lock_guard<std::mutex> lk(r.mu);
        pct = r.pct, step = r.step, eof = r.eof;
    }
    if (!eof) {
        if(r.signingIn && GetTickCount64()>=r.deadline){
            stop(true);answer="Sign-in expired. Try again.";return 2;
        }
        if(r.commit && !r.cancelled && pct==95 && step=="Finishing sign-in"){
            // Only the active, uncancelled editor can acknowledge a grant.
            DWORD written=0;
            if(!WriteFile(r.commit,"1",1,&written,nullptr)||written!=1){
                stop(true);answer="Could not finish sign-in.";return 2;
            }
            CloseHandle(r.commit);r.commit=nullptr;
        }
        if (g_now - r.t0 > 1800) {  // (half an hour: stopped)
            stop(true);
            answer = "it took too long";
            return 2;
        }
        return 0;
    }
    if (r.eof_at == 0)
        r.eof_at = g_now;
    DWORD code = STILL_ACTIVE;
    GetExitCodeProcess(r.proc, &code);
    if (code == STILL_ACTIVE && g_now - r.eof_at < 5.0)
        return 0;
    std::string ok, fail, tail;
    {
        std::lock_guard<std::mutex> lk(r.mu);
        ok = r.ok, fail = r.fail, tail = r.tail;
    }
    if(!models && code==0 && r.models.complete() && r.models.page.cards.size()==1)
        g_local_avatar=r.models.page.cards.front().photo;
    if(models && code==0){
        if(!r.models.complete()){ fail="Incomplete browser response.";code=2; }
        else *models=std::move(r.models.page);
    }
    stop(code == STILL_ACTIVE);
    if (code == 0 && !ok.empty()) {
        answer = ok;
        logf("garment studio: converter OK: %s", ok.c_str());
        return 1;
    }
    answer = !fail.empty() ? fail : !tail.empty() ? tail : "it stopped (exit " + std::to_string(code) + ")";
    logf("garment studio: converter FAILED (exit %lu): %s", code, answer.c_str());
    return 2;
}

// ---------------------------------------------------------------- wearing, once F5 is closed
struct Pending {
    std::string id;
    std::filesystem::path kit;
    uint32_t item = 0;
    int lead = 0;
    uint64_t identity = 0;
    bool on = true;
    std::array<uint32_t, 8> colours{};
    int regions = 0;
    double at = 0;
    mgs::wear::Hold hold;  // 0.41.2: waits for a put-on asked before it (put_on_its_way)
    // garment_picture=1: the same garment in the kit that shows its own picture, tried before `kit` (empty: there is none)
    std::filesystem::path picture_kit;
    uint32_t picture_item = 0;
    uint32_t gave_up = 0;    // that piece when the game did not draw its picture: this one takes its place (ai::retire)
    std::string one_colour;  // why it goes on in one colour, where the player can do something about it or saw it change
};
std::vector<Pending> g_pending;
struct Worn {  // what we put on, for its region colours
    uint32_t item = 0;
    std::array<uint32_t, 8> colours{};
    int regions = 0;
    uint32_t block = 0;
    int tries = 0;
    double next = 0;
    double check = 0;   // 0.41.2: the one look whether the game kept it on (after_put)
    std::string label;
    int lead = 0;
    std::string said;        // why the region colours did not go on, as last written to modmee.log
    uint64_t picture = 0;    // its own picture, still to be seen on it (picture_look); 0: none, or seen
    mgs::wear::Looks looks;
    std::shared_ptr<Pending> plain;  // the garment in one colour, for when the game does not show the picture
};
std::vector<Worn> g_worn;
std::unordered_set<uint32_t> g_wearing;  // items the played lead wears now (refreshed with the rows)
std::unordered_set<uint32_t> g_not_drawn;  // pieces whose own picture the game did not draw (picture_look): their plain kit at once until the game ends
double g_wearing_at = -100;

uint32_t item_of(const mgs::lib::Entry& e) { return mgs::joaat("modmee_imp_" + e.kit_name + "_" + (e.sex == 2 ? "f" : "m")); }
// the piece of its second kit, which shows the garment's own picture (garment_picture.inc); 0: saved without one
uint32_t picture_item_of(const mgs::lib::Entry& e)
{
    return e.has_picture() ? mgs::joaat("modmee_imp_" + e.picture_kit + "_" + (e.sex == 2 ? "f" : "m")) : 0;
}

// ---------------------------------------------------------------- the host
// A known folder of the player's (Downloads, Documents, Desktop). In panel_test (MODMEE_SHARING_TEST) impex.inc's mock
// Documents for every one of them: the test never lists the tester's own folders. (impex.inc's SHGetKnownFolderPath
// macro is undefined at the end of impex.inc, before this file: it cannot be relied on here.)
HRESULT known_folder(const KNOWNFOLDERID& id, PWSTR* p)
{
#ifdef MODMEE_SHARING_TEST
    (void)id;
    return mockFolder(p);
#else
    return SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, p);
#endif
}

struct GameHost : mgs::ui::Host {
    bool app_configured(bool hub) const {
        // Sketchfab: the player signs in on the site in Modmee's own window (models/websession.hpp).
        // VRoid Hub still needs a verified app registration.
        return hub ? mgs::models::registration(true).enabled() : true;
    }
    bool characters_ready() override {return browserCharacterHost();}
    double now() override { return g_now; }
    int lead() override
    {
        if (!g_cc.open || g_pe.on || g_npc_browse || imported::visual::live() || (g_subj.on && g_subj.cross))
            return 0;
        const int body = wd_clothing_body();  // 1 a woman's body, 2 a man's
        if (g_cc_who == PERSCHAR_LUCIA && body == 1)
            return 2;
        if (g_cc_who == PERSCHAR_JASON && body == 2)
            return 1;
        return 0;
    }
    uint64_t identity() override
    {
        return (uint64_t(g_cc_who) << 32 | g_load_over_gen) ^ (uint64_t(real_player_ptr()) * 0x9E3779B97F4A7C15ull);
    }
    bool free_to_wear(std::string& why) override
    {
        if (!g_stack_clothes) {
            why = "choose Clothing fit: Layered first";
            return false;
        }
        if (iu::busy(why))
            return false;
        if (g_who_played != g_cc_who) {
            why = "edit the lead you are playing";
            return false;
        }
        return true;
    }
    std::filesystem::path plugins() override { return g_dir; }
    // The game folder (the one with packs.rpf): gs_gamefiles.hpp, also under Vodka (vodka.exe runs from its own folder).
    // Looked up again at most every 5 seconds, and at once after the player chose one.
    // (also called from the check beside the game, Host::beside below: the search runs without the lock)
    std::mutex game_mx_;
    std::filesystem::path game_cache_;
    ULONGLONG game_at_ = 0;
    unsigned game_asks_ = 0;
    bool game_looked_ = false;
    std::filesystem::path game() override
    {
        const ULONGLONG t = GetTickCount64();
        unsigned ask = 0;
        {
            std::lock_guard lk(game_mx_);
            if (game_looked_ && t - game_at_ < 5000)
                return game_cache_;
            ask = ++game_asks_;
        }
        const auto found = mgs::gamefiles::find(mgs::gamefiles::windows_inputs(g_dir / MM_BASE L".ini"));
        std::lock_guard lk(game_mx_);
        if (ask != game_asks_)  // (a newer search is under way: after a choice only that one counts)
            return found.dir;
        if (!game_looked_ || found.dir != game_cache_)
            logf("garment studio: game folder %s", found.dir.empty() ? "not found (F5 -> Custom clothing -> Game files -> Choose the game folder)"
                                                                       : ("found (" + found.from + ")").c_str());
        game_cache_ = found.dir, game_at_ = t, game_looked_ = true;
        return game_cache_;
    }
    bool set_game_dir(const std::filesystem::path& dir, std::string& why) override
    {
        if (!mgs::gamefiles::is_game_dir(dir)) {
            why = "that folder has no packs.rpf";
            return false;
        }
        const std::string v = mgs::u8(dir);
        if (v.empty() || v.find_first_of("\r\n") != std::string::npos) {
            why = "that folder's name cannot be saved";
            return false;
        }
        // 0.41.2: a folder of the game that runs now comes first (gs_gamefiles.hpp ahead_of_choice), so the choice is not
        // saved then and F5 says which folder that is; until 0.41.1 it was saved, not used, and F5 said "modmee.ini could
        // not be written" - also for the folder in use spelt another way (now same_dir)
        if (const auto first = mgs::gamefiles::ahead_of_choice(mgs::gamefiles::windows_inputs(g_dir / MM_BASE L".ini"), dir); !first.dir.empty()) {
            why = "the game runs from " + mgs::u8(first.dir) + " (" + first.from + "), which holds packs.rpf. Modmee reads the game files there";
            logf("garment studio: game folder %s not saved - %s", v.c_str(), why.c_str());
            return false;
        }
        ini_set("game_dir", v);
        ini_settle();  // the search below reads the file
        {
            std::lock_guard lk(game_mx_);
            game_looked_ = false;
        }
        return mgs::gamefiles::same_dir(game(), dir) || (why = "modmee.ini could not be written", false);
    }
    // (asked at every build of the page: a drive that answers slowly is not asked more than every 3 seconds)
    std::vector<std::pair<std::string, std::filesystem::path>> places_;
    ULONGLONG places_at_ = 0;
    std::vector<std::pair<std::string, std::filesystem::path>> places() override
    {
        if (g_cfg.studio_worker && !places_.empty() && GetTickCount64() - places_at_ < 3000)
            return places_;
        std::vector<std::pair<std::string, std::filesystem::path>> out;
        auto known = [&](const KNOWNFOLDERID& id, const char* name) {
            PWSTR p = nullptr;
            if (SUCCEEDED(known_folder(id, &p)) && p && *p)
                out.push_back({name, std::filesystem::path(p)});
            if (p)
                CoTaskMemFree(p);
        };
        known(FOLDERID_Downloads, "Downloads");
        known(FOLDERID_Documents, "Documents");
        known(FOLDERID_Desktop, "Desktop");
        if (!out.empty()) {
            std::error_code ec;
            const auto imp = out[1 < out.size() ? 1 : 0].second / L"Modmee" / L"Import";
            if (std::filesystem::is_directory(imp, ec))
                out.push_back({"Modmee Import folder", imp});
        }
        const DWORD drives = GetLogicalDrives();
        for (int i = 0; i < 26; ++i) {
            if (!(drives & (1u << i)))
                continue;
            const std::wstring root = std::wstring(1, wchar_t(L'A' + i)) + L":\\";
            const UINT t = GetDriveTypeW(root.c_str());
            if (t == DRIVE_FIXED || t == DRIVE_REMOVABLE)
                out.push_back({std::string("Drive ") + char('A' + i) + ":", std::filesystem::path(root)});
        }
        places_ = out, places_at_ = GetTickCount64();
        return out;
    }
    bool beside(std::function<void()> work) override { return g_cfg.studio_worker && g_prep.give(std::move(work)); }
    bool start(const std::vector<std::string>& args, std::string& why) override { return gstudio::start(args, why); }
    void cancel() override { gstudio::cancel(); }
    int poll(int& pct, std::string& step, std::string& answer) override { return gstudio::poll(pct, step, answer); }
    bool worn(const mgs::lib::Entry& e) override
    {
        return e.has_kit() && (g_wearing.count(item_of(e)) || (e.has_picture() && g_wearing.count(picture_item_of(e))));
    }
    bool equip(const mgs::lib::Entry& e, std::string& why) override
    {
        if (!e.has_kit()) {
            why = "it has no kit yet";
            return false;
        }
        const auto kit = e.dir / ("additem-" + e.kit_name);
        std::error_code ec;
        if (!std::filesystem::is_regular_file(kit / L"additem.txt", ec)) {
            why = "its kit is missing";
            return false;
        }
        Pending p;
        p.id = e.id, p.kit = kit, p.item = item_of(e), p.lead = e.sex, p.identity = identity(), p.on = true, p.at = g_now;
        try {
            const auto f = mgs::mgf_read(mgs::read_file(e.dir / "fit.mgf", 64 << 20));
            p.regions = int(f.colours.size());
            for (size_t r = 0; r < f.colours.size() && r < 8; ++r)
                p.colours[r] = uint32_t(f.colours[r][0]) << 16 | uint32_t(f.colours[r][1]) << 8 | f.colours[r][2];
        } catch (const mgs::Error&) {
        }
        // Its own colours: the second kit. (The game's own wardrobe list, game_wardrobe=1, knows the plain pieces and puts
        // those back on after a load, so with it on they are what F5 wears too, as in 0.42.0.)
        const char* no_picture = nullptr;
        if (!g_cfg.garment_picture)
            no_picture = "garment_picture=0";
        else if (vw_on())
            no_picture = "game_wardrobe=1 lists the plain piece";
        else if (!e.has_picture())
            p.one_colour = no_picture = "it was saved without its picture (Edit it and save it again)";
        else if (const auto pic = e.dir / ("additem-" + e.picture_kit); !std::filesystem::is_regular_file(pic / L"additem.txt", ec))
            p.one_colour = no_picture = "the kit with its picture is missing (Edit it and save it again)";
        else if (g_not_drawn.count(picture_item_of(e)))
            p.one_colour = no_picture = "the game did not draw its own colours before";
        else
            p.picture_kit = pic, p.picture_item = picture_item_of(e);
        g_pending.erase(std::remove_if(g_pending.begin(), g_pending.end(), [&](const Pending& q) { return q.item == p.item; }), g_pending.end());
        g_pending.push_back(p);
        logf("garment studio: '%s' (%08x) waits for F5 to close%s%s", e.label.c_str(), p.picture_item ? p.picture_item : p.item,
             no_picture ? "; one plain colour: " : ", in its own colours", no_picture ? no_picture : "");
        return true;
    }
    bool take_off(const mgs::lib::Entry& e, std::string& why) override
    {
        Pending p;
        p.id = e.id, p.item = item_of(e), p.picture_item = picture_item_of(e), p.lead = e.sex, p.identity = identity(), p.on = false, p.at = g_now;
        if (!ai::added(p.item) && !(p.picture_item && ai::added(p.picture_item))) {
            why = "it is not worn";
            return false;
        }
        g_pending.erase(std::remove_if(g_pending.begin(), g_pending.end(), [&](const Pending& q) { return q.item == p.item; }), g_pending.end());
        g_pending.push_back(p);
        return true;
    }
    void changed() override {}  // (the panel is built again from the rows every publish)
    // modmee.ini import_conv (an AutoFit converter of the player's: conv.exe or its folder) is only read here: its
    // sibling fitsrc holds the decoded game files a kit needs. The ini and that folder are never written.
    std::vector<std::filesystem::path> reference_hints() override
    {
        std::string text;
        if (FILE* f = _wfopen((g_dir / MM_BASE L".ini").c_str(), L"rb")) {
            char b[8192];
            size_t n;
            while ((n = fread(b, 1, sizeof b, f)) > 0 && text.size() < (1u << 20))
                text.append(b, n);
            fclose(f);
        }
        const std::string conv = mgs::ref::ini_value(text, "import_conv");
        if (conv.empty())
            return {};
        return mgs::ref::converter_hints(mgs::from_u8(conv), g_dir);
    }
    int clothing_mode() override { return g_stack_clothes ? 1 : g_solo_preview ? 2 : 0; }
    bool use_layered(std::string& why) override
    {
        // the Clothing fit row's own path (creator.inc wd_layer_mode): the editor saves layered_clothing=1
        wd_layer_mode(1);
        if (g_stack_clothes)
            return true;
        why = g_cc_note.empty() ? std::string("the editor could not save it") : g_cc_note;
        return false;
    }
};
GameHost g_host;
mgs::ui::Studio g_studio(g_host);
bool g_open = false;
#include "models/browser.inc"
material_rgb::Colour g_wheel[8];
uint32_t g_drawn = 0;
// what happened while F5 was closed (0.41.2: every outcome, shown on the Clothes page and in Custom clothing at the next
// open, and each one in modmee.log - gs_wear.hpp)
mgs::wear::Notes g_notes;
mgs::wear::Wait g_wait;  // a Wear held while gs_tick cannot run (gs_wait)
void world_note(const Pending& p, const std::string& text, bool bad)
{
    g_notes.add(text, bad);
    logf("garment studio: %s %s - %s", p.on ? "wear" : "take off", p.id.c_str(), text.c_str());
}

// the region colours on the worn piece (a private copy of its preset; Garment RGB's request and checks). false: why says
// what was in the way - until 0.42.0 most of these gave up without a word
bool apply_regions(Worn& w, std::string& why)
{
    namespace cr = clothing_rgb;  // (qualified: this file sees several busy() and profile())
    if (!w.regions || g_cc.open)
        return why = w.regions ? "F5 is open" : "it has no colour regions", false;
    const uintptr_t ped = real_player_ptr();
    if (!ped)
        return why = "no played body", false;
    if (!cr::profile())
        return why = "the colour code of this game version is not known", false;
    if (cr::busy())
        return why = "another colour is still going on", false;
    for (unsigned i = 0; i < 64; ++i) {
        cr::Snapshot s;
        int stage = 0;
        const bool readable = cr::sampleAny(ped, i, s, g_cfg.garment_any | 1, &stage);
        if (s.g.item != w.item)
            continue;
        if (!readable)
            return why = std::string("the game gives it no colour block (slot ") + std::to_string(i) + ", " + cr::stageName(stage) +
                         (stage == cr::stNotReady ? ": its material shows a picture and reads no colours)" : ")"), false;
        if (s.offset && s.offset == w.block)
            return true;  // ours is on
        std::array<uint32_t, 8> rgb = w.colours;
        for (int r = w.regions; r < 8; ++r)
            rgb[size_t(r)] = rgb[0];
        cr::Copy copy;
        if (!copy.prepareRegions(s, rgb, safe_read))
            return why = "its colour preset cannot be copied", false;
        cr::Snapshot after;
        const auto result = cr::submitMaterial(cr::materialSession(), s, uintptr_t(copy.preset.data()), after);
        if (result == cr::MaterialResult::Applied) {
            w.block = after.offset;
            logf("garment studio: %d region colours on %08x (block %u)", w.regions, w.item, after.offset);
            return true;
        }
        return why = "the game did not take them (" + std::to_string(int(result)) + ")", false;
    }
    return why = "it is not among the worn pieces", false;
}

// garment_picture=1: does the piece show the garment's own picture? Looks only, at most three (gs_wear.hpp Looks). Where the
// game shows something else, the same garment goes on once more from its plain kit, in one colour, as 0.42.0 wore it.
void picture_look(Worn& w)
{
    const auto me = real_player_ped();
    if (!me.valid())
        return;
    bool on = false;
    for (const auto& i : capture(me))
        on |= i.h == w.item;
    std::string how;
    const int drawn = on ? garment_picture::drawn(real_player_ptr(), w.item, w.picture, how) : -1;
    const auto step = w.looks.step(on, drawn);
    if (step == mgs::wear::Looks::Again) {
        w.next = g_now + 5.0;
        return;
    }
    garment_picture::seen_on();
    if (step == mgs::wear::Looks::Shown)
        logf("garment studio: %08x shows its own picture (%s; %s)", w.item, how.c_str(), garment_picture::state(w.picture).c_str());
    else if (step == mgs::wear::Looks::Gone)
        logf("garment studio: %08x is not worn any more - its picture was not looked at", w.item);
    else if (step == mgs::wear::Looks::Unknown)
        logf("garment studio: %08x is on, but whether it shows its own picture cannot be read (%s; %s)", w.item, how.c_str(),
             garment_picture::state(w.picture).c_str());
    else {
        logf("garment studio: %08x does NOT show its own picture (%s; %s) - worn in one colour instead, as in 0.42.0", w.item, how.c_str(),
             garment_picture::state(w.picture).c_str());
        g_not_drawn.insert(w.item);
        if (w.plain) {
            w.plain->at = g_now;
            g_pending.push_back(*w.plain);
        }
    }
    w.picture = 0;
    w.plain.reset();
}

// 0.41.2: a put-on still on its way to the played one, which a Wear waits for (gs_wear.hpp Hold); nullptr: none.
// guess: the reason is one of the GUESS list (wear_waits=1). The first is a bug fix and always on: the game takes one
// outfit request at a time here (plugin.cpp dress() replaces one that waits), so of two Wears in one F5 visit only the
// second went on. The rest is the close hold's list (creator.inc ch_tick): what the close puts on the played one is
// built from the body before the Wear and would take it off again.
const char* put_on_its_way(uint32_t who, bool& guess)
{
    guess = false;
    if (coll_valid(::g_pending) && g_pending_soft)
        return "the garment put on before it is still on its way";
    if (!g_cfg.wear_waits)
        return nullptr;
    guess = true;
    return g_wd_keep_kick > 0 && g_now - g_wd_keep_kick < 20.0 && g_wd_keep_done_at < g_wd_keep_kick ? "the changed set is still going on"
           : g_ol_kick_real || g_ol_kick_force                                 ? "the look picked in F5 is still due"
           : g_ol_back_real || g_ol_backing_real                               ? "his own look is still going back on"
           : g_own_back_real || coll_valid(::g_pending)                        ? "her look is still on its way"
           : who == PERSCHAR_JASON && g_ol.who == who && ol_busy()             ? "his look machine is still at work"
           : who == PERSCHAR_LUCIA && g_cfg.enabled && g_stage != Stage::Ready ? "her look is still being made ready"
           : orig_due_for(who)                                                 ? "the original outfit is still due"
                                                                               : nullptr;
}

// the piece in the game's list, put there when it is not in it yet; nullptr: ai::g_add_why may say why
const ai::Added* listed(const std::filesystem::path& kit, uint32_t item)
{
    const ai::Added* a = ai::added(item);
    if (!a || !a->in_cat) {
        ai::g_add_why.clear();
        ai::add(mgs::u8(kit), 0, false);
        a = ai::added(item);
    } else if (a->picture && !ai::picture_again(kit, *a))
        return nullptr;
    return a && a->in_cat ? a : nullptr;
}

// 0.42.3, import_steps: the kit that is tried first is read, checked and copied beside the game (garment_ahead.inc)
bool made_ready(const Pending& p) { return p.picture_kit.empty() ? ai::ahead::want(p.kit, p.item) : ai::ahead::want(p.picture_kit, p.picture_item); }

void world_tick()
{
    static double closed = -1;  // 0.41.2: when F5 closed (the first pass here that saw it closed)
    if (g_cc.open) {
        closed = -1;
        for (const auto& p : g_pending)  // from the press of Wear on
            if (p.on)
                made_ready(p);
        return;
    }
    if (closed < 0)
        closed = g_now;
    // F5 is closed: each waiting change, checked again first. 0.41.2: every outcome is a note for the next F5 open and a
    // modmee.log line (world_note); until 0.41.1 four of them wrote no log line and a later one hid an earlier one.
    std::vector<Pending> todo;
    todo.swap(g_pending);
    bool files_wait = false;  // 0.42.3: one of them is still being made ready: it and those after it wait, in their order
    for (const auto& p : todo) {
        std::string why;
        const char* name = p.lead == 2 ? "Lucia" : "Jason";
        const int lead = g_who_played == PERSCHAR_LUCIA ? 2 : g_who_played == PERSCHAR_JASON ? 1 : 0;
        if (lead != p.lead || g_cc_who != g_who_played) {
            world_note(p, "Not worn: the lead changed before F5 closed.", true);
            continue;
        }
        if ((uint64_t(g_cc_who) << 32 | g_load_over_gen) != (p.identity ^ (uint64_t(real_player_ptr()) * 0x9E3779B97F4A7C15ull))) {
            world_note(p, "Not worn: the game loaded or the player changed. Choose Wear again.", true);
            continue;
        }
        if (p.on && !g_stack_clothes) {
            world_note(p, "Not worn: Clothing fit is not Layered. Choose Layered on the Clothes page, then Wear again.", true);
            continue;
        }
        if (iu::busy(why)) {
            if (mgs::wear::may_wait(p.at, closed, g_now))  // (30 s from the close, 0.41.2: from the press until 0.41.1)
                g_pending.push_back(p);  // (a few seconds of a transition: tried again)
            else
                world_note(p, "Not worn: " + why, true);
            continue;
        }
        if (p.on && !made_ready(p))
            files_wait = true;
        if (files_wait) {
            g_pending.push_back(p);  // (parts of a second; ai::ahead gives up after 10 s and it goes on as before)
            continue;
        }
        {  // 0.41.2: a put-on still on its way goes first (put_on_its_way); at most 10 s
            Pending q = p;
            bool guess = false, fresh = false;
            const char* busy = put_on_its_way(g_who_played, guess);
            const auto step = q.hold.step(busy ? busy : "", g_now, 10.0, fresh);
            if (step == mgs::wear::Hold::Wait) {
                if (fresh)
                    logf("garment studio: %s waits - %s (at most 10 s)%s", p.id.c_str(), busy, guess ? " (GUESS wear_waits=1)" : "");
                g_pending.push_back(std::move(q));
                continue;
            }
            if (step == mgs::wear::Hold::Capped)
                logf("garment studio: %s goes on after 10 s though %s", p.id.c_str(), busy);
            else if (q.hold.on)
                logf("garment studio: %s waited %.1f s - what was on its way is through", p.id.c_str(), g_now - q.hold.since);
        }
        if (!p.on) {
            for (const uint32_t h : {p.item, p.picture_item})  // (whichever of its two pieces is worn)
                if (const ai::Added* a = h ? ai::added(h) : nullptr; a && a->in_cat)
                    ai::put(*a, false);
            g_worn.erase(std::remove_if(g_worn.begin(), g_worn.end(), [&](const Worn& w) { return w.item == p.item || w.item == p.picture_item; }), g_worn.end());
            world_note(p, "Taken off.", false);
            continue;
        }
        // its own picture first; where the game does not take that, the plain piece in one colour, as in 0.42.0
        std::string one_colour = p.one_colour;
        const ai::Added* a = p.picture_kit.empty() ? nullptr : listed(p.picture_kit, p.picture_item);
        if (!p.picture_kit.empty() && !a) {
            one_colour = ai::g_add_why.empty() ? "the game's list did not take it" : ai::g_add_why;
            logf("garment studio: %s goes on in one colour, without its own picture - %s", p.id.c_str(), one_colour.c_str());
            Pending plain = p;
            plain.picture_kit.clear(), plain.one_colour = one_colour;
            if (!made_ready(plain)) {  // (its other kit is made ready first)
                g_pending.push_back(std::move(plain));
                files_wait = true;
                continue;
            }
        }
        if (!a)
            a = listed(p.kit, p.item);
        if (!a) {
            world_note(p, "Not worn: " + (ai::g_add_why.empty() ? std::string("the game's list did not take it (see modmee.log)") : ai::g_add_why), true);
            continue;
        }
        if (!ai::put(*a, true, p.gave_up)) {
            world_note(p, "Added, but the game did not put it on" + std::string(real_player_ped().valid() ? "" : " (no played body)") +
                              ". Try again from My imports.", true);
            continue;
        }
        Worn w;
        w.item = a->kit, w.colours = p.colours, w.regions = p.regions, w.next = g_now + 1.5;
        w.check = g_now + 5.0, w.label = a->label, w.lead = p.lead;
        if (a->picture) {  // (its colours are in the picture)
            w.picture = a->picture, w.regions = 0, w.next = w.check;
            w.plain = std::make_shared<Pending>(p);
            w.plain->picture_kit.clear(), w.plain->picture_item = 0, w.plain->hold = {}, w.plain->gave_up = a->kit;
            w.plain->one_colour = "the game did not draw its own colours";
        }
        if (p.gave_up)
            ai::retire(p.gave_up, *a);
        g_worn.erase(std::remove_if(g_worn.begin(), g_worn.end(), [&](const Worn& x) { return x.item == p.item || x.item == p.picture_item || x.item == w.item; }),
                     g_worn.end());
        g_worn.push_back(w);
        world_note(p, "Wearing '" + a->label + "' on " + name + (one_colour.empty() ? "." : ", in one colour: " + one_colour + "."), false);
        logf("garment studio: %s worn as %08x%s", p.id.c_str(), w.item, w.picture ? " (its own picture)" : "");
    }
    // 0.41.2: this ran only while another change was waiting (the return above was "or nothing waits"), so the region
    // colours never went on after a Wear, and nothing looked whether the game kept the piece on.
    for (auto& w : g_worn) {
        if (w.regions && !w.block && w.tries < 6 && g_now >= w.next) {
            w.next = g_now + 2.0;
            ++w.tries;
            if (std::string why; !apply_regions(w, why) && why != w.said) {
                w.said = why;
                logf("garment studio: the colours of %08x did not go on (try %d of 6) - %s", w.item, w.tries, why.c_str());
            }
        }
        if (w.picture && g_now >= w.next)
            picture_look(w);
        if (w.check > 0 && g_now >= w.check) {  // one look, nothing put on again
            const double after = g_now - w.check + 5.0;  // (later than 5 s when F5 was open again by then)
            w.check = 0;
            const auto me = real_player_ped();
            if (!me.valid())
                continue;
            std::vector<uint32_t> now;
            for (const auto& i : capture(me))
                now.push_back(i.h);
            const std::string lost = mgs::wear::after_put(now, w.item, w.label, w.lead == 2 ? "Lucia" : "Jason");
            if (lost.empty())
                logf("garment studio: %08x still on %.0f s after the put-on (%zu pieces worn)", w.item, after, now.size());
            else {
                g_notes.add(lost, true);
                logf("garment studio: %08x NOT on %.0f s after the put-on - the game or a Modmee re-dress took it off (%zu pieces worn)", w.item, after,
                     now.size());
            }
        }
    }
}

void refresh_wearing()
{
    if (g_now - g_wearing_at < 1.0)
        return;
    g_wearing_at = g_now;
    g_wearing.clear();
    const auto me = real_player_ped();
    if (!me.valid())
        return;
    for (const auto& i : capture(me))
        if (ai::added(i.h))
            g_wearing.insert(i.h);
}

void draw_preview()
{
    if (!g_studio.fitted || g_studio.preview_version == g_drawn)
        return;
    g_drawn = g_studio.preview_version;
    mgs::preview::Image im;
    mgs::preview::View view;
    view.yaw = g_studio.view_yaw;
    view.highlight = g_studio.region;
    mgs::preview::render(g_studio.fit, g_studio.shown.empty() ? g_studio.fit.pos : g_studio.shown, view, im, 300, 360);
    std::lock_guard<std::mutex> lk(g_su_studio.mu);
    g_su_studio.w = im.w, g_su_studio.h = im.h;
    g_su_studio.bgra = std::move(im.bgra);
    ++g_su_studio.version;
}

void wheels()
{
    // the open region's wheel: its colour into the studio when the wheel or its sliders moved it
    const int r = g_studio.region;
    if (r < 0 || r >= 8)
        return;
    const uint32_t now = uint32_t(g_wheel[r].rgb) & 0xffffff;
    if (now != g_studio.colour_of(r))
        g_studio.colour(r, now);
}

}  // namespace gstudio

// material_colours.inc: the wheel of a region while its row is open
material_rgb::Colour* material_rgb::studioColour(int region)
{
    if (!gstudio::g_open || region < 0 || region >= 8 || gstudio::g_studio.region != region || gstudio::g_studio.page != mgs::ui::Page::Adjust)
        return nullptr;
    return &gstudio::g_wheel[region];
}

// The entry points below are called on the game's thread. Names are qualified (gstudio::): the editor already has
// a g_studio, a g_host, a g_wheel and a g_pending of its own. Nothing may throw out of them into the game: a failure
// is logged, shown as a note and the studio goes back to its first page.
namespace gstudio {
void contain(const char* where, const char* what)
{
    logf("garment studio: %s failed - %s (the studio went back to its first page)", where, what);
    g_studio.note = std::string("Something went wrong (") + where + "). See modmee.log.";
    g_studio.note_bad = true;
    if (g_studio.run == mgs::ui::Run::None)
        g_studio.page = mgs::ui::Page::Home;
}
}  // namespace gstudio

void furrvi_finished();  // (furrvi_workshop.inc)
void furrvi_export_tick();
void gs_tick()
{
    if (!g_cfg.additem)
        return;
    try {
        gstudio::g_wait.ran();
        auto& notes = gstudio::g_notes;
        if (!g_cc.open && notes.seen)
            notes.clear();  // shown on the Clothes page while F5 was open
        gstudio::world_tick();
        furrvi_export_tick();
        if(gstudio::browser::b.open){gstudio::browser::tick();return;}
        if (g_cc.open && gstudio::g_open && !notes.empty()) {  // in Custom clothing: its note line (0.41.1: only here)
            gstudio::g_studio.note = notes.text();
            gstudio::g_studio.note_bad = notes.bad();
            notes.clear();
        }
        // Only while F5 is open (Custom clothing open, or its converter working): nothing is read or hashed in plain
        // gameplay. With F5 closed Host::lead() is 0, which the studio would take for a change of lead and cancel the job
        // ("You can keep playing"): a job keeps running while F5 is closed - the reader thread drains its output - and is
        // collected when F5 opens again (on another lead it is cancelled then).
        if (g_cc.open && (gstudio::g_open || gstudio::g_studio.run != mgs::ui::Run::None)) {
            furrvi_finished();  // before the tick starts the next fit
            gstudio::g_studio.tick();
        }
        if (gstudio::g_open) {
            gstudio::wheels();
            gstudio::draw_preview();
        }
    } catch (const std::exception& e) {
        gstudio::contain("tick", e.what());
    } catch (...) {
        gstudio::contain("tick", "unknown");
    }
}
// 0.41.2: plugin.cpp calls this instead of gs_tick while gs_tick cannot run (the game loads or saves, a cutscene, an
// imported character switched in or shown). A Wear then waits; until 0.41.1 without a word. Now the reason is a note
// for the next F5 open and one modmee.log line, once per reason (gstudio::g_wait). Nothing is put on from here.
void gs_wait(const char* why)
{
    if (!g_cfg.additem)
        return;
    try {
        const std::string note = gstudio::g_wait.note(gstudio::g_pending.size(), g_cc.open, why);
        if (note.empty())
            return;
        gstudio::g_notes.add(note, false);
        logf("garment studio: %zu waiting - %s", gstudio::g_pending.size(), why);
    } catch (...) {
    }
}
bool gs_models_back(){
    namespace mb=gstudio::browser;
    auto& b=mb::b;
    if(!b.open){
        // Preserve unfinished fits and conversions. Esc and B go up one
        // level on the import pages that already expose a Back action.
        namespace ui=mgs::ui;
        auto& s=gstudio::g_studio;
        if(g_cc.page!=P_MODELS||!gstudio::g_open||s.run!=ui::Run::None||
           (s.page!=ui::Page::Avatar&&s.page!=ui::Page::Meshes&&s.page!=ui::Page::Browse))return false;
        CcRow back;back.act=ui::Back;
        return gs_press(back,-1);
    }
    if(b.busy){mb::stopJob();return true;}
    // (an imported character opened from the Models home list is a sub-view too: Esc / B closes it)
    if(!b.local&&!b.account&&b.selected<0&&b.slot<0&&!b.choose)return false;
    CcRow r;r.act=mb::Back;r.transaction=mb::rev;
    return mb::press(r,-1);
}
void gs_models_page(CcView& v){
    namespace mb=gstudio::browser;
    namespace ui=mgs::ui;
    auto& s=gstudio::g_studio;
    v.modelShelf=true;v.modelBack=-1;
    const auto unavailable=[&](const char* why){v.modelStatus="UNAVAILABLE";cc_row(v,4,why);};
    if(!g_cfg.additem){unavailable("This build has local model import disabled.");return;}
    if(g_pe.on||g_cc.cmp||g_wear_cross||!gstudio::g_host.lead()){
        unavailable("Open Models on the regular Lucia or Jason in free roam.");return;
    }
    // A pending fit or character conversion owns the only helper. Never replace
    // a draft or cancel a worker merely because the user selected a rail tab.
    if(s.run!=ui::Run::None||s.page!=ui::Page::Home){
        gstudio::g_open=true;
        v.modelStatus=s.run!=ui::Run::None?"WORKING":s.page==ui::Page::Avatar?"FULL CHARACTER":
            s.page==ui::Page::Meshes?"CHOOSE MESHES":s.page==ui::Page::Browse?"LOCAL FILES":"GARMENT STUDIO";
        gs_rows(v,3);
        if(s.page==ui::Page::Avatar||s.page==ui::Page::Meshes||s.page==ui::Page::Browse)
            for(size_t i=0;i<v.rows.size();++i)if(v.rows[i].act==ui::Back)v.modelBack=int(i);
        return;
    }
    auto& state=mb::b;
    if(state.open&&!state.direct){
        if(state.busy){mb::stopJob();unavailable("Returning to Models...");return;}
        mb::reset();
    }
    if(!state.open){
        mb::reset();state.open=state.direct=true;
        state.actor=gstudio::g_host.identity();
        state.configured=gstudio::g_host.app_configured(false);
        if(!s.note.empty()){state.message=s.note;s.note.clear();}
    }
    mb::rows(v);
}
bool gs_model_search(int action){return action==gstudio::browser::Search;}
bool gs_models_open(){return gstudio::browser::b.open;}
void gs_shutdown() { garment_picture::seen_on(); gstudio::stop(true); gstudio::browser::shutdown(); }  // joins the F5 slot-picture worker before unload

// wear_ui.inc: the Clothes page. Closed: one button above the wardrobe. Open: its pages instead of the wardrobe.
bool gs_rows(CcView& v, int page)
{
    if (!g_cfg.additem || page != 3)
        return false;
    if (!gstudio::g_open) {
        cc_row(v, 0, "Custom clothing", mgs::ui::Open, 0, "Import, fit and wear your own garments");
        if (!gstudio::g_notes.empty()) {  // 0.41.2: what the last Wear did, on the page F5 opens on
            cc_row(v, 4, gstudio::g_notes.text());
            gstudio::g_notes.seen = true;
        }
        return false;
    }
    const size_t first = v.rows.size();
    try {
        if(gstudio::browser::b.open && (g_cc.page==P_MODELS)==gstudio::browser::b.direct){
            gstudio::browser::rows(v);return true;
        }
        furrvi_finished();
        gstudio::refresh_wearing();
        const int lead = gstudio::g_host.lead();
        cc_row(v, 2, std::string(g_cc.page==P_MODELS?"MODELS   /   ":"CUSTOM CLOTHING - ") + std::string(lead == 1 ? "JASON" : lead == 2 ? "LUCIA" : "NOT AVAILABLE"));
        if((gstudio::g_studio.page==mgs::ui::Page::Avatar || gstudio::g_studio.page==mgs::ui::Page::Meshes) &&
           gstudio::g_local_avatar && !gstudio::g_studio.inspected.parts.empty()){
            cc_row(v,4,"Source model preview");
            v.rows.back().pic=98;
            v.rows.back().outfitPhoto=gstudio::g_local_avatar;
        }
        gstudio::g_studio.rows([&](const mgs::ui::Row& r) {
            if (r.region_wheel >= 0 && r.region_wheel < 8) {
                auto& c = gstudio::g_wheel[r.region_wheel];
                const uint32_t now = gstudio::g_studio.colour_of(r.region_wheel);
                c.base = int(gstudio::g_studio.file_colour_of(r.region_wheel));
                if (uint32_t(c.rgb) != now)
                    c.read(int(now));
                c.edited = now != uint32_t(c.base);
                c.draw(v, "Region " + std::to_string(r.region_wheel + 1), material_rgb::studioFirst + r.region_wheel);
                return;
            }
            CcRow x;
            x.kind = r.kind, x.text = r.text, x.value = r.value, x.act = r.act, x.arg = r.arg;
            x.frac = r.frac, x.base = r.base, x.changed = r.changed, x.on = r.on, x.pic = r.pic, x.key = r.key;
            v.rows.push_back(x);
        });
        vw_rows(v);  // vise_wardrobe.inc
    } catch (const std::exception& e) {
        v.rows.resize(first);
        gstudio::contain("rows", e.what());
        cc_row(v, 4, gstudio::g_studio.note);
        cc_row(v, 0, "Back to the wardrobe", mgs::ui::Close);
    }
    return true;
}
// creator.inc: a press on one of our rows (true: done)
bool gs_press(const CcRow& r, int chip)
{
    if(g_cfg.additem){
        try { if(gstudio::browser::press(r,chip))return true; }
        catch(const std::exception& e){gstudio::contain("models",e.what());return true;}
    }
    if (!g_cfg.additem || !mgs::ui::ours(r.act))
        return false;
    auto& s = gstudio::g_studio;
    const auto page_before = s.page;
    const bool open_before = gstudio::g_open;
    try {
        if (r.act == mgs::ui::Open) {
            gstudio::g_open = true;
            s.page = mgs::ui::Page::Home;
        } else if (r.act == mgs::ui::Close) {
            if (s.run != mgs::ui::Run::None) {
                g_cc_note = "Wait for the converter or cancel it first.";
                return true;
            }
            gstudio::g_open = false;
        } else {
            if(r.act==mgs::ui::Edit)gstudio::g_local_avatar.reset();
            s.press(r.act, r.arg, chip);
        }
    } catch (const std::exception& e) {
        gstudio::contain("press", e.what());
    }
    if (!s.note.empty())
        g_cc_note = s.note;
    if (s.page != page_before || gstudio::g_open != open_before)
        ++g_cc.top, g_cc.sel = 0;  // (a new page starts at its top)
    return true;
}
// creator.inc cc_set_row: our sliders
bool gs_slide(const CcRow& r, bool have_frac, float frac, int step, bool reset)
{
    if (!g_cfg.additem || r.act != mgs::ui::Slider || !gstudio::g_open)
        return false;
    try {
        gstudio::g_studio.slide(r.arg, have_frac, frac, step, reset);
    } catch (const std::exception& e) {
        gstudio::contain("slider", e.what());
    }
    return true;
}

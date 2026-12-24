// ------------------------------------------------------------------------------------------------
// impex.inc - share characters (owner 12-11: "can you also add import and export of custom NPCs/Moddmee characters?").
//
// Share copies one exported file to the Windows clipboard. Saved names stay in slot comments.
// Copied local files use the same checks as a file selected from Documents.
// Import only adds a local record. Load separately on the indicated lead or a private NPC.
// A file is never trusted: impex_fmt.h reads only the lines the editor writes (numbers, names of people and sliders),
// a piece this game does not have is left out and named in the log, a bad, foreign or newer file is refused with the
// reason on its card. Only regular character files from the selected folder are read (a link out of it is refused: the opened file's
// real path must be in the folder). Everything that goes on still goes through the editor's own checks (adults only,
// the body rules for the other sex: cc_slot_load, pe_put_saved, person_load).
// ------------------------------------------------------------------------------------------------
// (impex_fmt.h, <shlobj.h>, <shellapi.h> and <thread> are included at the top of plugin.cpp: this file sits inside its namespace)
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

std::string ix_u8(const std::wstring& w)
{
    if (w.empty())
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(std::max(n, 0)), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring ix_w(const std::string& s)
{
    const int bytes=static_cast<int>(s.size());
    const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),bytes,nullptr,0);
    if (n<=0) return {};
    std::wstring out(static_cast<size_t>(n),L'\0');
    if (MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),bytes,out.data(),n)!=n) return {};
    return out;
}
#include "sharing_files.inc"
#ifdef MODMEE_SHARING_TEST
// In panel_test only. Never open the system clipboard or real Documents.
std::filesystem::path mockDocs;
HGLOBAL mockClip=nullptr;
bool mockBusy=false;
HRESULT mockFolder(PWSTR* p) {
    if (mockDocs.empty()) return E_FAIL;
    auto n=(mockDocs.native().size()+1)*sizeof(wchar_t);
    *p=static_cast<PWSTR>(CoTaskMemAlloc(n));
    if (!*p) return E_OUTOFMEMORY;
    memcpy(*p,mockDocs.c_str(),n);
    return S_OK;
}
#define SHGetKnownFolderPath(a,b,c,p) mockFolder(p)
#define OpenClipboard(owner) (!mockBusy)
#define GetClipboardData(fmt) (mockClip)
#define CloseClipboard() ((void)0)
#define EmptyClipboard() (mockClip?GlobalFree(mockClip)==nullptr:true)
#define SetClipboardData(fmt,mem) (mockClip=(mem))
#endif
// Documents\Modmee\Characters (made when missing); without a Documents folder: modmee_characters next to the mod
std::filesystem::path ix_dir()
{
    static std::filesystem::path d;
    if (d.empty()) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DONT_VERIFY, nullptr, &p)) && p && *p)
            d = std::filesystem::path(p) / L"Modmee" / L"Characters";
        if (p)
            CoTaskMemFree(p);
        if (d.empty())
            d = g_dir / L"modmee_characters";
        std::error_code ec;
        std::filesystem::create_directories(d, ec);  // (once: the page asks for the folder every frame)
        logf("impex: shared characters live in %ls%s", d.c_str(), ec ? " (could not be made)" : "");
    }
    return d;
}
std::string ix_dir_text()
{
    static std::string t;
    if (t.empty())
        t = ix_u8(ix_dir().wstring());
    return t;
}
#include "impex_known.h"
// r301: a piece this game has - the built-in tables (impex_known.h: catalog, all people's pieces, the game's piece
// tables; a child's piece never), then what the game has loaded (its places, the catalog kits' parts, the people's
// pieces on offer), then the game itself: the piece put into an empty test outfit (taken = the game has it). The test is
// made once per piece (kept), at most g_ix_probe_left new tests per file read (a file of thousands of made-up pieces
// cannot hold the frame); none left, or no free outfit just now: left out like an unknown piece (named in the log).
std::unordered_map<uint32_t, bool> g_ix_probe;
int g_ix_probe_left = 64, g_ix_probe_asked = 0;
bool ix_known(uint32_t h)
{
    const int t = ix_table_piece(h);
    if (t < 0)
        return false;
    if (t > 0 || h == WD_LUCIA_HAIR || wd_find(h) || wd_slot(h) || wd_extra(h) || g_wd_item_piece.count(h))
        return true;
    if (const auto it = g_ix_probe.find(h); it != g_ix_probe.end())
        return it->second;
    if (g_ix_probe_left <= 0 || g_ix_probe.size() >= 8192)
        return false;
    const uint32_t c = coll_new();
    if (!coll_valid(c))
        return false;
    --g_ix_probe_left, ++g_ix_probe_asked;
    const bool ok = coll_insert(c, h, WD_BASE) || coll_insert(c, h, 0);
    coll_release(c);
    g_ix_probe[h] = ok;
    return ok;
}
std::string ix_piece_name(uint32_t h)
{
    if (const wd::Piece* p = wd_find(h))
        return wd_label(*p);
    if (const WdExtra* x = wd_extra(h))
        return x->label;
    return {};
}
std::vector<std::string> ix_lines_of(const std::filesystem::path& f)  // a file of the editor's: its lines, without comments
{
    std::vector<std::string> v;
    if (FILE* fp = _wfopen(f.c_str(), L"rb")) {
        char line[ix::MAX_WEAR_LINE + 32];
        while (fgets(line, sizeof line, fp) && v.size() < 6000) {
            std::string l = ix::trim(line);
            if (!strchr(line,'\n') && !feof(fp)) { fclose(fp); return {}; }
            if (l.empty() || (l[0] == '#' && l.rfind("# history ",0) != 0))
                continue;
            if (l == "look *mandy")  // a character saved by a version before 0.22.5
                l = "look cs_mandy";
            v.push_back(std::move(l));
        }
        if (ferror(fp) || !feof(fp)) v.clear();
        fclose(fp);
    }
    return ix::sharing_rows(v);
}
// the names of the pieces in the wardrobe lines (so a game without one of them can say which)
std::map<uint32_t, std::string> ix_names_of(const std::vector<std::string>& body)
{
    std::map<uint32_t, std::string> names;
    for (const std::string& l : body) {
        const char* p = l.c_str();
        if (*p == 'x')
            ++p;
        if (strncmp(p, "wear", 4))
            continue;
        p = strchr(p, ' ');
        if (!p)
            continue;
        char* e = nullptr;
        strtol(p, &e, 10);
        for (p = e; p && *p;) {
            while (*p == ' ')
                ++p;
            const unsigned long h = strtoul(p, &e, 16);
            if (e == p)
                break;
            p = e;
            if (*p == ':')
                strtoul(p + 1, &e, 16), p = e;
            if (h && !names.count(static_cast<uint32_t>(h)))
                if (std::string n = ix_piece_name(static_cast<uint32_t>(h)); !n.empty())
                    names[static_cast<uint32_t>(h)] = n;
        }
    }
    return names;
}
// one new file in the folder: <name>.txt, or <name> (2).txt ... when taken; written whole, then put in place
namespace sharing {void exportError();}
bool ix_write_new(const ix::Head& h, const std::vector<std::string>& body, const std::vector<std::string>& rec, const std::string& prefix, std::filesystem::path& out)
{
    std::string text = ix::write(h, body, ix_names_of(body), rec), crlf;
    crlf.reserve(text.size() + body.size() + 16);
    for (char c : text)
        crlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
    ix::File checked;
    if (body.empty() || !ix::parse(crlf,checked,[](uint32_t){return true;}) || checked.dropped || checked.body.size()!=body.size()) {
        g_cc_note="Unsupported character settings. Local save kept. "+checked.why;
        logf("impex: declined incomplete export (%zu lines, %d dropped): %s",body.size(),checked.dropped,checked.why.c_str());
        return false;
    }
    if (sharing::exportFile(ix_dir(),ix_w(ix::clean_name(prefix+h.name)),L".txt",crlf,out)) return true;
    sharing::exportError();
    return false;
}
namespace sharing {
void exportError()
{
    g_cc_note="Share failed. Local save kept. Check free space and write access: "+ix_dir_text()+" or "+ix_u8(alternate().wstring());
}
}
// what a person is to the cards: 1 a woman, 2 a man, 0 not known
int ix_sex_of_model(uint64_t m)
{
    const auto& hashes = cc_people_hashes();
    for (size_t i = 0; i < g_people.size() && i < hashes.size(); ++i)
        if (hashes[i] == m)
            return cc_sex(g_people[i].first, cc_tag(g_people[i].first));
    return 0;
}
std::string ix_name_of_model(uint64_t m)  // the people list's key of a model ("" not on it)
{
    const auto& hashes = cc_people_hashes();
    for (size_t i = 0; i < g_people.size() && i < hashes.size(); ++i)
        if (hashes[i] == m)
            return g_people[i].first;
    return {};
}

// ---- Export
std::filesystem::path g_ix_last;
bool ix_copy_file(const std::filesystem::path& path)
{
    // CF_HDROP carries a file, so paste sends an attachment rather than a local path.
#ifndef MODMEE_SHARING_TEST
    HWND owner = GetForegroundWindow();
    DWORD pid=0;
    if (!owner || !GetWindowThreadProcessId(owner,&pid) || pid!=GetCurrentProcessId()) return false;
#endif
    const auto& file=path.native();
    const size_t bytes=(file.size()+1)*sizeof(wchar_t);
    HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(DROPFILES)+bytes+sizeof(wchar_t));
    if (!mem) return false;
    auto* data=static_cast<DROPFILES*>(GlobalLock(mem));
    if (!data) { GlobalFree(mem); return false; }
    data->pFiles=sizeof(DROPFILES);
    data->fWide=TRUE;
    memcpy(data+1,file.c_str(),bytes);
    GlobalUnlock(mem);
    bool ok=false;
    if (OpenClipboard(owner)) {
        ok=EmptyClipboard() && SetClipboardData(CF_HDROP,mem);
        CloseClipboard();
    }
    if (!ok) GlobalFree(mem);
    return ok;
}
void ix_shared(const std::filesystem::path& path)
{
    g_ix_last=path;
    const bool ok=ix_copy_file(path);
    g_cc_note=std::string(ok?"Copied file. ":"File saved. Clipboard busy. Use Show last export. ")+
        (path.parent_path()==sharing::alternate()?"Documents unavailable. Local export: ":"Export: ")+ix_u8(path.wstring());
}
bool ix_export_slot(int n, std::filesystem::path* out_path = nullptr, const std::string& prefix = {})
{
    const std::filesystem::path src = cc_slot_file(n);
    std::error_code ec;
    if (!std::filesystem::exists(src, ec)) {
        g_cc_note = "Character " + std::to_string(n) + " is gone.";
        return false;
    }
    modmee::Document profile;
    if (!profile.read(_wfopen(src.c_str(),L"rb"),WD_N)) {
        g_cc_note="Cannot export an incomplete character.";
        return false;
    }
    for (auto& row:profile.lines) if (row=="look *mandy") row="look cs_mandy";
    for (const auto& note:profile.comments)
        if (note.starts_with("# history ")) profile.lines.push_back(note);
    const auto body=ix::sharing_rows(profile.lines);
    if (g_people.empty())
        people_load();
    std::string look, label, custom;
    for (const std::string& l : body)
        if (l.rfind("look ", 0) == 0)
            look = ix::trim(l.substr(5));
    cc_slots_scan();
    for (const CcSlot& s : g_cc_slots)
        if (s.n == n)
            label = s.label, custom = s.custom;
    const bool jason = g_cc_who == PERSCHAR_JASON;
    ix::Head h;
    h.version = ix::VERSION;
    h.kind = "saved";
    h.who = jason ? "jason" : "lucia";
    h.model = !look.empty() && look != "?" ? vise::game::model_hash64(look.c_str()) : 0;
    int sex = h.model ? ix_sex_of_model(h.model) : 0;
    if (!sex)
        sex = jason ? 2 : 1;
    h.sex = sex == 2 ? "male" : "female";
    h.name = ix::export_title(custom,jason,n,label);
    // Copy face: the record of each copied face's person (their pieces and size, no body controls) goes with the file,
    // so a PC that never read them can run the same adults-only check on import (ix_face_recs) - else the face stays out
    std::vector<std::string> rec;
    for (int x = 0; x < 2; ++x)
        if (const uint64_t fm = ix::copyface_model(body, x == 1)) {
            PersonRead r;
            std::string why;
            if (std::any_of(rec.begin(), rec.end(), [&](const std::string& l) { return l.rfind("person " + ix::hex64(fm), 0) == 0; }))
                continue;
            if (!person_load(fm, r, &why) || rec.size() + r.items.size() + 1 > 590) {
                logf("impex: character %d - the record of its copied face's person %016llx is not sent (%s): a PC that never read them gets the character without that face",
                     n, static_cast<unsigned long long>(fm), why.empty() ? "missing or too long" : why.c_str());
                continue;
            }
            char b[96];
            snprintf(b, sizeof b, "person %016llx %.6f %.6f", static_cast<unsigned long long>(r.model), r.stature, r.frame);
            rec.push_back(b);
            for (const auto& i : r.items)
                snprintf(b, sizeof b, "item %08x %08x", i.h, i.v), rec.push_back(b);
        }
    std::filesystem::path out;
    if (!ix_write_new(h, body, rec, prefix, out)) {
        logf("impex: export of character %d failed (folder %ls)", n, ix_dir().c_str());
        return false;
    }
    if (out_path)
        *out_path = out;
    if (!out_path) ix_shared(out);
    logf("impex: %s's character %d exported to %ls (%zu lines, look '%s')", jason ? "Jason" : "Lucia", n, out.c_str(), body.size(), look.c_str());
    return true;
}
// a person of the world as saved (modmee_npc_<model>.txt), with the record of the person whose look they wear
bool ix_export_person(uint64_t model, std::filesystem::path* out_path = nullptr, const std::string& prefix = {})
{
    const std::filesystem::path src = npc_file(model);
    std::error_code ec;
    if (!model || !std::filesystem::exists(src, ec)) {
        g_cc_note = "Export uses an applied NPC record. Save as a character for a private copy.";
        return false;
    }
    const std::vector<std::string> body = ix_lines_of(src);
    std::string label;
    unsigned long long look = 0;
    for (const std::string& l : body) {
        if (l.rfind("label ", 0) == 0)
            label = ix::trim(l.substr(6));
        else
            sscanf(l.c_str(), "look %llx", &look);
    }
    std::vector<std::string> rec;
    if (look) {
        PersonRead r;
        std::string why;
        if (person_load(look, r, &why)) {
            char b[96];
            snprintf(b, sizeof b, "person %016llx %.6f %.6f", static_cast<unsigned long long>(r.model), r.stature, r.frame);
            rec.push_back(b);
            for (const auto& i : r.items)
                snprintf(b, sizeof b, "item %08x %08x", i.h, i.v), rec.push_back(b);
            for (const auto& [id, v] : r.dofs)
                snprintf(b, sizeof b, "dof %08x %.6f", id, v), rec.push_back(b);
            if (r.sure)
                rec.push_back("sure 1");
        } else
            logf("impex: export of model %016llx - the record of the look's person %016llx is not there (%s): a game that never read them gets the body only",
                 static_cast<unsigned long long>(model), look, why.empty() ? "missing" : why.c_str());
    }
    if (g_people.empty())
        people_load();
    ix::Head h;
    h.version = ix::VERSION;
    h.kind = "person";
    const int sex = g_pe.on && g_pe.model == model && g_pe.sex ? g_pe.sex : ix_sex_of_model(model);
    h.sex = sex == 2 ? "male" : sex == 1 ? "female" : "";
    h.name = label.empty() ? "A person" : label;
    h.model = model;
    std::filesystem::path out;
    if (!ix_write_new(h, body, rec, prefix, out)) {
        logf("impex: export of model %016llx failed (folder %ls)", static_cast<unsigned long long>(model), ix_dir().c_str());
        return false;
    }
    if (out_path)
        *out_path = out;
    if (!out_path) ix_shared(out);
    logf("impex: person %s (model %016llx) exported to %ls (%zu lines, look %016llx, %zu record lines)", h.name.c_str(), static_cast<unsigned long long>(model), out.c_str(),
         body.size(), look, rec.size());
    return true;
}

// ---- The folder's files
struct IxCard {
    std::wstring file;
    uint64_t size = 0, mtime = 0;
    bool ok = false;
    ix::Head h;
    std::string why;
};
std::vector<IxCard> g_ix_cards;
double g_ix_cards_at = -1e9;
std::string g_ix_folder_bad;  // the folder itself is a link: nothing is read
// the real path of an open file or folder (links resolved), lower case
std::wstring ix_final(HANDLE h)
{
    wchar_t b[1024];
    const DWORD n = GetFinalPathNameByHandleW(h, b, 1024, FILE_NAME_NORMALIZED);
    if (!n || n >= 1024)
        return {};
    std::wstring s(b, n);
    for (wchar_t& c : s)
        c = static_cast<wchar_t>(towlower(c));
    return s;
}
// a file of the folder, read whole: only a regular file whose real path is in the folder, 512 KB at most
bool ix_read(const std::wstring& name, std::string& text, std::string& why, const std::filesystem::path& dir = ix_dir())
{
    if (name.empty() || name.find_first_of(L"\\/:") != std::wstring::npos || name == L"." || name == L"..")
        return why = "not a file of the folder", false;
    const HANDLE hd = CreateFileW(dir.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (hd == INVALID_HANDLE_VALUE)
        return why = "the folder cannot be opened", false;
    const std::wstring real_dir = ix_final(hd);
    CloseHandle(hd);
    const HANDLE h = CreateFileW((dir / name).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return why = "cannot be opened", false;
    bool ok = false;
    BY_HANDLE_FILE_INFORMATION fi{};
    const std::wstring real = ix_final(h);
    const size_t cut = real.find_last_of(L'\\');
    if (real_dir.empty() || cut == std::wstring::npos || real.substr(0, cut) != real_dir)
        why = "a link to a file outside the folder - not read";
    else if (!GetFileInformationByHandle(h, &fi) || (fi.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))
        why = "not a file";
    else if (fi.nFileSizeHigh || fi.nFileSizeLow > ix::MAX_BYTES)
        why = "too big to be a character file";
    else {
        text.assign(fi.nFileSizeLow, '\0');
        DWORD got = 0;
        ok = fi.nFileSizeLow == 0 || (ReadFile(h, text.data(), fi.nFileSizeLow, &got, nullptr) && got == fi.nFileSizeLow);
        if (!ok)
            why = "could not be read";
    }
    CloseHandle(h);
    return ok;
}
bool ix_load(const std::wstring& name, ix::File& f, std::string& why)
{
    std::string text;
    if (!ix_read(name, text, why))
        return false;
    g_ix_probe_left = 64, g_ix_probe_asked = 0;
    if (!ix::parse(text, f, ix_known))
        return why = f.why, false;
    if (g_ix_probe_asked)
        logf("impex: %ls - %d piece%s in no table asked of the game (%zu known that way so far)", name.c_str(), g_ix_probe_asked, g_ix_probe_asked == 1 ? "" : "s",
             static_cast<size_t>(std::count_if(g_ix_probe.begin(), g_ix_probe.end(), [](const auto& e) { return e.second; })));
    return true;
}
void ix_scan()
{
    g_ix_cards_at = g_now;
    const std::filesystem::path dir = ix_dir();
    {
        std::error_code ec;  // (removed while the game runs: made again)
        if (!std::filesystem::exists(dir, ec))
            std::filesystem::create_directories(dir, ec);
    }
    g_ix_folder_bad.clear();
    const DWORD da = GetFileAttributesW(dir.c_str());
    if (da != INVALID_FILE_ATTRIBUTES && (da & FILE_ATTRIBUTE_REPARSE_POINT)) {
        WIN32_FIND_DATAW fd{};  // (a cloud folder is fine; a link or junction to somewhere else is not)
        const HANDLE fh = FindFirstFileW(dir.c_str(), &fd);
        if (fh != INVALID_HANDLE_VALUE) {
            FindClose(fh);
            if (fd.dwReserved0 == IO_REPARSE_TAG_SYMLINK || fd.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT)
                g_ix_folder_bad = "The Characters folder is a link to somewhere else: Modmee reads only a real folder there.";
        }
    }
    std::vector<IxCard> now;
    if (g_ix_folder_bad.empty()) {
        std::error_code ec;
        for (auto it = std::filesystem::directory_iterator(dir, ec); !ec && it != std::filesystem::directory_iterator() && now.size() < 200; it.increment(ec)) {
            const std::wstring name = it->path().filename().wstring();
            std::wstring ext = it->path().extension().wstring();
            for (wchar_t& c : ext)
                c = static_cast<wchar_t>(towlower(c));
            std::error_code e2;
            if (ext != L".txt" || it->is_directory(e2))
                continue;
            IxCard c;
            c.file = name;
            c.size = it->file_size(e2);
            c.mtime = static_cast<uint64_t>(it->last_write_time(e2).time_since_epoch().count());
            const IxCard* was = nullptr;
            for (const IxCard& o : g_ix_cards)
                if (o.file == name && o.size == c.size && o.mtime == c.mtime)
                    was = &o;
            if (was)
                c = *was;
            else {
                ix::File f;
                c.ok = ix_load(name, f, c.why);
                c.h = f.h;
                if (c.why.size() > 70)
                    c.why.resize(70);
            }
            now.push_back(std::move(c));
        }
    }
    std::sort(now.begin(), now.end(), [](const IxCard& a, const IxCard& b) { return a.file < b.file; });
    g_ix_cards = std::move(now);
}

// ---- Import
void ix_log_read(const std::wstring& name, const ix::File& f)
{
    if (f.skipped.empty() && !f.dropped)
        return;
    std::string list;
    for (size_t i = 0; i < f.skipped.size() && i < 20; ++i)
        list += (i ? ", " : "") + f.skipped[i];
    if (f.skipped.size() > 20)
        list += " and " + std::to_string(f.skipped.size() - 20) + " more";
    logf("impex: %ls - %zu piece%s this game does not have left out%s%s; %d line%s not read (not what the editor writes, or nothing left of them)", name.c_str(),
         f.skipped.size(), f.skipped.size() == 1 ? "" : "s", f.skipped.empty() ? "" : ": ", list.c_str(), f.dropped, f.dropped == 1 ? "" : "s");
}
std::string ix_read_note(const ix::File& f)
{
    if (f.skipped.empty())
        return {};
    return " " + std::to_string(f.skipped.size()) + " piece" + (f.skipped.size() == 1 ? "" : "s") + " this game does not have " +
           (f.skipped.size() == 1 ? "was" : "were") + " left out (named in modmee.log).";
}
// a saved character's lines as the one in the editor keeps them: a file made for the other one (Jason's for Lucia and
// back) has its two wardrobes the other way round (wear: their own body's set, xwear: the other sex's)
std::vector<std::string> ix_saved_lines(const ix::File& f, bool for_jason)
{
    return ix::saved_rows(f,for_jason);
}
bool ix_put_file(const std::filesystem::path& to, const std::string& comment, const std::vector<std::string>& lines, bool replace)
{
    std::string bytes="# "+ix::display_name(comment,200)+"\n"+modmee::Document::header+"\n";
    bool sizeFound=false;
    for (const auto& row:lines) {
        if (row.starts_with("size ")) sizeFound=true;
        bytes+=row+"\n";
    }
    if (!sizeFound) bytes+="size 0.0000\n";
    bytes+=modmee::Document::trailer;
    bytes+="\n";
    modmee::Document staged;
    if (!staged.parse(bytes,WD_N)) return false;
    if (!replace) return sharing::writeNew(to,bytes);
    auto tmp=to;
    tmp+="."+std::to_string(GetTickCount64())+".stage";
    if (!sharing::writeNew(tmp,bytes)) return false;
    if (MoveFileExW(tmp.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        return sharing::identical(to,bytes);
    DeleteFileW(tmp.c_str());
    return false;
}
bool ix_rename(int n, const std::string& value)
{
    const auto name=ix::display_name(value);
    if (name.empty()) { g_cc_note="Type a name or press Esc to cancel."; return false; }
    if (g_slot_edit.who!=g_cc_who || n!=g_slot_edit.n) return false;
    if (n==-1) return sharing::rename(name);
    if (n<1 || n>40 || g_pe.on || !sharing::backup(cc_slot_file(n),g_cc_who)) return false;
    const auto file=cc_slot_file(n);
    modmee::Document profile;
    if (!profile.read(_wfopen(file.c_str(),L"rb"),WD_N)) {
        g_cc_note="Cannot rename an incomplete character.";
        return false;
    }
    for (const auto& note:profile.comments)
        if (ix::saved_name(note).empty()) profile.lines.push_back(note);
    if (!ix_put_file(file,"name "+name,profile.lines,true)) {
        g_cc_note="Could not rename. The original file is unchanged.";
        return false;
    }
    cc_slots_scan();
    g_pe_slots_at=-1e9;
    g_focus_slot=n;
    if (!sharing::backup(file,g_cc_who)) { g_cc_note="Name saved. New backup failed. Previous copy kept."; return true; }
    g_cc_note="Saved as " + name + ". Choose Share to copy the file.";
    return true;
}
void ix_share(int n)
{
    if (g_cc.page!=P_SAVED || g_pe.on || n<1 || n>40) return;
    if (ix_export_slot(n)) {
        g_focus_slot=n;
        g_ix_cards_at=-1e9;
    }
}
// Always route a saved file to its declared lead, even from an NPC preview.
int ix_add_slot(const ix::File& f)
{
    const bool jason=f.h.who=="jason";
    const auto who=jason?PERSCHAR_JASON:PERSCHAR_LUCIA;
    std::error_code ec;
    std::filesystem::create_directories(sharing::home(),ec);
    int n=1;
    while (!ec && n<=40 && std::filesystem::exists(sharing::slot(who,n),ec)) ++n;
    if (n>40) {
        g_cc_note=sharing::target(who)+" has 40 saved characters. Free a slot and retry. Nothing replaced.";
        return 0;
    }
    const auto path=sharing::slot(who,n);
    if (ec || !ix_put_file(path,"Imported saved character",ix_saved_lines(f,jason),false)) {
        g_cc_note="Import failed. Check free space and write access to modmee_saved.";
        return 0;
    }
    const uint32_t key=tb_slot_key(jason,n);
    if (!g_su_thumb_dir.empty()) DeleteFileW(tb_path(SU_TB_PORTRAIT,key).c_str());
    tb_set_have(SU_TB_PORTRAIT,key,2);
    g_cc_slots_at=g_pe_slots_at=-1e9;
    if (who==g_cc_who && !g_pe.on) { cc_slots_scan(); g_focus_slot=n; }
    return n;
}
// the record of the person whose look a person wears: the game's own if it has one, else the file's - written only to
// be read back through the same adults-only check as every record (and removed again when that refuses it)
bool ix_rec_ensure(const ix::File& f, uint64_t look, std::string& why)
{
    if (!look)
        return true;
    if (model_child(look))
        return why = "adults only", false;
    PersonRead r;
    if (person_known(look))
        return person_load(look, r, &why);
    bool mine = true;  // (a file can hold more than one person's record - a saved character with copied faces: each
                       // person line starts that person's lines)
    for (const std::string& l : f.rec) {
        unsigned a = 0, b = 0;
        unsigned long long m = 0;
        float x = 0, y = 0;
        if (sscanf(l.c_str(), "person %llx %f %f", &m, &x, &y) == 3) {
            mine = m == look;
            if (mine)
                r.model = m, r.stature = x, r.frame = y;
        } else if (!mine)
            continue;
        else if (sscanf(l.c_str(), "item %x %x", &a, &b) == 2 && r.items.size() < 400)
            r.items.push_back({a, b});
        else if (sscanf(l.c_str(), "dof %x %f", &a, &x) == 2 && std::isfinite(x) && r.dofs.size() < 2000)
            r.dofs.emplace_back(a, x);
        else if (l == "sure 1")
            r.sure = true;
    }
    if (r.model != look || r.items.size() < 3 || !std::isfinite(r.stature) || !std::isfinite(r.frame))
        return why = "the file has no record of the person whose look they wear", false;
    person_save(r);
    PersonRead chk;
    if (!person_load(look, chk, &why)) {
        DeleteFileW(person_file(look).c_str());
        return false;
    }
    logf("impex: the record of model %016llx came with the file (adult check passed)", static_cast<unsigned long long>(look));
    return true;
}
// Copy face: a shared saved character's copied faces, checked as every face is - the person's record on this PC, or the
// one the file brings, through the adults-only check (ix_rec_ensure). A face that does not pass is taken off the
// character (its face shape from before the copy back, with head_bones its head size, ear and teeth sliders too) and
// said so; the rest of the character still comes in.
std::string ix_face_recs(ix::File& f)
{
    int bad = 0;
    std::string why_all;
    for (int x = 0; x < 2; ++x) {
        const uint64_t m = ix::copyface_model(f.body, x == 1);
        if (!m)
            continue;
        std::string why;
        if (ix_rec_ensure(f, m, why)) {
            fc_checked_forget(m);  // (checked again, with the record now here, when it goes on)
            continue;
        }
        bad |= 1 << x;
        why_all = why.empty() ? "no record of that person" : why;
        logf("impex: the copied face (model %016llx%s) is left out - %s", static_cast<unsigned long long>(m), x ? ", other body's set" : "", why_all.c_str());
    }
    if (!bad || !ix::strip_copyface(f.body, bad, [](const std::string& k) { return facecopy::face_key(k.c_str()); },
                                     [](const std::string& k) { return facecopy::head_key(k.c_str()); }))
        return {};
    return " Its copied face was left out (" + why_all + "): it keeps its own face.";
}
// either kind onto the person in the editor, through the saved characters' own way (pe_put_saved)
void ix_put_on_person(const ix::File& f, const std::wstring& name)
{
    std::vector<std::string> lines;
    uint32_t who = 0;
    std::string look;
    if (f.h.kind == "saved") {
        lines = f.body;  // (pe_put_saved takes the right wardrobe by the 'who' below)
        who = f.h.who == "jason" ? PERSCHAR_JASON : PERSCHAR_LUCIA;
        for (const std::string& l : lines)
            if (l.rfind("look ", 0) == 0)
                look = l.substr(5);
    } else {
        unsigned long long lm = 0;
        for (const std::string& l : f.body)
            sscanf(l.c_str(), "look %llx", &lm);
        std::string why;
        if (lm && !ix_rec_ensure(f, lm, why)) {
            logf("impex: %ls - the look they wore is left out (%s)", name.c_str(), why.c_str());
            lm = 0;
        }
        look = ix_name_of_model(lm ? lm : f.h.model);
        if (!look.empty())
            lines.push_back("look " + look);
        for (const std::string& l : f.body) {
            unsigned id = 0;
            float v = 0;
            if (sscanf(l.c_str(), "ctl %x %f", &id, &v) == 2) {
                char b[40];
                snprintf(b, sizeof b, "c %08x %.6f", id, v);
                lines.push_back(b);
            } else if (l.rfind("size ", 0) == 0 || l.rfind("skin ", 0) == 0 || l.rfind("wear", 0) == 0)
                lines.push_back(l);
        }
        who = f.h.sex == "male" ? PERSCHAR_JASON : f.h.sex == "female" ? PERSCHAR_LUCIA : 0;
    }
    const auto tmp=sharing::home()/("preview-"+std::to_string(GetTickCount64())+".tmp");
    if (!ix_put_file(tmp, "Modmee: a shared character being put on", lines, false)) {
        g_cc_note = "The character could not be read in: nothing changed.";
        return;
    }
    PeSlot ps;
    ps.file = tmp, ps.label = f.h.name, ps.look = look, ps.who = who;
    g_pe_slots.push_back(ps);
    const std::string before = g_cc_note;
    pe_put_saved(static_cast<int>(g_pe_slots.size()) - 1);
    g_pe_slots.erase(std::remove_if(g_pe_slots.begin(), g_pe_slots.end(), [&](const PeSlot& x) { return x.file == tmp; }), g_pe_slots.end());
    DeleteFileW(tmp.c_str());
    if (g_cc_note != before)
        g_cc_note += ix_read_note(f);
    logf("impex: %ls (%s) put on %s", name.c_str(), f.h.kind.c_str(), g_pe.label.c_str());
}
#include "sharing.inc"
namespace sharing {
void importBytes(const std::string& bytes,const Path& path)
{
    if (!g_wd_slots_done) { g_cc_note="Wardrobe still loading. Retry Import shortly."; return; }
    if (bytes.starts_with("modmee outfit")) {
        g_cc_note="Outfit preset. Use F5 > Outfits for saved outfits. Import expects a character file.";
        return;
    }
    if (bytes.starts_with("MM")) {
        Draft d;
        if (!Draft::decode(bytes,d)) { g_cc_note="Damaged or unsupported NPC. Check version and adult eligibility."; return; }
        if (save(d,false)) g_cc_note="Imported NPC "+d.name+". Enter loads a partial private preview. World unchanged.";
        return;
    }
    ix::File f;
    g_ix_probe_left=64;
    g_ix_probe_asked=0;
    if (!ix::parse(bytes,f,[](uint32_t){return true;}) || f.body.empty()) {
        g_cc_note="Cannot import character. "+(f.why.empty()?"No usable data.":f.why);
        return;
    }
    if (f.h.kind=="saved") {
        // The legacy parser defaults an absent owner to Lucia. Never let
        // an explicit unknown or contradictory target silently select her.
        std::istringstream header(bytes);
        std::string row;
        while (std::getline(header,row)) {
            row=ix::trim(row);
            if (row=="---") break;
            if (row.starts_with("who ") && ix::trim(row.substr(4))!=f.h.who) {
                g_cc_note="Unknown or conflicting target. Ask for a Lucia or Jason export.";
                return;
            }
        }
        ix::File checked;
        if (!ix::parse(bytes,checked,ix_known) || checked.body.empty()) {
            g_cc_note="No available character data. Check missing content."; return;
        }
        f=std::move(checked);
    }
    ix_log_read(path.filename().wstring(),f);
    const auto partial=(f.dropped||!f.skipped.empty())?" Partial: "+std::to_string(f.dropped)+" skipped rows."+ix_read_note(f):std::string{};
    if (f.h.kind=="person") {
        if (bytes.find("\nvariant ")!=bytes.npos || bytes.find("\nnv ")!=bytes.npos) {
            Draft d;
            if (!legacyDraft(bytes,f,d)) { g_cc_note="Invalid NPC snapshot. Import stopped to preserve variant identity."; return; }
            if (save(d,false)) g_cc_note="Imported original and edits. Enter loads a partial private preview.";
            return;
        }
        if (!variants::allowed(f.h.model) || f.body.size()<2 ||
            !keep(recovery(),"legacy-",bytes,".txt") || !keep(library(),"legacy-",bytes,".txt",&focus)) {
            g_cc_note="Cannot import legacy NPC. Check file, adult eligibility and local storage."; return;
        }
        history=false;
        g_cc_note="Imported legacy NPC. Enter loads a partial private preview."+partial;
        return;
    }
    const auto face=ix_face_recs(f);
    if (int n=ix_add_slot(f)) {
        auto who=f.h.who=="jason"?PERSCHAR_JASON:PERSCHAR_LUCIA;
        const bool backed=backup(slot(who,n),who);
        g_cc_note=std::string(backed?"":"Backup failed. ")+"Imported "+f.h.name+" to "+target(who)+" slot "+std::to_string(n)+
            ". Select "+target(who)+" > Saved characters > All > Enter to load."+partial+face;
    }
}
}
void ix_import(int idx,const std::string& text)
{
    if (idx<0 || size_t(idx)>=g_ix_cards.size()) return;
    const auto& c=g_ix_cards[idx];
    std::string bytes,why;
    if (!c.ok || c.h.name!=text || !ix_read(c.file,bytes,why)) {
        g_cc_note="Cannot import. Refresh the shared file. "+(why.empty()?c.why:why);
        g_ix_cards_at=-1e9;
        return;
    }
    sharing::importBytes(bytes,ix_dir()/c.file);
}
void ix_paste()
{
    if (g_cc.page!=P_SAVED) return;
    if (!g_wd_slots_done) { g_cc_note="Reading the wardrobe. Try importing again in a moment."; return; }
    wchar_t buffer[1024]={};
    UINT len=0;
    if (OpenClipboard(nullptr)) {
        HDROP drop=static_cast<HDROP>(GetClipboardData(CF_HDROP));
        if (drop && DragQueryFileW(drop,0xFFFFFFFFu,nullptr,0)==1) {
            len=DragQueryFileW(drop,0,nullptr,0);
            if (len && len<std::size(buffer)) len=DragQueryFileW(drop,0,buffer,static_cast<UINT>(std::size(buffer)));
        }
        CloseClipboard();
    }
    const std::filesystem::path file(buffer);
    if (!len || len>=std::size(buffer) || !file.is_absolute() || file.root_name().native().size()!=2 ||
        (_wcsicmp(file.extension().c_str(),L".txt") && _wcsicmp(file.extension().c_str(),L".mmnpc") &&
         _wcsicmp(file.extension().c_str(),L".mmchar")) || GetDriveTypeW(file.root_path().c_str())!=DRIVE_FIXED) {
        g_cc_note="Copy one local .txt, .mmnpc or .mmchar file in Explorer, then Ctrl+V.";
        return;
    }
    std::string text,why;
    if (!ix_read(file.filename().wstring(),text,why,file.parent_path())) {
        g_cc_note="Cannot read copied file: "+why; return;
    }
    sharing::importBytes(text,file);
}
void ix_open_folder(bool reveal=false)
{
    const std::wstring d = ix_dir().wstring();
    if (reveal && !g_ix_last.empty()) {
        const std::wstring args=L"/select,\""+g_ix_last.wstring()+L"\"";
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",L"explorer.exe",args.c_str(),nullptr,SW_SHOWNORMAL))>32) {
            g_cc_note="File selected in Explorer. Drag it into chat.";
            return;
        }
    }
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",d.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
        g_cc_note="Cannot open shared folder. Use Ctrl+V to import a local file. "+ix_u8(d);
    else g_cc_note="Shared folder: "+ix_u8(d);
}

// ---- The page's rows (the 'Saved characters' page of Lucia, Jason or a person) and its presses
void ix_rows(CcView& v)
{
    if (g_now - g_ix_cards_at > 3.0)
        ix_scan();
    cc_row(v, 2, "Shared characters");
    if (!g_ix_folder_bad.empty()) {
        cc_row(v, 4, g_ix_folder_bad);
        return;
    }

    if (!g_ix_last.empty()) cc_row(v,0,"Open shared folder",A_IX_OPEN,0,ix_dir_text());
    cc_row(v, 4, "Enter imports a local copy. Select the saved copy separately to load.");
    for (size_t i = 0; i < g_ix_cards.size(); ++i) {
        const IxCard& c = g_ix_cards[i];
        std::string what;
        if (!c.ok)
            what = "not readable: " + c.why;
        else if (c.h.kind == "person")
            what = std::string("person of the world") + (c.h.sex == "female" ? ", a woman" : c.h.sex == "male" ? ", a man" : "");
        else
            what = std::string(c.h.who == "jason" ? "Jason's" : "Lucia's") + " character" + (c.h.sex == "female" ? ", a woman" : c.h.sex == "male" ? ", a man" : "");
        cc_row(v, 6, c.ok ? c.h.name : ix_u8(c.file), A_IX_FILE, static_cast<int>(i), what);
    }
    if (g_ix_cards.empty())
        cc_row(v, 4, "No shared characters in the folder yet.");
}
bool ix_press(const CcRow& r, int chip)
{
    if (sharing::press(r,chip)) return true;
    if (r.act==A_SLOT && r.transaction && r.transaction!=g_cc_who) {
        g_cc_note="Target changed. Reselect the saved character."; return true;
    }
    switch (r.act) {
    case A_IX_PASTE: ix_paste(); return true;
    case A_IX_REVEAL: ix_open_folder(true); return true;
    case A_IX_EXPORT: return true;
    case A_IX_OPEN:
        ix_open_folder();
        return true;
    case A_IX_FILE:
        ix_import(r.arg, r.text);
        return true;
    case A_SLOT:
        if (r.shareable && g_cc.page == P_SAVED && !g_pe.on) {
            if (chip == 101) { cc_start_name(r.arg); return true; }
            if (chip == 102) { ix_share(r.arg); return true; }
        }
        return false;
    default:
        return false;
    }
}


#ifdef MODMEE_SHARING_TEST
#undef SHGetKnownFolderPath
#undef OpenClipboard
#undef GetClipboardData
#undef CloseClipboard
#undef EmptyClipboard
#undef SetClipboardData
#endif

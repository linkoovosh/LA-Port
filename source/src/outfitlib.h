// outfitlib.h - Modmee's OWN outfit library: modmee_saved\outfit_<n>.txt, one small text file per outfit.
//
// Two different stores, kept apart on purpose:
//  - GTA's own wardrobe (wardrobesave.inc): ten player-defined SavedOutfitSlot keys per character, fixed by the
//    game's scripts (the enum is enumerated and filtered to those ten in Shared and GameModes). Modmee adds no
//    native slot; a write there stays the two-press Check/Confirm into one free slot of the ten.
//  - This library: Modmee's files. Numbers 1..kMax (five digits). 1..60 are the places every older Modmee reads
//    (0.26 .. 0.31.17 open outfit_1 .. outfit_60 only), so a file there stays usable by an older build.
//
// No game calls, no Windows API: the same code runs in the offline tests. Nothing here writes unless asked:
// a scan only reads, a new outfit is created only where no file is (never an overwrite), a remove only moves the
// file it was shown (same bytes) into removed\, and a copy to 1..60 creates a new file and keeps the original.
// Numbers are never handed out twice in one session (a removed number is retired), so a stale row - a click on a
// list that has changed since it was drawn - can never reach other contents under the same number.
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <system_error>
#include <vector>
#ifdef __linux__
#include <sys/stat.h>
#endif

namespace olib {
constexpr uint32_t kClassicMax = 60;      // what Modmee 0.26 .. 0.31.17 scan (outfit_1.txt .. outfit_60.txt)
constexpr uint32_t kMax = 99999;          // five-digit numbers; the UI row arg is an int, the file name has room
constexpr int kPage = 40;                 // outfits per page of the Outfits list
constexpr uintmax_t kMaxBytes = 131072;   // the same cap as trialwear::readSlot
constexpr size_t kMaxLine = 4095;         // the old reader's fgets buffer (4096 with the NUL)
constexpr size_t kMaxNames = 250000;      // a scan stops after this many outfit_* names (a runaway folder)

enum class State : uint8_t { Ok, Corrupt, Ambiguous };
struct Entry {
    uint32_t n = 0;
    int sex = 0, pieces = 0;  // sex 1 a woman's body, 2 a man's, 0 any (the old writer's wd_body_sex() could be 0)
    std::string label, why;
    uint32_t fp = 0;          // fingerprint of the exact bytes (0: not read)
    uintmax_t size = 0;
    std::filesystem::file_time_type time{};
    State st = State::Ok;
    bool ok() const { return st == State::Ok; }
};

// FNV-1a over the bytes and the length; never 0.
inline uint32_t fingerprint(const std::string& b)
{
    uint32_t h = 2166136261u;
    for (unsigned char c : b) h = (h ^ c) * 16777619u;
    for (int i = 0; i < 8; ++i) h = (h ^ ((uint64_t(b.size()) >> (8 * i)) & 255)) * 16777619u;
    return h ? h : 1;
}

inline std::string fileNameA(uint32_t n) { return "outfit_" + std::to_string(n) + ".txt"; }
inline std::filesystem::path fileName(uint32_t n) { return std::filesystem::path(fileNameA(n)); }

// "outfit_<n>.txt" -> n. The prefix and suffix compare ASCII case-insensitively (Windows opens outfit_7.txt for
// Outfit_7.TXT, as the old reader did); the number is 1..5 digits, no sign, no leading zero, 1..kMax. Anything
// else is not an outfit of this library (outfit_007.txt was never opened by any build either).
inline uint32_t number(const std::string& name)
{
    auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; };
    const std::string pre = "outfit_", suf = ".txt";
    if (name.size() < pre.size() + 1 + suf.size() || name.size() > pre.size() + 5 + suf.size()) return 0;
    for (size_t i = 0; i < pre.size(); ++i) if (lower(name[i]) != pre[i]) return 0;
    for (size_t i = 0; i < suf.size(); ++i) if (lower(name[name.size() - suf.size() + i]) != suf[i]) return 0;
    const std::string d = name.substr(pre.size(), name.size() - pre.size() - suf.size());
    if (d.empty() || d[0] == '0') return 0;
    uint32_t n = 0;
    for (char c : d) {
        if (c < '0' || c > '9') return 0;
        n = n * 10 + uint32_t(c - '0');
    }
    return n >= 1 && n <= kMax ? n : 0;
}
// The name as Windows has it. path::string() throws for a name the PC's code page does not have (a shared file with
// another alphabet or an emoji in its name).
inline uint32_t number(const std::wstring& name)
{
    std::string plain;
    for (const wchar_t c : name) {
        if (c < 32 || c > 126) return 0;
        plain += static_cast<char>(c);
    }
    return number(plain);
}

// Where an outfit came from (line "origin <word>"), for loading: what becomes of a kind it has no line for.
//  Unsaid   files from before this line, and words a later Modmee may write: loaded the way they always were
//  Worn     saved from what a character had on: a kind with nothing on has a line of its own without pieces
//  GtaFits  chosen pieces of a GTAFits outfit, often without trousers or shoes: a kind it has no line for stays on
// Older builds ignore the line.
enum class Origin : uint8_t { Unsaid, Worn, GtaFits };
struct Info {
    int sex = 0, pieces = 0, kinds = 0;
    Origin origin = Origin::Unsaid;
    std::string label;
};
inline std::string trimmed(const std::string& s)
{
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}
// The whole file, checked before anything of it is used. The writer (su_outfit_new, trialwear::encode) has always
// put "modmee outfit" first, so a file without it is damaged, not an old format. A damaged file used to load as an
// empty outfit, which takes every piece of the Clothes and Jewellery pages off (su_outfit_load erases a kind the
// outfit lacks); now it is listed as unreadable and nothing loads from it.
inline bool validate(const std::string& b, Info& out, std::string& why)
{
    out = {};
    if (b.empty() || b.size() > kMaxBytes) { why = "empty or too large"; return false; }
    if (b.find('\0') != std::string::npos) { why = "binary data"; return false; }
    if (!(b.rfind("modmee outfit\n", 0) == 0 || b.rfind("modmee outfit\r\n", 0) == 0)) { why = "no outfit header"; return false; }
    bool sexSeen = false, nameSeen = false;
    std::set<long> kinds;
    size_t at = 0;
    int line = 0;
    while (at < b.size()) {
        size_t e = b.find('\n', at);
        if (e == std::string::npos) e = b.size();
        std::string l = b.substr(at, e - at);
        at = e + 1;
        ++line;
        if (l.size() > kMaxLine) { why = "line " + std::to_string(line) + " too long"; return false; }
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (line == 1 || l.empty()) continue;
        if (l.rfind("sex ", 0) == 0) {
            const std::string v = trimmed(l.substr(4));
            if (sexSeen || (v != "0" && v != "1" && v != "2")) { why = "bad sex line"; return false; }
            sexSeen = true, out.sex = v[0] - '0';
        } else if (l.rfind("name ", 0) == 0) {
            if (nameSeen) { why = "two name lines"; return false; }
            nameSeen = true, out.label = trimmed(l.substr(5));
        } else if (l.rfind("origin ", 0) == 0) {
            const std::string v = trimmed(l.substr(7));  // an unknown word is no damage
            out.origin = v == "worn" ? Origin::Worn : v == "gtafits" ? Origin::GtaFits : Origin::Unsaid;
        } else if (l.rfind("wear ", 0) == 0) {
            const char* p = l.c_str() + 5;
            char* e2 = nullptr;
            const long k = std::strtol(p, &e2, 10);
            if (e2 == p || k < 0 || k > 1000 || !kinds.insert(k).second) { why = "bad wear line " + std::to_string(line); return false; }
            int n = 0;
            for (p = e2; *p;) {
                while (*p == ' ' || *p == '\t') ++p;
                if (!*p) break;
                const unsigned long h = std::strtoul(p, &e2, 16);
                if (e2 == p || e2 - p > 8) { why = "bad piece on line " + std::to_string(line); return false; }
                p = e2;
                if (*p == ':') {
                    const char* q = p + 1;
                    std::strtoul(q, &e2, 16);
                    if (e2 == q || e2 - q > 8) { why = "bad variant on line " + std::to_string(line); return false; }
                    p = e2;
                }
                if (*p && *p != ' ' && *p != '\t') { why = "bad piece on line " + std::to_string(line); return false; }
                if (h) ++n;
            }
            if (n > 64) { why = "more than 64 pieces in one kind"; return false; }
            out.pieces += n;
        }
        // wearwas / wearbase / anything newer: ignored, as the old reader did
    }
    out.kinds = int(kinds.size());
    if (!out.pieces) { why = "no pieces"; return false; }
    return true;
}

inline bool readBytes(const std::filesystem::path& p, uintmax_t n, std::string& bytes, std::string& why)
{
    std::ifstream f(p, std::ios::binary);
    std::string b(size_t(n), '\0');
    if (!f || !f.read(b.data(), std::streamsize(n)) || f.peek() != EOF) { why = "changed while read"; return false; }
    bytes = std::move(b);
    return true;
}

// A regular file (a link or a folder is not followed), 1..kMaxBytes, read whole.
inline bool readFile(const std::filesystem::path& p, std::string& bytes, std::filesystem::file_time_type& t, std::string& why)
{
    std::error_code ec;
    const auto st = std::filesystem::symlink_status(p, ec);
    if (ec || !std::filesystem::is_regular_file(st)) { why = ec ? "missing" : "not a plain file"; return false; }
    const auto n = std::filesystem::file_size(p, ec);
    if (ec || !n || n > kMaxBytes) { why = "empty or too large"; return false; }
    t = std::filesystem::last_write_time(p, ec);
    if (ec) { why = "no time"; return false; }
    return readBytes(p, n, bytes, why);
}

// A file that did not exist before: the create fails if one does (never an overwrite).
inline FILE* openNew(const std::filesystem::path& p)
{
#ifdef _WIN32
    return _wfopen(p.c_str(), L"wbx");
#else
    return std::fopen(p.c_str(), "wbx");
#endif
}

enum class Made { Ok, Full, Exists, Io, Verify, Bad };
enum class Gone { Ok, Changed, Missing, Io };

class Store {
public:
    void setDir(const std::filesystem::path& d)
    {
        if (d != dir_) {
            dir_ = d;
            resetScan();
            entries_.clear();
            views_ = {};
            highWater_ = 0;
            truncated_ = false;
            retired_.clear();
        }
    }
    const std::filesystem::path& dir() const { return dir_; }
    std::filesystem::path file(uint32_t n) const { return dir_ / fileName(n); }

    // Always reread bytes. Size and mtime can both survive a replacement.
    // A timed refresh builds a separate snapshot in bounded batches. Publish
    // only the complete list, so page navigation never sees a partial scan.
    bool refreshing() const { return cursor_ != std::filesystem::directory_iterator{}; }
    const std::vector<Entry>& scan()
    {
        resetScan();
        while (!scanStep()) {}
        return entries_;
    }
    bool scanStep(bool restart = false)
    {
        if (restart) resetScan();
        std::error_code ec;
        if (!refreshing()) {
            cursor_ = std::filesystem::directory_iterator(dir_, ec);
            staged_.reserve(entries_.size());
        }
        size_t bytes = 0;
        for (int left = 128; refreshing() && left && bytes < 1024 * 1024; --left) {
            const auto& path = cursor_->path();
            const uint32_t n = number(path.filename().wstring());
            if (n) {
                if (++names_ > kMaxNames) break;
                if (n >= positions_.size()) positions_.resize(n + 1);
                auto& pos = positions_[n];
                if (pos) {
                    auto& e = staged_[pos - 1];
                    e = {};
                    e.n = n;
                    e.st = State::Ambiguous;
                    e.why = "two files with this number";
                } else {
                    Entry& e = staged_.emplace_back();
                    e.n = n;
                    pos = static_cast<uint32_t>(staged_.size());
                    readEntry(*cursor_, e);
                    if (e.size <= kMaxBytes) bytes += e.size;
                }
            }
            cursor_.increment(ec);
            if (ec) break;
        }
        if (!ec && names_ <= kMaxNames && refreshing()) return false;

        truncated_ = names_ > kMaxNames || (ec && ec != std::errc::no_such_file_or_directory);
        entries_.clear();
        entries_.reserve(staged_.size());
        for (auto& v : views_) {
            v.fit.clear();
            v.counts = {};
        }
        // Positions are one-based offsets. Walking them gives numeric order
        // without storing paths or building a tree of vectors per directory.
        for (auto pos : positions_) {
            if (!pos) continue;
            auto& e = staged_[pos - 1];
            highWater_ = std::max(highWater_, e.n);
            for (int body = 0; body < 4; ++body) {
                auto& v = views_[body];
                auto& pg = v.counts;
                if (!e.ok()) {
                    if (pg.unreadable++ < 8) pg.unreadableNums.push_back(e.n);
                } else if (e.sex && body && e.sex != body) {
                    if (pg.hidden++ < 8) pg.hiddenNums.push_back(e.n);
                } else v.fit.push_back(static_cast<uint32_t>(entries_.size()));
            }
            entries_.push_back(std::move(e));
        }
        resetScan();
        ++scans_;
        return true;
    }
    const std::vector<Entry>& entries() const { return entries_; }
    const Entry* find(uint32_t n) const
    {
        auto it = std::lower_bound(entries_.begin(), entries_.end(), n, [](const Entry& e, uint32_t x) { return e.n < x; });
        return it != entries_.end() && it->n == n ? &*it : nullptr;
    }
    bool truncated() const { return truncated_; }
    uint32_t highWater() const { return highWater_; }
    bool retired(uint32_t n) const { return retired_.count(n) != 0; }

    // The next number for a new outfit: above every number seen this session; once the top is reached, the lowest
    // number that has no file and was not removed in this session. 0: full.
    uint32_t allocate() const
    {
        if (highWater_ < kMax) return highWater_ + 1;
        for (uint32_t n = 1; n <= kMax; ++n)
            if (!find(n) && !retired(n) && !exists(n)) return n;
        return 0;
    }
    Made create(const std::string& bytes, uint32_t& n)
    {
        Info info;
        std::string why;
        if (!validate(bytes, info, why)) return Made::Bad;
        std::error_code ec;
        std::filesystem::create_directories(dir_, ec);
        for (int tries = 0; tries < 64; ++tries) {
            n = allocate();
            if (!n) return Made::Full;
            const Made m = createAt(n, bytes);
            if (m != Made::Exists) return m;
            highWater_ = std::max(highWater_, n);  // someone else's file there: go past it
        }
        return Made::Exists;
    }
    Made createAt(uint32_t n, const std::string& bytes)
    {
        if (n < 1 || n > kMax || retired(n)) return Made::Bad;
        const auto p = file(n);
        FILE* f = openNew(p);
        if (!f) return exists(n) ? Made::Exists : Made::Io;
        const bool wrote = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
        const bool closed = std::fclose(f) == 0;
        std::string back, why;
        std::filesystem::file_time_type t{};
        if (!wrote || !closed || !readFile(p, back, t, why) || back != bytes) {
            std::error_code ec;
            std::filesystem::remove(p, ec);  // our own new file (the create was exclusive), never someone else's
            return Made::Verify;
        }
        highWater_ = std::max(highWater_, n);
        return Made::Ok;
    }
    // Move outfit n into removed\ - only if it still has the bytes it was shown with (fp).
    Gone remove(uint32_t n, uint32_t fp, std::filesystem::path& movedTo)
    {
        const auto p = file(n);
        std::string bytes, why;
        std::filesystem::file_time_type t{};
        std::error_code ec;
        if (!std::filesystem::exists(std::filesystem::symlink_status(p, ec))) return Gone::Missing;
        // only a plain file with exactly the bytes it was shown with (a link or a folder is never moved)
        if (!fp || !readFile(p, bytes, t, why) || fingerprint(bytes) != fp) return Gone::Changed;
        const auto bin = dir_ / "removed";
        std::filesystem::create_directories(bin, ec);
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        for (int k = 0; k < 100; ++k) {
            movedTo = bin / (std::to_string(stamp) + "-" + std::to_string(k) + "-" + fileNameA(n));
            if (std::filesystem::exists(std::filesystem::symlink_status(movedTo, ec))) continue;
            ec.clear();
            std::filesystem::rename(p, movedTo, ec);
            if (ec) return Gone::Io;
            retired_.insert(n);
            return Gone::Ok;
        }
        return Gone::Io;
    }
    // ui3 (12-19): a new look over outfit n (its MORE -> Replace, pressed twice) - only if the file still has the bytes it
    // was shown with (fp). The old file is first COPIED to removed\<stamp>-<k>-replaced-outfit_<n>.txt (read back), the new
    // bytes go to a new file next to it (read back), the old file is checked once more, then the new one is renamed over
    // it and read back. Anything off before the rename: the old file is untouched. Exists = changed / gone since listed.
    Made replaceAt(uint32_t n, uint32_t fp, const std::string& bytes, std::filesystem::path& keptAs)
    {
        keptAs.clear();
        Info info;
        std::string old, why, back;
        std::filesystem::file_time_type t{};
        if (n < 1 || n > kMax || retired(n) || !fp || !validate(bytes, info, why)) return Made::Bad;
        const auto p = file(n);
        if (!readFile(p, old, t, why) || fingerprint(old) != fp) return Made::Exists;
        std::error_code ec;
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        auto writeNew = [&](const std::filesystem::path& q, const std::string& b) -> int {  // 1 ok, 0 there already, -1 failed
            FILE* f = openNew(q);
            if (!f) return std::filesystem::exists(std::filesystem::symlink_status(q, ec)) ? 0 : -1;
            const bool wrote = std::fwrite(b.data(), 1, b.size(), f) == b.size();
            const bool closed = std::fclose(f) == 0;
            if (!wrote || !closed || !readFile(q, back, t, why) || back != b) {
                std::filesystem::remove(q, ec);  // our own new file (exclusive create)
                return -1;
            }
            return 1;
        };
        const auto bin = dir_ / "removed";
        std::filesystem::create_directories(bin, ec);
        for (int k = 0; k < 100 && keptAs.empty(); ++k) {
            const auto q = bin / (std::to_string(stamp) + "-" + std::to_string(k) + "-replaced-" + fileNameA(n));
            const int r = writeNew(q, old);
            if (r < 0) return Made::Io;
            if (r > 0) keptAs = q;
        }
        if (keptAs.empty()) return Made::Io;
        std::filesystem::path tmp;
        for (int k = 0; k < 100 && tmp.empty(); ++k) {
            const auto q = dir_ / (fileNameA(n) + "." + std::to_string(stamp) + "-" + std::to_string(k) + ".new");  // not an outfit name
            const int r = writeNew(q, bytes);
            if (r < 0) return Made::Io;
            if (r > 0) tmp = q;
        }
        if (tmp.empty()) return Made::Io;
        if (!readFile(p, back, t, why) || fingerprint(back) != fp) {  // changed in the meantime: theirs stays
            std::filesystem::remove(tmp, ec);
            return Made::Exists;
        }
        std::filesystem::rename(tmp, p, ec);  // replaces the old file (its copy is keptAs)
        if (ec) {
            std::filesystem::remove(tmp, ec);
            return Made::Io;
        }
        if (!readFile(p, back, t, why) || back != bytes) return Made::Verify;
        return Made::Ok;
    }
    // A copy of outfit n (n > 60) in the lowest free place 1..60, for older Modmee builds and for sharing.
    // The original stays. Nothing is overwritten.
    Made copyClassic(uint32_t n, uint32_t fp, uint32_t& to)
    {
        to = 0;
        std::string bytes, why;
        std::filesystem::file_time_type t{};
        Info info;
        if (n <= kClassicMax || !readFile(file(n), bytes, t, why) || fingerprint(bytes) != fp || !validate(bytes, info, why)) return Made::Bad;
        for (uint32_t k = 1; k <= kClassicMax; ++k) {
            if (find(k) || retired(k) || exists(k)) continue;
            const Made m = createAt(k, bytes);
            if (m == Made::Exists) continue;
            if (m == Made::Ok) to = k;
            return m;
        }
        return Made::Full;
    }
    bool exists(uint32_t n) const
    {
        std::error_code ec;
        return std::filesystem::exists(std::filesystem::symlink_status(file(n), ec));
    }

    struct Page {
        std::vector<const Entry*> rows;  // this page's outfits for the body
        int page = 0, pages = 1, total = 0, hidden = 0, unreadable = 0;
        std::vector<uint32_t> hiddenNums, unreadableNums;  // the first few of each
    };
    // One page of the outfits that go on this body (sex 0: any). Other-body and unreadable outfits are counted,
    // never offered.
    Page page(int body, int want) const
    {
        // Unknown nonzero body codes, as before, match only unisex entries.
        const auto& view = views_[body >= 0 && body <= 2 ? body : 3];
        Page pg = view.counts;
        const auto& fit = view.fit;
        pg.total = int(fit.size());
        pg.pages = std::max(1, (pg.total + kPage - 1) / kPage);
        pg.page = std::clamp(want, 0, pg.pages - 1);
        for (int i = pg.page * kPage; i < pg.total && i < (pg.page + 1) * kPage; ++i) pg.rows.push_back(&entries_[fit[size_t(i)]]);
        return pg;
    }
    int scans() const { return scans_; }

private:
    // Metadata is for this enumeration only, never a reason to skip the read.
    // Linux directory entries lack size and time. Ask for all three fields
    // together. On Windows the directory iterator already has size and time.
    static bool readListed(const std::filesystem::directory_entry& file, Entry& e, std::string& bytes)
    {
#ifdef __linux__
        struct stat st{};
        if (::lstat(file.path().c_str(), &st) != 0) { e.why = "missing"; return false; }
        if (!S_ISREG(st.st_mode)) { e.why = "not a plain file"; return false; }
        if (st.st_size <= 0 || uintmax_t(st.st_size) > kMaxBytes) { e.why = "empty or too large"; return false; }
        const auto n = uintmax_t(st.st_size);
        using namespace std::chrono;
        e.time = file_clock::from_sys(sys_seconds(seconds(st.st_mtim.tv_sec))) + nanoseconds(st.st_mtim.tv_nsec);
#else
        std::error_code ec;
        const auto st = std::filesystem::symlink_status(file.path(), ec);
        if (ec || !std::filesystem::is_regular_file(st)) { e.why = ec ? "missing" : "not a plain file"; return false; }
        const auto n = file.file_size(ec);
        if (ec || !n || n > kMaxBytes) { e.why = "empty or too large"; return false; }
        e.time = file.last_write_time(ec);
        if (ec) { e.why = "no time"; return false; }
#endif
        return readBytes(file.path(), n, bytes, e.why);
    }
    static void readEntry(const std::filesystem::directory_entry& file, Entry& e)
    {
        const auto& p = file.path();
        std::string bytes;
        Info info;
        if (!readListed(file, e, bytes)) {
            e.st = State::Corrupt;
            // Preserve diagnostics for unreadable files without re-statting healthy ones.
            std::error_code ec;
            const auto st = std::filesystem::symlink_status(p, ec);
            if (!ec && std::filesystem::is_regular_file(st)) {
                e.size = std::filesystem::file_size(p, ec);
                if (!ec) e.time = std::filesystem::last_write_time(p, ec);
            }
        } else {
            e.size = bytes.size();
            e.fp = fingerprint(bytes);
            if (validate(bytes, info, e.why))
                e.sex = info.sex, e.pieces = info.pieces, e.label = std::move(info.label);
            else
                e.st = State::Corrupt;
        }
    }
    void resetScan()
    {
        cursor_ = {};
        names_ = 0;
        positions_.clear();
        staged_.clear();
    }
    struct View {
        std::vector<uint32_t> fit;
        Page counts;
    };
    std::array<View, 4> views_;
    std::filesystem::directory_iterator cursor_;
    size_t names_ = 0;
    std::vector<uint32_t> positions_;
    std::vector<Entry> staged_;
    std::filesystem::path dir_;
    std::vector<Entry> entries_;
    std::set<uint32_t> retired_;
    uint32_t highWater_ = 0;
    bool truncated_ = false;
    int scans_ = 0;
};
}  // namespace olib

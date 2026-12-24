// ------------------------------------------------------------------------------------------------
// garment_picture.inc - an imported garment drawn with its own colour picture (GUESS, modmee.ini garment_picture; not
// yet seen in the game). Included by local_garment.inc.
//
// Until 0.42.0 an import never showed its colours: it is a copy of one of the game's wardrobe items, and the game draws
// the picture that item names (state +16), so a jacket came out in the black of the donor's top. The material the
// drawable brings (ped_standard) takes a picture and never reads the colour block that Garment RGB fills in, so the
// colours could not be put on later either.
//
// Now Garment Studio also writes a kit with the garment's picture (picture.ttpf + picture.txt, gs_pool.hpp). Before the
// copied item goes into the game's list:
//   1. the picture file is checked against its note, copied to live\pictures\<its key>.ttpf and mounted through the
//      game's own pool loader, as the eye colours (iris_live.inc) and imported characters (characters/pool.inc) are;
//   2. its key gets a row in the game's table of picture names (core/garment_name.hpp), under the game's own lock;
//   3. every state of the copy names it (garment_name::dress), as an imported character's state does.
// Steps 1 and 3 are what an imported character does in the game today. Step 2 is new: a character answers for its name
// from a hook of its own while it is worn, and VISE gives each function to one plugin only, so a garment cannot do the
// same. No code of the game is changed, and no row, item or file of the game.
//
// Every reason against it is returned in words; the caller then wears the plain kit, exactly as in 0.42.0. A pool and
// its row stay until the game ends (the game has no way to unmount one); a second Wear of the same picture finds them.
//
// The latch: live\pictures\trying.txt stands from before the first step until the garment was seen on, 5 to 15 s later.
// Found at the next start, the game ended in between: it crashed, or the player closed it right after Wear. The two look
// the same from here (the game ends its process without a word to a plugin), so the first time only gets a line in
// modmee.log and pictures are tried once more. The second time in a row they stay off, with a line in modmee.log and in
// F5, until the player deletes the file or Modmee has another version. A garment seen on in between starts the count again.
// ------------------------------------------------------------------------------------------------
#include "core/garment_name.hpp"
#include "garment_studio/gs_material.hpp"
#include "garment_studio/gs_picnote.hpp"

namespace garment_picture {
using garment_name::Look;

constexpr uintptr_t RVA_MANAGER = 0x9dc62c8, RVA_TABLE_LOCK = 0x764a7a8, RVA_NAME = 0x257ffc0;
constexpr uint64_t BLACK = 0x2e67967223889f9dull,  // a plain picture of the game's (the donor tops'): its row is the pattern
    FLAT = 0x3ab6c12cf7dc2514ull,                  // the normal map and the material the same tops name, which imported
    CLOTH = 0x1ae6110bb539ea97ull;                 // characters are drawn with
constexpr int MOST_MOUNTS = 48;
constexpr uint32_t MOST_POOLS = 0xe0;  // (the game's array holds 0xf0; eye colours stop at 0xe8, characters at 0xf0)
const Site S_NAME{0x257ffc0, {0x56, 0x57, 0x48, 0x85, 0xc9, 0x74, 0x71, 0x41, 0xb9, 0xff, 0xff, 0xff, 0xff, 0x85, 0xd2, 0x74}};

int g_mounts = 0;
bool g_off = false;  // a fault inside the game: nothing more of this until the game is started again
std::string g_off_why;

struct Mem {
    static bool read(uint64_t at, void* out, size_t n) { return at > 0x10000 && safe_read(uintptr_t(at), out, n); }
    static bool write(uint64_t at, const void* p, size_t n);
};
bool seh_put(uintptr_t at, const void* p, size_t n)
{
    __try {
        if (n == 1)
            *reinterpret_cast<volatile uint8_t*>(at) = *static_cast<const uint8_t*>(p);
        else if (n == 4)
            *reinterpret_cast<volatile uint32_t*>(at) = *static_cast<const uint32_t*>(p);
        else
            memcpy(reinterpret_cast<void*>(at), p, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool Mem::write(uint64_t at, const void* p, size_t n)
{
    std::atomic_thread_fence(std::memory_order_seq_cst);  // (the order of the three writes is what a search relies on)
    const bool ok = at > 0x10000 && seh_put(uintptr_t(at), p, n);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    return ok;
}
uintptr_t seh_name(uint64_t name, uint32_t groups, uintptr_t rows, bool& fault)
{
    auto f = reinterpret_cast<uintptr_t (*)(uint64_t, uint32_t, uintptr_t)>(IRIS_AT(RVA_NAME));
    __try {
        return f(name, groups, rows);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fault = true;
        return 0;
    }
}

// the code all of this was read from (1.0.2.1)
bool abi(std::string& why)
{
    namespace pl = iris_live::pool;
    const char* bad = !pl::abi() ? "the pool loader's code" :
                      // the game's insert, and how much it lets into one table
                      !pl::sig(0x2582010, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec, 0x88}) ||
                              !pl::sig(0x2582108, {0x69, 0x06, 0x70, 0x05, 0x00, 0x00, 0x03, 0x56, 0x04, 0x48, 0x69, 0xc0, 0x1f, 0x85, 0xeb, 0x51}) ||
                              // the lock it holds meanwhile (+764a7a8), taken and given back
                              !pl::sig(0x258111c, {0x4c, 0x8d, 0x35, 0x85, 0x96, 0x0c, 0x05}) || !pl::sig(0x258171f, {0x48, 0x8d, 0x0d, 0x82, 0x90, 0x0c, 0x05})
                          ? "the picture names' insert" :
                      // the lookup of a worn piece's picture: state +16, kind 0
                      !pl::sig(0x27906bd, {0x48, 0x8b, 0x57, 0x18, 0x4c, 0x89, 0xf1, 0x45, 0x31, 0xc0, 0x31, 0xed, 0xe8, 0x92, 0xf8, 0xde, 0xff, 0x48, 0x89, 0x46, 0x10}) ||
                              !pl::sig(0x257ff60, {0x56, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xd6, 0x44, 0x89, 0xc2, 0xe8, 0x20, 0x00, 0x00, 0x00, 0x8b, 0x10, 0x4c, 0x8b, 0x40, 0x08}) ||
                              (pl::probe_site = RVA_NAME, !site_ok(S_NAME) && !site_fronted(S_NAME))
                          ? "the picture names' lookup" : nullptr;
    if (!bad)
        return true;
    why = std::string(bad) + " is not the one of 1.0.2.1 (+" + mgs::hex64(iris_live::pool::probe_site).substr(8) + " " + iris_live::probe_text() + ")";
    return false;
}

// ---- the file
std::filesystem::path folder() { return g_dir / L"modmee_garments" / L"live" / L"pictures"; }

// the kit's picture under its own name in our folder. A file there is never written again: the game may have it open.
bool file_in(const std::filesystem::path& kit, mgs::picnote::Note& note, std::filesystem::path& out, std::string& why)
{
    namespace pn = mgs::picnote;
    std::error_code ec;
    std::string at = pn::NOTE_NAME;  // what the reason is about
    try {
        note = pn::parse(mgs::read_text(kit / pn::NOTE_NAME, 4096));
        out = folder() / (mgs::hex64(note.key()) + ".ttpf");
        if (std::filesystem::exists(out, ec)) {
            at = "the copy in live\\pictures";
            if (const std::string w = pn::wrong(note, mgs::read_file(out, pn::MOST)); !w.empty())
                return why = at + ": " + w, false;
            return true;
        }
        at = pn::PICTURE_NAME;
        const auto bytes = mgs::read_file(kit / pn::PICTURE_NAME, pn::MOST);
        if (const std::string w = pn::wrong(note, bytes); !w.empty())
            return why = at + ": " + w, false;
        at = "a copy in live\\pictures";
        std::filesystem::create_directories(folder(), ec);
        mgs::write_file_atomic(out, bytes);  // (reads it back before it gets its name)
        return true;
    } catch (const std::exception& e) {
        why = at + ": " + e.what();
        return false;
    }
}

// The file part on its own (0.42.3): it touches no game, so it may run beside it (garment_ahead.inc) and ready() takes it.
struct Checked {
    bool ok = false;
    mgs::picnote::Note note;
    std::filesystem::path file;
    std::string why;
};
Checked check(const std::filesystem::path& kit)
{
    Checked c;
    c.ok = file_in(kit, c.note, c.file, c.why);
    return c;
}

// ---- the pool
// the record of the pool that holds exactly our five names (0: none)
uintptr_t record_of(const std::array<uint64_t, 5>& keys)
{
    namespace pl = iris_live::pool;
    uint32_t n = 0;
    if (!rd(IRIS_AT(pl::RVA_COUNT), n) || n > 0xf0)
        return 0;
    for (uint32_t i = n; i-- > 0;) {
        uintptr_t rec = 0, kp = 0;
        uint32_t rn = 0;
        uint8_t live[2] = {};
        std::array<uint64_t, 5> k{};
        if (rd(IRIS_AT(pl::RVA_RECORDS) + 8ull * i, rec) && rec && rd(rec + 0x20, rn) && rn == 5 && rd(rec + 0x30, live) && live[0] == 1 && !live[1] &&
            rd(rec + 0x10, kp) && kp && rd(kp, k) && k == keys)
            return rec;
    }
    return 0;
}
int resolved(const std::array<uint64_t, 5>& keys, bool& fault)
{
    int n = 0;
    for (const uint64_t k : keys)
        n += iris_live::pool::seh_find(k, fault) != 0;
    return n;
}
bool mount(const std::filesystem::path& file, const mgs::picnote::Note& note, std::string& why)
{
    namespace pl = iris_live::pool;
    uintptr_t dev = 0;
    uint32_t n0 = 0, n1 = 0;
    if (!rd(IRIS_AT(pl::RVA_DEVICE), dev) || dev != IRIS_AT(pl::RVA_DSTORAGE))
        return why = "the game reads its pictures from another device now", false;
    if (!rd(IRIS_AT(pl::RVA_COUNT), n0) || !n0 || n0 > 0xf0)
        return why = "the game's pool count is " + std::to_string(n0), false;
    const std::string path = iris_live::narrow(file);
    std::string used;  // (the name it was loaded under)
    bool fault = false;
    int before = 0, after = 0, load = 0;
    {
        iris_live::cat::Lock lk(IRIS_AT(pl::RVA_CHANGE_LOCK));
        if (!lk.held)
            return why = "the game's pool lock", false;
        before = resolved(note.keys, fault);
        if (!fault && !before && n0 < MOST_POOLS && g_mounts < MOST_MOUNTS && !path.empty()) {
            load = pl::load(path, n0, n1, used);
            if (load == 1)
                after = resolved(note.keys, fault);
        }
    }
    if (fault || load < 0) {
        pl::g_fault = g_off = true;
        g_off_why = "the game's pool loader failed on a garment's picture";
        logf("garment picture: FAULT inside the game's pool loader (load %d) - no more garment pictures and eye colours until the game is started again", load);
        return why = g_off_why, false;
    }
    if (before) {  // mounted already: an earlier Wear, or a core before this one in the same game
        if (before == 5 && record_of(note.keys))
            return true;
        return why = "some of its names belong to another picture already (" + std::to_string(before) + " of 5)", false;
    }
    if (!load)
        return why = path.empty() ? "its folder's name cannot be given to the game's loader" :
                     n0 >= MOST_POOLS || g_mounts >= MOST_MOUNTS ? "there is no room for more pictures until the game is started again (" + std::to_string(n0) + " pools, " + std::to_string(g_mounts) + " garments)" :
                                                                   pl::refusal(path, "the game's loader refused the file"), false;
    ++g_mounts;
    const uintptr_t rec = record_of(note.keys);
    logf("garment picture: mounted %s as pool %u (%u now), record %llx, %d of 5 names found", used.c_str(), n0, n1, (unsigned long long)rec, after);
    if (n1 != n0 + 1 || !rec || after != 5)
        return why = "mounted, but the game does not find it", false;
    return true;
}

// ---- the name
bool table(uint32_t kind, uint64_t& at, garment_name::Head& h)
{
    uintptr_t manager = 0;
    Mem m;
    return rd(IRIS_AT(RVA_MANAGER), manager) && manager && (at = manager + 0x10 + kind * 0x10ull, garment_name::head(m, at, h));
}
bool known(uint32_t kind, uint64_t name)
{
    uint64_t at = 0;
    garment_name::Head h;
    bool bad = false;
    Mem m;
    return table(kind, at, h) && garment_name::find(m, h, name, bad) && !bad;
}
bool name_in(uint64_t key, uint64_t donors, std::string& why)
{
    Mem m;
    uint64_t at = 0;
    garment_name::Head h;
    iris_live::cat::Lock lk(IRIS_AT(RVA_TABLE_LOCK));
    if (!lk.held)
        return why = "the lock of the game's picture names", false;
    if (!table(0, at, h))
        return why = "the game's table of picture names does not read as in 1.0.2.1", false;
    bool bad = false, fault = false;
    if (const uint64_t row = garment_name::find(m, h, key, bad); row && !bad) {
        garment_name::Row r;
        return (m.read(row, &r, sizeof r) && garment_name::plain(r, key)) || (why = "its name stands for another picture already", false);
    }
    garment_name::Added a;
    why = garment_name::add(m, at, BLACK, key, a);
    uint64_t like = BLACK;
    if (!why.empty() && donors && donors != BLACK) {  // (the pattern may also be the donor's own picture)
        why = garment_name::add(m, at, donors, key, a);
        like = donors;
    }
    if (!why.empty())
        return false;
    // the game's own search has to find it too (not asked while a plugin's hook stands in front of it: an imported
    // character that is worn has one)
    const bool own = site_ok(S_NAME);
    const uintptr_t seen = own ? seh_name(key, h.groups, uintptr_t(h.rows), fault) : 0, black = own ? seh_name(like, h.groups, uintptr_t(h.rows), fault) : 0;
    if (own && (fault || seen != uintptr_t(a.row) + 8 || !black || black == seen)) {
        const bool back = garment_name::undo(m, a);
        why = "the game's own search does not find its name";
        logf("garment picture: %s (found %llx, asked for %llx%s) - row taken out again: %s", why.c_str(), (unsigned long long)seen, (unsigned long long)a.row + 8,
             fault ? ", fault" : "", back ? "yes" : "NO");
        return false;
    }
    logf("garment picture: %016llx named in the game's table (row %u of %u, group %u, place %u, like %016llx%s)", (unsigned long long)key, a.size + 1,
         garment_name::room(h.groups), unsigned((a.group - h.rows) / sizeof(garment_name::Group)), a.slot, (unsigned long long)like,
         own ? "" : ", the game's search is hooked: not asked");
    return true;
}

// ---- the latch (header)
std::filesystem::path latch() { return folder() / L"trying.txt"; }
int g_latch = 0;       // 0 not looked at yet, 1 free, 2 set by us, -1 left over twice: pictures off
int g_ended_there = 0; // how many games in a row ended while the latch stood, up to this one
double g_tried_at = 0;
constexpr double LATCH_FOR = 12;  // s after the last step it goes away by itself: the piece is built within seconds
constexpr int ENDED_MOST = 2;
bool latched(std::string& why)
{
    if (!g_latch) {
        std::error_code ec;
        std::string t;
        if (std::filesystem::exists(latch(), ec)) {
            try {
                t = mgs::read_text(latch(), 4096);
            } catch (const std::exception&) {
            }
        }
        const auto l = sc_split(t, '\n');  // Modmee's version, the garment, the how many-th game in a row
        g_latch = 1;
        if (!t.empty() && trim(l[0]) == CORE_VERSION) {
            const std::string what = l.size() > 1 && !trim(l[1]).empty() ? trim(l[1]) : "a garment";
            g_ended_there = l.size() > 2 ? std::clamp(atoi(l[2].c_str()), 1, ENDED_MOST) : 1;
            if (g_ended_there >= ENDED_MOST) {
                g_latch = -1;
                logf("garment picture: OFF - the game ended twice in a row while a garment was put on with its own picture, the last time '%s' (%s is still there). "
                     "Garments are worn in one colour until that file is deleted.", what.c_str(), iris_live::utf8(latch()).c_str());
            } else
                logf("garment picture: the game ended while '%s' was put on with its own picture (closed right after Wear, or a crash). Tried once more; after a second time in a row "
                     "garments are worn in one colour.", what.c_str());
        } else
            std::filesystem::remove(latch(), ec);
    }
    if (std::error_code ec; g_latch < 0 && !std::filesystem::exists(latch(), ec) && !ec)  // (deleted while the game runs)
        g_latch = 1, g_ended_there = 0;
    if (g_latch < 0)
        why = "the game ended the last two times a garment was put on with its own picture. To try again, delete modmee_garments\\live\\pictures\\trying.txt";
    return g_latch < 0;
}
void trying(const std::string& label)
{
    g_tried_at = g_now;
    if (g_latch == 2)
        return;
    std::error_code ec;
    std::filesystem::create_directories(folder(), ec);
    const std::string t = std::string(CORE_VERSION) + "\n" + label + "\n" + std::to_string(g_ended_there + 1) + "\n";
    try {
        mgs::write_text_atomic(latch(), t);
        g_latch = 2;
    } catch (const std::exception&) {
        logf("garment picture: the note for the next start could not be written");
    }
}
void seen_on()  // the garment is on, it was given up without a fault, or the game ends as it should
{
    if (g_latch != 2)
        return;
    std::error_code ec;
    std::filesystem::remove(latch(), ec);
    g_latch = 1, g_ended_there = 0;
}

void tick()
{
    if (g_latch == 2 && g_now - g_tried_at > LATCH_FOR)
        seen_on();
}

// ---- what a worn piece really draws, from the body's own lists (memory reads only, the ones the character module makes):
// each detail level of the piece has a material of its own, and that points to one entry of the texture pools.
// 1: every one to our picture. 0: one to another picture, or the game built nothing for the piece. -1: not readable
int drawn(uintptr_t ped, uint32_t item, uint64_t key, std::string& how)
{
    const auto p = [](uintptr_t at, size_t off) {
        uintptr_t v = 0;
        return at > 0x10000 && rd(at + off, v) && v > 0x10000 && !(v & 7) && !(v >> 47) ? v : uintptr_t(0);
    };
    const uintptr_t look = p(p(ped, 0x28), 0x150), pieces = p(look, 0x20), models = p(look, 0x30);
    uint32_t n = 0;
    if (!pieces || !models || !rd(look + 0x1c, n) || n > 64)
        return how = "the worn pieces cannot be read", -1;
    bool fault = false;
    const uintptr_t entry = iris_live::pool::g_fault ? 0 : iris_live::pool::seh_find(key, fault);
    if (fault || !entry)
        return how = "its picture is not in the game's pools any more", fault ? -1 : 0;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t h = 0;
        if (!rd(pieces + size_t(0x110) * i + 0x10, h) || h != item)
            continue;
        int levels = 0, ours = 0, unread = 0;
        uint64_t other = 0;
        for (size_t lod = 0; lod < 3; ++lod) {
            const uintptr_t row = models + size_t(80) * i + 24 * lod, model = p(row, 0);
            if (!model)
                continue;
            ++levels;
            const uintptr_t group = p(row, 8) ? p(row, 8) : p(model, 0x10), shaders = p(group, 0x10);
            uint16_t count = 0;
            int seen = 0, mine = 0;
            if (shaders && rd(group + 0x18, count) && count && count <= 64)
                for (size_t k = 0; k < count; ++k) {
                    const uintptr_t shader = p(shaders, 8 * k), params = p(shader, 0x10), effect = p(p(shader, 0), 0), names = p(effect, 0x50);
                    uint8_t names_n = 0;
                    if (!params || !names || !rd(effect + 4, names_n) || names_n > 96)
                        continue;
                    for (size_t q = 0; q < names_n; ++q) {
                        uint32_t name = 0;
                        uint16_t at = 0;
                        uint8_t kind = 0;
                        uint64_t bound = 0;
                        if (!rd(names + 16 * q, name) || name != mgs::material::COLOUR_PICTURE || !rd(names + 16 * q + 8, at) || at >= 64 ||
                            !rd(names + 16 * q + 12, kind) || kind || !rd(params + size_t(8) * at, bound))
                            continue;
                        ++seen;
                        if (bound == (uint64_t(entry) | 0x8000000000000000ull))
                            ++mine;
                        else
                            other = bound;
                    }
                }
            unread += !seen;
            ours += seen && mine == seen;
        }
        how = std::to_string(ours) + " of " + std::to_string(levels) + " detail levels" + (unread ? ", " + std::to_string(unread) + " not read" : "") +
              (other ? ", another picture at " + mgs::hex64(other) : "");
        return !levels ? (how = "the game built nothing for it", 0) : ours == levels ? 1 : ours + unread == levels ? -1 : 0;
    }
    return how = "it is not among the worn pieces", 0;
}
std::string state(uint64_t key) { return iris_live::tex::text(iris_live::tex::read(key)); }

// ---- all of it. donors: the picture the donor's item names. true: look says what the copied item has to name
// made: its file, when it was checked beforehand
bool ready(const std::filesystem::path& kit, const std::string& label, uint64_t donors, Look& look, std::string& why, const Checked* made = nullptr)
{
    look = {};
    if (!g_cfg.garment_picture)
        return why = "garment_picture=0", false;
    if (g_off || iris_live::pool::g_fault)
        return why = g_off_why.empty() ? "the game's texture code failed earlier" : g_off_why, false;
    if (latched(why) || !abi(why))
        return false;
    const Checked checked = made ? *made : check(kit);
    if (!checked.ok)
        return why = checked.why, false;
    const auto& note = checked.note;
    const auto& file = checked.file;
    trying(label);
    if (!mount(file, note, why) || !name_in(note.key(), donors, why)) {
        seen_on();
        return false;
    }
    look.picture = note.key();
    look.normal = known(1, FLAT) ? FLAT : 0;
    look.material = known(2, CLOTH) ? CLOTH : 0;
    look.palette = donors == BLACK ? 0 : garment_name::PAINTED;  // (above a donor with the shared picture stand untinted pieces only)
    logf("garment picture: '%s' shows its own picture %016llx (%llu bytes) in place of the donor's %016llx, normal map %s, material %s, tint %s", label.c_str(),
         (unsigned long long)look.picture, (unsigned long long)note.size, (unsigned long long)donors, look.normal ? "plain" : "the donor's",
         look.material ? "plain cloth" : "the donor's", look.palette ? "of the game's painted pieces" : "none");
    return true;
}

}  // namespace garment_picture

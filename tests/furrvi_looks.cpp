// The reader of FurrVI Studio's saved looks on made-up files: good, newer, cut off, damaged and hostile ones.
#include "furrvi_files.hpp"
#include <cstring>
#include <random>
#include <set>
using namespace furrvi;
static int done = 0;
#define CHECK(x) do { ++done; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static const char* const kGood =
    "furrvi-looks\t1\n"
    "look\tlk_0001\n"
    "name\tNight out\n"
    "who\te472b687\tLucia\n"
    "base\t0a0b0c0d\n"
    "keep\t11111111,22222222\n"
    "off\t22222222\n"
    "on\t33333333:44e21c90,44444444:0000000a\n"
    "whole\t11111111:44e21c90,22222222:44e21c90\n"
    "own\t11111111\n"
    "printed\t1\n"
    "needs\tabc\tVarsity jacket\n"
    "kit\t33333333\td7c0cdff\n"
    "called\t33333333\tRed boots\n"
    "cannot\tOne piece was left out\n"
    "lacks\tNo hat\n"
    "later\tan unknown key is passed over\n"
    "end\n";

static int good_file()
{
    for (const std::string& text : {std::string(kGood), "\xEF\xBB\xBF" + std::string(kGood)}) {
        const auto f = parse(text);
        CHECK(f.state == Read::Ok && f.looks.size() == 1 && !f.skipped && !f.more);
        const auto& l = f.looks[0];
        CHECK(l.id == "lk_0001" && l.name == "Night out" && l.who == kLucia && l.whoName == "Lucia" && l.base == 0x0a0b0c0d && l.body.empty());
        CHECK((l.keep == std::vector<uint32_t>{0x11111111, 0x22222222}) && l.off == std::vector<uint32_t>{0x22222222});
        CHECK((l.on == std::vector<Piece>{{0x33333333, 0x44e21c90}, {0x44444444, 10}}));
        CHECK(l.printed && l.needs == std::vector<std::string>{"Varsity jacket"} && l.kits.at(0x33333333) == 0xd7c0cdff);
        CHECK(l.cannot.size() == 1 && l.lacks == std::vector<std::string>{"No hat"} && call(l, 0x33333333) == "Red boots" && call(l, 0x44444444) == "Piece 44444444");
        const auto w = wanted(l, 0x44e21c90);
        CHECK(w.complete && (w.pieces == std::vector<Piece>{{0x11111111, 0x44e21c90}, {0x33333333, 0x44e21c90}, {0x44444444, 10}}));
        CHECK(not_chosen(l, 0x11111111) && !not_chosen(l, 0x33333333));
    }
    // Windows line ends, an empty look list, a last line without its end
    std::string crlf;
    for (const char* c = kGood; *c; ++c) crlf += *c == '\n' ? std::string("\r\n") : std::string(1, *c);
    CHECK(parse(crlf).looks.size() == 1 && parse(crlf).looks[0].name == "Night out" && parse(crlf).looks[0].printed);
    CHECK(parse("furrvi-looks\t1").state == Read::Ok && parse("furrvi-looks\t1\r\n").looks.empty());
    std::string open(kGood);
    open.pop_back();
    CHECK(parse(open).looks.size() == 1);
    // without `whole` the kept pieces stand in, and what is off is not known
    const auto k = parse("furrvi-looks\t1\nlook\ta\nname\tA\nwho\tae2449ef\tJason\nkeep\t1,2,3\noff\t2\non\t3:7\nend\n");
    CHECK(k.looks.size() == 1 && !wanted(k.looks[0], 9).complete && (wanted(k.looks[0], 9).pieces == std::vector<Piece>{{1, 9}, {3, 7}}));
    // a list of everything that lacks a kept piece is not the whole
    const auto h = parse("furrvi-looks\t1\nlook\ta\nname\tA\nkeep\t1,2\nwhole\t1:5\nend\n");
    CHECK(h.looks.size() == 1 && !wanted(h.looks[0], 9).complete);
    // a look that belongs to a Custom Body
    const auto c = parse("furrvi-looks\t1\nlook\ta\nname\tA\ncustombody\tmy hero.character\nend\n");
    CHECK(c.looks.size() == 1 && c.looks[0].body == "my hero.character");
    return 0;
}
static int other_files()
{
    CHECK(parse("").state == Read::NotLooks && parse("\n").state == Read::NotLooks && parse("GTA6CHAR").state == Read::NotLooks);
    CHECK(parse("furrvi-looks 1\n").state == Read::NotLooks && parse("furrvi-looks\t\n").state == Read::NotLooks);
    CHECK(parse("furrvi-looks\tone\n").state == Read::NotLooks && parse("furrvi-looks\t-1\n").state == Read::NotLooks);
    CHECK(parse("furrvi-looks\t0\n").state == Read::NotLooks && parse("furrvi-looks\t99999999999999999999\n").state == Read::NotLooks);
    CHECK(parse("furrvi-looks\t2\nlook\ta\nname\tA\nend\n").state == Read::Newer && parse("furrvi-looks\t2\nlook\ta\nname\tA\nend\n").looks.empty());
    CHECK(parse(std::string(kMaxBytes + 1, 'a')).state == Read::TooBig);
    CHECK(parse(std::string("furrvi-looks\t1\n") + std::string(kMaxBytes - 15, 'x')).state == Read::Ok);
    return 0;
}
static int damaged()
{
    const std::string good(kGood);
    // Cut off anywhere: never a look that is not whole, never a crash. The last line's own "\n" may be missing.
    for (size_t n = 0; n < good.size(); ++n) {
        const auto f = parse(good.substr(0, n));
        const bool whole = n + 1 >= good.size();
        CHECK(f.looks.size() == (whole ? 1u : 0u));
        CHECK(f.state == (n >= good.find('\n') ? Read::Ok : Read::NotLooks));
        CHECK(f.skipped == (f.state == Read::Ok && !whole && n > good.find("look\t") + 3 ? 1 : 0) || n < good.find("name\t"));
    }
    // One bad entry spoils its look, not the others: half a look would dress the character wrongly.
    for (const char* bad : {"on\t33333333", "on\t33333333:", "on\t:44e21c90", "on\tzz:1", "on\t123456789:1", "on\t0:1", "keep\t0", "keep\t12 34", "off\tx",
                            "whole\t1:2:3", "own\t-1", "who\tnobody", "base\tq", "custombody\t..\\up.character", "custombody\tC:\\a.character", "custombody\t\\\\pc\\a.character",
                            "custombody\ta/b.character", "custombody\tNUL", "custombody\t.character", "custombody\ta.character:s", "custombody\ta.exe"}) {
        const auto f = parse("furrvi-looks\t1\nlook\tone\nname\tOne\n" + std::string(bad) + "\nend\nlook\ttwo\nname\tTwo\nend\n");
        CHECK(f.looks.size() == 1 && f.looks[0].name == "Two" && f.skipped == 1);
    }
    // no name, no end before the next look, no id
    CHECK(parse("furrvi-looks\t1\nlook\ta\nend\n").skipped == 1);
    const auto n = parse("furrvi-looks\t1\nlook\ta\nname\tA\nlook\tb\nname\tB\nend\n");
    CHECK(n.looks.size() == 1 && n.looks[0].name == "B" && n.skipped == 1);
    CHECK(parse("furrvi-looks\t1\nlook\t\nname\tA\nend\n").looks.empty());
    CHECK(parse("furrvi-looks\t1\nname\tA\nend\n").looks.empty());  // facts outside a look
    return 0;
}
static int hostile()
{
    // too many pieces in one list, too many looks in one file
    std::string many = "furrvi-looks\t1\nlook\ta\nname\tA\non\t";
    for (int i = 1; i <= 96; ++i) many += (i > 1 ? "," : "") + std::to_string(i) + ":1";
    CHECK(parse(many + "\nend\n").looks.size() == 1 && parse(many + ",97:1\nend\n").looks.empty());
    std::string looks = "furrvi-looks\t1\n";
    for (int i = 0; i < 600; ++i) looks += "look\t" + std::to_string(i) + "\nname\tL" + std::to_string(i) + "\nend\n";
    const auto f = parse(looks);
    CHECK(f.looks.size() == kMaxLooks && f.more && !f.skipped);
    // endless notes and names
    std::string notes = "furrvi-looks\t1\nlook\ta\nname\t" + std::string(5000, 'n') + "\n";
    for (int i = 0; i < 5000; ++i) notes += "lacks\tnote " + std::to_string(i) + "\n";
    for (int i = 1; i < 5000; ++i) notes += "called\t" + std::to_string(i) + "\tx\nkit\t" + std::to_string(i) + "\t1\nown\t" + std::to_string(i) + "\n";
    const auto g = parse(notes + "end\n");
    CHECK(g.looks.size() == 1 && g.looks[0].name.size() == 83 && g.looks[0].lacks.size() == kMaxNotes && g.looks[0].called.size() == 4 * kMaxPieces &&
          g.looks[0].kits.size() == 4 * kMaxPieces && g.looks[0].own.size() == kMaxNotes);
    // text on F5: nothing that breaks its rows, turns its direction or hides
    CHECK(shown("a\x1f" "b|c\x01 d") == "ab c d");
    CHECK(shown("\xE2\x80\xAE" "evil\xE2\x80\x8B name\xEF\xBB\xBF") == "evil name");
    CHECK(shown("\xF3\xA0\x81\x81tag") == "tag" && shown("  two   spaces ") == "two spaces");
    CHECK(shown("caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x98\x80") == "caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x98\x80");
    CHECK(shown("bad\xFF\xC3(\xE2\x82") == "bad?\?(?\?" && shown("\xC0\xAF\xED\xA0\x80") == "?????" && shown("\xF4\x90\x80\x80").find('\xF4') == std::string::npos);
    CHECK(shown(std::string(200, 'x')).size() == 83 && shown(std::string(200, 'x'), 10) == "xxxxxxxxxx..." && shown("").empty());
    // a path from modmee.ini: only a full path on a drive of this PC
    CHECK(local_path("C:\\Users\\Me\\looks.txt") && local_path("d:/studio/looks.txt"));
    for (const char* p : {"", "C:", "C:\\", "C:a.txt", "\\\\pc\\share\\looks.txt", "//pc/share/looks.txt", "\\\\?\\C:\\looks.txt", "\\\\.\\COM1", "looks.txt", "..\\looks.txt",
                          "/etc/passwd", "C:\\a?b", "C:\\a*", "C:\\looks.txt:stream", "1:\\a.txt", "C:\\a\nb"})
        CHECK(!local_path(p));
    CHECK(!local_path("C:\\" + std::string(1000, 'a')));
    // the list of installed garments
    CHECK((garments("\xEF\xBB\xBFVarsity jacket|lucia|a,b\r\n\r\nBoots\r\n|x\n") == std::vector<std::string>{"Varsity jacket", "Boots"}));
    CHECK(garments(std::string(kMaxBytes + 1, 'a')).empty());
    std::string g2;
    for (int i = 0; i < 3000; ++i) g2 += "g" + std::to_string(i) + "|\n";
    CHECK(garments(g2).size() == 1000);
    // modmee.ini
    CHECK(ini("a=1\n ; furrvi_studio=9\nfurrvi_studio = 0 \r\n", "furrvi_studio") == "0" && ini("furrvi_studio=0\nfurrvi_studio=1", "furrvi_studio") == "1");
    CHECK(ini("furrvi_studio2=1\n=3\nfurrvi_studio", "furrvi_studio").empty() && ini("furrvi_looks_file=C:\\a = b.txt\n", "furrvi_looks_file") == "C:\\a = b.txt");
    return 0;
}
// Any bytes at all: every look that comes out can be drawn and worn.
static int noise()
{
    std::mt19937 r(26);
    const std::string good(kGood);
    for (int n = 0; n < 20000; ++n) {
        std::string s = good + good.substr(good.find("look"));
        for (int k = 1 + int(r() % 6); k--;) {
            const size_t at = r() % s.size();
            if (const int how = r() % 3; how == 0) s[at] = char(r());
            else if (how == 1) s.erase(at, r() % 40);
            else s.insert(at, s.substr(r() % s.size(), r() % 60));
        }
        const auto f = parse(s);
        for (const auto& l : f.looks) {
            std::set<uint32_t> seen;
            for (const auto& p : wanted(l, 1).pieces)
                if (!p.item || !seen.insert(p.item).second) return printf("FAIL noise %d\n", n), 1;
            if (l.name.empty() || l.name != shown(l.name) || l.name.find_first_of("|\x1f\n\r\t") != std::string::npos || (!l.body.empty() && !character_file(l.body)))
                return printf("FAIL noise %d: %s\n", n, l.name.c_str()), 1;
        }
    }
    ++done;
    return 0;
}
static void put(const std::filesystem::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }
static int places(const char* tmp)
{
    namespace fs = std::filesystem;
    const fs::path dir = tmp, mod = dir / "mod";
    fs::create_directories(mod);
    unsetenv("APPDATA");
    CHECK(!files(mod, true).there && files(mod).on && config().empty());
    setenv("APPDATA", (dir / "roaming").string().c_str(), 1);
    CHECK(!files(mod, true).there && !files(mod).own);
    const auto looks = dir / "roaming/com.furrvi.launcher/studio/looks";
    fs::create_directories(looks / "looks.txt");  // a folder of that name is not the file
    CHECK(files(mod, true).there && files(mod).studio && !files(mod).saved && files(mod).workshop.empty() && files(mod).characters.empty());
    fs::remove(looks / "looks.txt");
    put(looks / "looks.txt", kGood);
    CHECK(!files(mod).saved);  // asked every five seconds only
    CHECK(files(mod, true).saved && files(mod).looks == looks / "looks.txt" && parse(whole(files(mod).looks, kMaxBytes)).looks.size() == 1);
    put(mod / "modmee.ini", "a=1\nfurrvi_studio=0\n");
    CHECK(!files(mod, true).there && !files(mod).on);
    put(mod / "modmee.ini", "furrvi_studio=1\nfurrvi_looks_file=\\\\pc\\share\\looks.txt\n");
    CHECK(!files(mod, true).saved && files(mod).own && files(mod).looks.empty());
    put(mod / "modmee.ini", "furrvi_looks_file=C:\\nowhere\\looks.txt\n");
    CHECK(!files(mod, true).saved && files(mod).own && files(mod).looks == fs::path("C:\\nowhere\\looks.txt"));
    fs::remove(mod / "modmee.ini");
    CHECK(files(mod, true).saved && !files(mod).own);
    // The Workshop: the folder around the project the F4 menu wears; a relative, network or device path is none.
    const auto active = dir / "roaming/com.furrvi.launcher/studio/body/active.txt";
    fs::create_directories(active.parent_path());
    fs::create_directories(dir / "shop/Ada");
    for (const std::string& line : {(dir / "shop/Ada").string(), "\xEF\xBB\xBF" + (dir / "shop/Ada").string() + "\r\nmore", "  " + (dir / "shop/Ada").string() + "  \n"}) {
        put(active, line);
        CHECK(files(mod, true).workshop == dir / "shop");
    }
    for (const std::string& line : {std::string(), std::string("\n") + (dir / "shop/Ada").string(), std::string("shop/Ada"), std::string("..\\..\\Ada"), std::string("\\\\pc\\shop\\Ada"),
                                    std::string("\\\\?\\C:\\shop\\Ada"), std::string("C:\\nowhere\\Ada"), (dir / "gone/Ada").string(), std::string(5000, 'a'), std::string("\0/tmp", 5)}) {
        put(active, line);
        CHECK(files(mod, true).workshop.empty() && files(mod).there);
    }
    put(mod / "modmee.ini", "furrvi_workshop=" + (dir / "shop").string() + "\n");
    CHECK(files(mod, true).workshop == dir / "shop");
    fs::remove(active);
    fs::remove_all(dir / "roaming");
    CHECK(files(mod, true).workshop == dir / "shop" && files(mod).studio && files(mod).there && !files(mod).saved);
    for (const char* v : {"\\\\pc\\share", "shop", "..", "\\\\.\\PhysicalDrive0", "C:shop", "C:\\nowhere"}) {
        put(mod / "modmee.ini", std::string("furrvi_workshop=") + v + "\n");
        CHECK(files(mod, true).workshop.empty() && !files(mod).there);
    }
    fs::remove(mod / "modmee.ini");
    // VicePeds characters: beside the mod, or where its own variable says; only when there is one.
    CHECK(!files(mod, true).there);
    fs::create_directories(mod / "Custom Characters/loader");
    put(mod / "Custom Characters/loader/list.txt", "x");
    CHECK(!files(mod, true).there && files(mod).characters.empty());
    put(mod / "Custom Characters/a.character", "x");
    CHECK(files(mod, true).there && !files(mod).studio && files(mod).characters == mod / "Custom Characters");
    fs::create_directories(dir / "peds");
    put(dir / "peds/b.character", "x");
    setenv("FURRVI_VICEPEDS_DIR", (dir / "peds").string().c_str(), 1);
    CHECK(files(mod, true).characters == dir / "peds");
    unsetenv("FURRVI_VICEPEDS_DIR");
    put(mod / "modmee.ini", "furrvi_studio=0\nfurrvi_workshop=" + (dir / "shop").string() + "\n");
    CHECK(!files(mod, true).there && files(mod).workshop.empty() && files(mod).characters.empty());
    fs::remove(mod / "modmee.ini");
    CHECK(utf8("C:\\caf\xC3\xA9") == fs::path("C:\\caf\xC3\xA9") && !utf8("C:\\caf\xE9").empty());  // (Windows' library refuses the second: furrvi_windows.inc)
    put(dir / "big", std::string(70000, 'b'));
    CHECK(whole(dir / "big", 100).size() == 101 && whole(dir / "big", 70000).size() == 70000 && whole(dir / "none", 10).empty() && whole(dir, 10).empty());
    return 0;
}
int main(int, char** a)
{
    if (good_file() || other_files() || damaged() || hostile() || noise() || places(a[1])) return 1;
    printf("PASS %d checks on FurrVI Studio's looks file: good, newer, cut off at every byte, damaged, hostile, 20000 random\n", done);
}

// The reader of FurrVI Studio's projects and VicePeds characters (gs_furrvi.hpp) for tests/furrvi_projects.py:
//   open PATH...       one line per path: what|sex|kind|ok|name|problem|notes|model
//   list FOLDER 0|1    the projects (0) or characters (1) in a folder
//   source FILE TO     the model out of a .character file
//   joints MODEL JOB   the model as pack.py gets it
//   names              which written paths stay inside a project, what a game piece and a joint are, which marked folders are real
//   read MODEL TO      the points, triangles, colours and weights the importer sees in a model of one part
//   hurt FILE JOB      FILE cut off everywhere and changed at random: always one sentence or a whole answer
#include "garment_studio/gs_furrvi.hpp"
#include <cstdio>
using namespace mgs;
using namespace mgs::studio;

static std::string one(std::string s)
{
    for (auto& c : s)
        if (c == '\n' || c == '|') c = '/';
    return s;
}
static bool sound(const Project& p)
{
    // a sentence for the player: ends with a full stop, no path, no line break
    const auto plain = [](const std::string& s) { return s.empty() || (s.size() < 200 && s.back() == '.' && s.find_first_of("/\\\n\r\t") == std::string::npos); };
    bool good = plain(p.problem) && (p.problem.empty() || p.model.empty()) && p.sex >= 0 && p.sex <= 2 && p.name.size() < 400 && p.ok() == !p.model.empty();
    for (const auto& n : p.notes) good = good && plain(n);
    return good;
}
static int names()
{
    int bad = 0;
    const auto expect = [&](const char* s, bool good) {
        const bool is = !below("/project", s).empty();
        if (is != good) printf("FAIL %s: %d\n", s, is), ++bad;
    };
    for (const char* s : {"build\\character.glb", "build/character.glb", "fitted.glb", "a/b/c/d.tex", "con_man.glb", "com10.glb", "x.con", "\xC3\xBC" "ber.glb", "a b.glb"}) expect(s, true);
    for (const char* s : {"", ".", "..", "../x.glb", "..\\x.glb", "build\\..\\..\\x.glb", "/etc/passwd", "\\\\server\\share\\x.glb", "//server/x.glb", "C:\\x.glb", "C:x.glb", "c:/x.glb",
                          "x.glb:stream", "\\\\?\\C:\\x.glb", "\\\\.\\pipe\\x", "\\??\\C:\\x", "con", "CON.glb", "build\\nul", "build\\NUL.glb", "prn.tar.gz", "aux", "com1", "COM1.glb", "lpt9.txt",
                          "com\xC2\xB9.glb", "conin$", "CONOUT$.x", "nul .glb", "a//b", "a\\\\b", "a/", "x.glb.", "x.glb ", "build /x.glb", "a\nb", "a\tb", "what?.glb", "*.glb", "a|b", "<a>", "a\"b", "a\x7F"})
        expect(s, false);
    expect(std::string(261, 'a').c_str(), false);
    expect((std::string(201, 'a') + "/x").c_str(), false);
    // the kind of clothing out of the game piece's name
    const std::pair<const char*, Kind> kinds[] = {
        {"shoesflipflops_fr1_007_low_fh_full", Kind::Shoes}, {"bootscowboy_mr1_000", Kind::Shoes}, {"shortsjeans_mr1_000_slim_lw_mid_full", Kind::Bottom},
        {"jeansbootcut_fr1_001", Kind::Bottom}, {"undiesswimming_fr1_002", Kind::Bottom}, {"tshirtbaggy_mr1_000", Kind::Top}, {"shirtdress_mr1_000", Kind::Top},
        {"dresscocktail_fr1_000", Kind::Full}, {"backpacktank_mr1_000", Kind::Bag}, {"specssquare_mr1_005", Kind::Glasses}, {"hatcapcasual_mr1_000", Kind::Hat},
        {"cs_rafa_jacketbomber_mr1_000_regular_o_hl_long_full", Kind::Top}, {"cs_anna_hatbucket_fr1_000", Kind::Hat}, {"", Kind::Top}, {"_mr1_", Kind::Top}, {"brabikini_fr1_000", Kind::Top}};
    for (const auto& [host, kind] : kinds)
        if (kind_of(host) != kind) printf("FAIL kind of %s: %s\n", host, kind_key(kind_of(host))), ++bad;
    // game bone names
    const std::pair<const char*, const char*> bones[] = {{"SKEL_L_Hand", "l_hand"}, {"Armature|bm_l_hand", "l_hand"}, {"rig:SKEL_Spine5", "spine5"}, {"Hips", ""}, {"mixamorig:Hips", ""}, {"", ""}};
    for (const auto& [name, is] : bones)
        if (game_joint(name) != is) printf("FAIL bone %s\n", name), ++bad;
    // Documents and Desktop in OneDrive are real folders; what is online only, links and everything else marked are not read
    const struct { uint32_t attributes, tag; bool real; } marks[] = {
        {0x410, 0x9000601a, true}, {0x80411, 0x9000001a, true}, {0x420, 0x9000f01a, true}, {0x501620, 0x9000601a, false}, {0x400410, 0x9000101a, false},
        {0x410, 0xa000000c, false}, {0x410, 0xa0000003, false}, {0x420, 0x8000001b, false}, {0x410, 0x9000001c, false}, {0x410, 0x8000001a, false}, {0x410, 0, false}};
    for (const auto& m : marks)
        if (cloud_copy(m.attributes, m.tag) != m.real) printf("FAIL mark %08x of %08x\n", unsigned(m.tag), unsigned(m.attributes)), ++bad;
    return bad;
}
static int hurt(const fs::path& file, const fs::path& dir)
{
    // `file` is one of a project's files (or a .character); the project is what open() says about it
    const auto good = read_file(file, kCharacter);
    const bool packed = lower(u8(file.extension())) == ".character";
    fs::path project = file.parent_path();
    if (u8(project.filename()) == "build") project = project.parent_path();
    const fs::path target = packed ? file : project;
    int bad = 0;
    size_t opened = 0, refused = 0;
    const auto put_back = [&](const std::vector<uint8_t>& d) {
        std::ofstream f(file, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
    };
    const auto look = [&](const char* what, size_t at) {
        const Project p = studio::open(target);
        ++(p.ok() ? opened : refused);
        if (!sound(p)) printf("FAIL %s at %zu: %s\n", what, at, p.problem.c_str()), ++bad;
        if (packed && p.ok()) {
            try {
                copy_source(file, dir / "out.glb");
            } catch (const Error& e) {
                if (std::string(e.what()).back() != '.') printf("FAIL %s at %zu: %s\n", what, at, e.what()), ++bad;
            }
        }
    };
    const size_t n = good.size(), step = std::max<size_t>(1, n / 300);
    for (size_t k = 0; k < n && bad < 5; k += k < 64 ? 1 : step) {
        put_back({good.begin(), good.begin() + ptrdiff_t(k)});
        look("cut", k);
    }
    std::mt19937 rng(1221);
    const size_t front = std::min<size_t>(n, 600);
    for (size_t k = 0; k < 1500 && bad < 5; ++k) {
        auto d = good;
        for (size_t i = 0, m = 1 + rng() % 4; i < m; ++i) {
            const size_t at = rng() % front;
            switch (rng() % 4) {
            case 0: d[at] = uint8_t(rng()); break;
            case 1: d[at] ^= uint8_t(1u << (rng() % 8)); break;
            case 2: d[at] = "\"\\{}[],:0-9.eE"[rng() % 14]; break;
            default: d[at] = uint8_t(rng() % 2 ? 0xFF : 0); break;
            }
        }
        put_back(d);
        look("change", k);
    }
    put_back(good);
    if (!studio::open(target).ok()) puts("FAIL the good file no longer opens"), ++bad;
    printf("hurt %s: %zu opened, %zu refused, %d bad\n", u8(file.filename()).c_str(), opened, refused, bad);
    return bad;
}
int main(int argc, char** argv)
{
    const std::string cmd = argc > 1 ? argv[1] : "";
    try {
        if (cmd == "names") return names() ? 1 : (puts("names ok"), 0);
        if (cmd == "open") {
            for (int i = 2; i < argc; ++i) {
                const Project p = studio::open(from_u8(argv[i]));
                std::string notes;
                for (const auto& n : p.notes) notes += (notes.empty() ? "" : " ") + n;
                printf("%s|%d|%s|%d|%s|%s|%s|%s\n", what_label(p.what), p.sex, kind_key(p.kind), p.ok(), one(p.name).c_str(), one(p.problem).c_str(), one(notes).c_str(), u8(p.model).c_str());
                if (!sound(p)) return puts("FAIL not a sentence for a player"), 1;
            }
            return 0;
        }
        if (cmd == "list" && argc == 4) {
            for (const auto& p : studio::list(from_u8(argv[2]), argv[3][0] == '1')) puts(u8(p.filename()).c_str());
            return 0;
        }
        if (cmd == "source" && argc == 4) return copy_source(from_u8(argv[2]), from_u8(argv[3])), 0;
        if (cmd == "joints" && argc == 4) {
            const fs::path src = from_u8(argv[2]);
            printf("%d %s\n", on_game_skeleton(read_glb(src).doc), u8(with_joints(src, from_u8(argv[3]))).c_str());
            return 0;
        }
        if (cmd == "read" && argc == 4) {
            const auto s = src::read(from_u8(argv[2]), {});
            if (s.parts.size() != 1 || s.pictures.size() != 1 || !s.notes.empty()) return puts("FAIL not one whole part with one picture"), 1;
            const auto& p = s.parts[0];
            const auto& im = s.pictures[0];
            std::vector<uint8_t> d;
            const auto place = [](float at, uint32_t n) { return std::min(n - 1, uint32_t(std::max(0.f, at) * float(n))); };
            for (size_t v = 0; v < p.pos.size(); ++v) {
                for (float x : p.pos[v]) push<float>(d, x);
                for (float x : p.nrm[v]) push<float>(d, x);
                for (float x : p.uv[v]) push<float>(d, x);
                const auto& c = im.px[size_t(place(p.uv[v][1], im.h)) * im.w + place(p.uv[v][0], im.w)];
                for (size_t k = 0; k < 4; ++k) push<uint8_t>(d, c[k]);
                std::vector<float> of(s.bones.size());
                for (size_t k = 0; k < 8; ++k) of[p.joints[v][k]] += p.weights[v][k];
                for (float x : of) push<float>(d, x);
            }
            for (uint32_t i : p.idx) push<uint32_t>(d, i);
            write_file_atomic(from_u8(argv[3]), d);
            printf("%zu %zu", p.pos.size(), p.triangles());
            for (const auto& b : s.bones) printf(" %s", b.name.c_str());
            return puts(""), 0;
        }
        if (cmd == "hurt" && argc == 4) return hurt(from_u8(argv[2]), from_u8(argv[3])) ? 1 : 0;
    } catch (const Error& e) {
        printf("refused: %s\n", e.what());
        return 3;
    }
    return puts("usage"), 2;
}

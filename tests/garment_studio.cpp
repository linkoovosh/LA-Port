// Garment Studio offline checks (Linux, clang, ASan/UBSan). Driven by tests/garment_studio.py.
//   unit                         codec, hashes, JSON, bones, limb mapping, plan and fit files
//   hashes NAME...               joaat and name64 per name (compared with the Python originals)
//   preview FIT.mgf OUT.png      the F5 preview picture of a fitted garment
//   replay HELPER PLUGINS FIXTURES GAME   F5 -> Clothes -> Custom clothing, with the real converter
#include "garment_studio/gs_ui.hpp"
#include "garment_studio/gs_wear.hpp"
#include <cassert>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

using namespace mgs;
#define CHECK(c)                                                                \
    do {                                                                        \
        if (!(c)) {                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);        \
            exit(1);                                                            \
        }                                                                       \
    } while (0)

static void put_text(const fs::path& p, const std::string& t)
{
    write_file_atomic(p, reinterpret_cast<const uint8_t*>(t.data()), t.size());
}

static int unit()
{
    CHECK(joaat("SKEL_Pelvis") == 0x8133de19u);
    CHECK(joaat("skel_pelvis") == joaat("SKEL_PELVIS"));
    CHECK(sha256_hex(std::string("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256_hex(std::string()) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256_hex(std::string("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(crc32(reinterpret_cast<const uint8_t*>("123456789"), 9) == 0xCBF43926u);
    CHECK(adler32(reinterpret_cast<const uint8_t*>("Wikipedia"), 9) == 0x11E60398u);
    puts("PASS hashes: joaat (SKEL_Pelvis 8133de19), SHA-256, CRC-32, Adler-32 vectors");
    // JSON
    {
        auto v = json::parse(R"({"a":[1,2.5,-3e2],"s":"xé\"\\\n","t":true,"n":null,"o":{"k":"v"}})");
        CHECK(v["a"].size() == 3 && v["a"][2].num() == -300 && v["s"].str() == "x\xc3\xa9\"\\\n" && v["t"].b && v["o"]["k"].str() == "v");
        CHECK(v["a"][1].index() == -1 && v["a"][0].index() == 1);
        int refused = 0;
        for (const char* bad : {"{", "[1,]", "{\"a\" 1}", "\"\x01\"", "[1] x", "nan", "{\"a\":01e}"})
            try {
                json::parse(bad);
            } catch (const Error&) {
                ++refused;
            }
        CHECK(refused == 7);
        std::string deep(100, '[');
        deep += std::string(100, ']');
        bool deep_refused = false;
        try {
            json::parse(deep);
        } catch (const Error&) {
            deep_refused = true;
        }
        CHECK(deep_refused);
    }
    puts("PASS JSON: values, escapes, 7 damaged texts and a 100-deep nesting refused");
    // modmee.ini import_conv, as the game's Host reads it (read only)
    {
        const std::string ini = "[modmee]\r\nenabled=0\r\nadditem=1\r\nimport_swap=1\r\n# import_conv=C:\\old\\conv.exe\r\n"
                                "import_conv = \"D:\\Tools\\AutoFit 2\\conv.exe\"\r\nlayered_clothing=0\r\n; import_conv=x\r\n";
        CHECK(ref::ini_value(ini, "import_conv") == "D:\\Tools\\AutoFit 2\\conv.exe");
        CHECK(ref::ini_value(ini, "layered_clothing") == "0" && ref::ini_value(ini, "enabled") == "0" && ref::ini_value(ini, "missing").empty());
        CHECK(ref::ini_value("import_conv=a\nimport_conv='b c'\n", "import_conv") == "b c");  // (the last line wins)
        CHECK(ref::converter_hints({}).empty() && ref::converter_hints("/no/such/folder/conv.exe").empty());
    }
    puts("PASS modmee.ini import_conv read (quotes, comments, CRLF, last line wins); no folder, no hint");
    // bones by their names (Vice City Studio's own test vectors)
    {
        using namespace mgs::body;
        auto is = [](const char* n, int j, int s) {
            auto k = fit::joint(n);
            if (!k || k->first != j || k->second != s) {
                fprintf(stderr, "joint %s\n", n);
                exit(1);
            }
        };
        is("mixamorig:LeftUpLeg", Thigh, 1);
        is("mixamorig:RightLeg", Calf, 2);
        is("mixamorig:LeftForeArm", Forearm, 1);
        is("mixamorig:Hips", Hips, 0);
        is("LeftArm", Arm, 1);
        is("RightShoulder", Clavicle, 2);
        is("Spine2", Spine, 0);
        is("J_Bip_L_UpperArm", Arm, 1);
        is("J_Bip_C_Hips", Hips, 0);
        is("upperarm_r", Arm, 2);
        is("lowerarm_l", Forearm, 1);
        is("calf_l", Calf, 1);
        is("ball_r", Toe, 2);
        is("SKEL_L_UpperArm", Arm, 1);
        is("thigh.L", Thigh, 1);
        is("CC_Base_R_Foot", Foot, 2);
        for (const char* n : {"LeftArm_TWIST0", "LeftHandThumb1", "Armature", "LeftKnee_Corrective", "Root", "HeadTop_End"})
            CHECK(!fit::joint(n));
    }
    puts("PASS bone names: 16 rigs' names told, 6 helpers left alone");
    // a limb lands on the body (Vice City Studio's test, in the clothing space: z up)
    {
        using namespace mgs::body;
        Joints from{{{Thigh, 1}, {0.1f, 0, 90}}, {{Thigh, 2}, {-0.1f, 0, 90}}, {{Neck, 0}, {0, 0, 150}}, {{Arm, 1}, {20, 0, 140}},
                    {{Arm, 2}, {-20, 0, 140}}, {{Forearm, 1}, {50, 0, 140}}, {{Hand, 1}, {75, 0, 140}}};
        Joints to{{{Thigh, 1}, {0.1f, 0, 0}}, {{Thigh, 2}, {-0.1f, 0, 0}}, {{Neck, 0}, {0, 0, 0.55f}}, {{Arm, 1}, {0.18f, 0, 0.45f}},
                  {{Arm, 2}, {-0.18f, 0, 0.45f}}, {{Forearm, 1}, {0.4f, 0, 0.25f}}, {{Hand, 1}, {0.56f, -0.1f, 0.1f}}};
        const auto w = fit::ways(from, to);
        CHECK(w.has_value());
        for (int j : {Arm, Forearm, Hand}) {
            const V3 p = w->at({j, 1}).place(from.at({j, 1}));
            CHECK(len(sub(p, to.at({j, 1}))) < 1e-4f);
        }
        CHECK(len(sub(w->at({Arm, 1}).place(from.at({Forearm, 1})), to.at({Forearm, 1}))) < 1e-4f);
        CHECK(len(sub(w->at({Spine, 0}).place(from.at({Neck, 0})), to.at({Neck, 0}))) < 1e-4f);
    }
    puts("PASS limbs land on the body: shoulder, elbow, wrist and neck to the millimetre");
    // the plan: written, read, refused when out of range
    {
        Plan p;
        p.source = "/tmp/a b/shirt.glb";
        p.source_sha256 = std::string(64, 'a');
        p.source_size = 12345;
        p.sex = 1, p.kind = Kind::Bottom, p.parts = {3, 0, 3}, p.colours = 5;
        p.adjust.size = 1.1f, p.adjust.offset = {0.01f, -0.02f, 0.03f}, p.adjust.yaw = 12;
        p.region_rgb[2] = 0x123456;
        p.label = "My \"shorts\" | x";
        const Plan q = parse_plan(p.text());
        CHECK(q.source == p.source && q.sex == 1 && q.kind == Kind::Bottom && q.parts == std::vector<int>({0, 3}) && q.colours == 5 &&
              std::fabs(q.adjust.size - 1.1f) < 1e-4f && std::fabs(q.adjust.offset[2] - 0.03f) < 1e-4f && q.region_rgb[2] == 0x123456 &&
              q.label.find('|') == std::string::npos);
        CHECK(p.shape_key() == q.shape_key());
        Plan c = q;
        c.region_rgb[0] = 0xff0000;
        c.label = "other";
        CHECK(c.shape_key() == q.shape_key());  // colours and names do not change the shape
        c.adjust.size = 1.2f;
        CHECK(c.shape_key() != q.shape_key());
        int refused = 0;
        for (const char* line : {"size 9", "colours 9", "sex 3", "kind cape", "region 8 FFFFFF", "offset 1 0 0", "turn 0 120 0", "parts -1", "unknown x"}) {
            std::string t = p.text();
            t.insert(t.rfind("end\n"), std::string(line) + "\n");
            try {
                parse_plan(t);
            } catch (const Error&) {
                ++refused;
            }
        }
        CHECK(refused == 9);
    }
    puts("PASS plan: round trip, shape key ignores colours and names, 9 out-of-range lines refused");
    // the fitted file: round trip and damage
    {
        Fitted f;
        f.sex = 2, f.kind = Kind::Top, f.posed = true;
        f.pos = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
        f.nrm = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
        f.uv = {{0, 0}, {1, 0}, {0, 1}};
        f.region = {0, 0, 1};
        f.weld = {0, 1, 2};
        f.joint = {{1, 0, 0, 0}, {1, 0, 0, 0}, {2, 0, 0, 0}};
        f.weight = {{1, 0, 0, 0}, {1, 0, 0, 0}, {1, 0, 0, 0}};
        f.idx = {0, 1, 2};
        f.colours = f.auto_colours = {{1, 2, 3}, {4, 5, 6}};
        f.region_area = {0.3f, 0.1f};
        f.body_pos = {{0, 0, 0}, {0, 0, 1}, {1, 0, 0}};
        f.body_idx = {0, 1, 2};
        auto d = mgf_write(f);
        const Fitted g = mgf_read(d);
        CHECK(g.pos == f.pos && g.region == f.region && g.colours == f.colours && g.body_idx == f.body_idx && g.posed && g.sex == 2);
        d[40] ^= 1;
        bool refused = false;
        try {
            mgf_read(d);
        } catch (const Error&) {
            refused = true;
        }
        CHECK(refused);
    }
    puts("PASS fitted file: round trip, a changed byte refused");
    // quantised positions and octahedral normals
    {
        std::vector<V3> s = {{-0.4f, -1.1f, -0.2f}, {0.5f, 0.6f, 0.3f}, {0.01f, 0.02f, 0.03f}};
        const auto q = zdd::fit_quantiser(s);
        for (const auto& p : s) {
            const V3 back = zdd::decode_position(zdd::encode_position(p, q), q.base, q.step);
            CHECK(len(sub(back, p)) < 2e-5f);
        }
        for (V3 n : {V3{0, 0, 1}, V3{0, 0, -1}, V3{1, 0, 0}, V3{0.3f, -0.4f, -0.87f}, V3{-0.7f, 0.7f, 0.1f}})
            CHECK(dot(zdd::octa_decode(zdd::octa_encode(unit(n))), unit(n)) > 0.999f);
        CHECK(zdd::half_to_float(zdd::float_to_half(1.5f)) == 1.5f && std::fabs(zdd::half_to_float(zdd::float_to_half(0.3f)) - 0.3f) < 1e-3f);
    }
    puts("PASS quantised positions, octahedral normals and half floats");
    // the mannequin: closed, outward, skinned to the body palette names
    for (int sex : {1, 2}) {
        const auto b = body::mannequin(sex);
        CHECK(b.pos.size() > 500 && b.tris.size() > 1000 && b.palette.size() >= 11);
        body::Grid g;
        g.build(b);
        const auto inside = g.closest({0, 0, 0.2f});
        const auto outside = g.closest({0, -0.5f, 0.2f}, 0.8f);
        CHECK(inside.tri >= 0 && inside.sd < 0 && outside.tri >= 0 && outside.sd > 0);
        for (const auto& w : b.weight)
            CHECK(std::fabs(w[0] + w[1] + w[2] + w[3] - 1) < 1e-4f);
    }
    puts("PASS built-in bodies of both leads: inside negative, outside positive, weights sum to one");
    // the game folder (0.41.1): where F5 looks, in order, and what vicerpf is asked
    {
        namespace gf = gamefiles;
        CHECK(gf::vodka_launcher_game_dir("\xEF\xBB\xBF{\"paths\":{\"gameDir\":\"D:\\\\G\"}}") == "D:\\G");
        CHECK(gf::vodka_launcher_game_dir("{\"paths\":{}}").empty() && gf::vodka_launcher_game_dir("not json").empty());
        const fs::path root = fs::temp_directory_path() / ("mgs-gamefiles-" + std::to_string(getpid()));
        fs::remove_all(root);
        const fs::path vodka = root / "vodka", game = root / "game", other = root / "other";
        fs::create_directories(vodka / "mods");
        fs::create_directories(game / "mods");
        fs::create_directories(other);
        put_text(game / "packs.rpf", std::string("x"));
        put_text(vodka / "launcher-config.json", "{\"paths\":{\"gameDir\":\"" + u8(game) + "\"}}");
        gf::Inputs in;
        in.exe_dir = vodka;
        in.modules = {vodka / "mods"};
        in.cwd = vodka / "mods" / "";
        in.launcher_configs = {vodka / "launcher-config.json"};
        auto ps = gf::places(in);
        CHECK(ps.size() == 4 && ps[0].dir == vodka && ps[1].dir == vodka / "mods" && ps[2].dir == root && ps[3].dir == game);
        CHECK(ps[3].from == "Vodka's launcher settings");
        auto f = gf::find(in);
        CHECK(f.dir == game && f.from == "Vodka's launcher settings");
        in.vodka_env = {game};  // LARP_GAME_DIR comes before the launcher's settings
        f = gf::find(in);
        CHECK(f.dir == game && f.from == "Vodka's game folder");
        in.vodka_env.clear(), in.launcher_configs.clear();
        CHECK(gf::find(in).dir.empty());
        in.ini_game_dir = game;
        f = gf::find(in);
        CHECK(f.dir == game && f.from == "modmee.ini game_dir");
        in.exe_dir = game;  // (the plain game: its own folder first)
        CHECK(gf::find(in).from == "the program's folder");
        CHECK(gf::chosen_game_dir(game) == game && gf::chosen_game_dir(game / "mods") == game && gf::chosen_game_dir(other).empty());
        CHECK(gf::chosen_game_dir(fs::path("relative")).empty());
        fs::remove_all(root);
        CHECK(gf::archive_arg(fs::path("/g/"), "packs.rpf\\packs/base") == "/g/packs.rpf/packs/base");
        const auto ls = gf::ls_args(fs::path("/g/game_scarlett_master.exe"), "/g/packs.rpf/a.rpf");
        CHECK((ls == std::vector<std::string>{"--json", "--exe", "/g/game_scarlett_master.exe", "ls", "/g/packs.rpf/a.rpf"}));
        CHECK((gf::ls_args({}, "/a") == std::vector<std::string>{"--json", "ls", "/a"}));
        CHECK((gf::extract_args({}, "/a.rpf", "b.zdd", fs::path("/o")) == std::vector<std::string>{"extract", "/a.rpf/b.zdd", "-o", "/o"}));
        int v[3];
        CHECK(gf::parse_version("vicerpf 0.3.12\n", v) && v[0] == 0 && v[1] == 3 && v[2] == 12 && gf::version_ok(v) && gf::version_text(v) == "0.3.12");
        CHECK(gf::parse_version("vicerpf 0.2.1", v) && gf::version_ok(v));
        CHECK(gf::parse_version("vicerpf 0.2.0", v) && !gf::version_ok(v));
        CHECK(gf::parse_version("vicerpf 1.0.0-beta", v) == false && !gf::parse_version("error: unknown flag", v));
        CHECK(gf::said("{\"a\":1}\nreading\nerror: opening packs.rpf: denied (os error 5)\nCaused by: x\n") == "error: opening packs.rpf: denied (os error 5)");
        CHECK(gf::said("one\ntwo\nthree\n") == "two / three" && gf::said(std::string(400, 'x')).size() == 300);
        // an extract that failed (0.41.2): vicerpf 0.7.0 prints the entry's reason, the tally, then "error: 1 entries failed"
        CHECK(gf::said("packs.rpf/a.rpf/b.zdd: no key 0x10000001 in the executable\n0 extracted, 1 failed\nerror: 1 entries failed\n") ==
              "packs.rpf/a.rpf/b.zdd: no key 0x10000001 in the executable / error: 1 entries failed");
        CHECK(gf::said("0 extracted, 1 failed\nerror: 1 entries failed\n") == "error: 1 entries failed");
        CHECK(gf::said("reading\nerror: x.rpf: no archive file in this path\n") == "error: x.rpf: no archive file in this path");
        CHECK(gf::locked("error: ... (os error 32)") && gf::locked("being used by another process") && !gf::locked("error: no keys"));
        CHECK(gf::mask_home("C:\\Users\\Pat\\vicerpf.exe failed", "c:\\users\\pat") == "%USERPROFILE%\\vicerpf.exe failed");
        CHECK(gf::mask_home("short", "C:\\") == "short");
        const std::string w1 = "giletlifevest_mr1_000_regular_c_full_ws20+hi", w2 = "hand_000_r";
        const std::string rows = "{\"path\":\"x/a.zdd\",\"name\":\"GILETLIFEVEST_MR1_000_REGULAR_C_FULL_WS20+HI\",\"hash\":\"0\",\"type\":\"zdd\",\"virtual\":77}\n"
                                 "{\"path\":\"x/b\",\"name\":null,\"hash\":\"" + hex64(name64(w2)) + "\",\"type\":\"zdd\",\"virtual\":null}\n"
                                 "{\"path\":\"x/c\",\"name\":\"hand_000_r\",\"hash\":\"1\",\"type\":\"ytd\"}\nnot json\n";
        const auto m = gf::match_rows(rows, {w1, w2});
        CHECK(m.size() == 2 && m.at(w1).virt == 77 && m.at(w2).virt == 0 && m.at(w2).hash == hex64(name64(w2)));
        const fs::path x = fs::temp_directory_path() / ("mgs-extracted-" + std::to_string(getpid()));
        fs::remove_all(x);
        fs::create_directories(x / "sub");
        put_text(x / "sub" / (hex64(name64(w2)) + ".zdd"), std::string("h"));
        CHECK(gf::extracted(x, w2).filename() == hex64(name64(w2)) + ".zdd");
        CHECK(gf::extracted(x, w1) == x / "sub" / (hex64(name64(w2)) + ".zdd"));  // (the only file there)
        put_text(x / (w1 + ".zdd"), std::string("n"));
        CHECK(gf::extracted(x, w1) == x / (w1 + ".zdd") && gf::extracted(x, "other").empty());
        fs::remove_all(x);
    }
    puts("PASS game folder: Vodka's places in order without repeats, the chooser (and <game>\\mods), vicerpf's argument form, version, errors, rows by name or hash");
    // the game folder from vodka.exe's own command line (0.41.2): `vodka.exe run <game>\game_scarlett_master.exe ...`
    {
        namespace gf = gamefiles;
        using V = std::vector<std::string>;
        // the C runtime's rules: the table in learn.microsoft.com/cpp/c-language/parsing-c-command-line-arguments
        CHECK((gf::command_line_args(R"x(p "a b c" d e)x") == V{"p", "a b c", "d", "e"}));
        CHECK((gf::command_line_args(R"x(p "ab\"c" "\\" d)x") == V{"p", "ab\"c", "\\", "d"}));
        CHECK((gf::command_line_args(R"x(p a\\\b d"e f"g h)x") == V{"p", R"x(a\\\b)x", "de fg", "h"}));
        CHECK((gf::command_line_args(R"x(p a\\\"b c d)x") == V{"p", R"x(a\"b)x", "c", "d"}));
        CHECK((gf::command_line_args(R"x(p a\\\\"b c" d e)x") == V{"p", R"x(a\\b c)x", "d", "e"}));
        CHECK((gf::command_line_args(R"x(p a"b"" c d)x") == V{"p", R"x(ab" c d)x"}));
        // the program's name: quotes allowed, no escapes; an empty argument; tabs; a quote left open
        CHECK((gf::command_line_args(R"x("C:\Program Files\V\vodka.exe" "" x "y z)x") == V{R"x(C:\Program Files\V\vodka.exe)x", "", "x", "y z"}));
        CHECK((gf::command_line_args("p\ta\t\tb ") == V{"p", "a", "b"}) && (gf::command_line_args("") == V{""}));
        // Vodka's own forms (skuza-oss/vodka v0.8.1). The launcher: Rust's Command always quotes the program and quotes an
        // argument with a space; play() = run <gameDir>\game_scarlett_master.exe --execute, then --console, the budgets,
        // "--" and -skipToIIS (launcher/src-tauri/src/platform/windows/launch.rs, process/environment.rs).
        const auto dir = [](const std::string& line) { return gf::run_game_dir(gf::command_line_args(line)); };
        CHECK(dir(R"x("C:\Games\vodka-win64\vodka.exe" run "D:\Games\GTA VI\game_scarlett_master.exe" --execute --console series-s --stream-budget 4096 -- -skipToIIS)x") ==
              R"x(D:\Games\GTA VI)x");
        CHECK(dir(R"x("C:\Vodka\vodka.exe" run D:\Dumps\GTA6\game_scarlett_master.exe --execute --console series-x --)x") == R"x(D:\Dumps\GTA6)x");
        // README: .\vodka.exe run 'F:\Games\Xbox Series Title\game_scarlett_master.exe' --execute --console series-s
        CHECK(dir(R"x("C:\Games\vodka-win64\vodka.exe" run "F:\Games\Xbox Series Title\game_scarlett_master.exe" --execute --console series-s)x") ==
              R"x(F:\Games\Xbox Series Title)x");
        // Linux: linux/run.sh runs vodka.exe under Wine with Z:\ paths (wine_path), the same "run <exe> ... --" form
        CHECK(dir(R"x(Z:\opt\vodka-win64\vodka.exe run "Z:\srv\games\GTA VI\game_scarlett_master.exe" --execute --console series-s -- -skipToIIS)x") ==
              R"x(Z:\srv\games\GTA VI)x");
        CHECK(dir(R"x("C:\V\vodka.exe" run "E:\GTA VI\GAME_SCARLETT_MASTER.EXE" --execute)x") == R"x(E:\GTA VI)x");  // (any case)
        CHECK(dir(R"x("C:\V\vodka.exe" run D:\game_scarlett_master.exe)x") == R"x(D:\)x");
        CHECK(dir(R"x("C:\V\vodka.exe" run "..\GTA VI\game_scarlett_master.exe" --execute)x") == R"x(..\GTA VI)x");
        // not the game: no exe, another exe, or the title's own arguments after "--"
        CHECK(dir(R"x("C:\V\vodka.exe" config)x").empty() && dir(R"x(D:\G\game_scarlett_master.exe -skipToIIS)x").empty());
        CHECK(dir(R"x("C:\V\vodka.exe" run D:\A\other.exe --execute -- D:\B\game_scarlett_master.exe)x").empty());
        // where it goes: after LARP_GAME_DIR / VICTORY_GAME_DIR (unchanged when the launcher set them), before the rest
        const fs::path root = fs::temp_directory_path() / ("mgs-runline-" + std::to_string(getpid()));
        fs::remove_all(root);
        const fs::path vodka = root / "vodka-win64", game = root / "GTA VI", other = root / "other";
        fs::create_directories(vodka / "plugins");
        fs::create_directories(game);
        fs::create_directories(other);
        put_text(game / "packs.rpf", std::string("x"));
        put_text(other / "packs.rpf", std::string("y"));
        const std::string vexe = "\"" + u8(vodka / "vodka.exe") + "\"";
        gf::Inputs in;
        in.exe_dir = vodka;
        in.modules = {vodka, vodka / "plugins"};
        in.cwd = vodka;
        CHECK(gf::find(in).dir.empty());  // (0.41.1 without the launcher: nothing)
        in.command_line = vexe + " run \"" + u8(game / "game_scarlett_master.exe") + "\" --execute --console series-s -- -skipToIIS";
        auto f = gf::find(in);
        CHECK(f.dir == game && f.from == "Vodka's run command");
        in.vodka_env = {other};  // LARP_GAME_DIR first, as in 0.41.1
        f = gf::find(in);
        CHECK(f.dir == other && f.from == "Vodka's game folder");
        in.vodka_env.clear();
        in.ini_game_dir = other;  // the player's choice comes before the run command (0.41.2; until 0.41.1 after it)
        f = gf::find(in);
        CHECK(f.dir == other && f.from == "modmee.ini game_dir");
        in.ini_game_dir.clear();
        in.command_line = vexe + " run \"../GTA VI/game_scarlett_master.exe\" --execute";  // relative: from vodka.exe's folder
        f = gf::find(in);
        CHECK(f.dir == game && f.from == "Vodka's run command");
        in.command_line = vexe + " run \"" + u8(other / "x.exe") + "\" --execute -- \"" + u8(game / "game_scarlett_master.exe") + "\"";
        CHECK(gf::find(in).dir.empty());
        fs::remove_all(root);
    }
    puts("PASS game folder from vodka.exe's command line (run <game>\\game_scarlett_master.exe): C runtime splitting, the launcher's, README's "
         "and Wine's forms, the title's own arguments ignored, after LARP_GAME_DIR");
    // Vodka's launcher settings when it is not portable (0.41.2): %APPDATA%\app.skuza.vodka\launcher-config.json
    {
        namespace gf = gamefiles;
        // what Config::save writes: serde_json pretty (two spaces), Paths and LaunchOptions in camelCase, a newline at the
        // end; Windows editors may add a BOM (launcher/src-tauri/src/config.rs)
        const auto config = [](const std::string& game_dir_json) {
            return std::string("\xEF\xBB\xBF{\n"
                               "  \"paths\": {\n"
                               "    \"gameDir\": \"") + game_dir_json + "\",\n"
                   "    \"larpExe\": \"C:\\\\Games\\\\vodka-win64\\\\vodka.exe\",\n"
                   "    \"dataDir\": \"\",\n"
                   "    \"cacheDir\": \"\",\n"
                   "    \"bindings\": \"\",\n"
                   "    \"shaderReplace\": \"C:\\\\Games\\\\vodka-win64\\\\shader-replace\",\n"
                   "    \"modsDir\": \"\"\n"
                   "  },\n"
                   "  \"launch\": {\n"
                   "    \"console\": \"series-s\",\n"
                   "    \"skipIntro\": true,\n"
                   "    \"streamBudget\": null,\n"
                   "    \"mipBias\": null,\n"
                   "    \"subrenderWorkers\": 0,\n"
                   "    \"mfgUnlocker\": \"\"\n"
                   "  },\n"
                   "  \"activeProfile\": \"Default\",\n"
                   "  \"profiles\": {},\n"
                   "  \"theme\": {\n"
                   "    \"preset\": \"ember\",\n"
                   "    \"colors\": {}\n"
                   "  },\n"
                   "  \"language\": \"auto\",\n"
                   "  \"rememberWindowState\": true\n"
                   "}\n";
        };
        CHECK(gf::vodka_launcher_game_dir(config("D:\\\\Games\\\\GTA VI")) == "D:\\Games\\GTA VI");
        CHECK(gf::vodka_launcher_game_dir(config("")).empty());  // (a launcher not set up yet)
        const fs::path root = fs::temp_directory_path() / ("mgs-appdata-" + std::to_string(getpid()));
        fs::remove_all(root);
        const fs::path vodka = root / "vodka-win64", game = root / "GTA VI", chosen = root / "chosen";
        const fs::path settings = root / "AppData" / "Roaming" / "app.skuza.vodka" / "launcher-config.json";
        fs::create_directories(vodka);
        fs::create_directories(game);
        fs::create_directories(chosen);
        fs::create_directories(settings.parent_path());
        put_text(game / "packs.rpf", std::string("x"));
        put_text(chosen / "packs.rpf", std::string("y"));
        put_text(settings, config(u8(game)));
        gf::Inputs in;
        in.exe_dir = vodka;
        in.cwd = vodka;
        in.user_launcher_configs = {settings};
        auto f = gf::find(in);
        CHECK(f.dir == game && f.from == "Vodka's launcher settings in AppData");
        in.ini_game_dir = chosen;  // the player's own choice comes first
        f = gf::find(in);
        CHECK(f.dir == chosen && f.from == "modmee.ini game_dir");
        const auto ps = gf::places(in);
        CHECK(ps.size() == 3 && ps[1].dir == chosen && ps[2].dir == game);
        in.ini_game_dir.clear();
        put_text(settings, config(""));
        CHECK(gf::find(in).dir.empty());
        fs::remove_all(root);
    }
    puts("PASS game folder from Vodka's launcher settings in %APPDATA%\\app.skuza.vodka (the zip's default, not portable): "
         "the file as the launcher writes it, after modmee.ini game_dir");
    // 0.41.2: Choose the game folder (modmee.ini game_dir) wins over every folder Vodka reports, when it holds packs.rpf;
    // a folder of the game that runs now (its program's, a loaded module's, the current folder) still comes first, and
    // F5 then says so instead of "modmee.ini could not be written"
    {
        namespace gf = gamefiles;
        const fs::path root = fs::temp_directory_path() / ("mgs-gamedir-" + std::to_string(getpid()));
        fs::remove_all(root);
        const fs::path vodka = root / "vodka", game = root / "Games" / "GTA VI", chosen = root / "Copy" / "GTA VI", empty = root / "empty",
                       cwd = root / "cwd";
        for (const auto& d : {vodka, game, chosen, empty, cwd})
            fs::create_directories(d);
        put_text(game / "packs.rpf", std::string("x"));
        put_text(chosen / "packs.rpf", std::string("y"));
        put_text(vodka / "launcher-config.json", "{\"paths\":{\"gameDir\":\"" + u8(game) + "\"}}");
        gf::Inputs in;
        in.exe_dir = vodka, in.modules = {vodka}, in.cwd = cwd;
        in.vodka_env = {game};
        in.command_line = "\"" + u8(vodka / "vodka.exe") + "\" run \"" + u8(game / "game_scarlett_master.exe") + "\" --execute";
        in.launcher_configs = {vodka / "launcher-config.json"};
        in.user_launcher_configs = {vodka / "launcher-config.json"};
        CHECK(gf::find(in).dir == game && gf::find(in).from == "Vodka's game folder");
        in.ini_game_dir = chosen;  // every Vodka place says game: the choice wins
        auto f = gf::find(in);
        CHECK(f.dir == chosen && f.from == "modmee.ini game_dir");
        const auto ps = gf::places(in);
        size_t at_ini = ps.size(), at_vodka = ps.size();
        for (size_t i = 0; i < ps.size(); ++i)
            (ps[i].from == "modmee.ini game_dir" ? at_ini : ps[i].from == "Vodka's game folder" ? at_vodka : i) = i;
        CHECK(at_ini < at_vodka && at_vodka < ps.size() && ps[at_ini - 1].from == "the current folder");
        CHECK(gf::ahead_of_choice(in, chosen).dir.empty());  // nothing of the running game in the way: saved and used
        in.ini_game_dir = empty;  // a chosen folder without packs.rpf (moved since): Vodka's folder as before
        f = gf::find(in);
        CHECK(f.dir == game && f.from == "Vodka's game folder");
        in.ini_game_dir = chosen / "";  // written with a trailing separator: the same folder
        CHECK(gf::find(in).dir == chosen && gf::same_dir(gf::find(in).dir, chosen / "") && gf::same_dir(chosen / ".." / "GTA VI", chosen));
        CHECK(!gf::same_dir(game, chosen));
        // the plain game runs from its own folder: a choice of another copy is not saved, and the reason names that folder
        in.exe_dir = game, in.ini_game_dir.clear();
        const auto first = gf::ahead_of_choice(in, chosen);
        CHECK(first.dir == game && first.from == "the program's folder");
        CHECK(gf::ahead_of_choice(in, game).dir.empty() && gf::ahead_of_choice(in, game / "").dir.empty());  // (that folder itself)
        in.exe_dir = vodka, in.cwd = game;  // the current folder counts the same way
        CHECK(gf::ahead_of_choice(in, chosen).from == "the current folder");
        fs::remove_all(root);
    }
    puts("PASS Choose the game folder wins over every folder Vodka reports; the running game's own folder still first, and "
         "F5 names it instead of \"modmee.ini could not be written\"");

    // 0.41.2 (a player's Wear did nothing visible): every outcome is kept for the next F5 open, not only the last
    {
        mgs::wear::Notes n;
        CHECK(n.empty() && !n.bad() && n.text().empty());
        n.add("Not worn: Clothing fit is not Layered. Choose Layered on the Clothes page, then Wear again.", true);
        n.add("Taken off.", false);
        CHECK(n.text() == "Not worn: Clothing fit is not Layered. Choose Layered on the Clothes page, then Wear again. Taken off." && n.bad());
        n.add("Taken off.", false);  // the same note once, at its newest place
        CHECK(n.v.size() == 2);
        n.add("Wearing 'cubanchain (import)' on Jason.", false);
        n.add("Not worn: the lead changed before F5 closed.", true);
        CHECK(n.v.size() == 3 && n.v.front().text == "Taken off." && n.bad());  // the newest three
        n.seen = true;
        n.add("", true);  // nothing to say: nothing added
        CHECK(n.v.size() == 3 && n.seen);
        n.clear();
        CHECK(n.empty() && !n.seen);
        n.add("Wearing 'x' on Lucia.", false);
        CHECK(!n.bad());
        const std::vector<uint32_t> worn{0x11u, 0x22u};
        CHECK(mgs::wear::after_put(worn, 0x22u, "cubanchain (import)", "Jason").empty());
        CHECK(mgs::wear::after_put(worn, 0x33u, "cubanchain (import)", "Jason") ==
              "Not worn: 'cubanchain (import)' went on Jason, but the game took it off again within seconds. See modmee.log.");
        CHECK(!mgs::wear::after_put({}, 0x33u, "c", "Lucia").empty());
    }
    puts("PASS Wear outcomes: every one kept for the next F5 open (newest three, each once, failures marked), the look after a put-on");

    // 0.41.2: a Wear held while the studio's tick cannot run (a cutscene, a save …) says so once per reason, not silently
    {
        mgs::wear::Wait w;
        CHECK(w.note(0, false, "a cutscene is playing").empty());  // nothing waits
        CHECK(w.note(1, true, "a cutscene is playing").empty());   // F5 open: the Wear is asked for, not held yet
        CHECK(w.note(1, false, "a cutscene is playing") == "Waiting to put on your garment while a cutscene is playing; it goes on when that ends.");
        CHECK(w.note(1, false, "a cutscene is playing").empty());  // once per reason
        CHECK(w.note(2, false, "the game is saving") == "Waiting to put on your garments while the game is saving; it goes on when that ends.");
        w.ran();  // the tick ran: the next hold is noted again
        CHECK(!w.note(1, false, "the game is saving").empty());
        CHECK(w.note(1, true, "the game is saving").empty() && w.why.empty());  // F5 opened: noted again after it closes
        CHECK(!w.note(1, false, "the game is saving").empty());
    }
    puts("PASS a Wear held by a cutscene, a save or a load says why at the next F5 open (once per reason)");

    // 0.41.2: a Wear's 30 s for a transition at the close count from the close, not from the press (made while F5 is open)
    {
        CHECK(mgs::wear::may_wait(100.0, 145.0, 145.0));   // pressed 45 s before the close: the close's first pass may wait
        CHECK(mgs::wear::may_wait(100.0, 145.0, 174.9));
        CHECK(!mgs::wear::may_wait(100.0, 145.0, 175.0));  // 30 s after the close: given up (a note says why)
        CHECK(mgs::wear::may_wait(100.0, 90.0, 129.0) && !mgs::wear::may_wait(100.0, 90.0, 130.0));  // (pressed after: from the press)
        CHECK(!(145.0 - 100.0 < 30));                      // the 0.41.1 test at that first pass: dropped at once
    }
    puts("PASS a Wear pressed long before F5 closes still waits out the close's few seconds (30 s from the close)");

    // 0.41.2: a Wear waits for a put-on asked before it, at most 10 s from its first wait, one log line per reason
    {
        using H = mgs::wear::Hold;
        H h;
        bool fresh = true;
        CHECK(h.step("", 5.0, 10.0, fresh) == H::Go && !fresh && !h.on);  // nothing on its way: at once, as before
        CHECK(h.step("the changed set is still going on", 6.0, 10.0, fresh) == H::Wait && fresh && h.on && h.since == 6.0);
        CHECK(h.step("the changed set is still going on", 6.5, 10.0, fresh) == H::Wait && !fresh);  // (written once)
        CHECK(h.step("his look machine is still at work", 7.0, 10.0, fresh) == H::Wait && fresh);   // a new reason: once more
        CHECK(h.step("", 7.5, 10.0, fresh) == H::Go && h.on && h.since == 6.0);  // through: it goes, having waited 1.5 s
        H c;
        CHECK(c.step("x", 1.0, 10.0, fresh) == H::Wait && c.step("x", 10.9, 10.0, fresh) == H::Wait);
        CHECK(c.step("x", 11.0, 10.0, fresh) == H::Capped && !fresh);  // still busy after 10 s: it goes on anyway
    }
    puts("PASS a Wear waits for a put-on still on its way (at most 10 s; a log line per reason)");
    return 0;
}

static int hashes(int argc, char** argv)
{
    for (int i = 2; i < argc; ++i)
        printf("%s %08x %016llx\n", argv[i], joaat(argv[i]), static_cast<unsigned long long>(name64(argv[i])));
    return 0;
}

static int preview_png(const char* fit, const char* out)
{
    const Fitted f = mgf_read(read_file(fit, 64 << 20));
    preview::Image im;
    preview::View v;
    preview::render(f, f.pos, v, im, 320, 400);
    size_t garment = 0;
    for (uint32_t p : im.bgra)
        garment += p != 0;
    CHECK(garment > 1000);
    write_file_atomic(out, preview::to_png(im));
    printf("PASS preview %s: %zu drawn pixels\n", out, garment);
    return 0;
}

// ---------------------------------------------------------------- F5 replay with the real converter
struct Child {
    pid_t pid = -1;
    int fd = -1;
    std::string out;
};
class MockHost : public ui::Host {
public:
    fs::path helper, plugins_, fixtures, game_;
    int lead_ = 2;
    double t = 1000;
    uint64_t ident = 1;
    std::vector<std::string> equips, offs;
    Child child;
    int starts = 0;
    double now() override { return t; }
    int lead() override { return lead_; }
    uint64_t identity() override { return ident; }
    bool free_to_wear(std::string& why) override
    {
        why = "test";
        return true;
    }
    fs::path plugins() override { return plugins_; }
    fs::path game() override { return game_; }
    std::vector<std::pair<std::string, fs::path>> places() override { return {{"Fixtures", fixtures}, {"Game", game_}}; }
    bool start(const std::vector<std::string>& args, std::string& why) override
    {
        if (child.pid > 0) {
            why = "busy";
            return false;
        }
        int fd[2];
        if (::pipe(fd))
            return false;
        const pid_t pid = fork();
        if (!pid) {
            dup2(fd[1], 1);
            dup2(fd[1], 2);
            close(fd[0]);
            close(fd[1]);
            std::vector<std::string> all{helper.string()};
            all.insert(all.end(), args.begin(), args.end());
            std::vector<char*> v;
            for (auto& a : all)
                v.push_back(a.data());
            v.push_back(nullptr);
            execv(helper.c_str(), v.data());
            _exit(127);
        }
        close(fd[1]);
        fcntl(fd[0], F_SETFL, O_NONBLOCK);
        child = {pid, fd[0], {}};
        ++starts;
        return true;
    }
    void cancel() override
    {
        if (child.pid > 0) {
            kill(child.pid, SIGKILL);
            int st = 0;
            waitpid(child.pid, &st, 0);
            close(child.fd);
            child = {};
        }
    }
    int poll(int& pct, std::string& step, std::string& answer) override
    {
        if (child.pid <= 0)
            return 3;
        char b[4096];
        ssize_t n;
        while ((n = read(child.fd, b, sizeof b)) > 0)
            child.out.append(b, size_t(n));
        int st = 0;
        const pid_t r = waitpid(child.pid, &st, WNOHANG);
        for (const auto& l : split(child.out, '\n'))
            if (l.rfind("PROGRESS ", 0) == 0)
                pct = atoi(l.c_str() + 9), step = l.substr(l.find(' ', 9) + 1);
        if (r != child.pid)
            return 0;
        while ((n = read(child.fd, b, sizeof b)) > 0)
            child.out.append(b, size_t(n));
        close(child.fd);
        const std::string out = child.out;
        child = {};
        for (const auto& l : split(out, '\n')) {
            if (l.rfind("OK ", 0) == 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0) {
                answer = l.substr(3);
                return 1;
            }
            if (l.rfind("FAIL ", 0) == 0)
                answer = l.substr(5);
        }
        if (answer.empty())
            answer = "exit " + std::to_string(WIFEXITED(st) ? WEXITSTATUS(st) : -1) + ": " + out.substr(0, 400);
        return 2;
    }
    bool worn(const lib::Entry& e) override { return std::find(equips.begin(), equips.end(), e.id) != equips.end(); }
    bool equip(const lib::Entry& e, std::string&) override
    {
        equips.push_back(e.id);
        return true;
    }
    bool take_off(const lib::Entry& e, std::string&) override
    {
        offs.push_back(e.id);
        equips.erase(std::remove(equips.begin(), equips.end(), e.id), equips.end());
        return true;
    }
    void changed() override {}
    // the game's Host reads import_conv from modmee.ini: the same two functions, on a test ini
    std::string ini;
    int hint_reads = 0;
    std::vector<fs::path> reference_hints() override
    {
        ++hint_reads;
        const std::string conv = ref::ini_value(ini, "import_conv");
        return conv.empty() ? std::vector<fs::path>{} : ref::converter_hints(from_u8(conv), plugins_);
    }
    int mode = 1;  // Clothing fit: 1 Layered, 0 Classic, 2 Solo
    int layered_asks = 0;
    int clothing_mode() override { return mode; }
    bool use_layered(std::string&) override
    {
        ++layered_asks;
        mode = 1;
        return true;
    }
};

static std::vector<ui::Row> rows_of(ui::Studio& s)
{
    std::vector<ui::Row> r;
    s.rows([&](const ui::Row& x) { r.push_back(x); });
    return r;
}
static int find_row(const std::vector<ui::Row>& r, int act, const std::string& text = {})
{
    for (size_t i = 0; i < r.size(); ++i)
        if (r[i].act == act && (text.empty() || r[i].text.find(text) != std::string::npos))
            return int(i);
    return -1;
}
static void settle(ui::Studio& s, MockHost& h, double limit = 600)
{
    const auto t0 = std::chrono::steady_clock::now();
    while (s.run != ui::Run::None) {
        h.t += 0.05;
        s.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if (std::chrono::steady_clock::now() - t0 > std::chrono::duration<double>(limit)) {
            fprintf(stderr, "FAIL the converter did not finish\n");
            exit(1);
        }
    }
}
static void press(ui::Studio& s, const std::vector<ui::Row>& r, int i, int chip = -1)
{
    CHECK(i >= 0 && size_t(i) < r.size());
    s.press(r[size_t(i)].act, r[size_t(i)].arg, chip);
}

static int replay(const char* helper, const char* plugins, const char* fixtures, const char* game)
{
    MockHost h;
    h.helper = helper, h.plugins_ = plugins, h.fixtures = fixtures, h.game_ = game;
    ui::Studio s(h);
    s.tick();
    auto r = rows_of(s);
    CHECK(find_row(r, ui::Browse) >= 0 && find_row(r, ui::Reference) >= 0 && !s.refs_ready);
    puts("PASS clean install: Custom clothing opens without AutoFit; game files reported not set up");
    // pick the rigged shirt through the in-F5 browser
    press(s, r, find_row(r, ui::Browse));
    CHECK(s.page == ui::Page::Browse);
    r = rows_of(s);
    const int file = find_row(r, ui::Item, "shirt-rigged.glb");
    CHECK(file >= 0);
    CHECK(find_row(r, ui::Item, "notes.txt") < 0);  // only model files are offered
    press(s, r, file);
    CHECK(s.run == ui::Run::Inspect && s.page == ui::Page::Working);
    settle(s, h);
    CHECK(s.page == ui::Page::Meshes);
    CHECK(s.inspected.parts.size() == 5 && s.inspected.posable);
    size_t bodies = 0;
    for (const auto& p : s.inspected.parts)
        bodies += p.mannequin;
    CHECK(bodies == 2 && s.plan.parts.size() == 3 && s.plan.kind == Kind::Top);
    printf("PASS picked in place, 5 meshes listed, the 2 mannequin meshes left out, kind Top, bones recognised\n");
    // mesh toggles: the mannequin in, then out again
    r = rows_of(s);
    const int body_row = find_row(r, ui::PartToggle, "Body");
    CHECK(body_row >= 0);
    press(s, r, body_row);
    CHECK(s.plan.parts.size() == 4);
    r = rows_of(s);
    press(s, r, find_row(r, ui::PartToggle, "Body"));
    CHECK(s.plan.parts.size() == 3);
    // the kind chips and the lead chips
    r = rows_of(s);
    press(s, r, find_row(r, ui::KindChip), 2);
    CHECK(s.plan.kind == Kind::Bottom);
    r = rows_of(s);
    press(s, r, find_row(r, ui::KindChip), 0);
    CHECK(s.plan.kind == Kind::Top);
    puts("PASS mesh toggles and garment kind chips");
    // 0.41.2 (a player: "where do i press to try on"): the long pages say at the top where their action is
    r = rows_of(s);
    CHECK(find_row(r, 0, "then press \"Fit to Lucia\" at the bottom of this page") >= 0 && find_row(r, 0, "at the bottom") < find_row(r, ui::Fit));
    // fit
    press(s, r, find_row(r, ui::Fit));
    settle(s, h);
    CHECK(s.page == ui::Page::Adjust && s.fitted && s.exact);
    r = rows_of(s);
    CHECK(find_row(r, 0, "then press \"Save as\" at the bottom of this page") >= 0 && find_row(r, 0, "at the bottom") < find_row(r, ui::Save));
    puts("PASS the Meshes and fit pages name their action at the bottom (Fit to, Save as) in their first rows");
    CHECK(s.fit.colours.size() >= 3 && s.fit.posed && !s.fit.real_body);
    printf("PASS fitted on the approximate body by its bones: %zu points, %zu triangles, %zu regions\n", s.fit.pos.size(), s.fit.triangles(),
           s.fit.colours.size());
    // the region colours are the file's: red, navy, white and green among them
    auto near = [&](uint32_t want) {
        for (size_t i = 0; i < s.fit.colours.size(); ++i) {
            const auto& c = s.fit.colours[i];
            const int d = std::abs(int(c[0]) - int(want >> 16)) + std::abs(int(c[1]) - int(want >> 8 & 255)) + std::abs(int(c[2]) - int(want & 255));
            if (d < 70)
                return true;
        }
        return false;
    };
    CHECK(near(0xC81E1E) && near(0x141E78) && near(0x3FB359));  // (the sleeves' linear 0.05, 0.45, 0.10 in sRGB)
    puts("PASS source colours: red and navy from the texture, green from the sleeve material, in separate regions");
    // a slider: instant preview, undo step, exact fit after a rest
    const auto before = s.fit.pos;
    r = rows_of(s);
    int size_row = -1;
    for (size_t i = 0; i < r.size(); ++i)
        if (r[i].act == ui::Slider && r[i].arg == 0)
            size_row = int(i);
    CHECK(size_row >= 0);
    s.slide(0, true, (1.2f - 0.7f) / 0.7f, 0, false);
    CHECK(std::fabs(s.plan.adjust.size - 1.2f) < 0.011f && !s.exact && s.undo_stack().size() == 1 && s.shown != before);
    h.t += 2;
    s.tick();
    CHECK(s.run == ui::Run::Fit);  // the exact fit starts by itself once the slider rests
    settle(s, h);
    CHECK(s.exact && std::fabs(s.fit.adjust.size - 1.2f) < 0.011f);
    const Box b0 = box_of(before.begin(), before.end()), b1 = box_of(s.fit.pos.begin(), s.fit.pos.end());
    CHECK(b1.size()[0] > b0.size()[0] * 1.1f);
    // position and turn
    s.slide(5, true, (0.05f + 0.15f) / 0.3f, 0, false);
    s.slide(7, false, 0, 10, false);
    CHECK(std::fabs(s.plan.adjust.offset[2] - 0.05f) < 0.003f && std::fabs(s.plan.adjust.yaw - 10) < 0.01f);
    h.t += 2;
    s.tick();
    settle(s, h);
    CHECK(s.exact);
    const Box b2 = box_of(s.fit.pos.begin(), s.fit.pos.end());
    CHECK(b2.centre()[2] > b1.centre()[2] + 0.03f);
    // undo back to the first adjustment, reset to none
    r = rows_of(s);
    press(s, r, find_row(r, ui::Undo));
    CHECK(std::fabs(s.plan.adjust.offset[2]) < 0.003f);
    r = rows_of(s);
    press(s, r, find_row(r, ui::ResetFit));
    CHECK(s.plan.adjust.identity());
    h.t += 2;
    s.tick();
    settle(s, h);
    CHECK(s.exact);
    puts("PASS size, position and turn: instant preview, exact fit after a rest, undo and reset");
    // a region colour of the player's own
    r = rows_of(s);
    press(s, r, find_row(r, ui::Region));
    CHECK(s.region == 0);
    s.colour(0, 0x2050F0);
    CHECK(s.plan.region_rgb[0] == 0x2050F0 && s.fit.colours[0] == (std::array<uint8_t, 3>{0x20, 0x50, 0xF0}));
    puts("PASS a fabric region recoloured in the preview");
    // save (no game files: saved without its kit)
    r = rows_of(s);
    press(s, r, find_row(r, ui::Save));
    settle(s, h);
    CHECK(s.page == ui::Page::Home);
    r = rows_of(s);
    CHECK(s.saved.size() == 1 && s.saved[0].ok && !s.saved[0].has_kit() && s.saved[0].sex == 2);
    // Wear needs the game files
    press(s, r, find_row(r, ui::Saved));
    r = rows_of(s);
    press(s, r, find_row(r, ui::Wear));
    CHECK(h.equips.empty() && s.note.find("game files") != std::string::npos);
    puts("PASS saved for Lucia; Wear explains that the game files are needed");
    // game files: nothing found, then read with the (mock) vicerpf through the browser
    r = rows_of(s);
    press(s, r, find_row(r, ui::Reference));
    r = rows_of(s);
    press(s, r, find_row(r, ui::ReferenceAuto));
    settle(s, h);
    CHECK(!s.refs_ready && s.note_bad);
    r = rows_of(s);
    press(s, r, find_row(r, ui::Browse, "vicerpf"));
    CHECK(s.page == ui::Page::Browse);
    s.press(ui::Place, 0);
    s.press(ui::Item, -2);  // (a stale index: ignored)
    r = rows_of(s);
    {
        const int tools = find_row(r, ui::Item, "tools");
        CHECK(tools >= 0);
        press(s, r, tools);
    }
    r = rows_of(s);
    press(s, r, find_row(r, ui::Item, "vicerpf.exe"));
    CHECK(s.run == ui::Run::Reference);
    settle(s, h);
    CHECK(s.refs_ready);
    puts("PASS game files read in F5 with the player's vicerpf (mock), hidden, with progress");
    // Clothing fit Classic (layered_clothing=0): Wear says Layered is needed and changes nothing; the player's choice
    // of Use Layered fit goes through the Host (the game: the Clothing fit row's own path)
    h.mode = 0;
    s.page = ui::Page::Home;
    s.expanded = 0;
    r = rows_of(s);
    CHECK(find_row(r, ui::UseLayered) >= 0);
    CHECK(find_row(r, ui::Wear) < 0 && find_row(r, ui::LayeredWear) >= 0);  // 0.41.2: the entry offers the one press instead
    s.press(ui::Wear, 0);  // (a Wear from elsewhere: still refused)
    CHECK(s.run == ui::Run::None && h.equips.empty() && s.note.find("Layered") != std::string::npos && h.layered_asks == 0 && h.starts > 0);
    r = rows_of(s);
    press(s, r, find_row(r, ui::UseLayered));
    CHECK(h.mode == 1 && h.layered_asks == 1 && !s.note_bad);
    r = rows_of(s);
    CHECK(find_row(r, ui::UseLayered) < 0);
    puts("PASS Clothing fit Classic: Wear says Layered is needed and changes nothing; Use Layered fit switches it");
    // Wear now builds the kit first, then asks for F5 to close. 0.41.2 (a player browsing in Solo): Switch to Layered and
    // wear does both in one press
    h.mode = 2;
    s.page = ui::Page::Home;
    r = rows_of(s);
    s.expanded = 0;
    r = rows_of(s);
    CHECK(find_row(r, ui::Wear) < 0);
    press(s, r, find_row(r, ui::LayeredWear));
    CHECK(h.mode == 1 && h.layered_asks == 2 && s.run == ui::Run::Build);
    settle(s, h);
    CHECK(h.equips.size() == 1);
    r = rows_of(s);
    CHECK(s.saved.size() == 1 && s.saved[0].has_kit());
    puts("PASS Wear built the kit and queued it for Lucia only");
    // 0.41.2: right after a save Home offers Wear now for it (here: its kit built, the mock no longer wears it), in Solo
    // as Switch to Layered and wear now; any other press drops the offer
    h.equips.clear();
    h.mode = 2;
    s.wear_now = s.saved[0].id;
    s.page = ui::Page::Home;
    r = rows_of(s);
    {
        const int wn = find_row(r, ui::WearNow);
        CHECK(wn >= 0 && r[size_t(wn)].text == "Switch to Layered and wear now" && wn < find_row(r, ui::Saved));
        press(s, r, wn);
    }
    CHECK(h.mode == 1 && h.layered_asks == 3 && h.equips.size() == 1 && s.wear_now.empty() && s.note.find("Close F5") == 0);
    r = rows_of(s);
    CHECK(find_row(r, ui::WearNow) < 0);
    s.wear_now = s.saved[0].id;
    s.press(ui::Saved, 0);
    CHECK(s.wear_now.empty());
    s.expanded = -1;
    puts("PASS Wear now right after a save and Switch to Layered and wear: one press each");
    // 0.41.2 (a player's second "cubanchain" row): Save after Edit the fit replaces that garment, a changed fit included
    {
        h.equips.clear();  // (not worn: a worn one stays until it is taken off)
        const std::string old_id = s.saved[0].id;
        s.page = ui::Page::Home;
        r = rows_of(s);
        s.expanded = 0;
        r = rows_of(s);
        press(s, r, find_row(r, ui::Edit));
        CHECK(s.page == ui::Page::Adjust);
        s.slide(0, true, 0.3f, 0, false);  // another size: another shape, another id
        h.t += 2;
        s.tick();
        settle(s, h);
        CHECK(s.exact);
        r = rows_of(s);
        press(s, r, find_row(r, ui::Save));
        settle(s, h);
        r = rows_of(s);
        CHECK(s.page == ui::Page::Home && s.saved.size() == 1 && s.saved[0].id != old_id && s.saved[0].has_kit());
        s.expanded = 0;  // worn again (Delete below takes it off first)
        r = rows_of(s);
        press(s, r, find_row(r, ui::Wear));
        CHECK(h.equips.size() == 1 && h.equips[0] == s.saved[0].id);
        s.expanded = -1;
    }
    puts("PASS Save after Edit the fit replaces that garment: one row of that name, the old one in the trash");
    // Save after Edit the fit without a new fit (only a colour changed), with the original file there or moved: the new
    // job of the edit has the saved fit
    for (const bool moved : {false, true}) {
        const std::string id = s.saved[0].id;
        const fs::path source = parse_plan(read_text(s.saved[0].dir / "plan.txt", 1 << 16)).source, away = fs::path(source) += ".away";
        if (moved)
            fs::rename(source, away);
        s.expanded = 0;
        r = rows_of(s);
        press(s, r, find_row(r, ui::Edit));
        CHECK(s.page == ui::Page::Adjust && s.exact && (s.note.find("original file was moved") != std::string::npos) == moved);
        const uint32_t rgb = moved ? 0xC02060 : 0x30A040;
        s.colour(0, rgb);
        r = rows_of(s);
        press(s, r, find_row(r, ui::Save));
        settle(s, h);
        if (s.note_bad)
            fprintf(stderr, "note: %s\n", s.note.c_str());
        r = rows_of(s);
        CHECK(s.page == ui::Page::Home && !s.note_bad && s.saved.size() == 1 && s.saved[0].id == id && s.saved[0].ok && s.saved[0].has_kit());
        CHECK(mgf_read(read_file(s.saved[0].dir / "fit.mgf", 64 << 20)).colours[0] ==
              (std::array<uint8_t, 3>{uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb)}));
        if (moved)
            fs::rename(away, source);
        s.expanded = -1;
    }
    puts("PASS Save after Edit the fit with only a colour changed, the original file there or moved");
    // Jason in the editor: Lucia's garment is not offered to him, a running job of Lucia's is dropped
    h.lead_ = 1;
    s.tick();
    r = rows_of(s);
    CHECK(s.saved.empty());
    puts("PASS another lead sees only their own saved garments");
    // stale job: a fit running when the lead changes is cancelled, the page goes home
    h.lead_ = 2;
    s.tick();
    s.page = ui::Page::Home;
    r = rows_of(s);
    s.expanded = 0;
    r = rows_of(s);
    press(s, r, find_row(r, ui::Edit));
    CHECK(s.page == ui::Page::Adjust && s.fitted);
    s.slide(0, true, 0.6f, 0, false);
    h.t += 2;
    s.tick();
    CHECK(s.run == ui::Run::Fit);
    h.lead_ = 1;
    s.tick();
    CHECK(s.run == ui::Run::None && s.page == ui::Page::Home && h.child.pid <= 0);
    puts("PASS a running fit is cancelled when the lead changes (stale job dropped)");
    // a press made on the page of the lead the editor just left, before any tick: dropped, nothing opens or starts
    h.lead_ = 2;
    s.press(ui::Browse, 0);
    CHECK(s.page == ui::Page::Home && s.run == ui::Run::None && h.child.pid <= 0);
    puts("PASS a press made for the lead the editor just left is dropped");
    // cancel while inspecting
    h.lead_ = 2;
    s.tick();
    r = rows_of(s);
    press(s, r, find_row(r, ui::Browse));
    s.press(ui::Place, 0);
    r = rows_of(s);
    press(s, r, find_row(r, ui::Item, "big.glb"));
    CHECK(s.run == ui::Run::Inspect);
    h.t += 0.01;
    s.tick();
    r = rows_of(s);
    press(s, r, find_row(r, ui::Cancel));
    CHECK(s.run == ui::Run::None && h.child.pid <= 0 && s.note.find("Cancelled") == 0 && s.page == ui::Page::Browse);
    puts("PASS Cancel stops the converter at once and changes nothing");
    // a damaged file: refused with a reason, the studio stays usable
    s.press(ui::Place, 0);
    r = rows_of(s);
    {
        const int damaged = find_row(r, ui::Item, "damaged");
        CHECK(damaged >= 0);
        press(s, r, damaged);
    }
    r = rows_of(s);
    press(s, r, find_row(r, ui::Item, "truncated.glb"));
    settle(s, h);
    CHECK(s.note.find("Could not finish") == 0 && s.note_bad);
    puts("PASS a damaged file is refused with a reason");
    // delete and put back
    s.page = ui::Page::Home;
    r = rows_of(s);
    s.expanded = 0;
    r = rows_of(s);
    press(s, r, find_row(r, ui::Delete));
    settle(s, h);
    r = rows_of(s);
    CHECK(s.saved.empty() && h.offs.size() == 1);
    press(s, r, find_row(r, ui::Restore));
    settle(s, h);
    r = rows_of(s);
    CHECK(s.saved.size() == 1 && s.saved[0].ok && s.saved[0].has_kit());
    puts("PASS delete takes it off first and moves it aside; put back restores it intact");
    printf("PASS F5 replay: %d converter runs\n", h.starts);
    return 0;
}

// A clean Modmee install beside an existing AutoFit converter (modmee.ini import_conv, layered_clothing=0): opening
// Custom clothing finds the converter's fitsrc and checks it into Modmee's own cache by itself, once. Read only there.
static int replay_conv(const char* helper, const char* plugins, const char* conv, const char* fixtures)
{
    MockHost h;
    h.helper = helper, h.plugins_ = plugins, h.fixtures = fixtures;
    h.ini = std::string("[modmee]\nenabled=0\nadditem=1\nimport_swap=1\nimport_conv=") + conv + "\nlayered_clothing=0\n";
    h.mode = 0;
    ui::Studio s(h);
    s.tick();
    CHECK(s.run == ui::Run::Reference && s.page == ui::Page::Working && h.hint_reads == 1);
    settle(s, h);
    CHECK(s.refs_ready && s.page == ui::Page::Home && !s.note_bad && s.note.find("AutoFit") != std::string::npos);
    s.tick();
    CHECK(s.run == ui::Run::None && h.starts == 1);  // (offered once; the cache is ready now)
    auto r = rows_of(s);
    CHECK(find_row(r, ui::UseLayered) >= 0);  // layered_clothing=0: the studio says what Wear needs
    press(s, r, find_row(r, ui::Reference));
    r = rows_of(s);
    bool named = false;
    for (const auto& x : r)
        named |= x.text.find("AutoFit data beside your converter") != std::string::npos;
    CHECK(named && s.refs_ready);
    puts("PASS import_conv beside AutoFit: its fitsrc (and bodysrc-fr1) found and checked into Modmee's cache by itself, once; Layered asked for");
    return 0;
}

int main(int argc, char** argv)
{
    ref::load_test_pins();  // (the F5 side checks the same synthetic stand-ins as the converter)
    if (argc == 6 && !strcmp(argv[1], "replay_conv"))
        return replay_conv(argv[2], argv[3], argv[4], argv[5]);
    if (argc >= 2 && !strcmp(argv[1], "unit"))
        return unit();
    if (argc >= 2 && !strcmp(argv[1], "hashes"))
        return hashes(argc, argv);
    if (argc == 4 && !strcmp(argv[1], "preview"))
        return preview_png(argv[2], argv[3]);
    if (argc == 6 && !strcmp(argv[1], "replay"))
        return replay(argv[2], argv[3], argv[4], argv[5]);
    fprintf(stderr, "usage: unit | hashes NAME... | preview FIT OUT | replay HELPER PLUGINS FIXTURES GAME\n");
    return 2;
}

"""garment_any: the forced tile colour route, the worn-piece census and the tint probe.

Three programs: the parameter copy (garment_rgb.hpp), the slot reader with the census and the
probe (garment_rgb.inc, over a fake actor in memory) and the F5 session on a forced piece
(the harness of garment_session.py with its own scenario).
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

root = Path(__file__).resolve().parents[1]
src = root / "source" / "src"
body = (src / "garment_rgb.inc").read_text()


def cut(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


unit = r"""
#include "garment_rgb.hpp"
#include <cassert>
#include <cstdio>
using namespace clothing_rgb;
template <typename T> void put(void *dest, T v) { memcpy(dest, &v, sizeof v); }
template <typename T> T get(const void *src) { T v; memcpy(&v, src, sizeof v); return v; }
int main()
{
    alignas(16) std::array<unsigned char, 0x1d8> outer;
    alignas(16) std::array<unsigned char, 0x100> inner;
    outer.fill(45);
    inner.fill(48);
    auto read = [](uintptr_t p, void *dest, size_t n) { memcpy(dest, (void *)p, n); return true; };
    auto bind = [&](Snapshot &s) {
        auto &g = s.g;
        g.preset = uintptr_t(outer.data());
        g.table = uintptr_t(inner.data());
        g.colours = uintptr_t(s.params.data());
        g.size = uint32_t(s.params.size());
        g.flags = 0x54;
        put(outer.data() + 8, g.table);
        put(inner.data() + 4, g.flags);
        put(inner.data() + 0x7c, g.size);
        put(inner.data() + 0x80, g.colours);
    };
    const uint32_t rgb = 0x1160c8, packed = 0xff000000 | unpack(rgb);
    // The builder's order (Copy::prepare): sub-material 0..7, inside it entry 0..3.
    auto block = [&](const std::vector<Parameter> &v, size_t at) {
        for (size_t k = 0; k < forcedSlots; ++k)
        {
            const Parameter want{tile, packed, uint8_t(k % 4), uint8_t(k / 4), 0};
            if (!(v[at + k] == want) || !usable(v[at + k]))
                return false;
        }
        return true;
    };
    // 1. Switched-off tile colours in key order: replaced by a full block in the same place,
    // every other entry kept in its place. The stock list is never touched.
    {
        Snapshot s;
        s.params = {{0x1234, 0x00ffffff, 1, 0, 0}, {0xdf293ca1, 7, 255, 2, 0}, {tile, 0x00445566, 0, 0, 0},
                    {tile, 0x00445566, 1, 2, 0}, {tile, 0x00445566, 0, 8, 0}, {tile, 0x00445566, 4, 0, 0},
                    {0xff000001, 9, 0, 0, 0}};
        bind(s);
        const auto old = s;
        const auto a = outer;
        const auto b = inner;
        Copy none;
        assert(!none.prepare(s, rgb, read));  // the proven route still refuses it
        assert(baseColour(s) == -1);
        s.route = routeForced;
        assert(baseColour(s) == 0x665544);
        Copy c;
        assert(c.prepare(s, rgb, read));
        assert(outer == a && inner == b && s.params == old.params);
        assert(c.params.size() == 3 + forcedSlots && get<uint32_t>(c.table.data() + 0x7c) == 3 + forcedSlots);
        assert(c.params[0] == s.params[0] && c.params[1] == s.params[1] && block(c.params, 2));
        assert(c.params.back() == s.params.back());
        assert(get<uintptr_t>(c.preset.data() + 8) == uintptr_t(c.table.data()));
        assert(get<uintptr_t>(c.table.data() + 0x80) == uintptr_t(c.params.data()));
        assert(!c.prepare(s, 0x1000000, read));
        puts("PASS forced route replaces the piece's switched-off tile colours by a full block, in the copy only");
    }
    // 2. No tile colour at all: the block goes where tiletint sorts (unsigned key order).
    {
        Snapshot s;
        s.params = {{0x1234, 1, 0, 0, 0}, {0x1234, 2, 0, 3, 0}, {0x5678, 3, 9, 3, 0}, {0xf6000000, 3, 0, 200, 0}};
        s.route = routeForced;
        bind(s);
        assert(baseColour(s) == 0x808080);
        Copy c;
        assert(c.prepare(s, rgb, read));
        assert(c.params.size() == 4 + forcedSlots && get<uint32_t>(c.table.data() + 0x7c) == 4 + forcedSlots);
        for (int j = 0; j < 3; ++j) assert(c.params[j] == s.params[j]);
        assert(block(c.params, 3) && c.params.back() == s.params[3]);
        assert(get<uint32_t>(inner.data() + 0x7c) == 4);
        // Only keys below tiletint: the block is last.
        s.params.pop_back();
        bind(s);
        Copy d;
        assert(d.prepare(s, rgb, read) && d.params.size() == 3 + forcedSlots && block(d.params, 3));
        puts("PASS forced route inserts the block at tiletint's place in the key order");
    }
    // 3. An empty list: the block alone. A list that would pass 512 entries is refused.
    {
        Snapshot s;
        s.route = routeForced;
        bind(s);
        s.g.colours = 0;
        put(inner.data() + 0x80, s.g.colours);
        Copy c;
        assert(c.prepare(s, rgb, read));
        assert(c.params.size() == forcedSlots && block(c.params, 0));
        Snapshot plain = s;
        plain.route = routeLayered;
        Copy d;
        assert(!d.prepare(plain, rgb, read));
        Snapshot fits;
        fits.route = routeForced;
        fits.params.assign(512 - forcedSlots, Parameter{0x1234, 1, 0, 0, 0});
        bind(fits);
        Copy e;
        assert(e.prepare(fits, rgb, read) && e.params.size() == 512);
        Snapshot full;
        full.route = routeForced;
        full.params.assign(512 - forcedSlots + 1, Parameter{0x1234, 1, 0, 0, 0});
        bind(full);
        Copy f;
        assert(!f.prepare(full, rgb, read));
        puts("PASS empty and full parameter lists");
    }
    // 4. The proven route is unchanged, and the two routes never match each other.
    {
        Snapshot s;
        s.params = {{tile, 0x78432123, 0, 0, 2}, {tile, 0x00555555, 0, 1, 0}};
        bind(s);
        s.g.item = 100;
        s.g.place = 7;
        Copy c;
        assert(c.prepare(s, rgb, read) && c.params.size() == 2);
        assert(c.params[0].value == (0x78000000 | unpack(rgb)) && c.params[1] == s.params[1]);
        assert(baseColour(s) == int(unpack(0x78432123)));
        auto other = s;
        assert(sameDesign(s, other));
        other.route = routeForced;
        assert(!sameDesign(s, other) && s != other);
        std::vector<Snapshot> all{other};
        assert(!uniqueMatch(all, s) && uniqueMatch(all, other) == &all[0]);
        puts("PASS layered route unchanged, routes kept apart");
    }
    // 5. Route 2, bare: our own zeroed preset and table, the 32-entry block as the only list.
    {
        Snapshot s;
        s.route = routeBare;
        s.g.item = 0x5be9ad27;
        assert(baseColour(s) == 0x808080);
        Copy c;
        c.preset.fill(7);
        c.table.fill(7);
        assert(c.prepare(s, rgb, read));
        assert(c.params.size() == forcedSlots && block(c.params, 0));
        assert(get<uint32_t>(c.table.data() + 0x7c) == forcedSlots);
        assert(get<uintptr_t>(c.preset.data() + 8) == uintptr_t(c.table.data()));
        assert(get<uintptr_t>(c.table.data() + 0x80) == uintptr_t(c.params.data()));
        // Every other byte zero: no base material, no tile, flags 0, no float or int list.
        for (size_t k = 0; k < c.preset.size(); ++k) assert(k - 8 < 8 || c.preset[k] == 0);
        for (size_t k = 0; k < c.table.size(); ++k) assert(k - 0x7c < 4 || k - 0x80 < 8 || c.table[k] == 0);
        assert(!c.prepare(s, 0x1000000, read));
        // Never on a piece that has a preset or a list of its own.
        Snapshot own = s;
        own.g.preset = uintptr_t(outer.data());
        Copy d;
        assert(!d.prepare(own, rgb, read));
        own = s;
        own.params = {{0x1234, 1, 0, 0, 0}};
        own.g.size = 1;
        assert(!d.prepare(own, rgb, read));
        // A route 2 piece is a design of its own, whatever donor it borrows from.
        Snapshot donor = s;
        donor.donor = 0x1234;
        assert(sameDesign(s, donor) && s != donor);
        Snapshot forced = s;
        forced.route = routeForced;
        assert(!sameDesign(s, forced));
        puts("PASS route 2 bare preset: zeroed copy, block only");
    }
    // 6. Route 2, borrowed: the donor's preset and table bytes, its list with the block.
    {
        Snapshot d;
        d.params = {{0x1234, 1, 0, 0, 0}, {tile, 0xff445566, 0, 0, 0}, {0xff000001, 9, 0, 0, 0}};
        bind(d);
        put(inner.data() + 8, uint32_t(0xabcdef01));  // base material of sub-material 0
        const auto a = outer;
        const auto b = inner;
        const auto list = d.params;
        Snapshot s;
        s.route = routeBare;
        s.donor = uintptr_t(outer.data());
        Copy c;
        assert(c.prepare(s, rgb, read));
        assert(outer == a && inner == b && d.params == list);
        assert(c.params.size() == 2 + forcedSlots && c.params[0] == list[0] && block(c.params, 1) && c.params.back() == list[2]);
        assert(get<uint32_t>(c.table.data() + 8) == 0xabcdef01 && get<uint32_t>(c.table.data() + 4) == 0x54);
        assert(get<uint32_t>(c.table.data() + 0x7c) == 2 + forcedSlots);
        assert(get<uintptr_t>(c.preset.data() + 8) == uintptr_t(c.table.data()));
        assert(get<uintptr_t>(c.table.data() + 0x80) == uintptr_t(c.params.data()));
        for (size_t k = 16; k < c.preset.size(); ++k) assert(c.preset[k] == 45);
        // A donor whose list cannot take the block, or with no table, is refused.
        d.params.assign(512 - forcedSlots + 1, Parameter{0x1234, 1, 0, 0, 0});
        bind(d);
        Copy e;
        assert(!e.prepare(s, rgb, read));
        put(outer.data() + 8, uintptr_t(0));
        assert(!e.prepare(s, rgb, read));
        auto fails = [](uintptr_t, void *, size_t) { return false; };
        assert(!e.prepare(s, rgb, fails));
        puts("PASS route 2 borrowed preset: donor bytes kept, block in its list, donor untouched");
    }
}
"""

reader = r"""
#include "garment_rgb.hpp"
#include <bit>
#include <cassert>
#include <cstdarg>
#include <sys/mman.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#define MM_BASE L"modmee"
std::filesystem::path g_dir;
namespace vise {
struct NativeHandle { uint64_t lo = 0, hi = 0; };
struct NativeCall {
    std::vector<uint64_t> args;
    void push_handle(NativeHandle h) { args.push_back(h.lo); args.push_back(h.hi); }
    void push_i32(int32_t v) { args.push_back(uint32_t(v)); }
    void push_u32(uint32_t v) { args.push_back(v); }
    void push_u64(uint64_t v) { args.push_back(v); }
};
}
struct { int garment_any = 0; } g_cfg;
double g_now = 0;
std::vector<std::string> lines;
void logf(const char *f, ...)
{
    char b[400];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    lines.push_back(b);
}
bool safe_read(uintptr_t a, void *out, size_t n) { memcpy(out, (void *)a, n); return true; }
template <typename T> bool rd(uintptr_t a, T &v) { return safe_read(a, &v, sizeof v); }
uintptr_t player = 0;
uintptr_t real_player_ptr() { return player; }
vise::NativeHandle entity_guid(uintptr_t p) { return {p, 77}; }
std::vector<std::pair<uint64_t, std::vector<uint64_t>>> natives;
bool nativeOk = true;
bool call(uint64_t h, vise::NativeCall &nc) { natives.push_back({h, nc.args}); return nativeOk; }
// The game calls of invoke(): SEH becomes C++ try, the game's code three trampolines in a fake image.
#define __try try
#define __except(x) catch (...)
#define EXCEPTION_EXECUTE_HANDLER 1
uintptr_t g_base = 0;
struct Site { uint32_t rva; std::vector<uint8_t> bytes; };
bool siteOk = true;
bool site_ok(const Site &s) { return siteOk && s.rva == 0x4d3920 && s.bytes.size() == 12; }
namespace clothing_rgb {
""" + cut(body, "bool valid(uintptr_t a)", "// A layout mismatch") + cut(body, "bool offsetOk(uint32_t v)", "uintptr_t actor()") + cut(body, "// The game calls below sit in functions", "// garment_any: colours kept across game starts") + cut(body, "std::filesystem::path keepPath()", "bool fault = false;") + r"""
// A fake actor: every structure the reader walks, in zeroed 8-aligned blocks.
struct Fake {
    static uint8_t *block(size_t n) { return static_cast<uint8_t *>(aligned_alloc(16, (n + 15) / 16 * 16)); }
    template <typename T> static void put(uint8_t *p, size_t at, T v) { memcpy(p + at, &v, sizeof v); }
    uint8_t *ped, *handler, *app, *list, *models, *render, *state, *tex;
    std::vector<uint8_t *> presets, tables;
    std::vector<std::vector<Parameter>> params;
    Fake(unsigned n) : params(n)
    {
        auto z = [](size_t s) { auto p = block(s); memset(p, 0, s); return p; };
        ped = z(0x100); handler = z(0x900); app = z(0x40); list = z(0x110 * 64); models = z(80 * 64);
        render = z(128 * 64); state = z(0x20); tex = z(0x40);
        put(ped, 0x28, handler); put(handler, 0x150, app); put(handler, 0x300, render); put(handler, 0x870, state);
        put(app, 0x1c, uint32_t(n)); put(app, 0x20, list); put(app, 0x28, uint32_t(n)); put(app, 0x30, models);
        put(state, 12, uint32_t(64)); put(state, 16, tex);
        for (unsigned i = 0; i < n; ++i) {
            presets.push_back(z(0x1d8)); tables.push_back(z(0x100));
        }
    }
    static uint8_t *zero(size_t s) { auto p = block(s); memset(p, 0, s); return p; }
    // A material as the game's loop reads it (0x35b5637): [[entry]+0xc98]+8 is the shader's variable
    // list, count byte +3, entries at +u16[+0xe], 8 bytes each, key = hash & 0x3fffffff in bits 2..31.
    static uint8_t *material(bool carries)
    {
        auto vars = zero(0x40), shader = zero(0xca0), entry = zero(16);
        put(vars, 8 + 3, uint8_t(2)); put(vars, 8 + 0xe, uint16_t(0x10));
        put(vars, 8 + 0x10, uint32_t(0x1234u << 2));
        put(vars, 8 + 0x18, uint32_t(carries ? (0x99177ad3u & 0x3fffffffu) << 2 : 0x5678u << 2));
        put(shader, 0xc98, vars); put(entry, 0, shader);
        return entry;
    }
    // kind: 0 live tile colour, 1 switched-off tile colour, 2 other entries only, 3 empty list,
    // 4 no preset (one material without 99177ad3: the game's default block), 5 not built,
    // 6 no own block, 7 no preset and every material carries 99177ad3 (the game keeps the block),
    // 8 like 4 with an offset the game's loop would have cleared (not ours)
    void piece(unsigned i, uint32_t item, int kind)
    {
        auto rec = list + 0x110 * i;
        put(rec, 0x10, item); put(rec, 0x1c, uint32_t(0x9000 + i));
        put(rec, 0x24, uint8_t(3)); put(rec, 0x25, uint8_t(9)); put(rec, 0x26, uint8_t(kind == 5 ? 0 : 1));
        put(handler, 0x318 + i * 4, uint32_t(1));
        put(models, i * 80 + 24, block(16));
        put(render, i * 128 + 0x74, uint32_t(kind == 6 || kind == 4 || kind == 7 ? 0 : 0xf00 * (i + 1)));
        if (kind == 4 || kind == 7 || kind == 8) {
            auto model = zero(0x20), group = zero(0x20), mats = zero(16);
            put(model, 0x10, group); put(group, 0x18, uint16_t(2)); put(group, 0x10, mats);
            put(mats, 0, material(true)); put(mats, 8, material(kind == 7));
            put(models, i * 80 + 24, model);
            put(rec, 8, uintptr_t(0));
            return;
        }
        auto &p = params[i];
        if (kind == 0 || kind == 6) p = {{tile, 0xff102030, 0, 0, 0}};
        if (kind == 1) p = {{tile, 0x00102030, 0, 0, 0}, {0x4444, 5, 0, 0, 0}};
        if (kind == 2) p = {{0x4444, 5, 0, 1, 0}};
        put(rec, 8, presets[i]); put(presets[i], 8, tables[i]);
        put(tables[i], 4, uint32_t(0x54)); put(tables[i], 0x7c, uint32_t(p.size()));
        put(tables[i], 0x80, p.empty() ? uintptr_t(0) : uintptr_t(p.data()));
    }
};
size_t count(const std::string &part)
{
    size_t n = 0;
    for (auto &l : lines) n += l.find(part) != std::string::npos;
    return n;
}
std::string slurp()
{
    std::ifstream f(keepPath(), std::ios::binary);
    std::stringstream b;
    b << f.rdbuf();
    return b.str();
}
bool parses(const std::string &text, size_t want = 0)
{
    std::istringstream in(text);
    std::vector<Choice> out;
    const bool ok = keepParse(in, out);
    assert(!ok || out.size() == want);
    return ok;
}
void kept()
{
    Choice a{7, {}, 0x1160c8, false, {}, {}};
    a.source.g.item = 0xcc4c41a7; a.source.g.place = 0xb7174333; a.source.g.flags = 0x54;
    a.source.params = {{tile, 0xff102030, 0, 0, 0}, {0x1234, 0xffffffff, 3, 255, 2}};
    a.source.g.size = 2;
    Choice b = a;
    b.who = 8; b.rgb = 0x000001; b.source.route = routeForced; b.source.params = {}; b.source.g.size = 0;
    Choice c = a;
    c.source.g.item = 5; c.restore = true;
    // Off: nothing is written or read.
    g_cfg.garment_any = 0;
    choices = {a, b, c};
    keep(choices);
    assert(!std::filesystem::exists(keepPath()));
    g_cfg.garment_any = 1;
    keep(choices);
    const std::string line1 = "00000007 cc4c41a7 b7174333 00000054 0 1160c8 2 f574261bff10203000000000" "00001234ffffffff03ff0002\n";
    const std::string title = "Modmee garment colours 1\n";
    assert(slurp() == title + line1 + "00000008 cc4c41a7 b7174333 00000054 1 000001 0 \n");
    assert(!std::filesystem::exists(g_dir / "modmee_garment_colours.tmp"));
    std::istringstream in(slurp());
    std::vector<Choice> back;
    assert(keepParse(in, back) && back.size() == 2);
    assert(back[0].who == 7 && back[0].rgb == 0x1160c8 && sameDesign(back[0].source, a.source) && back[0].pending &&
           !back[0].restore && !back[0].world.g.actor && !back[0].doll.g.actor && back[0].source.g.size == 2);
    assert(back[1].who == 8 && sameDesign(back[1].source, b.source) && back[1].source.route == routeForced);
    // Strict reader.
    assert(parses(title) && parses(title + line1, 1));
    assert(!parses("") && !parses("Modmee garment colours 2\n" + line1) && !parses(title + line1 + line1));
    assert(!parses(title + line1.substr(0, line1.size() - 2) + "\n") && !parses(title + line1.substr(0, 50) + "\n"));
    auto bad = [&](size_t at, char ch) { auto t = line1; t[at] = ch; return !parses(title + t, 1); };
    assert(bad(0, 'G') && bad(8, '_') && bad(36, '2') && bad(45, '3') && bad(45, 'x') && bad(50, 'Z') && bad(44, '0'));
    {
        auto t = line1;
        t[55] = t[56] = '0';  // strength 0: a layered line without a live tile colour
        assert(!parses(title + t));
    }
    assert(!parses(title + "00000008 cc4c41a7 b7174333 00000054 1 000001 1 f574261bff10203000000000\n"));  // forced with a live one
    assert(!parses(title + "00000008 00000000 b7174333 00000054 1 000001 0 \n"));
    assert(parses(title + "00000008 cc4c41a7 b7174333 00000054 1 000001 1 f574261b0010203000000000\n", 1));
    std::string many = title;
    for (int i = 0; i < 65; ++i) {
        char t[80];
        snprintf(t, sizeof t, "00000008 %08x b7174333 00000054 1 000001 0 \n", 100 + i);
        many += t;
        assert(parses(many, size_t(i + 1)) == (i < 64));
    }
    // A new game start: the kept choices become session choices once, at the first sync with
    // the switch on (not used up while it is off).
    g_cfg.garment_any = 0;
    choices = {b};
    recall(choices);
    assert(choices.size() == 1);
    g_cfg.garment_any = 1;
    const auto before = lines.size();
    recall(choices);
    assert(choices.size() == 2 && choices[1].who == 7 && lines.size() == before + 1 && lines.back() == "Garment any: 2 kept colours read");
    choices.clear();
    recall(choices);
    assert(choices.empty());
    // Restore removes the line.
    choices = {c};
    keep(choices);
    assert(slurp() == title);
    puts("PASS kept colours: written only with the switch on, strict reader, read once");
}
// invoke() on route 2 against a fake image: 0x4d36f0 builds a block (a new offset per request,
// render+0x5c = -1, handler+0x418+i*4 = table flags), 0x4d3910 / 0x4d3920 store as the game's do.
int requests = 0;
uint32_t lastFlags = 0, lastCount = 0, lastFirst = 0;
void fakeRequest(uintptr_t handler, uint32_t slot, uintptr_t preset, uint32_t wear, uint32_t blend)
{
    uintptr_t table = 0, list = 0, render = 0;
    memcpy(&table, (void *)(preset + 8), 8);
    memcpy(&lastFlags, (void *)(table + 4), 4);
    memcpy(&lastCount, (void *)(table + 0x7c), 4);
    memcpy(&list, (void *)(table + 0x80), 8);
    Parameter first{};
    memcpy(&first, (void *)list, sizeof first);
    lastFirst = first.value;
    memcpy(&render, (void *)(handler + 0x300), 8);
    assert(wear == 3 && blend == 9 && slot < 64);
    const uint32_t offset = 0xf00 * uint32_t(++requests), none = 0xffffffffu;
    memcpy((void *)(render + slot * 128 + 0x74), &offset, 4);
    memcpy((void *)(render + slot * 128 + 0x5c), &none, 4);
    memcpy((void *)(handler + 0x2f0 + 0x128 + slot * 4), &lastFlags, 4);
}
int stores = 0;
void fakeOffset(uintptr_t render, uint32_t i, uint32_t v) { ++stores; memcpy((void *)(render + i * 128 + 0x74), &v, 4); }
void fakeFlags(uintptr_t first, uint32_t i, uint32_t v) { ++stores; memcpy((void *)(first + 0x128 + i * 4), &v, 4); }
void game()
{
    auto image = (uint8_t *)mmap(nullptr, 0x4d4000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(image != MAP_FAILED);
    auto jump = [&](uint32_t rva, void *to) {
        const uint8_t head[2] = {0x48, 0xb8}, tail[2] = {0xff, 0xe0};  // movabs rax, to; jmp rax
        memcpy(image + rva, head, 2); memcpy(image + rva + 2, &to, 8); memcpy(image + rva + 10, tail, 2);
    };
    jump(0x4d36f0, (void *)fakeRequest);
    jump(0x4d3910, (void *)fakeOffset);
    jump(0x4d3920, (void *)fakeFlags);
    g_base = uintptr_t(image);
    auto handler = Fake::zero(0x900), render = Fake::zero(128 * 64);
    Fake::put(handler, 0x300, render);
    auto at = [&](uint8_t *p, size_t o) { uint32_t v; memcpy(&v, p + o, 4); return v; };
    Fake::put(render, 3 * 128 + 0x5c, uint32_t(0x77));
    Garment g;
    g.actor = 0x5000; g.handler = uintptr_t(handler); g.render = uintptr_t(render); g.slot = 3; g.item = 0x5be9ad27;
    g.wear = 3; g.blend = 9; g.piece = 0x6000;
    Snapshot s;
    s.g = g;
    s.route = routeBare;
    lines.clear();
    owned.clear();
    // Bare apply: our own preset reaches the request, the new block is registered as ours.
    Copy c;
    assert(c.prepare(s, 0x11ff22, safe_read) && invoke(g, uintptr_t(c.preset.data())));
    assert(requests == 1 && lastCount == forcedSlots && lastFlags == 0 && lastFirst == (0xff000000 | unpack(0x11ff22)));
    assert(at(render, 3 * 128 + 0x74) == 0xf00 && at(render, 3 * 128 + 0x5c) == 0xffffffff && ownedBlock(g, 0xf00));
    assert(lines.size() == 1 && lines[0] == "Garment any: item 5be9ad27 slot 3 own block 0 -> 3840, bare preset");
    // A second colour: a new block, one log line per piece and mode, the first 0x5c value kept.
    Copy d;
    assert(d.prepare(s, 0x0000ff, safe_read) && invoke(g, uintptr_t(d.preset.data())));
    assert(at(render, 3 * 128 + 0x74) == 0x1e00 && ownedBlock(g, 0x1e00) && !ownedBlock(g, 0xf00) && lines.size() == 1);
    // Restore: the game loop's own no-preset step, 0x5c back.
    assert(invoke(g, 0) && stores == 2);
    assert(at(render, 3 * 128 + 0x74) == 0 && at(handler, 0x418 + 3 * 4) == 0 && at(render, 3 * 128 + 0x5c) == 0x77 && owned.empty());
    // 0x5c changed by the game since: left alone. A restore without an own block still resets.
    assert(invoke(g, uintptr_t(c.preset.data())));
    Fake::put(render, 3 * 128 + 0x5c, uint32_t(0x55));
    assert(invoke(g, 0) && at(render, 3 * 128 + 0x5c) == 0x55 && at(render, 3 * 128 + 0x74) == 0);
    assert(invoke(g, 0) && stores == 6 && at(render, 3 * 128 + 0x5c) == 0x55);
    // Borrowed: the donor's flags reach the game, the log names the donor.
    std::array<uint8_t, 0x1d8> dp{};
    std::array<uint8_t, 0x100> dt{};
    std::vector<Parameter> dl{{0x1234, 1, 0, 0, 0}};
    Fake::put(dp.data(), 8, uintptr_t(dt.data()));
    Fake::put(dt.data(), 4, uint32_t(0x54));
    Fake::put(dt.data(), 8, uint32_t(0xabcdef01));
    Fake::put(dt.data(), 0x7c, uint32_t(1));
    Fake::put(dt.data(), 0x80, uintptr_t(dl.data()));
    donorItem = 0xc001;
    s.donor = uintptr_t(dp.data());
    Copy e;
    assert(e.prepare(s, 0x11ff22, safe_read) && invoke(g, uintptr_t(e.preset.data())));
    assert(lastFlags == 0x54 && lastCount == 1 + forcedSlots && at(handler, 0x418 + 3 * 4) == 0x54);
    assert(lines.back() == "Garment any: item 5be9ad27 slot 3 own block 0 -> 15360, preset borrowed from item 0000c001");
    assert(invoke(g, 0) && at(handler, 0x418 + 3 * 4) == 0 && at(render, 3 * 128 + 0x74) == 0);
    // A piece with a preset never takes the no-preset restore; a wrong image is refused.
    const auto calls = requests + stores;
    Garment p = g;
    p.preset = uintptr_t(dp.data());
    assert(!invoke(p, 0) && requests + stores == calls);
    siteOk = false;
    assert(!invoke(g, 0) && !invoke(g, uintptr_t(c.preset.data())) && requests + stores == calls);
    siteOk = true;
    // The real request for a preset piece: its argument as given.
    assert(invoke(p, uintptr_t(c.preset.data())) && requests == 5 && lastCount == forcedSlots);
    owned.clear();
    munmap(image, 0x4d4000);
    puts("PASS invoke on route 2: own preset to the request, own block registered, restore = the game's no-preset step");
}
// Route 2 (garment_any bit 4): pieces without a preset.
void bare()
{
    Fake f(5);
    f.piece(0, 0xc000, 1);  // a preset, list out of key order: no donor
    f.piece(1, 0xc001, 0);  // a preset with a sorted list: the donor
    f.piece(2, 0x5be9ad27, 4);
    f.piece(3, 0xc003, 7);
    f.piece(4, 0xc004, 8);
    const auto ped = uintptr_t(f.ped);
    int st = -1;
    // The classes, whatever the switch: the game's own branch for each piece.
    for (int bits : {0, 1, 4, 12}) {
        g_cfg.garment_any = bits;
        Snapshot s;
        assert(sampleAny(ped, 2, s, bits, &st) == bool(bits & 4) && st == stNoPreset);
        assert(sample(ped, 2, s) == bool(bits & 4));
        Snapshot k;
        assert(!sampleAny(ped, 3, k, bits, &st) && st == stKeptBlock && !sample(ped, 3, k));
        Snapshot r;
        assert(!sampleAny(ped, 4, r, bits, &st) && st == stNotReady && !sample(ped, 4, r));
    }
    // What the reader fills for a route 2 piece: no preset, no list, the record's own bytes.
    g_cfg.garment_any = 4;
    Snapshot s;
    assert(sample(ped, 2, s) && s.route == routeBare && s.g.item == 0x5be9ad27 && !s.g.preset && !s.g.table &&
           !s.g.size && s.params.empty() && s.offset == 0 && s.g.wear == 3 && s.g.blend == 9 && s.g.piece && !s.donor);
    assert(baseColour(s) == 0x808080);
    // Bit 8: the first worn preset whose list is in key order (piece 1, not the unsorted piece 0).
    g_cfg.garment_any = 12;
    g_now = 1;
    Snapshot b;
    assert(sample(ped, 2, b) && b.donor == uintptr_t(f.presets[1]) && donorItem == 0xc001);
    assert(sameDesign(s, b) && s != b);
    g_now = 2;
    f.piece(1, 0xc001, 1);  // no sorted list left: bare again
    Snapshot n;
    assert(sample(ped, 2, n) && !n.donor);
    f.piece(1, 0xc001, 0);
    // The block put on by our request: still admitted, keyed to actor, slot and item.
    g_cfg.garment_any = 4;
    Fake::put(f.render, 2 * 128 + 0x74, uint32_t(0xf00 * 9));
    Snapshot o;
    assert(!sampleAny(ped, 2, o, 4, &st) && st == stNotReady);
    own(o.g, 0xf00 * 9, 0x1234);
    assert(sampleAny(ped, 2, o, 4, &st) && st == stNoPreset && o.offset == 0xf00 * 9);
    own(o.g, 0xf00 * 10, 0xffffffff);  // a later request: new offset, the first wrinkle value stays
    Snapshot p;
    assert(!sampleAny(ped, 2, p, 4, &st) && st == stNotReady);
    Fake::put(f.render, 2 * 128 + 0x74, uint32_t(0xf00 * 10));
    assert(sampleAny(ped, 2, p, 4, &st));
    Garment other = p.g;
    other.item = 0xc003;
    assert(!ownedBlock(other, 0xf00 * 10));
    other = p.g;
    other.actor += 8;
    assert(!ownedBlock(other, 0xf00 * 10) && !ownedBlock(p.g, 0));
    uint32_t w = 0;
    assert(disown(p.g, w) && w == 0x1234 && !disown(p.g, w) && owned.empty());
    assert(!sampleAny(ped, 2, p, 4, &st) && st == stNotReady);
    Fake::put(f.render, 2 * 128 + 0x74, uint32_t(0));
    // The registry stays bounded.
    for (uint32_t k = 0; k < 200; ++k) {
        Garment g = p.g;
        g.item = 0x100 + k;
        own(g, 0xf00, 0);
    }
    assert(owned.size() == 128 && owned.front().item == 0x100 + 72);
    owned.clear();
    // Census: the class of every no-preset piece and whether the wheel reaches it.
    seen.clear(); lines.clear();
    g_cfg.garment_any = 0;
    census(ped);
    assert(count("item 5be9ad27 place 00009002 no-preset, 0 entries, 0 tile, 0 live, block 0, sorted 1, wheel 0") == 1);
    assert(count("item 0000c003 place 00009003 kept-block") == 1 && count("item 0000c004 place 00009004 not-ready") == 1);
    assert(count("item 0000c001 place 00009001 layered, 1 entries, 1 tile, 1 live, block 7680, sorted 1, wheel 1") == 1);
    assert(lines.back() == "Garment any: 5 worn pieces, wheel reaches 1, garment_any=0");
    seen.clear(); lines.clear();
    g_cfg.garment_any = 4;
    census(ped);
    assert(count("item 5be9ad27 place 00009002 no-preset, 0 entries, 0 tile, 0 live, block 0, sorted 1, wheel 1") == 1);
    assert(count("kept-block, 0 entries, 0 tile, 0 live, block 0, sorted 1, wheel 0") == 1);
    assert(lines.back() == "Garment any: 5 worn pieces, wheel reaches 2, garment_any=4");
    seen.clear(); lines.clear();
    g_cfg.garment_any = 5;
    census(ped);
    assert(lines.back() == "Garment any: 5 worn pieces, wheel reaches 3, garment_any=5");
    // Unreadable materials: refused as a field error, never admitted.
    {
        Fake u(1);
        u.piece(0, 0xd000, 4);
        uintptr_t model = 0;
        memcpy(&model, u.models + 24, 8);
        Fake::put((uint8_t *)model, 0x10, uintptr_t(0));
        Snapshot x;
        assert(!sampleAny(uintptr_t(u.ped), 0, x, 15, &st) && st == stFields);
        assert(keepsBlock(model) == -1);
    }
    // A kept route 2 colour: no list, no flags.
    const std::string title = "Modmee garment colours 1\n";
    assert(parses(title + "00000007 5be9ad27 00009002 00000000 2 ff0000 0 \n", 1));
    assert(!parses(title + "00000007 5be9ad27 00009002 00000054 2 ff0000 0 \n"));
    assert(!parses(title + "00000007 5be9ad27 00009002 00000000 2 ff0000 1 f574261b0010203000000000\n"));
    assert(!parses(title + "00000007 5be9ad27 00009002 00000000 3 ff0000 0 \n"));
    {
        Choice c{7, {}, 0xff0000, false, {}, {}};
        c.source = s;
        g_cfg.garment_any = 4;
        std::vector<Choice> one{c};
        keep(one);
        assert(slurp() == title + "00000007 5be9ad27 00009002 00000000 2 ff0000 0 \n");
        std::istringstream in(slurp());
        std::vector<Choice> back;
        assert(keepParse(in, back) && back.size() == 1 && sameDesign(back[0].source, s));
    }
    g_cfg.garment_any = 0;
    puts("PASS route 2: no-preset classes in the game's order, bare or borrowed donor, own blocks, census, kept colours");
}
void check()
{
    Fake f(7);
    const int kinds[] = {0, 1, 2, 3, 4, 5, 6};
    for (unsigned i = 0; i < 7; ++i) f.piece(i, 0xa000 + i, kinds[i]);
    const auto ped = uintptr_t(f.ped);
    const int want[] = {stLayered, stForced, stForced, stForced, stNoPreset, stNotReady, stNoBlock};
    // garment_any=0: exactly the pieces 0.35 colours.
    for (unsigned i = 0; i < 7; ++i) {
        Snapshot s;
        int st = -1;
        assert(sample(ped, i, s) == (i == 0));
        Snapshot t;
        assert(sampleAny(ped, i, t, false, &st) == (i == 0) && (st == want[i] || (i == 3 && st == stNoTable)));
        Snapshot u;
        assert(sampleAny(ped, i, u, true, &st) == (want[i] <= stForced) && st == want[i]);
        assert(u.route == (want[i] == stForced ? routeForced : routeLayered));
        if (want[i] <= stForced) assert(u.g.item == 0xa000 + i && u.g.wear == 3 && u.g.blend == 9 && u.params == f.params[i]);
    }
    Snapshot beyond;
    assert(!sample(ped, 7, beyond) && !sample(0, 0, beyond) && !sample(ped + 4, 0, beyond));
    // The game's order: a closed gate comes before the preset, the preset before the built flag.
    {
        Snapshot s;
        int st = -1;
        Fake::put(f.handler, 0x318 + 4 * 4, uint32_t(0));
        assert(!sampleAny(ped, 4, s, true, &st) && st == stNotReady);
        Fake::put(f.handler, 0x318 + 4 * 4, uint32_t(1));
        Fake::put(f.list + 0x110 * 4, 0x26, uint8_t(0));
        assert(!sampleAny(ped, 4, s, true, &st) && st == stNoPreset && s.offset == 0);
        Fake::put(f.list + 0x110 * 4, 0x26, uint8_t(1));
    }
    puts("PASS garment_any=0 reads the same pieces as before; every refusal has its reason");
    g_cfg.garment_any = 1;
    for (unsigned i = 0; i < 7; ++i) {
        Snapshot s;
        assert(sample(ped, i, s) == (want[i] <= stForced));
        if (want[i] == stForced) {
            assert(s.route == routeForced && baseColour(s) >= 0);
            Copy c;
            assert(c.prepare(s, 0x336699, safe_read));
            assert(std::any_of(c.params.begin(), c.params.end(), usable));
        }
    }
    puts("PASS garment_any=1 admits preset pieces without a live tile colour");
    // Census: one line per piece and a total, again only after a change.
    census(ped);
    assert(lines.size() == 8 && count("Garment any: slot") == 7);
    assert(count("item 0000a000 place 00009000 layered, 1 entries, 1 tile, 1 live, block 3840") == 1);
    assert(count("item 0000a001 place 00009001 forced, 2 entries, 1 tile, 0 live") == 1);
    // the fake's kind 1 lists tiletint before a lower key: out of the builder's order
    assert(count("item 0000a000 place 00009000 layered, 1 entries, 1 tile, 1 live, block 3840, sorted 1") == 1);
    assert(count("forced, 2 entries, 1 tile, 0 live, block 7680, sorted 0") == 1);
    assert(count("item 0000a003 place 00009003 forced, 0 entries") == 1);
    assert(count("item 0000a004 place 00009004 no-preset") == 1 && count("not-ready") == 1 && count("no-block") == 1);
    assert(lines.back() == "Garment any: 7 worn pieces, wheel reaches 4, garment_any=1");
    assert(stageOf(0xa004) == stNoPreset && stageOf(0xa001) == stForced && stageOf(0xbeef) == -1);
    census(ped);
    assert(lines.size() == 8 && natives.empty());
    f.piece(4, 0xa0f4, 4);
    census(ped);
    assert(lines.size() == 10 && count("item 0000a0f4") == 1 && count("Garment any: slot") == 8);
    g_cfg.garment_any = 0;
    seen.clear(); lines.clear();
    census(ped);
    assert(lines.back() == "Garment any: 7 worn pieces, wheel reaches 1, garment_any=0" && natives.empty());
    puts("PASS census lines, repeated only after a change, with the switch off too");
    // Probe: only with bit 2, only on a copy, once per copy, six slots.
    g_cfg.garment_any = 2;
    player = ped;
    seen.clear(); lines.clear();
    census(ped);
    assert(natives.empty() && count("tint probe skipped") == 1);
    player = ped + 0x1000;
    seen.clear(); lines.clear();
    census(ped);
    assert(natives.size() == 6 && lines.back() == "Garment any: tint probe on the F5 copy, 6 of 6 slots accepted (magenta tintoverride)");
    for (int slot = 0; slot < 6; ++slot) {
        auto &[hash, a] = natives[slot];
        assert(hash == 0x81DAE8386FD92B07ULL && a.size() == 6 && a[0] == ped && a[1] == 77 && a[2] == uint64_t(slot) &&
               a[3] == 0xf08653a5u);
        float v[4];
        memcpy(v, &a[4], 16);
        assert(v[0] == 1 && v[1] == 0 && v[2] == 1 && v[3] == 1);
    }
    seen.clear();
    census(ped);
    assert(natives.size() == 6);
    // No texture piece worn: nothing to probe.
    Fake g(1);
    g.piece(0, 0xb000, 0);
    seen.clear();
    census(uintptr_t(g.ped));
    assert(natives.size() == 6);
    g_cfg.garment_any = 1;
    g.piece(0, 0xb001, 4);
    census(uintptr_t(g.ped));
    assert(natives.size() == 6);
    puts("PASS tint probe: copy only, once, six slots, bit 2 only");
    kept();
    bare();
    game();
}
}
int main(int, char **argv)
{
    g_dir = argv[1];
    clothing_rgb::check();
}
"""

# The F5 session on a forced piece: the stubs of garment_session.py, another scenario.
session_text = (root / "tests" / "garment_session.py").read_text()
scope = {"__file__": str(root / "tests" / "garment_session.py")}
exec(session_text[:session_text.index("with TemporaryDirectory() as tmp:")], scope)
head = scope["code"]
head = head[:head.index("void check(){")]
session = head + r"""
void check(){
    std::array<uint8_t,0x1d8> outer{};
    std::array<uint8_t,0x100> inner{};
    // A switched-off tile colour: the forced route. invoke() reads the first entry of the copy.
    doll.params={{tile,0x00212121,0,0,0}};
    doll.route=routeForced;
    auto &g=doll.g;
    g.actor=1;g.slot=5;g.size=1;g.item=10;g.place=11;g.piece=50;
    g.preset=uintptr_t(outer.data());g.table=uintptr_t(inner.data());
    g.colours=uintptr_t(doll.params.data());
    memcpy(outer.data()+8,&g.table,8);memcpy(inner.data()+0x7c,&g.size,4);
    memcpy(inner.data()+0x80,&g.colours,8);
    doll.offset=3840;player=doll;player.g.actor=2;player.g.slot=14;
    g_cc.page=3;open=false;worn={doll};
    // The card shows the wheel and opens the piece.
    CcView card;card.rows.resize(2);card.rows[1].dye_item=11;
    decorate(card);
    assert(card.rows[0].dye_rgb==0x212121 && card.rows[1].dye_rgb<0);
    requestCard(10,0);processLive();
    assert(open && !requested.item && current==0 && material_rgb::garment.base==0x212121);
    CcView menu;
    assert(clothesPanel(menu) && menu.labels.size()==4 && menu.labels[2]=="Colour");
    // Apply in F5, wear in the world, restore both.
    material_rgb::garment.rgb=0xff0018;
    edit(apply);
    assert(calls==1 && doll.offset==0x1ff0018 && choices.size()==1 && choices[0].source.route==routeForced);
    menu={};assert(clothesPanel(menu) && menu.labels.back()=="Restore original colour");
    g_cc.open=false;advance();
    assert(calls==2 && player.offset==0x1ff0018);
    advance(50);assert(calls==2);
    // A world piece on the other route is a different design: never recoloured.
    auto keep=player;
    player.route=routeLayered;player.offset=3840;choices[0].pending=true;advance(20);
    assert(player.offset==3840 && calls==2);
    player=keep;
    g_cc.open=true;doll.offset=3840;edits.clear();advance();
    assert(doll.offset==0x1ff0018 && edits.size()==1);
    edit(reset);assert(doll.offset==3840);
    g_cc.open=false;advance();
    assert(player.offset==3840 && choices.empty());
    // The inline card wheel drives the same route.
    g_cc.open=true;g_cc.page=3;open=false;edits.clear();worn={doll};current=0;g_now+=5;
    card={};card.rows.resize(1);decorate(card);
    const auto before=calls;
    cardColour(card.rows[0],false,(240<<14)|(100<<7)|100);processLive();
    assert(calls==before+1 && doll.offset==0x10000ff);
    // A worn item the wheel cannot reach: the note names the census reason.
    worn={doll};open=false;g_now+=5;
    auto refused=[&](int stage,int bits){
        censusStage=stage;anyBits=bits;g_cc_note.clear();
        requestCard(11,0);processLive();g_now+=3.01;processLive();
        assert(!open && !requested.item);
        return g_cc_note;
    };
    assert(refused(stForced,0).find("garment_any")!=std::string::npos);
    assert(refused(stNoPreset,0).find("no colour preset")!=std::string::npos);
    assert(refused(stNoPreset,4).find("No editable")!=std::string::npos);
    assert(refused(stKeptBlock,15).find("texture other people share")!=std::string::npos);
    assert(refused(stNotReady,1).find("still being put on")!=std::string::npos);
    assert(refused(-1,1).find("No editable")!=std::string::npos);
    assert(refused(stForced,1).find("No editable")!=std::string::npos);
    censusStage=-1;anyBits=0;
    puts("PASS forced piece: card, wheel, F5 preview, world wear, restore, route isolation, refusal notes");
    // Route 2: a piece without a preset on the default block (offset 0). Restore is the default
    // block again (invoke with arg 0, the stub's offset 0).
    open=false;edits.clear();choices.clear();g_now+=5;
    doll=Snapshot{};doll.route=routeBare;
    doll.g.actor=1;doll.g.slot=6;doll.g.item=20;doll.g.place=21;doll.g.piece=60;doll.g.wear=3;doll.g.blend=9;
    player=doll;player.g.actor=2;player.g.slot=9;
    g_cc.page=3;g_cc.open=true;worn={doll};g_wd_seen={10,11,20};
    card={};card.rows.resize(1);card.rows[0].dye_item=20;
    decorate(card);
    assert(card.rows[0].dye_rgb==0x808080);
    requestCard(20,0);processLive();
    assert(open && current==0 && material_rgb::garment.base==0x808080);
    material_rgb::garment.rgb=0x00ff00;
    const auto calls2=calls;
    edit(apply);
    assert(calls==calls2+1 && doll.offset==0x100ff00 && choices.size()==1 && choices[0].source.route==routeBare);
    g_cc.open=false;advance();
    assert(calls==calls2+2 && player.offset==0x100ff00);
    // A borrowed donor on the world side (bit 8) is the same design; its list gets the block.
    std::array<uint8_t,0x1d8> dp{};std::array<uint8_t,0x100> dt{};
    std::vector<Parameter> dl{{0xff000001,9,0,0,0}};
    const uintptr_t tp=uintptr_t(dt.data()),lp=uintptr_t(dl.data());const uint32_t dn=1;
    memcpy(dp.data()+8,&tp,8);memcpy(dt.data()+0x7c,&dn,4);memcpy(dt.data()+0x80,&lp,8);
    player.donor=uintptr_t(dp.data());player.offset=0;choices[0].pending=true;choices[0].world=Snapshot{};advance(20);
    assert(player.offset==0x100ff00 && calls==calls2+3);
    g_cc.open=true;doll.offset=0;edits.clear();advance();
    assert(doll.offset==0x100ff00 && edits.size()==1);
    edit(reset);assert(doll.offset==0);
    g_cc.open=false;advance();
    assert(player.offset==0 && choices.empty());
    puts("PASS no-preset piece (route 2): card, wheel, F5 preview, world wear, restore to the default block");
}
}
int main(){clothing_rgb::check();}
"""

# garment_any=0 must stay the default, and the switch must be read from modmee.ini.
plugin = (src / "plugin.cpp").read_text()
assert "int garment_any = 0;" in plugin and '"garment_any=0\\n"' in plugin
assert 'k == "garment_any") c.garment_any = std::clamp(atoi(v.c_str()), 0, 15);' in plugin
assert "sampleAny(ped, i, s, g_cfg.garment_any, nullptr)" in body
# Route 2 restore is the game loop's own no-preset step, and __try stays out of functions with C++ objects.
assert "store(0x4d3920, g.handler + 0x2f0, g.slot) || !store(0x4d3910, g.render, g.slot)" in body
for fn in ("bool request(const Garment &g, uintptr_t arg)", "bool store(uint32_t rva, uintptr_t first, uint32_t slot)",
           "bool poke(uintptr_t at, uint32_t v)"):
    part = body[body.index(fn):body.index("\n}\n", body.index(fn))]
    assert "__try" in part and "std::" not in part and "logf" not in part, fn
print("PASS garment_any is off by default and read from modmee.ini")

flags = ["clang++", "-std=c++20", "-O1", "-g", "-Isource/src", "-fsanitize=address,undefined",
         "-fno-sanitize-recover=all", "-no-pie", "-Wall", "-Wno-unused-function", "-Wno-unused-variable",
         "-x", "c++", "-"]
with TemporaryDirectory() as tmp:
    for name, code in (("unit", unit), ("reader", reader), ("session", session)):
        runner = Path(tmp) / name
        subprocess.run(flags + ["-o", str(runner)], cwd=root, input=code, text=True, check=True)
        subprocess.run([str(runner), tmp], check=True, env={"ASAN_OPTIONS": "detect_leaks=0"})

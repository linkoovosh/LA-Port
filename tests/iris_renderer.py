"""Compile the iris layout check and run it against the stock function and the runners' detour of it.

The renderer function (1.0.2.1 +4f669b0) is either stock or detoured the way larp-loader runners place it
(crates/larp-loader/src/detour.rs): E9 to a relay "jmp [rip+0]; <hook>" in a page the runner allocates near the
game on every start, then the copy of the displaced prologue and the jump back. The relay address differs between
runs (#66, #89, #94), so the check follows the jump. tests/iris_hosts.txt has the section tables and hook RVAs of the
official Vodka 0.7.7 and 0.8.1 builds (tests/_iris_hosts_fixture.py); the hook must lie in the host's code.
"""
from pathlib import Path
import random
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
surface = (src / "iris_surface.inc").read_text()
live = (src / "iris_live.inc").read_text()
display = (src / "face_display.inc").read_text()
sig = live[live.index("uintptr_t probe_site="):live.index("bool abi()", live.index("uintptr_t probe_site="))]
gate = surface[surface.index("const char* renderer_why"):surface.index("struct Material")]
local = display[display.index("static bool local("):display.index("template<size_t N>\nstatic bool matchesUpdate")]

hosts = {}
for line in (root / "tests/iris_hosts.txt").read_text().splitlines():
    words = line.split()
    if not words or words[0].startswith("#"):
        continue
    if words[0] == "host":
        name = words[1]
        hosts[name] = {"sections": []}
    elif words[0] == "section":
        hosts[name]["sections"].append((int(words[1], 16), int(words[2], 16), words[3]))
    elif words[0] == "hook":
        hosts[name]["hook"] = int(words[1], 16)
assert {"0.7.7", "0.8.1"} <= set(hosts), hosts
for name, h in hosts.items():
    text = [s for s in h["sections"] if s[2] == "x"]
    assert len(text) == 1 and text[0][0] <= h["hook"] < text[0][0] + text[0][1], name

# Relay addresses relative to the game image base. The first three were reported by players and the owner's PC
# (E9 DB A2 06 FB, E9 8B A4 05 FB and E9 0B A6 06 FB: slots 67, 76 and 84 of a page below the image); the rest are
# pages a runner could pick within a 32-bit jump of the function.
rng = random.Random(410)
relays = [-0x2F370, -0x3F1C0, -0x2F040, 0x0A000000 - 0x10000 + 0x30, -0x7FFF0000 + 0x4F66000]
relays += [rng.randrange(-0x70000000, 0x70000000) & ~0xFFF | 0x30 * rng.randrange(85) for _ in range(6)]

hosts_cpp = ",\n".join(
    "{%s, 0x%x, {%s}}" % ('"' + n + '"', h["hook"],
                          ", ".join("{0x%x, 0x%x, '%s'}" % s for s in h["sections"]))
    for n, h in hosts.items())
fixture = r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>
using DWORD = uint32_t;
constexpr DWORD MEM_COMMIT = 0x1000, MEM_IMAGE = 0x1000000, MEM_PRIVATE = 0x20000;
constexpr DWORD PAGE_NOACCESS = 0x01, PAGE_READONLY = 0x02, PAGE_READWRITE = 0x04, PAGE_EXECUTE = 0x10,
    PAGE_EXECUTE_READ = 0x20, PAGE_EXECUTE_READWRITE = 0x40, PAGE_EXECUTE_WRITECOPY = 0x80, PAGE_GUARD = 0x100;
struct MEMORY_BASIC_INFORMATION { void *BaseAddress, *AllocationBase; size_t RegionSize; DWORD State, Protect, Type; };
// The process: vodka.exe at its preferred base (sections from tests/iris_hosts.txt), the game image, a runner
// relay page, and another module's image. Memory holds bytes; regions answer VirtualQuery.
constexpr uintptr_t kHost = 0x140000000, kGame = 0x7FF640000000, kOther = 0x7FFA10000000;
constexpr uintptr_t SETTER = 0x4f66840, site = 0x4f669b0, INDEX_SETTER = site, fn = kGame + site;
struct Region { uintptr_t base; size_t size; DWORD protect, type; uintptr_t alloc; };
std::vector<Region> regions;
std::map<uintptr_t, std::vector<uint8_t>> memory;
bool setter = true;
bool safe_read(uintptr_t p, void* out, size_t n){
    if (p == kGame + SETTER) {
        const uint8_t bytes[] = {0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x45,0x84,0xc0,0x0f,0x85,0x86,0,0,0,0x48,0x89,0xce};
        if (!setter || n != sizeof bytes) return false;
        memcpy(out, bytes, n);
        return true;
    }
    auto it = memory.upper_bound(p);
    if (it == memory.begin()) return false;
    --it;
    const size_t at = p - it->first;
    if (at > it->second.size() || n > it->second.size() - at) return false;
    memcpy(out, it->second.data() + at, n);
    return true;
}
void* GetModuleHandleW(const void*) { return reinterpret_cast<void*>(kHost); }
bool VirtualQuery(const void* a, MEMORY_BASIC_INFORMATION* m, size_t){
    const auto p = reinterpret_cast<uintptr_t>(a);
    for (const auto& r : regions)
        if (p >= r.base && p - r.base < r.size) {
            const uintptr_t page = p & ~uintptr_t(0xFFF);
            *m = {reinterpret_cast<void*>(page), reinterpret_cast<void*>(r.alloc), r.base + r.size - page, MEM_COMMIT, r.protect, r.type};
            return true;
        }
    return false;
}
namespace face_display {
""" + local + r"""
}
uintptr_t g_base = kGame;
#define IRIS_AT(x) (g_base + (x))
namespace tex { bool abi(){return true;} bool bind_abi(){return true;} }
namespace pool {
bool g_fault=false;
bool abi(){return true;}
""" + sig + "}\n" + gate + r"""
struct Section { uint32_t va, size; char kind; };
struct HostBuild { const char* name; uint32_t hook; std::vector<Section> sections; };
const std::vector<HostBuild> builds = {
""" + hosts_cpp + r"""
};
const std::vector<int64_t> relays = {""" + ", ".join(str(r) for r in relays) + r"""};
using Bytes = std::vector<uint8_t>;
const Bytes prologue = {0x41,0x57,0x41,0x56,0x41,0x54};
const Bytes body = {0x56,0x57,0x53,0x48,0x83,0xec,0x48,0x48,0x8b,0x41,0x30,0x48,0x85,0xc0,0x74,0x6a,0x48,0x89};
Bytes cat(Bytes a, const Bytes& b) { a.insert(a.end(), b.begin(), b.end()); return a; }
Bytes u64(uint64_t v) { Bytes b(8); memcpy(b.data(), &v, 8); return b; }
// detour.rs: the function's jump, and in the runner's page the relay then the copy of the displaced bytes.
Bytes entry_to(uintptr_t relay) {
    const int32_t rel = int32_t(int64_t(relay) - int64_t(fn + 5));
    Bytes e = {0xe9, 0, 0, 0, 0, 0xcc};
    memcpy(e.data() + 1, &rel, 4);
    return cat(e, body);
}
Bytes relay_for(uintptr_t hook) {
    const Bytes jump = {0xff,0x25,0,0,0,0};
    return cat(cat(cat(cat(jump, u64(hook)), prologue), jump), u64(fn + prologue.size()));
}
void process(const HostBuild& b, uintptr_t relay, const Bytes& entry, const Bytes& slot) {
    regions.clear(); memory.clear();
    regions.push_back({kHost, 0x1000, PAGE_READONLY, MEM_IMAGE, kHost});
    for (auto& s : b.sections)
        regions.push_back({kHost + s.va, (s.size + 0xFFF) & ~size_t(0xFFF),
                           DWORD(s.kind == 'x' ? PAGE_EXECUTE_READ : s.kind == 'w' ? PAGE_READWRITE : PAGE_READONLY), MEM_IMAGE, kHost});
    regions.push_back({kGame, 0x9000000, PAGE_EXECUTE_READ, MEM_PRIVATE, kGame});
    regions.push_back({kOther, 0x100000, PAGE_EXECUTE_READ, MEM_IMAGE, kOther});
    const uintptr_t page = relay & ~uintptr_t(0xFFF);
    regions.push_back({page, 0x1000, PAGE_EXECUTE_READ, MEM_PRIVATE, page});
    Bytes p(0x1000, 0);
    std::copy(slot.begin(), slot.end(), p.begin() + (relay - page));
    p.resize(std::min<size_t>(0x1000, relay - page + slot.size()));
    memory[page] = p;
    memory[fn] = entry;
}
bool refused(const char* why) {
    if (abi_ok()) return false;
    if (why && strcmp(renderer_why, why)) { fprintf(stderr, "refused for '%s', expected '%s'\n", renderer_why, why); return false; }
    return pool::probe_site == site;
}
int main(){
    size_t accepted = 0, mutations = 0, shorts = 0, hooks = 0;
    // The entries players and the owner's PC logged are these relays.
    const Bytes seen[] = {{0xe9,0xdb,0xa2,0x06,0xfb,0xcc}, {0xe9,0x8b,0xa4,0x05,0xfb,0xcc}, {0xe9,0x0b,0xa6,0x06,0xfb,0xcc}};
    for (size_t i = 0; i < 3; ++i) assert(cat(seen[i], body) == entry_to(kGame + relays[i]));
    // Stock: no relay page is read.
    const HostBuild& any = builds.front();
    process(any, kGame - 0x2F370, cat(prologue, body), {});
    assert(abi_ok()); ++accepted;
    for (size_t i = 0; i < 24; ++i) {
        memory[fn] = cat(prologue, body); memory[fn][i] ^= 1;
        assert(!abi_ok() && pool::probe_site == site); ++mutations;
        memory[fn].resize(i); assert(refused("entry unreadable")); ++shorts;
    }
    for (auto& b : builds) {
        const uintptr_t hook = kHost + b.hook;
        for (int64_t at : relays) {
            const uintptr_t relay = kGame + at;
            const Bytes entry = entry_to(relay), slot = relay_for(hook);
            process(b, relay, entry, slot);
            if (!abi_ok()) { fprintf(stderr, "%s relay %lld refused: %s\n", b.name, (long long)at, renderer_why); return 1; }
            ++accepted;
            setter = false; assert(!abi_ok() && pool::probe_site == SETTER); setter = true;
            pool::g_fault = true; assert(!abi_ok()); pool::g_fault = false;
            for (size_t i = 0; i < entry.size(); ++i) {
                memory[fn] = entry; memory[fn][i] ^= 1;
                assert(!abi_ok() && pool::probe_site == site); ++mutations;
                memory[fn].resize(i); assert(refused("entry unreadable")); ++shorts;
            }
            memory[fn] = entry;
            for (size_t i = 0; i < slot.size(); ++i) {
                process(b, relay, entry, Bytes(slot.begin(), slot.begin() + i));
                assert(refused("no runner relay at the jump")); ++shorts;
                if (i >= 6 && i < 14) continue;  // the hook itself: placements below
                Bytes s = slot; s[i] ^= 1;
                process(b, relay, entry, s);
                assert(refused(i < 6 ? "no runner relay at the jump" : i < 26 ? "runner relay keeps no original"
                                     : "runner original returns elsewhere")); ++mutations;
            }
            // The hook must be code of the host executable itself.
            uint32_t text = 0, text_end = 0, rdata = 0, data = 0;
            for (auto& s : b.sections) {
                if (s.kind == 'x') { text = s.va; text_end = s.va + s.size; }
                if (s.kind == 'r' && !rdata) rdata = s.va;
                if (s.kind == 'w') data = s.va;
            }
            for (uintptr_t ok : {kHost + text, kHost + text_end - 1, hook + 1}) {
                process(b, relay, entry, relay_for(ok)); assert(abi_ok()); ++hooks;
            }
            for (uintptr_t bad : {uintptr_t(0), kHost, kHost + rdata, kHost + data, kGame + site, relay, kOther + 0x1000,
                                  uintptr_t(kHost + text_end + 0x100000000ULL)}) {
                process(b, relay, entry, relay_for(bad)); assert(refused("hook outside the runner's code")); ++hooks;
            }
        }
    }
    // A page that is not a runner relay: the jump lands on other code.
    process(any, kGame - 0x2F370, entry_to(kGame - 0x2F370), Bytes(34, 0x90));
    assert(refused("no runner relay at the jump"));
    // A relay without the kept original (detour.rs replace(): the function is gone) is refused.
    Bytes replaced = relay_for(kHost + any.hook); replaced.resize(14); replaced.resize(34, 0xcc);
    process(any, kGame - 0x2F370, entry_to(kGame - 0x2F370), replaced);
    assert(refused("runner relay keeps no original"));
    printf("PASS stock and %zu detoured layouts on %zu real Vodka builds (relays at %zu addresses), %zu mutations, "
           "%zu short reads, %zu hook placements, setter mismatch and fault latch\n",
           accepted - 1, builds.size(), relays.size(), mutations, shorts, hooks);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    subprocess.run(["clang++", "-std=c++20", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-x", "c++", "-", "-o", "gate"], cwd=tmp, input=fixture, text=True, check=True)
    subprocess.run(["./gate"], cwd=tmp, check=True)

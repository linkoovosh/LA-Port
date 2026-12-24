"""Compile the character slot's setup check (characters/atlas_session.inc knownSetup) and run it on runner layouts.

A runner that maps the game as a DLL rewrites "mov rdx, gs:[0x58]" at setup+0x13 (and four other sites) as
"call <thunk>; nop4" (larp-loader tls.rs). The thunk page is allocated near the image per run, so the call's
displacement differs (#95: E8 18 C4 D5 FF on the layout reviewed first, E8 18 C4 DD 0A on Vodka 0.8.1). The function
bytes here are synthetic, with four bytes forged so the CRC-32 of the stock form is the one the check expects.
"""
from pathlib import Path
import random
import struct
import subprocess
import tempfile
import zlib

root = Path(__file__).resolve().parents[1]
session = (root / "source/src/characters/atlas_session.inc").read_text()
check = session[session.index("bool tlsAccessor("):session.index("bool watchStock(")]
assert "0xfd147635u" in check

WANT, SIZE, AT = 0xfd147635, 0x208, 0x13
STOCK = bytes.fromhex("65488b142558000000")


def forge(data, offset, want):
    """Set data[offset:offset+4] so that zlib.crc32(data) == want (CRC-32 is affine over GF(2))."""
    data = bytearray(data)
    data[offset:offset + 4] = bytes(4)
    base = zlib.crc32(data)
    cols = []
    for bit in range(32):
        trial = bytearray(data)
        trial[offset + bit // 8] ^= 1 << (bit % 8)
        cols.append(zlib.crc32(trial) ^ base)
    # Solve sum(x_i * cols[i]) == want ^ base by Gaussian elimination over GF(2).
    rows = [(cols[i], 1 << i) for i in range(32)]
    target, pick = want ^ base, 0
    basis = []
    for vec, mask in rows:
        for bv, bm in basis:
            if vec ^ bv < vec:
                vec, mask = vec ^ bv, mask ^ bm
        if vec:
            basis.append((vec, mask))
            basis.sort(reverse=True)
    for bv, bm in basis:
        if target ^ bv < target:
            target, pick = target ^ bv, pick ^ bm
    assert target == 0, "not solvable"
    for bit in range(32):
        if pick >> bit & 1:
            data[offset + bit // 8] ^= 1 << (bit % 8)
    assert zlib.crc32(data) == want
    return bytes(data)


rng = random.Random(95)
body = bytearray(rng.randrange(256) for _ in range(SIZE))
body[AT:AT + 9] = STOCK
stock = forge(body, 0x200, WANT)
assert stock[AT:AT + 9] == STOCK

fixture = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
uintptr_t g_base = 0x7FF8590C0000;
std::map<uintptr_t, std::vector<uint8_t>> memory;
bool safe_read(uintptr_t p, void* out, size_t n){
    auto it = memory.upper_bound(p);
    if (it == memory.begin()) return false;
    --it;
    const size_t at = p - it->first;
    if (at > it->second.size() || n > it->second.size() - at) return false;
    memcpy(out, it->second.data() + at, n);
    return true;
}
""" + check + r"""
using Bytes = std::vector<uint8_t>;
const Bytes stock = {""" + ",".join(str(b) for b in stock) + r"""};
const int refs[] = {0x297e18, 0x298218, 0x298240, 0x28bc03};
constexpr uintptr_t SETUP = 0x293c10;
Bytes call_to(uintptr_t from, uintptr_t to){
    const int32_t rel = int32_t(int64_t(to) - int64_t(from + 5));
    Bytes b = {0xe8, 0, 0, 0, 0, 0x0f, 0x1f, 0x40, 0};
    memcpy(b.data() + 1, &rel, 4);
    return b;
}
Bytes thunk(int32_t slot){
    Bytes t = {0x65,0x48,0x8b,0x14,0x25,0x58,0,0,0,0x48,0x8d,0x92,0,0,0,0,0xc3};
    memcpy(t.data() + 12, &slot, 4);
    return t;
}
// The image as the runner leaves it: the five loads call the rdx thunk at `at` (none when at == 0).
void image(uintptr_t at, const Bytes& t){
    memory.clear();
    Bytes f = stock;
    if (at) { const Bytes c = call_to(g_base + SETUP + 0x13, at); std::copy(c.begin(), c.end(), f.begin() + 0x13); }
    memory[g_base + SETUP] = f;
    for (int rva : refs) memory[g_base + rva] = at ? call_to(g_base + rva, at) : Bytes(stock.begin() + 0x13, stock.begin() + 0x1c);
    if (at && !t.empty()) memory[at] = t;
}
int main(){
    size_t ok = 0, refused = 0;
    image(0, {}); assert(knownSetup()); ++ok;
    // The layout reviewed first: thunk page right below the image (E8 18 C4 D5 FF); accepted without reading it.
    const uintptr_t first = g_base - 0x10000 + 0x40;
    image(first, thunk(0x70)); assert(knownSetup()); ++ok;
    assert(!memcmp(memory[g_base + SETUP].data() + 0x13, "\xe8\x18\xc4\xd5\xff", 5));
    image(first, {}); assert(knownSetup()); ++ok;
    // Vodka 0.8.1 as measured in #95: E8 18 C4 DD 0A, thunk at +0xB070040, TLS index 14.
    const uintptr_t vodka = g_base + 0xB070040;
    image(vodka, thunk(0x70)); assert(knownSetup()); ++ok;
    assert(!memcmp(memory[g_base + SETUP].data() + 0x13, "\xe8\x18\xc4\xdd\x0a", 5));
    // Other pages a runner can pick (1 GiB each side, 64 KiB granules, rdx thunk at +0x40) and TLS indices.
    const uintptr_t pages[] = {g_base - 0x30000, g_base + 0xB080000, g_base - 0x3FFF0000, g_base + 0x3FFF0000};
    for (uintptr_t page : pages)
        for (int32_t index : {1, 14, 63, 1088}) { image(page + 0x40, thunk(index * 8)); assert(knownSetup()); ++ok; }
    // Refused: not the accessor, or sites that disagree, or a changed function.
    for (int32_t slot : {0, -8, 0x71, 8 * 1089}) { image(vodka, thunk(slot)); assert(!knownSetup()); ++refused; }
    image(vodka, {}); assert(!knownSetup()); ++refused;
    for (size_t i = 0; i < 17; ++i) {
        if (i >= 12 && i < 16) continue;  // the TLS slot: values above
        Bytes t = thunk(0x70); t[i] ^= 1; image(vodka, t); assert(!knownSetup()); ++refused;
    }
    { Bytes t = thunk(0x70); t.resize(16); image(vodka, t); assert(!knownSetup()); ++refused; }
    for (int rva : refs) {
        image(vodka, thunk(0x70));
        memory[g_base + rva] = call_to(g_base + rva, vodka + 0x20);  // another register's thunk
        assert(!knownSetup()); ++refused;
        image(vodka, thunk(0x70)); memory[g_base + rva][0] = 0xe9; assert(!knownSetup()); ++refused;
        image(vodka, thunk(0x70)); memory[g_base + rva][8] = 1; assert(!knownSetup()); ++refused;
        image(vodka, thunk(0x70)); memory.erase(g_base + rva); assert(!knownSetup()); ++refused;
        image(first, thunk(0x70)); memory[g_base + rva] = call_to(g_base + rva, first + 0x20); assert(!knownSetup()); ++refused;
    }
    for (size_t i = 0; i < stock.size(); ++i) {
        if (i >= 0x14 && i < 0x18) continue;  // the call's displacement: placements above
        image(vodka, thunk(0x70)); memory[g_base + SETUP][i] ^= 1; assert(!knownSetup()); ++refused;
    }
    image(vodka, thunk(0x70)); memory[g_base + SETUP].pop_back(); assert(!knownSetup()); ++refused;
    printf("PASS setup check: stock, the first layout, Vodka 0.8.1 and %zu other thunk placements accepted; %zu refused\n",
           ok - 4, refused);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    subprocess.run(["clang++", "-std=c++20", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-x", "c++", "-", "-o", "setup"], cwd=tmp, input=fixture, text=True, check=True)
    subprocess.run(["./setup"], cwd=tmp, check=True)

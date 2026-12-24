#include "garment_rgb.hpp"
#include <cassert>
#include <cstdio>
using namespace clothing_rgb;
template <typename T> void put(void *dest, T v)
{
    memcpy(dest, &v, sizeof v);
}
int main()
{
    alignas(16) std::array<unsigned char, 0x1d8> outer;
    alignas(16) std::array<unsigned char, 0x100> inner;
    outer.fill(45);
    inner.fill(48);
    auto read = [](uintptr_t p, void *dest, size_t n) {
        memcpy(dest, (void *)p, n);
        return true;
    };
    Snapshot s;
    s.params = {{tile, 0x78432123, 0, 0, 2}, {0x1234, 0xffffffff, 1, 0, 0},   {tile, 0x00555555, 0, 1, 0},
                {tile, 0xff876543, 3, 7, 0}, {tile, 0xffffffff, 255, 255, 0}, {tile, 0xffffffff, 255, 8, 0}};
    auto &g = s.g;
    g.preset = uintptr_t(outer.data());
    g.table = uintptr_t(inner.data());
    g.colours = uintptr_t(s.params.data());
    g.size = s.params.size();
    g.flags = 0x54;
    put(outer.data() + 8, g.table);
    put(inner.data() + 4, g.flags);
    put(inner.data() + 0x7c, g.size);
    put(inner.data() + 0x80, g.colours);
    auto old = s;
    auto a = outer;
    auto b = inner;
    for (uint32_t i = 0; i < 65536; i++)
    {
        uint32_t rgb = (i * 396923u) & 0xffffff;
        Copy c;
        assert(c.prepare(s, rgb, read));
        assert(s == old && outer == a && inner == b);
        for (int j : {0, 3, 4})
        {
            assert((s.params[j].value >> 24) == (c.params[j].value >> 24));
            assert(unpack(c.params[j].value) == rgb);
        }
        for (int j : {1, 2, 5})
            assert(c.params[j] == s.params[j]);
        put(c.preset.data() + 8, g.table);
        put(c.table.data() + 0x80, g.colours);
        assert(c.preset == outer && c.table == inner);
    }
    s.g.item = 100;
    s.g.place = 123;
    std::vector<Snapshot> live{s};
    live[0].g.actor = 1;
    live[0].g.slot = 13;
    live[0].g.piece = 42;
    live[0].g.table = 33;
    assert(uniqueMatch(live, s) == &live[0]);
    for (auto field : {&Garment::item, &Garment::place, &Garment::flags})
    {
        ++(live[0].g.*field);
        assert(!uniqueMatch(live, s));
        --(live[0].g.*field);
    }
    live[0].params[0].value++;
    assert(!uniqueMatch(live, s));
    live[0] = s;
    live.push_back(s);
    assert(!uniqueMatch(live, s));
    Choice x{};
    for (int i = 0; i < 4; i++)
    {
        assert(x.allow(10 + i));
        ++x.retries;
    }
    assert(!x.allow(14) && x.allow(16));
    Copy c;
    assert(!c.prepare(s, 0x1000000, read));
    assert(!c.prepare(s, 0, [](uintptr_t, void *, size_t) { return false; }));
    Preview p{s, 3840, 0};
    s.offset = 3840;
    assert(p.matches(s));
    ++s.g.actor;
    assert(!p.matches(s));
    s.g.actor--;
    ++g.size;
    assert(!c.prepare(s, 0, read));
    --g.size;
    g.table++;
    assert(!p.matches(s));
    --g.table;
    ++g.flags;
    assert(!c.prepare(s, 0, read));
    --g.flags;
    s.params.clear();
    assert(!c.prepare(s, 0, read));
    puts("65536 exact colours, alpha, non-targets, stale, original checks passed");
}

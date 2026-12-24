// Standalone, C++20. Use the production hat gate, capsule math and actor publication.
// No dependency on the game or Windows. Pass two 0x90-byte male/female capsule
// records as arguments to exercise the actual exported bound inputs as well.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <array>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <thread>
#include "../source/src/wardrobe.inc"

bool safe_read(uintptr_t p, void* dst, size_t n)
{
    if (p < 0x10000) return false;
    memcpy(dst, reinterpret_cast<const void*>(p), n);
    return true;
}
template<class T> bool rd(uintptr_t p, T& dst) { return safe_read(p, &dst, sizeof dst); }
#include "../source/src/hairbound.inc"

using namespace hairbound;
using Cap = std::array<uint8_t, hairbound::bytes>;
template<class T> void put(uint8_t* buf, size_t off, T v) { memcpy(buf + off, &v, sizeof v); }
template<class T> uintptr_t addr(T& buf) { return reinterpret_cast<uintptr_t>(buf.data()); }
bool near(float a, float b) { return std::fabs(a-b) < 2e-7f; }

struct Actor {
    std::array<uint8_t, 0x40> ped{};
    std::array<uint8_t, 0x160> draw{};
    std::array<uint8_t, 0x400> app{};
    std::array<uint8_t, 0x110 * 64> pieces{};
    Actor()
    {
        put(ped.data(), 0x28, addr(draw));
        put(draw.data(), 0x150, addr(app));
        put(app.data(), 0x1C, 64u);
        put(app.data(), 0x20, addr(pieces));
    }
    void wear(uint32_t slot, uint32_t item = 0xe7cf39d5)
    {
        put(pieces.data(), 0x110*63 + 0x1C, slot);
        put(pieces.data(), 0x110*63 + 0x10, item);
        put(app.data(), 0x388, slot ? 0x80000000u : 0u);
    }
};

Cap head_cap(float rp, float rn, float len, const char* file)
{
    Cap in{};
    if (file) {
        FILE* f = std::fopen(file, "rb");
        assert(f && std::fread(in.data(), 1, in.size(), f) == in.size());
        std::fclose(f);
    } else {
        in[0x10] = 2;
        put(in.data(), 0x14, rp + len/2);
        put(in.data(), 0x70, rp);
        put(in.data(), 0x74, rn);
        put(in.data(), 0x78, len);
    }
    assert(value(in.data(), 0x70)==rp && value(in.data(), 0x74)==rn && value(in.data(), 0x78)==len);
    return in;
}

void check(Cap in)
{
    Actor a;
    Cap out{}, original = in;
    const float rp = value(in.data(), 0x70), rn = value(in.data(), 0x74), l = value(in.data(), 0x78);
    uint32_t worn = 0;
    for (int i = 800; i <= 1250; ++i) {
        const float s = i / 1000.f;
        for (uint32_t slot : {hats, helmets, 0u, hats}) {
            a.wear(slot);
            const bool used = make(out.data(), addr(in), 2, s, addr(a.draw), worn);
            assert(used == (s != 1.f));
            if (!used) out = in;
            assert(worn == (used ? slot : 0));
            const float p = value(out.data(), 0x70), n = value(out.data(), 0x74), length = value(out.data(), 0x78);
            assert(near(p, rp*s) && near(n, rn*s) && near(length, slot ? l*s : l));
            assert(near(value(out.data(), 0x14), value(in.data(), 0x14)*s));
            assert(in == original);
            if (slot) {
                // 0x4EE46A6..46F4. Equal factors in all axes and a non-uniform case.
                for (float axial : {1.f, 1.08f}) {
                    const float oldL = std::fma(axial, rp + rn + l, -(rp + rn));
                    const float newL = std::fma(axial, p + n + length, -(p + n));
                    assert(near(newL, s*oldL));
                }
            }
            if (slot == helmets && (i == 800 || i == 1000 || i == 1142 || i == 1250))
                std::printf("%.3f radii %.3f/%.3f mm, length %.3f mm, axial span %.3f mm\n",
                            s, p*1000, n*1000, length*1000, (p+n+length)*1000);
        }
    }
    a.wear(hats);
    assert(!make(out.data(), addr(in), 1, 1.25f, addr(a.draw), worn));
    assert(!make(out.data(), addr(in), 2, std::numeric_limits<float>::quiet_NaN(), addr(a.draw), worn));
    assert(!make(out.data(), addr(in), 2, 1.26f, addr(a.draw), worn));
    assert(make(out.data(), addr(in), 2, 1.25f, 0, worn) && !worn && value(out.data(), 0x78)==l);
    put(in.data(), 0x78, .135f); // a different capsule, same radii
    assert(make(out.data(), addr(in), 2, 1.25f, addr(a.draw), worn) && !worn && value(out.data(), 0x78)==.135f);
    in[0x10] = 1;
    put(in.data(), 0x2C, .08f);
    assert(make(out.data(), addr(in), 1, 1.25f, addr(a.draw), worn) && !worn && near(value(out.data(), 0x2C), .1f));
}

int main(int argc, char** argv)
{
    assert(argc == 1 || argc == 3);
    check(head_cap(.100f,.080f,.090f,argc==3 ? argv[1] : nullptr));
    check(head_cap(.095f,.0775f,.080f,argc==3 ? argv[2] : nullptr));
    Actor a, b;
    a.wear(hats);
    b.wear(helmets);
    assert(headwear(addr(a.draw))==hats && headwear(addr(b.draw))==helmets);
    put(a.app.data(), 0x388, 0u);
    assert(headwear(addr(a.draw))==hats); // non-strand cap
    put(a.app.data(), 0x1C, 63u);
    assert(!headwear(addr(a.draw))); // removed from count, stale data at prior index
    put(a.app.data(), 0x1C, 64u);
    a.wear(hats,0);
    assert(!headwear(addr(a.draw)));
    a.wear(helmets,0xffffffffu);
    assert(!headwear(addr(a.draw)));
    a.wear(0xb8f8d0ae,0xbabeface);
    assert(!headwear(addr(a.draw)));
    for (const auto& p : wd::PIECES) {
        if (p.cat != 17 && p.cat != 19) continue;
        a.wear(0xb8f8d0ae, p.h);
        assert(headwear(addr(a.draw)) == (p.cat == 17 ? hats : 0u));
    }
    a.wear(hats);
    put(a.app.data(), 0x1C, 225u);
    assert(!headwear(addr(a.draw)));
    Target t;
    t.set(addr(a.ped), 1.25f);
    assert(t.get(addr(a.ped), addr(a.draw)) == 1.25f);
    assert(!t.get(addr(a.ped),addr(b.draw)) && !t.get(addr(b.ped),addr(a.draw)));
    std::thread writer([&] {
        for (int i = 0; i < 50000; ++i) {
            t.set(addr(b.ped), .8f);
            t.set(addr(a.ped), 1.25f);
        }
    });
    for (int i = 0; i < 100000; ++i) {
        const float x = t.get(addr(a.ped),addr(a.draw)), y = t.get(addr(b.ped),addr(b.draw));
        assert((!x || x == 1.25f) && (!y || y == .8f));
    }
    writer.join();
    t.set(0, 0);
    assert(!t.get(addr(a.ped), addr(a.draw)));
    std::puts("PASS 451 scales x 2 rigs x 4 headwear states, guards, other collision shapes and concurrent actor changes");
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: DEFLATE (RFC 1951) and zlib (RFC 1950) decoding with a hard output limit.
#pragma once
#include "gs_util.hpp"

namespace mgs::inflate {

struct Huffman {
    // canonical code: counts per length, symbols sorted by code
    std::array<uint16_t, 16> count{};
    std::vector<uint16_t> symbol;
    bool build(const uint8_t* lengths, int n)
    {
        count.fill(0);
        for (int i = 0; i < n; ++i)
            ++count[lengths[i]];
        count[0] = 0;
        int left = 1;
        for (int len = 1; len < 16; ++len) {
            left <<= 1;
            left -= count[len];
            if (left < 0)
                return false;  // over-subscribed
        }
        std::array<uint16_t, 16> offs{};
        for (int len = 1; len < 15; ++len)
            offs[len + 1] = uint16_t(offs[len] + count[len]);
        symbol.assign(size_t(n), 0);
        for (int i = 0; i < n; ++i)
            if (lengths[i])
                symbol[offs[lengths[i]]++] = uint16_t(i);
        return true;
    }
};

class Reader {
public:
    Reader(const uint8_t* p, size_t n, size_t limit) : p_(p), n_(n), limit_(limit) {}
    std::vector<uint8_t> run()
    {
        int last = 0;
        do {
            last = bits(1);
            const int type = bits(2);
            if (type == 0)
                stored();
            else if (type == 1)
                fixed();
            else if (type == 2)
                dynamic();
            else
                fail("a compressed block is damaged");
        } while (!last);
        return std::move(out_);
    }
    size_t used() const { return at_; }

private:
    const uint8_t* p_;
    size_t n_, limit_, at_ = 0;
    uint32_t buf_ = 0;
    int have_ = 0;
    std::vector<uint8_t> out_;
    int bits(int k)
    {
        while (have_ < k) {
            if (at_ >= n_)
                fail("compressed data ends early");
            buf_ |= uint32_t(p_[at_++]) << have_;
            have_ += 8;
        }
        const int v = int(buf_ & ((1u << k) - 1));
        buf_ >>= k;
        have_ -= k;
        return v;
    }
    int decode(const Huffman& h)
    {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len) {
            code |= bits(1);
            const int c = h.count[len];
            if (code - c < first)
                return h.symbol[size_t(index + (code - first))];
            index += c;
            first += c;
            first <<= 1;
            code <<= 1;
        }
        fail("compressed data has a bad code");
    }
    void emit(uint8_t b)
    {
        if (out_.size() >= limit_)
            fail("compressed data unpacks to more than allowed");
        out_.push_back(b);
    }
    void stored()
    {
        buf_ = 0, have_ = 0;  // to a byte boundary
        if (n_ - at_ < 4)
            fail("compressed data ends early");
        const unsigned len = p_[at_] | p_[at_ + 1] << 8, nlen = p_[at_ + 2] | p_[at_ + 3] << 8;
        at_ += 4;
        if ((len ^ 0xffffu) != nlen || n_ - at_ < len)
            fail("a stored block is damaged");
        if (out_.size() + len > limit_)
            fail("compressed data unpacks to more than allowed");
        out_.insert(out_.end(), p_ + at_, p_ + at_ + len);
        at_ += len;
    }
    void codes(const Huffman& lit, const Huffman& dist)
    {
        static const uint16_t lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const uint8_t lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const uint16_t dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        static const uint8_t dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        for (;;) {
            int sym = decode(lit);
            if (sym < 256) {
                emit(uint8_t(sym));
                continue;
            }
            if (sym == 256)
                return;
            sym -= 257;
            if (sym >= 29)
                fail("compressed data has a bad length");
            const size_t len = size_t(lbase[sym]) + size_t(bits(lext[sym]));
            const int ds = decode(dist);
            if (ds >= 30)
                fail("compressed data has a bad distance");
            const size_t d = size_t(dbase[ds]) + size_t(bits(dext[ds]));
            if (d > out_.size())
                fail("compressed data refers before its start");
            if (out_.size() + len > limit_)
                fail("compressed data unpacks to more than allowed");
            const size_t from = out_.size() - d;
            for (size_t i = 0; i < len; ++i)
                out_.push_back(out_[from + i]);
        }
    }
    void fixed()
    {
        static const auto tables = [] {
            std::pair<Huffman, Huffman> t;
            uint8_t l[288];
            for (int i = 0; i < 144; ++i) l[i] = 8;
            for (int i = 144; i < 256; ++i) l[i] = 9;
            for (int i = 256; i < 280; ++i) l[i] = 7;
            for (int i = 280; i < 288; ++i) l[i] = 8;
            t.first.build(l, 288);
            uint8_t d[30];
            for (int i = 0; i < 30; ++i) d[i] = 5;
            t.second.build(d, 30);
            return t;
        }();
        codes(tables.first, tables.second);
    }
    void dynamic()
    {
        const int hlit = bits(5) + 257, hdist = bits(5) + 1, hclen = bits(4) + 4;
        if (hlit > 286 || hdist > 30)
            fail("a compressed block has bad table sizes");
        static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        uint8_t cl[19] = {};
        for (int i = 0; i < hclen; ++i)
            cl[order[i]] = uint8_t(bits(3));
        Huffman ch;
        if (!ch.build(cl, 19))
            fail("a compressed block has a bad code table");
        uint8_t lengths[320] = {};
        int n = 0;
        while (n < hlit + hdist) {
            const int sym = decode(ch);
            if (sym < 16)
                lengths[n++] = uint8_t(sym);
            else {
                int rep = 0;
                uint8_t v = 0;
                if (sym == 16) {
                    if (!n)
                        fail("a compressed block repeats nothing");
                    v = lengths[n - 1];
                    rep = 3 + bits(2);
                } else if (sym == 17)
                    rep = 3 + bits(3);
                else
                    rep = 11 + bits(7);
                if (n + rep > hlit + hdist)
                    fail("a compressed block has too many lengths");
                while (rep--)
                    lengths[n++] = v;
            }
        }
        if (!lengths[256])
            fail("a compressed block has no end code");
        Huffman lit, dist;
        if (!lit.build(lengths, hlit) || !dist.build(lengths + hlit, hdist))
            fail("a compressed block has a bad code table");
        codes(lit, dist);
    }
};

// raw DEFLATE
inline std::vector<uint8_t> raw(const uint8_t* p, size_t n, size_t limit) { return Reader(p, n, limit).run(); }
// zlib stream: header, data, Adler-32
inline std::vector<uint8_t> zlib(const uint8_t* p, size_t n, size_t limit)
{
    if (n < 6 || (p[0] & 15) != 8 || (p[0] >> 4) > 7 || ((p[0] << 8) | p[1]) % 31 || (p[1] & 0x20))
        fail("an image's compressed data has a bad header");
    Reader r(p + 2, n - 2, limit);
    auto out = r.run();
    const size_t end = 2 + r.used();
    if (n - end >= 4) {
        const uint32_t want = uint32_t(p[end]) << 24 | uint32_t(p[end + 1]) << 16 | uint32_t(p[end + 2]) << 8 | p[end + 3];
        if (want != adler32(out.data(), out.size()))
            fail("an image's compressed data is damaged (checksum)");
    }
    return out;
}

// A stored (uncompressed) zlib stream, for small PNGs this tool writes (previews and test evidence).
inline std::vector<uint8_t> zlib_stored(const uint8_t* p, size_t n)
{
    std::vector<uint8_t> z{0x78, 0x01};
    size_t at = 0;
    do {
        const size_t k = std::min<size_t>(n - at, 65535);
        z.push_back(at + k == n ? 1 : 0);
        z.push_back(uint8_t(k & 255));
        z.push_back(uint8_t(k >> 8));
        z.push_back(uint8_t(~k & 255));
        z.push_back(uint8_t((~k >> 8) & 255));
        z.insert(z.end(), p + at, p + at + k);
        at += k;
    } while (at < n);
    const uint32_t a = adler32(p, n);
    for (int s = 24; s >= 0; s -= 8)
        z.push_back(uint8_t(a >> s));
    return z;
}

}  // namespace mgs::inflate

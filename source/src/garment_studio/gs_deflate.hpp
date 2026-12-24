// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: a zlib stream with dynamic Huffman codes (RFC 1950 and 1951). The game's own picture files hold
// such streams, and so do the picture files of the imported characters the game is known to show; until now this folder
// only had a reader (gs_inflate.hpp).
#pragma once
#include "gs_util.hpp"

namespace mgs::deflate {

// The bit lengths of a prefix code for these counts, none over `most` (package-merge, Larmore and Hirschberg 1990).
inline std::vector<uint8_t> lengths(const std::vector<uint32_t>& count, int most)
{
    struct Node {
        uint64_t weight;
        int symbol, left, right;
    };
    std::vector<uint8_t> out(count.size(), 0);
    std::vector<Node> node;
    std::vector<int> leaf;
    for (size_t s = 0; s < count.size(); ++s)
        if (count[s])
            leaf.push_back(int(node.size())), node.push_back({count[s], int(s), -1, -1});
    if (leaf.empty())
        return out;
    if (leaf.size() == 1) {
        out[size_t(node[size_t(leaf[0])].symbol)] = 1;
        return out;
    }
    if (leaf.size() > (size_t(1) << most))
        fail("internal: too many symbols for the code length");
    std::stable_sort(leaf.begin(), leaf.end(), [&](int a, int b) { return node[size_t(a)].weight < node[size_t(b)].weight; });
    std::vector<int> row = leaf;
    for (int level = 1; level < most; ++level) {
        std::vector<int> pairs, next;
        for (size_t i = 0; i + 1 < row.size(); i += 2) {
            pairs.push_back(int(node.size()));
            node.push_back({node[size_t(row[i])].weight + node[size_t(row[i + 1])].weight, -1, row[i], row[i + 1]});
        }
        std::merge(leaf.begin(), leaf.end(), pairs.begin(), pairs.end(), std::back_inserter(next),
                   [&](int a, int b) { return node[size_t(a)].weight < node[size_t(b)].weight; });
        row = std::move(next);
    }
    std::vector<int> open(row.begin(), row.begin() + long(2 * leaf.size() - 2));
    while (!open.empty()) {
        const Node n = node[size_t(open.back())];
        open.pop_back();
        if (n.symbol >= 0)
            ++out[size_t(n.symbol)];
        else
            open.push_back(n.left), open.push_back(n.right);
    }
    return out;
}

// canonical codes, already turned round for a stream that is filled from its lowest bit
inline std::vector<uint16_t> codes(const std::vector<uint8_t>& bits)
{
    uint32_t first[17] = {}, have[17] = {};
    for (uint8_t b : bits)
        ++have[b];
    have[0] = 0;
    for (int b = 1, c = 0; b <= 16; ++b)
        c = int((uint32_t(c) + have[b - 1]) << 1), first[b] = uint32_t(c);
    std::vector<uint16_t> out(bits.size(), 0);
    for (size_t s = 0; s < bits.size(); ++s)
        if (bits[s]) {
            uint32_t c = first[bits[s]]++, r = 0;
            for (int i = 0; i < bits[s]; ++i)
                r = r << 1 | (c >> i & 1);
            out[s] = uint16_t(r);
        }
    return out;
}

struct Bits {
    std::vector<uint8_t>& out;
    uint64_t hold = 0;
    int n = 0;
    void put(uint32_t v, int bits)
    {
        hold |= uint64_t(v) << n;
        n += bits;
        while (n >= 8)
            out.push_back(uint8_t(hold)), hold >>= 8, n -= 8;
    }
    void close()
    {
        if (n > 0)
            out.push_back(uint8_t(hold));
        hold = 0, n = 0;
    }
};

struct Token {
    uint16_t length, distance;  // distance 0: length is a plain byte
};

inline int length_code(int length, int& extra, int& rest)
{
    static const int BASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const int MORE[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    int c = 28;
    while (BASE[c] > length)
        --c;
    extra = MORE[c], rest = length - BASE[c];
    return 257 + c;
}
inline int distance_code(int distance, int& extra, int& rest)
{
    static const int BASE[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    int c = 29;
    while (BASE[c] > distance)
        --c;
    extra = c < 4 ? 0 : c / 2 - 1, rest = distance - BASE[c];
    return c;
}

inline void block(Bits& to, const Token* token, size_t n, bool last)
{
    std::vector<uint32_t> lit(286, 0), dis(30, 0);
    int extra = 0, rest = 0;
    for (size_t i = 0; i < n; ++i)
        if (token[i].distance)
            ++lit[size_t(length_code(token[i].length, extra, rest))], ++dis[size_t(distance_code(token[i].distance, extra, rest))];
        else
            ++lit[token[i].length];
    ++lit[256];
    const auto bl = lengths(lit, 15);
    auto bd = lengths(dis, 15);
    if (std::all_of(bd.begin(), bd.end(), [](uint8_t b) { return !b; }))
        bd[0] = 1;  // (a table without any distance is one code of one bit)
    size_t nl = 286, nd = 30;
    while (nl > 257 && !bl[nl - 1])
        --nl;
    while (nd > 1 && !bd[nd - 1])
        --nd;
    // both tables of lengths as one run-length coded row
    std::vector<uint8_t> row(bl.begin(), bl.begin() + long(nl));
    row.insert(row.end(), bd.begin(), bd.begin() + long(nd));
    struct Step {
        uint8_t code, extra, rest;
    };
    std::vector<Step> step;
    for (size_t i = 0; i < row.size();) {
        size_t run = 1;
        while (i + run < row.size() && row[i + run] == row[i])
            ++run;
        size_t left = run;
        if (row[i] == 0) {
            while (left >= 11) {
                const size_t k = std::min<size_t>(left, 138);
                step.push_back({18, 7, uint8_t(k - 11)}), left -= k;
            }
            if (left >= 3)
                step.push_back({17, 3, uint8_t(left - 3)}), left = 0;
        } else {
            step.push_back({row[i], 0, 0}), --left;
            while (left >= 3) {
                const size_t k = std::min<size_t>(left, 6);
                step.push_back({16, 2, uint8_t(k - 3)}), left -= k;
            }
        }
        for (; left; --left)
            step.push_back({row[i], 0, 0});
        i += run;
    }
    std::vector<uint32_t> of_steps(19, 0);
    for (const auto& s : step)
        ++of_steps[s.code];
    auto bs = lengths(of_steps, 7);
    const auto cs = codes(bs);
    static const int ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    int ns = 19;
    while (ns > 4 && !bs[size_t(ORDER[ns - 1])])
        --ns;
    to.put(last ? 1 : 0, 1), to.put(2, 2);
    to.put(uint32_t(nl - 257), 5), to.put(uint32_t(nd - 1), 5), to.put(uint32_t(ns - 4), 4);
    for (int i = 0; i < ns; ++i)
        to.put(bs[size_t(ORDER[i])], 3);
    for (const auto& s : step) {
        to.put(cs[s.code], bs[s.code]);
        if (s.extra)
            to.put(s.rest, s.extra);
    }
    const auto cl = codes(bl), cd = codes(bd);
    for (size_t i = 0; i < n; ++i) {
        if (!token[i].distance) {
            to.put(cl[token[i].length], bl[token[i].length]);
            continue;
        }
        const size_t a = size_t(length_code(token[i].length, extra, rest));
        to.put(cl[a], bl[a]);
        if (extra)
            to.put(uint32_t(rest), extra);
        const size_t d = size_t(distance_code(token[i].distance, extra, rest));
        to.put(cd[d], bd[d]);
        if (extra)
            to.put(uint32_t(rest), extra);
    }
    to.put(cl[256], bl[256]);
}

// The whole stream. `chain`: how many earlier places a match is looked for at.
inline std::vector<uint8_t> zlib(const uint8_t* p, size_t n, int chain = 24)
{
    constexpr size_t WINDOW = 32768, LONGEST = 258, BLOCK = 1 << 15;
    std::vector<uint8_t> out = {0x78, 0x9c};
    Bits to{out};
    std::vector<int32_t> head(1 << 16, -1), before(WINDOW, -1);
    std::vector<Token> token;
    token.reserve(BLOCK + 2);
    auto hash = [&](size_t i) { return (uint32_t(p[i]) * 0x9E3779B1u ^ uint32_t(p[i + 1]) * 0x85EBCA77u ^ uint32_t(p[i + 2]) * 0xC2B2AE3Du) >> 16; };
    auto enter = [&](size_t i) {
        if (i + 3 > n)
            return;
        const uint32_t h = hash(i);
        before[i % WINDOW] = head[h], head[h] = int32_t(i);
    };
    auto match = [&](size_t i, size_t& distance) {
        size_t best = 0;
        if (i + 3 > n)
            return best;
        const size_t most = std::min(LONGEST, n - i);
        int32_t at = head[hash(i)];
        for (int k = 0; k < chain && at >= 0 && i - size_t(at) <= WINDOW - 1; ++k) {
            const uint8_t* a = p + at;
            const uint8_t* b = p + i;
            if (best < 3 || a[best] == b[best]) {
                size_t m = 0;
                while (m < most && a[m] == b[m])
                    ++m;
                if (m > best) {
                    best = m, distance = i - size_t(at);
                    if (best == most)
                        break;
                }
            }
            const int32_t next = before[size_t(at) % WINDOW];
            if (next >= at)
                break;
            at = next;
        }
        return best >= 3 ? best : 0;
    };
    size_t i = 0, d0 = 0, have = 0;
    bool known = false;
    while (i < n) {
        size_t length = known ? have : match(i, d0);
        const size_t distance = d0;
        known = false;
        enter(i);
        if (length && length < 64 && i + 1 < n) {  // a longer match one place on is worth the plain byte
            size_t d1 = 0;
            const size_t then = match(i + 1, d1);
            if (then > length) {
                token.push_back({p[i], 0});
                have = then, d0 = d1, known = true;
                ++i;
                length = 0;
                if (token.size() >= BLOCK)
                    block(to, token.data(), token.size(), false), token.clear();
                continue;
            }
        }
        if (length) {
            token.push_back({uint16_t(length), uint16_t(distance)});
            for (size_t k = 1; k < length; ++k)
                enter(i + k);
            i += length;
        } else
            token.push_back({p[i], 0}), ++i;
        if (token.size() >= BLOCK)
            block(to, token.data(), token.size(), false), token.clear();
    }
    block(to, token.data(), token.size(), true);
    to.close();
    const uint32_t a = adler32(p, n);
    for (int k = 3; k >= 0; --k)
        out.push_back(uint8_t(a >> (8 * k)));
    return out;
}

}  // namespace mgs::deflate

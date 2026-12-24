// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: the note beside a garment's picture file (picture.txt): its size, its checksum and the five names
// the game knows its pictures by. The converter writes it; the game's side checks the file against it before the game's
// own loader sees it, because that loader checks nothing.
#pragma once
#include "gs_util.hpp"

namespace mgs::picnote {

constexpr const char* PICTURE_NAME = "picture.ttpf";
constexpr const char* NOTE_NAME = "picture.txt";
constexpr const char* TITLE = "Modmee garment picture 1";
constexpr size_t LEAST = 131072, MOST = 16777216;  // the sizes the game's loader takes

struct Note {
    uint64_t size = 0;
    uint32_t crc = 0;
    std::array<uint64_t, 5> keys{};  // the smallest first, as they stand in the file
    size_t own = 0;                  // which of them is the garment's picture
    uint64_t key() const { return keys[own]; }
};

inline Note of(const std::vector<uint8_t>& file, const std::array<uint64_t, 5>& keys, size_t own)
{
    return {file.size(), crc32(file.data(), file.size()), keys, own};
}
inline std::string text(const Note& n)
{
    std::string s = std::string(TITLE) + "\nfile " + PICTURE_NAME + " " + std::to_string(n.size) + " " + hex32(n.crc) + "\n";
    for (uint64_t k : n.keys)
        s += "key " + hex64(k) + "\n";
    return s + "own " + std::to_string(n.own) + "\nend\n";
}
inline Note parse(const std::string& text)
{
    auto hex = [](const std::string& s, size_t n) {
        if (s.size() != n || s.find_first_not_of("0123456789abcdef") != std::string::npos)
            fail("the garment's picture note is damaged");
        return uint64_t(strtoull(s.c_str(), nullptr, 16));
    };
    Note n;
    size_t keys = 0;
    bool file = false, own = false, end = false;
    const auto lines = split(text, '\n');
    if (lines.empty() || trim(lines[0]) != TITLE)
        fail("not a garment's picture note");
    for (size_t i = 1; i < lines.size() && !end; ++i) {
        const auto w = words(trim(lines[i]));
        if (w.empty())
            continue;
        if (w[0] == "end")
            end = true;
        else if (w[0] == "file" && w.size() == 4 && w[1] == PICTURE_NAME)
            n.size = strtoull(w[2].c_str(), nullptr, 10), n.crc = uint32_t(hex(w[3], 8)), file = true;
        else if (w[0] == "key" && w.size() == 2 && keys < n.keys.size())
            n.keys[keys++] = hex(w[1], 16);
        else if (w[0] == "own" && w.size() == 2 && w[1].size() == 1 && w[1][0] >= '0' && w[1][0] < '5')
            n.own = size_t(w[1][0] - '0'), own = true;
        else
            fail("the garment's picture note is damaged");
    }
    if (!file || !own || !end || keys != n.keys.size() || !n.keys[0] || std::adjacent_find(n.keys.begin(), n.keys.end(), std::greater_equal<>()) != n.keys.end())
        fail("the garment's picture note is incomplete");
    return n;
}
// why a file is not the one the note describes (empty: it is)
inline std::string wrong(const Note& n, const std::vector<uint8_t>& b)
{
    if (b.size() != n.size)
        return "its size changed";
    if (b.size() <= LEAST || b.size() >= MOST || b.size() % 256 || memcmp(b.data(), "RDS5", 4) || memcmp(b.data() + 256, "ETPF", 4))
        return "it is not a picture file";
    if (memcmp(b.data() + 352, n.keys.data(), sizeof n.keys))
        return "its names are not the noted ones";
    if (crc32(b.data(), b.size()) != n.crc)
        return "its checksum changed";
    return {};
}

}  // namespace mgs::picnote

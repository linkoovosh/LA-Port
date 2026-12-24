// SPDX-License-Identifier: GPL-3.0-only
// Test program for tests/garment_reader.py: reads pictures and models with the garment helper's own reader and writes
// what it saw, for a comparison with what went in.
//   garment_reader OUT FILE...    OUT gets one block per file, stdout one line per file
#include "garment_studio/gs_source.hpp"
#include <cstdio>
#include <fstream>
#include <iostream>

namespace {
std::ofstream out;
void put(const void* p, size_t n) { out.write(static_cast<const char*>(p), std::streamsize(n)); }
void word(int32_t v) { put(&v, 4); }
template <class T> void rows(const std::vector<T>& v)
{
    word(int32_t(v.size()));
    if (!v.empty())
        put(v.data(), v.size() * sizeof(T));
}
bool is_picture(std::string e)
{
    for (auto& c : e)
        c = char(tolower(static_cast<unsigned char>(c)));
    for (const char* k : {".png", ".jpg", ".tga", ".bmp", ".dds", ".webp"})
        if (e == k)
            return true;
    return false;
}
}  // namespace

int main(int argc, char** argv)
{
    if (argc < 3)
        return 2;
    out.open(argv[1], std::ios::binary);
    for (int i = 2; i < argc; ++i) {
        const mgs::fs::path path = argv[i];
        try {
            if (is_picture(path.extension().string())) {
                std::ifstream f(path, std::ios::binary);
                const std::string d((std::istreambuf_iterator<char>(f)), {});
                const auto im = mgs::image::decode(reinterpret_cast<const uint8_t*>(d.data()), d.size());
                std::cout << "ok picture " << im.w << " " << im.h << std::endl;
                word(int32_t(im.w)), word(int32_t(im.h));
                put(im.px.data(), im.px.size());
                continue;
            }
            const auto s = mgs::src::read(path, mgs::Job{});
            std::cout << "ok " << s.format << " " << s.parts.size() << " " << s.pictures.size();
            for (const auto& n : s.notes)
                std::cout << " | " << n;
            std::cout << std::endl;
            word(int32_t(s.parts.size()));
            for (const auto& p : s.parts) {
                word(p.picture), word(p.colour[0] << 16 | p.colour[1] << 8 | p.colour[2]);
                rows(p.pos), rows(p.uv), rows(p.tint), rows(p.idx);
            }
            word(int32_t(s.pictures.size()));
            for (const auto& p : s.pictures) {
                word(int32_t(p.w)), word(int32_t(p.h));
                put(p.px.data(), p.px.size() * 4);
            }
        } catch (const mgs::Error& e) {
            std::cout << "refused " << e.what() << std::endl;
        }
    }
    return out ? 0 : 1;
}

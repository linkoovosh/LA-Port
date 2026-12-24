// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace modmee::wardrobe {
// What a starred row needs to be listed again after the game was started
// again. The favorites file names only the item and its state, and older
// versions refuse a favorites file with anything else in it.
struct KeptRow {
    uint32_t h = 0, v = 0, place = 0;  // place zero: not known, only with an owner
    uint64_t owner = 0;                // zero: nobody knows whose it is
    int kind = -1;
    uint8_t sex = 0;
    std::string label;
};
struct KeptRows {
    static constexpr size_t limit = 512, longest = 120;
    static constexpr std::string_view heading = "Modmee favorite rows 1\n";
    static constexpr std::string_view footer = "end\n";
    std::vector<KeptRow> rows;
    const KeptRow* find(uint32_t h, uint32_t v) const {
        const auto it = std::find_if(rows.begin(),rows.end(),[&](const auto& r) { return r.h==h && r.v==v; });
        return it == rows.end() ? nullptr : &*it;
    }
    static bool sound(const KeptRow& r) {
        return r.h && (r.place || r.owner) && r.kind >= 0 && r.kind < 100 && r.sex < 3 && !r.label.empty() && r.label.size() <= longest &&
               std::none_of(r.label.begin(),r.label.end(),[](unsigned char c) { return c < 32 || c == 127; });
    }
    // False: held already, full, or not a row that could be read back.
    bool put(KeptRow r) {
        if (!sound(r) || rows.size() >= limit || find(r.h,r.v)) return false;
        rows.push_back(std::move(r));
        return true;
    }
    bool replace(KeptRow r) {
        if (!sound(r)) return false;
        for (auto& old : rows)
            if (old.h==r.h && old.v==r.v) {
                old = std::move(r);
                return true;
            }
        return false;
    }
    std::string encode() const {
        std::string s(heading);
        for (const auto& r : rows) {
            char b[64];
            std::snprintf(b,sizeof b,"%08x:%08x %08x %016llx %02d %d ",unsigned(r.h),unsigned(r.v),unsigned(r.place),
                          static_cast<unsigned long long>(r.owner),r.kind,int(r.sex));
            s += b;
            s += r.label;
            s += '\n';
        }
        return s.append(footer);
    }
    // All of it or nothing, as with the favorites.
    bool read(std::string_view data) {
        if (!data.starts_with(heading) || !data.ends_with(footer)) return false;
        data.remove_prefix(heading.size());
        data.remove_suffix(footer.size());
        KeptRows next;
        while (!data.empty()) {
            const size_t end = data.find('\n');
            if (end == data.npos) return false;
            const auto line = data.substr(0,end);
            data.remove_prefix(end + 1);
            // 85cf0f27:44e21c90 864b03ae 0000000000000000 31 0 Hairstyle 85CF0F27
            if (line.size() < 50 || line[8] != ':' || line[17] != ' ' || line[26] != ' ' || line[43] != ' ' ||
                line[46] != ' ' || line[48] != ' ') return false;
            auto number = [&](size_t at, size_t n, auto& out, int base) {
                const auto r = std::from_chars(line.data()+at,line.data()+at+n,out,base);
                return r.ec == std::errc{} && r.ptr == line.data()+at+n;
            };
            KeptRow r;
            unsigned kind = 0, sex = 0;
            if (!number(0,8,r.h,16) || !number(9,8,r.v,16) || !number(18,8,r.place,16) || !number(27,16,r.owner,16) ||
                !number(44,2,kind,10) || !number(47,1,sex,10)) return false;
            r.kind = int(kind);
            r.sex = uint8_t(sex);
            r.label = line.substr(49);
            if (!next.put(std::move(r))) return false;
        }
        rows.swap(next.rows);
        return true;
    }
};
}

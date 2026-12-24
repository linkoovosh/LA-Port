// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <string_view>

namespace modmee::wardrobe {
// Shared by the wardrobe pages. Catalogue row numbers and thumbnail keys
// change with sorting, the current character and outfit streaming.
struct Favorites {
    using Key = uint64_t;
    std::set<Key> items;
    static Key key(uint32_t item, uint32_t style) {
        return item ? (Key(item) << 32) | style : 0;
    }
    bool has(Key k) const { return items.count(k) != 0; }
    static constexpr std::string_view heading = "Modmee favorites 1\n";
    static constexpr std::string_view footer = "end\n";
    std::string encode() const {
        std::string s(heading);
        for (auto k : items) {
            char row[20];
            std::snprintf(row,sizeof row,"%08x:%08x\n",unsigned(k>>32),unsigned(k));
            s += row;
        }
        return s.append(footer);
    }
    bool read(std::string_view data) {
        if (!data.starts_with(heading) || !data.ends_with(footer)) return false;
        data.remove_prefix(heading.size());
        data.remove_suffix(footer.size());
        auto hex=[](const char* p, uint32_t& out) {
            const auto r=std::from_chars(p,p+8,out,16);
            return r.ec==std::errc{} && r.ptr==p+8;
        };
        Favorites next;
        while (!data.empty()) {
            uint32_t h=0,v=0;
            if (data.size()<18 || data[8]!=':' || data[17]!='\n' ||
                !hex(data.data(),h) || !h || !hex(data.data()+9,v) ||
                !next.items.insert(key(h,v)).second) return false;
            data.remove_prefix(18);
        }
        items.swap(next.items);
        return true;
    }
    template<class Save> bool toggle(Key k,Save save) {
        if (!k) return false;
        Favorites next=*this;
        if (!next.items.erase(k)) next.items.insert(k);
        if (!save(next.encode())) return false;
        items.swap(next.items);
        return true;
    }
};
}

#pragma once
#include "profile.hpp"
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace modmee {
// Existing readers ignore both comments. New readers can distinguish an
// interrupted write from a legitimate short legacy profile.
struct Document {
    static constexpr auto header = "# Modmee profile 2";
    static constexpr auto trailer = "# End Modmee profile 2";
    static constexpr size_t max_bytes = 4 * 1024 * 1024;
    std::vector<std::string> lines, comments;

    static bool wardrobe(std::string_view s, int categories) {
        if (s.starts_with('x')) s.remove_prefix(1);
        if (!s.starts_with("wear")) return true;
        const auto pos = s.find(' ');
        if (pos == s.npos) return false;
        const auto cmd = s.substr(0,pos);
        if (cmd!="wear" && cmd!="wearbase" && cmd!="wearwas" && cmd!="wearoff") return false;
        struct Part { unsigned h,v; };
        std::vector<Part> items;
        int kind = -1;
        const auto args = s.substr(pos+1);
        if (!ProfileRow(std::string(args).c_str()).decode(categories,cmd=="wearbase"?128u:64u,0,kind,items))
            return false;
        return cmd!="wearoff" || (kind==38 && args.size()==20 && args.starts_with("38 ") &&
            args[11]==':' && items.size()==1 && args.substr(3,8).find_first_not_of("0123456789abcdefABCDEF")==s.npos &&
            args.substr(12).find_first_not_of("0123456789abcdefABCDEF")==s.npos);
    }

    bool parse(std::string_view data, int categories) {
        if (data.empty() || data.size()>max_bytes || data.find('\0')!=data.npos) return false;
        std::vector<std::string> staged, notes;
        bool framed=false, ended=false, content=false, sizeSeen=false;
        while (!data.empty()) {
            auto n=data.find('\n');
            auto row=data.substr(0,n);
            data.remove_prefix(n==data.npos ? data.size() : n+1);
            if (row.ends_with('\r')) row.remove_suffix(1);
            if (row.size()>2397 || row.find('\r')!=row.npos) return false;
            if (row.empty()) continue;
            if (ended) return false;
            if (row.starts_with("# Modmee profile")) {
                if (!staged.empty() || framed || row!=header) return false;
                framed=true;
                continue;
            }
            if (row==trailer) {
                if (!framed) return false;
                ended=true;
                continue;
            }
            if (row[0]=='#') {
                if (notes.size()>=32768) return false;
                notes.emplace_back(row);
                continue;
            }
            if (staged.size()>=32768 || !wardrobe(row,categories)) return false;
            const auto key=row.substr(0,row.find(' '));
            if (key=="size") {
                if (sizeSeen || row.size()<=5) return false;
                float value{};
                auto last=row.data()+row.size();
                auto r=std::from_chars(row.data()+5,last,value);
                if (r.ec!=std::errc{} || r.ptr!=last || !std::isfinite(value)) return false;
                sizeSeen=true;
            }
            for (auto k: {"look","size","skin","skinzone","finish1","warmth","wet","marks","face","fit","c","head",
                         "headfrom","bodypreset","full_look","copyfrom","walkstyle","gen","jiggle","haircol",
                         "cloth","dye","iris","copyface","xcopyface","wear","xwear","wearwas","xwearwas","wearbase","xwearbase"})
                if (key==k && row.size()>key.size()) content=true;
            staged.emplace_back(row);
        }
        if (!content || (framed && !(ended && sizeSeen))) return false;
        comments.swap(notes);
        lines.swap(staged);
        return true;
    }

    bool read_stream(FILE* f, int categories) {
        if (!f) return false;
        std::string data;
        char buf[4096];
        while (data.size()<=max_bytes) {
            const auto n=std::fread(buf,1,sizeof buf,f);
            data.append(buf,n);
            if (n!=sizeof buf) break;
        }
        const bool complete=std::feof(f) && !std::ferror(f);
        return complete && parse(data,categories);
    }

    // Takes ownership. Keep the previous snapshot on read or close failure.
    bool read(FILE* f, int categories) {
        if (!f) return false;
        Document next;
        const bool valid=next.read_stream(f,categories);
        if (std::fclose(f)!=0 || !valid) return false;
        lines.swap(next.lines);
        comments.swap(next.comments);
        return true;
    }
};
}

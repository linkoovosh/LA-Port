#pragma once
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace modmee {
// A whole look has a different lifetime from the slider profile. Keep its
// native inventory together with the selected one, including exact variants.
// The world mirror stores a separate per-player projection of the editor.
template<class Piece>
struct Snapshot {
    enum class Kind { Look, World };
    uint64_t model=0, cloth_model=0;
    std::string label;
    std::vector<Piece> items, own, exact_clothes, own_cloth;
    std::vector<std::pair<uint32_t,float>> controls;
    float size=0;

    static constexpr size_t limit=512*1024;
    static uint32_t checksum(std::string_view bytes) {
        uint32_t h=2166136261u;
        for (unsigned char c:bytes) h=(h^c)*16777619u;
        return h;
    }

    static std::string header(Kind kind, uint32_t who) {
        return std::string("# Modmee ")+(kind==Kind::Look?"look ":"world ")+"2 "+std::to_string(who)+"\n";
    }

    static std::string seal(Kind kind,uint32_t who,const std::string& body) {
        return header(kind,who)+body+"# End "+std::to_string(checksum(body))+"\n";
    }

    // Only the entire matching document may replace a snapshot. Older saves
    // have no framing, so validate every available field and required set.
    static bool parse(std::string_view data,Kind kind,uint32_t who,Snapshot& out) {
        if (data.empty() || data.size()>limit || data.find('\0')!=data.npos) return false;
        if (data.starts_with('#')) {
            const auto prefix=header(kind,who);
            if (!data.starts_with(prefix)) return false;
            data.remove_prefix(prefix.size());
            auto end=data.rfind("\n# End ");
            if (end==data.npos) return false;
            auto body=data.substr(0,end+1);
            if (data.substr(end+1)!="# End "+std::to_string(checksum(body))+"\n") return false;
            data=body;
        }
        Snapshot staged;
        bool sized=false, named=false;
        auto number=[](std::string_view str,auto& v) {
            auto last=str.data()+str.size();
            auto r=std::from_chars(str.data(),last,v,16);
            return r.ec==std::errc{} && r.ptr==last;
        };
        auto scalar=[](std::string_view str,float& v) {
            auto last=str.data()+str.size();
            auto r=std::from_chars(str.data(),last,v);
            return r.ec==std::errc{} && r.ptr==last && std::isfinite(v);
        };
        while (!data.empty()) {
            const auto n=data.find('\n');
            auto row=data.substr(0,n);
            data.remove_prefix(n==data.npos ? data.size() : n+1);
            if (row.ends_with('\r')) row.remove_suffix(1);
            if (row.empty()) continue;
            auto space=row.find(' ');
            if (space==row.npos || row.size()>510 || row.find('\r')!=row.npos) return false;
            const auto cmd=row.substr(0,space), args=row.substr(space+1);
            const bool look=kind==Kind::Look;
            if (look && cmd=="label") {
                if (named) return false;
                named=true;
                staged.label=args;
            } else if (look && (cmd=="model" || cmd=="clothmodel")) {
                auto& dst=cmd=="model"?staged.model:staged.cloth_model;
                if (dst || !number(args,dst) || !dst) return false;
            } else if (!look && cmd=="size") {
                if (sized || !scalar(args,staged.size)) return false;
                sized=true;
            } else {
                const auto split=args.find(' ');
                uint32_t h=0, v=0;
                if (split==args.npos || !number(args.substr(0,split),h)) return false;
                const auto value=args.substr(split+1);
                if (cmd==(look?"dof":"ctl")) {
                    float x=0;
                    if (staged.controls.size()>=2000 || !scalar(value,x)) return false;
                    staged.controls.emplace_back(h,x);
                } else {
                    if (!h || !number(value,v)) return false;
                    auto append=[&](auto& list,size_t cap) {
                        if (list.size()>=cap) return false;
                        list.push_back({h,v});
                        return true;
                    };
                    if (cmd=="item") { if (!append(staged.items,look?400:255)) return false; }
                    else if (look && cmd=="own") { if (!append(staged.own,400)) return false; }
                    else if (look && cmd=="garment") { if (!append(staged.exact_clothes,255)) return false; }
                    else if (look && cmd=="owncloth") { if (!append(staged.own_cloth,200)) return false; }
                    else return false;
                }
            }
        }
        if (kind==Kind::Look ? (!staged.model || staged.items.empty() || staged.own.empty()) : !sized)
            return false;
        out=std::move(staged);
        return true;
    }

    static bool read(FILE* f,Kind kind,uint32_t who,Snapshot& out) {
        if (!f) return false;
        std::string data;
        char block[4096];
        while (data.size()<=limit) {
            auto n=std::fread(block,1,sizeof block,f);
            data.append(block,n);
            if (n<sizeof block) break;
        }
        const bool ok=std::feof(f) && !std::ferror(f);
        return std::fclose(f)==0 && ok && parse(data,kind,who,out);
    }
};
}

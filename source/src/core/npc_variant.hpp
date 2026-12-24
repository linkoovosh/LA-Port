#pragma once
#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace modmee::npc {
// The list API supplies an outfit hash and a pick hint, not a stable face ID.
// Keep the first occurrence of each hash in display order, merging hints.
using Kits=std::vector<std::pair<uint32_t,bool>>;
inline Kits enumerate(const Kits& entries) {
    Kits result;
    std::map<uint32_t,size_t> seen;
    for (auto [kit,pick]:entries) {
        if (!kit) continue;
        auto [it,added]=seen.emplace(kit,result.size());
        if (added) result.emplace_back(kit,pick);
        else if (pick) result[it->second].second=true;
    }
    return result;
}
inline bool listed(const Kits& kits,uint32_t kit) {
    return kit && std::any_of(kits.begin(),kits.end(),[kit](auto k){return k.first==kit;});
}
inline std::string hex(uint64_t x) {
    char s[17];
    auto r=std::to_chars(s,s+16,x,16);
    return {s,r.ptr};
}
inline uint64_t digest(std::string_view bytes) {
    uint64_t h=14695981039346656037ull;
    for (unsigned char c:bytes) h=(h^c)*1099511628211ull;
    return h; // corruption check only. Identity comparisons use the entire record.
}
template<class Item>
struct Look {
    uint64_t model=0;
    uint32_t kit=0; // 0 means unavailable. Never enough to recreate a snapshot.
    float frame=0, size=0;
    int skin=0; // Modmee's existing model tint, independent of native skin pieces
    bool hairRead=false;
    std::vector<Item> outfit, appearance, hair; // hair item + stock colour-set ID
    std::vector<std::pair<uint32_t,float>> controls;
    bool operator==(const Look&) const=default;
    static constexpr size_t limit=128*1024;

    // Match Modmee's merge order. Retain both original reads on disk even
    // when an appearance item overrides a different equipped variant.
    std::vector<Item> pieces() const {
        auto all=appearance;
        for (const auto& p:outfit)
            if (std::none_of(appearance.begin(),appearance.end(),[&](auto i){return i.h==p.h;}))
                all.push_back(p);
        return all;
    }
    bool valid() const {
        if (!model || !std::isfinite(frame) || !std::isfinite(size) || (size!=0 && (size<0.7f || size>1.3f)) || frame<0.8f || frame>1.3f ||
            outfit.size()<3 || outfit.size()>255 || appearance.size()>255 ||
            controls.size()>2000 || pieces().size()>255) return false;
        if (skin < -100 || skin > 100 || hair.size()>255) return false;
        for (auto i:hair) if (!i.h || !i.v) return false;
        for (const auto* group:{&outfit,&appearance})
            for (auto i:*group) if (!i.h) return false;
        std::set<uint32_t> seen;
        for (auto [id,v]:controls)
            if (!id || !seen.insert(id).second || !std::isfinite(v) || std::abs(v)>100.f) return false;
        return true;
    }
    // Fixed order, bit-exact floats, versioned, bounded. No paths or labels
    // from an incoming file enter the menu or a local profile.
    std::string encode() const {
        if (!valid()) return {};
        std::string s="MMNPC 1\nmodel "+hex(model)+"\nkit "+hex(kit)+"\nframe "+hex(std::bit_cast<uint32_t>(frame))+"\nsize "+hex(std::bit_cast<uint32_t>(size))+"\n";
        s+="skin "+hex(uint32_t(skin+100))+"\nhair "+hex(hairRead)+"\n";
        auto add=[&](const char* tag,uint32_t a,uint32_t b){s+=tag+hex(a)+" "+hex(b)+"\n";};
        for (auto i:outfit) add("w ",i.h,i.v);
        for (auto i:appearance) add("a ",i.h,i.v);
        for (auto i:hair) add("h ",i.h,i.v);
        for (auto [id,x]:controls) add("c ",id,std::bit_cast<uint32_t>(x));
        return s+"end "+hex(digest(s))+"\n";
    }
    static bool decode(std::string_view data,Look& result) {
        if (data.empty() || data.size()>limit || !data.starts_with("MMNPC 1\n")) return false;
        auto tail=data.substr(8);
        Look x;
        auto number=[](std::string_view t,auto& value){
            if (t.empty()) return false;
            auto last=t.data()+t.size();
            auto r=std::from_chars(t.data(),last,value,16);
            return r.ec==std::errc{} && r.ptr==last;
        };
        while (!tail.empty()) {
            auto nl=tail.find('\n');
            if (nl==tail.npos || nl>48) return false;
            auto line=tail.substr(0,nl);
            tail.remove_prefix(nl+1);
            auto space=line.find(' ');
            if (space==line.npos) return false;
            auto tag=line.substr(0,space),fields=line.substr(space+1);
            uint32_t a=0,b=0;
            if (tag=="end") {
                if (!tail.empty() || !x.valid() || x.encode()!=data) return false;
                result=std::move(x);
                return true;
            } else if (tag=="model") {
                if (!number(fields,x.model)) return false;
            } else if (tag=="kit") {
                if (!number(fields,x.kit)) return false;
            } else if (tag=="frame") {
                if (!number(fields,a)) return false;
                x.frame=std::bit_cast<float>(a);
            } else if (tag=="size") {
                if (!number(fields,a)) return false;
                x.size=std::bit_cast<float>(a);
            } else if (tag=="skin") {
                if (!number(fields,a) || a>200) return false;
                x.skin=int(a)-100;
            } else if (tag=="hair") {
                if (!number(fields,a) || a>1) return false;
                x.hairRead=a!=0;
            } else {
                auto sep=fields.find(' ');
                if (sep==fields.npos || !number(fields.substr(0,sep),a) || !number(fields.substr(sep+1),b)) return false;
                if (tag=="w" && x.outfit.size()<255) x.outfit.push_back({a,b});
                else if (tag=="a" && x.appearance.size()<255) x.appearance.push_back({a,b});
                else if (tag=="h" && x.hair.size()<255) x.hair.push_back({a,b});
                else if (tag=="c" && x.controls.size()<2000) x.controls.emplace_back(a,std::bit_cast<float>(b));
                else return false;
            }
        }
        return false;
    }
    static bool read(FILE* f,Look& out) {
        if (!f) return false;
        std::string bytes(limit+1,0);
        bytes.resize(std::fread(bytes.data(),1,bytes.size(),f));
        bool ok=std::feof(f) && !std::ferror(f);
        return std::fclose(f)==0 && ok && decode(bytes,out);
    }
    static bool same_items(std::vector<Item> a,std::vector<Item> b) {
        auto less=[](auto i,auto j){return std::pair{i.h,i.v}<std::pair{j.h,j.v};};
        std::sort(a.begin(),a.end(),less);
        std::sort(b.begin(),b.end(),less);
        return a==b;
    }
    bool matches(const Look& other) const {
        if (model!=other.model || (kit && kit!=other.kit) || appearance.empty() || controls.empty() || skin!=other.skin ||
            !hairRead || !other.hairRead || !same_items(hair,other.hair) ||
            !same_items(outfit,other.outfit) || !same_items(appearance,other.appearance) ||
            size==0 || std::abs(size-other.size)>0.0001f ||
            controls.size()!=other.controls.size() || std::abs(frame-other.frame)>0.0001f) return false;
        for (auto [id,v]:controls)
            if (std::none_of(other.controls.begin(),other.controls.end(),
                [&](auto p){return p.first==id && std::abs(v-p.second)<=0.0001f;})) return false;
        return true;
    }
};
} // namespace modmee::npc

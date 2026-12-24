// SPDX-License-Identifier: GPL-3.0-or-later
// Interoperability with VICBBE schema 1. IDs come from Modmee CC_NAMES.
// Paired targets use Modmee's existing slider directions and limits.
#pragma once
#include "body_finish.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace modmee::shapes {
struct Channel { const char* name; uint32_t more,less; bool male; };
inline constexpr Channel channels[]={
    {"gcbreastheight",0xf9bc636eu,0x12b6dd5fu,false},
    {"gcbreasts",0x377b0101u,0x48f90678u,false},
    {"gcbreastspacing",0xb3e7142fu,0x36c800c8u,false},
    {"gcbutt",0x5a502ae2u,0,true},
    {"gcchestheight",0xa064c82bu,0x9b89a2b0u,true},
    {"gccleavage",0xf9dc7b4cu,0xc7717edfu,false},
    {"gchipheight",0xa64a2b22u,0xee16a69cu,true},
    {"gchipwidth",0x6c83d62bu,0,true},
    {"gcmuscleback",0x083e8443u,0,true},
    {"gcmusclebelly",0x860a629au,0,true},
    {"gcmusclebiceps",0xc0fd5915u,0,true},
    {"gcmusclebutt",0x2267feebu,0,true},
    {"gcmusclecalf",0x798aa11fu,0,true},
    {"gcmusclechest",0xf8ca1901u,0,true},
    {"gcmuscleforearm",0x33c4e1eau,0,true},
    {"gcmusclehip",0xfc1aaed3u,0,true},
    {"gcmusclemuffin",0x3f088cd7u,0,true},
    {"gcmuscleneck",0x97d111cfu,0,true},
    {"gcmuscleshoulder",0xab82da7bu,0,true},
    {"gcmusclethigh",0x9e37dc2eu,0,true},
    {"gcmuscletriceps",0xa981e727u,0,true},
    {"gcmuscleupperarm",0x37657a6bu,0,true},
    {"gcplasticbreasts",0x8a7d0c78u,0xb2efcb7fu,false},
    {"gcweightback",0x722b3991u,0xe79422cfu,true},
    {"gcweightbelly",0xefc858c0u,0x74a5940eu,true},
    {"gcweightbutt",0xb65f7951u,0x1d70bfc2u,true},
    {"gcweightcalf",0x4c92b04au,0xb3925c52u,true},
    {"gcweightchest",0xfbc18785u,0x47164eb7u,true},
    {"gcweightforearm",0x7e5f130bu,0x49c5ac98u,true},
    {"gcweighthip",0x0978bf99u,0x596b89f1u,true},
    {"gcweightmuffin",0xb0c81e7fu,0x9ffec641u,true},
    {"gcweightneck",0x334633c1u,0xefc4dbffu,true},
    {"gcweightshoulder",0x6d8264cau,0xfb039566u,true},
    {"gcweightthigh",0x525a6395u,0x7636ca63u,true},
    {"gcweightupperarm",0xc8a41369u,0x5a7029e5u,true},
};
struct Value { const Channel* channel; float value; };
struct Shape {
    std::string name;
    std::vector<Value> values;
    std::array<int,finish::Count> extra{};
    Shape(){ extra.fill(-1); }
    size_t size() const {
        return values.size()+std::count_if(extra.begin(),extra.end(),[](int v){return v>=0;});
    }
    finish::Settings mix(finish::Settings base,int step) const {
        for (int i=0;i<finish::Count;++i) if (extra[i]>=0)
            base.v[i]=i==finish::Tier ? extra[i] : base.v[i]+int(std::round((extra[i]-base.v[i])*std::clamp(step,1,4)*.25f));
        return base;
    }
    bool read(std::string_view data,bool male) {
        if (data.empty() || data.size()>8192 || data.find('\0')!=data.npos) return false;
        auto line=[&]() {
            const auto n=data.find('\n');
            if (n==data.npos) return std::string_view{};
            const auto s=data.substr(0,n);
            data.remove_prefix(n+1);
            return s;
        };
        if (line()!=(male ? "Modmee shape 1 male" : "Modmee shape 1 female")) return false;
        Shape staged;
        staged.name=line();
        if (staged.name.empty() || staged.name.size()>160 ||
            std::any_of(staged.name.begin(),staged.name.end(),[](unsigned char c){return c<32 || c==127;})) return false;
        while (!data.empty()) {
            auto row=line();
            if (row=="end" && data.empty() && staged.size()!=0) {
                *this=std::move(staged);
                return true;
            }
            auto sep=row.find(' ');
            if (sep==row.npos || sep==0 || sep+1>=row.size()) return false;
            if (row[0]=='@') {
                int i=-1,x=-1;
                auto p=row.data(),end=p+row.size();
                auto a=std::from_chars(p+1,p+sep,i);
                auto b=std::from_chars(p+sep+1,end,x);
                if (a.ec!=std::errc{} || a.ptr!=p+sep || b.ec!=std::errc{} || b.ptr!=end ||
                    i<0 || i>finish::Tan || i==finish::Fit || staged.extra[i]>=0 ||
                    (male && (i==finish::ChestL || i==finish::ChestR)) ||
                    x<finish::low(i) || x>finish::high(i)) return false;
                staged.extra[i]=i==finish::Tier ? finish::limitTier(x,male) : x;
                continue;
            }
            const Channel* c=nullptr;
            for (auto& ch:channels) if (row.substr(0,sep)==ch.name) { c=&ch; break; }
            if (!c || (male && !c->male) || std::any_of(staged.values.begin(),staged.values.end(),
                [&](auto v){return v.channel==c;})) return false;
            float value=0;
            auto last=row.data()+row.size();
            auto result=std::from_chars(row.data()+sep+1,last,value);
            if (result.ec!=std::errc{} || result.ptr!=last || !std::isfinite(value) || std::fabs(value)>1.5f) return false;
            staged.values.push_back({c,value});
        }
        return false;
    }
};
inline float blend(float now,float target,int step,float lo,float hi) {
    const float amount=std::clamp(step,1,4)*.25f;
    return std::clamp(now+(std::clamp(target,lo,hi)-now)*amount,lo,hi);
}
}

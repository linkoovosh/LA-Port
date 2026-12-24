// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace modmee::finish {
enum Field { Waist, HipL, HipR, ThighL, ThighR, CalfL, CalfR, ChestL, ChestR,
             Fit, Tier, Stretch, Cellulite, Tan, Seam, Count };
enum Definition { Native, Auto, Smooth, Athletic, Abs, Heavy, Ripped, Builder };
constexpr const char* labels[]={"Waist","Left hip","Right hip","Left thigh","Right thigh",
    "Left calf","Right calf","Left chest","Right chest","Clothes follow shape","Muscle definition",
    "Stretch marks","Cellulite","Tan lines","Match head, torso and legs"};
constexpr const char* names[]={"Game","Auto","Smooth","Athletic","Six-Pack","Heavy","Ripped","Bodybuilder"};
constexpr int low(int i) { return i<Fit ? 75 : 0; }
constexpr int high(int i,bool male=false) { return i<Fit ? 135 : i==Tier ? (male?Heavy:Builder) : 100; }
constexpr int normal(int i) { return i<=Fit ? 100 : 0; }
constexpr int limitTier(int t,bool male) { return male && t>Heavy ? Abs : t; }
struct Settings {
    std::array<int,Count> v{};
    Settings(){for(int i=0;i<Count;++i) v[i]=normal(i);}
    bool operator==(const Settings&) const = default;
    bool scaled() const {return std::any_of(v.begin(),v.begin()+Fit,[](int x){return x!=100;});}
    bool overlays() const {return v[Stretch]||v[Cellulite]||v[Tan];}
    int resolved(bool male,float muscle,float fat) const {
        if(v[Tier]!=Auto) return limitTier(v[Tier],male);
        if(fat>=.55f && fat>muscle) return Heavy;
        if(!male && muscle>=1.2f) return Builder;
        if(!male && muscle>=.95f) return Ripped;
        return muscle>=.65f ? Abs : muscle>=.3f ? Athletic : Smooth;
    }
    bool parse(std::string_view s,bool male){
        Settings tmp;
        for(int i=0;i<Count;++i){
            auto p=s.data(),end=p+s.size();
            int x=0;
            auto r=std::from_chars(p,end,x);
            if(r.ec!=std::errc{} || x<low(i) || x>high(i) ||
               (i+1==Count ? r.ptr!=end : r.ptr==end || *r.ptr!=' ')) return false;
            tmp.v[i]=i==Tier ? limitTier(x,male) : x;
            if(i+1<Count) s.remove_prefix(size_t(r.ptr-p)+1);
        }
        *this=tmp;
        return true;
    }
    // Return metres to add to the manual garment offset, separately for each side.
    float offset(std::string_view bone,int group) const {
        if(!v[Fit] || group>=6 || group==4) return 0;
        auto has=[&](const char* s){return bone.find(s)!=bone.npos;};
        const bool l=has("_l_")||has("_lb")||has("_lf")||bone.ends_with("_l");
        const bool r=has("_r_")||has("_rb")||has("_rf")||bone.ends_with("_r");
        auto pair=[&](int i){return float(l?v[i]:r?v[i+1]:(v[i]+v[i+1])*.5f)-100.f;};
        float amount=group==1 ? float(v[Waist]-100) : group==2 ? pair(HipL) :
            group==3 ? (has("calf") ? pair(CalfL) : has("knee") ? (pair(ThighL)+pair(CalfL))*.5f :
                        pair(ThighL)) : pair(ChestL);
        return amount*float(v[Fit])*.000003f;
    }
};
struct Overlay {uint32_t id; int zone,field;};
// Stock item and preset IDs from fxceless/VICBBE c31e6df, build 1.0.2.1.
constexpr Overlay details[]={{0xad9c3ca0,1,Stretch},{0x4aecc0c7,2,Stretch},
    {0xa4c3f474,2,Cellulite},{0x9ff79141,1,Tan},{0xb45062ae,2,Tan}};
constexpr int detailIndex(uint32_t id){
    for(int i=0;i<int(std::size(details));++i) if(details[i].id==id) return i;
    return -1;
}
constexpr uint32_t tags[]={0,0,0x0edc2fe7,0xad22b2c5,0xb81fa1e0,0x452795e0,0x0b4d677a,0x88b37d85};
constexpr int bodyPiece(uint32_t id){
    switch(id){
    case 0x492eee75: case 0x5ca56403: case 0x6675a3a8: return 1;
    case 0x07d27af3: case 0xc692bc3f: case 0x06bed6f8: case 0xdc180dce: return 2;
    case 0x3799c88d: case 0xb9bab173: case 0x2dfad671: return 3;
    case 0xa653999b: case 0x25789079: case 0x6d069bf3: case 0xe13a2b84: return 4;
    default:return 0;
    }
}
template<class Lookup> uint32_t selectTag(int t,uint32_t original,Lookup exists){
    if(t<Smooth || t>Builder || tags[t]==original) return original;
    if(exists(tags[t])) return tags[t];
    return t>Heavy && exists(tags[Abs]) ? tags[Abs] : original;
}
template<class Colour> int match(const Colour& target,const Colour& sample,int strength){
    const int r=sample.r-target.r,g=sample.g-target.g,b=sample.b-target.b;
    if(std::min({r,g,b})<0 && std::max({r,g,b})>0) return 0;
    const int gap=(3*r+6*g+b)/10;
    return std::abs(gap)<=8 ? 0 : int(std::lround(std::clamp(gap/3,-12,12)*strength*.01f));
}
}

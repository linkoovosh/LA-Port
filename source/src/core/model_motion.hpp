#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <atomic>
#include <array>
#include <chrono>

namespace modmee::motion {
inline constexpr int capacity=352;
struct Sleeve {int target=-1;float gap=0.f;};
struct Sleeves {
    int size=0;
    static constexpr int limit=40;
    Sleeve bone[limit]{};
};
inline bool expand(float* v,float gap){
    const float r=std::hypot(v[1],v[2]);
    if(!std::isfinite(v[0]) || !std::isfinite(r) || !std::isfinite(gap) ||
       r<.01f || r>.50f || gap<=0.f)return false;
    const float k=1.f+std::min({.45f,.070f/r,gap/r});
    v[1]*=k;v[2]*=k;
    return true;
}
enum ClothRole { Skip, Hip, Spine, Limb };
struct Joint { int source=-1, target=-1; bool position=false; int scale=-1; float clearance=0, ease=0; bool trunk=false; ClothRole cloth=Skip; };
// A clothing copy can receive the wearer's pose before its entity catches
// up. Re-express SKEL_ROOT in the copy's basis. This touches only the
// current clothing pose, never the world transform of either actor.
struct Placement {
    float m[16]{};
    static float dot(const float* a,const float* b){
        return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
    }
    bool valid()const{
        for(int i:{0,1,2,4,5,6,7,8,9,10,12,13,14})
            if(!std::isfinite(m[i]) || std::abs(m[i])>100000.f)return false;
        if(std::abs(m[7])>.30f)return false;
        for(int a=0;a<3;a++)for(int b=0;b<=a;b++)
            if(std::abs(dot(m+4*a,m+4*b)-(a==b?1.f:0.f))>.002f)return false;
        return (m[1]*m[6]-m[2]*m[5])*m[8]+(m[2]*m[4]-m[0]*m[6])*m[9]+
               (m[0]*m[5]-m[1]*m[4])*m[10]>.996f;
    }
    bool align(const Placement& child,const float* local,float* out)const{
        if(!valid()||!child.valid()||std::abs(m[7]-child.m[7])>.005f)return false;
        const auto* b=child.m;
        float d[3]={m[12]-b[12],m[13]-b[13],m[14]-b[14]};
        const float distance=dot(d,d);
        // Teleports, a change of origin or an unrelated rig are not lag.
        if(distance>.45f*.45f)return false;
        float r[3][3]{};
        for(int i=0;i<3;i++)for(int j=0;j<3;j++)r[i][j]=dot(b+4*i,m+4*j);
        const float trace=r[0][0]+r[1][1]+r[2][2];
        if(trace<2.f || (distance<.00000225f && trace>2.999997f))return false;
        const float w=.5f*std::sqrt(1.f+trace);
        const float x=(r[2][1]-r[1][2])/(4*w), y=(r[0][2]-r[2][0])/(4*w), z=(r[1][0]-r[0][1])/(4*w);
        float t[7]={
            w*local[0]+x*local[3]+y*local[2]-z*local[1],
            w*local[1]-x*local[2]+y*local[3]+z*local[0],
            w*local[2]+x*local[1]-y*local[0]+z*local[3],
            w*local[3]-x*local[0]-y*local[1]-z*local[2]
        };
        float step=0;
        for(int i=0;i<3;i++){
            t[i+4]=(dot(d,b+4*i)+(1.f+m[7])*dot(r[i],local+4))/(1.f+b[7]);
            const float diff=t[i+4]-local[i+4];
            step+=diff*diff;
        }
        const float norm=dot(t,t)+t[3]*t[3];
        if(!(norm>.90f && norm<1.10f && step<.55f*.55f))return false;
        const float inv=1.f/std::sqrt(norm);
        for(int i=0;i<4;i++)t[i]*=inv;
        std::memcpy(out,t,sizeof t);
        return true;
    }
};
// Some attachments present the previous animation step even when the two
// entity matrices matched at the earlier pose callback. Only compensate a
// measured following error parallel to steady travel. No frame-rate guess.
struct Stride {
    float x=0,y=0;
    int64_t time=0;
    bool current(int64_t now)const{
        return time>0 && now>=time && now-time<=80 && (x!=0 || y!=0);
    }
    static int64_t millis(){
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }
    bool error(float dx,float dy,float dz,float& steps)const{
        const float d=x*x+y*y;
        if(!std::isfinite(d+dx+dy+dz) || d<.025f*.025f || d>.33f*.33f ||
           std::abs(dz)>.085f || dx*dx+dy*dy>.4f*.4f)return false;
        steps=(dx*x+dy*y)/d;
        const float cross=dx*y-dy*x;
        return std::abs(steps)<=1.6f && cross*cross<d*(.0004f+d*.08f);
    }
    bool offset(Placement& position,float fraction,int64_t now)const{
        const float d=x*x+y*y;
        if(!current(now) || !std::isfinite(d+fraction) || fraction<=0.f || fraction>1.15f ||
           d*fraction*fraction>.33f*.33f)return false;
        position.m[12]+=x*fraction;position.m[13]+=y*fraction;
        return true;
    }
};
struct Travel {
    Placement last{};
    Stride prior{};
    int steady=0;
    Stride sample(const Placement& p,int64_t now){
        if(!p.valid()){*this={};return {};}
        const float x=p.m[12]-last.m[12],y=p.m[13]-last.m[13],d=x*x+y*y;
        const float ax=x-prior.x,ay=y-prior.y;
        const bool ok=prior.time && now>prior.time && now-prior.time<85 &&
            d>=.025f*.025f && d<=.33f*.33f && ax*ax+ay*ay<=.09f*d &&
            std::abs(p.m[14]-last.m[14])<.06f && std::abs(p.m[7]-last.m[7])<.002f &&
            Placement::dot(p.m,last.m)>.982f;
        steady=ok?std::min(steady+1,2):0;
        last=p;prior={x,y,now};
        return steady>=2?prior:Stride{};
    }
};
struct Lag {
    float steps=0,prior=0;
    int64_t seen=0;
    int observe(Stride s,float dx,float dy,float dz,int64_t now){
        float residual=0;
        if(!s.current(now) || !s.error(dx,dy,dz,residual)){
            *this={};return 0;
        }
        // Require two compatible readings before moving forward. An
        // overshoot can reduce the correction on the first reading.
        if(residual<-.12f)steps=std::max(0.f,steps+residual);
        else if(residual>.12f && prior>.12f && seen && now>seen && now-seen<650 &&
                std::abs(residual-prior)<.45f){
            steps=std::min(1.15f,steps+.9f*std::min(residual,prior));
            residual=0;
        }
        prior=residual;seen=now;
        return int(1000*steps+.5f);
    }
};
// Use the same macro ranges as F5 Body. The imported mesh carries skin
// weights, not the game's fat and muscle morph streams.
inline constexpr float macroLow[]={-1.f,-.4f},macroHigh[]={1.2f,1.2f};
enum Control { Weight,Fat,Muscle,Torso,Waist,Hips,Arms,Thighs,Calves,Head,Controls };
using Shape=std::array<int,Controls>;
inline constexpr const char* labels[]={"Body weight","Body fat","Muscle","Upper torso","Waist","Hips","Upper arms","Thighs","Calves","Head"};
constexpr int low(int i){return i==Fat || i==Muscle ? int(20*macroLow[i-Fat]) : (i==Head?-10:-20);}
constexpr int high(int i){return i==Fat || i==Muscle ? int(20*macroHigh[i-Fat]) : (i==Head?10:20);}
enum Part { Skull,Chest,Middle,Arm,Leg,Calf,Forearm,Neck,Parts };
inline int scale_group(const char* name){
    if(!std::strcmp(name,"bm_head"))return Skull;
    if(!std::strcmp(name,"bm_spine5"))return Chest;
    if(!std::strcmp(name,"bm_spine0"))return Middle;
    if(!std::strcmp(name,"bm_neck1"))return Neck;
    if(!std::strncmp(name,"bm_l_",5)||!std::strncmp(name,"bm_r_",5)){
        if(!std::strcmp(name+5,"upperarm"))return Arm;
        if(!std::strcmp(name+5,"thigh"))return Leg;
        if(!std::strcmp(name+5,"calf"))return Calf;
        if(!std::strcmp(name+5,"forearm"))return Forearm;
    }
    return -1;
}
// Publish the whole fit in one lock-free word. Zero is the unedited fit.
static_assert(Controls*6<=64 && std::atomic<uint64_t>::is_always_lock_free);
inline uint64_t encode(const Shape& shape){
    uint64_t bits=0;
    for(int i=0;i<Controls;i++)bits|=uint64_t(32+std::clamp(shape[i],low(i),high(i)))<<(6*i);
    return bits;
}
inline Shape decode(uint64_t bits){
    Shape v{};
    if(bits)for(int i=0;i<Controls;i++)
        v[i]=std::clamp(int((bits>>(6*i))&63)-32,low(i),high(i));
    return v;
}
// Width and depth only, as in the native garment fitting pass. Keep
// animation length, joint translations and the original player unchanged.
inline float width(const Shape& v,int part){
    switch(part){
    case Skull:return float(v[Head]);
    case Chest:return float(v[Torso]);
    case Middle:return std::clamp(v[Waist]+v[Hips]*.30f,-20.f,25.f);
    case Arm:return float(v[Arms]);
    case Forearm:return v[Arms]*.55f;
    case Leg:return std::clamp(v[Thighs]+v[Hips]*.55f,-20.f,25.f);
    case Calf:return float(v[Calves]);
    default:return 0;
    }
}
inline unsigned controls(unsigned parts){
    const auto has=[&](int i){return (parts&(1u<<i))!=0;};
    unsigned out=0;

    if(has(Chest))out|=1u<<Torso;
    if(has(Middle))out|=1u<<Waist;
    if(has(Middle)&&has(Leg))out|=1u<<Hips;
    if(has(Arm)||has(Forearm))out|=1u<<Arms;
    if(has(Leg))out|=1u<<Thighs;
    if(has(Calf))out|=1u<<Calves;
    if(has(Skull))out|=1u<<Head;
    return out;
}
inline std::atomic<uint64_t> adjustment{0};
inline std::atomic<unsigned> available{0};
struct Baseline {
    int slot=-1;
    float input[3]{},output[3]{};
    void apply(float* v,int index,float percent,bool uniform){
        if(!percent && slot<0)return;
        for(int i=0;i<3;i++)if(!std::isfinite(v[i])||v[i]<=0.f||v[i]>4.f){slot=-1;return;}
        for(int i=0;i<3;i++){
            if(index!=slot || v[i]!=output[i])input[i]=v[i];
            output[i]=input[i]*(1.f+.01f*(uniform||i>0?percent:0.f));
            v[i]=output[i];
        }
        slot=percent?index:-1;
    }
};
struct Mapping {
    Sleeves sleeves{};
    int root=-1;
    uintptr_t ownerMatrix=0,copyMatrix=0;
    uintptr_t src=0,dst=0,sourcePart=0,part=0;
    int sc=0,dc=0,count=0;
    bool garment=false;
    Joint joint[capacity];
};
struct Sample {
    int bone=0, width=0, scale=-1;
    float data[7]{},span[2]{},length=0;
    ClothRole cloth=Skip;
};
struct Motion {
    Sleeves sleeves{};
    Placement origin{};
    Stride stride{};
    int rootSample=-1;
    uintptr_t copyMatrix=0;
    uintptr_t dst=0,part=0;
    int dc=0,count=0;
    bool garment=false;
    Sample values[capacity];
    bool sample(const Mapping& link,const int16_t* map,int n,const float* data){
        if(n<=0||n>2048||!map||!data||!link.dst||link.src==link.dst||link.count>capacity||link.count<=0)return false;
        *this=Motion{};dst=link.dst;part=link.part;dc=link.dc;garment=link.garment;
        if(garment)sleeves=link.sleeves;
        for(int i=0;i<link.count;i++){
            const auto& j=link.joint[i];
            if(j.source<0||j.source>=link.sc||j.target<0||j.target>=dc)return false;
            const int slot=map[j.source];
            if(slot<0||slot>=n){
                if(garment && j.trunk)return false;
                continue;
            }
            const auto* p=data+12*slot;
            const int w=j.position?7:4;
            bool ok=true;
            for(int k=0;k<w;k++)if(!std::isfinite(p[k])||std::abs(p[k])>32.f)ok=false;
            float q=p[0]*p[0]+p[1]*p[1]+p[2]*p[2]+p[3]*p[3];
            if(!ok||q<.8f||q>1.2f){
                if(garment && j.trunk)return false;
                continue;
            }
            if(garment && w==7 && j.target==link.root){
                rootSample=count;copyMatrix=link.copyMatrix;
            }
            auto& out=values[count++];out.bone=j.target;out.width=w;out.scale=j.scale;out.cloth=j.cloth;
            memcpy(out.data,p,sizeof(float)*w);
            // Start from the current source pose every time. GM local X is
            // along the parent. Expand only across it, tapering at the seams.
            if(garment && j.clearance>0 && w==7)expand(out.data+4,j.clearance);
            // A clothing-only actor has its own default proportions. Scale
            // must follow the source even at joints that need no extra gap.
            if(garment && p[8]>=.4f && p[8]<=2.5f)out.length=p[8];
            if(garment && p[9]>=.4f && p[9]<=2.5f && p[10]>=.4f && p[10]<=2.5f){
                for(int axis=0;axis<2;axis++)out.span[axis]=p[9+axis]*(1.f+std::min(.12f,j.ease));
            }
        }
        return count>=12;
    }
    // Called only after apply validated the full remap. Always compute
    // from the immutable source sample, even for repeated animation jobs.
    bool follow(float* dstLocal,const int16_t* map,int n,const Placement& child)const{
        if(!garment || rootSample<0 || rootSample>=count || rootSample>=capacity || !dstLocal || !map)return false;
        const auto& v=values[rootSample];
        if(v.bone<0 || v.bone>=dc || v.width!=7)return false;
        const int slot=map[v.bone];
        return slot>=0 && slot<n && origin.align(child,v.data,dstLocal+12*slot);
    }
    // Shortest-arc normalized quaternion midpoint. Translation is linear.
    // Only interpolate two samples with the same skeleton and joint mapping.
    bool between(const Motion& first,const Motion& last){
        if(first.garment!=last.garment || first.dst!=last.dst || first.part!=last.part || first.dc!=last.dc ||
           first.count!=last.count || first.count<12 || first.count>capacity)return false;
        *this=last;
        for(int i=0;i<count;i++){
            const auto& a=first.values[i];const auto& b=last.values[i];
            if(a.bone!=b.bone || a.width!=b.width || (a.width!=4 && a.width!=7))return false;
            auto* q=values[i].data;
            float dot=0.f,norm=0.f;
            for(int j=0;j<4;j++)dot+=a.data[j]*b.data[j];
            if(std::abs(dot)<.5f)return false; // large discontinuity
            for(int j=0;j<4;j++){
                q[j]=b.data[j]+(dot<0.f?-a.data[j]:a.data[j]);norm+=q[j]*q[j];
            }
            if(!std::isfinite(norm)||norm<.1f)return false;
            const float scale=1.f/std::sqrt(norm);
            for(int j=0;j<4;j++)q[j]*=scale;
            for(int j=4;j<b.width;j++){
                if(std::abs(a.data[j]-b.data[j])>.3f)return false;
                q[j]=.5f*(a.data[j]+b.data[j]);
            }
        }
        return true;
    }
    void shape(float* dstLocal,const int16_t* map,int n,Baseline* state,uint64_t bits)const{
        const auto fit=decode(bits);
        unsigned parts=0;
        for(int i=0;i<count;i++){
            const auto& v=values[i];
            if(v.scale<0 || v.scale>=Parts || v.bone<0 || v.bone>=dc)continue;
            int slot=map[v.bone];
            if(slot<0 || slot>=n)continue;
            parts|=1u<<v.scale;
            state[v.bone].apply(dstLocal+slot*12+8,slot,width(fit,v.scale),v.scale==Skull);
        }
        unsigned mask=controls(parts);
        if(available.load()!=mask)available.store(mask);
    }
    bool apply(float* dstLocal,const int16_t* map,int n,int bones,Baseline* state=nullptr)const{
        if(!dstLocal||!map||n<1||n>2048||dc!=bones||count<12||count>capacity)return false;
        int slots[capacity]{},available=0;
        // A reduced LOD can collapse several helpers to the same transform.
        // Do not apply an ambiguous garment mapping.
        uint64_t used[32]{};
        for(int i=0;i<count;i++){
            const auto& v=values[i];
            if(v.bone<0||v.bone>=bones||(v.width!=4&&v.width!=7))return false;
            const int slot=map[v.bone];
            if(slot>=n)return false;
            slots[i]=slot;
            if(slot>=0){
                if(garment){
                    auto& bits=used[slot/64];
                    const auto bit=uint64_t(1)<<(slot%64);
                    if(bits&bit)return false;
                    bits|=bit;
                }
                ++available;
            }
        }
        if(available<12 || sleeves.size<0 || sleeves.size>int(std::size(sleeves.bone)))return false;
        // Bare arms lack the garment-only sleeve rings. Expand those
        // around the copy's own local rest pose, once per fresh value.
        // A reduced LOD must never redirect this offset onto a body joint.
        int trim[Sleeves::limit]{};
        for(int i=0;i<sleeves.size;++i){
            const auto& s=sleeves.bone[i];
            if(!garment || !state || s.target<0 || s.target>=bones || s.target>=4096)return false;
            const int slot=trim[i]=map[s.target];
            if(slot<0)continue;
            if(slot>=n)return false;
            auto& bits=used[slot/64];
            auto bit=uint64_t(1)<<(slot%64);
            if(bits&bit)return false;
            bits|=bit;
        }
        for(int i=0;i<sleeves.size;++i){
            const auto& s=sleeves.bone[i];
            auto& base=state[s.target];
            const int slot=trim[i];
            if(slot<0){base.slot=-1;continue;}
            auto* local=dstLocal+slot*12+4;
            if(base.slot==slot && !std::memcmp(local,base.output,sizeof base.output))continue;
            std::memcpy(base.input,local,sizeof base.input);
            if(!expand(local,s.gap)){base.slot=-1;continue;}
            std::memcpy(base.output,local,sizeof base.output);
            base.slot=slot;
        }
        for(int i=0;i<count;i++)if(slots[i]>=0){
            const auto& v=values[i];
            auto* dest=dstLocal+12*slots[i];
            memcpy(dest,v.data,v.width*sizeof(float));
            if(garment && v.length>0)dest[8]=v.length;
            if(garment && v.span[0]>0 && v.span[1]>0){
                dest[9]=v.span[0];dest[10]=v.span[1];
            }
        }
        return true;
    }
};
// A simulated hem can follow a different pose from the skinned shoulder.
// Learn the direction of the existing animation copies before publishing
// any rotations. The working input and the persistent state are read-only.
struct ClothOutput {
    struct Copy { uintptr_t to,from;size_t bytes; };
    struct Track { int bone; size_t at; ClothRole role; };
    Copy jobs[8]{};
    Track tracks[32]{};
    int count=0,used=0,proof=0;
    uintptr_t state=0,owner=0,layout=0,skeleton=0;
    size_t extent=0;
    unsigned generation=0;
    int64_t time=0;
    static bool separate(uintptr_t a,uintptr_t b,size_t n){
        return a>=0x10000 && b>=0x10000 && !((a|b)&3) && n>=16 && n<=131072 &&
               !(n&3) && (a>b?a-b:b-a)>=n;
    }
    static bool rotation(const float* q){
        const float l=Placement::dot(q,q)+q[3]*q[3];
        return l>.97f && l<1.03f;
    }
    template<class Resolve>
    void pose(unsigned gen,uintptr_t skel,uintptr_t id,uintptr_t map,uintptr_t work,
              const Motion& m,int64_t now,Resolve resolve){
        const bool same=gen==generation && skel==skeleton && id==owner && map==layout &&
                        now>=time && now-time<=150;
        if(!same){*this={};owner=id;layout=map;generation=gen;skeleton=skel;}
        time=now;
        uintptr_t source=0;
        size_t bytes=0;
        bool returned=false,output=false;
        if(count>=3 && count<=8 && id && map && skel && m.garment && m.dst==skel){
            for(int i=0;i<count;++i){
                auto c=jobs[i];
                if(c.to==work){
                    if(source){source=0;break;}
                    source=c.from;bytes=c.bytes;
                }else if(source && c.from==work && c.bytes==bytes){
                    if(c.to==source)returned=true;
                    else if(separate(c.to,source,bytes))output=true;
                }
            }
        }
        count=0;used=0;
        if(!source || !returned || !output){proof=0;return;}
        proof=(source==state && extent==bytes)?std::min(proof+1,3):1;
        state=source;extent=bytes;
        if(proof<2 || m.count<=0 || m.count>capacity)return;
        // Resolve indices only during this skeleton's own pose. Never
        // dereference a previous mapping on another animation job.
        int hip=0,spines=0;
        for(int i=0;i<m.count;++i){
            const auto& v=m.values[i];
            if(v.cloth==Skip || v.bone<0 || v.bone>=m.dc)continue;
            size_t at=resolve(v.bone,extent);
            if(at>extent-16 || (at&3))continue;
            for(int j=0;j<used;++j)
                if(tracks[j].bone==v.bone || (at<tracks[j].at+16 && tracks[j].at<at+16)){
                    used=0;return;
                }
            if(used==32){used=0;return;}
            tracks[used++]={v.bone,at,v.cloth};
            hip+=v.cloth==Hip;spines+=v.cloth==Spine;
        }
        if(hip!=1 || spines<2)used=0;
    }
    bool copy(unsigned gen,uintptr_t id,uintptr_t to,uintptr_t from,size_t bytes,
              const Motion& m,int64_t now){
        if(!id || gen!=generation || id!=owner || !skeleton || m.dst!=skeleton ||
           !m.garment || now<time || now-time>150 || count>=8)return false;
        if(!separate(to,from,bytes)){count=8;used=0;return false;}
        jobs[count++]={to,from,bytes};
        if(!used || proof<2 || bytes!=extent || !separate(to,state,bytes) ||
           !separate(from,state,bytes) || m.count<1 || m.count>capacity)return false;
        // Require this pass to have started with the exact same state.
        if(count<2 || jobs[0].from!=state || jobs[0].to!=from || jobs[0].bytes!=bytes)return false;
        const float* value[32]{};
        for(int i=0;i<used;i++){
            const auto& t=tracks[i];
            if(t.at>bytes-16)return false;
            const auto* prior=reinterpret_cast<const float*>(from+t.at);
            const auto* out=reinterpret_cast<const float*>(to+t.at);
            if(std::memcmp(prior,out,16) || !rotation(prior))return false;
            for(int j=0;j<m.count;++j){
                const auto& v=m.values[j];
                if(v.bone==t.bone && v.cloth==t.role && rotation(v.data)){
                    value[i]=v.data;break;
                }
            }
            if(!value[i])return false;
        }
        for(int i=0;i<used;i++)std::memcpy(reinterpret_cast<void*>(to+tracks[i].at),value[i],16);
        return true;
    }
};
}

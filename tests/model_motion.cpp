#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <cassert>
#include <cstdio>
#include <random>
#include <limits>
#include <array>
#include "core/model_motion.hpp"
using Link=modmee::motion::Mapping;
using modmee::motion::Motion;
#include "core/return_health.hpp"

int main(){
 {
    using namespace modmee::motion;
    Motion m;
    m.garment=true;m.dst=42;m.dc=64;m.count=16;
    using Frame=std::array<float,16*8>;
    Frame state{},work[7]{},output{};
    for(int i=0;i<m.count;++i){
        state[i*8+3]=1;state[i*8+5]=float(500+i);
        auto& v=m.values[i];v.bone=i;
        v.cloth=i==0?Hip:i<6?Spine:i<15?Limb:Skip;
        v.data[3]=1;
    }
    const Frame original=state;
    ClothOutput sync;
    auto ptr=[](Frame& f){return uintptr_t(f.data());};
    auto offset=[](int i,size_t){return size_t(i*32);};
    constexpr size_t bytes=sizeof(Frame);
    unsigned gen=1;
    int64_t now=1;
    auto pose=[&](Frame& w,auto fn){
        sync.pose(gen,42,84,91,ptr(w),m,now,fn);
    };
    auto apply=[&](Frame& out,Frame& source){
        return sync.copy(gen,84,ptr(out),ptr(source),bytes,m,now);
    };
    int writes=0;
    for(int i=0;i<6000;i++){
        auto& w=work[i%7];
        now+=33;
        const float angle=.42f*std::sin(i*.05f);
        for(int j=0;j<16;++j){
            m.values[j].data[0]=std::sin(angle);m.values[j].data[3]=std::cos(angle);
        }
        w=state;assert(!apply(w,state));
        assert(!apply(state,w));
        output=w;
        const bool ok=apply(output,w);
        assert(ok==(i>=3));writes+=ok;
        for(int j=0;j<16;++j){
            assert(output[8*j]==((ok&&j<15)?m.values[j].data[0]:0.f));
            assert(output[8*j+5]==original[8*j+5]);
        }
        assert(w==original && state==original);
        pose(w,offset);
    }
    auto& w=work[0];
    output=w;
    assert(!sync.copy(gen,84,ptr(output),ptr(w),bytes,m,now+90000));
    assert(!sync.copy(gen+1,84,ptr(output),ptr(w),bytes,m,now));
    assert(!sync.copy(gen,99,ptr(output),ptr(w),bytes,m,now));
    assert(!apply(w,state) && !apply(state,w));
    output[14*8]=.1f;const auto different=output;
    assert(!apply(output,w) && output==different);
    pose(w,[](int,size_t){return size_t(0);});
    assert(!sync.used);
    output=w;
    assert(!apply(w,state) && !apply(state,w) && !apply(output,w) && output==original);
    pose(w,offset);
    assert(!apply(w,state) && !apply(state,w));
    assert(!sync.copy(gen,84,ptr(output),ptr(w),bytes-16,m,now));
    m.values[8].data[0]=NAN;
    assert(!apply(output,w) && output==original);
    pose(w,[](int i,size_t size){return i==0?size-8:size_t(32*i);});
    assert(!sync.used);
    assert(!apply(w,state) && !apply(state,w) && !apply(output,w));
    pose(w,offset);
    assert(!apply(w,state) && !apply(state,w));
    m.garment=false;assert(!apply(output,w) && output==original);
    assert(w==original && state==original);
    printf("PASS %d cloth output poses across rotating frames, unchanged input and state, rejected aliases, invalid, stale and short frames\n",writes);
 }
 {
    using namespace modmee::motion;
    int trials=0;
    for(int ms:{12,17,24,33,37,44})for(float speed:{2.6f,4.2f,6.4f})for(int a=0;a<32;a++){
        const float dx=std::cos(.2f*a)*speed*ms*.001f,dy=std::sin(.2f*a)*speed*ms*.001f;
        for(float behind:{0.f,.5f,1.f}){
            Travel movement;
            Lag feedback;
            int lead=0;
            Placement body{{1,0,0,0,0,1,0,-.058f,0,0,1,-.058f,1000,-2000,12,0}};
            int64_t now=1;
            for(int i=0;i<120;++i){
                ++trials;
                now+=ms;
                body.m[12]+=dx;body.m[13]+=dy;
                const auto step=movement.sample(body,now);
                auto adjusted=body;
                const bool moved=step.offset(adjusted,lead*.001f,now);
                if(!behind || i<=12)assert(!moved);
                const float ex=dx*behind+(body.m[12]-adjusted.m[12]);
                const float ey=dy*behind+(body.m[13]-adjusted.m[13]);
                if(i%6==0)lead=feedback.observe(step,ex,ey,.005f,now);
                if(i>=20)assert(std::hypot(ex,ey)<.032f);
            }
            assert(!movement.sample(body,now+ms).time); // stop
            for(int i=0;i<6;i++){body.m[12]+=dx;body.m[13]+=dy;now+=ms;movement.sample(body,now);}
            body.m[12]-=dy;body.m[13]+=dx;
            assert(!movement.sample(body,now+ms).time); // turn
            body.m[12]+=5;assert(!movement.sample(body,now+2*ms).time);
            assert(!movement.sample(body,now+90000).time);
            Stride step{dx,dy,now};
            assert(!step.offset(body,1,now+90));
            assert(!feedback.observe(step,dy,-dx,0,now));
            assert(!feedback.observe(step,dx,dy,.2f,now));
            assert(!feedback.observe(step,NAN,dy,0,now));
            assert(!feedback.observe(step,dx,dy,0,now+300));
        }
    }
    printf("PASS %d steady motion steps, 0/half/full step delay, turn, stop, teleport, stale and off-axis corrections\n",trials);
 }
 {
    using namespace modmee::motion;
    auto placement=[](float angle,float scale,float x,float y,float z){
        const float c=std::cos(angle),s=std::sin(angle);
        return Placement{{c,s,0,0,-s,c,0,scale-1.f,0,0,1,scale-1.f,x,y,z,0}};
    };
    auto point=[](const Placement& a,const float* p,float* dst){
        for(int j=0;j<3;j++)dst[j]=a.m[12+j]+(1+a.m[7])*(p[0]*a.m[j]+p[1]*a.m[4+j]+p[2]*a.m[8+j]);
    };
    const float errors[][3]={{.058f,-.184f,.016f},{.043f,-.223f,.008f},{.043f,-.056f,.021f}};
    std::mt19937 gen(925);std::uniform_real_distribution<float> rnd(-1.f,1.f);
    float maximum=0;int cases=0;
    for(const auto& e:errors)for(int i=0;i<4000;++i){
        const float yaw=3.14f*rnd(gen),turn=i==0?0.f:rnd(gen)*.67f;
        float size=i<2?.942f:1.f+.24f*rnd(gen);
        auto a=placement(yaw,size,-17.12915f,-25.77246f,3.011819f);
        auto b=placement(yaw+turn,size,a.m[12]+e[0],a.m[13]+e[1],a.m[14]+e[2]);
        const auto saved=a;
        const float angle=rnd(gen);
        float pose[]={0,0,std::sin(angle),std::cos(angle),.02f*rnd(gen),-.06756f,-.43673f},out[7]{};
        assert(a.align(b,pose,out));
        assert(std::abs(std::abs(out[2]*std::sin(angle-turn/2)+out[3]*std::cos(angle-turn/2))-1)<.00001f);
        // Two points above and one below the belt test both translation and yaw.
        for(float h:{-.24f,.22f,.45f}){
            float v[3]{},z[3]{};
            auto joint=[&](const float* q,float* dest){
                const float co=1-2*q[2]*q[2],si=2*q[3]*q[2];
                dest[0]=q[4]+.17f*co-.06f*si;
                dest[1]=q[5]+.17f*si+.06f*co;dest[2]=q[6]+h;
            };
            joint(pose,v);joint(out,z);
            float x[3],y[3];point(a,v,x);point(b,z,y);
            for(int k=0;k<3;++k)maximum=std::max(maximum,std::abs(x[k]-y[k]));
        }
        assert(!std::memcmp(a.m,saved.m,sizeof a.m));++cases;
    }
    assert(maximum<.00002f);
    float idle[]={0,0,0,1,0,-.06f,-.43f},bad[7]={};
    auto a=placement(.3f,.942f,0,0,0);
    for(auto b:{a,placement(.3f,.942f,1,0,0),placement(.3f,1,0,.22f,0),placement(3.f,.942f,0,0,0),Placement{}})
        assert(!a.align(b,idle,bad));
    auto changed=placement(.3f,.942f,.21f,0,0);
    changed.m[2]=std::numeric_limits<float>::quiet_NaN();assert(!a.align(changed,idle,bad));
    for(float f:bad)assert(f==0);
    printf("PASS %d turns at measured offsets, belt/torso max axis error %.4f mm, stationary, teleport and invalid frames ignored\n",cases,maximum*1000);
 }
 {
    using namespace modmee::motion;
    Motion m;m.count=m.dc=8;
    int16_t slots[]={0,1,2,3,4,5,6,7};
    const char* names[]={"bm_head","bm_spine5","bm_spine0","bm_l_upperarm","bm_r_thigh","bm_l_calf","bm_r_forearm","bm_neck1"};
    Baseline base[8]{};
    float d[96]{};
    Shape change={3,8,15,-8,-6,10,5,7,9,-10};
    assert(decode(encode(change))==change && decode(0)==Shape{});
    for(int i=0;i<8;i++){
        m.values[i].bone=i;m.values[i].scale=scale_group(names[i]);assert(m.values[i].scale==i);
        for(int j=8;j<=10;j++)d[i*12+j]=1;
    }
    for(int i=0;i<3000;i++)m.shape(d,slots,8,base,encode(change));
    assert(available==1016);
    for(int i=0;i<8;i++){
        assert(std::abs(d[12*i+9]-1.f-.01f*width(change,i))<1e-6);
        if(i!=Skull)assert(d[12*i+8]==1);
    }
    d[8]=.6f;
    m.shape(d,slots,8,base,encode(change));assert(std::abs(d[8]-.54f)<1e-6);
    m.shape(d,slots,8,base,0);assert(d[8]==.6f&&d[9]==1.f&&d[69]==1.f);
    slots[5]=-1;m.shape(d,slots,8,base,0);assert(available==(1016u^(1u<<Calves)));
    Shape fat{},muscle{},weight{};
    fat[Fat]=20;muscle[Muscle]=20;weight[Weight]=15;

    for(auto v:{fat,muscle,weight})for(int i=0;i<Parts;i++)assert(width(v,i)==0);
    for(int k=-100;k<=100;k++){
        Shape values{};values.fill(k);
        for(int i=0;i<Controls;i++)assert(decode(encode(values))[i]==std::clamp(k,low(i),high(i)));
        for(int i=0;i<Parts;i++)assert(width(decode(encode(values)),i)>=-20.f&&width(decode(encode(values)),i)<=25.f);
    }
    puts("PASS seven rig controls, three mesh controls isolated, macro limits, unchanged limb length axis, 3000 stable poses, reset and missing bones");
 }
 {
    // Common GM ring and sleeve scale on two differently sized skeletons.
    Link l;l.src=1;l.dst=2;l.dc=l.sc=l.count=16;l.garment=true;
    std::array<int16_t,16> src{},dst{};
    std::array<float,192> in{},out{};
    for(int i=0;i<16;i++){
        src[i]=i;dst[i]=15-i;l.joint[i]={i,i,true,-1,.022f,0};
        in[i*12+3]=1;in[i*12+4]=.007f;in[i*12+5]=.12f;
    }
    l.joint[1]={1,1,false,-1,0,.10f};
    out[14*12+8]=1;
    for(int i=0;i<3000;i++){
        in[12+9]=.7f+.01f*(i%80);in[12+10]=.9f;
        auto before=in;
        Motion m;assert(m.sample(l,src.data(),16,in.data()));
        assert(m.apply(out.data(),dst.data(),16,16));
        assert(out[15*12+4]==.007f && std::abs(out[15*12+5]-.142f)<.00001f);
        assert(out[14*12+8]==1 && std::abs(out[14*12+9]-in[12+9]*1.1f)<.00001f);
        assert(in==before);
        const auto held=out;
        auto alias=dst;alias[0]=alias[1];
        assert(!m.apply(out.data(),alias.data(),16,16) && held==out);
    }
    puts("PASS 3000 garment poses, stable regional clearance, adaptive sleeve width, alias refusal and immutable source");
 }
 {
    using namespace modmee::motion;
    Motion m;m.garment=true;m.count=12;m.dc=16;
    m.sleeves.size=1;m.sleeves.bone[0]={12,.014f};
    std::array<float,16*12> d{};d[12*12+5]=.06f;
    int16_t slots[16]{};Baseline state[16]{};
    for(int j=0;j<16;++j){slots[j]=j;m.values[j].bone=j;m.values[j].width=7;}
    for(int i=0;i<3000;++i){
        if(i%11==0)d[12*12+5]=.06f;
        assert(m.apply(d.data(),slots,16,16,state));
        assert(std::abs(d[12*12+5]-.074f)<1e-5f);
    }
    auto good=d;slots[12]=4;
    assert(!m.apply(d.data(),slots,16,16,state)&&d==good);
    slots[12]=-1;assert(m.apply(d.data(),slots,16,16,state));
    slots[12]=13;d[13*12+5]=.09f;
    assert(m.apply(d.data(),slots,16,16,state)&&std::abs(d[13*12+5]-.104f)<1e-5f);
    puts("PASS garment-only sleeve rings, held poses, remap, alias and missing joint");
 }
 int health=0;
 assert(bs_return_hp(110,130,110,154,110)==110);
 assert(bs_return_hp(110,130,110,154,-1)==93);
 assert(bs_return_hp(93,130,93,154,93)==93);
 assert(bs_return_hp(93,130,18,154,93)==18);
 assert(bs_return_hp(93,130,130,154,93)==130);
 assert(bs_return_hp(80,130,70,80,80)==70);
 for(int mx:{1,100,130,154,170,200})for(int hp=1;hp<=mx;hp++)for(int other:{1,80,100,154,300}){
   int start=std::min(hp,other);
   assert(bs_return_hp(hp,mx,start,other,start)==hp);
   for(int f=1;f<=other;f++){
    assert(bs_return_hp(hp,mx,f,other,start)==std::clamp(hp+f-start,1,mx));
    assert(bs_return_hp(hp,mx,f,other,-1)==std::clamp(int(std::lround(double(f)*mx/other)),1,mx));
    ++health;
   }
 }
 std::mt19937 gen{763364};
 constexpr int N=82;
 std::array<int16_t,N> src{},dst{};
 std::array<float,12*N> in{},out{},snapshot;
 Link l;
 l.src=44;l.dst=77;l.dc=l.sc=l.count=N;
 for(int i=0;i<N;++i){src[i]=dst[i]=i;l.joint[i]={i,N-i-1,i<2};}
 for(int tries=0;tries<10000;tries++){
    std::shuffle(src.begin(),src.end(),gen);std::shuffle(dst.begin(),dst.end(),gen);
    in.fill(0.f);out.fill(-100);
    for(int i=0;i<N;i++){
        float f=0.002f*(i+1);
        float* s=in.data()+12*src[i];s[3]=sqrt(1.f-f*f);s[1]=f;
        s[4]=f*2;s[5]=f*3;s[6]=f*4;
    }
    snapshot=in;
    Motion m;
    assert(m.sample(l,src.data(),N,in.data()));
    assert(m.apply(out.data(),dst.data(),N,N));
    for(int i=0;i<N;i++){
        float* d=out.data()+12*dst[N-i-1];
        for(int j=0;j<12;j++) assert(d[j]==(j<(i<2?7:4)?in[12*src[i]+j]:-100));
    }
    assert(snapshot==in);
 }
 Motion m;assert(m.sample(l,src.data(),N,in.data()));
 auto safe=out;
 auto broken=dst;broken[29]=N;
 assert(!m.apply(out.data(),broken.data(),N,N)&&out==safe);
 assert(!m.apply(out.data(),dst.data(),N,N-1)&&out==safe);
 assert(!m.apply(nullptr,dst.data(),N,N)&&out==safe);
 broken.fill(-1);assert(!m.apply(out.data(),broken.data(),N,N)&&out==safe);
 assert(!m.sample(l,broken.data(),N,in.data()));
 in.fill(std::numeric_limits<float>::quiet_NaN());
 assert(!m.sample(l,src.data(),N,in.data()));
 l.dst=l.src;assert(!m.sample(l,src.data(),N,in.data()));
 printf("PASS 10000 permutations of %d joints, invalid samples, target protection, source immutable. %d health transitions, 110/130 round trip 110/154 -> 110/130, legacy 93.\n",N,health);
}

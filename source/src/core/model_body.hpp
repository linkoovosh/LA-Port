#pragma once
#include "model_motion.hpp"
#include "body_finish.hpp"
namespace modmee::motion {
// Stable disk keys shared by both leads. Face values use 1/100 of
// each side of the native slider's range. Height uses thousandths.
inline constexpr int Iris=90,Pupil=91,TeethUp=92,TeethForward=93,TeethSize=94;
inline constexpr int ShoulderWidth=95,ArmLength=96,Clothes=97,Follow=103,Layer=104,MaxLayers=8;
using Body=std::array<int,Layer+MaxLayers*6>;
enum Region { Back,Belly,Glutes,LowerLeg,Pecs,LowerArm,Pelvis,Shoulders,UpperLeg,UpperArm };
inline constexpr int fatSlots[]={10,11,12,13,14,15,16,50,51,17,18,19};
inline constexpr int muscleSlots[]={20,21,22,23,24,25,26,52,53,27,28,29,54,55};
inline constexpr uint32_t singles[]={0x5a502ae2u,0xa1aede2au,0x6c83d62bu};
inline constexpr int Height=56,Face=57;
constexpr int kind(int i){return i<10?i:i<30?i/10:i==50||i==51?Fat:Muscle;}
// Optional, individually labelled surfaces follow the original 33 face fields.
constexpr int faceControl(int k){return k<24?k:k<30?k+2:k<33?k+6:k<35?k-9:k-2;}
constexpr int bottom(int i){
    if(i>=Layer)return -30;
    if(i==Follow)return -100;
    if(i>=Clothes)return -60;
    if(i>=ShoulderWidth)return 0;
    return i>=Face?-100:i==Height?-58:i>=40?(i>=50?low(kind(i)):-20):i>=30?-25:low(kind(i));
}
constexpr int top(int i){
    if(i>=Layer)return 20;
    if(i==Follow || i==Face+15)return 0;
    return i>=Face?100:i==Height?250:i>=40?24:i>=30?35:high(kind(i));
}
inline bool supported(int k,unsigned mask){
    if(k>=Layer)return (mask&(1u<<(1+(k-Layer)/6)))!=0;
    if(k>=Clothes)return (mask&0x1feu)!=0;
    if(k>=Iris&&k<=TeethSize)return (mask&(1u<<(k==Iris?9:k==Pupil?10:11)))!=0;
    return true;
}
inline void set(Body& v,int i,int n){
    v[i]=std::clamp(n,bottom(i),top(i));
    auto group=[&](int main,const auto& slots){
        if(i==main){for(int k:slots)v[k]=v[i];return;}
        int sum=0;bool touched=false;
        for(int k:slots){sum+=v[k];touched|=i==k;}
        if(touched)v[main]=int(std::lround(double(sum)/std::size(slots)));
    };
    group(Fat,fatSlots);group(Muscle,muscleSlots);
}
template<class Pairs,class MuscleIds,class Read>
Body capture_body(const Pairs& pairs,const MuscleIds& muscles,Read value){
    Body v{};
    auto take=[&](int k,float x){if(std::isfinite(x)&&std::abs(x)<=4)set(v,k,int(std::round(x*20)));};
    int j=0;
    for(const auto& p:pairs){
        if(j<19)take(j<12?fatSlots[j]:40+j-12,value(p.m,p.l));
        ++j;
    }
    j=0;
    for(auto id:muscles)if(j<14)take(muscleSlots[j++],value(id,0));
    for(int k=0;k<3;k++)take(47+k,value(singles[k],0));
    return v;
}
inline uint64_t rig(const Body& v){
    Shape bones{};
    std::copy(v.begin()+Torso,v.begin()+Controls,bones.begin()+Torso);
    return encode(bones);
}
// Continuous displacement in neutral FR1 model coordinates. A point at a
// material seam receives the same displacement on either surface. All
// layers use the same field. Never move joints or change skinning weights.
inline void deform(const Body& v,double* p){
    auto ramp=[](double a,double b,double x){
        double t=std::clamp((x-a)/(b-a),0.,1.);
        return t*t*(3-2*t);
    };
    const double x=p[0],y=p[1],z=p[2],a=std::abs(x);
    if(z>=.555||z<=-.925||a>=.49)return;
    double neck=ramp(.36,.46,z)*(1-ramp(.49,.555,z))*(1-ramp(.06,.115,a));
    p[0]+=neck*x*(.009*v[51]+.006*v[53]);
    p[1]+=neck*y*(.01*v[51]+.005*v[53]);
    if(z>=.505)return;
    const double side=x<0?-1.:1.;
    double dx=0,dy=0;
    auto field=[&](int region,double blend,double cx,double cy,double sx,double sy){
        if(blend<=0)return;
        double f=v[10+region]*.05,m=v[20+region]*.05,w=v[Weight]*.05;
        double fx=.10*w+.15*f+sx*m,fy=.10*w+.18*f+sy*m;
        dx+=blend*(x-side*cx)*fx;
        dy+=blend*(y-cy)*fy;
    };
    double front=1-ramp(-.05,.04,y);
    double body=ramp(-.30,-.12,z)*(1-ramp(.39,.505,z))*(1-ramp(.16,.265,a));
    double chest=ramp(.12,.29,z),hip=1-ramp(-.065,.08,z);
    double shoulder=ramp(.30,.42,z)*ramp(.055,.16,a);
    field(Shoulders,body*shoulder,0,0,.16,.075);
    body*=1-shoulder;
    field(Back,body*(1-hip)*(1-front),0,0,.11,.14);
    field(Pecs,body*chest*front,0,0,.08,.16);
    field(Belly,body*(1-chest)*(1-hip)*front,0,0,.04,.055);
    field(Pelvis,body*hip*(.4+.6*front),0,0,.10,.06);
    field(Glutes,body*hip*.6*(1-front),0,0,.09,.19);
    double leg=ramp(-.925,-.72,z)*(1-ramp(-.30,-.12,z))*(1-ramp(.20,.29,a))*ramp(.0,.045,a);
    double knee=ramp(-.59,-.42,z);
    field(UpperLeg,leg*knee,.105,-.01,.15,.13);
    field(LowerLeg,leg*(1-knee),.12,.015,.13,.15);
    double elbow=ramp(.285,.37,a),line=.54-.92*a;
    double arm=ramp(.17,.245,a)*(1-ramp(.405,.49,a))*(1-ramp(.08,.18,std::abs(z-line)));
    field(UpperArm,arm*(1-elbow),a,.0,.0,.19);
    field(LowerArm,arm*elbow,a,-.045,.0,.135);
    const int right=x<0?1:0;
    const double waist=v[30]*.01*ramp(.015,.11,z)*(1-ramp(.155,.26,z));
    const double hips=v[31+right]*.01*hip;
    const double bust=v[37+right]*.01*chest*front*ramp(0,.065,a);
    const double limb=.01*(v[33+right]*knee+v[35+right]*(1-knee));
    dx+=body*(x*(waist+hips)+bust*(x-side*.09))+leg*limb*(x-side*.105);
    dy+=body*y*(waist+hips+bust+.01*v[39])+leg*limb*(y+.01*knee);
    const double split=x/std::max(.045,a);
    const double breast=body*front*chest*ramp(.02,.065,a);
    const double lower=body*hip*(1-front);
    const double flank=body*(1-hip)*(1-chest)*ramp(.04,.14,a);
    dx+=breast*split*(v[42]*.0009-v[45]*.0007);
    dy-=breast*(.0018*v[40]+.0009*v[44]*(1-ramp(.05,.1,a)));
    dy-=body*front*(1-hip)*(1-chest)*v[48]*.002;
    dy+=lower*v[47]*.002;
    dx+=split*(flank*(v[50]*.0015+v[52]*.0007)+body*hip*v[49]*.0018);
    dy+=arm*(1-elbow)*(.0015*v[55]*(1-front)-.0015*v[54]*front);
    p[2]+=std::clamp(body*(chest*v[43]+hip*v[46])*.0015+breast*(v[41]+.5*v[44])*.001,-.035,.035);
    p[0]+=std::clamp(dx,-.045,.045);
    p[1]+=std::clamp(dy,-.055,.055);
}

// Apply the build and per-garment offsets in neutral FR1 coordinates.
// Input positions are never accumulated between preview frames.
inline void garment(const Body& v,unsigned region,const double* base,double* p){
    const double x=base[0],a=std::abs(x),z=base[2],side=x<0?-1.:1.;
    auto ramp=[](double lo,double hi,double y){
        double t=std::clamp((y-lo)/(hi-lo),0.,1.);
        return t*t*(3-2*t);
    };
    const double sleeves=ramp(.15,.235,a)*(1-ramp(.1,.225,std::abs(z-(.54-.92*a))));
    if(sleeves>0){
        double reach=.001*v[ArmLength]*sleeves*ramp(.16,.52,a);
        p[0]+=side*(.001*v[ShoulderWidth]*sleeves+.736*reach);
        p[2]-=.677*reach;
    }
    if(region<1||region>8)return;
    const double trunk=1-sleeves,leg=trunk*(1-ramp(-.29,-.12,z));
    const double chest=trunk*ramp(.155,.285,z)*(1-ramp(.355,.47,z));
    const double shoulder=trunk*ramp(.355,.445,z)*(1-ramp(.48,.56,z));
    const double waist=trunk*ramp(-.025,.095,z)*(1-ramp(.155,.285,z));
    const double hip=(trunk-leg)*(1-ramp(-.025,.095,z));
    const double front=1-ramp(-.08,.005,base[1]);
    int k=Layer+6*(region-1);
    double offset=.001*(v[k]+chest*(v[k+1]+v[Clothes])+waist*(v[k+2]+v[Clothes+1])+
        hip*(v[k+3]+v[Clothes+2])+sleeves*v[k+4]+leg*(v[k+5]+v[Clothes+3])+shoulder*v[Clothes+4]);
    double dx=x-side*leg*(.105+.015*ramp(-.59,-.42,z));
    double dy=base[1]+.02*leg;
    double scale=std::clamp(offset,-.06,.10)/std::max(.025,std::hypot(dx,dy));
    p[0]+=scale*dx*trunk;
    p[1]+=scale*dy-.001*chest*front*v[Clothes+5];
    p[2]+=sleeves*scale*(z-.54+.92*a)*.5;
}
}

// Actor-scoped joint references. An animation can rotate the pose buffer
// without changing skeleton or slot count. Store indices only.
namespace rig {
enum Point { root,pelvis,spine,neck,head,scalp,leftEye,rightEye,leftWrist,rightWrist,leftProp,rightProp,
             leftElbow,rightElbow,leftIndex,rightIndex,leftFoot,rightFoot,
             leftShoulder,rightShoulder,leftClavicle,rightClavicle,leftThumb,rightThumb,leftKnuckle,rightKnuckle,
             leftMiddle,rightMiddle,leftRing,rightRing,leftPinky,rightPinky,leftHip,rightHip,leftKnee,rightKnee,
             leftToe,rightToe,leftHeel,rightHeel,leftGround,rightGround,points };
constexpr const char* names[points]={
    "skel_root","skel_pelvis","skel_spine3","skel_neck1","skel_head","bm_head","fb_l_eyeball","fb_r_eyeball",
    "skel_l_hand","skel_r_hand","ph_l_hand","ph_r_hand","skel_l_forearm","skel_r_forearm",
    "skel_l_finger11","skel_r_finger11","skel_l_foot","skel_r_foot",
    "skel_l_upperarm","skel_r_upperarm","skel_l_clavicle","skel_r_clavicle",
    "skel_l_finger01","skel_r_finger01","skel_l_finger10","skel_r_finger10",
    "skel_l_finger21","skel_r_finger21","skel_l_finger31","skel_r_finger31",
    "skel_l_finger41","skel_r_finger41","skel_l_thigh","skel_r_thigh","skel_l_calf","skel_r_calf",
    "skel_l_toe0","skel_r_toe0","ph_l_heel","ph_r_heel","ph_l_groundreference","ph_r_groundreference"
};
struct Ref {
    int bone=-1,slot=-1;
    bool valid(int bones, int n, const int16_t* map) const {
        return map && bone>=0 && bone<bones && slot>=0 && slot<n && map[bone]==slot;
    }
};
struct Offset {
    const char* name;
    float toFemale[3],toMale[3];
};
constexpr Offset offsets[]={
#include "rig_offsets.inc"
#include "rig_arm.inc"
};
constexpr int count=int(std::size(offsets));
struct Skeleton {
    uintptr_t actor=0, skel=0, part=0, rest=0;
    int slots=0,bones=0,direction=0,primary=0;
    uint32_t upper=0;
    Ref point[points], joint[count];
};
// The detail level can change in between two game ticks. Re-resolve the
// indices against this frame's map before touching any transform. Never
// refresh the identity of the skeleton on an animation thread.
bool refresh(Skeleton& s, const int16_t* map) {
    if(!map || s.slots<=0 || s.slots>2048 || s.primary<=0 || s.primary>s.bones || s.bones>4096)return false;
    auto remap=[&](Ref& r){
        const int slot=r.bone>=0 && r.bone<s.bones ? map[r.bone] : -1;
        r.slot=slot>=0 && slot<s.slots ? slot : -1;
    };
    for(auto& key:s.point)remap(key);
    for(Point k:{leftWrist,rightWrist,leftProp,rightProp,leftIndex,rightIndex})
        if(s.point[k].bone>=s.primary || s.point[k].slot<0)return false;
    bool occupied[2048]{};
    for(Point k:{leftProp,rightProp}){
        const int slot=s.point[k].slot;
        if(occupied[slot])return false;
        occupied[slot]=true;
    }
    for(int i=0;i<count;++i){
        Ref& j=s.joint[i];
        if(j.bone>=s.primary)return false;
        remap(j);
        if(j.slot<0){
            if(offsets[i].name[0]!='m' && offsets[i].name[0]!='b')return false;
            j={};
            continue;
        }
        if(occupied[j.slot])return false;
        occupied[j.slot]=true;
    }
    return true;
}
struct Last {
    float value[count][3]{};
    float original[count][3]{};
    bool set=false;
};
// In a skinning palette, the renderer evaluates posed * inverseBind.
// The bias is the negative offset of the worn mesh's joint in the host
// joint's bind coordinates. Apply the current scale and rotation every time.
// The input clip, the local pose and all animated prop transforms stay intact.
bool align(const Skeleton& s, float* world, const int16_t* slots, Last& last)
{
    if((s.direction!=1 && s.direction!=-1) || !world || s.slots<=0 || s.slots>2048 ||
       s.bones<=0 || s.bones>4096) return false;
    for(Point key:{leftWrist,rightWrist,leftProp,rightProp,leftIndex,rightIndex})
        if(!s.point[key].valid(s.bones,s.slots,slots)) return false;
    float base[count][3],next[count][3];
    for(int i=0;i<count;++i){
        const auto j=s.joint[i];
        if(j.bone<0) continue;
        if(!j.valid(s.bones,s.slots,slots)) return false;
        const float* d=world+12*j.slot;
        const float norm=d[0]*d[0]+d[1]*d[1]+d[2]*d[2]+d[3]*d[3];
        if(!(norm>.98f && norm<1.02f))return false;
        const auto* p=s.direction>0 ? offsets[i].toFemale : offsets[i].toMale;
        float scaled[3],correction[3];
        for(int k=0;k<3;++k){
            if(!(d[k+8]>.15f && d[k+8]<3.5f)) return false;
            scaled[k]=p[k]*d[k+8];
        }
        st_qrot(d,scaled,correction);
        const bool repeat=last.set && memcmp(d+4,last.value[i],12)==0;
        for(int k=0;k<3;++k){
            base[i][k]=repeat ? last.original[i][k] : d[k+4];
            next[i][k]=base[i][k]+correction[k];
            if(!std::isfinite(next[i][k]) || std::fabs(correction[k])>.165f) return false;
        }
    }
    for(int i=0;i<count;++i){
        const auto j=s.joint[i];
        if(j.bone<0)continue;
        memcpy(last.original[i],base[i],12);
        memcpy(last.value[i],next[i],12);
        memcpy(world+12*j.slot+4,next[i],12);
    }
    last.set=true;
    return true;
}
} // namespace rig

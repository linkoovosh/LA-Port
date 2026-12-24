// Hold only the current F5 copy. Never pause the world or change entity flags.
// Sample local rotations before the fit and face passes. Only the torso/head
// chain needs locked translations, leaving face offsets and scale live.
#ifndef MODMEE_CHARACTER
namespace model_pose { void pose(uintptr_t); }
#endif
namespace editor_pose {
struct Frame {
    uintptr_t skeleton = 0, part = 0;
    int slots = 0, bones = 0;
    int16_t map[4096]{};
    bool hold_position[2048]{};
    float pose[2048][7]{};
    bool captured = false;
    int head=-1;
    // LinkoArts (fork): the arms. Pieces the game places by its own pose (a watch, a collar) stay with that pose: with
    // the game's arms elsewhere than the held ones they hang in the air.
    int arms[4]={-1,-1,-1,-1};
    bool apart=false;
    static bool far_off(const float* a,const float* b) {
        const float dot=a[0]*b[0]+a[1]*b[1]+a[2]*b[2]+a[3]*b[3];
        return std::isfinite(dot) && std::fabs(dot)<0.966f;  // 30 degrees
    }
    // Every pose starts from the captured local quaternion. Never integrate
    // over the previous frame or write position, scale, or the story actor.
    void animate(float* local,int mode,float seconds) const {
        if (head<0 || head>=slots || mode<2 || mode>7 || !std::isfinite(seconds)) return;
        const float t=seconds;
        const float degrees=mode==2 ? 26.f : mode==3 ? 15.f*std::sin(t*1.4f) :
            mode==4 ? -26.f : mode==5 ? 9.f*std::sin(t*3.4f) :
            mode==6 ? 19.f*std::sin(t*2.2f) : -12.f;
        const float a=degrees*.00872664626f;
        const float sn=std::sin(a),c=std::cos(a);
        int axis=mode==5 ? 0 : (mode==3||mode==7) ? 1 : 2;
        int b=(axis+1)%3,d=(axis+2)%3;
        auto q=pose[head];auto out=local+12*head;
        out[axis]=q[axis]*c+q[3]*sn;
        out[b]=q[b]*c+q[d]*sn;
        out[d]=q[d]*c-q[b]*sn;
        out[3]=q[3]*c-q[axis]*sn;
    }

    bool apply(float* local, int n, const int16_t* indices, int count) {
        if (!local || !indices || n <= 0 || n > 2048 || count <= 0 || count > 4096 ||
            n != slots || count != bones || memcmp(map, indices, size_t(count)*sizeof(int16_t)))
            return false;
        for (int i=0; i<n; ++i) {
            const int width = hold_position[i] ? 7 : 4;
            if (captured && std::find(std::begin(arms),std::end(arms),i)!=std::end(arms) && far_off(local+12*i,pose[i])) apart=true;
            if (!captured) {
                for (int j=0; j<width; ++j)
                    if (!std::isfinite(local[12*i+j])) return false;
                memcpy(pose[i], local+12*i, width*sizeof(float));
            } else {
                memcpy(local+12*i, pose[i], width*sizeof(float));
            }
        }
        captured = true;
        return true;
    }
};
Frame frame;
std::atomic_flag busy = ATOMIC_FLAG_INIT;
std::atomic<uintptr_t> active{0};
uintptr_t actor = 0;  // game thread only
std::atomic<int> mode{0};
std::atomic<float> phase{0.f};
void stop() { active.store(0); mode.store(0); }

bool run(uintptr_t sk)
{
    if (!sk || active.load()!=sk || frame.skeleton!=sk ||
        *reinterpret_cast<uintptr_t*>(sk+0x18)!=frame.part) return false;
    const uintptr_t buf=*reinterpret_cast<uintptr_t*>(sk);
    const int n=*reinterpret_cast<int*>(sk+0x1D8);
    const int count=*reinterpret_cast<int*>(sk+0x1D4);
    if (buf<0x10000 || (buf&15) || n!=frame.slots || count!=frame.bones) return false;
    const auto* map=reinterpret_cast<const int16_t*>(buf+size_t(2*n+1)*48);
    const bool replay=frame.captured;
    if (!frame.apply(reinterpret_cast<float*>(buf),n,map,count)) return false;
    const int motion=mode.load();
    if (motion>=2) frame.animate(reinterpret_cast<float*>(buf),motion,phase.load());
    if (replay || motion>=2)
        reinterpret_cast<void (*)(uintptr_t)>(g_base+S_SKEL_UPDATE.rva)(sk);
    return true;
}
void pose(uintptr_t sk)
{
#ifndef MODMEE_CHARACTER
    model_pose::pose(sk);
#endif
    if (!sk || active.load()!=sk || busy.test_and_set()) return;
    __try {
        if (!run(sk)) stop();
    } __finally { busy.clear(); }
}

// LinkoArts (fork): a held bone's rotation to its parent, read and set; false: nothing is held yet, or no such bone.
bool held_bone(int bone, modmee::straight::Quat& q, bool set)
{
    if (busy.test_and_set()) return false;
    const int slot = active.load() && frame.captured && bone >= 0 && bone < frame.bones ? frame.map[bone] : -1;
    if (slot >= 0 && slot < frame.slots)
        for (int j = 0; j < 4; ++j) set ? void(frame.pose[slot][j] = q[size_t(j)]) : void(q[size_t(j)] = frame.pose[slot][j]);
    busy.clear();
    return slot >= 0;
}
// LinkoArts (fork): the game moved its arms away from the held pose
bool apart()
{
    if (busy.test_and_set()) return false;
    const bool yes = active.load() && frame.apart;
    busy.clear();
    return yes;
}
bool start(uintptr_t preview,int selection=1)
{
    StSkel s;
    uintptr_t part=0;
    if (!preview || !st_open(preview,s) || !site_ok(S_SKEL_UPDATE) ||
        !site_ok(S_BONE_ID_TO_IDX) || !rd(s.obj+0x18,part) || part<0x10000 ||
        !st_hook_install().empty()) return false;
    Frame next;
    next.skeleton=s.obj;
    next.part=part;
    next.slots=s.n;
    next.bones=int(s.count);
    if (!safe_read(s.slot_tab(),next.map,s.count*sizeof(int16_t))) return false;
    for (const char* name : {"skel_head","skel_neck1","skel_neck2","skel_spine3","skel_spine2",
                             "skel_spine1","skel_spine0","skel_spine_root","skel_pelvis","skel_root"}) {
        const int bone=un_bone_idx(s.obj,st_bone_id(name));
        if (bone>=0 && bone<next.bones && next.map[bone]>=0 && next.map[bone]<s.n) {
            next.hold_position[next.map[bone]]=true;
            if(!strcmp(name,"skel_head")) next.head=next.map[bone];
        }
        else if (!strcmp(name,"skel_head")) return false;
    }
    int arm=0;
    for (const char* name : {"skel_l_upperarm","skel_r_upperarm","skel_l_forearm","skel_r_forearm"}) {
        const int bone=un_bone_idx(s.obj,st_bone_id(name));
        next.arms[arm++]=bone>=0 && bone<next.bones && next.map[bone]<s.n ? next.map[bone] : -1;
    }
    if (busy.test_and_set()) return false;
    frame=next;
    actor=preview;
    phase.store(0.f);
    mode.store(selection);
    active.store(s.obj);
    busy.clear();
    st_hook_attach();
    return true;
}
} // namespace editor_pose

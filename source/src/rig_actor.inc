#include "rig_points.inc"
namespace rig {
Skeleton bound;
Last previous;
std::atomic<uintptr_t> active{0};
std::atomic_flag busy=ATOMIC_FLAG_INIT;
std::atomic<unsigned> hits{0},misses{0},remapped{0};
void stop(){active.store(0);}
Ref find(const StSkel& s, const char* name){
    const int i=un_bone_idx(s.obj,st_bone_id(name));
    int16_t slot=-1;
    if(i<0 || i>=int(s.count)) return {};
    if(!rd(s.slot_tab()+size_t(i)*2,slot) || slot<0 || slot>=s.n) return {i,-1};
    return {i,slot};
}
// Also available for native appearances and F5. Missing optional points
// stay missing. No animation writes or model changes are needed for lookup.
struct Landmarks {
    uintptr_t actor=0, skel=0, part=0;
    uint32_t bones=0;
    Ref key[points];
    bool read(uintptr_t who,const StSkel& sk){
        uintptr_t p=0;
        if(!who || !rd(sk.obj+0x18,p) || p<0x10000)return false;
        const bool rebuild=actor!=who || skel!=sk.obj || part!=p || bones!=sk.count;
        for(int i=0;i<points;++i){
            auto& k=key[i];
            if(rebuild || k.bone<0){ k=find(sk,names[i]); continue; }
            int16_t slot=-1;
            k.slot=rd(sk.slot_tab()+size_t(k.bone)*2,slot) && slot>=0 && slot<sk.n ? slot : -1;
        }
        actor=who; skel=sk.obj; part=p; bones=sk.count;
        return true;
    }
    int operator[](Point p)const{return key[p].slot>=0?key[p].bone:-1;}
};
bool bind(const StSkel& sk,Skeleton& s){
    s.skel=sk.obj; s.slots=sk.n; s.bones=int(sk.count);
    uintptr_t mt=0;
    if(!rd(sk.obj+0x18,s.part) || s.part<0x10000 || !rd(s.part+0x30,mt) || mt<0x10000) return false;
    s.rest=mt; s.primary=int(sk.n0);
    for(int i=0;i<points;++i) s.point[i]=find(sk,names[i]);
    for(Point key:{leftWrist,rightWrist,leftProp,rightProp,leftIndex,rightIndex}) if(s.point[key].slot<0)return false;
    // Require the same rest space on the actual body. An unknown rig, an
    // already-native swap or a simplified skeleton never inherits this fit.
    for(Point key:{leftWrist,rightWrist}){
        float p[3];
        const int bi=s.point[key].bone;
        if(bi>=int(sk.n0) || !safe_read(mt+size_t(bi)*64+48,p,12))return false;
        const float side=key==leftWrist ? 1.f : -1.f;
        const float x=s.direction==1 ? -.34917f:-.36883f;
        const float y=s.direction==1 ? .07011f:.05625f;
        const float z=s.direction==1 ? .46959f:.39401f;
        if(!(std::fabs(p[0]-x)<.002f && std::fabs(p[1]-y)<.002f && std::fabs(p[2]-side*z)<.002f))return false;
    }
    for(int i=0;i<count;++i){
        auto& j=s.joint[i]; j=find(sk,offsets[i].name);
        if(j.slot<0 && (offsets[i].name[0]=='m' || offsets[i].name[0]=='b')) continue;
        if(j.slot<0 || j.bone>=int(sk.n0) || j.slot==s.point[leftProp].slot || j.slot==s.point[rightProp].slot)return false;
        for(int k=0;k<i;++k)if(s.joint[k].slot==j.slot)return false;
    }
    return true;
}
bool run(uintptr_t sk){
    if(active.load()!=sk || bound.skel!=sk || *reinterpret_cast<uintptr_t*>(sk+0x18)!=bound.part ||
       *reinterpret_cast<uintptr_t*>(bound.part+0x30)!=bound.rest ||
       *reinterpret_cast<int*>(sk+0x1D0)!=bound.primary || *reinterpret_cast<int*>(sk+0x1D4)!=bound.bones)return false;
    uintptr_t buf=*reinterpret_cast<uintptr_t*>(sk);
    if(buf<0x10000 || (buf&15))return false;
    Skeleton frame=bound;
    frame.slots=*reinterpret_cast<int*>(sk+0x1D8);
    if(frame.slots<=0 || frame.slots>2048)return false;
    const auto* map=reinterpret_cast<const int16_t*>(buf+size_t(2*frame.slots+1)*48);
    if(!refresh(frame,map) || active.load()!=sk || *reinterpret_cast<uintptr_t*>(sk)!=buf ||
       *reinterpret_cast<int*>(sk+0x1D8)!=frame.slots)return false;
    if(!align(frame,reinterpret_cast<float*>(buf+size_t(frame.slots+1)*48),map,previous))return false;
    if(frame.slots!=bound.slots || frame.point[rightWrist].slot!=bound.point[rightWrist].slot ||
       frame.point[leftWrist].slot!=bound.point[leftWrist].slot)++remapped;
    return true;
}
void pose(uintptr_t sk){
    if(!sk || active.load()!=sk || busy.test_and_set())return;
    __try { if(run(sk))++hits;else ++misses; } __finally { busy.clear(); }
}
void tick(){
    static double due=0, report=0;
    static uintptr_t last=0;
    const uint32_t who=g_cc_who;
    const int dir=who==PERSCHAR_JASON ? 1 : who==PERSCHAR_LUCIA ? -1 : 0;
    const uintptr_t actor=player_ptr();
    if(!actor || !dir || g_bs_on || !g_wear_cross || g_pe.on || (g_subj.on && g_subj.cross) ||
       !g_cfg.body_meshes || !g_cc.loaded || g_load_now || g_hl_transition ||
       (g_subj.on ? (!g_cc.open || actor!=cc_doll_ptr() || g_subj.who!=who) :
        (actor!=real_player_ptr() || who!=g_who_played || !who_fresh()))){
        stop(); last=0; return;
    }
    if(actor!=last){stop();due=0;last=actor;}
    if(g_now<due && !(active.load() && misses.load()))return;
    due=g_now+.25;
    StSkel sk;
    if(!st_open(actor,sk) || !site_ok(S_BONE_ID_TO_IDX)) {stop();return;}
    const auto body=story_body::inspect(capture(player_ped()));
    const auto& src=dir>0 ? g_ol.items : g_src_items;
    if(!body.u.h || !contains(src,body.u.h) || (dir>0 ? !ol_on() || g_ol.who!=who :
        !g_cfg.enabled || g_stage!=Stage::Ready) || wd_main_sex(who)!=(dir>0?1:2)){
        stop();return;
    }
    uintptr_t part=0,rest=0;
    if(active.load()==sk.obj && bound.actor==actor && bound.direction==dir && bound.slots==sk.n &&
       bound.bones==int(sk.count) && bound.primary==int(sk.n0) && bound.upper==body.u.h &&
       rd(sk.obj+0x18,part) && part==bound.part && rd(part+0x30,rest) && rest==bound.rest){
        if(g_now<report && !misses.load()) return;
        auto ok=hits.exchange(0),miss=misses.exchange(0);
        logf("rig fit: %u passes (%u remapped), %u skipped",ok,remapped.exchange(0),miss);
        report=g_now+7;
        if(!miss)return;
    }
    stop();
    Skeleton s; s.actor=actor; s.direction=dir; s.upper=body.u.h;
    if(!bind(sk,s)){
        if(g_now>=report){logf("rig fit: unsupported skeleton, upper %08x slots %d, hands unchanged",s.upper,s.slots);report=g_now+10;}
        return;
    }
    if(!st_hook_install().empty() || busy.test_and_set()) return;
    bound=s; previous={}; hits=0; misses=0; remapped=0; active.store(sk.obj); busy.clear();
    st_hook_attach();
    report=g_now+2;
    logf("rig fit: %08x upper %08x, %d to %d, wrist %d/%d prop %d/%d, head %d eyes %d/%d",who,s.upper,
         dir>0?2:1,dir>0?1:2,s.point[leftWrist].slot,s.point[rightWrist].slot,s.point[leftProp].slot,
         s.point[rightProp].slot,s.point[head].slot,s.point[leftEye].slot,s.point[rightEye].slot);
}
} // namespace rig

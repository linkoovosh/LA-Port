// Sample the actual player or their active F5 copy. Read only. A gaze change
// rotates an eye in its socket, so measure its centre in head coordinates.
namespace rigcheck {
struct Sample {
    uintptr_t actor = 0, skeleton = 0;
    uint32_t upper = 0, head = 0, hair = 0;
    StV4 q{}, eyes[2]{};
    double since = 0;
    unsigned count = 0;
    float turn = 0, drift = 0;
};
float dist(const StV4& a, const StV4& b)
{
    const float x=a.x-b.x, y=a.y-b.y, z=a.z-b.z;
    return 1000.f*std::sqrt(x*x+y*y+z*z);
}
void tick()
{
    static double at=0, clothes=0;
    static Sample ref;
    static rig::Landmarks landmarks;
    if (g_now < at) return;
    at=g_now+0.12;
    const auto actor=player_ptr();
    if (g_load_now || !g_cc.loaded || g_hl_transition || g_bs_on || g_pe.on ||
        !actor || (g_subj.on ? actor!=cc_doll_ptr() : (actor!=real_player_ptr() || !who_fresh())) ||
        !site_ok(S_BONE_ID_TO_IDX) || !site_ok(S_SKEL_WORLD_POS) || !site_ok(S_SKEL_WORLD_ROT)) {
        ref={}; landmarks={};
        return;
    }
    StSkel sk;
    if (!st_open(actor,sk) || !landmarks.read(actor,sk)) return;
    auto point=[&](int b,StV4& v) {
        return b>=0 && st_world_pos(sk.obj,b,v) && std::isfinite(v.x+v.y+v.z);
    };
    const int hd=landmarks[rig::head];
    StV4 p{},q{},eye[2]{};
    if (!point(hd,p) || !st_world_rot(sk.obj,hd,q) ||
        !point(landmarks[rig::leftEye],eye[0]) || !point(landmarks[rig::rightEye],eye[1])) return;
    float norm=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
    if (!(norm>.97f && norm<1.03f)) return;
    q={q.x/norm,q.y/norm,q.z/norm,q.w/norm};
    const float inv[4]={-q.x,-q.y,-q.z,q.w};
    for(auto& e:eye) {
        float v[3]={e.x-p.x,e.y-p.y,e.z-p.z},out[3];
        st_qrot(inv,v,out); e={out[0],out[1],out[2],0};
    }
    const bool fresh=ref.actor!=actor || ref.skeleton!=sk.obj;
    if (fresh || g_now>=clothes) {
        const auto outfit=capture(player_ped());
        const auto body=story_body::inspect(outfit);
        uint32_t fp=0, hair=0;
        for(const auto& i:outfit){
            auto sl=story_body::place(i.h);
            if(sl==0x9d283797) fp=i.h;
            if(sl==story_body::hair) hair=i.h;
        }
        clothes=g_now+1.5;
        if(fresh || ref.head!=body.h.h || ref.upper!=body.u.h || ref.hair!=hair){
            ref={}; ref.actor=actor; ref.skeleton=sk.obj; ref.head=body.h.h; ref.upper=body.u.h; ref.hair=hair;
            logf("rig check: %s %08x cross %d upper %08x fp %08x head %08x hair %08x slots %d",
                g_subj.on?"preview":"world",g_cc_who,int(g_wear_cross),ref.upper,fp,ref.head,ref.hair,sk.n);
        }
    }
    if(!ref.count){
        ref.since=g_now; ref.q=q; ref.eyes[0]=eye[0]; ref.eyes[1]=eye[1];
        ref.turn=ref.drift=0;
    }
    ++ref.count;
    float dot=std::fabs(q.x*ref.q.x+q.y*ref.q.y+q.z*ref.q.z+q.w*ref.q.w);
    ref.turn=std::max(ref.turn,114.59156f*std::acos(std::min(dot,1.f)));
    for(int i=0;i<2;++i) ref.drift=std::max(ref.drift,dist(eye[i],ref.eyes[i]));
    if(g_now-ref.since<3) return;
    auto gap=[&](rig::Point a,rig::Point b){
        StV4 pa{},pb{};
        return point(landmarks[a],pa) && point(landmarks[b],pb) ? dist(pa,pb) : -1.f;
    };
    logf("rig motion: %u samples head %.1f deg eye drift %.2f mm spacing %.1f mm. L/R wrist to index %.1f/%.1f prop %.1f/%.1f knuckle %.1f/%.1f mm",
        ref.count,ref.turn,ref.drift,dist(eye[0],eye[1]),
        gap(rig::leftWrist,rig::leftIndex),gap(rig::rightWrist,rig::rightIndex),
        gap(rig::leftWrist,rig::leftProp),gap(rig::rightWrist,rig::rightProp),
        gap(rig::leftKnuckle,rig::leftIndex),gap(rig::rightKnuckle,rig::rightIndex));
    ref.count=0;
}
}

// Mirror local rotations from the active lead into the disposable rendered model only.
// The destination uses the FR1 rig. Always resolve each side by bone ID, since
// FR1 and story LODs can reassign slots independently during one animation.
namespace model_pose {
using modmee::motion::Mapping;
using modmee::motion::Motion;
using modmee::motion::capacity;
struct Link : Mapping {
    int layerKind=-1,depth=1;
    bool add(const StSkel& a,const StSkel& b,const char* name,bool pos=false,float clearance=0,float ease=0,const char* driver=nullptr){
        const auto id=st_bone_id(name);
        int i=un_bone_idx(a.obj,driver?st_bone_id(driver):id),j=un_bone_idx(b.obj,id);
        if(i<0||i>=sc||j<0||j>=dc||count==capacity)return false;
        for(int k=0;k<count;k++)if(joint[k].target==j)return true;
        const int group=modmee::motion::scale_group(name);
        if(layerKind>=0 && layerKind<=5){
            namespace motion=modmee::motion;
            if(group==motion::Arm)ease=.10f;
            if(group==motion::Forearm)ease=.05f;
            if(group==motion::Chest)ease=.06f;
            if(group==motion::Middle)ease=.095f;
            if(!strncmp(name,"skel_",5) && (strstr(name,"spine") || strstr(name,"clavicle") ||
               strstr(name,"upperarm") || strstr(name,"forearm")))pos=true;
        }
        if(garment && ((layerKind>=10 && layerKind<=14) || layerKind==8 || layerKind==9)){
            namespace motion=modmee::motion;
            if(group==motion::Leg || group==motion::Middle)ease=.04f;
            if(group==motion::Calf)ease=.03f;
        }
        if(garment){
            // Fit the first outer piece over the base at full clearance.
            // Every subsequent piece starts from that same moving surface.
            pos=true;
            const float factor=1.f+.48f*(depth-1);
            clearance*=factor;ease*=factor;
        }
        const bool trunk=garment && (!strcmp(name,"skel_root") || !strcmp(name,"skel_pelvis") ||
            !strncmp(name,"skel_spine",10));
        auto& entry=joint[count++];
        entry={i,j,pos,group,clearance,ease,trunk};
        if(garment && !strncmp(name,"skel_",5)){
            namespace motion=modmee::motion;
            if(!strcmp(name,"skel_pelvis"))entry.cloth=motion::Hip;
            else if(!strncmp(name,"skel_spine",10))entry.cloth=motion::Spine;
            else if(strstr(name,"clavicle") || strstr(name,"upperarm") || strstr(name,"forearm") ||
                    strstr(name,"thigh") || strstr(name,"calf"))entry.cloth=motion::Limb;
        }
        return true;
    }
    bool bind(const StSkel& a,const StSkel& b){
        if(!a.obj||!b.obj||a.obj==b.obj||!a.n||!b.n||a.count>4096||b.count>4096)return false;
        src=a.obj;dst=b.obj;sc=int(a.count);dc=int(b.count);count=0;
        if(!rd(a.obj+0x18,sourcePart)||!rd(b.obj+0x18,part)||!part||!sourcePart)return false;
        if(add(a,b,"skel_root",true) && garment)root=joint[0].target;
        if(!add(a,b,"skel_pelvis",true)||!add(a,b,"skel_head")||
           !add(a,b,"skel_l_upperarm")||!add(a,b,"skel_r_upperarm")||
           !add(a,b,"skel_l_thigh")||!add(a,b,"skel_r_thigh"))return false;
        for(auto* name:{"skel_spine_root","skel_spine0","skel_spine1","skel_spine2","skel_spine3",
            "skel_spine4","skel_spine5","skel_neck1","skel_neck2","bm_spine_root","bm_spine0",
            "bm_spine1","bm_spine2","bm_spine3","bm_spine4","bm_spine5","bm_neck1","bm_neck2","bm_head"})
            add(a,b,name);
        for(auto* side:{"l","r"}){
            char name[56]{};
            for(auto* group:{"skel","bm"})for(auto* bone:{"clavicle","upperarm","forearm","hand","thigh","calf","foot","toe0","toe1"}){
                snprintf(name,sizeof name,"%s_%s_%s",group,side,bone);add(a,b,name);
            }
            if(!garment || layerKind>14)for(int i=0;i<5;i++)for(int j=0;j<3;j++){
                snprintf(name,sizeof name,"skel_%s_finger%d%d",side,i,j);
                add(a,b,name);
            }
        }
        if(garment && layerKind<=7){
            const int original=count;
            // A long top can share the trouser belt and thigh helpers.
            // Keep these with the pelvis even while the torso twists.
            for(const auto& bone:CF_BONES)
                if(!strncmp(bone.name,"gm_l01_c_pelvis_",16) ||
                   !strncmp(bone.name,"gm_l01_c_spine0_",16) ||
                   !strncmp(bone.name,"gm_l01_c_spine1_",16) ||
                   !strncmp(bone.name,"gm_l01_l_thigh01_",17) ||
                   !strncmp(bone.name,"gm_l01_r_thigh01_",17))
                    add(a,b,bone.name,true,bone.grp==1?.033f:bone.grp==2?.024f:0.f);
            for(const char* n:{"skel_spine6","skel_neck0","bm_neck0","rb_l_thigh01","rb_r_thigh01",
                "bm_pelvis","bm_pelvisfront","bm_pelvisrear","bm_cleavage","mh_ribupper","mh_ribmid",
                "mh_riblo","mh_sternum","mh_diaphragm","mh_traprearupper"})
                add(a,b,n);
            // Fit the outer garment to the lead's own moving torso, including
            // body edits. No shared vertex buffers or player scales are edited.
            for(const auto& bone:CF_BONES){
                if(!strncmp(bone.name,"gm_u01_",7)){
                    const float gap=bone.grp==0?.045f:bone.grp==4?.021f:bone.grp==1?.036f:bone.grp==2?.025f:.023f;
                    add(a,b,bone.name,true,gap);
                }else if(!strncmp(bone.name,"gm_bra_",7)){
                    add(a,b,bone.name,true,.019f);
                }else if(!strncmp(bone.name,"bm_stomach",10) || !strcmp(bone.name,"bm_l_breast") || !strcmp(bone.name,"bm_r_breast"))
                    add(a,b,bone.name,true,0,bone.name[3]=='s'?.11f:.055f);
            }
            // Sleeves also use the shoulder rolls, elbow and muscle helpers.
            for(const auto* side:{"l","r"}){
                char name[56]{};
                for(const auto* bone:{"acromion","scapula","collarbone"}){
                    snprintf(name,sizeof name,"skel_%s_%s",side,bone);add(a,b,name);
                }
                for(const auto* bone:{"armpit","deltoidmid","deltoidfront","deltoidback","scapula","trapezius",
                        "deltoid","pectoralis","pectoralislo","top_breast","bot_breast","spine4","spine3","spine2","spine1","spine0"}){
                    snprintf(name,sizeof name,"bm_%s_%s",side,bone);add(a,b,name,true,0,.05f);
                }
                for(const auto* bone:{"armpit","humerushead","teres","collarbone","pec","pecupper","latissimus"}){
                    snprintf(name,sizeof name,"mh_%s_%s",side,bone);add(a,b,name);
                }
                for(const auto* ring:{"upperarm01","upperarm02","elbow","forearm01","forearm02"})
                    for(const auto* region:{"o","i","cf","cb"}){
                        snprintf(name,sizeof name,"gm_u01_%s_%s_%s",side,ring,region);
                        const float gap=ring[0]=='u'?.014f:.009f;
                        if(add(a,b,name,true,gap))continue;
                        const int j=un_bone_idx(b.obj,st_bone_id(name));
                        if(j>=0 && j<dc && sleeves.size<int(std::size(sleeves.bone)))
                            sleeves.bone[sleeves.size++]={j,gap*(1.f+.48f*(depth-1))};
                    }
                for(const auto* bone:{"shoulder01","shoulder02","shoulder03","wrist01","wrist02","wrist03"}){
                    snprintf(name,sizeof name,"rb_%s_%s",side,bone);add(a,b,name);
                }
                for(const auto* bone:{"upperarmlo","bicep","bicepdefinition","tricep","deltoiddefinition","brachioradialis"}){
                    snprintf(name,sizeof name,"bm_%s_%s",side,bone);add(a,b,name,true,0,.06f);
                }
                for(const auto* bone:{"bicep","bicepbulge","triceplower","forearmupper","outerelbow","innerelbow","elbowupper","elbowlower","elbowcrease"}){
                    snprintf(name,sizeof name,"mh_%s_%s",side,bone);add(a,b,name);
                }
            }
            // A loose hem uses a separate surface ring. Resolve each
            // side independently. A bare lead need not have that ring.
            for(const auto* ring:{"c_pelvis","c_spine0","c_spine1","l_thigh01","r_thigh01","c_thigh01"})
                for(const auto* side:{"cf","cb","l","r","lb","rb","lf","rf","o"}){
                    const bool thigh=strstr(ring,"thigh")!=nullptr;
                    if(thigh && strcmp(side,"cf") && strcmp(side,"cb") && (ring[0]=='c'||strcmp(side,"o")))continue;
                    if(!thigh && !strcmp(side,"o"))continue;
                    char name[56]{};
                    snprintf(name,sizeof name,"gm_srfl_%s_%s",ring,side);
                    const float gap=thigh?.012f:strstr(ring,"pelvis")?.022f:.030f;
                    // SRFL and U01 use the same parent and axes for
                    // these 32 ring points. An independent cloth pose
                    // on the copy otherwise twists the hem away.
                    char driver[56]{};
                    snprintf(driver,sizeof driver,"gm_u01_%s_%s",ring,side);
                    if(!add(a,b,name,true,gap,0,driver))add(a,b,name,true,gap);
                }
            logf("fabric: upper fit %d matched helpers and %d sleeve points for category %d",count-original,sleeves.size,layerKind);
        }else if(garment && layerKind<=14){
            for(const auto& bone:CF_BONES){
                if(!strncmp(bone.name,"gm_l01_",7))add(a,b,bone.name,true,.010f);
                else if(bone.field>=0 && (strstr(bone.name,"butt")||strstr(bone.name,"stomach")))add(a,b,bone.name,true,0,.04f);
            }
        }
        return count>=16;
    }
};
struct Channel {
// A source callback only reads its own skeleton. Publish a complete pose,
// then release the mailbox before updating the copy. The game can dispatch
// source and copy concurrently. Never wait for another animation job.
std::atomic_flag lock=ATOMIC_FLAG_INIT, rendering=ATOMIC_FLAG_INIT;
std::atomic<uintptr_t> active{0},watch{0};
std::atomic<unsigned> count{0},faults{0},captures{0},repeats{0},fallbacks{0};
std::atomic<unsigned> generation{0};
Motion frame,endpoint;          // accessed only under rendering
unsigned heldFrames=0,halfIntervals=0;
std::atomic<unsigned> interpolated{0};
std::atomic<unsigned> aligned{0};
modmee::motion::Travel travel;     // under lock
unsigned travelGen=~0u;
std::atomic<int> advance{0};
std::atomic<int64_t> validUntil{0};
std::atomic<unsigned> led{0};
modmee::motion::ClothOutput cloth;
std::atomic<uintptr_t> clothOwner{0};
std::atomic<unsigned> clothed{0},clothSeen{0},clothFaults{0};
Motion published;               // accessed only under lock
int64_t clothSampleAt=0;
Link links,callbackLinks;        // script thread, mailbox respectively
unsigned frameGen=0,serial=0,lastSerial=0;
std::atomic<uintptr_t> fittedSource{0};
void stop(){fittedSource.store(0);watch.store(0);active.store(0);++generation;advance.store(0);validUntil.store(0);clothOwner.store(0);}
// Only the current skeleton's own callback reads its matrix. A recycled
// pointer, changed binding or incomplete snapshot leaves the local pose alone.
bool placement(uintptr_t obj,uintptr_t expected,modmee::motion::Placement& out){
    if(expected<0x10000 || (expected&3))return false;
    auto slot=reinterpret_cast<const volatile uintptr_t*>(obj+8);
    if(*slot!=expected)return false;
    std::memcpy(out.m,reinterpret_cast<const void*>(expected),sizeof out.m);
    if(*slot==expected)return true;
    out={};return false;
}
bool captureSource(uintptr_t obj){
    if(!obj||watch.load()!=obj||callbackLinks.src!=obj||active.load()!=callbackLinks.dst||
       *reinterpret_cast<uintptr_t*>(obj+0x18)!=callbackLinks.sourcePart)return false;
    const auto buf=*reinterpret_cast<uintptr_t*>(obj);
    const int n=*reinterpret_cast<int*>(obj+0x1D8);
    const int bones=*reinterpret_cast<int*>(obj+0x1D4);
    if(buf<0x10000||(buf&15)||n<1||n>2048||bones<1||bones>4096||bones!=callbackLinks.sc)return false;
    const auto* map=reinterpret_cast<const int16_t*>(buf+size_t(2*n+1)*48);
    Motion next;
    if(!next.sample(callbackLinks,map,n,reinterpret_cast<const float*>(buf)))return false;
    if(next.rootSample>=0 && callbackLinks.ownerMatrix){
        const auto gen=generation.load();
        if(travelGen!=gen){travel={};travelGen=gen;}
        placement(obj,callbackLinks.ownerMatrix,next.origin);
        next.stride=travel.sample(next.origin,modmee::motion::Stride::millis());
    }
    if(next.garment)clothSampleAt=modmee::motion::Stride::millis();
    published=next;++serial;++captures;
    return true;
}
bool consume(uintptr_t obj){
    const unsigned gen=generation.load();
    if(!obj||active.load()!=obj)return false;
    bool fresh=false,consecutive=false;
    if(!lock.test_and_set()){
        if(published.dst==obj && (gen!=frameGen||serial!=lastSerial)){
            consecutive=gen==frameGen && serial==lastSerial+1 && endpoint.dst==obj;
            endpoint=published;frameGen=gen;lastSerial=serial;fresh=true;
        }
        lock.clear();
    }
    if(!fresh){
        ++repeats;
        if(heldFrames<3)++heldFrames;
        frame=endpoint;
    }else{
        // With a hidden driver, the game sometimes supplies every second
        // pose. Require repeated evidence before adding one frame of delay.
        if(consecutive && heldFrames==1)halfIntervals=std::min(3u,halfIntervals+1);
        else halfIntervals=0;
        heldFrames=0;
        if(halfIntervals>=2 && !endpoint.garment){
            Motion mid;
            if(mid.between(frame,endpoint)){frame=mid;++interpolated;}
            else frame=endpoint;
        }else frame=endpoint;
    }
    return frameGen==gen&&frame.dst==obj&&gen==generation.load()&&active.load()==obj;
}
modmee::motion::Baseline state[4096]{};
unsigned appliedGen=~0u;
bool run(uintptr_t obj){
    if(!obj||obj!=active.load()||obj!=frame.dst||*reinterpret_cast<uintptr_t*>(obj+0x18)!=frame.part)return false;
    auto buf=*reinterpret_cast<uintptr_t*>(obj);
    int n=*reinterpret_cast<int*>(obj+0x1D8);
    int bones=*reinterpret_cast<int*>(obj+0x1D4);
    if(buf<0x10000||(buf&15)||n<=0||n>2048||bones!=frame.dc)return false;
    const auto* map=reinterpret_cast<const int16_t*>(buf+size_t(2*n+1)*48);
    // Only the visual model receives adjustments, after the verified pose.
    // The script thread publishes the rig values as one atomic snapshot.
    if(appliedGen!=frameGen){
        for(auto& s:state)s.slot=-1;
        appliedGen=frameGen;
    }
    if(!frame.apply(reinterpret_cast<float*>(buf),map,n,bones,state))return false;
    if(frame.garment && frame.rootSample>=0 && !heldFrames){
        modmee::motion::Placement copy;
        if(placement(obj,frame.copyMatrix,copy)){
            const auto now=modmee::motion::Stride::millis();
            const bool leading=now<validUntil.load() && frame.stride.offset(frame.origin,advance.load()*.001f,now);
            if(frame.follow(reinterpret_cast<float*>(buf),map,n,copy)){
                ++aligned;if(leading)++led;
            }
        }
    }
    if(!frame.garment && bones<=4096)frame.shape(reinterpret_cast<float*>(buf),map,n,state,modmee::motion::adjustment.load());
    reinterpret_cast<void (*)(uintptr_t)>(g_base+S_SKEL_UPDATE.rva)(obj);
    return true;
}
// The garment source is sampled after the usual body and clothing
// adjustments. Imported models keep the original capture order.
void transfer(uintptr_t obj){
    if(!obj)return;
    if(obj==watch.load()){
        if(lock.test_and_set())return;
        __try {
            __try {captureSource(obj);}
            __except(EXCEPTION_EXECUTE_HANDLER){stop();++faults;}
        } __finally {lock.clear();}
        return;
    }
    if(obj!=active.load()||rendering.test_and_set())return;
    __try {
        __try { if(consume(obj)&&run(obj))++count;else ++faults; }
        __except(EXCEPTION_EXECUTE_HANDLER) {stop();++faults;}
    } __finally {rendering.clear();}
}
void pose(uintptr_t obj){if(obj!=fittedSource.load())transfer(obj);}
void afterFit(uintptr_t obj){if(obj==fittedSource.load())transfer(obj);}
// Existing animation callbacks only. Resolve offsets in the live pose job,
// then consume a fresh pose on a verified outgoing clothing frame.
void observeCloth(uintptr_t job,uintptr_t obj){
    if(!obj || active.load()!=obj || published.dst!=obj || !published.garment ||
       callbackLinks.dst!=obj || watch.load()!=callbackLinks.src ||
       *reinterpret_cast<const uintptr_t*>(obj+0x18)!=published.part)return;
    const auto owner=*reinterpret_cast<const uintptr_t*>(job+0x40);
    const auto map=*reinterpret_cast<const uintptr_t*>(job+0x38);
    const auto work=*reinterpret_cast<const uintptr_t*>(job+0x28);
    if(owner<0x10000 || map<0x10000 || work<0x10000 || (work&15))return;
    cloth.pose(generation.load(),obj,owner,map,work,published,modmee::motion::Stride::millis(),
        [work,map](int bone,size_t bytes){
            const auto* q=hl_frame_q(work,map,bone,bytes);
            return q?uintptr_t(q)-work:~size_t(0);
        });
    ++clothSeen;
    clothOwner.store(owner);
}
void applyCloth(uintptr_t job,uintptr_t owner){
    if(!owner || owner!=clothOwner.load() || active.load()!=published.dst ||
       !watch.load() || watch.load()!=callbackLinks.src || callbackLinks.dst!=published.dst ||
       !*reinterpret_cast<const uint8_t*>(job+0x40))return;
    const auto to=*reinterpret_cast<const uintptr_t*>(job+0x28);
    const auto from=*reinterpret_cast<const uintptr_t*>(job+0x30);
    const auto bytes=*reinterpret_cast<const uint32_t*>(job+0x50);
    const auto now=modmee::motion::Stride::millis();
    if(now<clothSampleAt || now-clothSampleAt>120){cloth={};return;}
    if(cloth.copy(generation.load(),owner,to,from,bytes,published,now))++clothed;
}
void clothEvent(uintptr_t job,uintptr_t id,bool posePass){
    if(clothFaults.load() || lock.test_and_set())return;
    __try{
        __try{
            if(posePass)observeCloth(job,id);
            else applyCloth(job,id);
        }__except(EXCEPTION_EXECUTE_HANDLER){clothOwner.store(0);++clothFaults;}
    }__finally{lock.clear();}
}
unsigned seen=0;
modmee::motion::Lag lag; // script thread only
uint64_t measureAt=0;
void measure(const StSkel& a,const StSkel& b,uint64_t tick){
    if(!links.ownerMatrix || tick<measureAt || !site_ok(S_SKEL_WORLD_POS))return;
    measureAt=tick+120;
    if(lock.test_and_set())return;
    const auto stride=published.stride;
    lock.clear();
    const auto now=modmee::motion::Stride::millis();
    if(!stride.current(now)){
        lag={};advance.store(0);validUntil.store(0);return;
    }
    // Compare the finished pelvis positions once per wardrobe audit.
    // A stale bind or a changed LOD cannot supply a correction.
    const auto id=st_bone_id("skel_pelvis");
    const int i=un_bone_idx(a.obj,id),j=un_bone_idx(b.obj,id);
    StV4 p{},q{};
    int16_t src=-1,dst=-1;
    if(i<0 || j<0 || unsigned(i)>=a.count || unsigned(j)>=b.count ||
       !rd(a.slot_tab()+2*i,src) || !rd(b.slot_tab()+2*j,dst) || src<0 || dst<0 || src>=a.n || dst>=b.n ||
       !st_world_pos(a.obj,i,p) || !st_world_pos(b.obj,j,q)){
        lag={};advance.store(0);validUntil.store(0);return;
    }
    advance.store(lag.observe(stride,p.x-q.x,p.y-q.y,p.z-q.z,now));
    validUntil.store(now+520);
}
uint64_t lastCapture=0;
unsigned audits=0;
uint64_t nextAudit=0;
// Sample the actual world-space alignment after animation and attachment.
// Script thread only. After three samples, limit the checks to one
// reading every five seconds, for a maximum of two minutes per link.
void audit(const StSkel& a,const StSkel& b,uint64_t now){
    if(audits>=(links.ownerMatrix?26u:3u) || now<nextAudit || !site_ok(S_SKEL_WORLD_POS))return;
    ++audits;nextAudit=now+(audits<3?1800:5000);
    std::string result;
    for(const char* name:{"skel_pelvis","skel_spine4","skel_l_upperarm","skel_r_upperarm",
            "bm_stomach","bm_l_breast","gm_u01_c_spine4_cf","gm_u01_c_spine0_cf","gm_u01_l_delt_o",
            "skel_spine0","gm_u01_c_pelvis_cf","gm_u01_c_spine1_cf","gm_l01_c_pelvis_cf","gm_srfl_c_spine1_cf"}){
        const auto id=st_bone_id(name);
        const int i=un_bone_idx(a.obj,!strcmp(name,"gm_srfl_c_spine1_cf")?st_bone_id("gm_u01_c_spine1_cf"):id),j=un_bone_idx(b.obj,id);
        StV4 p{},q{};
        char s[80]{};
        int16_t src=-1,dst=-1;
        if(i>=0 && j>=0 && unsigned(i)<a.count && unsigned(j)<b.count &&
           rd(a.slot_tab()+2*i,src) && rd(b.slot_tab()+2*j,dst) && src>=0 && dst>=0 && src<a.n && dst<b.n &&
           st_world_pos(a.obj,i,p) && st_world_pos(b.obj,j,q) &&
           std::isfinite(p.x+p.y+p.z+q.x+q.y+q.z))
            snprintf(s,sizeof s," %.0f,%.0f,%.0f",1000*(q.x-p.x),1000*(q.y-p.y),1000*(q.z-p.z));
        else snprintf(s,sizeof s," -");
        result+=s;
    }
    logf("fabric: joints mm layer=%d tick=%u poses=%u source=%u aligned=%u held=%u faults=%u%s lead=%d adjusted=%u cloth=%u/%u errors=%u",
         links.layerKind,audits,count.load(),captures.load(),aligned.load(),repeats.load(),faults.load(),result.c_str(),advance.load(),led.load(),
         clothed.load(),clothSeen.load(),clothFaults.load());
}
bool sample(uintptr_t source,uintptr_t model,int layerKind=-1,int depth=1){
    const bool wardrobe=layerKind>=0;
    StSkel a{},b{};
    const bool preview=wardrobe && g_cc.open && g_subj.on && !g_subj.cross && !g_pe.on &&
                       source==g_subj.ptr && g_editor_peds.count(source) && g_editor_peds.count(model);
    if(!source||!model||model==source||model==real_player_ptr()||(!preview && source!=real_player_ptr())||
       !st_open(source,a)||!st_open(model,b)||a.obj==b.obj||a.buf==b.buf)return false;
    uintptr_t s=0,d=0,buf=0;
    if(!rd(a.obj+0x18,s)||!rd(b.obj+0x18,d))return false;

    const bool follow=wardrobe && a.emtx && b.emtx && a.emtx!=b.emtx;
    const uintptr_t ownerMatrix=follow?a.emtx:0,copyMatrix=follow?b.emtx:0;
    if(links.garment!=wardrobe || links.layerKind!=layerKind || links.depth!=depth || links.src!=a.obj||links.dst!=b.obj||links.sourcePart!=s||links.part!=d||
       links.ownerMatrix!=ownerMatrix || links.copyMatrix!=copyMatrix ||
       links.sc!=int(a.count)||links.dc!=int(b.count)){
        stop();
        Link next;
        next.garment=wardrobe;next.layerKind=layerKind;next.depth=depth;
        if(!next.bind(a,b))return false;
        next.ownerMatrix=ownerMatrix;next.copyMatrix=copyMatrix;
        links=next;
        logf("MODEL joints=%d player=%u model=%u",links.count,a.count,b.count);
    }
    // Seed once or if the game suppresses callbacks on a hidden player.
    // Never replace a new animation sample with an older script-tick copy.
    const auto now=GetTickCount64();
    const unsigned before=captures.load();
    const bool bound=active.load()==b.obj&&watch.load()==a.obj;
    if(wardrobe){
        if(!bound){
            audits=0;nextAudit=now+700;measureAt=0;lag={};
            // Reuse only the already registered copy and pose services.
            // A missing service leaves the ordinary skeleton path intact.
            if(hl_jh_find(g_hl_jh[0]) && hl_jh_find(g_hl_jh[1]))hl_jh_ready();
        }
        else {measure(a,b,now);audit(a,b,now);}
    }
    if(bound){
        if(seen!=before){seen=before;lastCapture=now;}
        if(now-lastCapture<120)return true;
    }
    static int16_t map[4096];
    static float local[2048*12];
    int slots=0;
    if(!safe_read(a.slot_tab(),map,size_t(a.count)*2)||!safe_read(a.buf,local,size_t(a.n)*48)||
       !rd(a.obj,buf)||buf!=a.buf||!rd(a.obj+0x1D8,slots)||slots!=a.n)return false;
    Motion next;
    if(!next.sample(links,map,a.n,local))return false;
    if(next.rootSample>=0 && ownerMatrix && !safe_read(ownerMatrix,next.origin.m,sizeof next.origin.m))
        next.origin={};
    if(lock.test_and_set())return active.load()==b.obj;
    if(!bound||before==captures.load()){
        if(!bound){callbackLinks=links;lastCapture=now;seen=before;cloth={};clothSampleAt=0;}
        else ++fallbacks;
        published=next;++serial;
        fittedSource.store(wardrobe?a.obj:0);active.store(b.obj);watch.store(a.obj);
    }
    lock.clear();
    return true;
}
};
Channel body,clothes[WdOuter::limit];
void clothPose(uintptr_t job){
    uintptr_t skel=0;
    for(auto& c:clothes){
        const auto active=c.active.load(std::memory_order_relaxed);
        if(!active)continue;
        if(!skel)skel=*reinterpret_cast<const uintptr_t*>(job+0x30);
        if(active==skel){c.clothEvent(job,skel,true);return;}
    }
}
void clothCopy(uintptr_t job){
    uintptr_t owner=0;
    for(auto& c:clothes){
        const auto id=c.clothOwner.load(std::memory_order_relaxed);
        if(!id)continue;
        if(!owner)owner=*reinterpret_cast<const uintptr_t*>(job+0x58);
        if(owner==id){c.clothEvent(job,owner,false);return;}
    }
}
auto& count=body.count;
auto& faults=body.faults;
auto& interpolated=body.interpolated;
auto& captures=body.captures;
auto& repeats=body.repeats;
auto& fallbacks=body.fallbacks;
void stop(){body.stop();}
bool sample(uintptr_t source,uintptr_t model){return body.sample(source,model);}
void pose(uintptr_t obj){
    body.pose(obj);
    for(auto& c:clothes)if(c.active.load(std::memory_order_relaxed)==obj)c.pose(obj);
}
void afterFit(uintptr_t obj){
    for(auto& c:clothes)if(c.fittedSource.load(std::memory_order_relaxed)==obj)c.afterFit(obj);
}
}

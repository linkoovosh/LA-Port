"""Exercise F5 pose capture and release using two changing skeleton buffers."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "source/src"
editor = (src / "creator.inc").read_text()
hook = (src / "posehook.inc").read_text()
assert hook.index("editor_pose::pose(skel)") < hook.index("fs_pose(skel)")
for section in ("void cc_toggle()\n{", "void cc_shutdown()\n{", "|| relook) {"):
    assert "editor_pose::stop();" in editor.split(section, 1)[1].split("\n}", 1)[0]
assert "editor_pose::start(cc_pose_target())" in editor
target = editor.split("uintptr_t cc_pose_target()\n", 1)[1].split("\n}", 1)[0]
# Replace Windows exception syntax only. No faults are injected into the replay.
source = (src / "editor_pose.inc").read_text().replace("__try {", "{").replace("__finally {", "{")
code = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
struct {bool open=true;} g_cc;
struct {bool on=false;} g_pe;
struct {bool want=true; int h=5;} g_doll;
struct {bool on=true; uintptr_t ptr=12; int h=5,who=1;} g_subj;
int g_cc_who=1;
bool g_load_screen=false;
uintptr_t real=11;
bool cc_doll_unseen(){return false;}
bool same_h(int a,int b){return a==b;}
uintptr_t cc_doll_ptr(){return 12;}
uintptr_t real_player_ptr(){return real;}
bool gt_ped_live(uintptr_t p){return p==12;} int entity_guid(uintptr_t p){return p==12?5:0;}
uintptr_t cc_pose_target()
''' + target + r'''
}
struct alignas(16) Buffer {
    float local[3][12]{};
    float world[4][12]{};
    int16_t map[3]{0,1,2};
} a,b;
struct Fake {
    uintptr_t buf=uintptr_t(&a);
    char pad[0x18-sizeof(uintptr_t)]{};
    uintptr_t part=0x20000;
    char more[0x1d4-0x20]{};
    int count=3,n=3;
} sk;
static_assert(offsetof(Fake,count)==0x1d4);
int updates=0;
void update(uintptr_t){++updates;}
struct StSkel {
    uintptr_t obj=uintptr_t(&sk);
    int n=3,count=3;
    uintptr_t slot_tab(){return sk.buf+7*48;}
};
bool st_open(uintptr_t p,StSkel&){return p==12;}
struct Site { uintptr_t rva; } S_SKEL_UPDATE{uintptr_t(update)}, S_BONE_ID_TO_IDX{};
uintptr_t g_base=0;
bool site_ok(Site){return true;}
bool rd(uintptr_t a,uintptr_t& p){memcpy(&p,(void*)a,sizeof p);return true;}
bool safe_read(uintptr_t a,void* dest,size_t n){memcpy(dest,(void*)a,n);return true;}
std::string st_hook_install(){return {};}
void st_hook_attach(){}
int st_bone_id(const char* s){return !strcmp(s,"skel_head")?1:!strcmp(s,"skel_root")?0:-1;}
int un_bone_idx(uintptr_t,int id){return id;}
namespace model_pose {
    uintptr_t seen=0;
    void pose(uintptr_t skel){seen=skel;}
}
''' + source + r'''
int main(){
    using namespace editor_pose;
    real=12;assert(!cc_pose_target());real=11;
    g_cc.open=false;assert(!cc_pose_target());g_cc.open=true;
    g_load_screen=true;assert(!cc_pose_target());g_load_screen=false;
    g_subj.h=6;assert(!cc_pose_target());g_subj.h=5;
    g_cc_who=2;assert(!cc_pose_target());g_cc_who=1;
    assert(!start(0) && start(cc_pose_target()));
    const auto s=uintptr_t(&sk);
    a.local[1][3]=1; a.local[1][5]=0.25f;
    pose(s+1);assert(!frame.captured && model_pose::seen==s+1);
    pose(s);assert(frame.captured && !updates);
    for(int i=1;i<=120;++i){
        auto& next = i%2 ? b : a;
        sk.buf=uintptr_t(&next);
        next.local[1][3]=.8f; next.local[1][5]=.7f;
        next.local[2][4]=float(i);next.local[1][8]=2.0f;
        pose(s);
        assert(updates==i && next.local[1][3]==1 && next.local[1][5]==.25f);
        assert(next.local[2][4]==float(i) && next.local[1][8]==2.0f);
    }
    for(int m=2;m<=7;++m){
        a.local[1][0]=a.local[1][1]=a.local[1][2]=0; a.local[1][3]=1;
        assert(start(12,m));phase=.5f;pose(s);
        float w=a.local[1][3];assert(w<1.f&&w>.96f);
        for(int k=0;k<500;++k){pose(s);assert(a.local[1][3]==w);}
        assert(a.local[1][5]==.25f && a.local[1][8]==2.f);
    }
    assert(updates==120+6*501);
    const int finished=updates;
    a.map[1]=2;a.local[1][3]=.4f;pose(s);
    assert(!active && a.local[1][3]==.4f && updates==finished);
    a.map[1]=1;assert(start(12));pose(s);
    sk.part+=8;pose(s);assert(!active);
    assert(start(12));pose(s);stop();a.local[1][3]=.6f;pose(s);
    assert(!active && a.local[1][3]==.6f && updates==finished);
    puts("PASS preview identity, 120 poses across buffers, live face translation/scale, remap and release");
}
'''
with tempfile.TemporaryDirectory() as td:
    path = Path(td) / "pose.cpp"
    path.write_text(code)
    exe = Path(td) / "pose"
    subprocess.run(["clang++","-include","cstddef","-std=c++20","-O1","-fsanitize=address,undefined",path,"-o",exe],check=True)
    subprocess.run([exe],cwd=td,check=True)

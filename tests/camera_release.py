"""Replay the editor's real camera callback and action requests on simulated frames.

The platform supplies the clock, control requests and frame buffers. There is
no OS input injection, controller polling, game process or renderer involved.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
creator = (root / "source/src/creator.inc").read_text()


def block(start, end="\n}"):
    a = creator.index(start)
    b = creator.index(end, a) + len(end)
    return creator[a:b] + "\n"


assert "cc_cam_close();" in block("void cc_toggle()\n")
assert "cc_cam_close();" in (root / "source/src/characters/model_editor.inc").read_text()

production = "".join([
    block("namespace cpad {", "}  // namespace cpad"),
    block("struct CvShared {", "} g_cv;"),
    block("struct CvLamps {", "} g_cvl;"),
    block("struct CvRack {", "} g_cvr;"),
    block("void cv_frame_cb(uintptr_t F)\n"),
    block("void cc_cam_close()\n"),
    block("void cc_pad_release()  //"),
    block("constexpr uint32_t cc_input_hash(const char* name)\n"),
    block("void cc_pad_closing(uint32_t buttons)\n"),
    block("void cc_menu_controls()\n"),
])

harness = r"""
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "core/ease.hpp"

using ULONGLONG = uint64_t;
uint64_t clock_ms = 0;
uint64_t GetTickCount64() {return clock_ms;}
void InterlockedIncrement(int* a) {++*a;}
void InterlockedExchange(int* a, int value) {*a=value;}
struct Page { int menu_open=0,heartbeat=0; uint32_t buttons=0; };
struct Pad {
    Page* page=nullptr;
    bool held=false;
    uint32_t was=0,closing=0;
    uint64_t closing_until=0;
    std::atomic<uint32_t> xb{0};
} g_cpad;
struct {bool open=false;} g_cc;
struct {bool pad=true,pad_lock=true,smooth_motion=true;} g_cfg;
double cv_since_last() {return .009;}  // (tests/smooth_motion.py has its clock)
bool g_import_panel=false;
void logf(const char*, ...) {}
namespace vise {
struct NativeCall {
    int group=-1;
    uint32_t action=0;
    bool related=false;
    void push_i32(int i){group=i;}
    void push_u32(uint32_t i){action=i;}
    void push_bool(bool v){related=v;}
};
}
std::vector<vise::NativeCall> requests;
bool call(uint64_t, vise::NativeCall c){requests.push_back(c);return true;}
struct CvWhy {} g_cvw;
struct CvTicks {} g_cvt;
struct CvFrames {} g_cvf;
struct CcCam {bool held=false;} g_ccam;
struct {bool want=false;} g_doll;
int g_ccam_show=0, lights=0;
uintptr_t g_base=0;
struct {uintptr_t rva=0;} S_LOCK_ENTER,S_LOCK_LEAVE;
bool cvl_game_thread(){return true;}
bool cvl_draw(...){++lights;return true;}
// phone_cam.inc (#38) gets the picture whenever the editor's own view is off; it is tested in tests/phone_cam.py.
unsigned pc_calls=0;
void pc_frame(uintptr_t){++pc_calls;}
"""

scenario = r"""
bool blocked(uint32_t name){
    for(const auto& r:requests)if(r.action==name)return true;
    return false;
}
void replay(bool imported, bool trainer, uint32_t gesture, bool stuck) {
    Page page{};
    g_cpad.page=trainer?&page:nullptr;
    g_cpad.xb=page.buttons=g_cpad.was=gesture;
    g_cc.open=!imported;
    g_import_panel=imported;
    g_ccam.held=g_doll.want=true;
    g_cv.on=1;
    g_cvl.key=1.f;
    g_cvl.fn=1;
    g_cvl.lock=1;
    const auto start=g_cv.frames.load();
    std::array<float,44> frame{};
    auto initial=frame;
    requests.clear();
    lights=0;
    cc_menu_controls();
    const unsigned pc_before=pc_calls;
    cv_frame_cb(uintptr_t(frame.data()));
    assert(pc_calls==pc_before);  // the editor's view: the phone's code is not asked
    // Positive controls: a permanently inactive editor must fail too.
    assert(blocked(cc_input_hash("input_look_lr"))&&blocked(cc_input_hash("input_look_ud")));
    assert(page.menu_open==trainer && g_cpad.held==trainer);
    assert(frame!=initial && g_cv.frames==start+1 && lights==2);
    cc_pad_closing(gesture);
    cc_cam_close();
    g_cc.open=g_import_panel=false;
    assert(!g_cv.on && !g_ccam.held && !g_doll.want && !g_cvl.key);
    const auto closed=clock_ms;
    for(unsigned i=0;i<729;++i) {
        if(i==2 && !stuck)g_cpad.xb=page.buttons=0;
        requests.clear();
        cc_menu_controls();
        assert(!g_cpad.held && !page.menu_open && page.heartbeat==int(trainer));
        const bool suppress=gesture && (i<2 || stuck) && clock_ms-closed<500;
        assert(requests.empty()==!suppress);
        for(const auto& r:requests)assert(!r.related);
        for(auto key:{"input_look_lr","input_look_ud","input_move_lr","input_move_ud",
                      "input_next_camera","input_next_camera_alt","input_look_behind","input_aim"})
            assert(!blocked(cc_input_hash(key)));
        // Vary the supplied camera, lens and position every frame.
        for(unsigned j=0;j<frame.size();++j)frame[j]=std::sin(.07f*i+.3f*j);
        const auto expected=frame;
        cv_frame_cb(uintptr_t(frame.data()));
        assert(!std::memcmp(frame.data(),expected.data(),sizeof(frame)));
        assert(pc_calls==pc_before+i+1);  // closed: every picture goes to the phone's code (which leaves it alone here)
        assert(g_cv.frames==start+1 && lights==2);
        clock_ms+=9;
    }
    g_cpad.page=nullptr;
}
int main(){
    for(bool imported:{false,true})for(bool trainer:{false,true})
        for(auto gesture:{0u,cpad::B,cpad::RB|cpad::RIGHT})
            for(bool stuck:{false,true})replay(imported,trainer,gesture,stuck);
    puts("PASS 24 camera and input transitions, 17496 unchanged frames, trainer release, held and disconnected controls");
}
"""
with tempfile.TemporaryDirectory() as temp:
    out = Path(temp) / "camera"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", f"-I{root / 'source/src'}", "-x", "c++", "-", "-o", str(out)],
                   input=harness + production + scenario, text=True, check=True)
    subprocess.run([out], check=True)

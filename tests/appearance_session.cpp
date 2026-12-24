// Run the production transitions and face adapter with value-only game doubles.
#include <cassert>
#include <cstring>
#include <vector>
#include <cstdio>
#include "import_switch.hpp"

using Words = std::vector<uint64_t>;
struct FmHead {
    uintptr_t at = 600;
    uint32_t n = 2;
    Words orig{1,2}, cur{3,4};
    bool mine = false;
};
static uintptr_t actor=1, worn=600;
static uint32_t g_who_played=11, g_load_over_gen=0;
static struct { bool on; uint32_t who; double since; } g_subj{true,11,1};
static Words live;
static int writes=0, submits=0;
static bool writable=true, ready=true, ignored=false;
uintptr_t player_ptr(){return actor;}
uintptr_t fm_ped_head(uintptr_t a){return actor==a ? worn : 0;}
bool fm_holds(const FmHead& h,const Words& words){
    return h.at==600 && h.n==words.size() && live==words;
}
bool fm_read(uintptr_t at,void* out,size_t n){
    if(at!=600+0x80 || live.size()*8!=n)return false;
    std::memcpy(out,live.data(),n);
    return true;
}
bool fm_write(uintptr_t at,const uint8_t* data,size_t n){
    assert(at==600+0x80 && n==live.size()*8);
    if(!writable)return false;
    if(ignored)return true;
    ++writes;
    std::memcpy(live.data(),data,n);
    return true;
}
bool fm_present(const FmHead& h,const Words& w){
    if(!fm_holds(h,w) || !ready)return false;
    ++submits;
    return true;
}
#include "face_backend_1021.inc"

int main(){
    using namespace appearance;
    using Result=FaceBackend1021::Result;
    ViewSession view;
    auto first = FaceBackend1021::current();
    auto a=view.observe(first,false);
    assert(view.observe(first,false)==a && view.observe(first,true)!=a);
    assert(view.observe(first,false)!=a);
    for (int i=0; i<7; ++i) {
        FmHead h;
        live=h.orig;
        worn=h.at;
        const FaceBackend1021 backend(h);
        const auto original=view.observe(backend.owner,false);
        if(i==0)++actor;
        if(i==1)++g_load_over_gen;
        if(i==2)++g_subj.since;
        if(i==3)++g_subj.who;
        if(i==4)g_subj.on=false;
        if(i==5)++worn;
        if(i==6)++live[0];
        if(i<5)assert(view.observe(FaceBackend1021::current(),false)!=original);
        if(i<6) {
            Words untouched{42,43};
            assert(!backend.read(h,untouched) && untouched==Words({42,43}));
        }
        assert(backend.write(h,h.cur)==Result::Stale);
        assert(!backend.submit(h,h.orig));
        assert(!writes && !submits);
    }
    FmHead h;
    live=h.orig;
    FaceBackend1021 backend(h);
    Words out(2);
    assert(backend.read(h,out) && out==h.orig);
    assert(backend.write(h,Words{1})==Result::Stale);
    writable=false;
    assert(backend.write(h,h.cur)==Result::Fault && live==h.orig);
    writable=true;
    ignored=true;
    assert(backend.write(h,h.cur)==Result::Stale && live==h.orig);
    ignored=false;
    assert(backend.write(h,h.cur)==Result::Written && live==h.cur);
    h.mine=true;
    ready=false;
    assert(!backend.submit(h,h.cur));
    ready=true;
    assert(backend.submit(h,h.cur) && writes==1 && submits==1);
    ++actor;
    assert(!backend.submit(h,h.cur));
    ++live[0];
    assert(!FaceBackend1021::release(h));
    live=h.cur;
    assert(FaceBackend1021::release(h) && live==h.orig && writes==2 && submits==2);
    assert(!FaceBackend1021::release(h));
    puts("PASS face stream ownership, 7 stale contexts, fault, retry, release and exact readback");

    ImportSwitch sw;
    ImportSwitch::Target target{3,11,1,{2,50}};
    uint64_t last=0;
    for(int i=0;i<1000;++i){
        using Mode=ImportSwitch::Mode;
        const Mode mode=i%2?Mode::Model:Mode::SeparateBody;
        assert(sw.arm(target,mode) && sw.pending() && sw.sequence()>last);
        assert(!sw.arm(target,mode==Mode::Model?Mode::SeparateBody:Mode::Model));
        assert(sw.mode()==mode);
        last=sw.sequence();
        assert(!sw.arm(target) && !sw.accepts(target));
        auto changed=target;
        switch(i%5){
        case 0: ++changed.actor; break;
        case 1: ++changed.character; break;
        case 2: ++changed.load; break;
        case 3: ++changed.slot.index; break;
        case 4: ++changed.slot.kit; break;
        }
        assert(!sw.start(changed));
        if(i%2){
            assert(sw.start(target) && sw.running() && sw.accepts(target));
            assert(!sw.accepts(changed) && !sw.start(target));
            sw.cancel();
            assert(sw.draining() && !sw.accepts(target) && !sw.arm(target));
            sw.finish();
        } else sw.cancel();
        assert(!sw.busy() && !sw.accepts(target));
    }
    assert(!sw.arm({0,11,0,{0,1}}) && !sw.arm({1,11,0,{8,1}}));
    puts("PASS 1000 import cycles including wait, handoff, cancel, drain and re-arm");
}

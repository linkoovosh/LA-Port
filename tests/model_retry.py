"""Replay interrupted previews with the production eligibility and cleanup gates."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "source/src"
trial = (src / "characters/single.inc").read_text()
module = (src / "characters/module.inc").read_text()


def part(start, end):
    index = trial.index(start)
    return trial[index:trial.index(end, index)]


def host(start, end):
    index = module.index(start)
    return module[index:module.index(end, index)]


test = r"""
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include "core/model_list.hpp"
enum {start,upload,waiting,dressing,settling,showing,drain,held};
struct Flag{bool set=false;bool load(){return set;}};
struct Kit {unsigned kit=22;} chosen,other;
namespace mg {struct {bool pending=true;} receipt;Kit* selected=&chosen;bool valid=true;bool check32(){return valid;}}
namespace stream10 {
    bool isolated=true,installed=false,mapping=false,watching=false,prepared=true;
    Flag active;
    uintptr_t mesh[3]{21,22,23};int count=3;
    int sample(bool){return count;}bool prepared12(){return prepared;}
}
namespace at {
    bool installed=false,clean=true;
    Flag busy,enabled,unknownExposure;
    struct {int ped=7,player=8;uintptr_t dh=9;bool asset=false;} target;
    struct RetiredKit{unsigned kit;uintptr_t* meshes;uintptr_t handler;};
    int surveys=0;
    bool survey(int p,const RetiredKit* g){
        ++surveys;assert(p==8&&g->kit==22&&g->meshes==stream10::mesh&&g->handler==9);return clean;
    }
}
struct Trial {
    bool waitingAssets=false,initial=true,uncertain=false,marked=false,aborted12=false;
    bool gone=true,same=true,returned=true,stock=true,load=false,clear=true,collection=false;
    bool callbacks=true,cam=true,saves=true,allowed=true,quietWorld=true,stable=true,canReplay=false;
    bool retryCandidate=false,auditPending=false;
    uint64_t nextAudit=0,checkedAt=0;
    int phase=settling,actor=7,player=8,coll=0,problem=0,resident=3,g_bs_sv=0,g_bs_sq=0;
    Kit* arm=&chosen;
    struct {bool active=false;}job;
    struct {bool on=false;bool valid(){return on;}}copy;
    struct {bool erased=true;int h=42,actor=7,player=8;unsigned kit=22;uintptr_t dh=9;
            struct {bool present=false;bool live(int){return present;}}birth;}life;
    struct {void clear(){}}others;
    bool noEntity(int){return gone;}bool worldSame(){return same;}bool donor(bool){return stock;}
    bool noLoan(){return returned;}bool in_load(){return load;}bool saveClear(){return clear;}
    bool coll_valid(int){return collection;}bool crowd(bool first){return first||stable;}
    void logf(const char*,...){}
    void finish(const char* why){bool success=false;
        /*ELIGIBLE*/
    }
    /*PARK*/
    /*CLEAN*/
    void audit(uint64_t ms){
        /*AUDIT*/
    }
};
struct Host {
    Trial trial;
    bool started=true,approved=true,aborting=true,delivered=false,g_log=true,reuse=false;
    int retryNotice=0;
    void logf(const char*,...){}
    int ready(){
        /*READY*/
    }
    int release(){
        /*WAIT*/
        return 0;
    }
    int request(unsigned idle){
        unsigned expectedInput=0;
        /*REARM*/
        return expectedInput==idle?1:-2;
    }
};
int main(){
    using namespace modmee::models;
    for(int phase:{start,upload,waiting,dressing,settling,showing}){
        for(auto reason:{"session","save guard","crowd changed","readback","ownership","preload mismatch","handoff","not stable"}){
            Trial t;t.phase=phase;t.finish(reason);
            assert(t.retryCandidate==((phase==settling||phase==showing)&&
                   (!strcmp(reason,"session")||!strcmp(reason,"save guard")||!strcmp(reason,"crowd changed"))));
        }
    }
    Trial t;t.finish("crowd changed");assert(t.problem==SceneChanged);
    auto reject=[&](){
        Trial u=t;u.audit(100);u.audit(400);assert(!u.canReplay&&!u.checkedAt);
    };
    for(auto b:{&t.initial,&t.uncertain,&t.gone,&t.life.erased,&t.life.birth.present,&t.callbacks,&t.cam,
                &t.saves,&t.allowed,&t.quietWorld,&t.same,&t.returned,&t.stock,&t.job.active,&t.collection,
                &t.marked,&t.copy.on,&t.waitingAssets,&stream10::isolated,&stream10::active.set,
                &stream10::installed,&stream10::mapping,&stream10::watching,&stream10::prepared,&at::busy.set,
                &at::installed,&at::enabled.set,&at::unknownExposure.set,&mg::receipt.pending,&mg::valid,&at::clean,
                &t.load,&t.clear}){
        *b=!*b;reject();*b=!*b;
    }
    stream10::count=2;reject();stream10::count=3;
    mg::selected=&other;reject();mg::selected=&chosen;
    t.arm=nullptr;reject();t.arm=&chosen;
    at::target.ped++;reject();at::target.ped--;
    at::target.player++;reject();at::target.player--;
    at::target.dh=0;reject();at::target.dh=9;
    t.actor=0;reject();t.actor=7;
    t.life.kit++;reject();t.life.kit--;
    t.life.actor++;reject();t.life.actor--;
    t.life.player++;reject();t.life.player--;
    auto savedTarget=at::target;
    at::target={0,0,0,false};
    for(int phase:{waiting,dressing}){
        Trial u;u.phase=phase;u.finish("save guard");
        assert(u.retryCandidate);u.audit(100);u.audit(420);assert(u.canReplay);
    }
    at::target.asset=true;reject();at::target=savedTarget;
    for(int n=0;n<1000;n++){
        Trial u;u.aborted12=n%2;u.finish(n%2?"session":"crowd changed");
        assert(u.problem==(n%2?Save:SceneChanged));
        at::surveys=0;u.audit(100);u.audit(399);assert(!u.canReplay&&at::surveys==1);
        u.stable=false;u.audit(400);assert(!u.canReplay&&!u.checkedAt);
        u.stable=true;u.audit(600);assert(!u.canReplay);u.audit(900);
        assert(u.canReplay&&u.phase==held&&!u.aborted12&&at::surveys==4);
    }
    for(auto flag:{&t.life.erased,&t.initial,&t.retryCandidate,&t.uncertain,&t.job.active,&t.marked,
                   &t.copy.on,&t.collection,&t.returned,&t.waitingAssets,&stream10::isolated,
                   &stream10::active.set,&stream10::installed,&stream10::mapping,&stream10::watching,
                   &at::installed,&at::busy.set,&at::enabled.set,&at::unknownExposure.set,&mg::receipt.pending}){
        *flag=!*flag;assert(!t.parkAudit(true,true)&&!t.auditPending);*flag=!*flag;
    }
    assert(!t.parkAudit(false,true)&&!t.parkAudit(true,false));
    t.phase=drain;t.checkedAt=100;t.nextAudit=200;t.saves=false;
    assert(t.parkAudit(true,true)&&t.auditPending&&!t.canReplay&&!t.checkedAt&&!t.nextAudit);
    Host h;h.trial=t;
    assert(h.ready()==-4&&h.release()==-3&&h.retryNotice==CheckingReturn&&h.ready()==0);
    assert(h.request(0)==-4&&h.trial.auditPending);
    h.trial.phase=held;assert(h.ready()==-6&&h.request(5)==-6&&h.trial.auditPending);
    h.trial.phase=drain;assert(h.request(5)==1&&h.ready()==-4&&!h.trial.auditPending);
    assert(h.trial.phase==drain&&h.trial.actor==7&&h.trial.life.erased&&h.trial.arm==&chosen);
    h.trial.audit(20000);assert(!h.trial.canReplay&&!h.trial.checkedAt);
    h.trial.saves=true;h.trial.audit(20500);assert(!h.trial.canReplay&&h.trial.phase==drain);
    h.trial.audit(20800);assert(h.trial.canReplay&&h.trial.phase==held);
    puts("PASS delayed cleanup preserves identities and rechecks twice after a long save");
    puts("PASS 1000 save and changed-crowd retries, two fresh audits, readback and live resource refusals");
}
"""
test = test.replace("/*ELIGIBLE*/", part("if(!success){\n            using namespace modmee::models;", 'logf("photo stop'))
test = test.replace("/*PARK*/", part("uintptr_t retiredHandler(", "void cleanup(uint64_t"))
test = test.replace("/*CLEAN*/", part("bool retryClean(", "bool begin(uint32_t"))
test = test.replace("/*AUDIT*/", part("if(retryCandidate){", 'hold("retaining private'))
test = test.replace("/*READY*/", host("if(!g_log)return -2;", "\n}"))
test = test.replace("/*WAIT*/", host("if(trial.phase==drain&&trial.auditPending)", "if(trial.phase==drain&&!trial.initial"))
test = test.replace("/*REARM*/", host("if(approved||started||!idle)", 'logf("PLAY21 armed'))
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / "retry"
    subprocess.run(["clang++", "-std=c++20", "-I", src, "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", "-x", "c++", "-", "-o", exe], input=test.encode(), check=True)
    subprocess.run([exe], check=True)

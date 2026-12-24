#include<cstdio>
#include<initializer_list>
#include<cstring>
#include<cassert>
#include<cstdint>
struct Bit{bool b=false;bool load(){return b;}};
bool gone=true,camera=true,drain=true,ok=true,ready=true,valid=true,world=true,stock=true,others=true;
bool worldSame(){return world;} bool donor(bool){return stock;} bool crowd(bool){return others;}
bool noEntity(int){return gone;} bool cameraGone(){return camera;}bool coll_valid(int){return !valid;}
struct Ref{bool pending=true;};
namespace mg {Ref receipt;int selected=1,leg11=0;bool shared=false;bool item_ok(bool){return ok;}bool check32(){return ok;}}
namespace at {Bit busy,enabled;bool installed=false;struct {int ped=9;}target;bool drained(){return drain;}void stop(){}}
namespace stream10 {bool isolated=true;Bit active;bool off(){return !active.b;}int sample(bool){return ready?3:2;}bool published13(){return ok;}int order14[]{3},atlasKey=1;}
struct Life{bool erased=true;int h=2;struct {bool on=false;bool live(int){return on;}}birth;};
enum {showing,held,draining,start};
struct Trial {bool initial=false,uncertain=false;int phase=held;bool canReplay=true,marked=false,parked=true;int arm=1;struct {bool on=false;bool valid(){return on;}}copy;struct {bool active=false;}job;
int coll=0,actor=9;bool returned=true;bool noLoan(){return returned;}Life life;};
bool viewer=false,beforeEquip=false,interrupted=true,aborted12=false,uncertain=false,initial=true,callbacks=true,cam=true,saves=true,allowed=true,quietWorld=true;
bool unequipped();
int actor=9,arm=1;
Life life; Trial trial;
namespace ai{struct List{bool empty(){return true;}}g_items;}
namespace stream10 {bool mapping=false,watching=false,installed=false;}
namespace labtrial::row {enum {R_IDLE,R_STUCK};int st=R_IDLE;}
bool aborting=true,reuse=true,waitingAssets=false;
bool resume(){return (/*RESUME*/;}
bool park(){
 auto& marked=trial.marked;auto& copy=trial.copy;auto& job=trial.job;auto& coll=trial.coll;
 auto noLoan=[](){return trial.noLoan();};
 return (/*PARK*/;}
bool early(){return (/*EARLY*/;}
bool pausedAtStart=false;
void pauseStart(int phase,bool success,bool initial,bool uncertain,const char* why){
    pausedAtStart=false;
    /*PAUSE*/
}
bool keep(){return (/*KEEP*/;}
bool unequipped(){return (/*UNEQUIPPED*/;}
bool retry(){return (/*RETRY*/;}
bool qualify(int phase,bool observed,bool success,const char* why){/*STOP*/return interrupted;}
struct Demo{
 bool announced=false,fail=false,done=false;
 int view=0,frame=0,lightPairs=0,pic=0,lights=0,confirmed=0;
 uint64_t viewAt=0;const char* angle[2]={"near","eyes"};
 void finish(uint64_t,bool,const char*){fail=true;}void cameraOff(){done=true;}
 int frames(){return pic;}bool aim(int,int){return true;}bool light14(){if(pic!=lights){lights=pic;++lightPairs;}return true;}
 void logf(const char* label,...){if(!strncmp(label,"MATERIAL",8))++confirmed;}
 void tick(uint64_t ms){
         /*FRAMES*/
 }
};
int main(){
 int n=0;
 beforeEquip=true;assert(!unequipped());at::target.ped=0;assert(unequipped());
 for(auto flag:{&beforeEquip,&uncertain,&initial,&life.erased,&life.birth.on,&gone,&callbacks,&cam,&saves,&allowed,&quietWorld,&world,&stock,&others,&stream10::isolated,&stream10::active.b,&at::busy.b,&at::installed,&at::enabled.b,&mg::receipt.pending,&ok,&ready}){
   *flag=!*flag;assert(!unequipped());*flag=!*flag;
 }
 beforeEquip=false;at::target.ped=9;
 {
    waitingAssets=true;stream10::isolated=false;ready=false;
    actor=trial.actor=0;
    for(int i=0;i<1000;i++)assert(park()&&resume());
    for(auto b:{&trial.marked,&trial.copy.on,&trial.job.active,&trial.returned,&valid,&waitingAssets,
                &stream10::isolated,&stream10::active.b,&mg::receipt.pending}){
        *b=!*b;assert(!park()&&!resume());*b=!*b;
    }
    for(auto b:{&uncertain,&cam,&callbacks,&quietWorld,&saves,&allowed,&stock,&world,&others,&ok,&at::installed,&at::enabled.b}){
        *b=!*b;assert(!park());*b=!*b;
    }
    mg::selected=2;assert(!park()&&!resume());mg::selected=1;
    actor=trial.actor=9;waitingAssets=false;stream10::isolated=true;ready=true;
    puts("PASS 1000 incomplete mesh retries and rejection of changed ownership or live resources");
 }
 {auto original=trial;
  trial.phase=start;trial.actor=0;assert(early());
  for(auto why:{"session","save guard","preflight"}){
    aborting=false;
    pauseStart(start,false,false,false,why);assert(pausedAtStart&&early());
    pauseStart(start,false,true,false,why);assert(!pausedAtStart);
    pauseStart(start,false,false,true,why);assert(!pausedAtStart);
    pauseStart(showing,false,false,false,why);assert(!pausedAtStart);
  }
  pauseStart(start,false,false,false,"preflight cleanup");assert(!pausedAtStart);
  mg::shared=true;
  pauseStart(start,false,false,false,"preflight");assert(!pausedAtStart && !early());
  mg::shared=false;
  labtrial::row::st=labtrial::row::R_STUCK;assert(!early());
  labtrial::row::st=labtrial::row::R_IDLE;
  for(auto b:{&trial.initial,&trial.uncertain,&trial.marked,&trial.copy.on,&trial.job.active,
              &stream10::mapping,&stream10::watching,&stream10::active.b,&stream10::installed,&at::installed,&mg::shared}){
      *b=true;assert(!early());*b=false;
  }
  for(auto b:{&aborting,&trial.returned,&camera,&drain,&valid,&reuse}){
      *b=false;assert(!early());*b=true;
  }
  trial=original;assert(!early());}

 assert(qualify(showing,true,false,"session"));++n;
 assert(!qualify(showing,true,false,"world"));++n;
 assert(!qualify(showing,false,false,"session"));++n;
 assert(!qualify(draining,true,false,"session"));++n;
 assert(!qualify(showing,true,true,"session"));++n;
 interrupted=true;assert(keep()&&retry());++n;
 bool* block[]={&interrupted,&aborted12,&uncertain,&initial,&life.erased,&life.birth.on,&gone,&callbacks,&cam,&saves,&allowed,&quietWorld,&world,&stock,&others,&stream10::isolated,&stream10::active.b,&at::busy.b,&at::installed,&at::enabled.b,&mg::receipt.pending,&ok,&ready};
 for(auto b:block){*b=!*b;assert(!keep());*b=!*b;++n;}
 at::target.ped=5;assert(!keep());++n;at::target.ped=9;
 mg::selected=4;assert(!keep());++n;mg::selected=1;
 bool* block2[]={&trial.canReplay,&trial.marked,&trial.copy.on,&trial.job.active,&valid,&trial.returned,&camera,&drain,&stream10::active.b,&aborted12,&trial.life.erased,&gone,&trial.life.birth.on};
 for(auto b:block2){*b=!*b;assert(!retry());*b=!*b;++n;}
 trial.phase=draining;assert(!retry());++n;
 for(int period:{16,24,50,120}){
 Demo d;int ms=0;for(;ms<10000&&!d.fail&&!d.done;ms+=period){d.pic++;d.tick(ms);}
 assert(d.done&&!d.fail&&d.confirmed==2&&ms>=800&&ms<2000);++n;printf("%d ms frames, handoff ready by %d ms\n",period,ms);}
 Demo h;for(int i=0;i<=2600;i+=25)h.tick(i);assert(h.fail&&!h.done&&h.confirmed==0);++n;
 Demo u;ok=false;for(int i=0;i<=1500;i+=25){u.pic++;u.tick(i);}assert(u.fail&&!u.done&&u.confirmed==0);++n;
 printf("PASS %d cases, menu timing, missing frames, material checks, cleanup and retry\n",n);
}

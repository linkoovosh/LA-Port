"""Game-independent tests of the real view, request adapter and render boundary."""
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
src=root/'source/src'
editor=(src/'creator.inc').read_text()
plugin=(src/'plugin.cpp').read_text()
def part(text,start,end):
    i=text.index(start)
    return text[i:text.index(end,i)]

code=r'''
#include "core/panel.hpp"
#include "core/worker.hpp"
#include "core/stream.hpp"
#include "core/material.hpp"
#include <cmath>
#include <cstdio>
#include <mutex>
#include <cassert>
#include <string>
#include <random>
#include "core/view.hpp"
struct {CcView view;} g_ccui;
void publish(CcView v){publish_panel(g_ccui.view,std::move(v));}
struct Actor { uint64_t lo=15,hi=52; };
namespace vise {using NativeHandle=Actor;}
using Item=int;
using Row=std::vector<Item>;
Row built,live;
bool complete=true,admit=true,swapId=false;
uint32_t g_load_over_gen=8;
double g_now=10;
int writes=0;
modmee::RequestId id{100,20};
bool coll_valid(uint32_t c){return c==3;}
auto coll_request_id(uint32_t){return id;}
bool internal_request(uint32_t){return admit;}
bool apply_request(Actor,modmee::RequestId){++writes;return true;}
auto capture(Actor){if(swapId)++id.second;return live;}
auto coll_items(uint32_t,bool* c){*c=complete;return built;}
bool wd_preview_complete(const Row& wanted,const Row& actual){return wanted==actual;}
#include "stream_backend_1021.inc"
''' + part(plugin,'using PendingOutfit=', 'struct CopyState {') + r'''
void checkStream(){
    for (int test=0;test<14;++test) {
        Actor h;
        g_now=10;g_load_over_gen=8;
        complete=admit=true;swapId=false;
        built={1,2,3};live={3,4,5};
        id={100,20};
        modmee::RequestId request;
        PendingOutfit change;
        assert(stream_start(3,request));
        change.begin(h,g_load_over_gen,g_now,live,built);
        switch(test){
            case 0:++h.lo;break;
            case 1:++h.hi;break;
            case 2:++g_load_over_gen;break;
            case 3:++id.first;break;
            case 4:++id.second;break;
            case 5:swapId=true;break;
            case 6:built.clear();break;
            case 7:complete=false;break;
            case 8:++live[0];break;
            case 9:++built[1];break;
            case 10:g_now=26;break;
            case 11:g_now=9;break;
            case 12:id={};break;
        }
        assert(apply_outfit_change(change,h,3,request)==(test==13));
    }
    assert(writes==1);
    auto stale=id;
    admit=false;
    assert(!stream_start(3,stale) && !modmee::identified(stale));
    admit=true;id={};
    assert(!stream_start(3,stale) && !stream_apply(Actor{},3,stale));
    puts("PASS 13 stale or partial outfits, refused and empty IDs, one valid write");
}
void checkPanel(){
    using namespace editor_input;
    CcView v;
    v.open=true;v.who=1;v.rows.resize(1);v.view_session=9;
    auto& r=v.rows[0];
    r.text="Keep";r.act=4;r.arg=10;r.transaction=77;
    publish(v);publish(v);assert(g_ccui.view.ver==1);
    Event slider{Slider,0};assert(slider.bind(v));
    auto newer=v;newer.rows[0].transaction++;
    publish(newer);assert(g_ccui.view.ver==2 && !slider.matches_row(g_ccui.view));
    newer=v;newer.view_session++;
    publish(newer);assert(g_ccui.view.ver==3 && !slider.matches_row(g_ccui.view));
    newer=v;newer.rows[0].naming=true;
    assert(!slider.matches_row(newer));
    for (auto a:{Text,Save,ResetAll,Colour,ClearColour,Category,Surprise}) {
        Event event{a};assert(event.bind(v));newer=v;newer.tab++;
        assert(!event.matches_row(newer));
    }
    g_ccui.view.ver=0xffffffffu;
    publish(v);assert(g_ccui.view.ver==1);
    assert(modmee::panel::camera_ratio(800,0)==0 && modmee::panel::camera_ratio(640,1280)==.5f);
    std::vector<Event> events;
    Queue q;
    for(int n=0;n<10000;++n)q.push(events,{Slider,0,float(n)},v);
    assert(events.size()==1 && events.back().f==9999);
    for(int n=0;n<10000;++n)q.push(events,{Text,65},v);
    q.push(events,{Release},v);q.push(events,{Close},v);
    assert(events.size()==256 && events[254].type==Release && events.back().type==Close);
    events.clear();
    q.push(events,{Release},v);q.push(events,{Compare},v);
    for (int i=0;i<254;++i) q.push(events,{Text,65},v);
    q.push(events,{Release},v);
    assert(events.size()==256 && events.back().type==Release);
    modmee::panel::Presentation frame;
    assert(frame.due(0,false,0));
    frame.complete(9,true,0);
    assert(!frame.due(9,false,1));
    for(int n=0;n<200;++n){
        const auto t=frame.retry+10;
        frame.complete(10,false,t);
        assert(!frame.ready && frame.version==9 && !frame.due(10,true,t));
        assert(frame.retry<=t+512 && frame.due(10,false,frame.retry));
    }
    frame.complete(10,true,frame.retry);assert(frame.ready && !frame.failures);
    puts("PASS full view publication, changed bindings, 20,000 events, 200 failed presents and recovery");
}
// The size of the editor's own pages: Settings > Menu size, ui_scale in modmee.ini.
void checkSize(){
    using modmee::panel::size;
    int checked=0;
    for(auto [w,h]:std::vector<std::pair<int,int>>{{900,500},{1024,768},{1280,720},{1280,1024},{1366,768},{1600,900},{1920,1080},{1920,1200},{2560,1080},
                                                   {2560,1440},{3440,1440},{3840,1080},{3840,2160},{5120,1440},{7680,4320}}){
        const float window=std::clamp(h/1080.f,.75f,2.5f);  // the only size there was before
        assert(modmee::panel::window_size(h)==window);
        assert(size(window,w,h,1.f)==window);              // 100%: to the last bit
        assert(size(window,w,h,std::nanf(""))==window);
        float last=0;
        for(int p=0;p<=300;++p){
            const float s=size(window,w,h,p/100.f);
            assert(std::isfinite(s) && s>=last && s>=std::min(window,.5f));
            assert(p>100 ? s>=window : s<=window);
            // Larger than the window's own only as far as the top bar beside the name (1350 wide) and a whole card (740 high) fit.
            assert(s<=window || (s*1350<=w+.01f && s*740<=h+.01f));
            last=s;++checked;
        }
        assert(size(window,w,h,.1f)==size(window,w,h,.3f) && size(window,w,h,9.f)==size(window,w,h,2.f));
    }
    // What the choices of Settings mean on the two usual screens.
    assert(size(1.f,1920,1080,.75f)==.75f && size(1.f,1920,1080,1.4f)==1.4f && size(2.f,3840,2160,.6f)==1.2f && size(2.f,3840,2160,1.4f)==2.8f);
    printf("PASS menu size: 100%% is the window's own, %d sizes on 15 windows finite, in order and within the screen\n",checked);
}
void checkLayout(){
    std::mt19937 random(22);
    modmee::panel::Layout layout;
    int checked=0;
    for(int n:{0,1,3,17,1101,6311}) {
        std::vector<int> heights,first,top,end;
        int sum=0;
        for(int i=0;i<n;++i){
            int h=(i && random()%3==0)?0:1+random()%320;
            heights.push_back(h);
            if(h){first.push_back(i);top.push_back(sum);sum+=h;end.push_back(sum);}
        }
        layout.build(n,[&](int i){return heights.at(i);});
        assert(layout.top(n)==sum);
        for(int i=0;i<int(first.size());++i){
            for(int a=first[i];a<(i+1<int(first.size())?first[i+1]:n);++a){
                assert(layout.top(a)==top[i] && layout.extent(a)==end[i]-top[i]);
            }
            assert(layout.hit(top[i])==first[i] && layout.hit(end[i]-1)==first[i]);
        }
        assert(layout.hit(-1)==-1 && layout.hit(sum)==-1);
        for(int t=0;t<3000;++t){
            const int lo=int(random()%(sum+2000))-1000,hi=lo+int(random()%1500);
            int a=0,b=0;
            if(hi>lo)for(int i=0;i<int(first.size());++i)if(top[i]<hi && end[i]>lo){
                if(!b)a=first[i];
                b=i+1<int(first.size())?first[i+1]:n;
            }
            auto got=layout.visible(lo,hi);
            assert(got.first==a && got.end==b);
            ++checked;
        }
    }
    printf("PASS %d viewport comparisons through 6311 mixed rows, shared heights and exact hit edges\n",checked);
}
void checkMaterial(){
    using namespace modmee::material;
    struct Snap {int g,params,route,donor,offset;bool operator==(const Snap&) const=default;};
    for(int i=0;i<10;++i){
        Snap start{1,2,3,4,5},now=start,after{};
        int writes=0;
        bool active=true;
        auto got=commit(start,after,[&]{return active;},[&](Snap& s){
            s=now;if(i==0)active=false;
            return i!=1;
        },[&]{
            ++writes;
            switch(i){
                case 2:return false;
                case 3:active=false;break;
                case 4:++now.g;break;
                case 5:++now.params;break;
                case 6:++now.route;break;
                case 7:++now.donor;break;
                case 9:++now.offset;break;
            }
            return true;
        });
        assert(writes==(i>=2));
        assert(got==(i<2?Result::Stale:i==2?Result::Refused:i<8?Result::Changed:i==8?Result::Unchanged:Result::Applied));
    }
    puts("PASS material read, change, refusal, ignored write and successful block replacement");
}
void checkShutdown() {
    modmee::Maintenance jobs;
    int joined=0;
    for (int n=1;n<=100;++n) {
        std::atomic<bool> running{false};
        assert(jobs.start([&](std::stop_token stop) {
            running=true;
            while (!stop.stop_requested()) std::this_thread::yield();
            ++joined;
        }));
        while (!running) std::this_thread::yield();
        jobs.stop();
        assert(joined==n);
    }
    assert(jobs.start([](std::stop_token){throw 1;}));
    jobs.stop();
    puts("PASS 100 cancel and join cycles plus exception containment");
}
int main(){checkPanel();checkSize();checkLayout();checkStream();checkMaterial();checkShutdown();}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'runtime'
    subprocess.run(['clang++','-std=c++20','-O1','-I',src,'-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all','-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)

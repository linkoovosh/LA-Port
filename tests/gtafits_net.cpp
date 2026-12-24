#include "gtafits.hpp"
#include <chrono>
#include <cstdio>
#include <thread>
using namespace gtafits;
bool wait(Result& r) {
    for(int i=0;i<700;i++){if(poll(r))return true;std::this_thread::sleep_for(std::chrono::milliseconds(25));}return false;
}
int main(){
    struct Stop{~Stop(){shutdown();}} stop;
    Result r;
    for(int i=0;i<3;++i) {
        if(!start({i})||!wait(r)||r.cards.empty()){printf("FAIL list: %s\n",r.error.c_str());return 1;}
        printf("feed %d: %zu\n",i,r.cards.size());
        auto c=r.cards[0];
        if(!start({-1,{},{c}})||!wait(r)||!r.photo){printf("FAIL photo: %s\n",c.file.c_str());return 2;}
        printf("photo %s %ux%u\n",c.id.c_str(),r.photo->w,r.photo->h);
        start({-1,c.id});if(!wait(r))return 3;
        printf("review %s lead %d items %zu %s\n",c.id.c_str(),r.outfit.lead,r.outfit.tags.size(),r.error.c_str());
    }
    for(auto id:{"3540467028","2346727316"}) {
        start({-1,id});if(!wait(r)||!r.outfit.lead)return 4;
        printf("example %s %zu\n",id,r.outfit.tags.size());
    }
    start({1});cancel();start({-1,"bad"});if(!wait(r)||r.error.empty())return 5;
    puts("PASS bounded reads, fixed hosts, cancellation and error");
}

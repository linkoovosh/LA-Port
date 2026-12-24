#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <cassert>
#include <cstdio>
#include <random>
#include <limits>
#include <array>
#include "core/model_motion.hpp"
using Link=modmee::motion::Mapping;
using modmee::motion::Motion;
#include <atomic>
#include <thread>
#include <vector>
#include <memory>
uintptr_t g_base=0;struct {uintptr_t rva;} S_SKEL_UPDATE;
void refresh(uintptr_t){}
// MODEL_STREAM
struct alignas(16) Fake {
 uintptr_t buf,x,y,part;
 char skip[0x1d4-32]{};
 int bones=79,n=79;
 alignas(16) float data[12*159]{};
 int16_t map[79];
 Fake(uintptr_t tag):buf(uintptr_t(data)),part(tag){for(int i=0;i<n;++i){map[i]=i;data[i*12+3]=1.f;}}
};
int main(){
 S_SKEL_UPDATE.rva=uintptr_t(&refresh);
 Fake a{11},b{22};auto src=uintptr_t(&a),dst=uintptr_t(&b);
 assert(uintptr_t(&a.bones)-src==0x1D4 && uintptr_t(a.map)-a.buf==159*48);
 auto& l=callbackLinks;l.sc=l.dc=l.count=79;l.src=src;l.dst=dst;l.part=22;l.sourcePart=11;
 for(int i=0;i<79;i++)l.joint[i]={i,78-i,i<2};
 stop();watch=src;active=dst;
 int previous=-1,changed=0,oldChanges=0;
 for(int i=0;i<7200;i++){
   for(int k=0;k<79;k++)a.data[k*12]=(i%100)*.001f;
   assert(!captureSource(dst));assert(captureSource(src));assert(consume(dst));
   assert(!run(src));assert(run(dst));
   if(i%8==0)++oldChanges;
   int current=int(std::round(1000*b.data[0]));
   if(previous!=current)++changed;
   previous=current;assert(current==i%100);
 }
 assert(changed==7200 && repeats==0);
 assert(!lock.test_and_set());assert(consume(dst)&&run(dst));lock.clear();assert(repeats==1);
 b.part=33;assert(!run(dst));b.part=22;
 a.part=44;assert(!captureSource(src));a.part=11;
 stop();assert(!consume(dst)&&!run(dst));watch=src;active=dst;
 for(int i=0;i<240;i++){
    float angle=i*.005f;
    for(int k=0;k<79;k++){
        a.data[k*12]=std::sin(angle)*(i%2?-1.f:1.f);
        a.data[k*12+3]=std::cos(angle)*(i%2?-1.f:1.f);
    }
    assert(captureSource(src)&&consume(dst)&&run(dst));
    if(i>=2) assert(std::abs(std::abs(b.data[0])-std::sin(angle-.0025f))<.00001f);
    assert(consume(dst)&&run(dst));
    assert(b.data[0]==a.data[0]);
 }
 assert(interpolated==238);
 stop();watch=src;active=dst;
 for(int k=0;k<79;++k){a.data[k*12]=0.f;a.data[k*12+3]=1.f;}
 assert(captureSource(src)&&consume(dst)&&run(dst)&&interpolated==238);
 puts("PASS 240 half-rate poses, shortest arc, exact endpoints and generation reset");
 std::thread producer([&]{for(int i=0;i<20000;i++){
    for(int k=0;k<79;k++)a.data[k*12]=(i%100)*.001f;
    if(!lock.test_and_set()){assert(captureSource(src)); lock.clear();}
 }});
 for(int i=0;i<20000;i++){
    if(consume(dst)){
       assert(run(dst));
       for(int k=1;k<79;k++)assert(b.data[k*12]==b.data[0]);
    }
 }
 producer.join();stop();assert(!run(dst));
 // Reproduce a 22.7 cm lag with the actual pose mailbox and reversed map.
 // A bad torso sample must never mix a new shoulder with an old waist.
 modmee::motion::Placement moving{{1,0,0,0,0,1,0,-.058f,0,0,1,-.058f,0,0,0,0}};
 auto child=moving;
 a.x=l.ownerMatrix=uintptr_t(moving.m);b.x=l.copyMatrix=uintptr_t(child.m);
 l.garment=true;l.root=78;l.joint[0].trunk=l.joint[1].trunk=true;
 std::fill_n(a.data,12*79,0.f);
 for(int i=0;i<79;i++){a.data[12*i+3]=1.f;l.joint[i].position=true;}
 const auto start=aligned.load();
 child.m[12]=.043f;child.m[13]=-.223f;child.m[14]=.008f;
 watch=src;active=dst;
 for(int i=0;i<3000;++i){
    a.data[5]=.04f;
    assert(captureSource(src) && consume(dst) && run(dst));
    assert(std::abs(b.data[78*12+5]-(.04f+.223f/.942f))<.00001f);
    assert(a.data[5]==.04f);
 }
 assert(aligned==start+3000);
 a.data[12+4]=std::numeric_limits<float>::quiet_NaN();
 assert(!captureSource(src));a.data[12+4]=0;
 a.map[1]=-1;assert(!captureSource(src));a.map[1]=1;
 assert(consume(dst)&&run(dst)&&b.data[78*12+5]==.04f);
 b.x=0;
 assert(captureSource(src)&&consume(dst)&&run(dst)&&b.data[78*12+5]==.04f);
 b.x=l.copyMatrix;child=moving;
 assert(captureSource(src)&&consume(dst)&&run(dst)&&b.data[78*12+5]==.04f);
 assert(aligned==start+3000);stop();
 puts("PASS 3000 moving garments, no accumulated movement, no partial trunk, no stale correction on stop or replaced binding");
 printf("PASS %d/7200 distinct consecutive poses with simulated script at 1/8 rate (%d script samples), busy source, rig change, stop, 20000 concurrent reads, no torn poses.\n",changed,oldChanges);
}

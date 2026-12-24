namespace photo {
using H=vise::NativeHandle;
bool flag(uint64_t op,H h,bool b,bool second=false){
    vise::NativeCall nc{};
    nc.push_handle(h);nc.push_bool(b);
    if(second)nc.push_bool(true);
    return call(op,nc);
}
bool prepare(H h){
    return flag(nat::FREEZE_ENTITY_POSITION,h,true) &&
        flag(nat::SET_ENTITY_COMPLETELY_DISABLE_COL,h,false,true);
}
bool reveal(H h){return flag(0x37B27ED0E86B4B03ULL,h,true);}
bool equip(H h,std::pair<uint64_t,uint64_t> id){
    // Same native as apply_request without editor-side bookkeeping or twin dispatch.
    vise::NativeCall nc{};
    nc.push_handle(h);nc.push_u64(id.first);nc.push_u64(id.second);nc.push_bool(false);
    GtOwn owned(h);return call(nat::APPLY_INVENTORY_ITEM_TO_PED,nc) && nc.return_bool();  // 0.41.2: for this ped only (GUESS LMB-C)
}
bool removed(H h,uintptr_t p){
    auto tmp=h;
    if(!delete_ped_checked(tmp))return false;
    vise::NativeCall nc{};nc.push_handle(h);
    return call(nat::DOES_ENTITY_EXIST,nc) && !nc.return_bool() && !ped_ptr_by_handle(h) &&
        real_player_ptr()!=p;
}
}

namespace photo {
uint64_t birthNow(){
    FILETIME birth{},exit{},kernel{},user{};
    if(!GetProcessTimes(GetCurrentProcess(),&birth,&exit,&kernel,&user))return 0;
    return (uint64_t(birth.dwHighDateTime)<<32)|birth.dwLowDateTime;
}
HWND window{};
DWORD expectedInput=0;
// Valid only for the synchronous duration of a hosted F5 step. The editor
// owns the camera and lights. The slot never replaces either callback.
using Viewer=uint32_t(*)();
Viewer viewer=nullptr;

using Transfer=bool(*)(H,H,uintptr_t,uintptr_t,uint32_t);
Transfer receive=nullptr;
bool approved=false, aborting=false, delivered=false, reuse=false;
// One registered batch. A retry can resume submission if interrupted
// before it started, or observe the same handles once submitted.
bool waitingAssets=false;
int retryNotice=0;
bool ticket(int run){
    if(!approved || aborting || run!=2)return false;
    HWND front=GetForegroundWindow();
    DWORD pid=0;
    if(!front || !GetWindowThreadProcessId(front,&pid) || pid!=GetCurrentProcessId())return false;
    window=front;
    return true;
}
bool identity(bool cleanupOnly=false){
    DWORD pid=0;
    if(!GetWindowThreadProcessId(window,&pid)||pid!=GetCurrentProcessId()||
       !IsWindowVisible(window)||IsIconic(window))return false;
    if(cleanupOnly)return true;
    LASTINPUTINFO li{sizeof(li),0};
    if(!GetLastInputInfo(&li)||!expectedInput||GetForegroundWindow()!=window||GetAsyncKeyState(VK_F5)&0x8000||GetAsyncKeyState(VK_ESCAPE)&0x8000)return false;
    return true;
}
bool quiet(){
    if(!identity() || in_load())return false;
    auto h=real_player_ped();
    if(!h.valid())return false;
    const auto why=bs_unsafe(h,true);
    const int vis=bs_q(bsn::IS_ENTITY_VISIBLE,h), alpha=story_alpha(h);
    static bool first=true;
    bool ok=!*why && vis==1 && alpha==255;
    if(first || !ok)logf("check safety=%s visible=%d alpha=%d",why,vis,alpha);
    first=false;return ok;
}
CvHook* hooks[2]{};
bool cameraReady(){
    if(viewer)return !g_cv.on;
    hooks[0]=cv_hook_find();hooks[1]=cv_hook2_find();
    if(!hooks[0]&&!hooks[1]&&!g_cv.on){
        if(!cv_hook_install().empty()||!cv_hook2_install().empty()){cv_hook_release();return false;}
        cv_hook_release();
        hooks[0]=cv_hook_find();hooks[1]=cv_hook2_find();
    }
    for(auto* h:hooks)if(!h || !h->installed || h->cb || h->busy)return false;
    return !g_cv.on && hooks[0]!=hooks[1];
}
void* cb(){return reinterpret_cast<void*>(&cv_frame_cb);}
void cameraOff(){
    g_cv.on=0;
    for(auto* h:hooks)if(h)InterlockedCompareExchangePointer(&h->cb,nullptr,cb());
}
bool cameraGone(){
    if(viewer){
        for(auto* h:hooks)if(h&&h->cb==cb())return false;
        return !g_cv.on;
    }
    for(auto* h:hooks)if(h && (h->cb || h->busy))return false;
    return !g_cv.on;
}
uint32_t frames(){return viewer?viewer():g_cv.frames.load();}
bool aim(uintptr_t p,int i){
    if(viewer)return true;
    StSkel s{};float em[8]{};StV4 w{};
    if(!st_open(p,s) || !safe_read(s.emtx,em,sizeof em))return false;
    auto b=un_bone_idx(s.obj,st_bone_id("skel_head"));
    if(b<0 || !st_world_pos(s.obj,b,w) || !std::isfinite(w.x+w.y+w.z+em[0]+em[1]))return false;
    if(!g_cv.on){
        for(auto* h:hooks)if(!h || InterlockedCompareExchangePointer(&h->cb,cb(),nullptr))return false;
    }
    for(auto* h:hooks)if(h->cb!=cb())return false;

    g_cv.tx=w.x;g_cv.ty=w.y;g_cv.tz=w.z-(i==1?.015f:.71f);
    g_cv.head=std::atan2(em[1],em[0])+1.5707963f+(i==3?3.14159f:i==4?1.5707963f:i==5?-1.5707963f:0);g_cv.pitch=.04f;
    g_cv.dist=i==0?3.2f:i==1?.85f:4.15f;g_cv.fov=i==1?19.f:35.f;g_cv.side=0;g_cv.nearc=.05f;g_cv.farc=9.f;g_cv.ease=1.f;
    g_cv.dof=1;g_cv.fnum=16.f;g_cv.on=1;return true;
}
}
namespace photo {

using Items=std::vector<Item>;

namespace mg=ai::mage;
namespace at=mg::atlas;
const char* angle[]{"near","eyes","far","back","sideA","sideB"};
enum Phase { start, waiting, upload, dressing, settling, showing, drain, done, held };
#include "retirement.inc"
bool aborted12=false;
bool saveClear(){
    vise::NativeCall a{},b{};
    return call(bsn::IS_SAVE_IN_PROGRESS,a)&&!a.return_bool()&&
        call(bsn::IS_AUTOSAVE_QUEUED,b)&&!b.return_bool();
}
namespace stream10 {
constexpr uint64_t variants11[][3]={
{0x19c9ef7eae9f067bULL,0xcf9c20b8657db8eaULL,0xee0881099f24ce4cULL},
{0xb7caada3315670efULL,0x2947354def65fdcfULL,0xcd93b51ccdf5d2afULL},
{0x4eb961fea694e69cULL,0x6dfe278b05d73ff3ULL,0x3f8037eb6c2add4bULL},
{0x17a144f1832a2dffULL,0x26a3d438f878cb7aULL,0x1f0256b063cce7e8ULL},
{0x34001e4735b1f8d8ULL,0xc9a86e753d5c1019ULL,0x7d72b52f7db1acafULL},
{0xa1acc12e64f0ae44ULL,0xdc065d28f0143c7cULL,0x7b3f5c3cbe8a7497ULL},
};
constexpr unsigned order14[]={3,4};
static_assert(sizeof(order14)/sizeof(order14[0])==mg::limit11);
const uint64_t* names=variants11[order14[0]];
struct Entry {uint64_t key,base,hi,lo;uint32_t meta;uint16_t ext;uint8_t extra,pad;};
struct alignas(16) Table {uint8_t tag[16]; Entry rows[16];};
static_assert(sizeof(Table)==0x290);
using Lookup=uintptr_t(uint32_t,uintptr_t,uint64_t);
Table* isolated=nullptr;
uintptr_t globalTable=0;
uint32_t groups=0;
Lookup* native=nullptr;
vise_handle_t h{};
std::atomic<unsigned> active{},misses{},hits{};
std::atomic<bool> enabled{};
bool installed=false;
uintptr_t lookup(uint32_t n,uintptr_t p,uint64_t key){
    ++active;
    auto out=native(n,p,key);
    if(!out && enabled.load() && key==names[0] && n==groups && p==globalTable &&
       reinterpret_cast<uintptr_t>(_ReturnAddress())==g_base+0x27906b1){
        ++misses;
        out=native(1,reinterpret_cast<uintptr_t>(isolated),key);
        if(out==reinterpret_cast<uintptr_t>(&isolated->rows[0].base))++hits;
        else out=0;
    }
    --active;
    return out;
}
uint32_t loc[3]{},str[3]{},raw[3]{};
uintptr_t mesh[3]{};

// Only the dedicated key, newly constructed component and complete native three-level request.
constexpr uint8_t albedoSig[]={0x56,0x57,0x48,0x85,0xc9,0x74,0x71,0x41,0xb9,0xff,0xff,0xff,0xff,0x85,0xd2,0x74};
constexpr uint8_t colorSiteSig[]={0x48,0x8b,0x57,0x18,0x4c,0x89,0xf1,0x45,0x31,0xc0,0x31,0xed,0xe8,0x92,0xf8,0xde,0xff,0x48,0x89,0x46,0x10};
constexpr uint8_t colorTailSig[]={0x56,0x48,0x83,0xec,0x20,0x48,0x89,0xd6,0x44,0x89,0xc2,0xe8,0x20,0x0,0x0,0x0,0x8b,0x10,0x4c,0x8b,0x40,0x8,0x48,0x89,0xf1,0x48,0x83,0xc4,0x20,0x5e,0xe9,0x3d,0x0,0x0,0x0};
bool match(uintptr_t,const uint8_t*,size_t);
uint64_t atlasKey=mg::batch[0].stock; uintptr_t expectedInfo=0;
struct Albedo { uint64_t name,base,flags,items;uint16_t count,cap;uint32_t aux;uint64_t x,y; };
static_assert(sizeof(Albedo)==56);
struct alignas(16) Palette {uint8_t tags[16];Albedo colors[16];};
static_assert(sizeof(Palette)==0x390);
Palette banks11[mg::limit11]{};
using Color=uintptr_t(uint64_t,uint32_t,uintptr_t);
Color* colorOriginal=nullptr;
uint32_t colors=0;
uintptr_t colorRoot=0,poolSlot=0;
vise_handle_t colorHandle{};
bool mapping=false;
std::atomic<unsigned> colorsFound{},colorRequests{};
uintptr_t colorName(uint64_t name,uint32_t count,uintptr_t tab){
    ++active;
    auto out=colorOriginal(name,count,tab);
    if(atlasKey==mg::black&&out==expectedInfo&&out&&enabled.load()&&name==atlasKey&&count==colors&&tab==colorRoot&&
       reinterpret_cast<uintptr_t>(_ReturnAddress())==g_base+0x27906ce)++colorsFound;
    if(!out&&atlasKey!=mg::black&&enabled.load()&&name==atlasKey&&count==colors&&tab==colorRoot&&
       reinterpret_cast<uintptr_t>(_ReturnAddress())==g_base+0x27906ce){
        auto privateEntry=colorOriginal(name,1,uintptr_t(&banks11[mg::leg11]));
        if(privateEntry==uintptr_t(&banks11[mg::leg11].colors[0].base)){++colorsFound;out=privateEntry;}
    }
    --active;
    return out;
}
// e9c0c..e9c8a, 55cc180, 43c51c9, 501f22f. Observe only our exact keys.
void resources(const char* phase){
    bool fault=false;
    auto table=mg::ptr(g_base+0x9c3e108,0);
    if(!table||(table&7))return;
    for(auto key:{atlasKey,mg::black,mg::vest,mg::normal}){
        auto slot=mg::pool::seh_find(key,fault);
        if(!slot||fault)continue;
        auto before=mg::ptr(slot,0);
        auto ix=before>>48;
        auto row=table+ix*16;
        auto obj=ix?mg::ptr(row,0):0;
        auto status=ix?mg::ptr(row,8):0;
        auto desc=mg::ptr(obj,0x28);
        auto match=desc&&mg::ptr(desc,8)==obj;
        if(before!=mg::ptr(slot,0)||(ix&&mg::ptr(row,0)!=obj))continue;
        logf("RESOURCE %s key=%llx ix=%llx object=%llx state=%016llx ref=%u obj8=%llx obj18=%llx desc=%llx backlink=%d flags=%llx",phase,key,ix,obj,status,unsigned(status&65535),mg::ptr(obj,8),mg::ptr(obj,24),desc,int(match),match?mg::ptr(desc,16):0);
    }
}
bool mountColor(){
    uintptr_t manager=0;
    if(!match(0x257ffc0,albedoSig,sizeof albedoSig)||!match(0x27906bd,colorSiteSig,sizeof colorSiteSig)||
       !match(0x257ff60,colorTailSig,sizeof colorTailSig)||!rd(g_base+0x9dc62c8,manager)||!manager||
       !rd(manager+16,colors)||!colors||colors>65536||(colors&(colors-1))||
       !rd(manager+24,colorRoot)||!colorRoot||(colorRoot&15))return false;
    auto find=reinterpret_cast<Color*>(g_base+0x257ffc0);
    if(atlasKey==mg::black){
        expectedInfo=find(atlasKey,colors,colorRoot);
        bool fault=false;
        if(!mg::pool::abi()||!expectedInfo||mg::ptr(expectedInfo,0)!=atlasKey)return false;
        poolSlot=mg::pool::seh_find(atlasKey,fault);
        if(fault||!poolSlot)return false;
        auto rec=mg::ptr(g_base+mg::pool::RVA_RECORDS+8*9,0);
        if(!rec||mg::ptr(rec,0)+8*1142!=poolSlot||mg::ptr(mg::ptr(rec,16),8*1142)!=atlasKey)return false;
        logf("ALBEDO stock=%llx slot=%llx word=%llx record=%llx",atlasKey,poolSlot,mg::ptr(poolSlot,0),rec);
        return true;
    }
    expectedInfo=uintptr_t(&banks11[mg::leg11].colors[0].base);
    if(!mg::pool::owns(atlasKey)||find(atlasKey,colors,colorRoot))return false;
    bool ok=false;
    for(auto key:{mg::vest,mg::black}){
        auto p=find(key,colors,colorRoot);
        Albedo a{};
        if(!p||!rd(p-8,a)||a.name!=key)continue;
        logf("ALBEDO reference=%llx base=%llx flags=%llx array=%llx count=%u cap=%u aux=%x ext=%llx/%llx",key,a.base,a.flags,a.items,unsigned(a.count),unsigned(a.cap),a.aux,a.x,a.y);
        if(ok||a.base!=key||a.count>64||key!=mg::black)continue;
        if(a.x!=0xffffffffff000002ULL||a.y||a.count||a.flags!=1)return false;
        // Type 84 consumes the first key for zero alternatives (278a9e6).
        // If there are alternatives only accept a single verified identity mapping.
        static uint64_t single[2]{};
        if(a.count){
            if(a.count!=1||!a.items||!safe_read(a.items,single,sizeof single)||single[1]!=key)continue;
            single[1]=atlasKey;
            if(single[0]==key)single[0]=atlasKey;
            a.items=uintptr_t(single);a.cap=1;
        }else{a.items=0;a.cap=0;}
        if(a.flags==key)a.flags=atlasKey;
        a.name=a.base=atlasKey;
        memset(banks11[mg::leg11].tags,128,16);banks11[mg::leg11].tags[0]=atlasKey&127;
        banks11[mg::leg11].colors[0]=a;
        ok=find(atlasKey,1,uintptr_t(&banks11[mg::leg11]))==uintptr_t(&banks11[mg::leg11].colors[0].base);
    }
    if(!ok||!mg::pool::mount())return false;
    bool fault=false;
    poolSlot=mg::pool::seh_find(atlasKey,fault);
    auto num=mg::val<uint32_t>(g_base+mg::pool::RVA_COUNT,0);
    if(!num||num>240||!poolSlot||fault)return false;
    auto rec=mg::ptr(g_base+mg::pool::RVA_RECORDS+8ull*(num-1),0);
    auto keys=mg::ptr(rec,16);
    if(!rec||!keys||poolSlot<mg::ptr(rec,0)||poolSlot-mg::ptr(rec,0)>=40||mg::ptr(keys,poolSlot-mg::ptr(rec,0))!=atlasKey)return false;
    for(auto k:{mg::vest,mg::black,mg::pool::keys[1]}){
        auto p=mg::pool::seh_find(k,fault);
        if(fault||!p)return false;
        auto ord=(mg::ptr(p,0)>>32)&255;
        if(ord>=num)return false;
        auto r=mg::ptr(g_base+mg::pool::RVA_RECORDS+8ull*ord,0);
        auto alt=mg::ptr(g_base+0x98d4b40+8ull*(ord+1),0);
        auto words=mg::ptr(r,0);
        logf("PAIR key=%llx p=%llx word=%llx ord=%llu primary=%llx published=%llx mask=%u",k,p,mg::ptr(p,0),ord,words,alt,unsigned(mg::val<uint8_t>(r,49)));
    }
    resources("pre");
    logf("ALBEDO private=%llx slot=%llx word=%llx record=%llx",atlasKey,poolSlot,mg::ptr(poolSlot,0),rec);
    return true;
}
void colorsFor(uintptr_t c,uintptr_t records,uintptr_t item){
    uint32_t n=0;
    // 27bda72 VPERMQ 0xd0 → (0,0,1,3). Blend first and last.
    auto info=mg::ptr(c,0x60);
    auto original=mg::ptr(mg::ptr(item,24),16);
    if(!info||info!=original||mg::ptr(mg::ptr(c,0x68),0)!=mg::normal||mg::ptr(mg::ptr(c,0x70),0)!=mg::material)return;
    auto values=mg::ptr(records,16),types=mg::ptr(records,32);
    if(!rd(records+40,n)||!values||!types||!n||n>256)return;
    for(unsigned i=0;i<n;i++){
        uint16_t t=0;uint64_t k=0;
        if(!rd(types+2*i,t)||!rd(values+8*i,k))return;
        if(t==0x84){
            logf("ALBEDO request n=%u type=%x key=%llx component=%llx same=%d",n,unsigned(t),k,mg::ptr(info,0),info==expectedInfo);
            if(k==atlasKey&&info==expectedInfo)++colorRequests;
        }
    }
}

using Build=uintptr_t(uintptr_t,uintptr_t,uint8_t,uint8_t,uint8_t);
Build* buildOriginal=nullptr;
vise_handle_t buildHandle{};
bool watching=false;
constexpr uint64_t payload[]={0xa7e19edce8684301ULL,0x16315698d2646f41ULL};
unsigned witness=0;
std::atomic<unsigned> constructed{},supplied{};
uintptr_t build(uintptr_t c,uintptr_t item,uint8_t a,uint8_t b,uint8_t z){
    ++active;
    auto ret=buildOriginal(c,item,a,b,z);
    if(enabled.load()&&isolated&&reinterpret_cast<uintptr_t>(_ReturnAddress())==g_base+0x27bc4b4&&
       mg::ptr(mg::ptr(item,24),0)==uintptr_t(&isolated->rows[0].base)){
        ++constructed;
        auto records=mg::ptr(item,32);
        colorsFor(c,records,item);
        uint32_t k=0,n=0,l[3]{};
        uintptr_t m=0;
        if(rd(c+16,k)&&rd(records+8,n)&&rd(c+40,l[0])&&rd(c+44,l[1])&&rd(c+48,l[2])&&rd(c+136,m)){
            unsigned actual=0;
            auto seq=mg::ptr(records,0);
            if(seq&&n<=256)for(unsigned i=0;i<n;i++){
                uint32_t v=0;uint16_t type=0;uint8_t level=0;
                if(!rd(seq+i*8,v)||!rd(seq+i*8+4,type)||!rd(seq+i*8+6,level)){actual=0;break;}
                if(!type&&level<3&&v==loc[level==2?1:level==1?0:2])actual|=1u<<level;
            }
            if(k==mg::current11().kit&&actual==7&&!memcmp(l,loc,sizeof l)&&!m&&witness==7&&
               mg::ptr(c,88)==uintptr_t(&isolated->rows[0].base)&&!(c&7)){
                if(!InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(c+136),
                      const_cast<uint64_t*>(payload),nullptr))++supplied;
            }
            logf("COMP kit=%x count=%u mask=%x base=%x hi=%x lo=%x meta=%llx supplied=%u",k,n,actual,l[0],l[1],l[2],m,supplied.load());
        }
    }
    --active;
    return ret;
}
bool off(){
    enabled=false;
    if(mapping){
        if(active.load()||g_host.unregister_hook(colorHandle)!=VISE_OK)return false;
        mapping=false;
        logf("ALBEDO removed mapped=%u requested=%u",colorsFound.load(),colorRequests.load());
    }
    if(watching){
        if(active.load()||g_host.unregister_hook(buildHandle)!=VISE_OK)return false;
        watching=false;
        logf("COMP removed private=%u supplied=%u",constructed.load(),supplied.load());
    }
    if(installed){
        if(active.load()||g_host.unregister_hook(h)!=VISE_OK)return false;
        installed=false;
        logf("LOOKUP removed misses=%u private=%u",misses.load(),hits.load());
    }
    return !active.load();
}
bool match(uintptr_t rva,const uint8_t* ref,size_t n){
    uint8_t tmp[128]{};
    return n<=sizeof tmp&&safe_read(g_base+rva,tmp,n)&&!memcmp(ref,tmp,n);
}
constexpr uint8_t buildSig[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x48};
constexpr uint8_t siteSig[]={0x4c,0x89,0xf9,0x41,0x89,0xf0,0x45,0x89,0xf1,0x88,0x44,0x24,0x20,0x48,0x89,0xda,0xe8,0x8c,0x15,0x0,0x0};
constexpr uint8_t lookupSig[]={0x48,0x89,0xd0,0x89,0xca,0x4c,0x89,0xc1,0x49,0x89,0xc0,0xe9,0x0,0x0};
constexpr uint8_t callerSig[]={0x4c,0x8b,0x41,0x10,0x44,0x89,0xcb,0x41,0x8b,0xe,0x49,0x8b,0x56,0x8,0xe8,0xdf,0xf7,0xde,0xff};
constexpr uint8_t askSig[]={0xe9,0xb,0x0,0x0,0x0,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x56,0x57,0x53,0x48,0x83,0xec,0x30,0x44,0x89,0xc6,0x89,0xd7,0x89,0xcb,0xe8,0x9d,0x46,0x95,0x4,0x48,0x89,0xc1,0x89,0xda,0x41,0x89,0xf8,0x41,0x89,0xf1,0x66,0xc7,0x44,0x24,0x20,0x0,0x0,0xe8,0x66,0xc2,0xce,0xff,0x90,0x48,0x83,0xc4,0x30,0x5b,0x5f,0x5e,0xc3};
constexpr uint8_t exampleSig[]={0xe8,0x6c,0x48,0x85,0x2,0x8b,0xe,0x66,0xba,0x22,0x0,0x41,0xb8,0x3,0x0,0x0,0x0,0xe8,0x8b,0x1,0xf0,0xfd};
constexpr uint8_t queueSig[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x38,0xf,0xb7,0x9c,0x24,0xa0,0x0,0x0,0x0,0x8b,0x41,0x10,0x44,0x89,0xcf,0x44,0x89};

bool resolveTable(){
    uintptr_t manager=0;
    if(!match(0x257fe90,lookupSig,sizeof lookupSig)||!match(0x279069e,callerSig,sizeof callerSig)||
       !rd(g_base+0x9dc62c8,manager)||!manager||!rd(manager,groups)||!groups||groups>65536||(groups&(groups-1))||
       !rd(manager+8,globalTable)||!globalTable||(globalTable&15))return false;
    auto get=reinterpret_cast<Lookup*>(g_base+0x257fe90);
    auto base=get(groups,globalTable,mg::source);
    Entry e{};
    if(!base||!rd(base-8,e)||e.key!=mg::source||e.base!=e.key||!e.hi||!e.lo)return false;
    logf("LOD stock key=%llx base=%llx hi=%llx lo=%llx meta=%x ext=%x extra=%x",e.key,e.base,e.hi,e.lo,e.meta,e.ext,e.extra);
    auto existing=get(groups,globalTable,names[0]);
    logf("LOD private native=%llx",existing);
    if(existing)return rd(existing-8,e)&&e.key==names[0]&&e.base==e.key&&e.hi==names[1]&&e.lo==names[2];
    // A private read-only input to the native name lookup. Never resize or insert into
    // the global table (2581a70 also mutates pack ownership). Keep through process exit.
    isolated=static_cast<Table*>(HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(Table)));
    if(!isolated||(uintptr_t(isolated)&15))return false;
    memset(isolated->tag,128,16);isolated->tag[0]=names[0]&127;
    e.key=e.base=names[0];e.hi=names[1];e.lo=names[2];
    // +1c is a required index, read-only. 27bc65b expects E3DA9C8B to exist.
    uintptr_t attrs=0,rows=0;uint16_t count=0,n=0;
    if(e.ext==0xffff||!rd(manager+0x52,count)||e.ext>=count||!rd(manager+0x58,attrs)||!attrs||
       !rd(attrs+16ull*e.ext,rows)||!rows||!rd(attrs+16ull*e.ext+8,n)||!n||n>4096)return false;
    bool found=false;uint32_t prev=0;
    for(unsigned i=0;i<n;i++){
        uint32_t k=0,cnt=0; uintptr_t tags=0;
        auto q=rows+24ull*i;
        if(!rd(q,k)||(i&&k<=prev))return false;
        prev=k;
        if(k==0xe3da9c8bu){
            if(!rd(q+12,cnt)||cnt>4096||!rd(q+16,tags)||(cnt&&!tags))return false;
            logf("ATTR ext=%x size=%u key=%x count=%u",e.ext,n,k,cnt);
            found=true;
        }
    }
    if(!found)return false;
    isolated->rows[0]=e;
    return get(1,uintptr_t(isolated),names[0])==uintptr_t(&isolated->rows[0].base);
}
bool install(){
    if(!isolated)return true;
    auto rc=g_host.register_hook(0x257fe90,lookup,&native,&h,lookupSig);
    logf("LOOKUP register=%d",int(rc));
    if(rc!=VISE_OK)return false;
    installed=true;
    if(witness!=7||!match(0x27bda40,buildSig,sizeof buildSig)||!match(0x27bc49f,siteSig,sizeof siteSig))return false;
    auto r=g_host.register_hook(0x27bda40,build,&buildOriginal,&buildHandle,buildSig);
    logf("COMP register=%d",int(r));
    if(r!=VISE_OK)return false;
    watching=true;
    auto rc2=g_host.register_hook(0x257ffc0,colorName,&colorOriginal,&colorHandle,albedoSig);
    logf("ALBEDO register=%d",int(rc2));
    if(rc2!=VISE_OK)return false;
    mapping=true;enabled=true;return true;
}
bool ask(uint32_t idx){
    __try{
        reinterpret_cast<void(*)(uint32_t,uint16_t,uint32_t)>(g_base+0x44a6e0)(idx,0x22,3);
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
int sample(bool first){
    auto pool=g_base+0xa92e700;
    uint32_t st=0,mod=0,id=0;
    auto bits=mg::ptr(pool,96),storage=mg::ptr(pool,56);
    if(!bits||!storage||!rd(pool+64,st)||st<8||st>4096||!rd(pool+8,mod)||!rd(pool+12,id))return -1;
    if(first){
        int filled=0,live=0,has=0,readable=0;
        for(unsigned k=0;k<0xbdc8;k+=13){
            uint8_t b=0;
            if(rd(bits+(k>>3),b)&&(b&(1<<(k&7)))){
                filled++;uintptr_t d=0;
                if(rd(storage+size_t(k)*st,d))readable++;
                if(d)has++;
                if(d&&mg::ptr(mg::ptr(d,48),0))live++;
            }
        }
        logf("PLAY24 dictionary sample filled=%d readable=%d dict=%d live=%d",filled,readable,has,live);
        for(unsigned j=0;j<6;++j){
            auto x=0xbdc8u+j;
            auto old=storage+size_t(x)*st;
            logf("PLAY22 prior index=%x loaded=%d stride=%u dict=%llx",x,imp::seh_loaded(mod+x),st,mg::ptr(old,0));
        }
    }
    auto a=ai::added(mg::current11().kit);
    if(!a||!mg::hosts(*a,first))return -1;
    int count=0;
    for(int i=0;i<3;i++){
        uint32_t local=0,s=0,r=0;
        uint8_t b=0;
        if(!imp::seh_slot(4,0,names[i],&local,&s)||local==imp::BAD_LOCAL||s>=0xfffffff||
           (local>>22)!=(id&63)||s!=mod+(local&0x3fffff))return -1;
        for(auto& f:a->files)if(f.m.h64==names[i]&&f.str==s)r=f.m.raw;
        if(!r||!ai::matches(s,r,1))return -1;
        if(first){str[i]=s;loc[i]=local;raw[i]=r;}
        if(str[i]!=s||loc[i]!=local||raw[i]!=r)return -1;
        int loaded=imp::seh_loaded(s);
        auto ix=local&0x3fffff;
        if(loaded<0||!rd(bits+(ix>>3),b))return -1;
        bool used=(b&(1u<<(ix&7)))!=0;
        uintptr_t dict=0;
        if(used&&loaded&&!rd(storage+size_t(ix)*st,dict)){
            logf("RES dictionary unreadable index=%u",ix);
            return -1;
        }
        auto d=dict?mg::ptr(mg::ptr(dict,48),0):0;
        logf("RES name=%llx slot=%u local=%x raw=%u loaded=%d used=%d dict=%llx drawable=%llx",names[i],s,local,r,loaded,used,dict,d);
        if(mesh[i]&&mesh[i]!=d)return -1;
        if(d&&imp::seh_loaded(s)==1){mesh[i]=d;++count;}
    }
    return count;
}
bool submitted=false;
bool direct(){
    if(!match(0x44a6e0,askSig,sizeof askSig)||!match(0x254a53f,exampleSig,sizeof exampleSig)||
       !match(0x136980,queueSig,sizeof queueSig)||sample(true)!=0)return false;
    return !submitted;
}
bool submitOnce(){
    if(submitted||sample(false)!=0)return false;
    // Separate registration from streaming. Recheck the entire batch on
    // a later tick before asking for anything. A partial fault is terminal.
    for(int i=0;i<3;i++)
        if(!ai::matches(str[i],raw[i],1)||imp::seh_loaded(str[i])!=0)return false;
    submitted=true;
    for(int i=0;i<3;i++){
        if(!identity()||!saveClear()||in_load()||!ai::matches(str[i],raw[i],1)||imp::seh_loaded(str[i])!=0||!ask(str[i]))return false;
        logf("DIRECT slot=%u flags=22/3 submitted",str[i]);
    }
    return true;
}

// Verify the named private texture is already the drawable's own input.
bool prepared12(){
    bool fault=false;
    if(!poolSlot||mg::pool::seh_find(atlasKey,fault)!=poolSlot||fault)return false;
    auto expected=atlasKey==mg::black?uintptr_t(0):(poolSlot|0x8000000000000000ULL);
    unsigned good=0;
    for(unsigned j=0;j<3;++j){
        at::Match m{};
        auto group=mg::ptr(mesh[j],16); uintptr_t in=0;
        bool verified=mesh[j]&&at::material(group,m)&&m.slot==4&&rd(m.params+8*m.slot,in)&&
            group==mg::ptr(mesh[j],16)&&in==expected;
        logf("PRELOAD leg=%u index=%u key=%llx mesh=%llx group=%llx expected=%llx actual=%llx verified=%d",
             order14[mg::leg11],j,atlasKey,mesh[j],group,expected,in,int(verified));
        good+=verified;
    }
    return good==3;
}
// Called only at photo time, after native setup. Pure reads. Never authorizes mutation.
bool published13(){
    const auto& t=at::target;
    const auto handler=t.dh;
    if(!handler||!t.ped||t.ped==t.player||!t.gen.live(t.ped)||mg::ptr(t.ped,40)!=handler||
       !poolSlot||!colorsFound.load()||!colorRequests.load()||mg::current11().stock!=atlasKey)return false;
    bool fault=false;
    if(mg::pool::seh_find(atlasKey,fault)!=poolSlot||fault)return false;
    const auto expected=poolSlot|0x8000000000000000ULL;
    const auto carrier=atlasKey==mg::black?0ULL:expected;
    uintptr_t seenGroup[3]{}, seenShader[3]{}, seenParams[3]{};
    uintptr_t roots[2]{};
    at::Lists snap[2]{};
    for(unsigned side=0;side<2;++side){
        const auto data=roots[side]=mg::ptr(handler,0x150+8*side);
        auto& h=snap[side];
        uint32_t k=0;
        if(!data||!h.read(data)||h.componentSize!=1||!h.pieces||!rd(h.pieces+16,k)||k!=mg::current11().kit||
           h.primarySize!=1||h.secondarySize!=1||!h.first||!h.second||h.first==h.second)return false;
        for(unsigned j=0;j<3;++j){
            const auto ix=j==0?1:j==1?0:2;
            uint32_t local=0;
            if(!mesh[ix]||!rd(h.pieces+40+4*ix,local)||local!=loc[ix])return false;
            const auto own=mg::ptr(mesh[ix],16);
            at::Match source{};
            uintptr_t unmodified=0;
            if(!own||!at::material(own,source)||source.slot!=4||!rd(source.params+32,unmodified)||unmodified!=carrier)return false;
            for(auto array:{h.first,h.second}){
                const auto row=array+24*j;
                const auto g=mg::ptr(row,8);
                at::Match m{};
                if(!g||g==own||mg::ptr(row,0)!=mesh[ix]||!at::material(g,m)||m.slot!=4||
                   m.sh==source.sh||m.params==source.params||mg::ptr(m.params,32)!=expected||
                   mg::ptr(row,8)!=g||mg::ptr(row,0)!=mesh[ix]||mg::ptr(mesh[ix],16)!=own)return false;
                if(seenGroup[j]&&(seenGroup[j]!=g||seenShader[j]!=m.sh||seenParams[j]!=m.params))return false;
                seenGroup[j]=g;seenShader[j]=m.sh;seenParams[j]=m.params;
            }
        }
    }
    for(unsigned i=0;i<2;++i)if(mg::ptr(handler,0x150+8*i)!=roots[i]||snap[i].recheck(roots[i]))return false;
    return t.gen.live(t.ped)&&mg::ptr(t.ped,40)==handler;
}

bool selected(){
    auto& t=at::target;
    if(!t.dh||!t.ped||t.ped==t.player||!t.gen.live(t.ped)||mg::ptr(t.ped,40)!=t.dh)return false;
    static uint64_t next=0;
    auto now=GetTickCount64();bool report=now>=next;
    if(report)next=now+750;
    bool main=false;
    for(unsigned side:{0x150u,0x158u}){
        auto data=mg::ptr(t.dh,side);
        at::Lists h{};
        if(!data||!h.read(data))continue;
        uint32_t k=0,l[3]{};
        uintptr_t d[3]{};
        bool one=h.componentSize==1&&h.pieces&&rd(h.pieces+16,k);
        unsigned mask=0;
        if(one)for(unsigned i=0;i<3;i++){
            int ix=i==0?1:i==1?0:2;
            if(h.first&&h.primarySize==1)d[i]=mg::ptr(h.first+24*i,0);
            if(rd(h.pieces+40+4*ix,l[i])&&l[i]==loc[ix]&&mesh[ix]&&d[i]==mesh[ix])mask|=1u<<ix;
        }
        bool stable=!h.recheck(data)&&mg::ptr(t.dh,side)==data;
        if(report)logf("SELECT side=%x count=%u/%u/%u kit=%x stable=%d mask=%u hi=%x/%llx base=%x/%llx lo=%x/%llx meta=%llx",
            side,h.componentSize,h.primarySize,h.secondarySize,k,stable,mask,l[0],d[0],l[1],d[1],l[2],d[2],one?mg::ptr(h.pieces,136):0);
        if(report&&side==0x150&&one&&mask==7){resources("selected");
            bool fault=false;
            auto slot=mg::pool::seh_find(atlasKey,fault);
            at::Match q{};
            auto sg=mg::ptr(h.first,8);
            if(!fault&&slot==poolSlot&&sg&&at::material(sg,q))
                {
                    auto bound=mg::ptr(q.params,8*q.slot);
                    auto other=mg::pool::seh_find(atlasKey,fault);
                    auto control=mg::pool::seh_find(mg::black,fault);
                    auto vestSlot=mg::pool::seh_find(mg::vest,fault);
                    if(!fault) logf("RESIDENT selected=%llx private=%llx stock=%llx vest=%llx",mg::ptr(slot,0),mg::ptr(other,0),mg::ptr(control,0),mg::ptr(vestSlot,0));
                    logf("ALBEDO view slot=%llx value=%llx bound=%llx field=%u taggedMatch=%d",slot,mg::ptr(slot,0),bound,q.slot,bound==(slot|0x8000000000000000ULL));
                }
        }
        if(side==0x150)main=one&&colorsFound.load()&&colorRequests.load()&&stable&&k==mg::current11().kit&&mask==7;
    }
    return main&&t.gen.live(t.ped)&&mg::ptr(t.ped,40)==t.dh;
}
}

struct Saved11 { mg::Receipt r; uintptr_t scratch; stream10::Table* table; at::Target target; };
Saved11 saved11[mg::limit11]{};
bool retained11(){
    if(ai::g_items.size()!=mg::leg11||mg::shared||mg::receipt.pending||mg::selected||mg::color||mg::retiring||mg::img.file||mg::img.id>=0||
       !ai::g_host_wait.empty()||!ai::g_host_used.empty()||ai::g_rm.st)return false;
    ai::Lock lock;ai::Cat cat{};
    if(!lock.held||!ai::cat_read(cat))return false;
    for(unsigned j=0;j<mg::leg11;j++){
        auto& prior=saved11[j];auto& r=prior.r;
        auto a=ai::added(r.kit);uint16_t refs=0;
        auto p=ai::cat_find(cat,r.kit,&refs);
        if(!prior.table||!prior.scratch||!r.pending||r.kit!=mg::batch[j].kit||!p||refs!=1||!a||!a->in_cat||
            !a->held.empty()||a->files.size()!=3||!r.copy.same(p)||!r.original.same(ai::cat_find(cat,mg::donor)))return false;
        for(auto& f:a->files)if(!ai::matches(f.str,f.m.raw,1))return false;
    }
    uint16_t refs=0;
    return ai::cat_find(cat,mg::parentKit,&refs)&&refs==saved11[0].r.refs+mg::leg11;
}
struct Trial {
    uint32_t lead=0;
    int resident=0, problem=0;
    RetireProof life{};
    uint64_t nextAudit=0;
    unsigned drainedEntries=0;
    const mg::Arm* arm=nullptr;
    mg::Record original{};
    bool initial=false,inserted=false,asked=false,deleted=false,dropRequested=false,observed=false;
    uint64_t retireAt=0,stable=0;
    std::map<uintptr_t,std::array<uintptr_t,4>> others;
    Phase phase=start;
    H me{},copy{};
    uintptr_t player=0, actor=0;
    SpawnTask job{};
    std::unique_ptr<const Items> before, wanted;
    uint32_t generation=0, coll=0xffffffff, frame=0;
    std::pair<uint64_t,uint64_t> request{};

    uint64_t began=0, until=0, last=0, viewAt=0;
    bool interrupted=false, canReplay=false, parked=false, beforeEquip=false;
    bool retryCandidate=false, auditPending=false;
    uint64_t checkedAt=0;
    int view=0;
    bool ok=false,clean=false, uncertain=false, announced=false;
    bool worldSame()const{

        return before && me.valid() && player && same_h(me,real_player_ped()) &&
            real_player_ptr()==player && ped_ptr_by_handle(me)==player &&
            lead && played_character()==lead && story_model(lead,player) &&
            generation==g_load_over_gen && wd_exact_same(*before,capture(me));
    }
    bool owner()const{
        return job.key && in_owner_script(job.prog) && cur_script_key()==job.key;
    }
    bool distinct()const{
        auto current=real_player_ped();
        auto ptr=real_player_ptr();
        return actor && actor!=player && ptr && ptr!=actor && current.valid() &&
            copy.valid() && !same_h(copy,current) && !same_h(copy,me) &&
            ped_ptr_by_handle(copy)==actor && sk_model_of(actor)==CC_DOLL_MODEL &&
            same_h(entity_guid(actor),copy) && exists(copy);
    }
    // Editor key and fill via its per-frame native only. No persistent lights.
    uint32_t litFrame=~0u,lightPairs=0;
    bool light14(){
        if(viewer){
            if(!valid()||!identity()||!saveClear())return false;
            const auto pic=frames();
            if(litFrame!=pic){litFrame=pic;++lightPairs;}
            return true;
        }
        if(!g_cv.on||!valid()||!identity()||!saveClear())return false;
        auto pic=frames();if(litFrame==pic)return true;
        litFrame=pic;++lightPairs;
        const float lamp=1600.f;
    const float h = g_cv.head.load() + 0.5f, h2 = g_cv.head.load() - 0.9f;
    const vise::Vec3 key{g_cv.tx.load() + std::cos(h) * 1.6f, g_cv.ty.load() + std::sin(h) * 1.6f, g_cv.tz.load() + 0.7f};
    const vise::Vec3 fill{g_cv.tx.load() + std::cos(h2) * 1.8f, g_cv.ty.load() + std::sin(h2) * 1.8f, g_cv.tz.load() + 0.15f};

        vise::NativeCall nc{};
        nc.push_vec3(key);
        nc.push_i32(255), nc.push_i32(244), nc.push_i32(230);
        nc.push_f32(6.f), nc.push_f32(lamp);
        if(!call(0xF206D80B2D261FB3ULL, nc))return false;
        vise::NativeCall n2{};
        n2.push_vec3(fill);
        n2.push_i32(214), n2.push_i32(224), n2.push_i32(255);
        n2.push_f32(6.f), n2.push_f32(lamp * 0.45f);
        return call(0xF206D80B2D261FB3ULL, n2);
    }
    bool marked=false;
    uint64_t exactAt=0,traceAt=0,readAt=0;
    unsigned observations=0;
    bool claim(){
        actor=ped_ptr_by_handle(copy);
        single_spawning=false;
        if(!distinct()||g_editor_peds.count(actor)||g_copies.count(actor)||gt_copy_of(actor,false))return false;
        if(!life.pin(copy,actor,player,arm->kit))return false;
        g_editor_peds[actor]=0;
        marked=true;
        logf("single marked %llx gateSkip=%d owner=%u",actor,gt_copy_skip(actor),job.key);
        return true;
    }
    bool valid()const{return marked && life.current(copy,actor) && g_editor_peds.count(actor) && gt_copy_skip(actor) && distinct() && worldSame() && quiet();}
    void release(){
        if(coll_valid(coll)){coll_release(coll);coll=0xffffffff;}
        request={};
    }
    void hold(const char* why){
        cameraOff();at::stop();phase=held;
        labtrial::row::st=labtrial::row::R_STUCK;
        logf("R_STUCK %s copy=%d hosts=%zu waiting=%zu image=%d",why,copy.valid(),ai::g_host_used.size(),ai::g_host_wait.size(),mg::img.id);
    }
    bool crowd(bool first,bool* changedOut=nullptr){
        RawPool pool{};uintptr_t pp=0;
        if(!rd(g_base+RVA_PED_POOL,pp)||!rd(pp,pool)||!pool.storage||!pool.slots||!pool.mask||
           !pool.capacity||pool.capacity>16384||pool.stride<0x40||pool.stride>0x4000)return false;
        unsigned same=0,changed=0,n=0;
        for(unsigned i=0;i<pool.capacity;++i){
            uint32_t tag=0;if(!rd(pool.slots+4*i,tag))return false;
            if((tag&pool.mask)!=pool.mask)continue;
            uintptr_t p=pool.storage+size_t(i)*pool.stride,dh=0;
            if((p==actor&&marked)||p==player)continue;
            if(!rd(p+40,dh))return false;
            if(!dh)continue;
            uintptr_t table=0;if(!rd(dh+0x300,table))return false;
            if(!table)continue;
            ++n;
            uintptr_t row=0;if(!rd(table,row))return false;
            auto x=std::array<uintptr_t,4>{tag,dh,table,row};
            if(first)others[p]=x;
            else if(others.count(p)&&others[p][0]==tag){
                if(x==others[p])++same;else ++changed;
            }
        }
        logf("crowd live=%u initial=%zu same=%u changed=%u",n,others.size(),same,changed);
        if(changedOut)*changedOut=changed!=0;
        return !changed;
    }
    bool donor(bool first){
        ai::Lock lock;ai::Cat c{};
        if(!lock.held||!ai::cat_read(c))return false;
        auto p=ai::cat_find(c,mg::donor);
        return first?(original.read(p)&&mg::validate(original.item.data(),original.state.data())):original.same(p);
    }
    bool pausedAtStart=false;
    void finish(uint64_t ms,bool success,const char* why){
        if(phase>=drain)return;
        // A timeout or focus loss before the survey passed has no new
        // resources to retire. Preserve an existing replay or parked batch.
        if(!success && phase==start && !initial && !uncertain &&
           (!strcmp(why,"session")||!strcmp(why,"save guard")||!strcmp(why,"preflight")) &&
           labtrial::row::st==labtrial::row::R_IDLE && !mg::shared){
            pausedAtStart=true;
            aborting=true;
            return;
        }
        if(!success){
            using namespace modmee::models;
            if(!strcmp(why,"residency")) problem=Timeout+resident;
            else if(aborted12 || g_bs_sv==1 || g_bs_sq==1 || !strcmp(why,"save guard")) problem=Save;
            else if(!strcmp(why,"readback") || !strcmp(why,"preload mismatch")) problem=Readback;
            else if(!strcmp(why,"crowd changed"))problem=SceneChanged;
            // No re-use after an actual mismatch, failed equip or handoff.
            retryCandidate=(phase==settling||phase==showing||
                ((phase==waiting||phase==dressing)&&!at::target.ped))&&
                (!strcmp(why,"session")||!strcmp(why,"save guard")||!strcmp(why,"save or unavailable")||
                 !strcmp(why,"crowd changed"));
        }
        logf("photo stop %s phase=%d",why,int(phase));
        // Only a session interruption of an already verified preview may
        // reuse the normal replay path, after cleanup has proved retirement.
        interrupted=phase==showing && observed && !success && !strcmp(why,"session");
        beforeEquip=phase==dressing && !success && !at::target.ped &&
            (!strcmp(why,"parent changed")||!strcmp(why,"session")||!strcmp(why,"save guard"));
        ok=success;phase=drain;until=ms+14000;traceAt=0;
        cameraOff();at::stop();
    }
    void slots(const char* label){
        for(const auto& x:ai::borrowed){
            uint32_t actual=0;uint8_t bit=0;
            const bool read=ai::slot_get(x.slot,&actual,&bit);
            logf("single %s slot=%u loaded=%d read=%d handle=%u/%u import=%u/%u original=%u/%u restored=%d",
                label,x.slot,imp::seh_loaded(x.slot),read,actual,unsigned(bit),x.raw,unsigned(x.tag),x.prior,unsigned(x.priorTag),
                read&&actual==x.prior&&bit==x.priorTag);
        }
    }
    // No editor, spawn, camera, apply, callback, handle swap, return, remove or upload.
    unsigned observedRefs=0;
    uintptr_t ownerKey=0;
    int leg=0;
    bool noLoan()const{
        return !asked&&!mg::texture&&mg::img.id<0&&!mg::img.file&&!at::target.asset&&
            !mg::shared&&
            ai::borrowed.empty()&&ai::g_host_used.empty()&&ai::g_host_wait.empty()&&!ai::g_rm.st;
    }
    void inspect(uint64_t id,const char* label){
        uint32_t sz=0;uintptr_t tab=0;
        if(!rd(g_base+0xa9e8ef8,sz)||sz==0||sz>65536||(sz&(sz-1))||!rd(g_base+0xa9e8f00,tab)||!tab)return;
        for(unsigned j=0;j<sz&&j<64;j++){
            uintptr_t p=tab+0x190ull*(((id>>7)+j)&(sz-1));
            uint8_t b[400]{};
            if(!safe_read(p,b,sizeof b))return;
            bool stop=false;
            for(unsigned i=0;i<16;i++){
                if(b[i]==128)stop=true;
                uint64_t v[3];memcpy(v,b+16+i*24,24);
                if(b[i]==(id&127)&&v[0]==id){if(!memcmp(v+1,stream10::payload,16))stream10::witness|=id==mg::source?1u:id==mg::reserved?2u:0u;logf("META %s key=%llx payload=%llx/%llx",label,id,v[1],v[2]);return;}
            }
            if(stop){if(id==stream10::names[0])stream10::witness|=4u;logf("META %s key=%llx absent",label,id);return;}
        }
    }
    int statusOne(uint64_t id,const char* label){
        uint32_t local=0,str=0,handle=0;uint8_t bit=0;
        if(!imp::seh_slot(4,0,id,&local,&str))return -2;
        if(local==imp::BAD_LOCAL||str==imp::BAD_STR){logf("SLOT %s name=%llx unavailable",label,id);return -1;}
        if(!ai::slot_get(str,&handle,&bit))return -2;
        const int live=imp::seh_loaded(str);
        logf("SLOT %s name=%llx local=%x str=%u raw=%u bit=%u loaded=%d",label,id,local,str,handle,unsigned(bit),live);
        return live;
    }
    int show(const char* label){
        inspect(mg::source,"donor");inspect(mg::reserved,"host");inspect(arm->mesh,"private");
        int donorState=statusOne(mg::source,"donor");
        statusOne(mg::reserved,"host");
        auto a=ai::added(arm->kit);
        if(!a){statusOne(arm->mesh,"private");return donorState;}
        int loaded=0;
        for(auto& f:a->files){
            int state=statusOne(f.m.h64,f.stem.c_str());
            if(state<0)return -1;
            loaded+=state==1;
        }
        logf("PRIVATE %s loaded=%d files=%zu noLoan=%d",label,loaded,a->files.size(),noLoan());
        return loaded;
    }
    uintptr_t retiredHandler()const{
        if(!arm||!actor||actor!=life.actor||life.player!=player||life.kit!=arm->kit)return 0;
        const auto& t=at::target;
        // An interruption before equip has a birth record but no material target.
        if(!t.ped)return (!t.player&&!t.dh&&!t.asset)?life.dh:0;
        return t.ped==actor&&t.player==player?t.dh:0;
    }
    // Parking preserves the old proof, resources and identities. Only a
    // completed removal qualifies. Resuming always starts in drain.
    bool parkAudit(bool callbacks,bool cam){
        if(!retryCandidate||!initial||uncertain||!arm||!actor||!life.erased||
           !callbacks||!cam||job.active||marked||copy.valid()||coll_valid(coll)||
           !noLoan()||waitingAssets||!stream10::isolated||stream10::active.load()||
           stream10::installed||stream10::mapping||stream10::watching||
           at::installed||at::busy.load()||at::enabled.load()||at::unknownExposure.load()||
           !retiredHandler()||
           !mg::receipt.pending||mg::selected!=arm)return false;
        checkedAt=nextAudit=0;
        auditPending=true;
        return true;
    }
    void cleanup(uint64_t ms){
        if(phase!=drain)return;
        cameraOff();
        if(!stream10::off()||!identity(true)){if(ms>=until)hold("cleanup aborted");return;}
        if(mg::shared||labtrial::row::st==labtrial::row::R_STUCK)return hold("prior hold");
        const bool trace=ms>=traceAt||ms>=until;
        const bool callbacks=at::drained(),cam=cameraGone(),load=in_load();
        const bool saves=!load&&saveClear(),allowed=saves&&labtrial::allowed();
        if(!saves||aborted12){aborted12=true;ok=false;}
        const bool quietWorld=labtrial::row::quiet_world();
        if(trace){
            traceAt=ms+5000;
            logf("single drain copy=%d own=%d camGone=%d busy=%u active=%d allowed=%d load=%d asked=%d pending=%d image=%d",copy.valid(),owner(),cameraGone(),at::busy.load(),at::installed,labtrial::allowed(),in_load(),asked,mg::receipt.pending,mg::img.id);
            logf("single guards entries=%u matching=%u drained=%d savesClear=%d quiet=%d marked=%d job=%d coll=%d erased=%d rm=%d hostWait=%zu drop=%d",
                 at::entries.load(),at::seen.load(),callbacks,saves,quietWorld,marked,job.active,coll_valid(coll),life.erased,ai::g_rm.st,ai::g_host_wait.size(),dropRequested);
            slots("drain");
        }
        if(ms>=until&&parkAudit(callbacks,cam))return;
        if(ms>=until||uncertain)return hold("cleanup incomplete");
        if(!callbacks||!cam||load||!allowed||!quietWorld||drainedEntries!=at::entries.load()){
            retireAt=0;drainedEntries=at::entries.load();return;
        }
        if(job.active){
            int r=spawn_poll(job,copy,1e30);
            if(r<0)return hold("spawn uncertain");
            if(!r)return;
            if(!claim())return hold("late claim");
        }
        if(copy.valid()||coll_valid(coll)){
            if(copy.valid()?!owner():cur_script_key()!=ownerKey)return;
            release();
            if(copy.valid()){
                if(!marked||!life.current(copy,actor)||!distinct()||!life.compatible()||
                   !saveClear()||!removed(copy,actor))return hold("actor not confirmed removed");
                life.erased=true;
                doll_forget(actor);marked=false;copy={};logf("photo removed copy");
            }
        }
        if(!noLoan()||!cameraGone()||coll_valid(coll)||job.active||marked||copy.valid()||!at::drained())return;
        if(initial && (!retryCandidate || !nextAudit)){
            logf("REQUEST end world=%d donor=%d crowd=%d reserved=%d noLoan=%d",worldSame(),donor(false),crowd(false),mg::receipt.pending,noLoan());
        }
        if(waitingAssets && initial && !actor && !marked && !copy.valid() && !job.active &&
           !coll_valid(coll) && noLoan() && !uncertain && cam && callbacks && quietWorld &&
           saves && allowed && !stream10::active.load() && !stream10::isolated &&
           !at::installed && !at::enabled.load() && mg::receipt.pending && mg::selected==arm &&
           mg::check32() && donor(false) && worldSame() && crowd(false) && stream10::sample(false)>=0){
            logf("Retaining verified mesh requests for a same-model retry");
            parked=true;phase=held;return;
        }
        if(ok&&!aborted12&&initial&&mg::leg11+1<mg::limit11&&life.erased&&noEntity(life.h)&&worldSame()&&donor(false)&&crowd(false)&&
           callbacks&&cam&&saves&&allowed&&quietWorld&&stream10::isolated&&!stream10::active.load()&&!at::busy.load()&&
           !at::installed&&!at::enabled.load()&&at::target.ped==actor&&mg::receipt.pending&&mg::selected==arm){
            if(!mg::item_ok(true)){
                if(!retireAt)retireAt=ms;
                if(ms-retireAt<1800)return;
                return hold("retained catalogue");
            }
            logf("SWEEP baseline %s removed=1 callbacks=0 camera=0 world=1 donor=1 crowd=1",arm->command);
            phase=done; return;
        }
        if(beforeEquip && !uncertain && initial && life.erased && !at::target.ped &&
           !life.birth.live(actor) && noEntity(life.h) && callbacks && cam && saves &&
           allowed && quietWorld && worldSame() && donor(false) && crowd(false) &&
           stream10::isolated && !stream10::active.load() && !at::busy.load() &&
           !at::installed && !at::enabled.load() && mg::receipt.pending && mg::selected==arm &&
           mg::check32() && stream10::sample(false)==3){
            logf("Retired unequipped preview, verified all assets for retry");
            aborted12=false;canReplay=true;phase=held;return;
        }
        if(interrupted && !aborted12 && !uncertain && initial && life.erased &&
           !life.birth.live(actor) && noEntity(life.h) && callbacks && cam && saves &&
           allowed && quietWorld && worldSame() && donor(false) && crowd(false) &&
           stream10::isolated && !stream10::active.load() && !at::busy.load() &&
           !at::installed && !at::enabled.load() && at::target.ped==actor &&
           mg::receipt.pending && mg::selected==arm && mg::check32() && stream10::sample(false)==3){
            logf("PLAY24 cancelled preview retired, keep verified kit for replay");
            canReplay=true;phase=held;return;
        }
        if(retryCandidate){
            // A changed crowd invalidates the preview. Only establish a new
            // baseline after deletion, with no private kit left in the scene.
            // A retry must pass normal preflight, both views and handoff again.
            if(checkedAt && ms-checkedAt<300)return;
            if(nextAudit && ms<nextAudit)return;
            nextAudit=ms+200;
            if(!retryClean(callbacks,cam,saves,allowed,quietWorld)){
                checkedAt=0;
                return;
            }
            if(!checkedAt){
                others.clear();
                if(crowd(true))checkedAt=ms;
                return;
            }
            if(!crowd(false)){checkedAt=0;return;}
            logf("Retired preview verified twice, retry same kit problem=%d",problem);
            aborted12=false;canReplay=true;phase=held;return;
        }
        hold("retaining private registrations until process exit");
    }
    bool retryClean(bool callbacks,bool cam,bool saves,bool allowed,bool quietWorld){
        if(!initial||uncertain||!arm||!actor||!life.erased||!noEntity(life.h)||life.birth.live(actor)||
           !callbacks||!cam||!saves||!allowed||!quietWorld||!worldSame()||!noLoan()||!donor(false)||
           job.active||coll_valid(coll)||marked||copy.valid()||waitingAssets||
           !stream10::isolated||stream10::active.load()||stream10::installed||stream10::mapping||
           stream10::watching||at::busy.load()||at::installed||at::enabled.load()||at::unknownExposure.load()||
           !retiredHandler()||
           !mg::receipt.pending||mg::selected!=arm||!mg::check32()||
           stream10::sample(false)!=3||!stream10::prepared12())return false;
        at::RetiredKit gone{arm->kit,stream10::mesh,retiredHandler()};
        return at::survey(player,&gone)&&!in_load()&&saveClear()&&worldSame()&&noEntity(life.h);
    }
    bool begin(uint32_t kit,uint64_t ms){
        wanted=std::make_unique<const Items>(Items{{kit,WD_BASE}});
        coll=coll_new();if(!coll_valid(coll))return false;
        int refused=0;insert_items(coll,*wanted,&refused,nullptr);
        if(refused||!wd_exact_same(*wanted,coll_items(coll))||!internal_request(coll))return false;
        request=coll_request_id(coll);
        stable=ms;readAt=0;observations=0;phase=dressing;
        logf("REQUEST kit=%08x id=%llx/%llx owner=%llu",kit,request.first,request.second,uint64_t(ownerKey));
        return request.first||request.second;
    }
    void step(uint64_t ms){
        if(phase>=drain)return;
        if(mg::shared||labtrial::row::st==labtrial::row::R_STUCK)return finish(ms,false,"prior");
        if(aborting||ms<last||ms-began>=44000||!identity())return finish(ms,false,"session");
        last=ms;
        if(aborted12||!saveClear()){aborted12=true;return finish(ms,false,"save guard");}
        if(phase==start){
            if(!g_base||!g_pool_ok||!g_req_ok||!g_spawn_ok||!labtrial::row::quiet_world())return;
            if(!saveClear()||!labtrial::allowed()||!quiet()||(g_who_played!=PERSCHAR_LUCIA && g_who_played!=PERSCHAR_JASON)){stable=0;return;}
            if(!stable)stable=ms;
            static bool readyLogged=false;
            if(!readyLogged){logf("CATALOGUE people=%zu",g_people.size());readyLogged=true;}
            const WdSlice slice{wd_ms, wd_ms()+2.0};
            wd_slots_tick(400,slice);
            if(g_wd_slots_done && !slice.expired())wd_kits_tick(150,slice);
            if(!slice.expired())wd_places_build(slice);
            if(!slice.expired())wd_extra_build(slice);
            if(!g_wd_extra_done||ms-stable<((reuse||waitingAssets||mg::leg11)?350:2500)||!cur_script_key()||!prog_frequent())return;
            std::string why;
            lead=g_who_played;me=real_player_ped();player=real_player_ptr();generation=g_load_over_gen;
            before=std::make_unique<const Items>(capture(me));
            logf("single2 profile=%d hooks=%d routine=%d target=%d",at::profile(*arm)!=nullptr,g_host.has_hooks(),at::knownSetup(),at::target.asset!=nullptr);
            const char* failed=nullptr;
            if(before->size()<8||before->size()>255||contains(*before,arm->kit)||contains(*before,mg::donor))failed="outfit";
            else if(!worldSame())failed="player changed";
            else if(reuse || waitingAssets){
                if(mg::selected!=arm || !mg::receipt.pending)failed="registration";
                else if(!mg::check32())failed="ownership";
                else if(reuse ? !stream10::isolated : (stream10::isolated || stream10::sample(false)<0))failed="residency";
            }else if(!labtrial::row::lab_idle(why))failed="busy";
            if(!failed){
                if(!imp::build_ok(why)||!mg::abi())failed="build";
                else if(!at::available(*arm))failed="material";
                else if(!donor(true))failed="donor";
                else if(!crowd(true))failed="bystanders";
                else if(!cameraGone())failed="camera";
                else if(look_body_place(0x3f50f104u))failed="occupied";
            }
            if(failed){
                logf("preflight items=%zu check=%s replay=%d waiting=%d why=%s",before->size(),failed,reuse,waitingAssets,why.c_str());
                return finish(ms,false,"preflight");
            }
            if(!at::survey(player)){stable=0;return;}
            initial=true;
            ownerKey=cur_script_key();
            if(waitingAssets){
                if(!ownerKey||!noLoan()||!donor(false)||!worldSame()||!saveClear())
                    return finish(ms,false,"resume gate");
                stable=ms;readAt=ms;phase=upload;return;
            }
            if(reuse){
                if(!ownerKey||!noLoan()||!donor(false)||!worldSame()||!saveClear()||stream10::sample(false)!=3)
                    return finish(ms,false,"replay gate");
                stable=ms;readAt=ms+200;phase=upload;return;
            }
            if(!noLoan()||ai::seh_uses64(4)!=1||ai::added(arm->kit)||!ownerKey)return finish(ms,false,"starting guard");
            show("before");
            if(statusOne(arm->mesh,"private")!=-1)return finish(ms,false,"name collision");
            if(!stream10::mountColor()||!saveClear()||!identity()||!worldSame()||!donor(false))return finish(ms,false,"pool");
            mg::selected=arm;
            mg::color=arm->stock;
            if(!mg::item_ok(false))return finish(ms,false,"catalogue conflict");
            ai::add(std::string(arm->command)+"-f");
            auto a=ai::added(arm->kit);
            if(!a||!a->in_cat||!noLoan()||!mg::item_ok(true)||!mg::hosts(*a,true)||!donor(false)||!worldSame()||!saveClear()||!identity())return finish(ms,false,"new registration declined");
            if(!stream10::direct())return finish(ms,false,"direct declined");
            waitingAssets=true;stable=ms;readAt=ms+50;phase=upload;return;
        }
        if(!saveClear()||!labtrial::allowed()||!quiet()||!labtrial::row::quiet_world()||!worldSame()||!noLoan())return finish(ms,false,"world");
        if(phase==upload){
            if(cur_script_key()!=ownerKey||ms<readAt)return;
            if(waitingAssets&&!stream10::submitted){
                if(!identity()||!saveClear()||!mg::check32()||!donor(false))return;
                if(!stream10::submitOnce()){
                    waitingAssets=false;return finish(ms,false,"stream request declined");
                }
                stable=ms;readAt=ms+150;return;
            }
            readAt=ms+(ms-stable<1200?150:600);
            int n=stream10::sample(false);
            logf("DIRECT resident=%d/3 age=%llu",n,ms-stable);
            if(n>=0 && n<=3)resident=n;
            if(n<0)return finish(ms,false,"preload mismatch");
            if(n!=3 && ms-stable>=(n?12000:8000))return finish(ms,false,"residency");
            if(n!=3)return;
            if(!stream10::prepared12())return finish(ms,false,"preload mismatch");
            if(!mg::check32()||!donor(false)||(!reuse && !stream10::resolveTable())||!at::knownSetup()||!cameraReady())return finish(ms,false,"selection gate");
            waitingAssets=false;
            logf("photo world player=%llx count=%zu donor verified",player,before->size());
            auto pos=coords_of(me);
            if(!std::isfinite(pos.x+pos.y+pos.z)||(!pos.x&&!pos.y&&!pos.z))return finish(ms,false,"location");
            pos.z+=4.f;phase=waiting;
            single_spawning=true;auto error=spawn_ped(CC_DOLL_MODEL,pos,0.f,job);
            if(!error.empty()||!job.active){single_spawning=false;return finish(ms,false,"spawn");}
            return;
        }
        if(!saveClear())return finish(ms,false,"save or unavailable");
        if(!labtrial::row::quiet_world()||!labtrial::allowed()||!quiet()||!worldSame())return finish(ms,false,"world");
        if(phase==waiting && job.active){
            int r=spawn_poll(job,copy,1e30);
            if(!r)return;
            if(r<0)return hold("spawn");
            if(!claim())return hold("copy ownership");
            logf("photo copy=%llx owner=%u",actor,job.key);
        }
        if(!valid())return finish(ms,false,"actor");
        if(!owner() && phase<=dressing)return;
        if(phase==waiting){
            if(!prepare(copy)||!valid())return finish(ms,false,"prepare");
            if(!noLoan()||!donor(false))return finish(ms,false,"stock gate");
            ownerKey=cur_script_key();
            if(!stream10::install()||!begin(arm->kit,ms))return finish(ms,false,"private request");
            logf("photo requested");phase=dressing;return;
        }

        if(phase==dressing){
            if(request!=coll_request_id(coll))return finish(ms,false,"stale");
            if(!request_loaded(request)){exactAt=0;return;}
            // Keep this collection alive. Under the catalogue lock observe the parent,
            // without ever writing its count or substituting a new baseline.
            uint16_t refs=0;
            unsigned expected=0;
            {
                ai::Lock lock;
                ai::Cat cat;
                if(!lock.held||!ai::cat_read(cat)||!ai::cat_find(cat,mg::parentKit,&refs))return;
                expected=mg::expectedParent(cat);
            }
            if(ms>=readAt){logf("PARENT refs=%u expected=%u age=%llu",unsigned(refs),expected,ms-stable);readAt=ms+500;}
            // The wardrobe may hold an additional reference throughout the collection lifetime.
            // Only observe it; never change the receipt or release anyone else's reference.
            if(!expected|| (refs!=expected && refs!=expected+1)){
                // Collections can overlap briefly. Wait for the exact
                // verified count again before starting the stability clock.
                exactAt=0;
                if(ms-stable<6500)return;
                return finish(ms,false,"parent changed");
            }
            if(!exactAt||refs!=observedRefs){exactAt=ms;observedRefs=refs;}
            if(ms-exactAt<(refs==expected?300:2200))return;
            exactAt=0;
            if(!donor(false)||!wd_exact_same(*wanted,coll_items(coll)))return finish(ms,false,"ownership");
            bool changed=false;
            if(!crowd(false,&changed))return finish(ms,false,changed?"crowd changed":"ownership");
            logf("WARDROBE ready=1 miss=%u fallback=%u",stream10::misses.load(),stream10::hits.load());
            if(stream10::sample(false)!=3||!mg::wear_verified31(observedRefs)||!valid()||!noLoan()||!at::watchStock(actor)||!life.compatible()||!equip(copy,request))return finish(ms,false,"apply");
            release();phase=settling;stable=ms;return;
        }
        const auto live=capture(copy);
        const bool exact=live.size()==1 && wanted->size()==1 && wd_exact_same(*wanted,live);
        if(!exact){exactAt=0;observations=0;}
        else {if(!exactAt)exactAt=ms;++observations;}
        if(!noLoan())return hold("unexpected resource");
        bool matched=exact&&stream10::selected();
        if(phase==settling){
            if(ms>=readAt){
                readAt=ms+800;at::report();
                logf("single read count=%zu kit=%08x variant=%08x expected=%08x exact=%d calls=%u marked=%d",live.size(),live.empty()?0:live[0].h,live.empty()?0:live[0].v,arm->kit,exact,at::seen.load(),marked);
            }
            if(!owner())return;
            if(ms-stable<6000&&(!exact||!exactAt||ms-exactAt<1800||observations<12))return;
            logf("single settled %llu ms observations=%u",exactAt?ms-exactAt:0,observations);
            slots("settle");
            if(!exactAt||ms-exactAt<1800||observations<12)return finish(ms,false,"not stable");
            logf("private match exact=%d calls=%u observed=%d",exact,at::seen.load(),matched);
            at::logStock();at::report();
            if(!matched||!exact||!valid())return finish(ms,false,"readback");
            bool changed=false;
            if(!crowd(false,&changed))return finish(ms,false,changed?"crowd changed":"readback");
            if(!reveal(copy))return finish(ms,false,"readback");
            observed=matched;phase=showing;viewAt=ms;frame=frames();
        }
        if(!observed&&matched){
            at::report();observed=true;
            logf("stock later target observed");
        }
        if(!exact||!valid()||(observed&&!matched))return finish(ms,false,"lost");
        if(view==2){
            if(!owner())return;
            if(!cameraGone()||!at::drained()||!stream10::off())return;
            if(!valid()||!stream10::published13()||!worldSame()||!donor(false)||!saveClear()||
               !life.current(copy,actor)||!receive||!receive(me,copy,actor,job.prog,job.key))
                return finish(ms,false,"handoff refused");
            logf("PLAY21 handed verified character to the body swap actor=%llx",actor);
            g_editor_peds.erase(actor);marked=false;copy={};delivered=true;phase=done;
            return;
        }
        // Advance on verified frames in both views. Do not spend an extra
        // 2.2 seconds in each still after its material and lighting checks.
        if(announced || ms-viewAt>=2600){
            if(!announced)return finish(ms,false,"no fresh frames");
            if(++view==2){cameraOff();at::stop();return;}
            frame=frames();viewAt=ms;announced=false;lightPairs=0;
        }
        if(!aim(actor,view))return finish(ms,false,"camera");
        if(!light14())return finish(ms,false,"light failed");
        if(!announced && ms-viewAt>=400 && frames()-frame>=5){
            if(lightPairs<4||!stream10::published13()){
                if(ms-viewAt>=1500)return finish(ms,false,"material not published");
                return;
            }
            logf(viewer?"F5 verified frames=%u":"LIGHT native pairs=%u",lightPairs);
            logf("MATERIAL confirmed leg=%u key=%llx lists=4 lods=3",stream10::order14[mg::leg11],stream10::atlasKey);
            logf("photo ready %s tick=%llu",angle[view],(unsigned long long)ms);announced=true;
        }
    }
};

Trial trial;
vise_handle_t tickHandle{};
bool started=false;
bool busy(){return started && trial.phase!=done;}
void stepLocked(){
    if(!g_log)return;
    if(trial.phase==held||trial.phase==done){
        static uint64_t again=0;
        const auto now=GetTickCount64();
        if(now>=again&&identity()){
            again=now+1000;
            at::logStock();
            bool unloaded=!in_load();
            bool safe=unloaded&&saveClear()&&labtrial::allowed()&&labtrial::row::quiet_world();
            bool gone=!trial.copy.valid()&&!trial.job.active&&!trial.marked&&!coll_valid(trial.coll)&&
                (!trial.life.actor||(trial.life.erased&&noEntity(trial.life.h)));
            bool stopped=stream10::off()&&!at::installed&&!at::busy.load()&&!at::enabled.load()&&cameraGone();
            logf("CLOSE tick=%llu safe=%d unloaded=%d gone=%d stopped=%d noLoan=%d world=%d donor=%d held=%d entries=%u",now,safe,unloaded,gone,stopped,trial.noLoan(),safe&&(!trial.initial||trial.worldSame()),safe&&(!trial.initial||trial.donor(false)),trial.phase==held,at::entries.load());
        }
        return;
    }
    try {
        const auto ms=GetTickCount64();
        if(!started){
            if(!approved)return;
            static uint64_t next=0;
            if(ms<next)return;
            next=ms+150;
            if(g_base && g_pool_ok && g_req_ok && g_spawn_ok && (g_who_played==PERSCHAR_LUCIA || g_who_played==PERSCHAR_JASON) &&
               !in_load() && labtrial::row::quiet_world() && saveClear() && labtrial::allowed()){
                static uint64_t nextReady=0;
                if(ms>=nextReady){logf("mat21 player ready savesClear=1 tick=%llu",ms);nextReady=ms+1000;}
            }
            if(!ticket(2))return;
            if(!std::filesystem::exists(mg::path32/L"pack"/L"verified.txt"))return;
            if(!identity() || !g_base || !g_pool_ok || !g_spawn_ok || !g_req_ok ||
               (g_who_played!=PERSCHAR_LUCIA && g_who_played!=PERSCHAR_JASON) || !labtrial::allowed() || !saveClear() ||
               !labtrial::row::quiet_world() || !quiet())return;
            started=true;
            if(trial.phase==drain){
                if(trial.arm!=&mg::current11())return trial.hold("changed retry slot");
                trial.until=ms+14000;
                logf("Resuming retirement checks without a new preview");
            }else trial.arm=&mg::current11();
            logf("SWEEP start %s kit=%08x key=%llx",trial.arm->command,trial.arm->kit,trial.arm->stock);
            trial.began=ms;
            logf("mat21 begin %s pid=%lu",trial.arm->name,GetCurrentProcessId());
        }
        if(g_bs_sv==1||g_bs_sq==1)aborted12=true;
        trial.step(ms);
        trial.cleanup(ms);
        if(delivered)return;
        if(trial.phase==done){
            using namespace stream10;
            if(aborted12||!identity()||!saveClear()||!trial.worldSame()||!trial.noLoan()||!cameraGone()||!at::drained()||!off()||mg::leg11+1>=mg::limit11)return trial.hold("baseline failed");
            saved11[mg::leg11]={mg::receipt,mg::scratchAddress,isolated,at::target};
            mg::receipt={};mg::scratchAddress=0;mg::selected=nullptr;mg::color=0;
            at::target={};isolated=nullptr;expectedInfo=poolSlot=0;
            misses=0;hits=0;colorsFound=0;colorRequests=0;constructed=0;supplied=0;witness=0;
            for(unsigned i=0;i<3;i++){loc[i]=str[i]=raw[i]=0;mesh[i]=0;}
            ++mg::leg11;names=variants11[order14[mg::leg11]];atlasKey=mg::current11().stock;
            if(!retained11())return trial.hold("prior receipt");
            Trial fresh{};fresh.arm=&mg::current11(); fresh.began=ms;trial=std::move(fresh);
            logf("SWEEP start %s kit=%08x key=%llx",trial.arm->command,trial.arm->kit,trial.arm->stock);
        }
    }catch(...){trial.hold("exception");}
}
}

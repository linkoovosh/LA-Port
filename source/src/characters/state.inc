// Included inside namespace ai. Immutable Mage arm definition and pre-insert scratch state.
// A dictionary name identifies an upload, never a streamable wardrobe dependency.
namespace mage {
struct Arm {
    const char* name;
    const char* command;
    uint32_t kit;
    const char* stem;
    uint64_t mesh;
    const char* file;
    uint32_t crc;
    uint64_t stock;
    uint32_t preset;
};
#include "arms.inc"
const Arm* selected=nullptr;
uintptr_t texture=0;
uint64_t color=0;
uint64_t host=0;
constexpr uint32_t donor=0x28948af1u;
constexpr uint64_t source=0xc30393e5c8e08503ULL;
constexpr uint64_t black=0x2e67967223889f9dULL;
constexpr uint64_t vest=0xa78721bb49dcbe80ULL;
constexpr uint64_t normal=0x3ab6c12cf7dc2514ULL;
constexpr uint64_t material=0x1ae6110bb539ea97ULL;
constexpr uint64_t reserved=0x070c150de802d405ULL;
static_assert(ITEM==88 && STATE==184);
struct Proof {
    uint32_t kit;
    uint64_t key;
    uintptr_t upload;
    bool ready;
};
bool active(const Arm& a,Proof p){
    if(p.kit!=a.kit||!p.ready||!p.key)return false;
    if(a.stock)return p.key==a.stock&&!p.upload;
    return p.upload>=0x10000&&!(p.upload&7)&&p.upload<0x7ffffffff000ULL&&
        p.key!=black&&p.key!=vest&&p.key!=normal&&p.key!=material&&p.key!=source&&p.key!=reserved;
}
bool validate(const uint8_t* rec,const uint8_t* state){
    uint32_t item,parent,n,place,variant,preset,flags;uint16_t extra;uint64_t maps[4];
    memcpy(&item,rec,4);memcpy(&parent,rec+4,4);memcpy(&n,rec+8,4);memcpy(&place,rec+24,4);
    memcpy(&flags,rec+32,4);memcpy(&preset,rec+36,4);memcpy(&variant,state,4);
    memcpy(maps,state+8,sizeof maps);memcpy(&extra,state+56,2);
    // +48 ptr / +56 u16 count / +58 u16 capacity: the state's own array (live donor 28948af1: 1/1, 12-13). The game's
    // insert deep-copies it (checked again after the insert: cat_in "MAGE arrays").
    uint64_t arr=0;uint16_t cap=0;memcpy(&arr,state+48,8);memcpy(&cap,state+58,2);
    return item==donor&&parent==0x1278387fu&&n==1&&place==0x3f50f104u&&flags==0xffffffu&&
        !preset&&variant==WD_BASE&&maps[0]==source&&maps[1]==black&&maps[2]==normal&&maps[3]==material&&
        (!extra||(arr>=0x10000&&!(arr&7)&&arr<0x7ffffffff000ULL&&extra<=cap&&cap<=64));
}
uint64_t dependency(const Arm& a){
    // This carrier has a verified ped albedo. Leave the stock controls unchanged.
    return a.stock ? a.stock : vest;
}
bool prepare(const Arm& a,Proof p,uint64_t from,uint64_t to,
             uint8_t* rec,const uint8_t* original,uint8_t* scratch){
    if(!active(a,p)||from!=source||to!=a.mesh||&a!=&current11()||!rec||!original||!scratch||
       original==scratch||!validate(rec,original))return false;
    memcpy(scratch,original,STATE);
    // Redirect both fields before the catalogue sees this item. The existing
    // post-insert check treats the drawable as already redirected.
    memcpy(scratch+8,&to,8);
    const auto albedo=dependency(a);
    memcpy(scratch+16,&albedo,8);
    const auto sp=reinterpret_cast<uintptr_t>(scratch);
    memcpy(rec,&a.kit,4);
    memcpy(rec+16,&sp,8);
    memcpy(rec+36,&a.preset,4);
    return true;
}
bool readback(const Arm& a,Proof p,uintptr_t item,uintptr_t original,uintptr_t scratch){
    uint32_t kit=0,n=0,v=0,preset=0;uintptr_t sp=0;uint64_t m[4]={};
    return active(a,p)&&item&&rd(item,kit)&&kit==a.kit&&rd(item+8,n)&&n==1&&
           rd(item+36,preset)&&preset==a.preset&&rd(item+16,sp)&&sp&&sp!=original&&sp!=scratch&&
           rd(sp,v)&&v==WD_BASE&&safe_read(sp+8,m,sizeof m)&&m[0]==a.mesh&&&a==&current11()&&m[1]==dependency(a)&&
           m[2]==normal&&m[3]==material;
}
}

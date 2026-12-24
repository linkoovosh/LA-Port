// One read-only inventory on startup. No request, registration or loan.
namespace imported::library_check {
struct Profile32 {const char* stem;uint32_t kit;uint64_t mesh[3],keys[5],combined;};
#include "slot_profiles.inc"
static_assert(std::size(profiles32)==std::size(kit32));
struct State {
    int names=0,loaded=0,resident=0;
    uint16_t own=0,parent=0;
};
bool inspect(int index,State& result){
    std::string why;
    if(!imp::build_ok(why) || profiles32[index].kit!=kit32[index])return false;
    const auto pool=g_base+0xa92e700;
    uint32_t stride=0,offset=0,kind=0;
    uintptr_t bits=0,storage=0;
    if(!rd(pool+96,bits)||!bits||!rd(pool+56,storage)||!storage||
       !rd(pool+64,stride)||stride<8||stride>4096||!rd(pool+8,offset)||!rd(pool+12,kind))return false;
    for(const auto name:profiles32[index].mesh){
        uint32_t local=0,s=0;
        if(!imp::seh_slot(4,0,name,&local,&s))return false;
        if(local==imp::BAD_LOCAL)continue;
        const auto n=local&0x3fffff;
        if((local>>22)!=(kind&63)||s>=0xfffffff||s!=offset+n)return false;
        ++result.names;
        const int loaded=imp::seh_loaded(s);
        if(loaded<0)return false;
        if(!loaded)continue;
        ++result.loaded;
        uint8_t b=0;
        if(!rd(bits+(n>>3),b))return false;
        uintptr_t dict=0,list=0,mesh=0;
        if((b&(1u<<(n&7))) && rd(storage+size_t(n)*stride,dict) && dict &&
           rd(dict+48,list) && list && rd(list,mesh) && mesh && imp::seh_loaded(s)==1)++result.resident;
    }
    if(result.names){
        ai::Lock lk;
        ai::Cat cat;
        if(!lk.held||!ai::cat_read(cat))return false;
        ai::cat_find(cat,kit32[index],&result.own);
        ai::cat_find(cat,0x1278387fu,&result.parent);
    }
    return true;
}
// A retry of an already accepted but empty request should stay in F5.
// A fresh, partial, unverified or completed request uses the normal loader.
bool pendingEmpty(int i){
    if(i<0||i>=8||!library[i].retry||library[i].meshes!=0||blocked32[i])return false;
    State info;
    if(!inspect(i,info))return false;
    const bool empty=library[i].emptyRequest(info.names,info.loaded,info.resident,info.own);
    logf("MODEL recheck bank=%d names=%d loaded=%d usable=%d pending=%d",i,
         info.names,info.loaded,info.resident,int(empty));
    return empty;
}
void tick(){
    static int index=0;
    if(index>=8 || g_now<3. || !row::quiet_world() || !g_base || !g_pool_ok ||
       !modmee::compat::models(g_host.get()) || !allowed() || !prog_frequent())return;
    const int i=index++;
    if(!present(i))return;
    int ready=1,status=0;
    if(!findModule(i,[&](HMODULE h,Step,uintptr_t,const std::wstring&){
        const auto check=reinterpret_cast<Status>(GetProcAddress(h,"modmee_character_ready_v1"));
        const auto report=reinterpret_cast<Status>(GetProcAddress(h,"modmee_character_status_v1"));
        if(check)ready=check();
        if(report)status=report();
        FreeLibrary(h); // only the temporary lookup reference
    }))return;
    State info;
    const bool known=inspect(i,info);
    auto& slot=library[i];
    if(known && info.names==3)slot.meshes=info.resident;
    if(ready==-6){
        blocked32[i]=true;slot.retry=false;slot.reason=modmee::models::problem(ready,status);
    }else if(!ready && known && info.names==3 && info.resident<3){
        slot.retry=true;slot.reason=modmee::models::problem(-7-info.resident,status);
    }
    logf("MODEL library bank=%d ready=%d stage=%d known=%d names=%d loaded=%d usable=%d refs=%u parent=%u",
        i,ready,status,int(known),info.names,info.loaded,info.resident,unsigned(info.own),unsigned(info.parent));
}
}

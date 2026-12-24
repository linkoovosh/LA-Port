// Game 1.0.2.1. Single-item streaming protocol documented by nvianin
// and ACDevkit/Kerosene (src/metaped.cpp). No catalogue edits or
// outstanding callbacks into a player, preview or unloadable DLL.
namespace layer1021 {
const Site key_site{0x01A67930,{0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x28,0x44,0x89,0xc0,0x44,0x89,0xc5,0x89,0x11,0x44,0x89,0x49,0x04,0x66,0xc7,0x41,0x09}};
const Site loaded_site{0x019E4DD0,{0x56,0x57,0x48,0x83,0xec,0x28,0x48,0x89,0xce,0x48,0x8d,0x7c,0x24,0x20,0x48,0x89,0xf9,0x48,0x89,0xf2,0xe8,0x87,0x23,0x16}};
const Site request_site{0x007A0E80,{0x56,0x57,0x48,0x83,0xec,0x78,0x4c,0x89,0xc8,0x4c,0x8b,0x8c,0x24,0xb8,0x00,0x00,0x00,0x48,0x89,0xcf,0x48,0x8b,0x8c,0x24}};
struct alignas(16) Key { uint32_t item, variant, flags, pad; };
using Build = void* (*)(Key*,uint32_t,uint32_t,uint32_t);
using Ready = uint8_t (*)(const Key*);
using Stream = void* (*)(Key*,const Key*,uint32_t,const float*,void*,void*);
bool stopped=false;
int prepare(Key* key,Item item,uint32_t rig,bool first)
{
    alignas(16) uint64_t empty[8]{};
    alignas(16) float origin[4]{};
    Key answer{};
    __try {
        reinterpret_cast<Build>(g_base+key_site.rva)(key,item.h,rig,item.v);
        if(key->item!=item.h || key->variant!=item.v || (key->flags>>24)!=255) return -1;
        key->flags=(key->flags&0xff00ffffu)|0x000f0000u;
        if(reinterpret_cast<Ready>(g_base+loaded_site.rva)(key))return 1;
        if(first) {
            reinterpret_cast<Stream>(g_base+request_site.rva)(&answer,key,0,origin,empty,empty+4);
            if(memcmp(&answer,key,12)!=0)return -1;
        }
        return 0;
    } __except(EXCEPTION_EXECUTE_HANDLER) {stopped=true;return -1;}
}
int equip(vise::NativeHandle ped,uintptr_t actor,Item item,bool first)
{
    if(stopped || in_load() || g_bs_sv || g_bs_sq || g_game_cut || !exists(ped) || !actor ||
       ped_ptr_by_handle(ped)!=actor || !bs_same(entity_guid(actor),ped) ||
       !site_ok(key_site) || !site_ok(loaded_site) || !site_ok(request_site)) return -1;
    const auto* p=wd_find(item.h);
    if(!p || !wd_usable(*p) || !(modmee::wardrobe::clothing(p->cat)||p->cat==38) ||
       story_body::essential(story_body::place(item.h)) || in(zt::CHILD_ITEMS,item.h)) return -1;
    const auto ix=size_t(p-wd::PIECES);
    if(ix>=g_wd_kits.size() || g_wd_kits[ix].items.size()!=1 || g_wd_kits[ix].items.front()!=item.h) return -1;
    uintptr_t model=0;
    uint32_t type=0;
    if(!rd(actor+0x20,model)||!model||!rd(model+0x264,type))return -1;
    Key key{};
    const int ready=prepare(&key,item,type && type!=0xf6a70676u,first);
    if(ready!=1)return ready;
    if(ped_ptr_by_handle(ped)!=actor || !bs_same(entity_guid(actor),ped))return -1;
    vise::NativeCall n{};
    n.push_handle(ped);
    n.push_u64(uint64_t(key.item)|(uint64_t(key.variant)<<32));
    n.push_u64(key.flags);
    n.push_bool(true);
    GtOwn own(actor);
    const bool ok=call(nat::APPLY_INVENTORY_ITEM_TO_PED,n) && n.return_bool();
    logf("layers: individual equip item=%08x place=%08x accepted=%d target=%s",item.h,wd_slot(item.h),ok,
         actor==real_player_ptr()?"player":actor==g_subj.ptr?"preview":"model");
    return ok?1:-1;
}
}

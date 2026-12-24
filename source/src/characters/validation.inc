// Read-only inspection. Material selection runs only inside the VISE setup callback.
namespace ai { namespace mage {
bool item_ok(bool present){
    if(!selected || shared)return false;
    Lock lk;
    if(!lk.held)return false;
    if(!present)return absent();
    Cat c;
    auto* a=added(selected->kit);
    uint16_t refs=0;
    auto p=cat_read(c)?cat_find(c,selected->kit,&refs):0;
    if(!a||!p||refs!=1){
        logf("AVA DIFF item lookup local %d entry %d refs %u",int(a!=nullptr),int(p!=0),unsigned(refs));return false;
    }
    return retained(c,p,*a);
}
// Read-only acceptance while the wardrobe owns a live collection.
bool wear_verified31(unsigned observed){
    if(!selected||shared||!receipt.pending||selected->kit!=receipt.kit)return false;
    Lock lk;Cat c;
    if(!lk.held||!cat_read(c))return false;
    const auto expected=expectedParent(c);
    if(!expected || (observed!=expected && observed!=expected+1))return false;
    auto* a=added(selected->kit);
    uint16_t refs=0,parentCount=0;
    auto p=cat_find(c,selected->kit,&refs);
    auto parent=cat_find(c,parentKit,&parentCount);
    if(observed==expected)return a&&p&&refs==1&&parent&&parentCount==observed&&retained(c,p,*a);
    std::array<uint8_t,ITEM> snapshot{};
    if(!a||!p||refs!=1||!parent||parentCount!=observed||!a->in_cat||a->kit!=receipt.kit||
       a->bumped.size()!=1||a->bumped.front()!=parentKit||!safe_read(parent,snapshot.data(),ITEM)||
       snapshot!=receipt.parent||!receipt.copy.same(p)||!receipt.original.same(cat_find(c,donor))||
       !independent(c,p)||!hosts(*a,false))return false;
    logf("AVA31 intact item and parent, held wardrobe ref %u",observed);
    return true;
}
bool check32(){
    uint16_t count=0;
    {Lock lk;Cat c;if(!lk.held||!cat_read(c)||!cat_find(c,parentKit,&count))return false;}
    return wear_verified31(count);
}
void observe(uintptr_t doll){
    if(!doll||doll==real_player_ptr()||!item_ok(true))return;
    auto dh=ptr(doll,40),player=ptr(real_player_ptr(),40);
    if(!dh||!player||dh==player)return;
    const auto t=proof().upload;
    auto row=ptr(dh,0x300);
    if(!row||row==ptr(player,0x300))return;
    logf("MAGE read only %s image %llx row0 %llx row1 %llx",selected->name,t,ptr(row,0),ptr(row,8));
    for(auto side:{0x150,0x158}){
        auto data=ptr(dh,side);
        if(!data||val<uint32_t>(data,40)!=1||val<uint32_t>(data,28)!=1)continue;
        for(auto off:{48,72}){
            auto list=ptr(data,off);
            if(!list)continue;
            for(int i=0;i<3;i++){
                auto mesh=ptr(list,i*24),sg=ptr(list,i*24+8);
                if(!mesh||!sg||sg==ptr(mesh,16)||val<uint16_t>(sg,24)!=1)continue;
                auto shader=ptr(ptr(sg,16),0),params=ptr(shader,16);
                auto effect=ptr(ptr(shader,0),0),base=ptr(effect,80);
                auto n=val<uint8_t>(effect,4);
                if(!params||!base||!n||n>96)continue;
                for(unsigned j=0;j<n;j++){
                    auto rec=base+16*j;
                    if(val<uint32_t>(rec,0)!=0xc8e8c282u||val<uint8_t>(rec,12)!=0)continue;
                    unsigned slot=val<uint16_t>(rec,8);
                    if(slot>=32)continue;
                    auto value=ptr(params,slot*8);
                    logf("MAGE %x list %d lod %d shader %llx diffuse slot %u CPU %llx rawMatch %d viewMatch %d tagged %d",
                        side,off,i,shader,slot,value,t&&value==t,t&&value==t+80,int(value>>63));
                }
            }
        }
    }
}
} }
namespace ai { namespace mage {

bool returned(){
    if(shared || receipt.pending || !restored())return false;
    for(const auto& h:heldSlots){
        uint32_t old=0;uint8_t tag=0;
        if(!slot_get(h.str,&old,&tag)||old!=h.handle||tag!=h.rsc)return false;
    }
    return true;
}
void clear(){
    logf("MAGE closed, verified %zu restored handles",heldSlots.size());
    receipt={};heldSlots.clear();selected=nullptr;texture=0;color=0;scratchAddress=0;retiring=false;
}
} }
#include "atlas.inc"
#include "atlas_session.inc"

namespace labtrial {
bool allowed(){
    return !in_load()&&!g_pe.on&&!g_bs_on&&!bs_ask(bsn::IS_CUTSCENE_PLAYING)&&!bs_ask(bsn::IS_SAVE_IN_PROGRESS)&&!bs_ask(bsn::IS_AUTOSAVE_QUEUED)&&!bs_ask(bsn::IS_PLAYER_SWITCH_IN_PROGRESS);
}

namespace row {
enum {R_IDLE,R_STUCK};
int st=R_IDLE;
bool quiet_world() { return !g_cc.open && !g_subj.on && g_doll.st == CcDoll::Off && !g_cc_release.pending && !ch_hold() && !g_bs_on; }
bool in_list()
{
    for (const auto& a : ai::g_items)
        if (a.in_cat)
            return true;
    return false;
}
bool lab_idle(std::string& why)
{
    namespace mg = ai::mage;
    if (mg::selected || mg::img.id >= 0 || mg::img.file || mg::retiring || mg::color)
        why = "a lab upload is still active";
    else if (!ai::g_host_used.empty() || !ai::g_host_wait.empty() || ai::g_rm.st)
        why = "host slots are still in use";
    else if (in_list())
        why = "an added piece is still in the game's list";
    else if (mg::shared)
        why = "blocked: shared donor arrays";
    else
        return true;
    return false;
}

}}

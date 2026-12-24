// SPDX-License-Identifier: GPL-3.0-or-later
// Stock 1.0.2.1 catalogue information from fxceless/VICBBE c31e6df.
// Use Modmee's skin callbacks. The catalogue identifies the lead by body
// piece, not by actor. Only the overlay stack editor has an actor identity.
namespace surface {
const Site normals{0x03e495e0,{0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x89,0xcf,0x44,0x89,0xcb,0x44,0x89,0xc6}};
const Site masks{0x0278aa20,{0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0xb8,0x48,0x17,0,0}};
SkHook *normalSite=nullptr,*maskSite=nullptr;
std::atomic<unsigned> selection{};
std::atomic<unsigned> observed{},requested{};
unsigned current=0;
uint32_t sampledWho=0;
double sampleAt=0;
int sampledTier=finish::Native;
int automatic(){
    if(sampledWho!=g_cc_who || g_now>=sampleAt){
        sampledWho=g_cc_who;
        sampleAt=g_now+(g_cc.open?.20:1.);
        sampledTier=g_finish.resolved(g_cc_who==PERSCHAR_JASON,cc_macro(A_MUSCLE),cc_macro(A_FAT));
    }
    return sampledTier;
}
bool unavailable=false,waiting=false;
double refreshAt=0;
uintptr_t pendingActor=0;
void pause(){
    cf_pause();
    g_cf_dirty=true;
    g_finish_allowed=false;
    sampledWho=0;
    selection.store(0);
    pendingActor=0;
    current=0;
}
void detach(){
    pause();
    for (auto* h:{normalSite,maskSite}) if(h) {
        InterlockedExchangePointer(&h->cb,nullptr);
        while (h->busy>0) Sleep(1);
    }
}
int zoneFor(unsigned state,uint32_t piece){
    int k=finish::bodyPiece(piece);
    return k && unsigned((k-1)/2)==(state&1u) ? 1+(k-1)%2 : 0;
}
void normalLookup(uint64_t* args){
    const unsigned state=selection.load();
    const int tier=(state>>1)&7;
    if (!tier || !zoneFor(state,uint32_t(args[2]))) return;
    using Lookup=uintptr_t(*)(uint32_t,uint32_t,uint32_t,uint32_t);
    auto lookup=reinterpret_cast<Lookup>(normalSite->tramp);
    auto test=[&](uint32_t tag){return lookup(uint32_t(args[3]),uint32_t(args[2]),tag,uint32_t(args[0]))!=0;};
    const auto selected=finish::selectTag(tier,uint32_t(args[1]),test);
    // An outfit request may complete while the script changes leads or pauses.
    if(selection.load()!=state) return;
    args[1]=selected;
    if (args[1]==finish::tags[tier] || (tier>finish::Heavy && args[1]==finish::tags[finish::Abs]))
        observed.store(state);
}
// The native request can outlive the callback. Bound and intern immutable
// arrays in process-lifetime storage. Never modify a list supplied by the game.
struct Slice {const uint32_t* data; uint32_t count,pad;};
struct Batch { Slice list; uint32_t ids[133]; };
struct Batches { unsigned used; Batch data[128]; };
Batches* cache=nullptr;
std::atomic_flag writing=ATOMIC_FLAG_INIT;
void streamInner(uint64_t* args){
    const unsigned state=selection.load();
    const int z=zoneFor(state,uint32_t(args[2]));
    if (!z || !(state>>4) || !cache) return;
    Slice input{};
    if (args[1] && !rd(args[1],input)) return;
    if (input.count>128 || (input.count && !input.data)) return;
    uint32_t ids[133];
    unsigned n=input.count;
    if (n && !safe_read(reinterpret_cast<uintptr_t>(input.data),ids,n*sizeof(uint32_t))) return;
    for(const auto& d:finish::details)
        if (d.zone==z && (state & (16u<<(d.field-finish::Stretch))) && std::find(ids,ids+n,d.id)==ids+n)
            ids[n++]=d.id;
    if (n==input.count) {
        if (state==selection.load()) requested.fetch_or(1u<<z);
        return;
    }
    if (writing.test_and_set(std::memory_order_acquire)) return;
    Batch* hit=nullptr;
    for(unsigned i=0;i<cache->used;++i){
        auto& entry=cache->data[i];
        if(entry.list.count==n && !memcmp(entry.ids,ids,n*sizeof(uint32_t))) {hit=&entry;break;}
    }
    if (!hit && cache->used<std::size(cache->data)){
        hit=&cache->data[cache->used++];
        memcpy(hit->ids,ids,n*sizeof(uint32_t));
        hit->list={hit->ids,n,0};
    }
    if (hit && state==selection.load()) {
        args[1]=reinterpret_cast<uintptr_t>(&hit->list);
        requested.fetch_or(1u<<z);
    }
    writing.clear(std::memory_order_release);
}
void stream(uint64_t* args) { streamInner(args); }
bool activate(unsigned state){
    std::string why;
    if ((state&14) && !(normalSite && normalSite->installed))
        why=sk_install_skin_site(normalSite,normals,"MODMEE_SKIN_DEFINITION",0x3146444545444f4dULL,normalLookup);
    if (state>>4) {
        if (!cache) cache=static_cast<Batches*>(HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(Batches)));
        if (!cache) why="skin request storage unavailable";
        else if (!(maskSite && maskSite->installed))
            why+=sk_install_skin_site(maskSite,masks,"MODMEE_SKIN_MASKS",0x314d534545444f4dULL,stream);
    }
    if(!why.empty()) logf("skin definition: %s",why.c_str());
    return why.empty();
}
void tick(){
    const bool male=g_cc_who==PERSCHAR_JASON;
    unsigned next=0;
    if (g_finish_allowed && (g_finish.v[finish::Tier] || g_finish.overlays())) {
        int tier=g_finish.v[finish::Tier];
        if(tier==finish::Auto) tier=automatic();
        else sampledWho=0;
        next=unsigned(male)|(unsigned(finish::limitTier(tier,male))<<1);
        for(int i=finish::Stretch;i<=finish::Tan;++i) if(g_finish.v[i]) next|=16u<<(i-finish::Stretch);
    }
    if (!next) sampledWho=0;
    if (next!=current) {
        unavailable=next && !activate(next);
        observed.store(0);
        if((next&~14u)!=(current&~14u)) requested.store(0);
        waiting=false;
        selection.store(next);
        current=next;
        pendingActor=(g_cc.open && g_subj.on && !g_pe.on && !g_subj.cross && !g_wear_cross) ? g_subj.ptr : 0;
        refreshAt=g_now+.35;
    }
    if(!pendingActor || g_now<refreshAt) return;
    const auto actor=pendingActor;
    if(!g_cc.open || !g_subj.on || !g_subj.tick || actor!=g_subj.ptr || actor==real_player_ptr() ||
       actor!=cc_doll_ptr() || g_subj.who!=g_cc_who || g_pe.on || g_subj.cross || g_wear_cross ||
       g_bs_on || g_load_now || g_load_screen || g_now>refreshAt+3) { pendingActor=0;return; }
    if(g_doll.st!=CcDoll::On || g_doll.veiled || g_doll.mir || wd_copy_asking() || wd_awaiting_read() ||
       su_tryon_on() || g_su_surp.on || lc_unconfirmed() || fc_pending()) return;
    pendingActor=0;
    // Refresh once on the settled editor copy. Never redress a real actor in gameplay.
    const auto ped=player_ped();
    if(!ped.valid() || ped_ptr_by_handle(ped)!=actor) return;
    const auto c=coll_new();
    if(!coll_valid(c)) return;
    bool complete=false;
    const auto list=coll_capture(c,ped)?coll_items(c,&complete):std::vector<Item>{};
    if(complete && !list.empty() && story_ok(g_cc_who,list) && ped_ptr_by_handle(ped)==actor &&
       actor!=real_player_ptr() && !coll_force_apply(c,ped))
        logf("skin: preview refresh refused, waiting for next appearance");
    coll_release(c);
}
}
std::string finish_status(){
    using namespace surface;
    if(unavailable) return "Some skin options are unavailable on this build.";
    if(pendingActor) return "Waiting for the preview to settle.";
    if((current&14) && observed.load()!=current) return "Waiting for a matching body texture.";
    const unsigned required=(current&0x50) ? 6u : 4u;
    if(current>>4 && ((requested.load()&required)!=required || waiting)) return "Waiting for skin layers. Try changing outfit.";
    return {};
}

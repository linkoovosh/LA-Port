// Only the editor's main-character wardrobe can request a combined tattoo.
// Use catalogue names, never artwork or material edits on a shared skin.
namespace inkpair {
using modmee::ink::Design;
using modmee::ink::Group;
using Outfit=std::vector<Item>;
struct Tag {
    uint32_t name=0,reserved=0,count=0,capacity=0;
    uintptr_t values=0;
};
struct Entry {
    uint32_t id=0,parent=0,states=0,capacity=0;
    uintptr_t state=0;
    uint32_t place=0,pad=0,flags=0,material=0;
    uint64_t map=0;
    uintptr_t tags=0;
    uint16_t size=0,limit=0;
    uint8_t tail[28]{};
};
static_assert(sizeof(Entry)==88 && sizeof(Tag)==24 && offsetof(Entry,tags)==48);
constexpr uint32_t decoration=0xd9f1087b;
struct Record {
    Entry e{};
    Tag tag[12]{};
    uint32_t values[2]{};
    int index=-1;
    bool read(const ai::Cat& c,uint32_t id) {
        const auto p=ai::cat_find(c,id);
        uint32_t state=0;
        if(!p || !safe_read(p,&e,sizeof e) || e.id!=id || e.parent || e.material ||
           !e.place || e.states!=1 || e.capacity!=1 || !e.state || !rd(e.state,state) || state!=WD_BASE ||
           !e.tags || !e.size || e.size>12 || e.size>e.limit || e.limit>12 ||
           !safe_read(e.tags,tag,sizeof(Tag)*e.size))return false;
        index=-1;
        for(int i=0;i<e.size;i++){
            auto& t=tag[i];
            if(!t.name || !t.values || !t.count || t.count>t.capacity || t.capacity>64)return false;
            if(t.name!=decoration)continue;
            if(index!=-1 || t.count>2 || !safe_read(t.values,values,4*t.count))return false;
            index=i;
            for(uint32_t j=0;j<t.count;j++)if(!values[j])return false;
        }
        return index!=-1;
    }
    Design design()const{
        if(index<0)return {};
        return {e.id,e.place,std::vector<uint32_t>(values,values+tag[index].count)};
    }
};
bool witness(const ai::Cat& c){
    // A multi-preset stock item must have precisely the layout verified
    // against this install's metadata before a private item can be built.
    Record two;
    if(!two.read(c,0x331e200d) || two.e.place!=0x12926679)return false;
    auto& t=two.tag[two.index];
    return t.count==2 && t.capacity==2 && two.values[0]==0xd01b891c && two.values[1]==0xab113790;
}
struct Pair { Group group; uint32_t owner=0; bool seen=false; };
std::vector<Pair> ledger;
std::atomic<bool> registered{false};
std::recursive_mutex itemsMutex;
bool stopped=false;
bool valid(const ai::Cat& c,const Group& g) {
    Record live;
    if(!live.read(c,g.key()) || live.e.place!=g.place || live.design().presets!=g.presets)return false;
    return true;
}
// Copy exactly two existing presets, the largest number observed on a
// stock tattoo. The source record, state and every stock tag are read only.
bool add(const Group& g,const ai::Cat& c,uint32_t who) {
    if(g.ids.size()!=2 || g.presets.size()!=2 || !g.key() || ledger.size()>=32 || stopped ||
       wd_find(g.key()) || ai::cat_find(c,g.key(),nullptr,true) || !witness(c))return false;
    auto input=std::make_unique<Record>();
    if(!input->read(c,g.ids[0]) || input->e.place!=g.place)return false;
    if(input->tag[input->index].count!=1 || input->values[0]!=g.presets[0])return false;
    auto& r=*input;
    const auto old=r.e;
    const auto originalValue=r.tag[r.index].values;
    r.e.id=g.key();
    r.e.tags=reinterpret_cast<uintptr_t>(r.tag);
    r.e.limit=r.e.size;
    r.values[0]=g.presets[0]; r.values[1]=g.presets[1];
    r.tag[r.index].count=r.tag[r.index].capacity=2;
    r.tag[r.index].values=reinterpret_cast<uintptr_t>(r.values);
    if(!ai::seh_insert(&r.e)){
        // Catalogue ownership is unknown after a failed copy. Never free
        // backing storage that the host might still reference.
        input.release(); stopped=true; return false;
    }
    Record copy,base;
    ai::Cat after;
    if(!ai::cat_read(after) || after.cnt!=c.cnt+1 || !copy.read(after,g.key()) ||
       copy.e.tags==old.tags || copy.e.tags==r.e.tags || copy.e.state==old.state ||
       copy.tag[copy.index].values==originalValue || copy.tag[copy.index].values==r.tag[r.index].values ||
       copy.e.place!=g.place || copy.design().presets!=g.presets ||
       !base.read(after,old.id) || base.design().presets!=std::vector<uint32_t>{g.presets[0]}){
        input.release(); stopped=true;
        logf("ink: unverified catalogue ownership, stopped before equipping");
        return false;
    }
    ledger.push_back({g,who,false});
    registered.store(true,std::memory_order_release);
    logf("ink: registered %08x on %08x for %08x + %08x, two native presets",g.key(),g.place,g.ids[0],g.ids[1]);
    return true;
}
bool available() {
    return !in_load() && !g_bs_sv && !g_bs_sq && !g_game_cut && !g_bs_on && !g_wear_cross &&
        !g_pe.on && !g_cc.cmp && !g_wd_bake_saved && !importSwitch.busy() && !imported::visual::live() &&
        !ai::g_rm.st && !iu::g_job && iu::g_ready.empty() && g_cc_who && g_cc_who==g_who_played;
}
// First use is confined to a deliberate ink edit on the stand-in.
// A keeper can only reuse a registered item observed on the stand-in.
Outfit prepare(const Outfit& want,bool preview) {
    if(!g_wear.has(38) || g_wear.kinds.at(38).size()<2 || !available() ||
       (preview && (!g_cc.open || !g_subj.on || g_subj.cross || g_subj.real_who!=g_cc_who)))return want;
    std::vector<Item> picks;
    for(auto x:g_wear.kinds.at(38)){
        const auto* piece=wd_find(x.h);
        if(x.v!=WD_BASE || !piece || piece->cat!=38 || std::find(want.begin(),want.end(),x)==want.end())continue;
        picks.push_back(x);
    }
    if(picks.size()<2)return want;
    const bool editing=preview && g_wd_fitting.ink_edit && g_wd_fitting.current();
    std::string why;
    if((!registered.load(std::memory_order_acquire) && !editing) || !imp::build_ok(why))return want;
    std::unique_lock<std::recursive_mutex> lk(itemsMutex,std::try_to_lock);
    if(!lk.owns_lock())return want;
    ai::Lock lock;
    ai::Cat c;
    if(!lock.held || !ai::cat_read(c))return want;
    std::vector<Design> source;
    for(auto pick:picks){
        Record r;
        if(!r.read(c,pick.h) || wd_slot(pick.h)!=r.e.place){
            if(editing)logf("ink: %08x has no verified preset record, stock request retained",pick.h);
            return want;
        }
        source.push_back(r.design());
    }
    auto out=want;
    for(const auto& g:modmee::ink::compose(source)){
        if(g.ids.size()!=2 || g.presets.size()!=2)continue;
        auto trial=out;
        if(!modmee::ink::encode(trial,g,WD_BASE))continue;
        const auto match=std::find_if(ledger.begin(),ledger.end(),[&](const Pair& p){return p.group==g && p.owner==g_cc_who;});
        if(match!=ledger.end()){
            if((preview || match->seen) && valid(c,g))out.swap(trial);
        }else if(editing && g_wd_fitting.ink_edit &&
          std::find(g.ids.begin(),g.ids.end(),g_wd_fitting.ink_edit)!=g.ids.end()){
            if(add(g,c,g_cc_who))out.swap(trial);
            else logf("ink: pair %08x not registered, keeping stock request",g.key());
            if(!ai::cat_read(c))return want;
        }
    }
    return out;
}
Outfit request(const Outfit& want,const void* owner) {
    if(owner!=&g_wd_copy && owner!=&g_wd_keep)return want;
    return prepare(want,owner==&g_wd_copy);
}
void observed(Outfit& row,vise::NativeHandle ped) {
    if(!registered.load(std::memory_order_acquire) || row.empty())return;
    const bool standin=g_cc.open && g_subj.on && g_subj.ptr && !g_pe.on &&
        !g_subj.cross && g_subj.real_who==g_cc_who && ped_ptr_by_handle(ped)==g_subj.ptr;
    expand(row,standin);
}
void expand(Outfit& row,bool capturePreview) {
    if(!registered.load(std::memory_order_acquire) || row.empty())return;
    std::unique_lock<std::recursive_mutex> lk(itemsMutex,std::try_to_lock);
    if(!lk.owns_lock())return;
    for(auto& pair:ledger) {
        const auto& g=pair.group;
        if(!contains(row,g.key()))continue;
        ai::Lock lock;
        ai::Cat c;
        if(!lock.held || !ai::cat_read(c) || !valid(c,g) || !modmee::ink::decode(row,g,WD_BASE))continue;
        if(capturePreview && g_cc.open && pair.owner==g_cc_who && !pair.seen){
            pair.seen=true;
            logf("ink: preview returned %08x with both preset references",g.key());
        }
    }
}
}

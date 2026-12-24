// Private observer, one preview at a time. All catalogue checks run under ai::Lock.
// 'shared' is a permanent stop for this core, including unknown ownership.
// Do not unload this core while stopped. These receipts are process-local.
namespace mage {
struct Record {
    std::array<uint8_t,ITEM> item{};
    std::array<uint8_t,STATE> state{};
    // refs_read walks 16-byte state-map rows. No item-map stride is
    // documented. Compare the minimum readable prefix (one byte per item).
    std::array<uint8_t,64*16> map{};
    std::array<uint8_t,64> prefix{};
    uintptr_t sp=0, sa=0, ia=0;
    uint16_t sn=0, count=0, capacity=0;
    bool read(uintptr_t p){
        if(!p || !safe_read(p,item.data(),ITEM))return false;
        memcpy(&sp,item.data()+16,8);
        if(sp<0x10000 || sp>=0x7ffffffff000ULL || (sp&7) || !safe_read(sp,state.data(),STATE))return false;
        memcpy(&sa,state.data()+48,8); memcpy(&sn,state.data()+56,2);
        memcpy(&capacity,state.data()+58,2);
        memcpy(&ia,item.data()+48,8); memcpy(&count,item.data()+56,2);
        auto valid=[](uintptr_t ptr,unsigned n){
            return n ? ptr>=0x10000 && !(ptr&7) && ptr<0x7ffffffff000ULL : !ptr;
        };
        return valid(sa,sn) && sn<=capacity && capacity<=64 && valid(ia,count) && count<=prefix.size() &&
            (!sn || safe_read(sa,map.data(),size_t(sn)*16)) && (!count || safe_read(ia,prefix.data(),count));
    }
    bool same(uintptr_t p) const {
        Record now;
        if(!now.read(p)){logf("AVA DIFF unreadable");return false;}
        auto eq=[](const char* label,const auto& a,const auto& b){
            for(size_t i=0;i<a.size();i++)if(a[i]!=b[i]){
                logf("AVA DIFF %s offset %zu",label,i);return false;
            }
            return true;
        };
        return eq("item",item,now.item) && eq("state",state,now.state) &&
               eq("state-map",map,now.map) && eq("item-prefix",prefix,now.prefix);
    }
};
constexpr uint32_t parentKit=0x1278387fu; // validate() permits this single parent
struct Receipt {
    bool pending=false;
    uint32_t kit=0;
    uint16_t refs=0;
    unsigned siblings=0;
    Record original,copy;
    Image image{};
    std::array<uint8_t,ITEM> parent{};
} receipt;

// Each installed module owns one reference on the same stock parent.
// Snapshot the other numbered kits under the catalogue lock. Never change
// the original count or infer ownership from a larger parent count alone.
bool siblingMask(const Cat& c,uint32_t own,unsigned& mask){
    mask=0;
    for(unsigned i=0;i<std::size(profiles32);++i){
        const auto kit=profiles32[i].kit;
        if(kit==own)continue;
        uint16_t refs=0;
        const auto p=cat_find(c,kit,&refs);
        if(!p)continue;
        uint32_t key=0,parent=0,place=0;
        if(refs!=1||!rd(p,key)||key!=kit||!rd(p+4,parent)||parent!=parentKit||
           !rd(p+24,place)||place!=0x3f50f104u)return false;
        mask|=1u<<i;
    }
    return true;
}
unsigned expectedParent(const Cat& c){
    unsigned mask=0;
    if(!receipt.pending||!siblingMask(c,receipt.kit,mask)||
       (mask&receipt.siblings)!=receipt.siblings)return 0;
    unsigned expected=unsigned(receipt.refs)+1;
    for(unsigned added=mask&~receipt.siblings;added;added&=added-1)++expected;
    return expected<0xffff?expected:0;
}

// cat_find(0 result) conflates missing, invalid index and failed reads. Require a
// readable one-to-one index over the entire dense list, including every key.
bool catalogue(Cat& c,uint32_t kit,bool present,uintptr_t& p){
    p=0;
    if(!cat_read(c) || c.cnt>16u*c.ngroups)return false;
    std::vector<uint8_t> seen(c.cnt);
    uint32_t total=0,donors=0,parents=0;
    for(uint32_t i=0;i<c.ngroups;++i){
        uint8_t g[GROUP];
        if(!safe_read(c.groups+size_t(i)*GROUP,g,GROUP))return false;
        for(int k=0;k<16;++k){
            if(g[k]>=0x80)continue;
            uint32_t key=0,index=0,denseKey=0;
            memcpy(&key,g+16+12*k,4);
            memcpy(&index,g+20+12*k,4);
            if(g[k]!=(key&127) || index>=c.cnt || seen[index]++)return false;
            const auto entry=c.dense+size_t(index)*ITEM;
            if(!rd(entry,denseKey) || key!=denseKey)return false;
            if(key==kit){
                if(p || !present)return false;
                p=entry;
            }
            if(key==donor && ++donors>1)return false;
            if(key==parentKit && ++parents>1)return false;
            ++total;
        }
    }
    Cat end;
    uint16_t ref=0;
    return total==c.cnt && cat_read(end) && end.cnt==c.cnt && end.ngroups==c.ngroups &&
        end.dense==c.dense && end.groups==c.groups &&
        (!present || (p && cat_find(c,kit,&ref)==p && ref==1));
}
bool baseline(const Cat& c,unsigned bump){
    const auto& r=receipt;
    uint16_t refs=0;
    auto parent=cat_find(c,parentKit,&refs);
    std::array<uint8_t,ITEM> b{};
    if(!(r.kit)){logf("AVA CHECK baseline kit");return false;}
    if(!(selected)){logf("AVA CHECK baseline selected");return false;}
    if(!(selected->kit==r.kit)){logf("AVA CHECK baseline selection");return false;}
    if(!(img.id==r.image.id)){logf("AVA CHECK baseline imageId");return false;}
    if(!(img.file==r.image.file)){logf("AVA CHECK baseline file");return false;}
    if(!(img.key==r.image.key)){logf("AVA CHECK baseline key");return false;}
    if(!(img.manager==r.image.manager)){logf("AVA CHECK baseline manager");return false;}
    if(!(img.kit==r.image.kit)){logf("AVA CHECK baseline imageKit");return false;}
    if(!(img.side==r.image.side)){logf("AVA CHECK baseline side");return false;}
    if(!(r.original.same(cat_find(c,donor)))){logf("AVA CHECK baseline donor");return false;}
    if(!(parent)){logf("AVA CHECK baseline parent");return false;}
    const unsigned expected=bump==1?expectedParent(c):unsigned(r.refs)+bump;
    if(!expected||refs!=expected){logf("AVA CHECK baseline parentRefs expected %u got %u",expected,unsigned(refs));return false;}
    if(!(safe_read(parent,b.data(),ITEM))){logf("AVA CHECK baseline parentRead");return false;}
    if(!(b==r.parent)){logf("AVA CHECK baseline parentBytes");return false;}
    return true;
}
bool absent(){
    if(shared || receipt.pending || !selected)return false;
    Cat c;uintptr_t p;
    return catalogue(c,selected->kit,false,p) && (!receipt.kit || baseline(c,0));
}

// Reject overlap with known storage, including cross-field aliases. The item
// array has no documented element size here: check its address, never clone it.
bool separate(const Cat& c,uintptr_t p,const Record& x){
    auto overlap=[](uintptr_t a,size_t n,uintptr_t b,size_t m){
        return a && b && n && m && (a<=b ? b-a<n : a-b<m);
    };
    const size_t bytes=size_t(x.capacity)*16;
    if(overlap(x.sp,STATE,x.sa,bytes) || overlap(x.sp,STATE,x.ia,x.count) || overlap(x.sa,bytes,x.ia,x.count))return false;
    auto hits=[&](uintptr_t a,size_t len){
        return overlap(x.sp,STATE,a,len) || overlap(x.sa,bytes,a,len) || overlap(x.ia,x.count,a,len);
    };
    if(hits(scratchAddress,STATE) || hits(c.dense,size_t(c.cnt)*ITEM) || hits(c.groups,size_t(c.ngroups)*GROUP))return false;
    for(uint32_t i=0;i<c.cnt;++i){
        const auto entry=c.dense+size_t(i)*ITEM;
        if(entry==p)continue;
        uintptr_t states=0,items=0;
        uint32_t n=0;
        uint16_t ic=0;
        if(!rd(entry+48,items) || !rd(entry+56,ic) || hits(items,ic?ic:1) || !rd(entry+8,n) || n>64 ||
           !rd(entry+16,states) || (n && !states) || hits(states,n?size_t(n)*STATE:1))return false;
        for(uint32_t j=0;j<n;++j){
            const auto state=states+size_t(j)*STATE;
            uintptr_t array=0;
            uint16_t cap=0;
            if(!rd(state+48,array) || !rd(state+58,cap) || hits(array,cap?size_t(cap)*16:1))return false;
        }
    }
    return true;
}
bool independent(const Cat& c,uintptr_t p){
    const auto& x=receipt.copy;
    return x.sn==receipt.original.sn && x.count==receipt.original.count && separate(c,p,x);
}
bool hosts(const Added& a,bool idle){
    if(!a.held.empty()||!a.host_to.empty()||!heldSlots.empty()||!g_host_wait.empty()||!g_host_used.empty()||
       !borrowed.empty()||a.files.size()!=3||!selected||selected!=&current11()||a.kit!=selected->kit||(selected->stock!=black&&(!pool::owns(selected->stock)||!pool::ready())))return false;
    unsigned base=0;
    for(size_t i=0;i<3;i++){
        const auto& f=a.files[i];
        uint32_t local=0,str=0;
        if(f.how!="new slot"||f.m.type!=4||f.m.rsc!=1||f.m.raw==imp::BAD_RAW||
           !imp::seh_slot(4,f.m.h32,f.m.h64,&local,&str)||local==imp::BAD_LOCAL||str!=f.str||str==imp::BAD_STR||
           !matches(str,f.m.raw,f.m.rsc)||(idle&&imp::seh_loaded(str)!=0))return false;
        for(size_t j=0;j<i;j++)if(a.files[j].str==str||a.files[j].m.h64==f.m.h64||a.files[j].m.raw==f.m.raw)return false;
        base+=f.m.h64==selected->mesh;
    }
    return base==1;
}
bool retained(const Cat& c,uintptr_t p,const Added& a){
    const auto& r=receipt;
    if(!(!shared)){logf("AVA CHECK retained shared");return false;}
    if(!(r.pending)){logf("AVA CHECK retained pending");return false;}
    if(!(a.kit==r.kit)){logf("AVA CHECK retained kit");return false;}
    if(!(a.in_cat)){logf("AVA CHECK retained catalogue");return false;}
    if(!(a.bumped.size()==1)){logf("AVA CHECK retained count");return false;}
    if(!(a.bumped.front()==parentKit)){logf("AVA CHECK retained parent");return false;}
    if(!(baseline(c,1))){logf("AVA CHECK retained baseline");return false;}
    if(!(r.copy.same(p))){logf("AVA CHECK retained copy");return false;}
    if(!(readback(*selected,proof(),p,r.original.sp,scratchAddress))){logf("AVA CHECK retained readback");return false;}
    if(!(hosts(a,false))){logf("AVA CHECK retained hosts");return false;}
    return true;
}
void quarantine(Added& a,const char* reason){
    shared=true;
    const auto& x=receipt.copy;
    const auto& d=receipt.original;
    logf("AVA: HOLD snapshot copy state %llx map %llx/%u item map %llx/%u, donor state %llx map %llx/%u item map %llx/%u",
        (unsigned long long)x.sp,(unsigned long long)x.sa,unsigned(x.sn),(unsigned long long)x.ia,unsigned(x.count),
        (unsigned long long)d.sp,(unsigned long long)d.sa,unsigned(d.sn),(unsigned long long)d.ia,unsigned(d.count));
    a.in_cat=true; // conservative local hold, never proof of presence or a wearable item
    a.patched=0;
    logf("AVA: HOLD %08x - %s. Catalogue unresolved, insert pending %d, parent receipts %zu, hosts %zu, upload %d. No retry or core swap.",
        a.kit,reason,int(receipt.pending),a.bumped.size(),a.held.size(),img.id);
}
} // namespace mage

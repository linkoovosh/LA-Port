// 1.0.2.1. Stock setup runs once on untouched arguments. Only the verified
// private instance can then receive the uploaded object via the diffuse setter.
namespace ai::mage::atlas {
struct Lod { unsigned group,label; const char* text; };
struct Profile { uint32_t kit; uint64_t mesh; uint32_t crc; Lod lod[3]; };
constexpr Profile profiles[]={
#include "atlas_profiles.inc"
};
const Profile* profile(const Arm& a){
    for(auto& p:profiles)if(!a.stock && p.kit==a.kit && p.mesh==a.mesh && p.crc==a.crc)return &p;
    return nullptr;
}
// Pool storage can outlive a ped. Bind to one complete occupied tag and layout.
struct Generation {
    uintptr_t pool=0,storage=0,slots=0;
    uint32_t stride=0,capacity=0,mask=0,index=0,tag=0;
    bool read(uintptr_t p){
        RawPool r{};
        if(!rd(g_base+RVA_PED_POOL,pool)||!pool||!rd(pool,r)||!r.storage||!r.slots||!r.mask||
           r.capacity==0||r.capacity>16384||r.stride<0x40||r.stride>0x4000||
           p<r.storage||(p-r.storage)%r.stride||(p-r.storage)/r.stride>=r.capacity)return false;
        storage=r.storage;slots=r.slots;mask=r.mask;stride=r.stride;capacity=r.capacity;
        index=uint32_t((p-storage)/stride);
        return rd(slots+4*index,tag);
    }
    bool occupied()const{return mask&&(tag&mask)==mask;}
    bool layout(const Generation& b)const{
        return pool==b.pool&&storage==b.storage&&slots==b.slots&&stride==b.stride&&
            capacity==b.capacity&&mask==b.mask&&index==b.index;
    }
    bool live(uintptr_t p)const{
        Generation b{};
        return occupied()&&b.read(p)&&layout(b)&&b.tag==tag;
    }
};
struct Target {
    const Profile* asset=nullptr;
    uintptr_t ped=0,player=0,dh=0,t=0;
    uint64_t key=0;
    Generation gen{};
};
Target target; // Immutable after publication. Never reused.
std::atomic<bool> enabled{false},unknownExposure{false};
std::atomic<unsigned> busy{0},entries{0},seen{0},hits{0},mask{0},miss{0};
std::atomic<uintptr_t> oldTexture{0},lastView{0};
using Setup=uintptr_t(uintptr_t,uintptr_t,uint32_t,uint32_t);
Setup* original=nullptr;
constexpr uint8_t signature[]={0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x20,0x48,0x89,0xd6};
// 1.0.2.1 4f669b0 updates the descriptor storage after the CPU view.
struct Desc {
    uintptr_t block=0,words=0;
    bool operator==(const Desc&)const=default;
    bool read(uintptr_t sh){
        if(!sh||!rd(sh+48,block))return false;
        if(!block){words=0;return true;}
        uintptr_t fx=0,eff=0;uint8_t prefix=0;
        return block>=0x10000&&block<0x7fffffffe000ULL&&!(block&7)&&
            rd(sh,fx)&&fx&&rd(fx,eff)&&eff&&rd(eff,prefix)&&
            rd(block+16*prefix,words)&&words>=0x10000&&words<0x7fffffffe000ULL&&!(words&3);
    }
    bool shares(const Desc& x)const{
        return block&&x.block&&(block==x.block||words==x.words);
    }
};
struct Match { Desc desc{}; uintptr_t sg=0,sh=0,params=0,row=0,word=0; unsigned slot=0,lod=~0u; };
bool material(uintptr_t sg,Match& m){
    if(!sg || val<uint16_t>(sg,24)!=1)return false;
    m.sg=sg;m.sh=ptr(ptr(sg,16),0);m.params=ptr(m.sh,16);
    auto effect=ptr(ptr(m.sh,0),0),base=ptr(effect,80);
    unsigned n=val<uint8_t>(effect,4),found=0;
    if(!m.sh||!m.params||!base||!n||n>96)return false;
    for(unsigned i=0;i<n;++i){
        auto rec=base+16*i;
        uint32_t name;uint8_t kind;uint16_t slot;
        if(!rd(rec,name)||!rd(rec+12,kind)||!rd(rec+8,slot))return false;
        if(name==0xc8e8c282u){
            if(kind||slot>=32||found++)return false;
            m.slot=slot;
        }
    }
    return found==1&&m.desc.read(m.sh);
}
// 1.0.2.1. Each array has its own capacity, logical size and base.
// Never use a capacity as an iteration limit, including for the retained copy.
struct Lists {
    uint32_t componentCapacity=0,componentSize=0;
    uintptr_t pieces=0;
    uint32_t primaryCapacity=0,primarySize=0;
    uintptr_t first=0;
    uint32_t w56=0,w60=0,secondaryCapacity=0,secondarySize=0;
    uintptr_t second=0;
    bool read(uintptr_t data){
        uint32_t raw[14]{};
        if(data<0x10000||data>0x800000000000ULL-80||(data&7)||
           !safe_read(data+24,raw,sizeof raw))return false;
        componentCapacity=raw[0];componentSize=raw[1];memcpy(&pieces,raw+2,8);
        primaryCapacity=raw[4];primarySize=raw[5];memcpy(&first,raw+6,8);
        w56=raw[8];w60=raw[9];
        secondaryCapacity=raw[10];secondarySize=raw[11];memcpy(&second,raw+12,8);
        return true;
    }
    bool operator==(const Lists&)const=default;
    const char* recheck(uintptr_t data,Lists* changed=nullptr)const{
        Lists end{};
        if(!end.read(data))return "header-reread";
        if(*this==end)return nullptr;
        if(changed)*changed=end;
        if(componentCapacity!=end.componentCapacity)return "component-capacity-change";
        if(componentSize!=end.componentSize)return "component-size-change";
        if(pieces!=end.pieces)return "component-pointer-change";
        if(primaryCapacity!=end.primaryCapacity)return "primary-capacity-change";
        if(primarySize!=end.primarySize)return "primary-size-change";
        if(first!=end.first)return "primary-pointer-change";
        if(secondaryCapacity!=end.secondaryCapacity)return "secondary-capacity-change";
        if(secondarySize!=end.secondarySize)return "secondary-size-change";
        if(second!=end.second)return "secondary-pointer-change";
        return "header-change";
    }
    uint32_t sizeAt(unsigned offset)const{return offset==48?primarySize:secondarySize;}
    unsigned missing()const{return !pieces?32u:!first?48u:!second?72u:0u;}
    // On an unpublished bystander only, an exact empty triple means no
    // secondary storage. The primary is still fully scanned and rechecked.
    bool unpublished()const{return !second&&!secondarySize&&!secondaryCapacity;}
    const char* problem(bool pending=false)const{
        pending=pending&&unpublished();
        if(!pieces)return "missing-inventory";
        if(!first)return "missing-primary";
        if(!second&&!pending)return "missing-secondary";
        if(componentCapacity>224)return "component-capacity-range";
        if(primaryCapacity>128)return "primary-capacity-range";
        if(secondaryCapacity>128)return "secondary-capacity-range";
        if(componentSize>componentCapacity)return "component-over-capacity";
        if(primarySize>primaryCapacity)return "primary-over-capacity";
        if(secondarySize>secondaryCapacity)return "secondary-over-capacity";
        if(!componentSize)return "component-empty";
        if(!primarySize)return "primary-empty";
        if(!secondarySize&&!pending)return "secondary-empty";
        if(componentSize!=primarySize)return "component-primary-mismatch";
        if(!pending&&secondarySize<primarySize)return "secondary-short";
        // Check the full declared storage spans for overflow and overlap.
        const auto valid=[](uintptr_t p,size_t bytes){
            return p>=0x10000&&!(p&7)&&p<=0x800000000000ULL-bytes;
        };
        const size_t a=272ull*componentCapacity,b=80ull*primaryCapacity,c=96ull*secondaryCapacity;
        if(!valid(pieces,a))return "component-address";
        if(!valid(first,b))return "primary-address";
        if(!pending&&!valid(second,c))return "secondary-address";
        if((pieces<first+b&&first<pieces+a)||(pieces<second+c&&second<pieces+a))return "inventory-overlap";
        if(first<second+c&&second<first+b)return "overlapping-lists";
        return nullptr;
    }
    // Diagnostic only. Keep prior refusals separate from structural checks.
    // A well-formed spare/tail layout can be inspected but cannot grant a
    // new permission to publish or release. Apply AFTER visiting its tail.
    const char* hold()const{
        if(primaryCapacity!=componentSize)return "prior-primary-capacity-veto";
        if(!unpublished()&&secondaryCapacity!=primaryCapacity)return "prior-secondary-capacity-veto";
        return nullptr;
    }
    void log(const char* phase,unsigned slot,unsigned tag,unsigned side,const char* reason)const{
        logf("LIST %s slot=%u tag=%08x side=%x why=%s componentCap24=%u componentSize28=%u ptr32=%d primaryCap40=%u primarySize44=%u ptr48=%d w56=%u w60=%u secondaryCap64=%u secondarySize68=%u ptr72=%d",
            phase,slot,tag,side,reason,componentCapacity,componentSize,pieces!=0,primaryCapacity,primarySize,
            first!=0,w56,w60,secondaryCapacity,secondarySize,second!=0);
    }
};

// Script-thread preflight. Sample both sides, including populated controls,
// before borrowing any slot. Never follow a list in this survey.
bool pendingSide(uintptr_t dh,unsigned side,const Lists& h){
    uintptr_t render=0;
    return side==0x150&&h.unpublished()&&rd(dh+0x158,render)&&!render;
}
// Both views of a bystander can be primary-only at once, with different
// outfits. Require two complete primaries and two exact empty triples.
// Keep the original single-view rule for setup, the player and retirement.
struct PrimaryPair {
    uintptr_t a=0,b=0;
    Lists left{},right{};
    bool visited=false;
    bool allow(uintptr_t dh,unsigned side,uintptr_t data,const Lists& h){
        if(side==0x150){
            if(!h.unpublished()||h.problem(true)||h.hold())return false;
            uintptr_t next=0;
            if(!rd(dh+0x158,next)||!next||next==data||!right.read(next)||
               !right.unpublished()||right.problem(true)||right.hold())return false;
            a=data;b=next;left=h;
            return true;
        }
        visited=side==0x158&&a&&data==b&&h==right;
        return visited;
    }
    bool stable(uintptr_t dh)const{
        if(!a)return true;
        uintptr_t first=0,second=0;
        return visited&&!left.recheck(a)&&!right.recheck(b)&&
            rd(dh+0x150,first)&&first==a&&rd(dh+0x158,second)&&second==b;
    }
};
// After a preview has been deleted, its meshes must be absent on both
// sides of every remaining outfit, including the player and new arrivals.
struct RetiredKit {
    uint32_t kit;
    const uintptr_t* meshes;
    uintptr_t handler;
    bool absent(const Lists& h,uintptr_t data)const{
        if(!kit||!handler||!meshes||!meshes[0]||!meshes[1]||!meshes[2])return false;
        for(unsigned i=0;i<h.componentSize;i++){
            uint32_t item=0;
            if(!rd(h.pieces+272ull*i+16,item)||item==kit)return false;
        }
        for(unsigned offset:{48u,72u}){
            auto list=offset==48?h.first:h.second;
            for(unsigned i=0;i<h.sizeAt(offset);++i){
                uintptr_t entries[9]{};
                if(!safe_read(list+i*(offset==48?80:96),entries,sizeof entries))return false;
                for(unsigned j=0;j<3;++j){
                    auto mesh=entries[3*j];
                    if((!mesh&&entries[3*j+1])||mesh==meshes[0]||mesh==meshes[1]||mesh==meshes[2])return false;
                }
            }
        }
        return !h.recheck(data);
    }
};
bool survey(uintptr_t player,const RetiredKit* retired=nullptr){
    Generation g{};
    if(!g.read(player)||!g.occupied())return false;
    unsigned samples=0,blocked=0,pairs=0;
    std::vector<uint32_t> tags(g.capacity),end(g.capacity);
    if(!safe_read(g.slots,tags.data(),tags.size()*4)||tags[g.index]!=g.tag)return false;
    for(unsigned i=0;i<g.capacity;++i){
        if((tags[i]&g.mask)!=g.mask)continue;
        const auto ped=g.storage+i*size_t(g.stride);
        uintptr_t dh=0,check=0;
        if(!rd(ped+40,dh)||(!dh&&ped==player))return false;
        if(!dh)continue;
        if(retired&&dh==retired->handler)return false;
        PrimaryPair pair{};
        for(unsigned side:{0x150u,0x158u}){
            uintptr_t data=0;
            if(!rd(dh+side,data))return false;
            if(data){
                Lists h{};
                Lists changed{};const bool read=h.read(data);
                const char* why=read?h.recheck(data,&changed):"header-read";
                const bool hasChange=why&&read&&strcmp(why,"header-reread");
                if(!why)why=h.problem(ped!=player&&(pendingSide(dh,side,h)||pair.allow(dh,side,data,h)));
                if(!why)why=h.hold();
                if(!why&&retired&&!retired->absent(h,data))return false;
                ++samples;
                if((!retired&&samples<=64)||(why&&blocked<(retired?1u:16u))){
                    if(read)h.log("preflight",i,tags[i],side,why?why:"present");
                    else logf("LIST preflight slot=%u tag=%08x side=%x why=header-read sizes=unknown",i,tags[i],side);
                    if(hasChange)changed.log("preflight-end",i,tags[i],side,why);
                }
                if(why)++blocked;
            }
            if(!rd(dh+side,check)||check!=data)return false;
        }
        if(!pair.stable(dh)||!rd(ped+40,check)||check!=dh)return false;
        if(pair.a)++pairs;
    }
    const bool stable=g.live(player)&&safe_read(g.slots,end.data(),end.size()*4)&&tags==end;
    logf("LIST survey samples=%u blocked=%u stable=%d primaryPairs=%u player=%u",samples,blocked,stable,pairs,g.index);
    return stable&&samples&&!blocked;
}

// One unique writer per target call. Publish only complete immutable records.
// The callback only records. The reporter never dereferences saved game pointers.
struct Detail {
    const char* why="unclassified";
    unsigned slot=~0u,tag=0,side=0,list=0,index=~0u,lod=~0u;
    Lists header{},subject{},render{},changed{};
    bool have=false,haveSubject=false,haveRender=false,changedHeader=false;
    bool fail(const char* text){why=text;return false;}
    bool stable(const Lists& h,uintptr_t data){
        if(auto reason=h.recheck(data,&changed)){
            changedHeader=strcmp(reason,"header-reread")!=0;
            return fail(reason);
        }
        return true;
    }
};
struct Event {
    Detail d{};
    unsigned code=0,lod=~0u;
    std::atomic<bool> ready{false},printed{false};
};
std::array<Event,32> events{};
std::array<std::atomic<unsigned>,13> outcomes{};
void record(unsigned seq,unsigned code,const Detail& d,unsigned lod){
    ++outcomes[code];
    if(seq>=events.size())return;
    auto& e=events[seq];
    e.d=d;e.code=code;e.lod=lod;
    e.ready.store(true,std::memory_order_release);
}
void reportEvents(){
    // Called by the serial script reporter, also after unregister + drain.
    for(unsigned i=0;i<events.size();++i){
        auto& e=events[i];
        if(!e.ready.load(std::memory_order_acquire)||e.printed.exchange(true))continue;
        auto& d=e.d;
        logf("ATLAS target call=%u code=%u why=%s targetLod=%d slot=%d tag=%08x side=%x list=%u index=%d lod=%d",
             i+1,e.code,d.why,int(e.lod),int(d.slot),d.tag,d.side,d.list,int(d.index),int(d.lod));
        if(d.haveSubject)d.subject.log("subject",target.gen.index,target.gen.tag,0x150,"observed");
        if(d.haveRender)d.render.log("subject",target.gen.index,target.gen.tag,0x158,"observed");
        if(d.changedHeader)d.changed.log("callback-end",d.slot,d.tag,d.side,d.why);
        if(!strcmp(d.why,"header-read")||!strcmp(d.why,"subject-header")||!strcmp(d.why,"header-reread"))
            logf("LIST callback slot=%u tag=%08x side=%x why=%s sizes=unknown",d.slot,d.tag,d.side,d.why);
        if(d.have)d.header.log("callback",d.slot,d.tag,d.side,d.why);
    }
    auto n=seen.load();
    if(n)for(unsigned i=0;i<outcomes.size();++i)
        if(auto count=outcomes[i].load())logf("ATLAS outcomes code=%u total=%u detailLimit=%u",i,count,unsigned(events.size()));
}
bool otherGroup(uintptr_t sg,const Match& m,Detail& d){
    if(!sg)return true;
    uint16_t n=0;uintptr_t shaders=0;
    if(sg==m.sg)return d.fail("shared-group");
    if(!rd(sg+24,n)||n>128||!rd(sg+16,shaders)||(!shaders&&n))return d.fail("group-read");
    for(unsigned i=0;i<n;++i){
        uintptr_t sh=0,p=0;
        if(!rd(shaders+8*i,sh)||!sh)return d.fail("shader-read");
        if(sh==m.sh)return d.fail("shared-shader");
        if(!rd(sh+16,p)||!p)return d.fail("params-read");
        if(p==m.params)return d.fail("shared-params");
        if(m.desc.block){
            Desc other{};
            if(!other.read(sh))return d.fail("descriptor-read");
            if(other.shares(m.desc))return d.fail("shared-descriptor");
        }
    }
    return true;
}
bool exclusive(const Target& x,const Match& m,uintptr_t row,bool retiringCopy=false,Detail* detail=nullptr){
    Detail local{};auto& d=detail?*detail:local;
    RawPool pool{};uintptr_t pp=0;
    if(!rd(g_base+RVA_PED_POOL,pp)||!rd(pp,pool)||!pool.storage||!pool.slots||!pool.mask||
       !pool.capacity||pool.capacity>16384||pool.stride<0x40||pool.stride>0x4000)return d.fail("pool-read");
    bool player=false,doll=false;
    for(unsigned i=0;i<pool.capacity;++i){
        d.slot=i;d.tag=d.side=d.list=0;d.index=d.lod=~0u;d.have=false;
        if(!rd(pool.slots+4*i,d.tag))return d.fail("tag-read");
        if((d.tag&pool.mask)!=pool.mask)continue;
        auto ped=pool.storage+size_t(i)*pool.stride;
        if(ped==x.ped){if(retiringCopy)return d.fail("retiring-copy");doll=true;continue;}
        uintptr_t dh=0;
        if(!rd(ped+40,dh))return d.fail("handler-read");
        if(dh==x.dh)return d.fail("shared-handler");
        if(ped==x.player)player=dh!=0;
        if(!dh||retiringCopy)continue;
        uintptr_t table=0,check=0;
        if(!rd(dh+0x300,table))return d.fail("table-read");
        if(table==row)return d.fail("shared-row");
        PrimaryPair pair{};
        uintptr_t mainData=0;Lists mainHeader{};
        for(unsigned side:{0x150u,0x158u}){
            d.side=side;d.list=0;d.index=d.lod=~0u;d.have=false;
            uintptr_t data=0;
            if(!rd(dh+side,data))return d.fail("side-read");
            if(data){
                auto& h=d.header;
                if(!(d.have=h.read(data)))return d.fail("header-read");
                if(auto why=h.problem(ped!=x.player&&(pendingSide(dh,side,h)||pair.allow(dh,side,data,h)))){
                    d.list=h.missing();
                    return d.fail(why);
                }
                for(unsigned offset:{48u,72u}){
                    d.list=offset;
                    auto list=offset==48?h.first:h.second;
                    for(unsigned k=0;k<h.sizeAt(offset);++k)for(unsigned j=0;j<3;++j){
                        d.index=k;d.lod=j;
                        uintptr_t sg=0,mesh=0,own=0;
                        auto entry=list+k*(offset==48?80:96)+24*j;
                        if(!rd(entry,mesh)||!rd(entry+8,sg))return d.fail("lod-read");
                        if(!otherGroup(sg,m,d))return false;
                        if(sg&&!mesh)return d.fail("orphan-group");
                        if(!mesh)continue;
                        if(!rd(mesh+16,own))return d.fail("mesh-read");
                        if(!otherGroup(own,m,d))return false;
                    }
                }
                d.list=0;d.index=d.lod=~0u;
                if(!d.stable(h,data))return false;
                if(auto why=h.hold())return d.fail(why);
                if(side==0x150)mainHeader=h;
            }
            if(!rd(dh+side,check)||check!=data)return d.fail("side-change");
            if(side==0x150)mainData=data;
        }
        d.side=0x150;d.have=mainData!=0;d.header=mainHeader;
        if(!rd(dh+0x150,check)||check!=mainData)return d.fail("side-change");
        if(mainData&&!d.stable(mainHeader,mainData))return false;
        if(!pair.stable(dh))return d.fail("primary-pair-change");
        if(mainData&&mainHeader.unpublished()&&!pair.a&&!pendingSide(dh,0x150,mainHeader))return d.fail("publication-change");
        d.side=0;d.have=false;
        uint32_t tag=0;
        if(!rd(dh+0x300,check)||check!=table||!rd(ped+40,check)||check!=dh||
           !rd(pool.slots+4*i,tag)||tag!=d.tag)return d.fail("occupant-change");
    }
    d.slot=~0u;d.tag=d.side=d.list=0;d.index=d.lod=~0u;d.have=false;
    if(!player)return d.fail("no-player");
    return retiringCopy||doll||d.fail("no-copy");
}
unsigned select(const Target& x,uintptr_t tbl,uintptr_t sg,uint32_t comp,uint32_t flag,Match& m,Detail* detail=nullptr){
    Detail local{};auto& d=detail?*detail:local;
    auto reject=[&](unsigned code,const char* text){d.why=text;return code;};
    if(!x.asset||!x.t||!x.key||!x.dh||!x.ped||x.player==x.ped||tbl!=x.dh+0x2f0||comp||flag>1||
       ptr(x.ped,40)!=x.dh||ptr(x.player,40)==x.dh)return reject(1,"identity-or-arguments");
    if(img.key!=x.key||resource(false)!=x.t||ptr(x.t,40)!=x.t+80||ptr(x.t,88)!=x.t||val<uint8_t>(x.t,63)!=28||
       val<uint16_t>(x.t,56)!=4096||val<uint16_t>(x.t,58)!=4096)return reject(2,"resource");
    // Setup also runs between primary construction and publication. In that
    // case H+158 must remain null throughout and all three secondary fields
    // must be zero. A hit here still needs post-publication retainedViews().
    uintptr_t data=0,renderData=0;
    for(unsigned side:{0x150u,0x158u}){
        d.side=side;d.slot=x.gen.index;d.tag=x.gen.tag;
        auto& base=side==0x150?data:renderData;
        auto& h=side==0x150?d.subject:d.render;
        auto& have=side==0x150?d.haveSubject:d.haveRender;
        if(!rd(x.dh+side,base))return reject(3,"subject-side");
        if(!base&&side==0x158&&d.subject.unpublished())continue;
        if(!base)return reject(3,"subject-side");
        if(!(have=h.read(base)))return reject(3,"subject-header");
        const bool early=pendingSide(x.dh,side,h);
        if(auto why=h.problem(early)){d.list=h.missing();return reject(3,why);}
        if(auto why=h.hold())return reject(3,why);
        if(h.componentSize!=1||h.primarySize!=1||(!early&&h.secondarySize!=1))return reject(3,"subject-list");
    }
    const auto list=d.subject.first;
    // A stale or different copy cannot certify this setup. Check all LOD pairs.
    auto stableSubject=[&](){
        for(unsigned side:{0x150u,0x158u}){
            d.side=side;
            auto& h=side==0x150?d.subject:d.render;
            const auto addr=side==0x150?data:renderData;
            uintptr_t current=0;
            if(!rd(x.dh+side,current)||current!=addr)return d.fail("subject-side-change");
            if(!addr){
                if(side!=0x158||!pendingSide(x.dh,0x150,d.subject))return d.fail("subject-publication");
                continue;
            }
            if(!d.stable(h,addr))return false;
        }
        d.side=0;
        return true;
    };
    auto paired=[&](){
        if(!stableSubject())return false;
        for(unsigned j=0;j<3;++j){
            uintptr_t mesh=0,group=0;
            d.side=0x150;d.list=48;d.lod=j;d.index=0;
            if(!rd(list+24*j,mesh)||!rd(list+24*j+8,group)||!mesh||!group)return d.fail("subject-lod");
            for(unsigned side:{0x150u,0x158u}){
                auto& h=side==0x150?d.subject:d.render;
                if(side==0x158&&!renderData)continue;
                for(unsigned off:{48u,72u}){
                    if(off==72&&h.unpublished())continue;
                    d.side=side;d.list=off;
                    auto e=(off==48?h.first:h.second)+24*j;
                    uintptr_t a=0,b=0;
                    if(!rd(e,a)||!rd(e+8,b))return d.fail("subject-pair-read");
                    if(a!=mesh||b!=group)return d.fail("subject-pair-mismatch");
                }
            }
        }
        d.list=0;d.lod=d.index=~0u;
        return stableSubject();
    };
    if(!paired())return 3;
    if(!renderData){
        uint32_t kit=0;
        if(!rd(d.subject.pieces+16,kit)||kit!=x.asset->kit)return reject(3,"early-kit");
        for(unsigned j=0;j<3;j++){
            auto mesh=ptr(list,24*j),inst=ptr(list,24*j+8);
            const auto& l=x.asset->lod[j];
            Match check{};char label[32]{};
            if(!mesh||!inst||ptr(mesh,16)!=mesh+l.group||!material(inst,check)||check.slot!=4||
               !safe_read(mesh+l.label,label,strlen(l.text)+1)||strcmp(label,l.text))
                return reject(3,"early-profile");
        }
    }
    if(!material(sg,m))return reject(4,"diffuse-material");
    for(unsigned i=0;i<3;++i){
        if(ptr(list,24*i+8)!=sg)continue;
        m.lod=i;
        auto mesh=ptr(list,24*i),own=ptr(mesh,16);
        auto& l=x.asset->lod[i];
        char label[32]{};
        if(!mesh||own!=mesh+l.group||!safe_read(mesh+l.label,label,strlen(l.text)+1)||
           strcmp(label,l.text))return reject(5,"mesh-profile");
        if(!otherGroup(own,m,d))return 5;
        for(unsigned j=0;j<3;j++)if(j!=i){
            auto sibling=ptr(list,24*j);
            if(!sibling||!otherGroup(ptr(sibling,16),m,d)||!otherGroup(ptr(list,24*j+8),m,d))return 5;
        }
        uintptr_t row=0,word=0;
        if(!rd(tbl+16,row))return reject(6,"row-pointer-read");
        if(!row)return reject(6,"row-null");
        if(!rd(row,word))return reject(6,"row-read");
        if(!(word>>63))return reject(6,"row-not-tagged");
        if(!exclusive(x,m,row,false,&d))return 6;
        d.slot=x.gen.index;d.tag=x.gen.tag;
        if(!paired())return 6;
        d.slot=~0u;d.tag=0;
        if(ptr(x.dh,0x150)!=data||ptr(tbl,16)!=row||
           ptr(row,0)!=word||ptr(list,24*i+8)!=sg||ptr(list,24*i)!=mesh)return reject(6,"subject-change");
        m.row=row;m.word=word;
        return 0;
    }
    return reject(7,"group-not-on-subject");
}
// Remember every group, shader, parameter block and drawable to which we
// could have published a private view, including failed readbacks. No
// allocation, recycling, or clearing on the render threads. Refuse overflow.
std::array<std::atomic<uintptr_t>,64> exposed{};
bool remember(uintptr_t p){
    if(!p)return false;
    for(auto& e:exposed){
        uintptr_t empty=0;
        if(e.compare_exchange_strong(empty,p)||empty==p)return true;
    }
    return false;
}
struct Flight { Flight(){++busy;} ~Flight(){--busy;} };
using ApplyObject=void(uintptr_t,uint32_t,uintptr_t);
bool knownSetter(){
    uint8_t code[236];
    if(!safe_read(g_base+0x293e90,code,sizeof code))return false;
    uint32_t c=~0u;
    for(uint8_t b:code){
        c^=b;
        for(int i=0;i<8;i++)c=(c>>1)^((c&1)?0xedb88320u:0u);
    }
    return ~c==0xf2791ce5u;
}
// Native stock-only witness. No setter, dictionary, added items or raw streams.
struct Sample {
    uintptr_t data=0,render=0,table=0,word=0,group=0,array=0,mesh=0,own=0,ownVal=0,value=0;
    uintptr_t resolved=0,secondary=0,component=0,descValue=0;
    uint32_t kit=0,local=0;
    int lod=-1;
    Lists h{},r{};
    Match m{};
    bool valid=false,ownOk=false,stable=false;
    void take(uintptr_t tbl,uintptr_t sg){
        group=sg;
        if(!sg||!target.gen.live(target.ped)||ptr(target.ped,40)!=target.dh)return;
        table=ptr(tbl,16);word=ptr(table,0);
        data=ptr(target.dh,0x150);render=ptr(target.dh,0x158);
        if(render)r.read(render);
        if(!h.read(data)||h.primarySize!=1||h.componentSize!=1||!h.first||!h.pieces)return;
        component=h.pieces;
        if(!rd(component+16,kit))return;
        for(int i=0;i<3;i++)if(ptr(h.first+24*i,8)==sg){
            if(lod!=-1){lod=-2;return;}
            lod=i;
        }
        if(lod<0)return;
        mesh=ptr(h.first,24*lod);
        if(h.secondarySize==1&&h.second)secondary=ptr(h.second+24*lod,8);
        if(mesh)own=ptr(mesh,16);
        Match orig{};
        if(own&&material(own,orig))ownOk=rd(orig.params+8*orig.slot,ownVal);
        array=ptr(sg,16);
        valid=material(sg,m)&&rd(m.params+8*m.slot,value);
        uint32_t dw=0;
        if(valid&&m.desc.words&&rd(m.desc.words,dw))descValue=dw;
        constexpr unsigned offset[]={44,40,48};
        if(rd(component+offset[lod],local)){
            const auto pool=g_base+0xa92e700; // 4695fb + a4c5105
            uint32_t idx=local&0x3fffff,stride=0;
            auto bits=ptr(pool,96),storage=ptr(pool,56);
            uint8_t byte=0;
            if(idx<0x3fffff&&bits&&storage&&rd(pool+64,stride)&&stride>=8&&stride<=4096&&
               rd(bits+(idx>>3),byte)&&(byte&(1u<<(idx&7)))){
                auto dict=ptr(storage+size_t(idx)*stride,0);
                if(dict&&ptr(dict,48))resolved=ptr(ptr(dict,48),0);
            }
        }
        stable=target.gen.live(target.ped)&&ptr(target.ped,40)==target.dh&&ptr(target.dh,0x150)==data&&
            ptr(target.dh,0x158)==render&&!h.recheck(data)&&(!render||!r.recheck(render))&&
            ptr(h.first+24*lod,8)==sg&&ptr(tbl,16)==table&&ptr(table,0)==word;
    }
    void show(unsigned n,const char* stage)const{
        logf("STOCK %u %s stable=%d kit=%08x lod=%d component=%llx local=%x resolved=%llx mesh=%llx data=%llx render=%llx primary=%llx/%u secondary=%llx/%u copy=%llx renderSecond=%llx/%u",n,stage,stable,kit,lod,component,local,resolved,mesh,data,render,h.first,h.primarySize,h.second,h.secondarySize,secondary,r.second,r.secondarySize);
        logf("BIND %u %s valid=%d table=%llx word=%llx group=%llx array=%llx shader=%llx params=%llx block=%llx words=%llx d0=%llx slot=%u value=%llx own=%llx ownOk=%d ownVal=%llx",n,stage,valid,table,word,group,array,m.sh,m.params,m.desc.block,m.desc.words,descValue,m.slot,value,own,ownOk,ownVal);
    }
};
struct SeenStock {
    Sample before{},after{};
    Detail d{};
    DWORD thread=0;
    uint64_t tick=0;
    uint32_t component=0,flag=0;
    bool checked=false,unique=false;
    std::atomic<bool> ready{false};
};
SeenStock records[72]{};
void logStock(){
    static bool printed[72]{};
    for(unsigned i=0;i<72;i++){
        auto& e=records[i];
        if(printed[i]||!e.ready.load())continue;
        printed[i]=true;
        logf("EVENT %u thread=%lu tick=%llu comp=%x flag=%x aliasChecked=%d unique=%d why=%s slot=%d tag=%08x side=%x list=%u index=%d lod=%d",i,e.thread,e.tick,e.component,e.flag,e.checked,e.unique,e.d.why,e.d.slot,e.d.tag,e.d.side,e.d.list,e.d.index,e.d.lod);
        e.before.show(i,"before");e.after.show(i,"after");
    }
}
uintptr_t setup(uintptr_t tbl,uintptr_t sg,uint32_t comp,uint32_t flag){
    Flight flight;
    ++entries;
    if(!enabled.load()||tbl!=target.dh+0x2f0)return original(tbl,sg,comp,flag);
    const auto i=seen.fetch_add(1);
    if(i>=72)return original(tbl,sg,comp,flag);
    auto& e=records[i];
    e.thread=GetCurrentThreadId();e.tick=GetTickCount64();e.component=comp;e.flag=flag;
    e.before.take(tbl,sg);
    auto result=original(tbl,sg,comp,flag);
    e.after.take(tbl,sg);
    if(e.after.stable&&e.after.valid&&e.after.table){
        e.checked=true;
        e.unique=exclusive(target,e.after.m,e.after.table,false,&e.d);
        if(!e.unique)++miss;
    }
    e.ready.store(true);
    return result;
}
}

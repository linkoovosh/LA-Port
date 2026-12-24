// Included in photo. Read-only proof for the one-shot preview, separate
// from the F5 flow (which has no checked DELETE_PED receipt here).
bool noEntity(H h){
    vise::NativeCall nc{};nc.push_handle(h);
    return h.valid() && call(nat::DOES_ENTITY_EXIST,nc) && !nc.return_bool() && !ped_ptr_by_handle(h);
}
struct RetireProof {
    at::Generation birth{};
    H h{};
    uintptr_t actor=0,dh=0,player=0,texture=0;
    uint64_t key=0;
    uint32_t kit=0;
    bool erased=false;
    bool pin(H copy,uintptr_t p,uintptr_t me,uint32_t k){
        if(actor||!copy.valid()||!me||me==p||!k||!birth.read(p)||!birth.occupied()||
           !rd(p+40,dh)||!birth.live(p))return false;
        actor=p;player=me;h=copy;kit=k;
        logf("single birth actor=%llx handler=%llx index=%u tag=%08x handle=%llx/%llx",p,dh,birth.index,birth.tag,h.lo,h.hi);
        return true;
    }
    bool current(H copy,uintptr_t p)const{
        return actor&&actor==p&&same_h(h,copy)&&birth.live(p);
    }
    bool compatible()const{
        const auto& t=at::target;
        return !t.asset||(t.ped==actor&&t.player==player&&t.gen.layout(birth)&&
            t.gen.tag==birth.tag&&t.t==texture&&t.key==key&&t.asset->kit==kit);
    }
};
struct Audit {
    const RetireProof& r;
    const char* why="unchecked";
    unsigned index=0,actors=0,groups=0,materials=0;
    bool deleted=false,layout=false,gone=false,playerSeen=false,actorReuse=false,handlerReuse=false,clear=false;
    uint32_t now=0;
    std::unordered_set<uintptr_t> touched,checked;
    bool deny(const char* reason){why=reason;return false;}
    bool reference(uintptr_t value)const{
        if(!value)return false;
        const auto untag=value&0x7fffffffffffffffULL;
        return (r.texture&&(untag==r.texture||untag==r.texture+80))||
            (r.key&&(value==r.key||untag==(r.key&0x7fffffffffffffffULL)))||
            untag==mg::reserved||value==0x9538037e4ad7f822ULL||value==0x925e9321195a0675ULL;
    }
    bool group(uintptr_t sg){
        if(!sg)return true;
        if(touched.count(sg))return deny("published-group");
        if(!checked.insert(sg).second)return true;
        uint16_t count=0;uintptr_t shaders=0;
        if(++groups>65536||!rd(sg+24,count)||count>128||!rd(sg+16,shaders)||(!shaders&&count))return deny("group-read");
        for(unsigned i=0;i<count;++i){
            uintptr_t sh=0,params=0;
            if(++materials>131072||!rd(shaders+i*8,sh)||!sh||!rd(sh+16,params)||!params)return deny("shader-read");
            if(touched.count(sh)||touched.count(params))return deny("published-shader");
            at::Desc desc{};
            if(!desc.read(sh))return deny("descriptor-read");
            if(desc.block&&(touched.count(desc.block)||touched.count(desc.words)))return deny("published-descriptor");
            // Read every texture parameter described by this shader, including
            // non-diffuse inputs. Never dereference an old, detached pointer.
            uintptr_t fx=0,effect=0,records=0;
            uint8_t n=0;
            if(!rd(sh,fx)||!fx||!rd(fx,effect)||!effect||!rd(effect+4,n)||!n||n>96||
               !rd(effect+80,records)||!records)return deny("effect-read");
            for(unsigned j=0;j<n;++j){
                const auto rec=records+16*j;
                uint8_t kind=0;uint16_t slot=0;
                if(!rd(rec+12,kind))return deny("parameter-read");
                if(kind)continue;
                uintptr_t value=0;
                if(!rd(rec+8,slot)||slot>=32||!rd(params+8*slot,value))return deny("texture-read");
                if(reference(value))return deny("shader-reference");
            }
            uintptr_t end=0;
            at::Desc after{};if(!after.read(sh)||!(after==desc))return deny("descriptor-change");
            if(!rd(sh+16,end)||end!=params||!rd(shaders+i*8,end)||end!=sh)return deny("shader-change");
        }
        return true;
    }
    at::Lists observed{};
    unsigned observedSide=0,observedTag=0;
    bool haveHeader=false;
    unsigned observedList=0,entry=~0u,lod=~0u;
    at::Lists changed{};
    bool changedHeader=false;
    bool stable(uintptr_t data){
        if(auto reason=observed.recheck(data,&changed)){
            changedHeader=strcmp(reason,"header-reread")!=0;
            return deny(reason);
        }
        return true;
    }
    bool appearance(uintptr_t data,unsigned side,uintptr_t dh){
        observedSide=side;
        if(!(haveHeader=observed.read(data)))return deny("header-read");
        if(auto reason=observed.problem(index!=playerSlot&&at::pendingSide(dh,side,observed))){observedList=observed.missing();return deny(reason);}
        observedList=32;
        const auto n=observed.componentSize;
        const auto pieces=observed.pieces;
        for(unsigned i=0;i<n;++i){
            entry=i;uint32_t item=0;
            if(!rd(pieces+size_t(i)*0x110+16,item))return deny("piece-read");
            if(item==r.kit)return deny("live-kit");
        }
        for(unsigned off:{48u,72u}){
            const auto list=off==48?observed.first:observed.second;
            observedList=off;
            for(unsigned i=0;i<observed.sizeAt(off);++i)for(unsigned k=0;k<3;++k){
                entry=i;lod=k;
                uintptr_t mesh=0,sg=0,own=0;
                const auto e=list+i*(off==48?80:96)+24*k;
                if(!rd(e,mesh)||!rd(e+8,sg))return deny("lod-read");
                if(touched.count(mesh))return deny("published-mesh");
                if(!group(sg))return false;
                if(sg&&!mesh)return deny("orphan-group");
                if(!mesh)continue;
                if(!rd(mesh+16,own))return deny("mesh-read");
                if(!group(own))return false;
                // Recognise an imported mesh even when no callback ran.
                if(at::target.asset){
                    for(const auto& l:at::target.asset->lod)if(own==mesh+l.group){
                        char label[32]{};
                        if(!safe_read(mesh+l.label,label,strlen(l.text)+1))return deny("label-read");
                        if(!strcmp(label,l.text))return deny("live-mesh");
                    }
                }
            }
            entry=lod=~0u;uintptr_t again=0;
            if(!rd(data+off,again)||again!=list)return deny("list-change");
        }
        observedList=0;
        if(!stable(data))return false;
        if(auto why=observed.hold())return deny(why);
        return true;
    }
    unsigned playerSlot=~0u;
    bool draw(uintptr_t dh){
        uintptr_t rows=0;
        if(!rd(dh+0x300,rows))return deny("table-read");
        if(rows){
            uintptr_t row[16]{};
            if(!safe_read(rows,row,sizeof row))return deny("row-read");
            for(auto value:row)if(reference(value))return deny("row-reference");
        }
        uintptr_t mainData=0;at::Lists mainHeader{};
        for(unsigned side:{0x150u,0x158u}){
            uintptr_t data=0,again=0;
            observedSide=side;haveHeader=false;
            if(!rd(dh+side,data))return deny("side-read");
            if(data&&!appearance(data,side,dh))return false;
            if(!rd(dh+side,again)||again!=data)return deny("side-change");
            if(side==0x150){mainData=data;mainHeader=observed;}
        }
        uintptr_t end=0;
        observedSide=0x150;haveHeader=mainData!=0;observed=mainHeader;
        if(!rd(dh+0x150,end)||end!=mainData)return deny("side-change");
        if(mainData&&!stable(mainData))return false;
        if(mainData&&mainHeader.unpublished()&&!at::pendingSide(dh,0x150,mainHeader))return deny("publication-change");
        haveHeader=false;observedSide=0;
        return (rd(dh+0x300,end)&&end==rows)||deny("table-change");
    }
    bool run(){
        if(at::unknownExposure)return deny("unknown-exposure");
        if(at::installed||at::enabled.load()||at::busy.load())return deny("callbacks");
        if(!r.actor){
            if(at::target.asset||r.h.valid()||r.erased||r.texture||mg::texture)return deny("missing-identity");
            why="no-copy";return clear=true;
        }
        if(!r.compatible()||r.texture!=mg::texture||r.key!=mg::color)return deny("target-identity");
        deleted=r.erased&&noEntity(r.h);
        if(!deleted)return deny("no-delete-receipt");
        const auto& b=r.birth;
        at::Generation current{};
        layout=current.read(r.actor)&&current.layout(b);
        if(!layout)return deny("pool-layout");
        now=current.tag;
        actorReuse=current.occupied();
        gone=!actorReuse||now!=b.tag;
        if(!gone)return deny("original-tag");
        if(real_player_ptr()!=r.player||r.player==r.actor)return deny("player-identity");
        for(auto& a:at::exposed)if(auto p=a.load())touched.insert(p);
        std::vector<uint32_t> tags(b.capacity),end(b.capacity);
        if(!safe_read(b.slots,tags.data(),tags.size()*4)||tags[b.index]!=now)return deny("tags");
        for(index=0;index<b.capacity;++index){
            if((tags[index]&b.mask)!=b.mask)continue;
            ++actors;observedTag=tags[index];
            auto p=b.storage+size_t(index)*b.stride;
            uintptr_t dh=0,again=0;
            if(!rd(p+40,dh))return deny("handler-read");
            if(p==r.player){playerSeen=dh!=0;playerSlot=index;}
            bool recycled=dh&&(dh==r.dh||dh==at::target.dh);
            if(p==r.actor||recycled){
                auto id=entity_guid(p);
                if(!id.valid()||same_h(id,r.h)||!exists(id))return deny("occupant-identity");
                handlerReuse|=recycled;
            }
            if(dh&&!draw(dh))return false;
            if(!rd(p+40,again)||again!=dh)return deny("handler-change");
        }
        if(!playerSeen)return deny("missing-player");
        at::Generation after{};
        if(!after.read(r.actor)||!b.layout(after)||after.tag!=now||
           !safe_read(b.slots,end.data(),end.size()*4)||end!=tags)return deny("pool-change");
        if(at::busy.load()||at::installed||at::enabled.load()||!noEntity(r.h))return deny("late-callback-or-handle");
        why="clear";return clear=true;
    }
    void report()const{
        if(changedHeader)changed.log("retirement-end",index,observedTag,observedSide,why);
        if(observedSide)logf("LIST audit slot=%u tag=%08x side=%x list=%u index=%d lod=%d why=%s sizes=%s",
            index,observedTag,observedSide,observedList,int(entry),int(lod),why,haveHeader?"recorded":"unknown");
        if(haveHeader)observed.log("retirement",index,observedTag,observedSide,why);
        logf("single proof receipt=%d deleted=%d layout=%d gone=%d tag=%08x/%08x actorReuse=%d handlerReuse=%d player=%d clear=%d why=%s slot=%u actors=%u groups=%u shaders=%u",
            r.erased,deleted,layout,gone,r.birth.tag,now,actorReuse,handlerReuse,playerSeen,clear,why,index,actors,groups,materials);
    }
};

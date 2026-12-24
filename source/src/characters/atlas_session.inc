namespace ai::mage::atlas {
vise_handle_t handle{};
bool installed=false;
unsigned reported=0;
// The local argument copy is safe only for this reviewed synchronous consumer.
// A runner that maps the game as a DLL turns each "mov r64, gs:[0x58]" into "call <thunk>; nop4"
// (larp-loader tls.rs). The rdx thunk is "mov rdx, gs:[0x58]; lea rdx, [rdx + index*8]; ret" in a
// page the runner allocates near the image, so the call's displacement and the TLS index differ
// between runners, runs and machines (#95: Vodka 0.7.7 / 0.8.1 put it above the image).
bool tlsAccessor(uintptr_t at){
    constexpr uint8_t load[]={0x65,0x48,0x8b,0x14,0x25,0x58,0,0,0,0x48,0x8d,0x92};
    uint8_t t[17]{};int32_t slot=0;
    if(!safe_read(at,t,sizeof t)||memcmp(t,load,sizeof load)||t[16]!=0xc3)return false;
    memcpy(&slot,t+12,4);
    return slot>0 && slot%8==0 && slot<=8*1088;
}
bool knownSetup(){
    uint8_t code[0x208];
    if(!safe_read(g_base+0x293c10,code,sizeof code))return false;
    // KL PID 12792. Compare only the local read buffer. At these five sites
    // the runner translated the same GS load to the same TLS accessor.
    constexpr uint8_t stock[]={0x65,0x48,0x8b,0x14,0x25,0x58,0,0,0};
    constexpr uint8_t nop4[]={0x0f,0x1f,0x40,0};
    if(code[0x13]==0xe8&&memcmp(code+0x13+5,nop4,sizeof nop4)==0){
        // The layout reviewed first (its thunk page right below the image) is kept as it was.
        constexpr uint8_t first[]={0xe8,0x18,0xc4,0xd5,0xff};
        int32_t disp=0;memcpy(&disp,code+0x13+1,4);
        const uintptr_t thunk=g_base+0x293c28+static_cast<int64_t>(disp);
        if(memcmp(code+0x13,first,sizeof first)&&!tlsAccessor(thunk))return false;
        for(int rva:{0x297e18,0x298218,0x298240,0x28bc03}){
            uint8_t ref[9]{};int32_t delta=0;
            if(!safe_read(g_base+rva,ref,9)||ref[0]!=0xe8||memcmp(ref+5,nop4,sizeof nop4))return false;
            memcpy(&delta,ref+1,4);
            if(g_base+rva+5+static_cast<int64_t>(delta)!=thunk)return false;
        }
        memcpy(code+0x13,stock,sizeof stock);
    }
    uint32_t c=~0u;
    for(uint8_t b:code){
        c^=b;
        for(int i=0;i<8;++i)c=(c>>1)^((c&1)?0xedb88320u:0u);
    }
    return ~c==0xfd147635u;
}
bool watchStock(uintptr_t doll){
    Generation gen{};
    if(installed||enabled||target.asset||!selected||selected!=&current11()||!doll||!real_player_ptr()||doll==real_player_ptr()||
       !gen.read(doll)||!gen.occupied()||!ptr(doll,40)||!g_host.has_hooks()||!knownSetup())return false;
    target={nullptr,doll,real_player_ptr(),ptr(doll,40),0,0,gen};
    auto status=g_host.register_hook(0x293c10,setup,&original,&handle,signature);
    logf("STOCK register status=%d handler=%llx tickThread=%lu",int(status),target.dh,GetCurrentThreadId());
    if(status!=VISE_OK)return false;
    installed=true;enabled=true;return true;
}
bool available(const Arm& a){
    return !target.asset && (a.stock || (profile(a)&&g_host.has_hooks()&&knownSetup()&&knownSetter()));
}
bool arm(uintptr_t doll){
    if(!selected || selected->stock)return selected!=nullptr;
    auto p=proof();
    if(!active(*selected,p)||!texture||texture!=p.upload||p.key!=color||doll==real_player_ptr())return false;
    if(installed)return enabled && target.gen.live(doll) && target.ped==doll && target.dh==ptr(doll,40) &&
        target.player==real_player_ptr() && target.key==p.key && target.t==p.upload;
    if(!available(*selected)||!ptr(doll,40)||!real_player_ptr())return false;
    Generation gen{};
    if(!gen.read(doll)||!gen.occupied())return false;
    // Only register via VISE ABI 1.6. No call-site patch, no reloadable core.
    auto status=g_host.register_hook(0x293c10,setup,&original,&handle,signature);
    logf("ATLAS register status %d",int(status));
    if(status!=VISE_OK)return false;
    installed=true;
    target={profile(*selected),doll,real_player_ptr(),ptr(doll,40),p.upload,p.key,gen};
    logf("ATLAS armed kit %08x dictionary %016llx object %llx expected view %llx",
         selected->kit,p.key,p.upload,p.upload+80);
    enabled=true;
    return true;
}
void report(){
    logStock();reportEvents();
    logf("ATLAS calls %u entries %u diffuse readbacks %u lodMask %x rejection %u source %llx view %llx",
         seen.load(),entries.load(),hits.load(),mask.load(),miss.load(),oldTexture.load(),lastView.load());
}
bool retainedViews(uintptr_t ped){
    if(!installed||!enabled||target.ped!=ped||!target.gen.live(ped)||target.dh!=ptr(ped,40)||target.player!=real_player_ptr()||
       target.t!=texture||target.key!=color||!selected||profile(*selected)!=target.asset||!active(*selected,proof()))return false;
    const unsigned lodMask=mask.load();
    if(reported!=lodMask){report();reported=lodMask;}
    if(lodMask!=7)return false;
    for(unsigned side:{0x150u,0x158u}){
        auto data=ptr(target.dh,side);
        Lists h{};if(!h.read(data)||h.problem()||h.hold()||h.componentSize!=1)return false;
        for(unsigned list:{48u,72u})for(unsigned i=0;i<3;i++){
            auto e=ptr(data,list)+i*24;
            Match m;
            if(!material(ptr(e,8),m)||ptr(m.params,8*m.slot)!=texture+80||
               ptr(e,0)!=ptr(ptr(ptr(target.dh,0x150),48),24*i))return false;
        }
    }
    auto a=added(selected->kit);
    if(!a||a->files.size()!=3)return false;
    for(auto& f:a->files)if(imp::seh_loaded(f.str)!=1)return false;
    return lodMask==7;
}
void stop(){
    if(enabled.exchange(false)){report();img.last=g_now;}
}
bool drained(){
    stop();
    if(installed){
        auto status=g_host.unregister_hook(handle);
        if(status!=VISE_OK){logf("ATLAS unregister status %d",int(status));return false;}
        installed=false;
        logf("ATLAS callback removed");
    }
    if(busy.load())return false;
    // stop() can precede the last in-flight callback's result.
    static std::atomic<bool> finalReport{false};
    if(target.asset&&!finalReport.exchange(true))reportEvents();
    return true;
}
bool retired(){
    return drained() && (!target.asset || exclusive(target,{},0,true));
}
}

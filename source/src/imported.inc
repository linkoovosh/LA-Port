namespace imported {
#ifdef MODMEE_LOCAL_GARMENTS
namespace library_check {bool pendingEmpty(int i);}
#endif
bool allowed(){
    return !in_load()&&!g_pe.on&&!g_bs_on&&!bs_ask(bsn::IS_CUTSCENE_PLAYING)&&!bs_ask(bsn::IS_SAVE_IN_PROGRESS)&&!bs_ask(bsn::IS_AUTOSAVE_QUEUED)&&!bs_ask(bsn::IS_PLAYER_SWITCH_IN_PROGRESS);
}

namespace row{
bool lead() {
    return g_cc_who==g_who_played && !g_pe.on && !g_npc_browse &&
        ((g_who_played==PERSCHAR_LUCIA && wd_body_sex()==1) ||
         (g_who_played==PERSCHAR_JASON && wd_body_sex()==2));
}
bool quiet_world() { return !g_cc.open && !g_subj.on && g_doll.st == CcDoll::Off && !g_cc_release.pending && !ch_hold() && !g_bs_on; }
}
std::string note;
uint64_t deadline=0;
uintptr_t marked=0;
using H=vise::NativeHandle;
using Transfer=bool(*)(H,H,uintptr_t,uintptr_t,uint32_t);
using Step=int(*)(uint64_t,double,int,DWORD,Transfer,uintptr_t*);
Step entry=nullptr;
using ViewStep=int(*)(uint64_t,double,int,DWORD,Transfer,uintptr_t*,uint32_t(*)());
ViewStep viewStep=nullptr;
uint32_t viewerFrames(){return g_cv.frames.load();}
constexpr uint64_t magic=0x4d4d434800320001ULL;
bool gameFront();
void reset_model_mesh();
namespace outfits {
    bool matches(const std::vector<Item>&);
    bool tick(uint64_t);
    bool busy();
    void clear();
}
#include "characters/model_view.inc"
#include "characters/import_panel.inc"
int bank=-1;
appearance::ImportSwitch::Target target() {
    return {real_player_ptr(), g_who_played, g_load_over_gen, {bank, importedKit}};
}
bool take(H me,H body,uintptr_t actor,uintptr_t prog,uint32_t key){
    if(!importSwitch.accepts(target())||g_bs.st!=BodySwap::Off||!bs_same(real_player_ped(),me)||bs_same(me,body)||
       !actor||actor==real_player_ptr()||ped_ptr_by_handle(body)!=actor||!bs_same(entity_guid(actor),body)||
       !key||!prog||!bs_in_maker(prog,key)||!row::lead()||!who_fresh()||!allowed()||
       !row::quiet_world()||*bs_unsafe(me,true)||entity_model(body)!=CC_DOLL_MODEL||g_bs_sv||g_bs_sq||
       bs_hurt_get(me)<0||!exists(body)||bs_is_body(body)||!story_model(g_who_played,real_player_ptr()))return false;
    const auto items=capture(body);
    if(items.size()!=1||items[0].h!=importedKit||items[0].v!=WD_BASE)return false;
    if (!importSwitch.accepts(target())) return false;
    if (importSwitch.mode()==appearance::ImportSwitch::Mode::Model)
        return visual::begin(me,body,actor,prog,key);
    auto pos=coords_of(me);
    if(!std::isfinite(pos.x+pos.y+pos.z)||(!pos.x&&!pos.y))return false;
    const float head=bs_heading(me);
    bs_col(body,false);
    vise::NativeCall nm{},nh{};
    nm.push_handle(body);nm.push_vec3(pos);nm.push_bool(false);nm.push_bool(false);nm.push_bool(false);
    nh.push_handle(body);nh.push_f32(head*57.29578f);
    if(!call(bsn::SET_ENTITY_COORDS_NO_OFFSET,nm)||!call(bsn::SET_ENTITY_HEADING,nh))return false;
    auto now=coords_of(body);
    float err=std::abs(now.x-pos.x)+std::abs(now.y-pos.y)+std::abs(now.z-pos.z);
    logf("PLAY21 transfer actor=%llx position difference %.3f owner=%u",actor,err,key);
    if(!std::isfinite(err)||err>.6f||!bs_same(me,real_player_ped())||!allowed())return false;
    auto hurt=bs_hurt_get(me);
    if(hurt<0||!importSwitch.accepts(target()))return false;
    request_model(CC_DOLL_MODEL);
    if(!bs_change_to(body)){model_unneeded(CC_DOLL_MODEL);logf("PLAY21 handover refused");return false;}
    auto& B=g_bs;
    B=BodySwap{};B.who=g_who_played;B.model=CC_DOLL_MODEL;B.body=body;B.story=me;B.could_hurt=hurt;
    B.owner=prog;B.owner_key=key;B.owner_seen=B.t0=g_now;B.at=pos;B.head=head;B.st=BodySwap::Settle;
    importedBody=true;
    bs_maker_note(prog,key);
    bs_env_put();
    logf("PLAY21 awaiting game confirmation");
    return true;
}
HMODULE heldModule{};
void release();

bool blocked32[8]{};
modmee::models::Slot library[8];
bool picker=false,editAfterLoad=false;
#ifdef MODMEE_LOCAL_GARMENTS
// models/slots.hpp moves a slot's files (the Models tab lists every slot). Never the one being played, previewed or switched to.
bool slotInUse(int i){return i>=0&&i==bank&&(heldModule||importedBody||importSwitch.busy()||visual::live());}
[[maybe_unused]] const bool slotHook=(::mgs::models::slots::inUse=&slotInUse,true);
#endif
modmee::motion::Body leadBody{};
using Status=int(*)();
Status stage=nullptr;
int progress(){return heldModule && stage ? stage() : 0;}
#include "characters/slot_kits.inc"
template<class Accept> bool findModule(int index,Accept accept){
    if(index<0||index>=8)return false;
    const auto name=std::wstring(L"modmee_character_")+std::to_wstring(index);
    // A VISE hot copy can remain mapped after shutdown. Require a live
    // response before keeping a reference and continue past retired copies.
    auto connectSlot=[&](const std::wstring& leaf)->bool{
        HMODULE h=nullptr;
        if(!GetModuleHandleExW(0,leaf.c_str(),&h)||!h)return false;
        auto e=reinterpret_cast<Step>(GetProcAddress(h,"modmee_character_step"));
        uintptr_t p=0;
        if(!e||e(magic,0,0,0,take,&p)!=0||p!=kit32[index]){
            FreeLibrary(h);
            return false;
        }
        accept(h,e,p,leaf);
        return true;
    };
    if(connectSlot(name+L".asi"))return true;
    const auto suffix=L"."+std::to_wstring(GetCurrentProcessId())+L".asi";
    for(unsigned i=48;i>0;--i)
        if(connectSlot(name+L"."+std::to_wstring(i)+suffix))return true;
    return false;
}
bool attach(){
    release();
    return findModule(bank,[](HMODULE h,Step e,uintptr_t p,const std::wstring& leaf){
        importedKit=uint32_t(p);heldModule=h;entry=e;
        viewStep=reinterpret_cast<ViewStep>(GetProcAddress(h,"modmee_character_view_step_v1"));
        stage=reinterpret_cast<Status>(GetProcAddress(h,"modmee_character_status_v1"));
        logf("PLAY21 connected bank=%d kit=%08x module=%ls",bank,importedKit,leaf.c_str());
    });
}
#ifdef MODMEE_LOCAL_GARMENTS
// GUESS (12-19, owner 05:05 "can we do this without restarting"; modmee.ini remove_now=1, default 0 = off): Remove frees a
// loaded slot at once. VISE has no unload call (vise_host_api_v1; vise_core_reload_plugin only queues a reload, and a
// missing source keeps the old copy running) and its plugin watch leaves a moved .asi's module loaded, so every mapped
// copy of the slot is asked to retire itself (characters/module.inc modmee_character_retire_v1: hooks off, modmee.log
// closed, every entry point inert; it stays mapped). A copy VISE already shut down answers step -2 and holds nothing.
// An old module without the export that still runs keeps the next-start path. now=false only asks (the F5 labels).
using Retire=int(*)(uint64_t,int);
bool retireSlot(int n,bool now){
    if(!g_cfg.remove_now||n<0||n>=8||slotInUse(n))return false;
    if(now&&!retireSlot(n,false))return false;  // every copy agrees first, so one copy in use leaves the others running
    bool all=true;
    const bool listed=::mgs::models::slots::copies(n,[&](const std::wstring& leaf){
        HMODULE h=nullptr;
        if(!all||!GetModuleHandleExW(0,leaf.c_str(),&h)||!h)return;  // (a reference while it is called)
        if(const auto r=reinterpret_cast<Retire>(GetProcAddress(h,"modmee_character_retire_v1"))){
            const int st=r(magic,now?1:0);  // 1 holds nothing (retired or shut down), 0 live and free to retire, <0 no
            if(st<0||(now&&st!=1))all=false;
            if(now)logf("MODEL slot %d copy %ls retire: %d",n,leaf.c_str(),st);
        }else if(const auto e=reinterpret_cast<Step>(GetProcAddress(h,"modmee_character_step"))){
            uintptr_t p=0;
            if(e(magic,0,0,0,take,&p)==0)all=false;  // an old module that still runs: only a game restart lets it go
        }
        FreeLibrary(h);
    });
    return listed&&all;
}
[[maybe_unused]] const bool retireHook=(::mgs::models::slots::retire=&retireSlot,true);
#endif
int choice=-1;
// Remove (F5): removePick = the slot last pressed in the list (also one that cannot load); a second press within 4 s removes.
int removePick=-1,removeArmed=-1;
uint64_t removeUntil=0;
bool rescan=false;
std::filesystem::path folder(){return g_dir/L"modmee_characters";}
bool present(int i){
    if(i<0||i>=8||blocked32[i])return false;
    std::error_code ec;
    auto root=folder()/std::to_wstring(i);
    return std::filesystem::is_regular_file(g_dir/(L"modmee_character_"+std::to_wstring(i)+L".asi"),ec) &&
        std::filesystem::is_regular_file(root/L"modmee_people.txt",ec) &&
        std::filesystem::is_regular_file(root/L"custom.txt",ec) &&
        std::filesystem::is_regular_file(root/L"pack"/L"verified.txt",ec) &&
        std::filesystem::is_regular_file(root/L"modmee.log",ec);
}
int locate(int first){
    for(int n=0;n<8;n++)if(present((first+n)%8))return (first+n)%8;
    return -1;
}
void fail(const std::string& why){
    note=g_cc_note=why;
    logf("Character import: %s",why.c_str());
}
void rows(CcView& v){
    const bool importPending=importSwitch.pending();
    if(!row::lead() || g_subj.cross || g_pe.on)return;
    static uint64_t due=0;
    static int last=-1, display=-1;
    static int count=0;
    static bool installed=false;
    const auto now=GetTickCount64();
    if(!importSwitch.busy() && (now>=due || display!=choice || rescan)) {
        due=now+500;rescan=false;
        int i=-1;unsigned kit=0;
        std::ifstream f(folder()/L"selected.txt");
        installed=bool(f>>i>>kit);
        // A held original still identifies the requested character. Let
        // groupCopies redirect it only through verified retry links.
        if(installed && i>=0 && i<8 && (present(i) || blocked32[i]) && kit32[i]==kit && i!=last)choice=last=i;
        else if(choice<0 || choice>=8 || (!blocked32[choice] && !present(choice)))choice=locate(0);
        display=choice;
        count=0;
        for(int k=0;k<8;++k){
            auto& slot=library[k];
            const auto root=folder()/std::to_wstring(k);
            std::error_code ec;
            // A removed slot the game still has loaded waits for the next game start: not listed.
            slot.installed=std::filesystem::is_directory(root,ec)&&!std::filesystem::exists(root/L"remove-pending.txt",ec);
            slot.ready=false;
            if(!slot.installed)continue;
            ++count;
            slot.ready=present(k);
            slot.credit.clear();
            slot.needsRestart=false;
            std::ifstream credit(root/L"CREDIT.txt");
            if(credit){
                char line[3072]{};
                credit.getline(line,sizeof line);
                slot.credit=line;
                for(auto& c:slot.credit)if((unsigned char)c<32||c=='|')c=' ';
                slot.needsRestart=!slot.ready && !blocked32[k] &&
                    !std::filesystem::exists(root/L"modmee.log",ec) &&
                    std::filesystem::is_regular_file(root/L"pack"/L"verified.txt",ec) &&
                    std::filesystem::is_regular_file(g_dir/(L"modmee_character_"+std::to_wstring(k)+L".asi"),ec);
            }
            std::ifstream label(root/L"custom.txt");
            char buf[64]{};
            label.getline(buf,sizeof buf);
            slot.name=*buf?buf:"Unnamed model";
            for(auto& ch:slot.name)if(ch<32||ch>126||ch=='|')ch=' ';
        }
        int older[8];
        for(auto& old:older)old=-1;
        for(int k=0;k<8;k++){
            if(!library[k].installed)continue;
            int old=-1;unsigned original=0;
            std::ifstream link(folder()/std::to_wstring(k)/L"retry-for.txt");
            if(!(link>>old>>original)||old<0||old>=8||k==old||kit32[old]!=original||
               !library[old].installed||library[old].name!=library[k].name)continue;
            older[k]=old;
        }
        count-=modmee::models::groupCopies(library,older,choice);
        display=choice;
    }
    if((installed||count) && !modmee::compat::models(g_host.get())){
        cc_row(v,4,"Imported models need VISE 0.5.2 or newer with hooks.");
        return;
    }
#ifdef MODMEE_LOCAL_GARMENTS
    auto removeRow=[&]{
        const int n=removePick>=0&&removePick<8&&library[removePick].installed?removePick:choice;
        if(importPending||importSwitch.busy()||n<0||n>=8||!library[n].installed||slotInUse(n))return;
        static int loadedFor=-1;
        static uint64_t loadedAt=0;
        static bool loadedNow=false,freesNow=false;
        if(loadedFor!=n||now>=loadedAt+2000){
            loadedFor=n;loadedAt=now;loadedNow=::mgs::models::slots::loaded(n);
            freesNow=loadedNow&&::mgs::models::slots::retireReady(n);  // GUESS remove_now=1: its module can let go now
        }
        bool duplicate=false;
        for(int k=0;k<8;++k)if(k!=n&&library[k].installed&&library[k].name==library[n].name)duplicate=true;
        const auto title=library[n].name+(duplicate?"  #"+std::to_string(n):"");
        cc_row(v,0,removeArmed==n&&now<removeUntil?"Press again to remove "+title:"Remove "+title,988,n,
               !loadedNow||freesNow?"Moves it to a backup folder":"Frees at next game start");
    };
#else
    auto removeRow=[]{};
#endif
    if(count && !importPending){
        cc_row(v,0,"Imported characters",985,0,picker?"Hide list":std::to_string(count)+" installed",picker);
        v.rows.back().pic=80;
        if(picker || choice<0){
            for(int i=0;i<8;++i){
                const auto& slot=library[i];
                if(!slot.installed)continue;
                bool duplicate=false;
                for(int k=0;k<8;++k)if(k!=i&&library[k].installed&&library[k].name==slot.name)duplicate=true;
                const auto title=slot.name+(duplicate?"  #"+std::to_string(i):"");
                cc_row(v,8,title,986,i,slot.status(choice==i),choice==i);
                v.rows.back().pic=81;
            }
            if(choice<0)cc_row(v,4,"Select a character to see its status.");
        }
    }
    if(choice<0 || blocked32[choice]){
        if(installed||count)cc_row(v,4,note.empty()?"Choose an available character.":note);
        removeRow();
        return;
    }
    const auto& name=library[choice].name;
    const auto& chosen=library[choice];
    if(!chosen.credit.empty())cc_row(v,4,chosen.credit);
    const bool again=chosen.retry&&!chosen.reason.empty();
    const bool empty=again && chosen.meshes==0;
    cc_row(v,0,importPending?"Cancel":(empty?"Check & play ":again?"Retry ":"Play as ")+name,importPending?983:981,choice,
           importPending?name:"Keep inventory");
    v.rows.back().pic=importPending?83:82;
    if(importPending)v.rows.back().transaction=importSwitch.sequence();
    else cc_row(v,0,"Switch bodies",984,choice,"No story inventory");
    if(!note.empty())cc_row(v,4,note);
    else if(empty)cc_row(v,4,chosen.reason);
    removeRow();
}
void press(int action,int i){
    if(action==983){
        if(importSwitch.pending()){importSwitch.cancel();release();panel::hide();fail("Switch cancelled.");}
        return;
    }
    if(action==985||action==986){
        if(importSwitch.busy() || g_subj.cross || !row::lead() || !modmee::compat::models(g_host.get()))return;
        if(action==985){picker=!picker;removePick=removeArmed=-1;return;}
        if(i<0||i>=8||!library[i].installed)return;
        removePick=i;removeArmed=-1;
        if(!present(i)){
            if(library[i].needsRestart){
                fail("Restart normally to load the new slot. If still unavailable, check VISE and the slot module.");
                return;
            }
            fail(library[i].name+"   "+(library[i].reason.empty()?
                "Check the character files.":library[i].reason));
            return;
        }
        choice=i;picker=true;note=library[i].reason;return;
    }
#ifdef MODMEE_LOCAL_GARMENTS
    if(action==988){
        namespace ms=::mgs::models::slots;
        if(importSwitch.busy()||g_subj.cross||!row::lead()||i<0||i>=8||!library[i].installed||slotInUse(i))return;
        const auto now=GetTickCount64();
        if(removeArmed!=i||now>=removeUntil){removeArmed=i;removeUntil=now+4000;return;}
        removeArmed=-1;
        ms::Result done;
        try{done=ms::remove(g_dir,i,ms::stampNow());}catch(...){done=ms::refuse("Could not remove the character. Nothing changed.");}
        if(done.outcome!=ms::Outcome::Refused){
            logf("MODEL slot %d removed (%s)",i,done.outcome==ms::Outcome::Pending?"moves at next start":done.retired?"module retired, moved now":"moved now");
            removePick=-1;library[i].installed=library[i].ready=false;
        }
        rescan=true;
        return fail(done.message);
    }
#endif
    if(action!=981 && action!=982 && action!=984 && action!=987)return;
    if(!modmee::compat::models(g_host.get()))return fail("Imported models need VISE hooks.");
    if(importSwitch.busy()||!present(i)||i!=choice||g_subj.cross||!row::lead())return;
    if(action==982){choice=locate(i+1);note.clear();return;}
    if(g_bs_on||!allowed())return fail("Wait until the player is free and saving has finished.");
#ifdef MODMEE_LOCAL_GARMENTS
    if(library_check::pendingEmpty(i)){
        picker=true;
        return fail("Still waiting for 3 meshes. Your character is unchanged.");
    }
#endif
    editAfterLoad=action!=984;
    leadBody=modmee::motion::capture_body(CC_PAIRS,CC_MUSCLE,
        [](uint32_t high,uint32_t low){return cg_pair(high,low);});
    for(int k=0;k<modmee::finish::Fit;k++)
        modmee::motion::set(leadBody,30+k,g_finish.v[k]-100);
    if(g_cc_size>0)modmee::motion::set(leadBody,modmee::motion::Height,int(std::lround(1000*(cc_size_now()-1))));
    bank=choice;
    if(!attach()){
        picker=true;
        library[bank].reason="Waiting for the character plugin. Try again shortly.";
        library[bank].retry=true;
        return fail(library[bank].reason);
    }
    if(g_who_played==PERSCHAR_JASON && !GetProcAddress(heldModule,"modmee_character_leads_v1")){
        release();
        return fail("Jason needs the updated slot module. Refresh this slot with the game closed.");
    }
    if(auto ready=reinterpret_cast<Status>(GetProcAddress(heldModule,"modmee_character_ready_v1"))){
        const auto result=ready();
        if(result){
            const auto why=modmee::models::problem(result,progress());
            blocked32[i]=true;library[i].reason=why;library[i].retry=false;
            picker=true;release();return fail(why);
        }
    }
    using Mode=appearance::ImportSwitch::Mode;
    if(!importSwitch.arm(target(),action==984?Mode::SeparateBody:Mode::Model)){
        release();
        return fail("Character changed. Select the character again.");
    }
    panel::begin(folder()/std::to_wstring(i)/L"custom.txt",importSwitch.sequence(),editAfterLoad && viewStep);
    deadline=GetTickCount64()+(g_save_window.soon(GetTickCount64())?38000:18000);
    fail("Preparing the character preview...");
}
void release(){viewStep=nullptr;stage=nullptr;if(entry){entry=nullptr;if(heldModule)FreeLibrary(heldModule);heldModule=nullptr;}}

bool gameFront(){
    DWORD pid=0;
    return GetWindowThreadProcessId(GetForegroundWindow(),&pid)&&pid==GetCurrentProcessId();
}
// Prepare at most one other installed model per script tick. Keep the
// selected model, its module reference and transaction completely separate.
void stageLibrary(){
    static unsigned tried=0;
    if(bank<0||bank>=8||!gameFront()||!allowed()||g_bs_sv||g_bs_sq||!row::quiet_world())return;
    tried|=1u<<bank;
    for(int i=0;i<8;i++){
        if((tried&(1u<<i))||!library[i].ready||library[i].worked||!present(i))continue;
        tried|=1u<<i;
        const auto base=std::wstring(L"modmee_character_")+std::to_wstring(i);
        const auto tail=L"."+std::to_wstring(GetCurrentProcessId())+L".asi";
        auto run=[&](const std::wstring& leaf){
            HMODULE h=nullptr;
            if(!GetModuleHandleExW(0,leaf.c_str(),&h)||!h)return false;
            using Prepare=int(*)(uint64_t,uint32_t);
            auto fn=reinterpret_cast<Prepare>(GetProcAddress(h,"modmee_character_prepare_v1"));
            int ok=fn?fn(magic,kit32[i]):0;
            FreeLibrary(h);
            return ok==1;
        };
        bool ok=run(base+L".asi");
        for(int k=48;!ok&&k>0;--k)ok=run(base+L"."+std::to_wstring(k)+tail);
        logf("MODEL staged bank=%d ready=%d",i,int(ok));
        return;
    }
}
bool playtick(double dt){
    static uint64_t clearSince=0,reported=0,last=0;
    static bool saved=false;
    if(last!=importSwitch.sequence()){last=importSwitch.sequence();clearSince=0;saved=false;}
    const auto ms=GetTickCount64();
    if (!importSwitch.busy()) return panel::dismissing(ms);
    const bool changed=in_load() || !importSwitch.matches(target());
    const bool cancel=changed || panel::cancelled();
    if(cancel || ms>=deadline){
        importSwitch.cancel();
        if(!importSwitch.busy()){
            panel::hide();
            release();
            if(!changed && !g_cc.open && gameFront())g_story_open={g_now+2.,g_load_over_gen,g_who_played,g_cfg.editor_vk};
            fail(changed?"Character changed. Switch cancelled.":cancel?"Switch cancelled.":"Import timed out. Try again.");
            return false;
        }
    }
    const bool begin=importSwitch.pending();
    const bool hosted=editAfterLoad && viewStep;
    LASTINPUTINFO li{sizeof(li),0};
    if(begin){
        // Retire the stock doll before starting on a visible player.
        if(g_cc.open){
            // Keep the existing page published through the release ticks.
            panel::show("Opening character...");
            cc_toggle();
            if(g_cc.open)return false;
        }
        const bool front=gameFront();
        if(hosted)panel::track(front);
        if(front && (g_bs_sv || g_bs_sq || g_save_window.soon(ms))){
            panel::show("Waiting for the save window to clear...");
            clearSince=0;
            return false;
        }
        panel::show(!front?"Return to the game to continue":"Preparing the preview...");
        const auto player=real_player_ped();
        if(!front||!who_fresh()||!allowed()||!row::quiet_world()||!row::lead()||
           g_bs.st!=BodySwap::Off||g_bs_sv||g_bs_sq||g_pe.on||g_subj.on||g_npc_browse||su_tryon_on()||g_bs_test||
           !g_bs_orphans.empty()||!g_bs_tasks.empty()||coll_valid(g_pending)||g_story_editor_hide||
           !player.valid()||!exists(player)||bs_q(bsn::IS_ENTITY_VISIBLE,player)!=1||story_alpha(player)!=255){
            clearSince=0;
            return false;
        }
        if(!clearSince)clearSince=ms;
        if(ms-clearSince<400)return false;
        auto why=bs_unsafe(player,true);
        if(*why||!GetLastInputInfo(&li)||!li.dwTime){
            if(ms>=reported){reported=ms+2000;logf("PLAY21 waiting: %s",why);}
            return false;
        }
        // Only legacy and separate-body transfers need the slot camera.
        if(g_cc.open)return false;
        if(!hosted){
            if(g_cv.on||g_ccam.held)return false;
            void* mine=reinterpret_cast<void*>(&cv_frame_cb);
            for(auto* h:{g_cvh,g_cvh2}){
                if(!h)continue;
                if(!h->installed||(h->cb&&h->cb!=mine)||h->busy)return false;
            }
            for(auto* h:{g_cvh,g_cvh2}){
                if(!h)continue;
                if(InterlockedCompareExchangePointer(&h->cb,nullptr,mine)==mine)
                    logf("PLAY38 yielded the closed editor camera");
                if(h->cb||h->busy)return false;
            }
        }
        if(!importSwitch.start(target())){importSwitch.cancel();panel::hide();release();fail("Character changed. Switch cancelled.");return false;}
        deadline=ms+54000;
        logf("PLAY21 test starting hosted=%d",int(hosted));
    }
    else if(hosted)panel::track(!changed && gameFront());
    if(g_bs_sv==1||g_bs_sq==1)saved=true;
    if(g_bs_sv||g_bs_sq||g_cc.open)importSwitch.cancel(saved&&!g_cc.open);
    panel::show(importSwitch.draining()?"Returning to the player...":modmee::models::progress(progress(),marked!=0));
    uintptr_t actor=0;
    const int mode=importSwitch.draining()?3:begin?1:2;
    int result=hosted?viewStep(magic,dt,mode,li.dwTime,take,&actor,viewerFrames)
                     :entry(magic,dt,mode,li.dwTime,take,&actor);
    if(!marked&&actor&&!g_editor_peds.count(actor)){marked=actor;g_editor_peds[actor]=0;}
    if(result==1&&ms<deadline+15500){
        if(hosted&&!actor&&!cancel&&!importSwitch.draining()&&progress()==modmee::models::Loading)
            stageLibrary();
        return true;
    }
    if(result==1)logf("PLAY25 preparation timed out; editor resumed");
    if(marked&&!actor){g_editor_peds.erase(marked);marked=0;}
    const bool stopped=importSwitch.draining();
    if(hosted && !actor && !marked && !cancel && ms<deadline &&
       (result==-3 || (result<=-8&&result>=-10) || ((result==-1||result==-7)&&saved)) &&
       importSwitch.resume(target(),saved)){
        logf("PLAY retry bank=%d result=%d saved=%d",bank,result,int(saved));
        clearSince=0;saved=false;deadline=ms+38000;
        panel::show("Resuming the same model...");
        return true;
    }
    importSwitch.finish();
    logf("PLAY21 result=%d",result);
    if(result==2){
        if(visual::live() && editAfterLoad)panel::handedOff();
        else panel::hide();
        library[bank].worked=true;library[bank].reason.clear();library[bank].retry=true;library[bank].meshes=3;
        fail("Press F5 to edit your character.");
    }else{
        if(result==-1)fail(saved?"Save interrupted loading. Retry after it finishes.":stopped?"Switch cancelled.":
            bank>=0 && bank<8 && library[bank].meshes==0?"The game still has no usable meshes for this character.":"Import paused. Try again.");
        else{
            const bool retry=result==-3 || (result<=-7 && result>=-10);
            if(bank>=0 && bank<8 && result<=-7 && result>=-10)library[bank].meshes=-7-result;
            if(bank>=0&&bank<8){blocked32[bank]=!retry;library[bank].retry=retry;}
            const auto reason=modmee::models::problem(result,saved?int(modmee::models::Save):progress());
            if(bank>=0&&bank<8)library[bank].reason=reason;
            fail(reason);
            picker=true;
            // Never advance to another model after an interrupted attempt.
        }
        panel::report(note);
    }
    return true;
}

#include "characters/model_mesh.inc"
#include "characters/model_outfit.inc"
#include "characters/model_editor.inc"
}

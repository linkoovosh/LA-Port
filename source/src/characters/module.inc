void VISE_CALL on_tick(void*, double dt)
{
    // dressgate.inc: the tick holds the dress gate's lock while it runs - the gate never reads the mod's state while a
    // tick may be changing it (the ticks run on several of the game's threads)
    const int64_t tk_asked = tk_qpc();
    if (!gt_tick_enter())
        return;  // this thread is inside the gate's own work: skipped rather than waiting for itself
    struct TickLock {
        ~TickLock()
        {
            tk_end();
            gt_tick_leave();
        }
    } tick_lock;
    tk_begin(tk_asked);
    if (dt > 0 && dt < 5)
        g_now += dt;
    {  // nopoll counters: once a minute
        static double wc_at = -1;
        if (wc_at < 0 || g_now < wc_at)
            wc_at = g_now;
        if (g_now - wc_at >= 60.0) {
            logf("writes/min: body controls %ld, size %ld, hair names %ld, outfits applied %ld, look dresses %ld (over %.0f s; editor %s)",
                 g_wc.body.exchange(0), g_wc.size.exchange(0), g_wc.hair.exchange(0), g_wc.outfit.exchange(0), g_wc.dress.exchange(0), g_now - wc_at,
                 g_subj.on ? "open" : "closed");
            wc_at = g_now;
        }
    }
    prog_note();
    if (g_stage == Stage::Init) {
        if (!find_image()) {
            if (static bool said = false; g_now > 30 && !said) {
                said = true;
                logf("the game's image is not found yet (no program image of the game's size in the process) - still looking");
            }
            return;
        }
        g_pool_ok = editor_pool_ok();
        g_req_ok = site_ok(S_OUTFIT_REQUEST);
        g_shape_ok = site_ok(S_ENTITY_FROM_ID) && site_ok(S_SET_FLOAT_PARAM);
        g_wear_ok = site_ok(S_ARCHETYPE_FROM_HASH) && site_ok(S_MODEL_REQUEST) && site_ok(S_MODEL_REQUEST_LOADED) && site_ok(S_PED_OUTFIT_LIST) &&
                    site_ok(S_PED_OUTFIT_ID) && site_ok(S_PED_OUTFIT_LOADED);
        logf("model+outfit request %s", g_wear_ok ? "ok" : "MISMATCH (falls back to the plain model request)");
        g_spawn_ok = site_ok(S_TASK_PIN) && site_ok(S_TASK_UNPIN) && site_ok(S_ENTITY_TO_GUID);
        logf("ped spawn %s", g_spawn_ok ? "ok" : "MISMATCH");
        logf("game image at %p (found by %s); outfit pool %s, outfit request %s, body controls %s, handle->entity %s", reinterpret_cast<void*>(g_base), image_how(),
             g_pool_ok ? "ok" : "MISMATCH", g_req_ok ? "ok" : "MISMATCH", g_shape_ok ? "ok" : "MISMATCH", site_ok(S_HANDLE_TO_ENTITY) ? "ok" : "MISMATCH");
        g_lucia_model = vise::game::model_hash64("player_lucia");
        g_copy_models = {g_lucia_model, 0x6B13B6B43F959856ull};
        for (const char* n : {"cs_lucia", "csb_lucia", "ig_lucia", "lucia", "player_lucia_cs", "cs_player_lucia"}) {
            const uint64_t m = vise::game::model_hash64(n);
            if (m && std::find(g_copy_models.begin(), g_copy_models.end(), m) == g_copy_models.end())
                g_copy_models.push_back(m);
        }
        logf("player_lucia model hash %016llx, source model %016llx", (unsigned long long)g_lucia_model, (unsigned long long)g_cfg.src_model);
        if (!g_pool_ok) {
            logf("outfit pool code differs from 1.0.2.1 (%s) - stopping: %s", pool_note(), g_pool_found.c_str());
            g_stage = Stage::Broken;
            return;
        }
        // No player presets or appearance changes in the import module.

        g_src_active = g_cfg.src_model;
        g_head_active = g_cfg.head_model;
        g_src_since = g_now;
        g_stage = Stage::WaitModel;
        return;
    }

    if(!photo::started){
        static uint64_t nextCheck=0;
        if(GetTickCount64()<nextCheck)return;
        nextCheck=GetTickCount64()+150;
        if(!std::filesystem::exists(ai::mage::path32/L"asked.txt"))return;
    }
    if(in_load())return;
    static bool world=false;
    if(!world){world=true;logf("Character host already in world");}
    bs_save_watch();
    if(g_people.empty())people_load();
    if(!sync_story_actor())return;
    static double safeAt=0;
    if(g_now>=safeAt){
        safeAt=g_now+1;
        logf("mat21 observer save flags - a save runs %d, an autosave is queued %d",g_bs_sv,g_bs_sq);
    }
    photo::stepLocked();
}
} // namespace
// Core entry points. The loader (loader.cpp) loads this DLL from a copy and swaps it for a new
// build while the game runs; everything here runs on the script thread (inside the loader's tick).
// ------------------------------------------------------------------------------------------------
static int core_init(const vise_host_api_v1* host, const wchar_t* dir)
{
    g_host = vise::Host(host);
    g_dir = dir;
    // isolated.  // before the log and the ini are opened: both may be among them
    g_log = _wfopen((g_dir / MM_BASE L".log").c_str(), L"ab");
    logf("---- " MM_NAME " core %s loaded", CORE_VERSION);
    g_cfg.enabled=false;
    return 0;
}

static void core_tick(double dt)
{
    on_tick(nullptr, dt);
}

static void core_shutdown()
{
    rig::stop();
    gt_shutdown();  // first: no game thread may be in the dress gate's callback when this DLL goes
    hh_shutdown();  // nor in the hair hook's
    sk_shutdown();  // and none in our sorter callback
    hc_shutdown();  // the hair gets the game's own colour names back
    // Give back what this copy holds; the next copy asks again.
    probe_shutdown();
    cm_shutdown();  // clothmesh.inc: the worn pieces' own shape back (only where ours is still exactly in)
    fm_shutdown();  // the head meshes: the game's own positions back (the face sliders, the research tool)
    menu_shutdown();
    become_menu_shutdown();
    bed_body::reset();
    g_story_fix.put.drop();
    ol_shutdown();
    cc_shutdown();
    old_release();
    extra_shutdown();
    frame_restore();
    if (g_mped_ours && g_mped.valid() && g_base) {
        if (in_owner_script(g_mped_owner)) {
            delete_ped(g_mped);
            logf("hidden copy deleted on unload");
        } else
            logf("unloading outside her script - the hidden copy copy stays (invisible, frozen)");
    }
    if (g_head_word && g_base && site_ok(S_MODEL_REQUEST_RELEASE)) {
        auto f = reinterpret_cast<void (*)(uint16_t*)>(g_base + S_MODEL_REQUEST_RELEASE.rva);
        f(&g_head_word);
        g_head_word = 0;
    }
    if (g_wear_word && g_base && site_ok(S_MODEL_REQUEST_RELEASE)) {
        auto f = reinterpret_cast<void (*)(uint16_t*)>(g_base + S_MODEL_REQUEST_RELEASE.rva);
        f(&g_wear_word);
        g_wear_word = 0;
    }
    if (coll_valid(g_hold)) {
        coll_release(g_hold);
        g_hold = 0xFFFFFFFF;
    }
    if (coll_valid(g_pending)) {
        coll_release(g_pending);
        g_pending = 0xFFFFFFFF;
    }
    logf("core unloaded");
    if (g_log)
        fclose(g_log);
    g_log = nullptr;
    g_host = vise::Host(nullptr);
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host,vise_plugin_info_v1* info){
    vise::Host api(host);
    if(!modmee::compat::models(host)||!api.has_natives()||!api.has_capability("script_tick"))return VISE_ERR_NOT_SUPPORTED;
    auto status=vise::fill_info(info,"Modmee character",CORE_VERSION,"Modmee");
    if(status!=VISE_OK)return status;
    info->abi_minor=modmee::compat::model_minor;
    HMODULE self{};wchar_t modulePath[512]{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&photo::birthNow),&self)||!GetModuleFileNameW(self,modulePath,512))return VISE_ERR_NOT_SUPPORTED;
    auto leaf=std::filesystem::path(modulePath).filename().wstring();
    const std::wstring first=L"modmee_character_";
    if(leaf.find(first)!=0||leaf.size()<=first.size()+1||leaf[first.size()+1]!=L'.')return VISE_ERR_NOT_SUPPORTED;
    unsigned i=unsigned(leaf[first.size()]-L'0');
    if(i>=8)return VISE_ERR_NOT_SUPPORTED;
    namespace m32=ai::mage;
    auto& v=m32::profiles32[i];m32::index32=i;
    auto plugins=std::filesystem::path(modulePath).parent_path();
    if(!_wcsicmp(plugins.filename().c_str(),L".vise-hot"))plugins=plugins.parent_path();
    const auto dir=plugins/L"modmee_characters"/std::to_wstring(i);
    std::error_code ec;
    if(!std::filesystem::is_regular_file(dir/L"custom.txt",ec) ||
       !modmee::MeshManifest::verify(dir/L"kits"/L"additem-arm3-f",std::string(v.stem)+"_whole",modmee::mesh_matches))
        return VISE_ERR_NOT_FOUND;
    m32::path32=dir;
    auto& arm=m32::batch[0];arm.stem=v.stem;arm.kit=v.kit;arm.mesh=v.mesh[0];arm.stock=v.combined;
    m32::pool::pathStorage32=iris_live::utf8(dir/L"pack"/L"variants.ttpf"); // (for the log; string() throws on letters outside Windows' code page)
    m32::pool::kPath=m32::pool::pathStorage32.c_str();
    memcpy(m32::pool::keys,v.keys,sizeof(v.keys));
    iris_live::pool::g_drives=m32::pool::drives_wanted(); // (its model files are named to the game before the pictures are)
    photo::stream10::names=v.mesh;photo::stream10::atlasKey=v.combined;

    if(core_init(host,dir.c_str())||!g_log)return VISE_ERR_NOT_FOUND;
    people_load(true); // A new load may immediately follow a repaired installation.
    if(g_people.empty()){
        logf("Character import: missing or empty modmee_people.txt in slot %u",i);
        core_shutdown();
        return VISE_ERR_NOT_FOUND;
    }
    g_cfg.import_kit=dir/L"kits";logf("import character pid=%lu bank=%u",GetCurrentProcessId(),i);
    return VISE_OK;
}
// Called synchronously under the same editor gate as step. Only prepare
// an untouched, verified module. No actor, catalogue insert or camera.
extern "C" __declspec(dllexport) int modmee_character_prepare_v1(uint64_t magic,uint32_t kit){
    namespace m=ai::mage;
    if(magic!=0x4d4d434800320001ULL||!g_log||m::index32>=8||m::current11().kit!=kit||
       m::receipt.pending||m::selected||m::shared||photo::started||photo::approved||photo::delivered||
       !ai::g_items.empty()||ai::stagedRaw.owner)return 0;
    try{
        std::string why;
        if(!find_image()||!imp::build_ok(why)||!photo::saveClear())return 0;
        const auto dir=m::path32/L"kits/additem-arm3-f";
        const auto& profile=m::profiles32[m::index32];
        std::vector<ai::PItem> plan;
        if(!ai::plan_read(dir,plan,why)||plan.size()!=1)return 0;
        const auto& item=plan.front();
        const std::string stem=std::string(profile.stem)+"_whole";
        if(item.tag!="f"||item.kit!=kit||item.kit_name!=profile.stem||item.files.size()!=3||
           item.donor!=m::donor||item.sex!=2||item.map.size()!=1||item.map.front().from!=m::source||
           item.map.front().to!=profile.mesh[0]||item.map.front().stem!=stem)return 0;
        for(int i=0;i<3;i++){
            const auto k=i==0?1:i==1?0:2;
            if(item.files[i].name!=stem+modmee::MeshManifest::suffix[k]+".zdd")return 0;
        }
        ai::Added files;
        return ai::files_in(dir,"arm3",item,files,why,true)?1:0;
    }catch(...){return 0;}
}
extern "C" __declspec(dllexport) unsigned modmee_character_leads_v1(){return 3;}
extern "C" __declspec(dllexport) int modmee_character_ready_v1(){
    using namespace photo;
    if(!g_log)return -2;
    if(delivered)return 0;
    if(trial.phase==held)return -6;
    return approved||started?-4:0;
}
// Optional progress query, called on the same script thread as step.
extern "C" __declspec(dllexport) int modmee_character_status_v1(){
    using namespace photo;
    using namespace modmee::models;
    if(delivered)return Complete;
    if(retryNotice)return retryNotice;
    if(trial.phase==held)return trial.problem?trial.problem:Held;
    if(trial.phase==drain)return Returning;
    if(trial.phase==upload)return Loading+trial.resident;
    if(trial.phase==waiting)return Creating;
    if(trial.phase==dressing||trial.phase==settling)return Dressing;
    if(trial.phase==showing)return trial.view?Second:First;
    return Checking;
}
// Called synchronously by the editor, on the script thread under its dress gate lock.
// No background thread or independent input. The receiver takes ownership only on success.
extern "C" __declspec(dllexport) int modmee_character_step(uint64_t magic,double dt,int mode,DWORD idle,photo::Transfer cb,uintptr_t* actor){
    using namespace photo;
    if(magic!=0x4d4d434800320001ULL||!g_log||!actor||!cb)return -2;
    *actor=0;
    if(mode==0){*actor=ai::mage::current11().kit;return 0;}
    if(mode==1){
        retryNotice=0;
        g_cfg.import_kit=ai::mage::path32/L"kits";
        if(delivered){
            const bool gone=noEntity(trial.life.h),prior=trial.life.birth.live(trial.actor);
            const bool camera=cameraGone(),drained=at::drained(),off=gone && !prior && camera && drained && stream10::off();
            if(!gone || prior || !camera || !drained || !off){
                logf("Replay deferred gone=%d prior=%d cameraGone=%d drained=%d streamOff=%d",gone,prior,camera,drained,off);
                return -3;
            }
            trial=Trial{};at::target={};reuse=true;delivered=false;started=false;approved=false;
        }
        if(approved||started||!idle)return -4;
        if(trial.auditPending){
            if(trial.phase!=drain||trial.canReplay)return -6;
            trial.auditPending=false;
        }
        expectedInput=idle;aborting=false;approved=true;
        logf("PLAY21 armed replay=%d",reuse);
    }
    if(!approved)return -5;
    if(mode==3)aborting=true;
    // The editor may cancel when a save starts while the module is still
    // checking the scene. Re-arm only before any side effect of this trial.
    // A previously delivered slot keeps its existing replay requirements.
    auto cleanPause=[](){
        return aborting && trial.phase==start && !trial.initial && !trial.uncertain &&
       !trial.actor && !trial.marked && !trial.copy.valid() && !trial.job.active &&
       !coll_valid(trial.coll) && trial.noLoan() && cameraGone() && at::drained() &&
       !stream10::active.load() && !stream10::mapping && !stream10::watching &&
       !stream10::installed && !at::installed && !mg::shared &&
       labtrial::row::st==labtrial::row::R_IDLE &&
       (reuse || waitingAssets || (!mg::receipt.pending && !mg::selected && ai::g_items.empty()));
    };
    auto resetPause=[](){
        logf("Import paused during preflight, slot ready for another request");
        trial=Trial{};aborted12=false;started=false;approved=false;aborting=false;
        return -1;
    };
    if(cleanPause())return resetPause();
    if(!started&&(aborting||!ticket(2)||!identity())){approved=false;return -1;}
    receive=cb;
    on_tick(nullptr,dt);
    receive=nullptr;
    if(trial.pausedAtStart){
        if(cleanPause())return resetPause();
        trial.pausedAtStart=false;
        trial.finish(GetTickCount64(),false,"preflight cleanup");
    }
    if(delivered)return 2;
    if(trial.phase==drain&&trial.auditPending){
        approved=false;started=false;aborting=false;
        retryNotice=modmee::models::CheckingReturn;
        return -3;
    }
    if(trial.phase==drain&&!trial.initial&&!trial.actor&&!trial.copy.valid()&&!trial.job.active&&!coll_valid(trial.coll)&&
       !mg::receipt.pending&&!mg::selected&&!mg::shared&&trial.noLoan()&&cameraGone()&&at::drained()&&ai::g_items.empty())
        trial.phase=held;
    if(trial.marked)*actor=trial.actor;
    if(trial.phase==held && trial.parked && waitingAssets && !trial.uncertain &&
       !trial.actor && !trial.marked && !trial.copy.valid() && !trial.job.active &&
       !coll_valid(trial.coll) && trial.noLoan() && cameraGone() && at::drained() &&
       stream10::off() && !stream10::isolated && !mg::shared && mg::receipt.pending &&
       mg::selected==trial.arm){
        const int count=trial.resident;
        trial=Trial{};aborted12=false;started=false;approved=false;aborting=false;
        return -7-count;
    }
    if(trial.phase==held && trial.canReplay && !trial.marked && !trial.copy.valid() &&
       !trial.job.active && !coll_valid(trial.coll) && trial.noLoan() && cameraGone() &&
       at::drained() && stream10::off() && !aborted12 && trial.life.erased &&
       noEntity(trial.life.h) && !trial.life.birth.live(trial.actor)){
        // Retain the private assets as after a successful return. No change
        // to any registration, no transfer, no automatic restart.
        retryNotice=trial.retryCandidate?trial.problem:0;
        trial=Trial{};at::target={};reuse=true;started=false;approved=false;aborting=false;
        return retryNotice?-3:-1;
    }
    if(trial.phase==held){
        if(!stream10::off() || trial.initial || trial.marked || trial.actor || trial.copy.valid() || trial.job.active ||
           coll_valid(trial.coll) || mg::receipt.pending || mg::selected || mg::shared || !trial.noLoan() ||
           !cameraGone() || !at::drained() || !ai::g_items.empty())return -6;
        logf("PLAY23 no registration, clear for retry");
        labtrial::row::st=labtrial::row::R_IDLE;
        trial=Trial{};aborted12=false;started=false;approved=false;aborting=false;
        return -1;
    }
    return 1;
}
extern "C" __declspec(dllexport) int modmee_character_view_step_v1(uint64_t magic,double dt,int mode,DWORD idle,photo::Transfer cb,uintptr_t* actor,photo::Viewer frames){
    if(!frames||photo::viewer)return -2;
    struct Reset { ~Reset(){photo::viewer=nullptr;} } reset;
    photo::viewer=frames;
    return modmee_character_step(magic,dt,mode,idle,cb,actor);
}
// GUESS (12-19, Models Part 2; the core calls it only with modmee.ini remove_now=1, default 0): F5 Remove asks this copy
// to let its slot go now. VISE cannot unload a plugin and keeps a moved .asi's module mapped and running, so the copy
// retires itself: stream, atlas, camera and hooks off, modmee.log closed. Every entry point then answers as a dead copy
// (step -2, so the core's findModule skips it) and VISE's own shutdown at exit does nothing. Script thread only.
// mode 0 asks: 1 holds nothing (retired or shut down), 0 live and quiet (mode 1 retires it), -4 in use.
// mode 1 retires: 1 done, -4 in use (nothing retired; the old "frees after restart" path stays).
static bool g_retired=false;
extern "C" __declspec(dllexport) int modmee_character_retire_v1(uint64_t magic,int mode){
    using namespace photo;
    namespace m=ai::mage;
    if(magic!=0x4d4d434800320001ULL||(mode!=0&&mode!=1))return -2;
    if(g_retired||!g_log)return 1;
    if(m::receipt.pending||m::selected||m::shared||started||approved||trial.phase==held||
       !ai::g_items.empty()||ai::stagedRaw.owner)return -4;
    if(delivered&&(!noEntity(trial.life.h)||trial.life.birth.live(trial.actor)))return -4;  // its character still stands in the world
    if(mode==0)return 0;
    stream10::off();
    m::atlas::stop();
    cameraOff();
    if(!stream10::off()||!at::drained()||!cameraGone())return -4;  // still draining: the next press tries again
    logf("retire: F5 Remove frees slot %u now (modmee.ini remove_now=1)",unsigned(m::index32));
    g_retired=true;
    core_shutdown();
    return 1;
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*){
    if(g_retired)return;  // (retired by F5 Remove: everything was given back then)
    photo::stream10::off();
    ai::mage::atlas::stop();
    photo::cameraOff();
    core_shutdown();
}

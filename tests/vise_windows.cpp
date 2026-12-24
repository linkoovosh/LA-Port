// Runs once in a fresh disposable directory. Load only our built plugins,
// never the game, a runner, or a module from the optional test pack.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <windows.h>
#include "vise_compat.hpp"
#include "script_host.hpp"
namespace fs=std::filesystem;
int subscriptions=0;
bool hooks=false,queryFails=false;
vise_host_api_v1 host(unsigned minor){
    vise_host_api_v1 api{};
    api.abi_major=1;
    api.abi_minor=uint16_t(minor);
    api.size=minor==1 ? 88 : minor==6 ? 232 : sizeof(api);
    api.query_capability=[](void*,vise_str_view_t name,int32_t* value) {
        auto s=std::string_view(name.data,name.len);
        *value=s=="script_tick"||s=="natives"||(s=="hooks"&&hooks);
        return s=="hooks" && queryFails ? VISE_ERR_UNAVAILABLE : VISE_OK;
    };
    api.register_tick=[](void*,vise_tick_fn fn,void*,vise_handle_t* h) {
        assert(fn && subscriptions==0);++subscriptions;*h={1,1};return VISE_OK;
    };
    api.unregister_tick=[](void*,vise_handle_t h) {
        assert(h.id==1 && subscriptions==1);--subscriptions;return VISE_OK;
    };
    api.invoke_native=[](void*,uint64_t,vise_native_ctx_v1*){return VISE_ERR_NOT_SUPPORTED;};
    if(minor>=6){
        api.register_hook=[](void*,const vise_hook_desc_v1*,vise_handle_t*){return VISE_ERR_NOT_SUPPORTED;};
        api.unregister_hook=[](void*,vise_handle_t){return VISE_ERR_NOT_SUPPORTED;};
    }
    return api;
}
struct Plugin {
    HMODULE lib;
    vise_plugin_entry_fn init;
    vise_plugin_shutdown_fn shutdown;
    Plugin(const fs::path& path) {
        lib=LoadLibraryW(path.c_str());
        assert(lib);
        init=reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(lib,"vise_plugin_init"));
        shutdown=reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(lib,"vise_plugin_shutdown"));
        assert(init&&shutdown);
    }
    ~Plugin(){FreeLibrary(lib);}
};
int wmain(int argc,wchar_t** argv){
    static_assert(VISE_ABI_MINOR>=6);
    using namespace modmee::compat;
    const auto build=fs::absolute(argv[0]).parent_path();
    const auto root=fs::current_path()/"test-lmb";
    assert(fs::create_directory(root));
    const auto dir=root/"bin/vise/plugins";
    fs::create_directories(dir/"modmee_core");
    fs::copy_file(build/"modmee.asi",dir/"modmee.asi");
    fs::copy_file(build/"modmee_core.dll",dir/"modmee_core/modmee_core.dll");
    auto old=host(1),current=host(VISE_ABI_MINOR);
    printf("Testing simulated VISE hosts 1.1 and 1.%u (%u bytes)\n", unsigned(current.abi_minor), current.size);
    assert(vise::Host(&old).check()!=VISE_OK);
    assert(editor(&old)==VISE_OK && !models(&old));
    auto minimum=host(6),truncated=current,noAdd=current,noRemove=current,early=current;
    truncated.size=231;
    early.abi_minor=5;
    noAdd.register_hook=nullptr;
    noRemove.unregister_hook=nullptr;
    assert(!models(&current));
    hooks=true;
    assert(models(&minimum) && models(&current));
    assert(!models(nullptr) && !models(&old) && !models(&early));
    assert(!models(&truncated) && !models(&noAdd) && !models(&noRemove));
    queryFails=true;
    assert(!models(&current));
    queryFails=false;
    hooks=false;
    vise_plugin_info_v1 info{};
    {
        Plugin plugin(dir/"modmee.asi");
        auto bad=old;
        bad.size=87;
        assert(plugin.init(&bad,&info)==VISE_ERR_ABI_MISMATCH);
        bad=old;bad.abi_major=2;
        assert(plugin.init(&bad,&info)==VISE_ERR_ABI_MISMATCH);
        bad=old;bad.invoke_native=nullptr;
        assert(plugin.init(&bad,&info)==VISE_ERR_NOT_SUPPORTED);
        bad=old;bad.query_capability=nullptr;
        assert(plugin.init(&bad,&info)==VISE_ERR_NOT_SUPPORTED);
        assert(!subscriptions);
        hooks=true;
        for(auto api:{&old,&minimum,&early,&truncated,&noAdd,&noRemove,&current}){
            assert(plugin.init(api,&info)==VISE_OK && subscriptions==1);
            assert(info.abi_minor==1 && info.abi_major==1);
            plugin.shutdown(api);
            assert(!subscriptions);
        }
        hooks=false;
        using namespace modmee::scripts;
        auto start=reinterpret_cast<int(*)(const Host*)>(GetProcAddress(plugin.lib,"shvi_plugin_load"));
        auto stop=reinterpret_cast<void(*)()>(GetProcAddress(plugin.lib,"shvi_plugin_unload"));
        assert(start && stop && start(nullptr)<0);
        Host sh{};sh.size=sizeof(sh);sh.major=1;sh.minor=8;
        static uint64_t args[2]{},lastHash=0;
        static unsigned pos=0;
        static bool block=true;
        static void (*run)(void*)=nullptr;
        sh.init=[](uint64_t h){lastHash=h;pos=0;};
        sh.push=[](uint64_t w){assert(pos<2);args[pos++]=w;};
        sh.call=[](){return args;};
        sh.exists=[](uint64_t h){return int(h==55);};
        sh.blocked=[](){return int(block);};
        sh.remove=[](void* m){assert(m&&run);run=nullptr;};
        sh.tick=[](void* m,void(*f)(void*),void*){assert(m&&f&&!run);run=f;return 0;};
        assert(start(&sh)<0);block=false;sh.size-=8;assert(start(&sh)<0);sh.size+=8;
        assert(start(&sh)==0 && run && start(&sh)<0);
        assert(plugin.init(&current,&info)==VISE_ERR_ALREADY_REGISTERED);
        run(nullptr);
        vise_native_ctx_v1 c{};c.size=sizeof c;c.arg_count=2;c.args[0]=3;c.args[1]=11;
        assert(invoke(&sh,55,&c)==VISE_OK && lastHash==55 && pos==2 && c.returns[0]==3 && c.returns[1]==11);
        assert(invoke(&sh,56,&c)!=VISE_OK && c.return_count==0);
        block=true;assert(invoke(&sh,55,&c)!=VISE_OK);
        stop();stop();assert(!run);
        puts("PASS simulated independent ScriptHook VI ABI 1.8, load, tick, two-cell native, refusal, cleanup");
        assert(fs::is_regular_file(dir/"modmee.log"));
    }
    puts("PASS loader at bin/vise/plugins on simulated ABI 1.1 and modern host, refused four invalid hosts");
    if(argc==3 && std::wstring_view(argv[1])==L"--library"){
        hooks=true;
        const auto library=fs::absolute(argv[2]);
        unsigned tested=0;
        for(int i=0;i<8;++i){
            const auto index=std::to_wstring(i);
            const auto source=library/index;
            if(!fs::is_directory(source))continue;
            auto slot=dir/"modmee_characters"/index;
            fs::create_directories(slot/"kits/additem-arm3-f");
            for(const auto* name:{"custom.txt","modmee_people.txt"})
                fs::copy_file(source/name,slot/name);
            for(const auto& f:fs::directory_iterator(source/"kits/additem-arm3-f")){
                if(f.path().extension()==L".zdd"||f.path().filename()=="manifest.txt")
                    fs::copy_file(f.path(),slot/"kits/additem-arm3-f"/f.path().filename());
            }
            const auto path=dir/(L"modmee_character_"+index+L".asi");
            fs::copy_file(build/"character.bin",path);
            Plugin model(path);
            assert(model.init(&current,&info)==VISE_OK);
            auto ready=reinterpret_cast<int(*)()>(GetProcAddress(model.lib,"modmee_character_ready_v1"));
            auto leads=reinterpret_cast<unsigned(*)()>(GetProcAddress(model.lib,"modmee_character_leads_v1"));
            assert(ready&&ready()==0&&leads&&leads()==3&&GetProcAddress(model.lib,"modmee_character_view_step_v1"));
            model.shutdown(&current);
            assert(ready()==-2);
            // Part 2 GUESS (modmee.ini remove_now=1): a live, idle module retires (log closed, every entry inert) and VISE's
            // later shutdown of the retired copy is a no-op.
            auto retire=reinterpret_cast<int(*)(uint64_t,int)>(GetProcAddress(model.lib,"modmee_character_retire_v1"));
            assert(retire&&model.init(&current,&info)==VISE_OK&&ready()==0);
            assert(retire(0x4d4d434800320001ULL,0)==0&&ready()==0);
            assert(retire(0x4d4d434800320001ULL,1)==1&&ready()==-2&&retire(0x4d4d434800320001ULL,0)==1);
            model.shutdown(&current);
            assert(ready()==-2&&retire(0x4d4d434800320001ULL,1)==1);
            printf("PASS library slot %d init, both leads, viewer export, readiness, shutdown, retire then shutdown\n",i);
            ++tested;
        }
        assert(tested);
        return 0;
    }
    fs::copy_file(build/"character.bin",dir/"modmee_character_2.asi");
    Plugin character(dir/"modmee_character_2.asi");
    {
        // Part 2 GUESS (modmee.ini remove_now=1): F5 Remove's retire export. A copy that never started (or VISE shut
        // down) holds nothing: 1 for ask and retire, without marking it retired. Wrong magic or mode: -2.
        auto retire=reinterpret_cast<int(*)(uint64_t,int)>(GetProcAddress(character.lib,"modmee_character_retire_v1"));
        assert(retire);
        assert(retire(0x4d4d434800320001ULL,0)==1&&retire(0x4d4d434800320001ULL,1)==1);
        assert(retire(0,0)==-2&&retire(0x4d4d434800320001ULL,2)==-2&&retire(0x4d4d434800320001ULL,-1)==-2);
        puts("PASS character module retire export: present, 1 before init, -2 on wrong magic or mode");
    }
    assert(character.init(&old,&info)==VISE_ERR_NOT_SUPPORTED);
    assert(character.init(&current,&info)==VISE_ERR_NOT_SUPPORTED);
    hooks=true;
    for(auto api:{&early,&truncated,&noAdd,&noRemove})
        assert(character.init(api,&info)==VISE_ERR_NOT_SUPPORTED);
    queryFails=true;
    assert(character.init(&current,&info)==VISE_ERR_NOT_SUPPORTED);
    queryFails=false;
    assert(character.init(&minimum,&info)==VISE_ERR_NOT_FOUND);
    assert(character.init(&current,&info)==VISE_ERR_NOT_FOUND);
    puts("PASS editor fallback and character refusal for incomplete hooks, old ABI and failed query");
    puts("PASS custom models require hooks and a complete slot");
    if(argc==2){
        const auto slot=dir/"modmee_characters/2";
        fs::create_directories(slot);
        fs::copy_file(fs::path(argv[1])/"custom.txt",slot/"custom.txt");
        fs::copy(fs::path(argv[1])/"kits",slot/"kits",fs::copy_options::recursive);
        assert(character.init(&current,&info)==VISE_ERR_NOT_FOUND);
        fs::copy_file(fs::path(argv[1])/"modmee_people.txt",slot/"modmee_people.txt");
        for(auto api:{&minimum,&current}){
            assert(character.init(api,&info)==VISE_OK);
            assert(info.abi_major==1 && info.abi_minor==6);
            character.shutdown(api);
        }
        puts("PASS slot 2 initialization with built character module, three mesh digests and required catalogue");
    }
}

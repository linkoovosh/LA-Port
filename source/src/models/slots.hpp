// SPDX-License-Identifier: GPL-3.0-or-later
// Imported characters (playable slots 0-7) as F5 shows and frees them. Portable: no game calls.
// Slot N = plugins\modmee_characters\N\ + plugins\modmee_character_N.asi (+ .install-N while the converter writes).
// Remove never deletes. Under the converter's own .install-N lock it moves both into
// modmee_characters\removed\<stamp>-slotN\. While the game has slot N's module loaded, the folder cannot move (the
// module keeps its modmee.log open) and the index must stay reserved: the .asi moves now, remove-pending.txt in the
// folder names the backup, and sweep() moves the folder at the next game start. Until then the slot still counts as
// used (occupiedSlots, the converter's own pick), so nothing new is written into it.
// GUESS (12-19, owner "can we do this without restarting", modmee.ini remove_now=1, default 0): the core may first ask
// every loaded copy of the slot's module to retire (retire hook, characters/module.inc modmee_character_retire_v1); when
// all let go, both move now like an unloaded slot. Old modules (no export) and copies in use keep the next-start path.
#pragma once
#include <algorithm>
#include <array>
#include <condition_variable>
#include <ctime>
#include <cwctype>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include "../gtafits.hpp"
#include "../garment_studio/gs_util.hpp"
#ifdef _WIN32
#include <psapi.h>  // loaded(): EnumProcessModules / GetModuleBaseNameW (after windows.h, which gs_util.hpp includes)
#pragma comment(lib, "psapi.lib")
#endif
#include "../garment_studio/gs_image.hpp"

namespace mgs::models::slots {
using std::string;
constexpr const char* Marker="remove-pending.txt";
// A removed character whose folder moves at the next game start (owner 12-19: "I dont think remove worked" - say it plainly).
constexpr const char* Gone="Removed \xC2\xB7 frees after restart";
constexpr uint64_t MaxPicture=32ull<<20;

// Test hooks. The core sets inUse (the slot the player is playing or previewing right now).
inline bool (*loadedHook)(int)=nullptr;
inline bool (*inUse)(int)=nullptr;
// A VISE hot copy of <base>.asi in this process: <base>.<seq>.<pid>.asi, any case (tail = ".<pid>.asi").
inline bool hotCopy(std::wstring name,const std::wstring& base,const std::wstring& tail){
    for(auto& c:name)c=wchar_t(std::towlower(c));
    if(name.size()<=base.size()+1+tail.size()||name.compare(0,base.size(),base)||name[base.size()]!=L'.')return false;
    if(name.compare(name.size()-tail.size(),tail.size(),tail))return false;
    const auto seq=name.substr(base.size()+1,name.size()-base.size()-1-tail.size());
    return seq.size()<=9&&std::all_of(seq.begin(),seq.end(),[](wchar_t c){return c>=L'0'&&c<=L'9';});
}
// Every copy of slot n's module mapped in this process, by leaf name: the original name, then each VISE hot copy
// <base>.<seq>.<pid>.asi (checked live 12-19: vodka.exe held plugins\.vise-hot\modmee_character_0.3.<pid>.asi ...
// modmee_character_7.10.<pid>.asi, all 8 slots). VISE never unmaps a slot's module during the game: a moved .asi stays
// loaded, a replaced one keeps its old copy mapped (VISE 0.4.0 offline_plugin_manager.cpp poll / load: retired_modules_).
// False when the module list cannot be read (a folder move then still fails safely).
template<class Each> bool copies(int n,Each each){
#ifdef _WIN32
    if(n<0||n>7)return true;
    const auto base=std::wstring(L"modmee_character_")+std::to_wstring(n);
    HMODULE h=nullptr;
    if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(base+L".asi").c_str(),&h)&&h)each(base+L".asi");
    // Every module of this process, so no hot-load sequence number is out of reach.
    HMODULE mods[1024];
    DWORD need=0;
    if(!EnumProcessModules(GetCurrentProcess(),mods,sizeof(mods),&need))return false;
    const auto tail=L"."+std::to_wstring(GetCurrentProcessId())+L".asi";
    const size_t count=std::min<size_t>(need/sizeof(HMODULE),std::size(mods));
    for(size_t i=0;i<count;++i){
        wchar_t name[MAX_PATH]{};
        const DWORD len=GetModuleBaseNameW(GetCurrentProcess(),mods[i],name,MAX_PATH);
        if(len&&len<MAX_PATH&&hotCopy(std::wstring(name,len),base,tail))each(std::wstring(name,len));
    }
#else
    (void)n;(void)each;
#endif
    return true;
}
// The game has slot n's module mapped (a retired copy too: VISE keeps it mapped until the game exits).
inline bool loaded(int n){
    if(loadedHook)return loadedHook(n);
    bool any=false;
    copies(n,[&](const std::wstring&){any=true;});
    return any;
}
// GUESS (12-19, modmee.ini remove_now=1): the core's retire hook (imported.inc retireSlot). now=false asks whether every
// live copy of slot n would retire (a module with modmee_character_retire_v1 that is not in use); now=true retires them.
// True = no live copy holds the slot's files any more (now) / would (ask). Null (the switch off, tests): never.
inline bool (*retire)(int n,bool now)=nullptr;
inline bool retireReady(int n){return retire&&loaded(n)&&retire(n,false);}
inline bool busy(int n){return inUse&&inUse(n);}

struct Info {
    int index=-1;
    bool used=false;                 // folder, .asi or .install-N present: the converter will not write here
    bool folder=false,module=false,installing=false,pending=false,complete=false,played=false;
    int copyOf=-1;                   // retry-for.txt: a newer copy of slot copyOf
    string name,credit;
    fs::path picture;                // the slot's own picture: thumb.png/.jpg, else its texture atlas (diffuse.png)
    string pictureStamp;             // size|mtime at scan time, so drawing never touches the disk
};
struct Scan {
    std::array<Info,8> slot;
    int used=0,pending=0,listed=0;   // listed = folders shown to the player (not pending)
    bool valid=false;
    bool duplicate(int n)const{
        for(auto& s:slot)if(s.index!=n&&s.folder&&!s.pending&&s.name==slot[n].name)return true;
        return false;
    }
    string title(int n)const{return slot[n].name+(duplicate(n)?"  #"+std::to_string(n):"");}
    string status(int n)const{
        const auto& s=slot[n];
        if(s.pending)return Gone;
        if(s.installing)return "Installing";
        if(!s.complete)return "Incomplete";
        if(!s.played)return "Restart needed";
        return "Ready";
    }
    // "Miku-Modmee x3, Trevor x3, Firefighter x2" in slot order.
    string summary()const{
        std::vector<std::pair<string,int>> names;
        for(auto& s:slot){
            if(!s.used||s.pending)continue;
            const string n=s.folder?s.name:"Unfinished slot";
            auto at=std::find_if(names.begin(),names.end(),[&](auto& p){return p.first==n;});
            if(at==names.end())names.push_back({n,1});else ++at->second;
        }
        string out;
        for(auto& [n,k]:names)out+=(out.empty()?"":", ")+n+(k>1?" x"+std::to_string(k):"");
        if(pending)out+=(out.empty()?"":", ")+std::to_string(pending)+" removed";
        return out;
    }
    // Free once the game restarts: the empty slots plus the removed ones whose folders move then.
    int freeAfterRestart()const{return std::clamp(8-used+pending,0,8);}
};
inline string line(const fs::path& file,size_t limit,bool ascii){
    std::error_code ec;
    if(is_link(file)||!fs::is_regular_file(file,ec))return {};
    std::ifstream f(file,std::ios::binary);
    string s;
    std::getline(f,s);
    if(s.size()>limit)s.resize(limit);
    if(s.starts_with("\xEF\xBB\xBF"))s.erase(0,3);
    for(auto& c:s)if((unsigned char)c<32||c=='|'||(ascii&&(unsigned char)c>126))c=' ';
    return trim(s);
}
inline fs::path library(const fs::path& plugins){return plugins/"modmee_characters";}
inline fs::path moduleFile(const fs::path& plugins,int n){return plugins/("modmee_character_"+std::to_string(n)+".asi");}
inline bool usable(const fs::path& plugins){
    std::error_code ec;
    return plugins.is_absolute()&&!is_link(plugins)&&fs::is_directory(plugins,ec)&&!is_link(library(plugins));
}
inline Scan scan(const fs::path& plugins){
    Scan out;
    if(!usable(plugins))return out;
    out.valid=true;
    const auto lib=library(plugins);
    for(int n=0;n<8;++n){
        auto& s=out.slot[n];
        s.index=n;
        std::error_code ec;
        const auto dir=lib/std::to_string(n),asi=moduleFile(plugins,n);
        s.folder=!is_link(dir)&&fs::is_directory(dir,ec);
        s.module=!is_link(asi)&&fs::is_regular_file(asi,ec);
        s.installing=fs::exists(fs::symlink_status(lib/(".install-"+std::to_string(n)),ec));
        s.used=s.installing||fs::exists(fs::symlink_status(dir,ec))||fs::exists(fs::symlink_status(asi,ec));
        if(s.used)++out.used;
        if(!s.folder)continue;
        s.pending=fs::exists(dir/Marker,ec);
        if(s.pending)++out.pending;else ++out.listed;
        s.name=line(dir/"custom.txt",63,true);
        if(s.name.empty())s.name="Unnamed model";
        s.credit=line(dir/"CREDIT.txt",200,false);
        auto file=[&](const char* leaf){return !is_link(dir/leaf)&&fs::is_regular_file(dir/leaf,ec);};
        s.complete=s.module&&file("modmee_people.txt")&&file("custom.txt")&&
            !is_link(dir/"pack")&&fs::is_regular_file(dir/"pack"/"verified.txt",ec);
        s.played=file("modmee.log");
        int old=-1;unsigned kit=0;
        if(std::ifstream link(dir/"retry-for.txt");link>>old>>kit&&old>=0&&old<8&&old!=n)s.copyOf=old;
        for(auto leaf:{"thumb.png","thumb.jpg","diffuse.png"}){
            if(!file(leaf))continue;
            const auto size=fs::file_size(dir/leaf,ec);
            if(ec||size>MaxPicture)continue;
            const auto when=fs::last_write_time(dir/leaf,ec);
            if(ec)continue;
            s.picture=dir/leaf;
            s.pictureStamp=std::to_string(size)+"|"+std::to_string((long long)when.time_since_epoch().count());
            break;
        }
    }
    return out;
}

inline string stampNow(){
    const std::time_t t=std::time(nullptr);
    std::tm u{};
#ifdef _WIN32
    gmtime_s(&u,&t);
#else
    gmtime_r(&t,&u);
#endif
    char buf[32];
    std::strftime(buf,sizeof buf,"%Y%m%d-%H%M%S",&u);
    return buf;
}
// The converter's own lock (tools/characters/installation.py publish takes the same .install-N directory).
struct Lock {
    fs::path dir;
    bool held=false;
    Lock(const fs::path& plugins,int n):dir(library(plugins)/(".install-"+std::to_string(n))){
        std::error_code ec;
        held=fs::create_directory(dir,ec)&&!ec;
    }
    ~Lock(){std::error_code ec;if(held)fs::remove(dir,ec);}
};
inline bool backupName(const string& s,int n){
    // <yyyymmdd-hhmmss>-slotN, optionally -2..-9
    const string tail="-slot"+std::to_string(n);
    if(s.size()<15+tail.size()||s.size()>17+tail.size())return false;
    for(int i=0;i<15;++i)if(i==8?s[i]!='-':(s[i]<'0'||s[i]>'9'))return false;
    if(s.compare(15,tail.size(),tail))return false;
    const auto rest=s.substr(15+tail.size());
    return rest.empty()||(rest.size()==2&&rest[0]=='-'&&rest[1]>='2'&&rest[1]<='9');
}
// The backup folder a pending slot names, or empty when the marker is not one of ours.
inline fs::path pendingBackup(const fs::path& plugins,int n){
    const auto lib=library(plugins);
    const auto name=line(lib/std::to_string(n)/Marker,64,true);
    if(!backupName(name,n))return {};
    const auto dir=lib/"removed"/name;
    std::error_code ec;
    if(is_link(lib/"removed")||is_link(dir)||!fs::is_directory(dir,ec))return {};
    return dir;
}
enum class Outcome { Refused, Freed, Pending };
struct Result { Outcome outcome=Outcome::Refused; string message; fs::path backup; bool retired=false; };  // retired: freed without a restart
inline Result refuse(string why){return {Outcome::Refused,std::move(why),{}};}

inline Result remove(const fs::path& plugins,int n,const string& stamp){
    if(n<0||n>7||!usable(plugins))return refuse("This slot cannot be changed from here.");
    const auto lib=library(plugins),dir=lib/std::to_string(n),asi=moduleFile(plugins,n);
    std::error_code ec;
    if(is_link(dir)||is_link(asi))return refuse("Slot "+std::to_string(n)+" is a link. Nothing changed.");
    const bool folder=fs::is_directory(dir,ec),module=fs::is_regular_file(asi,ec);
    if(folder&&fs::exists(dir/Marker,ec))return refuse("Slot "+std::to_string(n)+" is already removed. Restart the game to free it.");
    if(!folder&&!module)return refuse("Slot "+std::to_string(n)+" is empty or still being installed.");
    if(busy(n))return refuse("This character is in use. Switch back to your own body first. Nothing changed.");
    if(!fs::is_directory(lib,ec))return refuse("No imported characters folder.");
    Lock lock(plugins,n);
    if(!lock.held)return refuse("The converter is writing slot "+std::to_string(n)+". Try again when it finishes.");
    const auto removed=lib/"removed";
    if(is_link(removed))return refuse("The removed folder is a link. Nothing changed.");
    fs::create_directories(removed,ec);
    fs::path backup;
    for(int k=1;k<=9&&backup.empty();++k){
        auto d=removed/(stamp+"-slot"+std::to_string(n)+(k>1?"-"+std::to_string(k):""));
        if(backupName(u8(d.filename()),n)&&fs::create_directory(d,ec)&&!ec)backup=d;
    }
    if(backup.empty())return refuse("Could not make a backup folder. Nothing changed.");
    const string name=folder?line(dir/"custom.txt",63,true):string();
    const bool mapped=loaded(n);
    // GUESS (modmee.ini remove_now=1): every live copy of the module lets go first (hooks off, its modmee.log closed);
    // then the slot moves now, like one the game never loaded. Otherwise (switch off, an old module, in use) it waits.
    const bool retired=mapped&&retire&&retire(n,true);
    const bool held=mapped&&!retired;
    auto note=[&](bool later){
        try{
            write_text_atomic(backup/"REMOVED.txt","Modmee imported character slot "+std::to_string(n)+(name.empty()?"":": "+name)+
                "\nRemoved "+stamp+" UTC from F5.\n"+(later?"Folder "+std::to_string(n)+" follows at the next game start (the game had it loaded).\n":"")+
                "To put it back with the game closed: move folder "+std::to_string(n)+" to plugins\\modmee_characters\\"+std::to_string(n)+
                " and modmee_character_"+std::to_string(n)+".asi to plugins\\.\n");
        }catch(const Error&){}
    };
    auto undoBackup=[&]{fs::remove(backup/"REMOVED.txt",ec);fs::remove(backup,ec);};
    // Loaded: the index stays reserved until the next game start.
    auto later=[&]()->Result{
        if(!folder&&!fs::create_directory(dir,ec)){undoBackup();return refuse("Could not mark slot "+std::to_string(n)+". Nothing changed.");}
        try{write_text_atomic(dir/Marker,u8(backup.filename())+"\n");}
        catch(const Error&){
            if(!folder)fs::remove(dir,ec);
            undoBackup();return refuse("Could not mark slot "+std::to_string(n)+". Nothing changed.");
        }
        if(module){
            fs::rename(asi,backup/asi.filename(),ec);
            if(ec){
                fs::remove(dir/Marker,ec);
                if(!folder)fs::remove(dir,ec);
                undoBackup();return refuse("The slot module is in use. Nothing changed.");
            }
        }
        note(true);
        return {Outcome::Pending,(name.empty()?"Slot "+std::to_string(n):name)+" removed. Restart the game to free slot "+std::to_string(n)+".",backup};
    };
    if(held)return later();
    if(folder){
        fs::rename(dir,backup/std::to_string(n),ec);
        if(ec){
            if(retired)return later();  // retired, yet a file of the folder is still open: the folder follows at the next start
            undoBackup();return refuse("Slot "+std::to_string(n)+" is in use by another program. Nothing changed.");
        }
    }
    if(module){
        fs::rename(asi,backup/asi.filename(),ec);
        if(ec){
            std::error_code back;
            if(folder)fs::rename(backup/std::to_string(n),dir,back);
            undoBackup();
            return refuse(retired?"The slot module is in use. Nothing was moved; this character plays again after a game restart.":
                                  "The slot module is in use. Nothing changed.");
        }
    }
    note(false);
    return {Outcome::Freed,(name.empty()?"Slot "+std::to_string(n):name)+" removed. Slot "+std::to_string(n)+" is free.",backup,retired};
}
// Keep a slot that is waiting for the next game start: its module comes back, the marker goes.
inline Result keep(const fs::path& plugins,int n){
    if(n<0||n>7||!usable(plugins))return refuse("This slot cannot be changed from here.");
    const auto lib=library(plugins),dir=lib/std::to_string(n),asi=moduleFile(plugins,n);
    std::error_code ec;
    if(is_link(dir)||is_link(asi))return refuse("Slot "+std::to_string(n)+" is a link. Nothing changed.");
    if(!fs::exists(dir/Marker,ec))return refuse("Nothing to undo.");
    const string name=line(dir/"custom.txt",63,true);
    const string kept=name.empty()?"Kept slot "+std::to_string(n)+".":"Kept "+name+".";
    const auto backup=pendingBackup(plugins,n);
    Lock lock(plugins,n);
    if(!lock.held)return refuse("The converter is writing slot "+std::to_string(n)+". Try again when it finishes.");
    if(backup.empty()){
        // A mark that names no backup of ours (edited by hand): with the module in place, clearing it is the undo.
        if(!fs::is_regular_file(asi,ec))return refuse("The removal note of slot "+std::to_string(n)+" is not readable. Nothing changed.");
        fs::remove(dir/Marker,ec);
        return ec?refuse("Could not clear the removal mark."):Result{Outcome::Freed,kept,{}};
    }
    const auto saved=backup/asi.filename();
    if(fs::exists(fs::symlink_status(saved,ec))){
        if(is_link(saved)||fs::exists(fs::symlink_status(asi,ec)))return refuse("Slot "+std::to_string(n)+"'s module is in the way. Nothing changed.");
        fs::rename(saved,asi,ec);
        if(ec)return refuse("Could not put the module back. Nothing changed.");
    }
    fs::remove(dir/Marker,ec);
    if(ec)return refuse("Could not clear the removal mark.");
    fs::remove(backup/"REMOVED.txt",ec);
    fs::remove(backup,ec);
    // An orphan .asi removal made an empty folder for its mark: leave no empty folder behind.
    if(fs::is_empty(dir,ec))fs::remove(dir,ec);
    return {Outcome::Freed,kept,backup};
}
// At a game start: move pending folders whose module is gone and not loaded. Returns how many moved.
inline int sweep(const fs::path& plugins){
    if(!usable(plugins))return 0;
    int moved=0;
    for(int n=0;n<8;++n){
        const auto lib=library(plugins),dir=lib/std::to_string(n);
        std::error_code ec;
        if(is_link(dir)||!fs::exists(dir/Marker,ec)||fs::exists(fs::symlink_status(moduleFile(plugins,n),ec))||loaded(n))continue;
        const auto backup=pendingBackup(plugins,n);
        if(backup.empty()||fs::exists(fs::symlink_status(backup/std::to_string(n),ec)))continue;
        Lock lock(plugins,n);
        if(!lock.held)continue;
        fs::rename(dir,backup/std::to_string(n),ec);
        if(ec)continue;
        fs::remove(backup/std::to_string(n)/Marker,ec);
        ++moved;
    }
    return moved;
}

// Slot pictures, decoded off the game thread (a 4096 px atlas takes a moment). get() never blocks on a decode.
// The worker owns a share of the queue, so a destructor that has to detach it (no stop() before unload) frees nothing
// the worker still uses.
class Pictures {
    struct Shared {
        std::mutex m;
        std::condition_variable wake;
        bool quit=false;
        std::deque<std::pair<string,fs::path>> todo;
        std::map<string,gtafits::Picture> done;
    };
    std::shared_ptr<Shared> s=std::make_shared<Shared>();
    std::thread worker;
    static void run(std::shared_ptr<Shared> s){
        for(;;){
            std::pair<string,fs::path> job;
            {
                std::unique_lock guard(s->m);
                s->wake.wait(guard,[&]{return s->quit||!s->todo.empty();});
                if(s->quit)return;
                job=s->todo.front();
            }
            gtafits::Picture pic;
            try{pic=make(job.second);}catch(...){}
            std::lock_guard guard(s->m);
            if(!s->todo.empty()&&s->todo.front().first==job.first)s->todo.pop_front();
            if(s->done.size()>=32)s->done.clear();
            s->done[job.first]=pic;
        }
    }
public:
    // A box-filtered copy at most side x side, premultiplied BGRA as the panel draws it.
    static gtafits::Picture make(const fs::path& file,unsigned side=256){
        const auto bytes=read_file(file,MaxPicture,"picture");
        const auto im=image::decode(bytes.data(),bytes.size());
        if(!im.w||!im.h||im.px.size()<size_t(im.w)*im.h*4)return {};
        const unsigned big=std::max(im.w,im.h);
        auto out=std::make_shared<gtafits::Photo>();
        out->w=std::max(1u,unsigned(uint64_t(im.w)*std::min(side,big)/big));
        out->h=std::max(1u,unsigned(uint64_t(im.h)*std::min(side,big)/big));
        out->pixels.resize(size_t(out->w)*out->h);
        for(unsigned y=0;y<out->h;++y)for(unsigned x=0;x<out->w;++x){
            const unsigned x0=unsigned(uint64_t(x)*im.w/out->w),x1=std::max(x0+1,unsigned(uint64_t(x+1)*im.w/out->w));
            const unsigned y0=unsigned(uint64_t(y)*im.h/out->h),y1=std::max(y0+1,unsigned(uint64_t(y+1)*im.h/out->h));
            uint64_t sum[4]{};
            for(unsigned v=y0;v<y1;++v)for(unsigned u=x0;u<x1;++u){
                const uint8_t* p=&im.px[(size_t(v)*im.w+u)*4];
                const unsigned a=p[3];
                sum[0]+=p[0]*a;sum[1]+=p[1]*a;sum[2]+=p[2]*a;sum[3]+=a;
            }
            const uint64_t n=uint64_t(x1-x0)*(y1-y0);
            const uint32_t r=uint32_t(sum[0]/(255*n)),g=uint32_t(sum[1]/(255*n)),b=uint32_t(sum[2]/(255*n)),a=uint32_t(sum[3]/n);
            out->pixels[size_t(y)*out->w+x]=a<<24|r<<16|g<<8|b;
        }
        return out;
    }
    // stamp = Info::pictureStamp: a changed file gets a new key, and nothing here touches the disk.
    gtafits::Picture get(const fs::path& file,const string& stamp){
        if(file.empty())return {};
        const auto k=u8(file)+"|"+stamp;
        std::lock_guard guard(s->m);
        if(auto at=s->done.find(k);at!=s->done.end())return at->second;
        if(s->quit)return {};
        for(auto& t:s->todo)if(t.first==k)return {};
        if(s->todo.size()>=16)return {};
        try{if(!worker.joinable())worker=std::thread(run,s);}catch(...){return {};}
        s->todo.push_back({k,file});
        s->wake.notify_one();
        return {};
    }
    // Joins the worker: call before the DLL goes (gs_shutdown). Safe to call twice; get() starts a new worker after.
    void stop(){
        {std::lock_guard guard(s->m);s->quit=true;s->todo.clear();}
        s->wake.notify_all();
        if(worker.joinable())worker.join();
        std::lock_guard guard(s->m);
        s->quit=false;
    }
    ~Pictures(){
        {std::lock_guard guard(s->m);s->quit=true;}
        s->wake.notify_all();
        // Never wait under the loader lock: stop() has joined on a clean shutdown.
        if(worker.joinable())worker.detach();
    }
};
} // namespace mgs::models::slots

// Standalone, synthetic slots in this run's temporary folder only. F5's imported characters: list, Remove, Keep,
// the next-start sweep and slot pictures (models/slots.hpp). No game, network or real slot.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <cstdio>
#include "models/slots.hpp"
using namespace mgs;
namespace ms=mgs::models::slots;
using std::string;

static bool held[8];      // the game has slot n's module loaded
static int playing=-1;    // the slot the player is in right now
static fs::path P;        // plugins
fs::path lib(){return P/"modmee_characters";}
fs::path dir(int n){return lib()/std::to_string(n);}
fs::path asi(int n){return P/("modmee_character_"+std::to_string(n)+".asi");}
bool there(const fs::path& p){std::error_code ec;return fs::exists(fs::symlink_status(p,ec));}
// A complete slot as tools/characters/pack.py publishes it (+ modmee.log once the game started with it).
void slot(int n,const string& name,int copyOf=-1,const string& credit={},bool played=true){
    fs::create_directories(dir(n)/"pack");
    write_text_atomic(asi(n),"module "+std::to_string(n));
    write_text_atomic(dir(n)/"modmee_people.txt","people\n");
    write_text_atomic(dir(n)/"custom.txt",name);
    write_text_atomic(dir(n)/"pack"/"verified.txt","ok\n");
    if(played)write_text_atomic(dir(n)/"modmee.log","started\n");
    if(copyOf>=0)write_text_atomic(dir(n)/"retry-for.txt",std::to_string(copyOf)+" 305419896\n");
    if(!credit.empty())write_text_atomic(dir(n)/"CREDIT.txt",credit+"\nAdapted in Modmee for the FR1 character rig. See CREDIT.json for metadata.\n");
}
ms::Result removeNow(int n,const string& stamp){return ms::remove(P,n,stamp);}
template<class T> void refused(T f){bool caught=false;try{f();}catch(const Error&){caught=true;}assert(caught);}
gtafits::Picture wait(ms::Pictures& pics,const fs::path& file,const string& stamp){
    gtafits::Picture got;
    for(int i=0;i<2000&&!(got=pics.get(file,stamp));++i)std::this_thread::sleep_for(std::chrono::milliseconds(5));
    return got;
}

int main(int argc,char** argv){
    assert(argc==2);
    const fs::path pictures=fs::absolute(argv[1]);
    P=fs::absolute("plugins");
    assert(fs::create_directories(P));
    ms::loadedHook=[](int n){return n>=0&&n<8&&held[n];};
    ms::inUse=[](int n){return n==playing;};

    auto s=ms::scan(P);
    assert(s.valid&&s.used==0&&s.listed==0&&s.pending==0&&s.summary().empty());
    assert(!ms::scan("plugins").valid&&!ms::scan(P/"missing").valid);
    assert(ms::sweep(P)==0);
    assert(ms::remove("plugins",0,"20261219-031000").message=="This slot cannot be changed from here.");
    assert(removeNow(8,"20261219-031000").message=="This slot cannot be changed from here.");
    assert(removeNow(0,"20261219-031000").message=="Slot 0 is empty or still being installed.");
    fs::create_directory_symlink(P,fs::absolute("plugins-link"));
    assert(!ms::scan(fs::absolute("plugins-link")).valid);
    puts("PASS empty, relative, missing and linked plugin folders: nothing listed or moved");

    // The owner's 12-19 layout: 0/2/4 Miku-Modmee, 1/3/6 Trevor, 5/7 Firefighter; retry copies in 0/1/2/3/7.
    slot(0,"Miku-Modmee",4,"https://sketchfab.com/3d-models/miku-0123 by someone (CC Attribution)");
    slot(1,"Trevor",6);slot(2,"Miku-Modmee",0);slot(3,"Trevor",1);
    slot(4,"Miku-Modmee");slot(5,"Firefighter");slot(6,"Trevor");slot(7,"Firefighter",5);
    s=ms::scan(P);
    assert(s.used==8&&s.listed==8&&s.pending==0&&s.freeAfterRestart()==0);
    assert(s.summary()=="Miku-Modmee x3, Trevor x3, Firefighter x2");
    assert(s.title(0)=="Miku-Modmee  #0"&&s.title(6)=="Trevor  #6"&&s.title(7)=="Firefighter  #7");
    for(int n=0;n<8;++n)assert(s.status(n)=="Ready"&&s.slot[n].complete&&s.slot[n].played&&s.slot[n].folder&&s.slot[n].module);
    assert(s.slot[0].copyOf==4&&s.slot[2].copyOf==0&&s.slot[4].copyOf<0&&s.slot[7].copyOf==5);
    assert(s.slot[0].credit=="https://sketchfab.com/3d-models/miku-0123 by someone (CC Attribution)"&&s.slot[1].credit.empty());
    puts("PASS the owner's eight slots by name (#slot for duplicates), copy, credit and status: Miku-Modmee x3, Trevor x3, Firefighter x2");

    fs::copy_file(pictures/"half.png",dir(0)/"diffuse.png");
    fs::copy_file(pictures/"half.png",dir(1)/"diffuse.png");
    fs::copy_file(pictures/"tall.png",dir(1)/"thumb.png");
    fs::create_symlink(pictures/"half.png",dir(2)/"diffuse.png");
    s=ms::scan(P);
    assert(s.slot[0].picture==dir(0)/"diffuse.png"&&!s.slot[0].pictureStamp.empty());
    assert(s.slot[1].picture==dir(1)/"thumb.png");
    assert(s.slot[2].picture.empty()&&s.slot[3].picture.empty());
    fs::remove(dir(2)/"diffuse.png");
    write_text_atomic(dir(5)/"custom.txt","\xEF\xBB\xBF  Fire|fighter\x01 caf\xC3\xA9 \nsecond line");
    write_text_atomic(dir(5)/"CREDIT.txt","Line\x02one|two\nsecond");
    s=ms::scan(P);
    assert(s.slot[5].name=="Fire fighter  caf"&&s.slot[5].credit=="Line one two"&&s.title(5)=="Fire fighter  caf");
    write_text_atomic(dir(5)/"custom.txt","");
    assert(ms::scan(P).slot[5].name=="Unnamed model");
    write_text_atomic(dir(5)/"custom.txt","Firefighter");
    fs::remove(dir(5)/"CREDIT.txt");
    fs::remove(dir(6)/"modmee.log");
    assert(ms::scan(P).status(6)=="Restart needed");
    fs::remove(dir(6)/"pack"/"verified.txt");
    assert(ms::scan(P).status(6)=="Incomplete");
    fs::create_directory(lib()/".install-6");
    s=ms::scan(P);
    assert(s.status(6)=="Installing"&&s.used==8);
    fs::remove(lib()/".install-6");
    slot(6,"Trevor");
    puts("PASS pictures (thumb first, the texture atlas else, never a link), cleaned names and credits, Restart needed, Incomplete, Installing");

    // Not loaded: both files move now under the converter's own lock.
    const string stamp="20261219-031500";
    auto r=removeNow(7,stamp);
    assert(r.outcome==ms::Outcome::Freed&&r.message=="Firefighter removed. Slot 7 is free.");
    assert(r.backup==lib()/"removed"/(stamp+"-slot7"));
    assert(!there(dir(7))&&!there(asi(7))&&!there(lib()/".install-7"));
    assert(read_text(r.backup/"7"/"custom.txt",100)=="Firefighter"&&read_text(r.backup/"modmee_character_7.asi",100)=="module 7");
    const auto note=read_text(r.backup/"REMOVED.txt",4096);
    assert(note.find("slot 7: Firefighter")!=string::npos&&note.find("follows at the next game start")==string::npos);
    assert(note.find("move folder 7 to plugins\\modmee_characters\\7 and modmee_character_7.asi to plugins\\.")!=string::npos);
    s=ms::scan(P);
    assert(s.used==7&&!s.slot[7].used&&s.summary()=="Miku-Modmee x3, Trevor x3, Firefighter"&&s.title(5)=="Firefighter");
    for(int k=2;k<=9;++k){
        slot(7,"Firefighter",5);
        r=removeNow(7,stamp);
        assert(r.outcome==ms::Outcome::Freed&&r.backup.filename()==stamp+"-slot7-"+std::to_string(k));
    }
    slot(7,"Firefighter",5);
    r=removeNow(7,stamp);
    assert(r.outcome==ms::Outcome::Refused&&r.message=="Could not make a backup folder. Nothing changed.");
    assert(there(dir(7)/"custom.txt")&&there(asi(7))&&!there(lib()/".install-7"));
    r=removeNow(7,"20261219-031510");
    assert(r.outcome==ms::Outcome::Freed&&!there(dir(7)));
    puts("PASS Remove moves an unloaded slot to removed/<stamp>-slotN with a note, -2..-9 on a repeat, refuses a 10th");

    // Loaded: the module moves now, the folder at the next game start; the slot stays used until then.
    held[6]=true;
    r=removeNow(6,"20261219-031600");
    assert(r.outcome==ms::Outcome::Pending&&r.message=="Trevor removed. Restart the game to free slot 6.");
    assert(fs::is_directory(dir(6))&&!there(asi(6))&&read_text(r.backup/"modmee_character_6.asi",100)=="module 6");
    assert(trim(read_text(dir(6)/ms::Marker,100))=="20261219-031600-slot6"&&ms::pendingBackup(P,6)==r.backup);
    assert(read_text(r.backup/"REMOVED.txt",4096).find("Folder 6 follows at the next game start")!=string::npos);
    s=ms::scan(P);
    assert(s.used==7&&s.pending==1&&s.listed==6&&s.slot[6].pending&&s.status(6)=="Removed \xC2\xB7 frees after restart");
    assert(s.summary()=="Miku-Modmee x3, Trevor x2, Firefighter, 1 removed"&&s.freeAfterRestart()==2);  // 7 free now + slot 6
    assert(s.title(1)=="Trevor  #1"&&s.title(6)=="Trevor  #6");
    assert(removeNow(6,"20261219-031601").message=="Slot 6 is already removed. Restart the game to free it.");
    assert(ms::sweep(P)==0&&fs::is_directory(dir(6))&&!there(lib()/"removed"/"20261219-031601-slot6"));
    r=ms::keep(P,6);
    assert(r.outcome==ms::Outcome::Freed&&r.message=="Kept Trevor."&&there(asi(6))&&!there(dir(6)/ms::Marker)&&!there(r.backup));
    s=ms::scan(P);
    assert(s.status(6)=="Ready"&&s.pending==0&&s.listed==7&&s.freeAfterRestart()==1);
    assert(ms::keep(P,6).message=="Nothing to undo.");
    r=removeNow(6,"20261219-031700");
    assert(r.outcome==ms::Outcome::Pending);
    held[6]=false;  // the next game start: nothing loads a slot without its module
    assert(ms::sweep(P)==1&&!there(dir(6))&&read_text(r.backup/"6"/"custom.txt",100)=="Trevor"&&!there(r.backup/"6"/ms::Marker));
    assert(ms::sweep(P)==0&&ms::scan(P).used==6&&!ms::scan(P).slot[6].used);
    puts("PASS a loaded slot frees at the next game start: marker, Keep undoes it, the sweep moves the folder once");

    playing=0;
    r=removeNow(0,"20261219-031800");
    assert(r.outcome==ms::Outcome::Refused&&r.message=="This character is in use. Switch back to your own body first. Nothing changed.");
    assert(there(asi(0))&&there(dir(0)/"custom.txt")&&!there(lib()/"removed"/"20261219-031800-slot0"));
    playing=-1;
    fs::create_directory(lib()/".install-2");
    r=removeNow(2,"20261219-031900");
    assert(r.outcome==ms::Outcome::Refused&&r.message=="The converter is writing slot 2. Try again when it finishes.");
    assert(there(asi(2))&&there(dir(2)/"custom.txt")&&there(lib()/".install-2")&&!there(lib()/"removed"/"20261219-031900-slot2"));
    fs::remove(lib()/".install-2");
    const auto elsewhere=fs::absolute("elsewhere");
    fs::create_directories(elsewhere);
    fs::rename(dir(4),elsewhere/"4");
    fs::create_directory_symlink(elsewhere/"4",dir(4));
    r=removeNow(4,"20261219-032000");
    assert(r.outcome==ms::Outcome::Refused&&r.message=="Slot 4 is a link. Nothing changed."&&there(elsewhere/"4"/"custom.txt")&&there(asi(4)));
    s=ms::scan(P);
    assert(!s.slot[4].folder&&s.slot[4].used&&s.summary()=="Miku-Modmee x2, Trevor x2, Unfinished slot, Firefighter");
    fs::remove(dir(4));
    fs::rename(elsewhere/"4",dir(4));
    fs::rename(lib()/"removed",lib()/"removed-real");
    fs::create_directory_symlink(elsewhere,lib()/"removed");
    r=removeNow(5,"20261219-032100");
    assert(r.outcome==ms::Outcome::Refused&&r.message=="The removed folder is a link. Nothing changed.");
    assert(there(dir(5)/"custom.txt")&&there(asi(5))&&!there(lib()/".install-5")&&fs::is_empty(elsewhere));
    fs::remove(lib()/"removed");
    fs::rename(lib()/"removed-real",lib()/"removed");
    puts("PASS never the character in use, never while the converter writes, never through a link");

    // Only the module left (a half-removed slot): loaded -> a mark folder, Keep leaves no empty folder; unloaded -> moved.
    fs::remove_all(dir(5));
    held[5]=true;
    r=removeNow(5,"20261219-032200");
    assert(r.outcome==ms::Outcome::Pending&&r.message=="Slot 5 removed. Restart the game to free slot 5."&&there(dir(5)/ms::Marker)&&!there(asi(5)));
    r=ms::keep(P,5);
    assert(r.message=="Kept slot 5."&&there(asi(5))&&!there(dir(5)));
    held[5]=false;
    r=removeNow(5,"20261219-032300");
    assert(r.outcome==ms::Outcome::Freed&&r.message=="Slot 5 removed. Slot 5 is free."&&!there(asi(5))&&there(r.backup/"modmee_character_5.asi"));
    // A mark edited by hand names no backup: Keep clears it while the module is in place, else changes nothing.
    slot(5,"Firefighter");
    write_text_atomic(dir(5)/ms::Marker,"../../elsewhere\n");
    assert(ms::pendingBackup(P,5).empty()&&ms::scan(P).slot[5].pending&&ms::sweep(P)==0);
    r=ms::keep(P,5);
    assert(r.outcome==ms::Outcome::Freed&&r.message=="Kept Firefighter."&&!there(dir(5)/ms::Marker));
    write_text_atomic(dir(5)/ms::Marker,"20261219-999999-slot4\n");
    fs::rename(asi(5),elsewhere/"5.asi");
    assert(ms::keep(P,5).message=="The removal note of slot 5 is not readable. Nothing changed."&&there(dir(5)/ms::Marker));
    fs::rename(elsewhere/"5.asi",asi(5));
    fs::remove(dir(5)/ms::Marker);
    assert(ms::scan(P).status(5)=="Ready");
    puts("PASS module-only slots, hand-edited marks and Keep without a backup");

    assert(ms::backupName("20261219-031500-slot7",7)&&ms::backupName("20261219-031500-slot7-2",7)&&ms::backupName("20261219-031500-slot7-9",7));
    for(auto bad:{"20261219-031500-slot6","20261219-031500-slot7-1","20261219-031500-slot7-10","2026121-0315000-slot7",
                  "20261219_031500-slot7","../20261219-031500-slot7","20261219-031500-slot7/..","x0261219-031500-slot7",""})
        assert(!ms::backupName(bad,7));
    assert(ms::backupName(ms::stampNow()+"-slot3",3));
    puts("PASS backup folder names: <yyyymmdd-hhmmss>-slotN[-2..-9] only");
    // VISE hot copies as the running game held them on 12-19 (vodka.exe pid 19892, sequence 3..10).
    const std::wstring base=L"modmee_character_0",tail=L".19892.asi";
    assert(ms::hotCopy(L"modmee_character_0.3.19892.asi",base,tail)&&ms::hotCopy(L"MODMEE_CHARACTER_0.103.19892.ASI",base,tail));
    assert(ms::hotCopy(L"modmee_character_7.10.19892.asi",L"modmee_character_7",tail));
    for(auto name:{L"modmee_character_0.3.19893.asi",L"modmee_character_0.asi",L"modmee_character_0..19892.asi",
                   L"modmee_character_0.x.19892.asi",L"modmee_character_01.3.19892.asi",L"modmee_character_0.3.19892.dll",
                   L"modmee_character_0.1234567890.19892.asi",L"xmodmee_character_0.3.19892.asi",L".19892.asi"})
        assert(!ms::hotCopy(name,base,tail));
    puts("PASS hot copies: <base>.<seq>.<pid>.asi of this process only, any case, any sequence number");

    // Pictures: box-filtered, premultiplied BGRA, never larger than the file.
    auto half=ms::Pictures::make(pictures/"half.png",64);
    assert(half&&half->w==64&&half->h==32&&half->pixels.size()==64*32);
    assert(half->pixels[0]==0xffff0000u&&half->pixels[31]==0xffff0000u&&half->pixels[32]==0x80000080u&&half->pixels[63]==0x80000080u);
    auto tall=ms::Pictures::make(pictures/"tall.png");
    assert(tall&&tall->w==10&&tall->h==20&&tall->pixels[0]==0xff0ac81eu);
    refused([&]{ms::Pictures::make(pictures/"bad.png");});
    refused([&]{ms::Pictures::make(pictures/"missing.png");});
    {
        ms::Pictures pics;
        assert(!pics.get({},"1"));
        assert(!pics.get(pictures/"bad.png","1"));
        assert(!pics.get(pictures/"half.png","2"));
        auto got=wait(pics,pictures/"half.png","2");
        assert(got&&got->w==256&&got->h==128);
        assert(!pics.get(pictures/"bad.png","1")&&pics.get(pictures/"half.png","2")==got);
        auto changed=wait(pics,pictures/"half.png","3");
        assert(changed&&changed!=got);
        pics.stop();pics.stop();
        assert(pics.get(pictures/"half.png","2")==got);
        auto again=wait(pics,pictures/"tall.png","1");
        assert(again&&again->w==10);
        pics.stop();
    }
    {
        // No stop(): the destructor lets the worker go with its own share of the queue.
        ms::Pictures pics;
        pics.get(pictures/"tall.png","1");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    puts("PASS slot pictures decoded off the caller, cached by size and time, failed files not retried, stop and restart");
}

"""Production menu, storage, capture, stream and draft replay on isolated profiles."""
from pathlib import Path
import tempfile,subprocess
root=Path(__file__).resolve().parents[1]
fixture=(root/'tests/npc_variants.py').read_text()
exec(fixture[:fixture.index('with tempfile.TemporaryDirectory() as d:')])
code=code[:code.index('int main(')]
wear=(src/'wear.inc').read_text()
code=code.replace('struct WearSet{};\nbool wd_read_line(const char*,WearSet&){return false;}','''
#include <sstream>
#include "impex_fmt.h"
#include "face_copy.inc"
namespace modmee::wardrobe {bool clothing(int){return false;}}
constexpr unsigned WD_BASE=1;
struct Piece {int cat;}; Piece* wd_find(uint32_t){return nullptr;}
''' +part(wear,'struct WearSet {','std::vector<Item> g_game_open_tattoo_off')+part(wear,'bool wd_item_in(', '// What a body')+part(wear,'bool wd_read_line(', 'WearSet g_wear;'))
code=code.replace('mode[0]==\'r\'?"rb":"wb"', 'mode[0]==\'r\'?"rb":mode[2]==\'x\'?"wbx":"wb"')
code=code.replace('struct CcRow {','struct CcRow {').replace('transaction=0;','transaction=0;bool shareable=false,naming=false;').replace('std::string keys;', 'std::string keys,enter;')
code=code.replace('int GetLastError()', 'bool failMove=false;int GetLastError()').replace('if(!(flags&2)', 'if(failMove)return false; if(!(flags&2)')
impex=(src/'impex.inc').read_text()
thumbs=(src/'thumbs.inc').read_text()
shop=(src/'shopui.inc').read_text()
code+=r'''
constexpr unsigned PERSCHAR_LUCIA=1,PERSCHAR_JASON=2;
int g_ix_probe_left,g_ix_probe_asked,g_wd_gen;
bool ix_known(uint32_t h){return h!=666;}
uint32_t npc_own_kit(){return 99;}
const auto& npc_own(){return source.outfit;}
bool pe_offered(uint32_t id){return g_pe.base_of.count(id)!=0;}
uint32_t g_cc_who=1;
int g_focus_slot;
bool g_wd_slots_done=true;
double g_pe_slots_at;
struct {int n;uint32_t who;std::string name;bool replace;}g_slot_edit;
fs::path g_ix_last,clip;
fs::path ix_dir(){return g_dir/"shared";}
std::string ix_u8(std::wstring w){return {w.begin(),w.end()};}
std::wstring ix_w(std::string s){return {s.begin(),s.end()};}
std::string ix_dir_text(){return "shared";}
void ix_shared(fs::path p){clip=g_ix_last=p;}
void cc_slots_scan(){}
bool cc_save_to(fs::path,bool,bool){return false;}
int GetTickCount64(){return 1;}
constexpr int P_SAVED=-5,A_IX_REVEAL=14,A_IX_PASTE=15;
bool npc_pick_index(int n){g_npc.model=cc_people_hashes().at(n);return n==1;}
int legacyLoaded=0;
void ix_put_on_person(const ix::File& f,const std::wstring&){CHECK(f.h.model==21);++legacyLoaded;}
void ix_log_read(std::wstring,const ix::File&){}
std::string ix_read_note(const ix::File&){return "";}
std::string ix_face_recs(ix::File&){return "";}
int ix_add_slot(const ix::File&){assert(false);return 0;}
// The saved characters' portraits (thumbs.inc, shopui.inc) in a folder of this run
constexpr int MAX_PATH=260;
using HANDLE=void*;
HANDLE const INVALID_HANDLE_VALUE=nullptr;
struct WIN32_FIND_DATAW {wchar_t cFileName[MAX_PATH];};
fs::path wide(const wchar_t* p){std::wstring w(p);std::replace(w.begin(),w.end(),L'\\',L'/');return w;}
bool DeleteFileW(const wchar_t* p){return fs::remove(wide(p));}
struct Found {std::vector<std::wstring> names;size_t at=0;};
bool found_next(HANDLE h,WIN32_FIND_DATAW* fd){
    auto& f=*static_cast<Found*>(h);
    if(f.at>=f.names.size())return false;
    wcsncpy(fd->cFileName,f.names[f.at++].c_str(),MAX_PATH-1);
    return true;
}
HANDLE FindFirstFileW(const wchar_t* pattern,WIN32_FIND_DATAW* fd){
    auto f=new Found;
    std::error_code ec;
    for(auto& e:fs::directory_iterator(wide(pattern).parent_path(),ec))
        if(e.path().extension()==".png")f->names.push_back(e.path().filename().wstring());
    if(f->names.empty()){delete f;return INVALID_HANDLE_VALUE;}
    found_next(f,fd);
    return f;
}
bool FindNextFileW(HANDLE h,WIN32_FIND_DATAW* fd){return found_next(h,fd);}
void FindClose(HANDLE h){delete static_cast<Found*>(h);}
int _wcsicmp(const wchar_t* a,const wchar_t* b){return wcscasecmp(a,b);}
''' + part(shop,'std::wstring g_su_thumb_dir;','struct SuThumb {') + part(thumbs,'uint32_t tb_slot_key(','uint32_t tb_who_key()') + part(thumbs,'std::wstring tb_dir(','// ---- PER LOOK') + r'''
#include "sharing_files.inc"
namespace sharing {
void exportError(){g_cc_note="Share failed";}
void importBytes(const std::string&,const Path&);
}
bool ix_read(const std::wstring& f,std::string& b,std::string&,const fs::path& dir){return sharing::read(dir/f,b);}
#include "sharing.inc"
''' + part(impex,'namespace sharing {\nvoid importBytes(', 'void ix_import(int idx') + r'''
namespace sh=sharing;
CcRow selected(){
    CcView v;sh::rows(v);
    CHECK(size_t(g_cc.sel)<v.rows.size());
    return v.rows[g_cc.sel];
}
void depart(){
    g_pe={};g_doll={};g_npc={};ui={};g_cc.page=P_SAVED;
}
int main(int argc,char**argv){
    kits={{5,false},{99,true}};list.n=2;
    fs::create_directories("wire");
    const std::string phase=argv[1];
    g_dir=phase=="send"?"A":"B";
    if (phase=="world") {
        // Independent ordinary editor copy, then a fresh library without the model cache.
        source=sample(5);
        g_dir="ordinary";
        g_pe.on=g_pe.base_ok=g_pe.dirty=true;g_pe.label="World";g_pe.session=17;
        g_pe.own=1;g_pe.base=source.controls;g_pe.model=21;g_pe.skin=14;
        g_pe.over[1]=.44f;g_cc.page=P_SAVED;
        CHECK(sh::press({sh::SaveNPC,17,""},-1));g_slot_edit={};
        auto card=selected();
        CHECK(sh::press(card,102));
        std::string bytes;CHECK(sh::read(clip,bytes));
        depart();
        g_dir="ordinary-recipient";
        sh::importBytes(bytes,clip);CHECK(!g_pe.on && !g_doll.want);
        auto row=selected();CHECK(sh::press(row,-1));
        setup();CHECK(prepare(g_doll)==Result::Waiting);
        CHECK(prepare(g_doll)==Result::Waiting);g_now+=1;
        CHECK(prepare(g_doll)==Result::Ready);
        g_doll.st=CcDoll::On;g_pe.on=true;g_pe.session=18;g_pe.model=21;
        attach();apply_controls();g_pe.base_ok=true;g_now+=2;
        tick();CHECK(ui.checked && ui.equipped && !ui.matched);sh::tick();apply_controls();
        CHECK(g_pe.skin==14 && g_pe.over.at(1)==.44f && copy.outfit==source.outfit);
        CHECK(g_cc_note.find("Partial")!=std::string::npos && !fs::exists("world.txt"));
        puts("PASS ordinary NPC Save Share Import Load to private preview, partial status, no world file");
        NpcEdit e;
        e.model=21;e.variant=source.encode();e.skin=41;e.size=1.1f;
        CHECK(pe_persist(e,"original",false));
        std::string prior;CHECK(sh::read("world.txt",prior));CHECK(sh::worldBackup());
        CHECK(sh::identical("world.txt",prior));
        sh::history=true;sh::scan();
        bool recovered=false;
        for (auto c:sh::cards) {
            sh::Draft d;
            if (sh::dataFor(c,bytes) && sh::Draft::decode(bytes,d) && d.skin==41 && d.base==source) recovered=true;
        }
        CHECK(recovered);
        puts("PASS separate prior world preset retained byte-for-byte and backed up for private recovery");
        // People labelled in another script (modmee_people.txt "name = Label"): the backup that runs before every
        // Apply accepts the editor's own file, so the saved edit can still be changed and reset.
        g_pe={};g_pe.on=g_pe.base_ok=true;g_pe.model=21;g_pe.session=20;g_pe.label="아베 곤잘레스";
        NpcEdit n;
        n.model=21;n.skin=10;
        NpcEdit look;
        look.model=21;look.variant=source.encode();
        for (NpcEdit edit:{n,look}) {
            CHECK(pe_persist(edit,g_pe.label,false));
            edit.skin=20;
            CHECK(sh::worldBackup() && pe_persist(edit,g_pe.label,false));
            CHECK(sh::worldBackup() && pe_persist(edit,g_pe.label,true) && !fs::exists("world.txt"));
        }
        puts("PASS a person labelled in another script keeps a changeable, resettable saved edit");
        return 0;
    }
    if (phase=="extensions") {
        g_dir="extensions";
        depart();
        auto original=sample(3).encode();
        std::string edited;
        CHECK(sh::read("wire/3",edited));
        CHECK(sh::writeNew(ix_dir()/"edited.MMCHAR",edited));
        CHECK(sh::writeNew(ix_dir()/"base.MmNpC",original));
        CHECK(sh::writeNew(ix_dir()/"extra.mmchar.bak",edited));
        CHECK(sh::writeNew(ix_dir()/"bad.MMCHAR","invalid"));
        sh::scan();
        CHECK(sh::cards.size()==2 && sh::invalid==1);
        for (const auto& card:sh::cards) {
            std::string data;
            CHECK(card.external && sh::dataFor(card,data));
            if (card.path.filename()=="base.MmNpC")
                CHECK(data==original && card.label.starts_with("Original / "));
            else
                CHECK(card.path.filename()=="edited.MMCHAR" && data==edited && card.label.starts_with("NPC / "));
        }
        puts("PASS mixed-case shared NPC files retain original paths, labels and data checks");
        return 0;
    }
    if (phase=="receive") CHECK(!fs::exists(g_dir));
    for(auto v:{3u,7u}){
        depart();
        auto x=sample(v);
        auto f=fs::path("wire")/std::to_string(v);
        if(phase=="send"){
            source=x;
            g_cc.page=P_PEOPLE;
            CHECK(press({Open,0,""}));click(Nearby);replay(x);click(Keep,17);
            g_pe.skin=(v==3?25:29);g_pe.size=1.10f;g_pe.over[12]=.35f;
            g_pe.wear.kinds[8]={{44,v}};g_pe.wear.kinds[38]={{70,1}};g_pe.wear.tattoo_off={{71,2}};
            g_pe.label="Model";g_pe.changed();g_cc.page=P_SAVED;
            CHECK(sh::press({sh::SaveNPC,17,""},-1) && g_slot_edit.n==-1);
            CHECK(sh::rename("Edit "+std::to_string(v)));
            g_slot_edit={};
            auto r=selected();
            CHECK(r.shareable && r.name.find("Edit ")!=std::string::npos);
            CHECK(sh::press(r,102) && !clip.empty());
            fs::copy_file(clip,f);
            g_pe.skin=-9;
            CHECK(sh::guard());
            CHECK(source==x && !fs::exists("world.txt"));
            continue;
        }
        std::string data;
        CHECK(sh::read(f,data));
        if (phase=="receive"){
            sh::importBytes(data,f);CHECK(!g_pe.on&&!g_doll.want);
            sh::importBytes(data,f);CHECK(!g_pe.on&&!g_doll.want);
        }
        sh::scan();
        CHECK(sh::cards.size()==(v==3 && phase=="receive"?1:2));
        for(auto c:sh::cards)if(c.key==digest(data))sh::focus=c.path;
        auto r=selected();
        CHECK(r.shareable && sh::press(r,-1) && g_doll.want);
        replay(x);
        sh::tick();apply_controls();
        CHECK(g_pe.skin==(v==3?25:29) && g_pe.size==1.10f && g_pe.over.at(12)==.35f);
        CHECK(g_pe.wear.kinds.at(8).front().v==v && g_pe.wear.tattoo_off[0].h==71);
        CHECK(g_pe.variant==x.encode() && g_pe.dirty && g_pe.apply_until<0);
        CHECK(g_cc_note.find("Partial")!=g_cc_note.npos && copy.controls[11].second==.35f);
        CHECK(!fs::exists("world.txt"));
        if(phase=="restart"){
            sh::Draft d;
            g_pe.skin=50+v;CHECK(sh::current(d));
            d.name="Later";CHECK(sh::preserve(d));
            d.wear.kinds[9]={{666,8}};d.controls[55]=.1f;
            CHECK(sh::apply(d).find("2 missing")!=std::string::npos && !g_pe.wear.has(9));
            CHECK(!sh::Draft::decode(data.substr(0,data.size()-1),d));
            CHECK(!sh::Draft::decode(data+"\n",d));
            auto corrupt=data;corrupt[15]^=1;
            CHECK(!sh::Draft::decode(corrupt,d));
            auto bad=x;bad.model=8;CHECK(!sh::Draft::decode(bad.encode(),d));
            g_pe.skin=88;
            failMove=true;CHECK(!sh::guard() && g_pe.dirty && g_pe.skin==88);
            CHECK(!sh::closing() && sh::retry.at(17).skin==88);
            CHECK(sh::closing());failMove=false;
            g_cc.page=P_SAVED;CHECK(sh::press({sh::Retry,0,""},-1) && sh::retry.empty());
            CHECK(sh::guard() && sh::identical(f,data));
        }
    }
    depart();
    if(phase=="restart"){

  for(auto who:{"lucia","jason"}){
    ix::Head h;h.kind="saved";h.who=who;h.name="Fixture";
    std::vector<std::string> rows={"size 1.1","skin 25","skinzone 1 -2 3",
    "finish1 105 100 100 100 100 100 100 100 100 100 3 0 0 0 0",
    "copyfrom hair 0000000000000015 Adult", "walkstyle 1 00000001 00000000 0000000000000015 @00000001 Adult",
    "full_look 0000000000000015",std::string("bodypreset ")+(h.who=="lucia"?"d058819f":"072b3ff4")+" 0000000000000015 0000000000000000 0000000000000016"};
    ix::File f;
    assert(ix::parse(ix::write(h,rows),f,[](auto){return true;}));
    printf("%s rows=%zu dropped=%d exporter=%s\n",who,f.body.size(),f.dropped,f.dropped?"REFUSED":"PASS");
    CHECK(!f.dropped && f.body==rows);
    for(auto bad:{"skinzone 101 0 0","finish1 1","copyfrom arms 0000000000000015 X","full_look 0","walkstyle -1 0 0 0","bodypreset 0 0 0 0"})
        CHECK(!ix::parse(ix::write(h,{bad}),f,[](auto){return true;}));
  }

        // Reproduce rc.2 sharing.py. Build the applied-person rows without applying a world edit.
        sh::importBytes("modmee character 1\nkind saved\nwho wrong\n---\nsize 1\n","bad.txt");
        CHECK(g_cc_note.find("target")!=std::string::npos);
        auto base=sample(3);
        ix::Head old; old.kind="person";old.model=21;old.name="adult";old.sex="male";
        std::vector<std::string> body{"model 15","label ","size 1.1000","variant 1"};
        auto frozen=base.encode();
        for(size_t p=0;p<frozen.size();){
            auto end=frozen.find('\n',p);
            body.push_back("nv "+frozen.substr(p,end-p));p=end+1;
        }
        body.push_back("skin 25");body.push_back("ctl 00000001 0.5000");
        auto bytes=ix::write(old,body);
        ix::File generic;
        CHECK(ix::parse(bytes,generic,[](uint32_t){return true;}) && generic.dropped==38);
        sh::importBytes(bytes,"rc2.txt");auto chosen=selected();CHECK(sh::press(chosen,-1));
        replay(base);sh::tick();
        CHECK(g_pe.variant==frozen && g_pe.skin==25 && g_pe.size==1.10f && g_pe.over.at(1)==.5f);
        CHECK(!fs::exists("world.txt"));
        puts("PASS rc.2 person .txt generic reader dropped 38 rows. Recovered all snapshot rows, tint 25, size 1.10 and slider, without Apply to all");
        depart();
        sh::history=true;sh::scan();
        bool restored=false;
        for(auto c:sh::cards){
            std::string b;sh::Draft d;
            CHECK(sh::dataFor(c,b) && sh::Draft::decode(b,d));
            if(d.name=="Later" && d.skin==53){sh::restore(c,b);restored=true;break;}
        }
        CHECK(restored && !g_pe.on);
        auto r=selected();CHECK(sh::press(r,-1));replay(sample(3));sh::tick();CHECK(g_pe.skin==53);
        depart();
        sh::importBytes(sample(4).encode(),"legacy.mmnpc");r=selected();CHECK(sh::press(r,-1));replay(sample(4));sh::tick();CHECK(g_pe.variant==sample(4).encode());
        depart();
        ix::Head h;h.kind="person";h.model=21;h.name="NPC";
        sh::importBytes(ix::write(h,{"model 15","size 1.1","skin 19"}),"old.txt");
        CHECK(!g_pe.on && !legacyLoaded);r=selected();CHECK(sh::press(r,-1));
        g_pe.on=g_pe.base_ok=true;g_pe.session=19;g_pe.model=21;sh::tick();
        CHECK(legacyLoaded==1);depart();
        source=sample(5);g_pe.on=g_pe.base_ok=g_pe.dirty=true;g_pe.label="World";g_pe.session=17;
        g_pe.own=1;g_pe.base=source.controls;g_pe.model=21;g_pe.skin=14;
        CHECK(sh::press({sh::SaveNPC,17,""},-1));g_slot_edit={};r=selected();CHECK(sh::press(r,102));
        sh::Draft d;std::string b;CHECK(sh::read(clip,b)&&sh::Draft::decode(b,d)&&d.skin==14&&d.base.outfit==source.outfit);
        CHECK(sh::writeNew("B/collision.0.pending","interrupted"));
        CHECK(sh::writeNew("B/collision","OK")&&!sh::writeNew("B/collision","bad"));
        CHECK(sh::identical("B/collision","OK")&&sh::identical("B/collision.0.pending","interrupted"));
        CHECK(!fs::exists("world.txt"));
        puts("PASS edited recovery, legacy mmnpc + person routing, ordinary world draft, missing items, failed move and abandoned stage");
        // Recovery copies: a story backup restored into the place of a removed character does not keep that one's portrait
        depart();
        g_su_thumb_dir=L"thumbs/";
        auto profile=[](const char* name,const char* look,const char* size){
            return std::string("# name ")+name+"\n"+modmee::Document::header+"\nlook "+look+"\nsize "+size+"\n"+
                   modmee::Document::trailer+"\n";
        };
        const auto removed=profile("Removed","cs_a","1.0500"),kept=profile("Kept","g_b","0.9500");
        CHECK(sh::writeNew(sh::slot(PERSCHAR_LUCIA,2),kept) && sh::backup(sh::slot(PERSCHAR_LUCIA,2),PERSCHAR_LUCIA));
        fs::remove(sh::slot(PERSCHAR_LUCIA,2));
        CHECK(sh::writeNew(sh::slot(PERSCHAR_LUCIA,1),removed) && sh::backup(sh::slot(PERSCHAR_LUCIA,1),PERSCHAR_LUCIA));
        const uint32_t place=tb_slot_key(false,1),others[]={tb_slot_key(false,3),tb_slot_key(true,1)};
        fs::create_directories(wide(tb_dir(SU_TB_PORTRAIT).c_str()));
        for(auto k:{place,others[0],others[1]})std::ofstream(wide(tb_path(SU_TB_PORTRAIT,k).c_str()))<<"face "<<k;
        CHECK(tb_have(SU_TB_PORTRAIT,place)==1 && tb_have(SU_TB_PORTRAIT,others[0])==1);
        fs::create_directories(sh::home()/"removed");
        fs::rename(sh::slot(PERSCHAR_LUCIA,1),sh::home()/"removed"/sh::slot(PERSCHAR_LUCIA,1).filename());
        sh::history=true;sh::scan();
        int stories=0;
        for(auto c:sh::cards){
            std::string b;
            if(!c.who)continue;
            ++stories;
            CHECK(sh::dataFor(c,b));
            if(b==kept)sh::restore(c,b);
        }
        CHECK(stories==2 && sh::identical(sh::slot(PERSCHAR_LUCIA,1),kept) && !sh::history);
        CHECK(g_cc_note.find("Lucia slot 1")!=std::string::npos);
        CHECK(!fs::exists(wide(tb_path(SU_TB_PORTRAIT,place).c_str())) && tb_have(SU_TB_PORTRAIT,place)==2);
        for(auto k:others)CHECK(fs::exists(wide(tb_path(SU_TB_PORTRAIT,k).c_str())) && tb_have(SU_TB_PORTRAIT,k)==1);
        g_su_thumb_dir.clear();
        puts("PASS story recovery copy restored to a removed character's place without that one's portrait, other portraits kept");
    }
    printf("PASS %s: %d checks for same-model variants 3/7; no world file\n",argv[1],checks);
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'sharing'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-fno-sanitize-recover=all',
                    '-I',src,'-x','c++','-','-o',exe],input=code,text=True,check=True)
    for phase in ('send','receive','restart','world','extensions'):
        subprocess.run([exe,phase],cwd=d,check=True)

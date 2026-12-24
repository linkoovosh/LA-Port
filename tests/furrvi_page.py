"""F5's FurrVI Studio page (furrvi_studio.inc): list, review, try on and keep, on the wardrobe code tests/garment.py builds."""
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import subprocess
import sys

here = Path(__file__).resolve().parent
text = (here / 'garment.py').read_text()
scope = {'__file__': str(here / 'garment.py')}
exec(compile(text[:text.index('\nwith TemporaryDirectory() as d:')], 'garment.py', 'exec'), scope)
code, section, src = scope['code'], scope['section'], scope['src']
code = code[:code.index('// A GTAFits look tried over a one-piece the game put on.')]

code += r"""
#include "garment_studio/gs_export.hpp"
#include "outfitlib.h"
#include "core/gtafits_stars.hpp"
#include <charconv>
#include <set>
// The page as F5 has it: its rows, its search box and the rest of gtafits_ui.inc, without the network and the clipboard.
struct PageRow {std::string text,value,sub;int kind=0,act=0,arg=0,pic=-1;bool on=false,favorite=false;uint64_t transaction=0,favorite_key=0;gtafits::Picture outfitPhoto;};
struct PageView {int fitsList=0;std::string keys;std::vector<PageRow> rows;};
struct {bool open=true,cmp=false;int page=0,sel=1,top=0;std::string search;} page_cc;
#define CcRow PageRow
#define CcView PageView
#define g_cc page_cc
constexpr int PAGE_SEARCH=77;
#define A_SEARCH PAGE_SEARCH
void cc_row(CcView& v,int kind,const std::string& text,int act=0,int arg=0,const std::string& value={},bool on=false){
    PageRow r;r.text=text;r.value=value;r.kind=kind;r.act=act;r.arg=arg;r.on=on;v.rows.push_back(r);
}
std::filesystem::path g_dir;
bool g_wd_refresh=false;
std::vector<Item> asked;
void wd_refresh_equipped(const std::vector<Item>& v){for(auto i:v)asked.push_back(i),g_wd_refresh=true;}
constexpr uint32_t gone=0x0badf00d,eyes=0x0badeeee;  // not in this game; in the game, but no kind of the wardrobe
uint32_t page_slot(uint32_t h){return h==gone?0:wd_slot(h);}
#define wd_slot page_slot
std::set<uint32_t> hidden;
bool page_hidden(uint32_t h){return hidden.count(h)!=0;}
#define wd_hidden_fit page_hidden
struct {WearSet set;int sex=0,n=0;std::string label;bool full=false;olib::Origin origin=olib::Origin::Unsaid;} kept;
int su_outfit_write_new(const WearSet& o,int sex,const std::string& label,olib::Origin origin=olib::Origin::Unsaid){
    if(kept.full){g_cc_note="All places are taken.";return 0;}
    kept.set=o;kept.sex=sex;kept.label=label;kept.origin=origin;return ++kept.n+60;
}
// A small file of the page's own goes through Windows' calls (snapshot_files.inc).
int saves=0;bool disk_full=false,locked=false;
FILE* _wfopen(const char* p,const wchar_t* mode){return fopen(p,*mode==L'r'?"rb":disk_full?"":"wb");}
constexpr int MOVEFILE_WRITE_THROUGH=8,MOVEFILE_REPLACE_EXISTING=1;
bool MoveFileExW(const char* a,const char* b,int flags){++saves;assert(flags==9);return !locked && !std::rename(a,b);}
bool DeleteFileW(const char* p){return !std::remove(p);}
""" + section('snapshot_files.inc','bool publish_file(','bool save_snapshot(') + section('creator.inc','std::string cc_flags(int n, int on)\n{','#include "wardrobe_favorites.inc"') + r"""
namespace gtafits {
std::vector<Job> jobs;   // what the page asked of the site
int cancels=0;
bool start(Job j){jobs.push_back(std::move(j));return true;}
void cancel(){++cancels;}
bool poll(Result&){return false;}
}
namespace gf {
constexpr int Open=18320,Filter=18321,Page=18322,Select=18323,Paste=18324,Refresh=18325,Back=18326,Toggle=18327,Try=18328,Close=18329,Star=18330,Save=18331;
""" + section('gtafits_ui.inc', 'void jump(', 'std::string clipboard(') + r"""
std::string clipboard(){return {};}
std::vector<std::string> imported;  // what the page handed to the importer (furrvi_workshop.inc; tests/furrvi_import.py has the rest)
std::string studioImport(const mgs::studio::Project* p){imported.push_back(p?p->name+"|"+p->model.filename().string():"choose");close();return p?"Reading it.":"Choose a file.";}
// Saving Modmee's own imports as files: what the page asks for (furrvi_workshop.inc; tests/furrvi_import.py has the rest).
std::vector<std::string> folders{"Downloads","Documents","Desktop"},sent;
int saving=-1,stopped=0;
std::vector<std::string> studioPlaces(){return folders;}
std::string studioExport(const std::string& name,const std::string& what,const std::string& id,const std::string& place){sent.push_back(name+"|"+what+"|"+id+"|"+place);saving=40;return "Saving "+name+"...";}
int studioExporting(std::string& name){name="Stage shirt";return saving;}
void studioExportStop(){++stopped;saving=-1;}
#include "furrvi_studio.inc"
""" + section('gtafits_ui.inc', 'bool rows(CcView& v)', None) + r"""
using namespace gf;
PageView v;
void build(){v={};gf::rows(v);}
int find(int act,int arg=-1){for(size_t i=0;i<v.rows.size();++i)if(v.rows[i].act==act&&(arg<0||v.rows[i].arg==arg))return int(i);return -1;}
bool says(const std::string& s){return std::any_of(v.rows.begin(),v.rows.end(),[&](auto& r){return (r.text+"\n"+r.value).find(s)!=std::string::npos;});}
bool click(int act,int arg=-1,int chip=-1){
    build();const int i=find(act,arg);if(i<0)return false;
    const auto r=v.rows[size_t(i)];gf::press(r,chip);build();return true;
}
int checks=0;
#define CHECK(x) do{++checks;if(!(x)){printf("FAIL line %d %s\nnote: %s\n",__LINE__,#x,g_cc_note.c_str());for(auto& r:v.rows)printf("  %d %s | %s\n",r.kind,r.text.c_str(),r.value.c_str());return 1;}}while(0)
std::string hx(uint32_t h){char b[12];snprintf(b,sizeof b,"%08x",h);return b;}
std::string on(uint32_t h,uint32_t var=WD_BASE){return hx(h)+":"+hx(var);}
void write(const std::string& s){std::ofstream(furrvi::config()/"studio/looks/looks.txt",std::ios::binary)<<s;}
void reopen(){if(ui.open)gf::close();PageRow r;r.act=Open;r.arg=1;gf::press(r,-1);build();}
int run(){
    using namespace std;
    g_wd_slots_done=true;simulateSlot=true;g_stack_clothes=false;
    g_wd_kits.resize(size(wd::PIECES));
    for(size_t i=0;i<g_wd_kits.size();++i)g_wd_kits[i].items={wd::PIECES[i].h};
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;g_pe.on=g_wear_cross=g_subj.cross=false;
    g_subj.on=true;g_subj.real_who=g_cc_who;g_subj.ptr=123;page_cc.page=P_WD-3;
    auto piece=[](int k,int s=0,int nr=0){  // s: 1 only a man can wear it, 2 only a woman
        for(const auto& p:wd::PIECES)
            if(p.cat==k && p.name && (s?p.sex==s:p.sex!=1) && wd_kind_of(p.h)==k && wd_slot(p.h)==p.h && !nr--)return Item{p.h,WD_BASE};
        return Item{};
    };
    const Item tee=piece(0),shirt=piece(1),jacket=piece(4),jeans=piece(10),jeans2=piece(10,0,3),shoes=piece(15),hat=piece(17),dress=piece(8),his=piece(0,1);
    CHECK(tee.h && shirt.h && jacket.h && jeans.h && jeans2.h && shoes.h && hat.h && dress.h && his.h);
    const string head="furrvi-looks\t1\n",lucia="who\te472b687\tLucia\n",jason="who\tae2449ef\tJason\n";

    // Nothing of FurrVI on the PC: the Clothes page has no row for it.
    CHECK(!furrvi::files(g_dir,true).there);
    filesystem::create_directories(g_dir/"Custom Characters");
    CHECK(!furrvi::files(g_dir,true).there);  // an empty folder of VicePeds' is nothing to show
    filesystem::create_directories(furrvi::config()/"studio/looks");
    CHECK(furrvi::files(g_dir,true).there && furrvi::files(g_dir).studio && !furrvi::files(g_dir).saved && furrvi::files(g_dir).workshop.empty() && furrvi::files(g_dir).characters.empty());
    reopen();CHECK(says("Saved looks|Projects|Export") && says("No looks saved in FurrVI Studio yet") && !studio::st.work);
    CHECK(click(Filter,1,1) && studio::st.work && says("does not know where your Workshop projects are") && says("Choose a file...") && find(Select)<0);
    CHECK(click(Paste,2) && imported==vector<string>{"choose"} && !ui.open && g_cc_note=="Choose a file.");
    imported.clear();

    write(head+"look\ta\nname\tNight out\n"+lucia+"whole\t"+on(jacket.h)+","+on(jeans.h,0x00abcdef)+","+on(shoes.h)+"\nkeep\t"+hx(jacket.h)+"\nend\n"
          "look\tb\nname\tHis\n"+jason+"on\t"+on(his.h)+"\nend\n"
          "look\tc\nname\tMissing one\n"+lucia+"on\t"+on(jacket.h)+","+on(gone)+","+on(his.h)+","+on(0xffffffffu)+"\nwhole\t"+on(jacket.h)+","+on(gone)+","+on(eyes)+"\ncalled\t"+hx(gone)+"\tVarsity jacket\nneeds\tx\tVarsity jacket\nend\n"
          "look\td\nname\tHero look\nwho\t12345678\tHero\ncustombody\thero.character\non\t"+on(jacket.h)+"\nend\n"
          "look\te\nname\tMandy's\nwho\td7c0cdff\tMandy\non\t"+on(jacket.h)+"\ncalled\t"+hx(jacket.h)+"\tRed jacket\nend\n"
          "look\tf\nname\tHair kept\n"+lucia+"on\t"+on(jeans.h)+","+on(hat.h)+"\nown\t"+hx(hat.h)+"\nend\n"
          "look\tbroken\nname\tBroken\n"+lucia+"on\tnothing\nend\n");
    CHECK(furrvi::files(g_dir,true).there);
    reopen();
    CHECK(ui.open && ui.studio && ui.detail.empty() && says("FurrVI Studio   /   Saved looks"));
    CHECK(says("3 looks") && says("Night out") && says("Missing one") && says("Hair kept") && !says("His") && !says("Hero look") && says("1 look in the file is damaged"));
    CHECK(click(Filter,0,1) && says("6 looks") && says("His") && says("Custom Body   /   Review") && says("Mandy   /   Review"));
    page_cc.search="NIGHT";build();CHECK(says("1 look") && !says("His"));
    page_cc.search="nowhere";build();CHECK(says("0 matches"));
    page_cc.search.clear();build();CHECK(says("6 looks"));
    const auto stale=v.rows[size_t(find(Select,0))];
    CHECK(click(Filter,0,0) && says("3 looks"));
    gf::press(stale,-1);CHECK(ui.detail.empty() && studio::st.look==-1);  // a row of the page before

    // A whole look: its three pieces go on, and what it does not have comes off.
    const Item own{0xfeed0001,7};
    defaults={};g_wear={};g_wd_seen={own,tee,jeans2,hat};
    const auto before=g_wear;
    CHECK(click(Select,0) && ui.detail=="studio" && says("Lucia   /   Night out") && studio::count()==3 && says("Try on selected") && says("does not have come off"));
    CHECK(v.rows[size_t(find(Try))].sub=="FurrVI Studio look" && v.fitsList<0);
    CHECK(click(Try));
    auto now=wd_merge(g_wd_seen,g_wear);
    CHECK(contains(now,jacket.h) && contains(now,jeans.h) && contains(now,shoes.h) && contains(now,own.h));
    CHECK(!contains(now,tee.h) && !contains(now,jeans2.h) && !contains(now,hat.h) && g_wear.kinds.at(17).empty() && g_wear.kinds.at(0).empty());
    CHECK(g_wear.kinds.at(10)==vector<Item>({{jeans.h,0x00abcdef}}));  // the colour the Studio wrote down
    CHECK(g_cc_note.find("Trying 3 pieces of Night out.")==0 && g_cc_note.find("Not on")==string::npos);
    const auto worn=g_wear;
    CHECK(click(Try) && g_wear.kinds==worn.kinds && g_cc_note.find("Already selected.")==0);
    // Kept as an outfit of Modmee's own.
    CHECK(click(Paste) && kept.n==1 && kept.sex==1 && kept.label=="Night out" && kept.set.kinds.at(4)==vector<Item>{jacket} && kept.set.kinds.at(17).empty());
    CHECK(g_cc_note.find("Saved as outfit 61: Night out.")==0);
    kept.full=true;CHECK(click(Paste) && kept.n==1 && g_cc_note=="All places are taken.");kept.full=false;
    // Fewer pieces: only those go on.
    g_wear=before;
    CHECK(click(Toggle,0) && studio::count()==2 && click(Try) && !g_wear.kinds.count(4));
    CHECK(click(Back) && ui.detail.empty() && says("Night out"));

    // A piece of the look that is not selected - unticked, or it did not stay on before - leaves its place as it is worn:
    // only what the look does not have comes off.
    {
        const Item boots=piece(15,0,1);
        CHECK(boots.h && boots.h!=shoes.h);
        const int kept_n=kept.n;
        g_wear={};g_wd_seen={own,tee,boots,jeans2,hat};
        CHECK(click(Select,0) && studio::count()==3);
        for(size_t i=0;i<studio::st.rows.size();++i)if(studio::st.rows[i].put.h==shoes.h || studio::st.rows[i].put.h==jeans.h)CHECK(click(Toggle,int(i)));
        CHECK(studio::count()==1 && click(Try));
        now=wd_merge(g_wd_seen,g_wear);
        CHECK(contains(now,jacket.h) && contains(now,boots.h) && contains(now,jeans2.h) && !contains(now,hat.h));
        CHECK(!g_wear.kinds.count(15) && !g_wear.kinds.count(10) && g_wear.kinds.at(17).empty());
        CHECK(click(Paste) && kept.set.kinds.at(4)==vector<Item>{jacket} && !kept.set.kinds.count(15) && !kept.set.kinds.count(10) && kept.set.kinds.at(17).empty());
        kept.n=kept_n;
        CHECK(click(Back));
        hidden={shoes.h};
        g_wear={};g_wd_seen={own,boots};
        CHECK(click(Select,0) && studio::count()==2 && says("did not stay on last time") && click(Try));
        now=wd_merge(g_wd_seen,g_wear);
        CHECK(contains(now,boots.h) && !g_wear.kinds.count(15));
        hidden.clear();
        CHECK(click(Back));
    }

    // A look with pieces this game does not have: each is named with the reason, and nothing else is taken off for it.
    g_wear={};g_wd_seen={own,tee,jeans2,hat};
    CHECK(click(Select,2) && studio::count()==1 && says("Varsity jacket  /  Cannot go on: the game does not know it here"));
    CHECK(says("made for the other body") && says("a child's piece") && says("the wardrobe has no place for it: Piece 0badeeee.") && says("stays on, because this look is not complete here") && says("Needs the Workshop garment Varsity jacket, installed from FurrVI Studio."));
    CHECK(asked.size()==1 && asked[0].h==gone && g_wd_refresh);
    g_wd_refresh=false;build();build();CHECK(asked.size()==2 && !studio::st.asked);  // read once more, then never again by itself
    g_wd_refresh=false;for(int i=0;i<20;++i)build();CHECK(asked.size()==2);
    CHECK(click(Try));
    now=wd_merge(g_wd_seen,g_wear);
    CHECK(contains(now,jacket.h) && contains(now,hat.h) && contains(now,jeans2.h) && g_wear.kinds.size()==1);
    CHECK(g_cc_note.find("Trying 1 piece of Missing one. Not on: Varsity jacket, ")==0);
    CHECK(click(Paste) && kept.set.kinds.size()==1 && g_cc_note.find("Not in it: Varsity jacket")!=string::npos);
    CHECK(click(Back));

    // A hat the player did not choose in the Studio is listed and stays off.
    g_wear={};g_wd_seen={own,tee};
    CHECK(click(Select,5) && says("Not chosen in the Studio") && studio::count()==1 && click(Try) && !g_wear.kinds.count(17) && g_wear.kinds.at(10)==vector<Item>{jeans});
    CHECK(click(Back));
    // A piece that fell off before is offered, not selected.
    hidden={jeans.h};
    CHECK(click(Select,5) && studio::count()==0 && says("did not stay on last time") && says("No pieces selected.") && find(Try)<0);
    hidden.clear();
    CHECK(click(Back));

    // Looks for somebody else are shown, never put on.
    CHECK(click(Filter,0,1));
    for(auto [n,why]:{pair{1,"made for Jason. Switch to Jason"},pair{3,"belongs to the Custom Body hero.character"},pair{4,"for Mandy, not for Jason or Lucia"}}){
        const auto was=g_wear.kinds;
        CHECK(click(Select,n) && says(why) && find(Try)<0 && find(Paste)<0 && find(Toggle)<0);
        PageRow r;r.act=Try;r.transaction=revision;gf::press(r,-1);CHECK(g_wear.kinds==was && g_cc_note=="Character or preview changed. Review again.");
        r.act=Paste;gf::press(r,-1);CHECK(kept.n==2);
        CHECK(click(Back));
    }
    CHECK(says("Mandy's"));
    // The other character is played: his looks, and a Lucia look that is open cannot go on any more.
    CHECK(click(Filter,0,0) && click(Select,0) && find(Try)>=0);
    sex=2;g_cc_who=g_who_played=PERSCHAR_JASON;g_wear={};
    const auto open=v.rows[size_t(find(Try))];
    gf::press(open,-1);CHECK(g_wear.kinds.empty());
    build();CHECK(says("Switch to Lucia") && find(Try)<0);
    CHECK(click(Back) && says("1 look") && says("His"));
    g_wd_seen={own};
    CHECK(click(Select,1) && click(Try) && g_wear.kinds.at(0)==vector<Item>{his});
    // Rows with numbers from elsewhere do nothing.
    for(int act=Open;act<=Close;++act)for(int arg:{-5,-1,7,99999})if(act!=Try&&act!=Paste&&act!=Close&&act!=Refresh&&act!=Back){
        PageRow r;r.act=act;r.arg=arg;r.transaction=revision;gf::press(r,-1);build();CHECK(ui.open);
    }
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;

    // Two pieces the wardrobe does not wear together: a dress over jeans and a shirt.
    g_wear={};g_wd_seen={own,tee,jeans2};
    write(head+"look\ta\nname\tClash\n"+lucia+"on\t"+on(dress.h)+","+on(jeans.h)+"\nend\n");
    reopen();CHECK(click(Select,0) && studio::count()==2 && click(Try));
    now=wd_merge(g_wd_seen,g_wear);
    {
        int n=0;size_t inSet=0;
        for(auto i:{dress,jeans})n+=contains(now,i.h);
        for(auto& [k,row]:g_wear.kinds)for(auto i:row)inSet+=i.h==dress.h||i.h==jeans.h;
        CHECK(n>=1 && inSet==size_t(n) && (n==2)==(g_cc_note.find("Not on")==string::npos));
        CHECK(wd_satisfied(now,g_wear));
    }

    // A hat the Studio noted but the player did not choose there: not put on, and the hat worn now stays.
    {
        const Item hat2=piece(17,0,1);
        CHECK(hat2.h && hat2.h!=hat.h);
        g_wear={};g_wd_seen={own,hat2};
        write(head+"look\ta\nname\tOwn hat\n"+lucia+"whole\t"+on(jacket.h)+","+on(hat.h)+"\nown\t"+hx(hat.h)+"\nend\n");
        reopen();CHECK(click(Select,0) && says("Not chosen in the Studio") && studio::count()==1 && click(Try));
        now=wd_merge(g_wd_seen,g_wear);
        CHECK(contains(now,jacket.h) && contains(now,hat2.h) && !contains(now,hat.h) && !g_wear.kinds.count(17));
        CHECK(click(Back));
    }
    // Two pieces of one kind that is worn one at a time: one of them stays selected, the other can be picked instead.
    const Item tee2=piece(0,0,1),shoes2=piece(15,0,1);
    CHECK(tee2.h && tee2.h!=tee.h && shoes2.h && shoes2.h!=shoes.h && !wd_stack(0) && !wd_stack(15));
    g_wear={};g_wd_seen={own};
    write(head+"look\ta\nname\tTwo tees\n"+lucia+"whole\t"+on(tee.h)+","+on(tee2.h)+","+on(shoes.h)+","+on(jacket.h)+"\non\t"+on(shoes2.h)+"\nend\n");
    reopen();CHECK(click(Select,0) && studio::st.rows.size()==5 && studio::count()==3 && says("Off, only one of this kind can be on"));
    CHECK(click(Try) && g_wear.kinds.at(0).size()==1 && g_wear.kinds.at(15)==vector<Item>{shoes2} && g_wear.kinds.at(4)==vector<Item>{jacket});
    CHECK(g_cc_note.find("Trying 3 pieces of Two tees.")==0);
    for(size_t i=0;i<studio::st.rows.size();++i)if(studio::st.rows[i].put.h==shoes.h)CHECK(click(Toggle,int(i)));
    CHECK(studio::count()==3 && click(Try) && g_wear.kinds.at(15)==vector<Item>{shoes});
    g_wd_extra_done=!g_wd_extra_done;build();g_wd_extra_done=!g_wd_extra_done;build();  // matched again: the player's choice stays
    CHECK(studio::count()==3 && click(Try) && g_wear.kinds.at(15)==vector<Item>{shoes});

    // Garments the F4 menu has as installed.
    filesystem::create_directories(g_dir/"viper-trainer");
    ofstream(g_dir/"viper-trainer/studio_garments.txt")<<"Boots|lucia|a\n";
    write(head+"look\ta\nname\tGarments\n"+lucia+"needs\tx\tBoots\nneeds\ty\tGloves\nprinted\t1\non\t"+on(jacket.h)+"\nend\n");
    reopen();CHECK(click(Select,0) && says("garment Boots. It is installed.") && says("garment Gloves. It is not installed") && says("Has a picture on a garment"));

    // Files that are not a list of looks this Modmee can read: one plain line, no rows, no crash.
    write("furrvi-looks\t2\nlook\ta\nname\tA\nend\n");reopen();CHECK(says("from a newer FurrVI Studio") && find(Select)<0);
    write("PK\x03\x04");reopen();CHECK(says("not a list of FurrVI Studio looks") && find(Select)<0);
    write(string(furrvi::kMaxBytes+10,'x'));reopen();CHECK(says("too large to be FurrVI Studio's"));
    write(head);reopen();CHECK(says("No looks saved in FurrVI Studio yet"));
    string many=head;
    for(int i=0;i<620;++i)many+="look\t"+to_string(i)+"\nname\tLook "+to_string(i)+"\n"+lucia+"on\t"+on(jacket.h)+"\nend\n";
    write(many);CHECK(click(Refresh) && says("500 looks   /   Page 1 of 25") && says("Only the first 500 looks") && v.rows.size()<40);
    CHECK(click(Page,1) && says("Look 20") && !says("Look 19") && click(Select,25) && says("Look 25") && click(Back) && says("Look 20"));
    // The page's other half: the Workshop beside the project the F4 menu wears, and VicePeds characters (made by tests/_furrvi_fixtures.py).
    CHECK(click(Filter,1,1) && says("does not know where your Workshop projects are"));
    filesystem::create_directories(furrvi::config()/"studio/body");
    ofstream(furrvi::config()/"studio/body/active.txt")<<(g_dir.parent_path()/"Workshop/Ada").string()<<"\r\nsecond line\r\n";
    filesystem::copy(g_dir.parent_path()/"Characters",g_dir/"Custom Characters",filesystem::copy_options::recursive|filesystem::copy_options::overwrite_existing);
    CHECK(click(Refresh) && g_cc_note=="Projects read again." && studio::st.work && furrvi::files(g_dir).workshop==g_dir.parent_path()/"Workshop");
    for(int i=0;i<4;++i)build();
    CHECK(says("6 projects") && says("Neon Ada") && says("Body for Lucia   /   Open in the importer") && says("Red Stage Shirt") && says("Garment for Lucia   /   Open in the importer"));
    CHECK(says("Not built yet") && says("newer FurrVI Studio (version 7)") && says("Custom Body for Lucia   /   Open in the importer"));
    CHECK(!says("/tmp") && !says("Look 20") && find(Try)<0);
    {
        const auto was=g_wear.kinds;const int n=kept.n;
        PageRow r;r.transaction=revision;r.act=Try;gf::press(r,-1);r.act=Paste;gf::press(r,-1);r.act=Toggle;r.arg=0;gf::press(r,-1);r.act=Select;r.arg=0;gf::press(r,-1);
        for(size_t i=0;i<studio::st.found.size();++i)if(!studio::st.found[i].is.ok()){r.arg=studio::kProject+int(i);gf::press(r,-1);}
        r.arg=studio::kProject+99;gf::press(r,-1);
        CHECK(g_wear.kinds==was && kept.n==n && imported.empty() && ui.open && studio::st.look==-1);  // nothing of the looks page, no broken project
    }
    for(size_t i=0;i<studio::st.found.size();++i)if(studio::st.found[i].is.ok()){
        const auto name=studio::st.found[i].is.name;
        CHECK(click(Select,studio::kProject+int(i)) && !ui.open && imported.size()==1 && imported[0].find(name+"|")==0 && g_cc_note=="Reading it.");
        imported.clear();reopen();CHECK(!studio::st.work && click(Filter,1,1));
        for(int k=0;k<4;++k)build();
    }
    // The page's third part: what the player imported into Modmee, saved as a file the Studio opens.
    CHECK(click(Filter,1,2) && studio::st.out && !studio::st.work && says("FurrVI Studio   /   Export") && says("Nothing to save yet.") && find(Select)<0 && find(Paste)<0 && !says("Neon Ada") && !says("Look 20"));
    auto garment=[&](int who,const string& name,const char* credit=""){  // as the importer saves one
        mgs::Fitted f;
        f.sex=who;f.pos={{0,0,1},{.1f,0,1},{0,0,1.1f}};f.nrm.assign(3,{0,1,0});f.uv.resize(3);f.region.resize(3);f.weld={0,1,2};
        f.joint.resize(3);f.weight.assign(3,{1,0,0,0});f.idx={0,1,2};f.colours=f.auto_colours={{200,30,30}};f.region_area={1};
        mgs::Plan plan;
        plan.sex=who;plan.label=name;plan.credit=credit;plan.source=g_dir/"shirt.glb";plan.source_sha256=string(64,'0');plan.parts={0};
        const auto from=g_dir.parent_path()/"made";
        filesystem::create_directories(from);
        mgs::write_file_atomic(from/"fit.mgf",mgs::mgf_write(f));
        return mgs::lib::save(g_dir,plan,from,nullopt);
    };
    auto slot=[&](int n,const string& name,bool finished=true){
        const auto at=g_dir/"modmee_characters"/to_string(n);
        filesystem::create_directories(finished?at/"kits":at);
        ofstream(at/"custom.txt")<<name<<"\n";
        return at;
    };
    const auto his2=garment(1,"His tee"),hers=garment(2,"Stage shirt","Somebody (CC BY 4.0)"),cut=garment(2,"Cut short");
    ofstream(cut.dir/"fit.mgf",ios::binary|ios::trunc)<<"MGF1";
    slot(0,"Ada");slot(3,"Half done",false);
    ofstream(slot(5,"On its way out")/"remove-pending.txt")<<"x";
    CHECK(click(Refresh) && studio::st.out && g_cc_note=="Imports read again." && says("3 imports") && !says("Cut short") && !says("Half done") && !says("On its way out"));
    // The edited character's garments first, then the other's, then the characters.
    CHECK(studio::st.own.size()==3 && v.rows[size_t(find(Select,studio::kOwn))].text=="Stage shirt" && says("Top for Lucia   /   Save as a file") && v.rows[size_t(find(Select,studio::kOwn+1))].text=="His tee" && says("Top for Jason   /   Save as a file") && v.rows[size_t(find(Select,studio::kOwn+2))].text=="Ada" && says("Character   /   Save as a file"));
    CHECK(says("Save to\x1f" "Downloads|Documents|Desktop") && v.rows[size_t(find(Filter,2))].value=="010");  // Documents, until the player says otherwise
    CHECK(click(Select,studio::kOwn) && sent==vector<string>{"Stage shirt|--garment|lucia/"+hers.id+"|Documents"} && ui.open && g_cc_note=="Saving Stage shirt...");
    CHECK(says("Saving Stage shirt... 40 %") && says("Stop") && click(Paste,3) && stopped==1 && !says("40 %") && find(Paste)<0);
    CHECK(click(Filter,2,2) && click(Select,studio::kOwn+1) && sent.back()=="His tee|--garment|jason/"+his2.id+"|Desktop");
    CHECK(click(Filter,2) && click(Select,studio::kOwn+2) && sent.back()=="Ada|--character|0|Downloads" && sent.size()==3);  // (Enter: the next folder)
    CHECK(click(Paste,3));
    {   // Numbers from elsewhere, and what only the other parts do: nothing.
        const auto was=g_wear.kinds;const int n=kept.n;const size_t reviewed=studio::st.look;
        for(int act:{Select,Toggle,Try,Paste,Page})for(int arg:{-5,-1,0,1,7,studio::kProject,studio::kOwn-1,studio::kOwn+3,99999999}){
            PageRow r;r.act=act;r.arg=arg;r.transaction=revision;gf::press(r,-1);build();
            CHECK(ui.open && sent.size()==3 && imported.empty() && g_wear.kinds==was && kept.n==n && studio::st.out && size_t(studio::st.look)==reviewed);
        }
        PageRow r;r.act=Filter;r.arg=0;r.transaction=revision;gf::press(r,1);build();CHECK(studio::st.out);
        r.arg=2;r.transaction=revision;gf::press(r,99);build();CHECK(studio::st.place==2);
    }
    // Windows names no such folder: said, and nothing can be sent.
    folders.clear();CHECK(click(Refresh) && says("there is no place to save to") && find(Filter,2)<0 && click(Select,studio::kOwn) && sent.size()==3);
    folders={"Desktop"};CHECK(click(Refresh) && v.rows[size_t(find(Filter,2))].value=="1" && click(Select,studio::kOwn) && sent.back()=="Stage shirt|--garment|lucia/"+hers.id+"|Desktop");
    CHECK(click(Paste,3));folders={"Downloads","Documents","Desktop"};
    slot(6,"\xe5\x90\x8d");CHECK(click(Refresh) && says("Character 7"));  // a name without a letter F5 can draw
    filesystem::remove_all(g_dir/"modmee_characters/6");
    // Many of them: pages. The other character is edited: his come first.
    for(int i=0;i<44;++i)garment(2,"Top "+to_string(i));
    CHECK(click(Refresh) && says("47 imports   /   Page 1 of 3") && v.rows.size()<32 && click(Page,1) && says("Page 2 of 3") && click(Page,2) && says("Page 3 of 3") && says("His tee") && says("Ada"));
    sex=2;g_cc_who=g_who_played=PERSCHAR_JASON;
    CHECK(click(Filter,1,2) && says("Page 1 of 3") && v.rows[size_t(find(Select,studio::kOwn))].text=="His tee");
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;
    // A key instead of a click goes round all three parts.
    CHECK(click(Filter,1) && !studio::st.out && !studio::st.work && says("Saved looks") && click(Filter,1) && studio::st.work && click(Filter,1) && studio::st.out && click(Filter,1,1) && studio::st.work);
    reopen();CHECK(!studio::st.out && click(Filter,1,1) && studio::st.work);  // opened again: the looks
    // Many projects: pages, and only a few are read per frame.
    for(int i=0;i<45;++i)filesystem::copy(g_dir.parent_path()/"Workshop/Unbuilt",g_dir.parent_path()/"Workshop"/("P"+to_string(100+i)),filesystem::copy_options::recursive);
    CHECK(click(Refresh) && says("51 projects   /   Page 1 of 3") && says("Reading..."));
    CHECK(click(Page,1) && says("Page 2 of 3") && click(Page,2) && says("Page 3 of 3") && v.rows.size()<30);
    // Another Workshop folder from modmee.ini; one that is not there; the switch that turns all of it off.
    ofstream(g_dir/"modmee.ini")<<"furrvi_workshop="<<(g_dir.parent_path()/"Characters").string()<<"\n";
    CHECK(click(Refresh) && furrvi::files(g_dir).workshop.filename()=="Characters" && says("1 project"));
    ofstream(g_dir/"modmee.ini")<<"furrvi_workshop=\\\\server\\share\n";
    CHECK(click(Refresh) && furrvi::files(g_dir).workshop.empty());
    ofstream(g_dir/"modmee.ini")<<"furrvi_studio=0\n";
    furrvi::files(g_dir,true);CHECK(!furrvi::files(g_dir).there && !furrvi::files(g_dir).studio && furrvi::files(g_dir).looks.empty() && furrvi::files(g_dir).characters.empty());
    filesystem::remove(g_dir/"modmee.ini");
    furrvi::files(g_dir,true);CHECK(furrvi::files(g_dir).there);
    // VicePeds without FurrVI: only its characters, and no word about the Studio.
    filesystem::rename(furrvi::config(),g_dir.parent_path()/"away");
    furrvi::files(g_dir,true);reopen();build();build();
    CHECK(furrvi::files(g_dir).there && !furrvi::files(g_dir).studio && studio::st.work && says("VicePeds   /   Characters") && says("Custom Body for Lucia") && !says("Workshop") && !says("FurrVI Studio") && !says("Saved looks"));
    {PageRow r;r.act=Filter;r.arg=1;r.transaction=revision;gf::press(r,2);build();CHECK(studio::st.work && !studio::st.out && !says("Export"));}
    filesystem::rename(g_dir.parent_path()/"away",furrvi::config());
    reopen();CHECK(!studio::st.work && says("Page 1 of 25"));

    filesystem::remove(furrvi::config()/"studio/looks/looks.txt");
    CHECK(click(Refresh) && says("is not there any more") && find(Select)<0 && g_cc_note.find("not there any more")!=string::npos);
    CHECK(click(Close) && !ui.open && !ui.studio && studio::st.file.looks.empty());
    printf("PASS %d checks on the FurrVI Studio page: lists, review, try on, keep, other characters, missing pieces, newer and foreign files\n",checks);
    return 0;
}
int main(int,char** a){g_dir=a[1];return run();}
"""
with TemporaryDirectory() as d:
    exe, mod, roaming = Path(d) / 'page', Path(d) / 'mods', Path(d) / 'roaming'
    mod.mkdir()
    sys.path.insert(0, str(here))
    import _furrvi_fixtures as made
    shop = Path(d) / 'Workshop'
    made.body_project(shop / 'Ada')
    made.garment_project(shop / 'Shirt')
    made.body_project(shop / 'Next', name='From next year', version=7)
    made.write(shop / 'Unbuilt' / 'project.json', dict(workflow='body', version=1, name='Unbuilt', character='lucia'))
    made.write(shop / 'Broken' / 'project.json', b'{"workflow":')
    made.character(Path(d) / 'Characters' / 'ada.character', source=made.body_glb(), name='Ada of VicePeds')
    subprocess.run(['clang++', '-std=c++20', '-O0', '-g1', '-fsanitize=address,undefined', '-I', src, '-x', 'c++', '-', '-o', exe],
                   input=code.encode(), check=True)
    subprocess.run([exe, mod], check=True, env={**os.environ, 'APPDATA': str(roaming), 'ASAN_OPTIONS': 'detect_leaks=0', 'UBSAN_OPTIONS': 'halt_on_error=1'})

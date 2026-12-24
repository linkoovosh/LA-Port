"""F5's GTAFits page (gtafits_ui.inc): the Starred list and its file, and a review kept as a saved outfit that undresses nobody.

The page runs on the rig of tests/furrvi_page.py. Saved outfits go through the production file and load code (outfitlib.inc, creator.inc).
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import subprocess

here = Path(__file__).resolve().parent
text = (here / 'furrvi_page.py').read_text()
scope = {'__file__': str(here / 'furrvi_page.py')}
exec(compile(text[:text.index('\nwith TemporaryDirectory() as d:')], 'furrvi_page.py', 'exec'), scope)
code, section, src = scope['code'], scope['section'], scope['src']
code = code[:code.rindex('\nint run(){')]


def cut(start, stop):
    global code
    a = code.index(start)
    code = code[:a] + code[code.index(stop, a):]


# The outfit files for real, in place of that rig's stand-in.
cut('struct {WearSet set;int sex=0,n=0;', "// A small file of the page's own")
cut('std::filesystem::path g_dir;\n', 'bool g_wd_refresh=false;')
at = code.index('\n#include "garment_studio/gs_export.hpp"')
code = code[:at] + '''
#include <filesystem>
#include <fstream>
#include <random>
std::filesystem::path g_dir;
#include "outfitlib.h"
''' + section('outfitlib.inc', 'constexpr int A_OUTFIT_PAGE', 'bool su_outfit_kind(int k)') + section(
    'outfitlib.inc', '// The file checked whole first', '// ui3: Copy to a free place') + section(
    'creator.inc', '#include "outfitlib.inc"\n', '// On entry the game can be wearing').replace('#include "outfitlib.inc"\n', '') + section(
    'creator.inc', 'void su_outfit_load(int n)\n{', "// ---- People's outfits (issue #16") + r"""
void editor_open(){g_cc.open=true;g_cc.page=P_WD-3;}  // (Try and Save ask the wardrobe rig's own editor, the rows below the page's)
""" + code[at:]

code += r"""
using modmee::gtafits::Stars;
std::string bytes(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
std::string starFile(){return bytes(g_dir/"modmee_gtafits_stars.txt");}
void setFile(const std::string& s){std::ofstream(g_dir/"modmee_gtafits_stars.txt",std::ios::binary)<<s;}
void restart(){if(ui.open)gf::close();stars={};starsRead=false;gtafits::jobs.clear();PageRow r;r.act=Open;gf::press(r,-1);build();}
// The site's answers.
void feed(std::vector<gtafits::Card> cards){gtafits::Result r;r.cards=std::move(cards);receive(std::move(r));build();}
void page(const std::string& id,const std::string& title,int who,std::vector<gtafits::Tag> tags){
    gtafits::Result r;r.outfit={id,title,who,std::move(tags)};receive(std::move(r));build();
}
gtafits::Picture photo(){auto p=std::make_shared<gtafits::Photo>();p->w=p->h=1;p->pixels={0xff00ff00};return p;}
// The star of a row (creator.inc hands every star to the page first). True: the page took it.
bool star(int act,int arg=-1){
    build();const int i=find(act,arg);if(i<0){printf("no row %d %d\n",act,arg);return false;}
    const auto r=v.rows[size_t(i)];const bool took=gf::star(r);build();return took;
}
bool starred(int act,int arg=-1){build();const int i=find(act,arg);return i>=0 && v.rows[size_t(i)].favorite;}
int cards(){build();return int(std::count_if(v.rows.begin(),v.rows.end(),[](auto& r){return r.act==Select;}));}
size_t shots(){return size_t(std::count_if(ui.cards.begin(),ui.cards.end(),[](auto& c){return !!c.photo;}));}

int starring(){
    using namespace std;
    // Nothing starred: the list says how, without a word to the site.
    restart();
    CHECK(ui.open && gtafits::jobs.size()==1 && gtafits::jobs[0].filter==0 && gtafits::jobs[0].id.empty());
    CHECK(says("Show\x1f" "Latest|Jason|Lucia|Starred") && v.rows[size_t(find(Filter))].value=="1000");
    feed({{"3001","Caf\xc3\xa9 au lait","a.webp",{}},{"3002","Night\tout","b.webp",{}},{"3003","Beach","c.webp",{}},{"99999999999","Too long a number","d.webp",{}}});
    CHECK(cards()==4 && v.rows[size_t(find(Select,0))].favorite_key==3001 && !starred(Select,0));
    CHECK(!v.rows[size_t(find(Select,3))].favorite_key);  // (no star for a number the file cannot hold)
    gtafits::jobs.clear();const int before=gtafits::cancels;
    CHECK(click(Filter,0,3) && gtafits::jobs.empty() && gtafits::cancels>before && !ui.loading && ui.error.empty());
    CHECK(says("No starred outfits yet") && !cards() && find(Refresh)<0 && v.rows[size_t(find(Filter))].value=="0001");
    CHECK(!filesystem::exists(starsPath()));  // looking writes nothing

    // A star on a picture: kept at once, and the outfit is not opened.
    CHECK(click(Filter,0,0) && ui.loading);
    feed({{"3001","Caf\xc3\xa9 au lait","a.webp",photo()},{"3002","Night\tout","b.webp",{}},{"3003","Beach","c.webp",{}},{"99999999999","Too long a number","d.webp",{}}});
    gtafits::jobs.clear();
    CHECK(star(Select,0) && starred(Select,0) && ui.detail.empty() && gtafits::jobs.empty() && g_cc_note=="Added to Starred - Caf\xc3\xa9 au lait");
    CHECK(starFile()=="Modmee GTAFits stars 1\n3001\tCaf\xc3\xa9 au lait\ta.webp\nend\n");
    CHECK(star(Select,1) && starred(Select,1) && starFile()=="Modmee GTAFits stars 1\n3002\tNightout\tb.webp\n3001\tCaf\xc3\xa9 au lait\ta.webp\nend\n");
    CHECK(star(Select,3) && starFile().find("Too long")==string::npos);
    // A double click is one star, and a row of a list gone by has none.
    build();const auto old=v.rows[size_t(find(Select,2))];
    CHECK(gf::star(old) && gf::star(old) && stars.has(3003));
    build();CHECK(gf::star(old) && stars.has(3003));
    CHECK(star(Select,2) && !stars.has(3003) && g_cc_note=="Removed from Starred - Beach");
    // Not the page's row: the wardrobe's own stars go on as before.
    for(int why=0;why<3;++why){
        const bool open=ui.open;
        if(why==0)page_cc.page=0;
        if(why==1)ui.open=false;
        if(why==2)ui.studio=true;
        CHECK(!gf::star(old));
        page_cc.page=P_WD-3;ui.open=open;ui.studio=false;
    }
    // While the editor compares or shows another person, a star is not set.
    build();const auto live=v.rows[size_t(find(Select,2))];
    page_cc.cmp=true;CHECK(gf::star(live) && !stars.has(3003));page_cc.cmp=false;
    g_pe.on=true;CHECK(gf::star(live) && !stars.has(3003));g_pe.on=false;

    // In a review it is a row of its own.
    CHECK(click(Select,2) && ui.detail=="3003" && ui.loading && find(gf::Star)<0);
    page("3003","Beach",2,{{"No such piece",0}});
    CHECK(says("Star this outfit") && !starred(gf::Star) && click(gf::Star) && stars.has(3003) && says("Remove the star") && starred(gf::Star));
    CHECK(starFile().find("3003\tBeach\tc.webp\n")!=string::npos);
    CHECK(star(gf::Star) && !stars.has(3003) && says("Star this outfit") && star(gf::Star) && stars.has(3003));  // (Insert on it)
    CHECK(star(Back) && stars.has(3003) && ui.detail=="3003");  // Insert on another row of the review: nothing

    // Starred shows what the file has, newest first, asks the site for pictures only, and survives a restart.
    gtafits::jobs.clear();
    CHECK(click(Back) && click(Filter,0,3) && cards()==3 && ui.cards[0].id=="3003" && ui.cards[1].id=="3002" && ui.cards[2].id=="3001");
    CHECK(gtafits::jobs.size()==2 && gtafits::jobs[1].id.empty() && gtafits::jobs[1].filter==-1 && !gtafits::jobs[1].photos.empty());
    CHECK(ui.cards[2].photo && gtafits::jobs[1].photos.size()==2);  // the one already here is not asked for again
    restart();
    CHECK(click(Filter,0,3) && cards()==3 && says("Caf\xc3\xa9 au lait") && gtafits::jobs.back().photos.size()==3);
    CHECK(gtafits::jobs.back().photos[0].file=="c.webp" && !says("Retry"));
    page_cc.search="CAF";build();CHECK(cards()==1 && says("1 match"));page_cc.search.clear();build();CHECK(cards()==3);
    // The review opened from there, and its star taken: the list behind it is current.
    CHECK(click(Select,0) && gtafits::jobs.back().id=="3003");
    page("3003","Beach",2,{{"No such piece",0}});
    CHECK(click(gf::Star) && !stars.has(3003) && click(gf::Star) && starFile().find("3003\tBeach\tc.webp\n")!=string::npos);  // back on, with its picture
    CHECK(click(gf::Star) && !stars.has(3003) && click(Back) && cards()==2 && ui.cards[0].id=="3002");
    CHECK(star(Select,0) && cards()==1 && star(Select,0) && !cards() && says("No starred outfits yet") && stars.entries.empty());
    CHECK(starFile()=="Modmee GTAFits stars 1\nend\n");

    // A damaged file is never written over. Repaired, it is used without a restart.
    const string good="Modmee GTAFits stars 1\n77\tOlder\told.webp\nend\n";
    for(const string& bad:{string("nonsense"),good.substr(0,good.size()-4),good+"x",string()}){
        setFile(bad);restart();
        feed({{"3001","Cafe","a.webp",{}}});
        CHECK(star(Select,0) && !stars.has(3001) && starFile()==bad && g_cc_note.find("Could not read your starred outfits")==0);
        CHECK(click(Filter,0,3) && !cards() && says("Could not read your starred outfits") && !says("No starred outfits yet") && says("Retry"));
        setFile(good);
        CHECK(click(Refresh) && cards()==1 && says("Older") && ui.error.empty() && starFile()==good);
    }
    // A disk that is full, or a file another program holds: nothing is lost and nothing is claimed.
    for(bool* fault:{&disk_full,&locked}){
        restart();feed({{"3001","Cafe","a.webp",{}}});
        *fault=true;
        CHECK(star(Select,0) && !starred(Select,0) && !stars.has(3001) && stars.has(77) && starFile()==good && g_cc_note.find("Could not save your starred outfits")==0);
        *fault=false;
        CHECK(!filesystem::exists(g_dir/"modmee_gtafits_stars.txt.pending"));
    }
    // Full, with the longest names there can be: all come back, and the next one is refused.
    string full="Modmee GTAFits stars 1\n";
    for(size_t i=0;i<Stars::maxEntries;++i)full+=to_string(4000000000u+uint32_t(i))+"\t"+string(80,'t')+"\t"+string(200,'f')+"\n";
    full+="end\n";
    setFile(full);restart();feed({{"3001","Cafe","a.webp",{}}});
    CHECK(stars.entries.size()==Stars::maxEntries && star(Select,0) && !stars.has(3001) && starFile()==full && g_cc_note.find("Starred is full (4096 outfits)")==0);
    CHECK(click(Filter,0,3) && says("Page 1 of 683") && star(Select,0) && stars.entries.size()==4095);
    CHECK(click(Filter,0,0));feed({{"3001","Cafe","a.webp",{}}});
    CHECK(star(Select,0) && stars.has(3001));
    restart();CHECK(stars.entries.size()==4096 && stars.has(3001));
    // Its pictures: those of far away pages are let go of.
    CHECK(click(Filter,0,3));
    size_t most=0;
    for(int n=0;n<40;++n){
        for(auto& c:ui.cards)for(auto& want:gtafits::jobs.back().photos)if(c.id==want.id)c.photo=photo();
        most=max(most,shots());
        for(size_t k=size_t(n)*6;k<size_t(n+1)*6;++k)CHECK(ui.cards[k].photo);
        CHECK(click(Page,n+1) && gtafits::jobs.back().photos.size()==6);
    }
    CHECK(most<=66);
    // The last page, emptied: the one before it.
    ui.page=681;CHECK(click(Page,682) && cards()==4);
    for(int k=0;k<4;++k)CHECK(star(Select,4092+3-k));
    CHECK(cards()==6 && ui.page==681);
    filesystem::remove(starsPath());gf::close();stars={};starsRead=false;
    return 0;
}

// ---- a review kept as a saved outfit
const int PAGES[]={0,1,2,3,4,5,6,7,8,9,29,10,11,12,13,14,15,16,26,27,28,30,17,18,19,20,21,22,23,24,25,39,40,42};
using Worn=::Outfit;  // (the page has an Outfit of its own)
Worn body(){Worn o;for(uint32_t i=0;i<9;++i)o.push_back({0x51000000u+i,7});return o;}  // head, skin and the like
std::vector<std::vector<Item>> pool;
Item one(int k,int n=0){assert(!pool[k].empty());return pool[k][size_t(n)%pool[k].size()];}
gtafits::Tag tag(Item i,int who=0){return {fullName(*wd_find(i.h)),i.h,who};}
Worn shown(){return wd_merge(g_wd_seen,g_wear,false);}
bool any(const Worn& o,std::initializer_list<int> kinds){return std::any_of(o.begin(),o.end(),[&](Item i){return std::count(kinds.begin(),kinds.end(),wd_kind_of(i.h))!=0;});}
bool legs(const Worn& o){return any(o,{8,9,10,11,12,13,14,29});}
bool chest(const Worn& o){return any(o,{0,1,2,3,4,5,6,7,8,9,29});}
void review(const std::vector<Item>& pieces,const std::string& title="Look"){
    restart();feed({{"3001",title,"a.webp",{}}});click(Select,0);
    std::vector<gtafits::Tag> tags;for(auto i:pieces)tags.push_back(tag(i));
    page("3001",title,2,tags);
}
std::string lines;  // the rows of the file saved last
int saved(){
    g_cc_note.clear();
    if(!click(Save))return 0;
    if(g_cc_note.rfind("Saved as outfit ",0)!=0)return 0;
    const int n=std::atoi(g_cc_note.c_str()+16);
    lines="\n"+bytes(su_outfit_file(n));return n;
}
bool row(const std::string& s){return lines.find("\n"+s+"\n")!=std::string::npos;}
int files(){int n=0;std::error_code ec;for(auto& e:std::filesystem::directory_iterator(g_dir/"modmee_saved",ec))n+=e.path().extension()==".txt";return n;}
int keeping(){
    using namespace std;
    pool.resize(WD_N);
    for(const auto& p:wd::PIECES)
        if(p.cat<WD_N && p.name && wd_fits(p,1) && wd_kind_of(p.h)==p.cat && wd_slot(p.h)==p.h && !wd_needs_state({p.h,WD_BASE}) && pool[p.cat].size()<40){
            const auto got=resolve(tag({p.h,0}),2,2);
            if(got.arg>=0 && wd::PIECES[got.arg].h==p.h && !got.named)pool[p.cat].push_back(wd_catalog_item(p.h));
        }
    const Item tee=one(0),jeans=one(10),hat=one(17);
    // Pieces, the mark, and an empty row for what would spoil the look. Nothing about bra, underwear, shoes and socks.
    g_wear={};g_wd_seen=body();for(int k:{1,12,6,13,15,16,19})g_wd_seen.push_back(one(k,3));
    const auto worn=g_wear;
    review({tee,jeans},"Caf\xc3\xa9\n  night");
    CHECK(says("Save as a Modmee outfit") && ui.picks.size()==2 && count()==2);
    build();const auto twice=v.rows[size_t(find(Save))];
    const int first=saved();
    CHECK(first==1 && g_wear.kinds==worn.kinds && g_cc_note.find("Clothes and accessories only.")!=string::npos);
    CHECK(lines.rfind("\nmodmee outfit\nsex 1\nname Caf\xc3\xa9",0)==0 && row("origin gtafits") && count_if(lines.begin(),lines.end(),[](char c){return c=='\n';})==5+2+5+3+12);
    for(int k:{1,2,3,4,5,11,12,14,17,18,19,20,21,22,23,24,25,26,27,28})CHECK(row("wear "+to_string(k)));
    for(int k:{6,7,8,9,13,15,16,29,30,39,40,42})CHECK(lines.find("\nwear "+to_string(k))==string::npos);
    gf::press(twice,-1);CHECK(files()==1);  // a double click saves once
    // Loaded: the two pieces in place of the blouse, skirt and mask; shoes and socks stay.
    g_cc_note.clear();su_outfit_load(first);
    auto now=shown();
    CHECK(g_cc_note.rfind("Loaded outfit 1",0)==0 && contains(now,tee.h) && contains(now,jeans.h));
    for(int k:{1,12,19})CHECK(!contains(now,one(k,3).h));
    for(int k:{15,16})CHECK(contains(now,one(k,3).h));
    // A top alone: skirt, underwear and shoes stay.
    g_wear={};review({tee});CHECK(saved() && !row("wear 10") && !row("wear 12") && row("wear 4"));
    su_outfit_load(atoi(g_cc_note.c_str()+16));now=shown();
    CHECK(contains(now,tee.h) && !contains(now,one(1,3).h) && !contains(now,one(19,3).h));
    for(int k:{12,13,15,16})CHECK(contains(now,one(k,3).h));

    // Only a hat: nothing else is said, so nothing else changes. Only a jacket: other jackets and accessories.
    g_wear={};review({hat});CHECK(saved() && lines.find("\nwear 17 ")!=string::npos && count_if(lines.begin(),lines.end(),[](char c){return c=='\n';})==6);
    review({one(4)});CHECK(saved() && row("wear 5") && !row("wear 1") && !row("wear 10") && row("wear 19") && !row("wear 15"));
    // A bra alone: the whole look only when nothing of the page is missing here.
    review({one(6)});CHECK(saved() && row("wear 1") && row("wear 4") && !row("wear 10") && row("wear 17"));
    restart();feed({{"3001","Look","a.webp",{}}});click(Select,0);
    page("3001","Look",2,{tag(one(6)),{"Some other top",0x0badf00d}});
    CHECK(says("Some other top  /  ID unavailable") && saved() && lines.find("\nwear 6 ")!=string::npos && !row("wear 1") && !row("wear 17"));
    // Hair is nothing a saved outfit has.
    const int hair=31;Item cut_{};
    for(const auto& p:wd::PIECES)if(!cut_.h && p.cat==hair && p.name && wd_fits(p,1) && resolve(tag({p.h,0}),2,2).arg>=0)cut_={p.h,0};
    CHECK(cut_.h);
    const int had=files();
    review({cut_});CHECK(count()==1 && !saved() && files()==had && g_cc_note.find("nothing to keep as an outfit")!=string::npos);
    review({cut_,tee});CHECK(count()==2 && saved() && lines.find("\nwear 31")==string::npos && row("wear 4"));
    // Nothing chosen, another character since the review, a disk that is full: no file.
    const int n=files();
    review({tee});CHECK(click(Toggle,0) && says("No pieces selected") && find(Save)<0);
    review({tee});build();const auto stale=v.rows[size_t(find(Save))];g_cc_who=PERSCHAR_JASON;sex=2;
    gf::press(stale,-1);CHECK(files()==n && g_cc_note=="Character or preview changed. Review again.");
    g_cc_who=PERSCHAR_LUCIA;sex=1;
    review({tee});g_pe.on=true;build();CHECK(find(Save)<0 || (click(Save) && files()==n));g_pe.on=false;
    {
        const auto dir=g_dir;std::ofstream(g_dir/"file")<<"x";
        review({tee});g_dir=dir/"file";
        CHECK(!saved() && !g_cc_note.empty());g_dir=dir;CHECK(files()==n);
    }

    // Any such outfit over anything worn: its pieces are on, nobody ends up bare, and nothing of the old look spoils it.
    mt19937 rng(93);
    const auto roll=[&](int k){return int(rng()%unsigned(k));};
    const auto random=[&](int most){
        WearSet w;vector<int> order(begin(PAGES),end(PAGES));shuffle(order.begin(),order.end(),rng);
        for(int k:order)if(int(w.kinds.size())<most && !pool[k].empty() && k!=42)su_put(w,k,{one(k,roll(40))});
        erase_if(w.kinds,[](auto& x){return x.second.empty();});
        return w;
    };
    int cases=0;
    for(int t=0;t<500;++t){
        const auto look=random(1+roll(5));
        const Worn before=[&]{Worn o=wd_merge(body(),random(12),false);if(!legs(o))o.push_back(one(10,9));if(!chest(o))o.push_back(one(0,9));return o;}();
        g_wear={};g_wd_seen=before;defaults={};defaults.deflt={one(0,9),one(10,9)};
        if(t%2){g_wd_seen=body();for(auto i:before)if(wd_kind_of(i.h)<WD_N && !contains(body(),i.h))g_wear.kinds[wd_kind_of(i.h)]={i};}
        const Worn start=shown();
        vector<Item> pieces;for(auto& [k,r]:look.kinds)for(auto i:r)pieces.push_back(i);
        review(pieces);
        vector<Item> chosen;for(size_t i=0;i<ui.picks.size();++i)if(ui.picks[i].chosen)chosen.push_back(pieces[i]);
        if(chosen.empty())continue;
        const int file=saved();
        CHECK(file);
        {WearSet f;int sex=0;string label;CHECK(su_outfit_read(file,f,sex,label));size_t n=0;
         for(auto& [k,r]:f.kinds)for(auto i:r){CHECK(contains(chosen,i.h));++n;}
         CHECK(n==chosen.size());}
        ++g_wd_gen;su_outfit_load(file);
        now=shown();
        const auto has=[&](initializer_list<int> kinds){return any(chosen,kinds);};
        for(auto i:chosen)CHECK(contains(now,i.h));
        const bool suit=has({7}) && !any(start,{10,11,12,13,14});  // (over a dress or a uniform there were no trousers to keep)
        if(legs(start))CHECK(legs(now) || suit);
        if(chest(start))CHECK(chest(now));
        for(auto i:start)if(!contains(chosen,i.h)){
            const int k=wd_kind_of(i.h);
            if((k==15 && !has({15})) || (k==16 && !has({16})))CHECK(contains(now,i.h) || has({9,29}));
            if(k>=0 && k<=5 && has({0,1,2,3,7,8,9,29}))CHECK(!contains(now,i.h));
            if(k>=10 && k<=14 && k!=13 && has({8,9,10,11,12,14,29}))CHECK(!contains(now,i.h));
            if(k>=17 && k<=28 && has({0,1,2,3,4,5,7,8,9,10,11,12,14,29}))CHECK(!contains(now,i.h));
        }
        filesystem::remove(su_outfit_file(file));su_outfits_scan(true);++cases;
    }
    CHECK(cases>400);
    printf("%d looks saved from a review and loaded over other clothes\n",cases);
    defaults={};g_wear={};
    return 0;
}

// A couple's page: a piece it tags for this character too, but in the partner's cut, is offered in this one's.
int couples(){
    using namespace std;
    const wd::Piece *his=nullptr;Item hers{};
    for(const auto& p:wd::PIECES)if(!his && p.cat<17 && p.name && p.sex==1){
        const auto r=resolve({fullName(p),p.h,2},3,2);
        if(r.arg>=0 && r.adapted)his=&p,hers=wd_catalog_item(wd::PIECES[r.arg].h);
    }
    CHECK(his && hers.h && hers.h!=his->h);
    for(int who:{0,1,2,3}){
        restart();feed({{"3001","Two","a.webp",{}}});click(Select,0);
        page("3001","Two",3,{{fullName(*his),his->h,who}});
        CHECK((ui.picks[0].arg>=0)==(who>=2));
        if(who<2){CHECK(says("Other character") && find(Toggle)<0);continue;}
        CHECK(says("Lucia cut") && ui.picks[0].chosen==(who==2));   // tagged for both: the player chooses
        if(who==3)CHECK(click(Toggle,0) && ui.picks[0].chosen);
        g_wear={};g_wd_seen=body();CHECK(click(Try) && contains(shown(),hers.h) && !contains(shown(),his->h));
    }
    return 0;
}
int main(int,char** a){
    g_dir=a[1];
    g_wd_slots_done=true;simulateSlot=true;g_stack_clothes=g_solo_preview=false;
    g_wd_kits.resize(std::size(wd::PIECES));
    for(size_t i=0;i<g_wd_kits.size();++i)g_wd_kits[i].items={wd::PIECES[i].h};
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;g_pe.on=g_wear_cross=g_subj.cross=false;
    g_subj.on=true;g_subj.real_who=g_cc_who;g_subj.ptr=123;page_cc.page=P_WD-3;g_wear={};
    editor_open();
    if(starring() || keeping() || couples())return 1;
    printf("PASS %d checks on the GTAFits page: stars and their file, reviews kept as outfits, couples\n",checks);
}
"""
with TemporaryDirectory() as d:
    exe, mod, roaming = Path(d) / 'page', Path(d) / 'mods', Path(d) / 'roaming'
    mod.mkdir()
    subprocess.run(['clang++', '-std=c++20', '-O0', '-g1', '-fsanitize=address,undefined', '-I', src, '-x', 'c++', '-', '-o', exe],
                   input=code.encode(), check=True)
    subprocess.run([exe, mod], check=True, env={**os.environ, 'APPDATA': str(roaming), 'ASAN_OPTIONS': 'detect_leaks=0', 'UBSAN_OPTIONS': 'halt_on_error=1'})

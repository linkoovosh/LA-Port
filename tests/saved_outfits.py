"""Save an outfit, wear something else, load it again: what was really worn comes back whole and nothing else stays on.

Runs the production save, load and file code on the wardrobe rig of tests/garment.py.
Usage: saved_outfits.py            the checks
       saved_outfits.py read FILE...  loads outfit files over one fixed outfit and prints what is worn after each
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys

rig = Path(__file__).resolve().with_name('garment.py')
text = rig.read_text()
scope = {'__file__': str(rig), '__name__': 'garment_rig'}
exec(compile(text[:text.index('\nint main(int argc,char**){')] + '\n"""\n', str(rig), 'exec'), scope)
code, section, src = scope['code'], scope['section'], scope['src']


def swap(old, new):
    global code
    assert code.count(old) == 1, (code.count(old), old)
    code = code.replace(old, new)


# A piece the catalogue does not have, in a place it knows (a person's own dress) or in none; and Naked.
swap('int wd_kind_of(uint32_t h){\n', 'std::map<uint32_t,int> g_test_kind;\nint wd_kind_of(uint32_t h){\n'
     '    if(const auto it=g_test_kind.find(h);it!=g_test_kind.end())return it->second;\n')
swap('bool ol_clothing(uint32_t){return g_ol_clothing;}', 'std::vector<uint32_t> g_test_cloth;\n'
     'bool ol_clothing(uint32_t h){return g_ol_clothing || std::find(g_test_cloth.begin(),g_test_cloth.end(),h)!=g_test_cloth.end();}')
swap('bool wd_bare_for(uint32_t){return false;}', 'bool g_test_bare=false;\nbool wd_bare_for(uint32_t){return g_test_bare;}')
# A person's own piece the game does not take for a while.
swap('bool wd_extra_usable(uint32_t){return true;}', 'std::vector<uint32_t> g_test_off;\n'
     'bool wd_extra_usable(uint32_t h){return std::find(g_test_off.begin(),g_test_off.end(),h)==g_test_off.end();}')

code += '''
#include <filesystem>
#include <fstream>
#include <random>
std::filesystem::path g_dir;
#include "outfitlib.h"
''' + section('outfitlib.inc', 'constexpr int A_OUTFIT_PAGE', 'bool su_outfit_kind(int k)') + section(
    'outfitlib.inc', '// The file checked whole first', '// ui3: Copy to a free place') + section(
    'creator.inc', '#include "outfitlib.inc"\n', '// On entry the game can be wearing').replace('#include "outfitlib.inc"\n', '') + section(
    'creator.inc', 'void su_outfit_load(int n)\n{', "// ---- People's outfits (issue #16") + r"""
unsigned wrong=0,checked=0;
#define CHECK(x,...) do{++checked;if(!(x)){if(++wrong<=12){printf("WRONG %s: ",#x);printf(__VA_ARGS__);printf("\n");}}}while(0)
const int PAGES[]={0,1,2,3,4,5,6,7,8,9,29,10,11,12,13,14,15,16,26,27,28,30,17,18,19,20,21,22,23,24,25,39,40,42};
Outfit body(){Outfit v;for(uint32_t i=0;i<9;++i)v.push_back({0x51000000u+i,7});return v;}  // head, skin and the like
bool isBody(Item i){return (i.h>>8)==0x510000u;}
// the pieces of the two outfit pages in a list, by kind
std::map<int,std::vector<Item>> pages(const Outfit& v){
    std::map<int,std::vector<Item>> m;
    for(auto i:v)if(!isBody(i) && su_outfit_kind(wd_kind_of(i.h)))m[wd_kind_of(i.h)].push_back(i);
    for(auto& [k,r]:m)std::sort(r.begin(),r.end(),[](Item a,Item b){return a.h<b.h;});
    return m;
}
std::string text(const std::map<int,std::vector<Item>>& m){
    std::string s;char b[32];
    for(const auto& [k,r]:m){snprintf(b,sizeof b," %d:",k);s+=b;for(auto i:r){snprintf(b,sizeof b,"%08x ",i.h);s+=b;}}
    return s;
}
Outfit shown(){return wd_merge(g_wd_seen,wd_cur(),false);}
std::vector<std::vector<Item>> pool;  // by kind: pieces for a woman's body, each in a place of its own
Item piece(int k,int n=0){assert(!pool[k].empty());return pool[k][size_t(n)%pool[k].size()];}
void fresh(){
    g_wear={};g_wd_seen=body();g_pe.on=false;g_pe.wear={};g_test_bare=false;g_test_cloth.clear();g_test_kind.clear();g_shared_place.clear();
    g_wd_copy_skip.skip.clear();g_wd_copy_settled={};g_gt_game.clear();g_wd_fitting={};g_cc_note.clear();
}
int files=0;
// what is worn now, saved; its number
int save(){g_cc_note.clear();su_outfit_new();if(g_cc_note.rfind("Saved as outfit ",0)!=0){printf("not saved: %s\n",g_cc_note.c_str());assert(false);}++files;return std::atoi(g_cc_note.c_str()+16);}
std::string file(int n){std::ifstream f(su_outfit_file(n),std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
// a file of our own words, as another version wrote it
int put(const std::string& bytes){
    int n=1;while(std::filesystem::exists(su_outfit_file(n)))++n;
    std::filesystem::create_directories(g_dir/"modmee_saved");
    std::ofstream(su_outfit_file(n),std::ios::binary)<<bytes;su_outfits_scan(true);++files;return n;
}
std::string row(int k,std::initializer_list<Item> v){
    std::string s="wear "+std::to_string(k);char b[24];
    for(auto i:v){snprintf(b,sizeof b," %08x:%08x",i.h,i.v);s+=b;}
    return s+"\n";
}
const std::string HEAD="modmee outfit\nsex 1\nname Test\n";
void load(int n){g_cc_note.clear();su_outfit_load(n);if(g_cc_note.rfind("Loaded outfit ",0)!=0){printf("not loaded: %s\n",g_cc_note.c_str());assert(false);}}
bool legs(const Outfit& v){return std::any_of(v.begin(),v.end(),[](Item i){const int k=wd_kind_of(i.h);return (k>=8 && k<=14) || k==29;});}
bool chest(const Outfit& v){return std::any_of(v.begin(),v.end(),[](Item i){const int k=wd_kind_of(i.h);return (k>=0 && k<=9) || k==29;});}

// Any outfit saved while it is worn, then any other put on, by the game or by picks: loaded, it is worn whole and alone.
void round_trips(){
    std::mt19937 rng(422);
    const auto roll=[&](int n){return int(rng()%unsigned(n));};
    const auto random=[&]{
        WearSet w;
        std::vector<int> order(std::begin(PAGES),std::end(PAGES));
        std::shuffle(order.begin(),order.end(),rng);
        const bool one=roll(4)==0;
        for(int k:order){
            if(pool[k].empty() || k==42)continue;
            const bool suit=wd_full_body(k),half=wd_top_bottom(k);
            if(suit ? !one || roll(3) : half ? roll(3)!=0 : roll(3)!=0)continue;
            su_put(w,k,{piece(k,roll(40))});
        }
        return w;
    };
    unsigned cases=0;
    for(int t=0;t<1200;++t){
        fresh();
        // Worn as picks, by the game, or half and half.
        const auto a=random();
        const int how=t%3;
        const Outfit wornA=wd_merge(body(),a,false);
        if(how==0)g_wear=a;
        else if(how==1)g_wd_seen=wornA;
        else{g_wd_seen=wornA;for(const auto& [k,r]:a.kinds)if(k%2 && !r.empty())g_wear.kinds[k]=r;}
        const auto want=pages(shown());
        if(want.empty())continue;
        const int n=save();
        const auto b=random();
        const Outfit wornB=wd_merge(body(),b,false);
        g_wear={};
        if(t%2)g_wear=b,g_wd_seen=body();
        else g_wd_seen=wornB;
        ++g_wd_gen;
        load(n);
        auto got=pages(shown());
        // Of necklaces, watches, bracelets, rings and piercings an outfit brings its own. One the game put on in another
        // place stays beside them (a row cannot say "only these"), a picked one does not.
        for(auto& [k,r]:got)
            if(wd_stack(k) && want.count(k))
                std::erase_if(r,[&](Item i){return t%2==0 && !wd_item_in(want.at(k),i.h) && contains(wornB,i.h);});
        CHECK(got==want,"case %d (worn %d): saved%s, loaded%s",t,how,text(want).c_str(),text(got).c_str());
        ++cases;
        std::filesystem::remove(su_outfit_file(n));
    }
    printf("%u outfits saved, changed and loaded again\n",cases);
}
// By name: the hoodie, the mask and the hat of the outfit before (#112).
void leftovers(){
    for(bool picked:{false,true})for(bool settled:{false,true}){
        fresh();
        const Item tee=piece(0),jeans=piece(10),shoes=piece(15),jacket=piece(4),mask19=piece(19),hat=piece(17),chain=piece(22);
        Outfit simple=body();for(auto i:{tee,jeans,shoes})simple.push_back(i);
        g_wd_seen=simple;
        if(settled){  // the played one's copy at rest: saved from what it shows
            g_subj.on=g_cc.open=true;g_subj.cross=false;g_subj.real_who=g_cc_who;g_doll={};g_doll.who=g_cc_who;g_doll.mir_ok=true;
            worn=simple;g_wd_copy_gen=g_wd_gen;g_wd_copy_settled.who=g_cc_who;g_wd_copy_settled.items=worn;g_wd_copy_settled.set=g_wear;
        }
        const int n=save();
        g_wd_copy_settled={};
        Outfit full=body();for(auto i:{piece(1),piece(12),jacket,mask19,hat,chain})full.push_back(i);
        if(picked)for(auto i:full){if(!isBody(i))su_put(g_wear,wd_kind_of(i.h),{i});}
        else g_wd_seen=full;
        ++g_wd_gen;load(n);
        CHECK(pages(shown())==pages(simple),"picked %d settled %d: worn after loading%s",picked,settled,text(pages(shown())).c_str());
        // A kind taken off this way can be given back like any other pick.
        if(!picked){g_wear.kinds.erase(19);CHECK(contains(shown(),mask19.h),"the mask does not come back with the character's own");}
    }
}
// A coverall or a bodysuit worn with shorts, trousers or a skirt, loaded over a dress of the game's: the one-piece dresses
// the upper half. No shirt of the default outfit stands in for it, which would take its place.
void one_piece_and_bottom(){
    unsigned cases=0;
    for(int suit:{7,9})for(int k:{10,11,12,14}){
        Item a{},b{};
        for(size_t i=0;i<pool[suit].size() && !a.h;++i)for(size_t j=0;j<pool[k].size() && !a.h;++j)
            if(wd_separate_layers(suit,pool[suit][i],k,pool[k][j]))a=pool[suit][i],b=pool[k][j];
        if(!a.h)continue;
        for(int over:{8,9,29})for(const char* mark:{"worn","gtafits"}){
            if(pool[over].empty())continue;
            fresh();defaults={};defaults.deflt={piece(0,9),piece(10,9)};
            const int n=put(HEAD+"origin "+mark+"\n"+row(0,{})+row(suit,{a})+row(k,{b}));
            g_wd_seen.push_back(over==suit?piece(over,pool[over][0]==a?1:0):piece(over));
            ++g_wd_gen;load(n);
            const auto now=pages(shown());
            CHECK(now==(std::map<int,std::vector<Item>>{{suit,{a}},{k,{b}}}),"kinds %d %d over %d (%s): worn%s",suit,k,over,mark,text(now).c_str());
            ++cases;
        }
    }
    assert(cases>=12);
    defaults={};
}
// A list that is not settled is what the picks are laid over: a piece a pick displaces is not worn and not part of the outfit.
void displaced(){
    for(auto [kb,kp]:{std::pair{4,4},{1,1},{8,0},{12,10},{0,8},{10,8}}){
        fresh();
        const Item old=piece(kb,1),pick=piece(kp,2);
        g_wd_seen.push_back(old);g_wd_seen.push_back(piece(15));
        g_shared_place={old.h,pick.h};
        g_wear.kinds[kp]={pick};
        const auto want=pages(shown());
        CHECK(!contains(shown(),old.h),"rig: kinds %d %d worn together",kb,kp);
        const int n=save();
        fresh();g_shared_place={old.h,pick.h};
        ++g_wd_gen;load(n);
        CHECK(contains(shown(),pick.h) && !contains(shown(),old.h),"kind %d picked over kind %d: loaded%s, worn was%s",kp,kb,text(pages(shown())).c_str(),text(want).c_str());
    }
}
// Files from before the line about where an outfit came from, and a word this build does not know: a kind they have no
// row for is the character's own again, an empty row takes it off. As ever.
void old_files(){
    for(const char* mark:{"","origin tomorrow\n","origin \n"}){
        fresh();
        const Item tee=piece(0),jeans=piece(10),mask19=piece(19),hat=piece(17),glasses=piece(20),pickedHat=piece(17,3);
        const int n=put(HEAD+mark+row(0,{tee})+row(20,{})+row(10,{jeans}));
        for(auto i:{piece(1),piece(12),mask19,hat,glasses})g_wd_seen.push_back(i);
        g_wear.kinds[17]={pickedHat};g_wear.was[17]={hat};
        ++g_wd_gen;load(n);
        const auto now=shown();
        CHECK(!g_wear.has(17) && !g_wear.has(19) && g_wear.has(20) && g_wear.kinds.at(20).empty(),"mark '%s': rows of the set",mark);
        CHECK(contains(now,tee.h) && contains(now,jeans.h) && contains(now,mask19.h) && contains(now,hat.h) && !contains(now,pickedHat.h) && !contains(now,glasses.h),
              "mark '%s': worn%s",mark,text(pages(now)).c_str());
    }
    // Still refused: another body, a damaged file.
    fresh();
    const auto before=g_wear;
    const int man=put("modmee outfit\nsex 2\nname Test\norigin worn\n"+row(0,{piece(0)}));
    g_cc_note.clear();su_outfit_load(man);
    CHECK(g_cc_note.find("man's body")!=std::string::npos && g_wear.kinds==before.kinds,"another body: %s",g_cc_note.c_str());
    const int bad=put(HEAD+"origin worn\nwear 0 zz\n");
    g_cc_note.clear();su_outfit_load(bad);
    CHECK(g_cc_note.rfind("Outfit changed",0)==0 && g_wear.kinds==before.kinds,"damaged: %s",g_cc_note.c_str());
}
// Pieces of a GTAFits outfit: what it has nothing for stays on, and no half of the body ends up bare.
void from_gtafits(){
    const std::vector<std::vector<int>> outfits={{0},{1,4},{6},{10},{12},{13},{8},{7},{9},{29},{0,10},{0,11,15},{4},{15},{17,20},{0,13},{8,4},{7,12},{6,13}};
    const std::vector<std::vector<int>> starts={{0,10,15},{8,15},{7,12,15},{9,15},{29,15},{1,4,12,16,15},{0,10,13,6,15,19,27},{8,14,6,15}};
    unsigned cases=0;
    for(const auto& o:outfits)for(const auto& s:starts)for(int how=0;how<3;++how){
        if(std::any_of(o.begin(),o.end(),[](int k){return pool[k].empty();}) || std::any_of(s.begin(),s.end(),[](int k){return pool[k].empty();}))continue;
        fresh();
        defaults={};defaults.deflt={piece(0,9),piece(10,9)};
        std::string bytes=HEAD+"origin gtafits\n";
        for(int k:PAGES)if(std::find(o.begin(),o.end(),k)!=o.end())bytes+=row(k,{piece(k,1)});
        const int n=put(bytes);
        WearSet a;for(int k:s)su_put(a,k,{piece(k,5)});
        const Outfit start=wd_merge(body(),a,false);
        if(how==0)g_wd_seen=start;
        else if(how==1)g_wear=a;
        else{g_wd_seen=start;for(int k:s)if(k<20)g_wear.kinds[k]={piece(k,5)};}
        ++g_wd_gen;load(n);
        const auto now=shown();
        std::string what;for(int k:o)what+=" "+std::to_string(k);what+=" over";for(int k:s)what+=" "+std::to_string(k);
        for(int k:o)CHECK(contains(now,piece(k,1).h),"kinds%s (%d): kind %d of the outfit is not on:%s",what.c_str(),how,k,text(pages(now)).c_str());
        // (A bodysuit over a dress or a uniform: there were no trousers to keep.)
        const bool suit=std::find(o.begin(),o.end(),7)!=o.end() && std::none_of(s.begin(),s.end(),[](int k){return k>=10 && k<=14;});
        CHECK(legs(now) || suit,"kinds%s (%d): bare legs:%s",what.c_str(),how,text(pages(now)).c_str());
        CHECK(chest(now),"kinds%s (%d): bare chest:%s",what.c_str(),how,text(pages(now)).c_str());
        const bool shoesIn=std::find(o.begin(),o.end(),15)!=o.end();
        if(!shoesIn)CHECK(contains(now,piece(15,5).h),"kinds%s (%d): the shoes are gone",what.c_str(),how);
        for(int k:{19,27,13,16})if(std::find(s.begin(),s.end(),k)!=s.end() && std::find(o.begin(),o.end(),k)==o.end() && !legs(wd_merge(body(),[&]{WearSet x;for(int q:o)su_put(x,q,{piece(q,1)});return x;}(),false)))
            CHECK(contains(now,piece(k,5).h),"kinds%s (%d): kind %d has nothing in its place and is gone",what.c_str(),how,k);
        ++cases;
        std::filesystem::remove(su_outfit_file(n));
    }
    defaults={};
    printf("%u GTAFits outfits over other clothes\n",cases);
}
// Where it is not certain that nothing was worn, the outfit must not take anything off later.
void not_certain(){
    const Item tee=piece(0),jeans=piece(10),shoes=piece(15);
    Outfit other=body();for(auto i:{piece(1),piece(12),piece(15,3),piece(19)})other.push_back(i);
    const auto trial=[&](const char* name,bool undress,auto change){
        fresh();change();
        const int n=save();
        const auto bytes=file(n);
        fresh();g_wd_seen=other;++g_wd_gen;load(n);
        const auto now=shown();
        CHECK(legs(now) && chest(now),"%s: worn%s",name,text(pages(now)).c_str());
        CHECK(undress==!contains(now,piece(19).h),"%s: the mask is %s:\n%s",name,undress?"still on":"gone",bytes.c_str());
    };
    // A person's own dress and trousers are not in the catalogue: only the shoes are saved.
    trial("own dress",true,[&]{g_wd_seen.push_back({0x52000001,7});g_wd_seen.push_back(shoes);g_test_kind[0x52000001]=8;});
    trial("own top",true,[&]{g_wd_seen.push_back({0x52000002,7});g_wd_seen.push_back(jeans);g_test_kind[0x52000002]=1;});
    trial("own trousers",true,[&]{g_wd_seen.push_back({0x52000003,7});g_wd_seen.push_back(tee);g_test_kind[0x52000003]=10;});
    trial("a garment without a kind",true,[&]{g_wd_seen.push_back({0x52000004,7});g_wd_seen.push_back(shoes);g_test_cloth={0x52000004};});
    trial("own mask",false,[&]{for(auto i:{tee,jeans,Item{0x52000005,7}})g_wd_seen.push_back(i);g_test_kind[0x52000005]=19;});
    trial("a mask about to be given back",false,[&]{for(auto i:{tee,jeans})g_wd_seen.push_back(i);g_wear.was[19]={piece(19,2)};
        g_pe.on=true;g_pe.wear=g_wear;});
    trial("Naked",false,[&]{g_test_bare=true;g_wear.kinds[0]={tee};g_wear.kinds[10]={jeans};});
    trial("half read",false,[&]{g_wd_seen={{0x51000001,7},tee,jeans};});
    // A person of the world: saved from them, worn by them.
    trial("a person of the world",true,[&]{g_pe.on=true;for(auto i:{tee,jeans})g_wd_seen.push_back(i);});
}
// Loaded again while it is on already: a piece the game left out is asked for once more, once per press.
void asked_again(){
    fresh();
    wd_copy_reset();
    const Item shirt=piece(1),chain=piece(22),watch=piece(23);
    const int n=put(HEAD+row(1,{shirt})+row(22,{chain})+row(23,{watch}));
    CcDoll copy;copy.who=g_subj.real_who=g_cc_who;g_doll=copy;
    g_subj.on=g_cc.open=true;g_subj.cross=false;gate=keep=false;response=Response::OK;requests=0;
    Outfit look=body();for(uint32_t i=0;i<30;++i)look.push_back({0x51000010u+i,7});
    worn=look;g_now+=10;
    const auto drop=[&]{std::erase_if(worn,[&](Item i){return i.h==chain.h;});};
    const auto frames=[&](int c){while(c--){g_now+=1./60;wd_copy_tick(copy);drop();}};
    load(n);frames(240);
    const int first=requests;
    CHECK(first>=1 && g_wd_copy_skip.has(chain.h) && !contains(worn,chain.h) && contains(worn,shirt.h),"first load: %d requests",first);
    frames(240);
    CHECK(requests==first,"asked by itself: %d",requests-first);
    load(n);frames(240);
    CHECK(requests==first+1,"loaded again: %d requests",requests-first);
    frames(240);
    CHECK(requests==first+1 && g_wd_copy_skip.has(chain.h),"after that: %d requests",requests-first);
    // Another change does not ask for it.
    su_put(g_wear,37,{piece(37)});wd_changed("nails");const int before=requests;frames(240);
    CHECK(g_wd_copy_skip.has(chain.h) && requests<=before+1,"nails: %d requests",requests-before);
    g_subj.on=false;wd_copy_reset();
}
// Replace writes what is worn now over an outfit, by the same rule.
void replaced(){
    fresh();
    for(auto i:{piece(0),piece(10)})g_wd_seen.push_back(i);
    const int n=put(HEAD+row(0,{piece(0,4)}));
    su_outfit_new(n);
    CHECK(g_cc_note.find("replaced with what is worn now")!=std::string::npos,"note: %s",g_cc_note.c_str());
    fresh();for(auto i:{piece(1),piece(12),piece(19)})g_wd_seen.push_back(i);
    ++g_wd_gen;load(n);
    CHECK(!contains(shown(),piece(19).h) && contains(shown(),piece(0).h),"worn%s",text(pages(shown())).c_str());
}
// The game takes a put-on whole or not at all. One piece it refuses (a mod's, gone with the mod), and the copy in F5 goes
// on wearing the old clothes. Closing F5 then has to leave the player in them too: in the game on 2026-12-23 the jeans of
// a saved outfit were refused and its empty row for shorts was carried out all the same.
void refused(){
    const auto close=[&](const std::map<int,Outfit>& opening,const Outfit& player,const Outfit& copy){
        CcDoll d;d.h.lo=2;d.who=g_who_played=g_cc_who;
        worn=copy;playerList=player;g_now+=60;
        wd_copy_reset();g_wd_copy_gen=g_wd_gen;g_wd_fitting={};g_wd_exact={};
        g_cc.open=g_subj.on=false;
        g_cc_opening_outfit.load=g_load_over_gen;g_cc_opening_outfit.actor=real_player_ptr();
        g_cc_opening_outfit.tracked=true;g_cc_opening_outfit.picks=opening;
        wd_close_player(d);
        const auto put_on=g_wd_exact.items;
        g_wd_exact={};playerList.clear();worn.clear();
        return put_on;
    };
    const std::vector<std::vector<int>> outfits={{0,10,15},{0,10},{10},{8},{1,4,12,17},{7,14},{29,20},{0,11,24}};
    const std::vector<std::vector<int>> starts={{0,11,15,24,39},{8,15,17},{7,12,15,22},{9,15},{29,15},{1,4,12,16,15,19}};
    unsigned cases=0;
    for(const auto& o:outfits)for(const auto& s:starts)for(bool picked:{false,true}){
        if(std::any_of(o.begin(),o.end(),[](int k){return pool[k].empty();}) || std::any_of(s.begin(),s.end(),[](int k){return pool[k].empty();}))continue;
        std::string name;for(int k:o)name+=" "+std::to_string(k);name+=picked?" over picks":" over";for(int k:s)name+=" "+std::to_string(k);
        const auto start=[&]{
            fresh();g_test_off.clear();g_wd_extra_off.clear();
            WearSet a;for(int k:s)su_put(a,k,{piece(k,5)});
            const Outfit v=wd_merge(body(),a,false);
            if(picked)g_wear=a;
            g_wd_seen=v;
            return v;
        };
        std::string bytes=HEAD+"origin worn\n";
        for(int k:PAGES)if(k!=42)bytes+=std::find(o.begin(),o.end(),k)!=o.end()?row(k,{piece(k,1)}):row(k,{});
        const auto has=[&](const Outfit& v,int k){return contains(v,piece(k,1).h);};
        // Refused whole: the player keeps what the copy goes on wearing, piece for piece.
        auto old=start();auto opening=g_wear.kinds;
        const int n=put(bytes);++g_wd_gen;load(n);
        const auto taken=shown();
        auto now=close(opening,old,old);
        CHECK(pages(now)==pages(old),"kinds%s, refused: closing leaves%s, F5 shows%s",name.c_str(),text(pages(now)).c_str(),text(pages(old)).c_str());
        // Taken: as before, the outfit is worn alone.
        now=close(opening,old,taken);
        CHECK(pages(now)==pages(taken) && std::all_of(o.begin(),o.end(),[&](int k){return has(now,k);}),"kinds%s, taken: closing leaves%s, F5 shows%s",name.c_str(),
              text(pages(now)).c_str(),text(pages(taken)).c_str());
        // A person's own piece the game does not take now is left out, the rest goes on: what is worn in its place stays.
        for(int k:o){
            if(!wd_top_bottom(k) && !wd_full_body(k))continue;
            old=start();opening=g_wear.kinds;++g_wd_gen;load(n);
            g_test_off={piece(k,1).h};g_wd_extra_off[piece(k,1).h]={};
            const auto copy=shown();
            // The half it was for stays dressed. (Not where the rest of the outfit takes the place of what is worn there:
            // its shirt that of a dress, its bodysuit that of trousers.)
            const bool alone=std::none_of(o.begin(),o.end(),[&](int j){return j!=k && (wd_full_body(j) || (wd_top_bottom(j) && std::any_of(s.begin(),s.end(),wd_full_body)));});
            const bool top=wd_full_body(k) || k<10,low=k!=7 && (wd_full_body(k) || k>=10);
            CHECK(!has(copy,k) && (!alone || ((!top || chest(copy)) && (!low || legs(copy)))),"kinds%s without %d: worn%s",name.c_str(),k,text(pages(copy)).c_str());
            for(int j:o)if(j!=k)CHECK(has(copy,j),"kinds%s without %d: %d is not on",name.c_str(),k,j);
            now=close(opening,old,copy);
            CHECK(pages(now)==pages(copy),"kinds%s without %d: closing leaves%s, F5 shows%s",name.c_str(),k,text(pages(now)).c_str(),text(pages(copy)).c_str());
            ++cases;
        }
        std::filesystem::remove(su_outfit_file(n));
        cases+=2;
    }
    // One piece picked in F5 displaces another kind in the same way. A None the copy has carried out still counts.
    for(int k:{10,12,14}){
        fresh();g_test_off.clear();g_wd_extra_off.clear();
        Outfit old=body();for(auto i:{piece(0),piece(11),piece(15),piece(17)})old.push_back(i);
        g_wd_seen=old;
        su_put(g_wear,17,{});
        wd_replace_conflicts(g_wear,k,piece(k,1));g_wear.kinds[k]={piece(k,1)};
        if(!g_wear.has(11))g_wear.kinds[11]={};
        ++g_wd_gen;
        auto copy=old;std::erase_if(copy,[&](Item i){return i.h==piece(17).h;});
        const auto now=close({},old,copy);
        CHECK(pages(now)==pages(copy),"kind %d picked and refused: closing leaves%s, F5 shows%s",k,text(pages(now)).c_str(),text(pages(copy)).c_str());
        ++cases;
    }
    // F5 opened again before the last outfit had reached the player (0.2 s after closing, in the game on 2026-12-23), or
    // two outfits tried in one visit: the player and the copy wear different clothes when the game refuses the next one.
    // The player gets what F5 shows. Where the copy has nothing, a None takes off what the player wears; a refused piece
    // leaves it on, as in 0.42.1.
    const auto apart=[](const std::map<int,Outfit>& v){WearSet a;for(const auto& [k,row]:v)if(su_outfit_kind(k))a.kinds[k]=row;return wd_blocked_layers(a);};
    for(const auto& o:outfits)for(const auto& s:starts)for(const auto& p:starts)for(const char* mark:{"origin worn\n",""})for(bool again:{false,true}){
        const auto none=[](const std::vector<int>& v){return std::any_of(v.begin(),v.end(),[](int k){return pool[k].empty();});};
        if(none(o) || none(s) || none(p))continue;
        std::string name=*mark?"worn,":"old file,";for(int k:o)name+=" "+std::to_string(k);
        name+=" refused, F5 shows";for(int k:s)name+=" "+std::to_string(k);
        name+=again?", opened with it, the player wore":", the player wore";for(int k:p)name+=" "+std::to_string(k);
        fresh();g_test_off.clear();g_wd_extra_off.clear();
        WearSet a,b;
        for(int k:p)su_put(a,k,{piece(k,9)});
        for(int k:s)su_put(b,k,{piece(k,5)});
        const Outfit player=wd_merge(body(),a,false),copy=wd_merge(body(),b,false);
        g_wear=b;g_wd_seen=copy;
        std::string bytes=HEAD+mark;
        for(int k:PAGES)if(k!=42){
            if(std::find(o.begin(),o.end(),k)!=o.end())bytes+=row(k,{piece(k,1)});
            else if(*mark)bytes+=row(k,{});
        }
        const int n=put(bytes);++g_wd_gen;load(n);
        const auto set=g_wear.kinds;
        const auto now=pages(close(again?b.kinds:std::map<int,Outfit>{},player,copy)),f5=pages(copy),old=pages(player);
        bool right=true;
        for(int k:PAGES){
            const Outfit x=now.count(k)?now.at(k):Outfit{},y=f5.count(k)?f5.at(k):Outfit{},z=old.count(k)?old.at(k):Outfit{};
            right=right && (!y.empty() ? x==y : x.empty() || (x==z && !(set.count(k) && set.at(k).empty())));
        }
        CHECK(right,"%s: closing leaves%s, F5 shows%s",name.c_str(),text(now).c_str(),text(f5).c_str());
        CHECK(!apart(now) || apart(f5) || apart(old),"%s: closing leaves%s, which the game does not wear together",name.c_str(),text(now).c_str());
        // refused_outfit=0: the clothes worn before stay on, all of them.
        g_cfg.refused_outfit=false;
        const auto kept=pages(close(again?b.kinds:std::map<int,Outfit>{},player,copy));
        g_cfg.refused_outfit=true;
        CHECK(kept==old,"%s, switch off: closing leaves%s, worn before%s",name.c_str(),text(kept).c_str(),text(old).c_str());
        std::filesystem::remove(su_outfit_file(n));
        ++cases;
    }
    // The copy has nothing where the refused piece belongs, the player does: the hat and the trousers worn before stay on.
    // What was taken off in F5 itself (the shorts) is off.
    for(int k:{17,10,11}){
        fresh();g_test_off.clear();g_wd_extra_off.clear();
        Outfit player=body(),copy=body();
        for(auto i:{piece(0),piece(15),piece(k)})player.push_back(i);
        for(auto i:{piece(0),piece(15)})copy.push_back(i);
        if(k==17)player.push_back(piece(10)),copy.push_back(piece(10));
        g_wd_seen=player;
        const int refused=k==11?17:k;
        if(k==11)g_wear.kinds[11]={};
        g_wear.kinds[refused]={piece(refused,3)};
        ++g_wd_gen;
        const auto now=close({},player,copy);
        CHECK(contains(now,piece(k).h)==(k!=11),"kind %d, %d refused: closing leaves%s, F5 shows%s",k,refused,text(pages(now)).c_str(),text(pages(copy)).c_str());
        ++cases;
    }
    // Nails, a beard or a hair colour can be on without being listed. That is no refused piece: a hat taken off beside
    // them comes off, though the copy still has it.
    for(int k:{37,33,32}){
        if(pool[k].empty())continue;
        fresh();g_test_off.clear();g_wd_extra_off.clear();
        Outfit old=body();for(auto i:{piece(0),piece(10),piece(15),piece(17)})old.push_back(i);
        g_wd_seen=old;g_wear.kinds[17]={};g_wear.kinds[k]={piece(k,1)};++g_wd_gen;
        const auto now=close({},old,old);
        CHECK(!contains(now,piece(17).h) && contains(now,piece(0).h) && contains(now,piece(10).h),"kind %d not listed, hat taken off: closing leaves%s",k,text(pages(now)).c_str());
        ++cases;
    }
    // Never worse than in 0.42.1, where the old clothes stayed on. The game's own outfit in F5 is a pair the set's rules
    // keep apart (a dress over trousers): one of the two would be dropped and the player left without a top.
    for(bool f5:{true,false}){
        fresh();g_test_off.clear();g_wd_extra_off.clear();g_cfg.refused_outfit=f5;
        Outfit player=body(),copy=body();
        for(auto i:{piece(0),piece(11),piece(15)})player.push_back(i);
        for(auto i:{piece(8),piece(10),piece(15,2)})copy.push_back(i);
        g_wd_seen=player;g_wear.kinds[0]={};g_wear.kinds[17]={piece(17,3)};++g_wd_gen;
        const auto now=close({},player,copy);
        CHECK(pages(now)==pages(player),"a pair the rules keep apart, switch %d: closing leaves%s, worn before%s",f5,text(pages(now)).c_str(),text(pages(player)).c_str());
        ++cases;
    }
    g_cfg.refused_outfit=true;
    g_test_off.clear();g_wd_extra_off.clear();
    assert(cases>=900);
    printf("%u closes after a refused or left-out piece\n",cases);
}
int main(int argc,char** argv){
    g_dir=argv[1];
    g_stack_clothes=g_solo_preview=false;simulateSlot=g_wd_slots_done=true;
    g_wd_kits.resize(std::size(wd::PIECES));
    for(size_t i=0;i<g_wd_kits.size();++i)g_wd_kits[i].items={wd::PIECES[i].h};
    sex=1;g_cc_who=g_who_played=PERSCHAR_LUCIA;g_pe.on=g_cc.cmp=g_wear_cross=false;
    pool.resize(WD_N);
    std::map<uint32_t,int> taken;
    for(const auto& p:wd::PIECES)
        if(p.cat<WD_N && p.name && wd_fits(p,1) && wd_kind_of(p.h)==p.cat && wd_slot(p.h)==p.h && !wd_needs_state({p.h,WD_BASE}) && pool[p.cat].size()<40)
            pool[p.cat].push_back(wd_catalog_item(p.h));
    for(int a=2;a<argc;++a){  // files to load over one outfit: what is worn then (two versions compared)
        const std::string bytes=[&]{std::ifstream f(argv[a],std::ios::binary);return std::string{std::istreambuf_iterator<char>(f),{}};}();
        fresh();
        for(auto i:{piece(1),piece(12),piece(4),piece(19),piece(17),piece(22)})g_wd_seen.push_back(i);
        const int n=put(bytes);++g_wd_gen;load(n);
        printf("%s\n",text(pages(shown())).c_str());
    }
    if(argc>2)return 0;
    std::string where;
    const auto group=[&](const char* name,void(*f)()){
        const unsigned before=wrong;f();
        if(wrong>before)where+=" "+std::string(name)+" "+std::to_string(wrong-before);
    };
    group("round trips",round_trips);group("leftovers",leftovers);group("displaced",displaced);group("old files",old_files);group("one-piece and bottom",one_piece_and_bottom);
    group("GTAFits",from_gtafits);group("not certain",not_certain);group("asked again",asked_again);group("replaced",replaced);group("refused",refused);
    if(wrong){printf("FAIL %u of %u checks:%s\n",wrong,checked,where.c_str());return 1;}
    printf("PASS %u checks on %d saved outfits: worn ones come back whole and alone, files from before and GTAFits pieces undress nobody\n",checked,files);
}
"""
# A player can turn it off, and the log says what is set and what was done.
for where, needle in (('source/src/plugin.cpp', '"refused_outfit=1\\n"'), ('source/src/plugin.cpp', 'k == "refused_outfit"'), ('source/src/plugin.cpp', 'config: refused_outfit=%d'),
                      ('source/src/creator.inc', 'a piece of the set was refused - at the close %s'), ('README.md', '| `refused_outfit` |')):
    assert needle in (rig.parents[1] / where).read_text(encoding='utf-8'), needle
with TemporaryDirectory() as d:
    exe = Path(d) / 'saved_outfits'
    subprocess.run(['clang++', '-std=c++20', '-O0', '-I', str(src), '-x', 'c++', '-', '-o', str(exe)], input=code.encode(), check=True)
    (Path(d) / 'home').mkdir()
    subprocess.run([str(exe), str(Path(d) / 'home'), *sys.argv[2:]], check=True)

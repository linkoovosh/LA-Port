"""Clothes stay as the player chose them after F5: nobody is dressed a second time for nothing, and "Take off" of an
imported garment gives back what it had replaced.

Both were seen in logs of the game. A look's body layers lay under the clothes that went on her at the close; a second or
two later her look machine took them off, which is a whole second dressing (9 of the 14 late ones in the logs we have). And
an imported top taken off again left the chest bare for good: the look's own top had gone for it, and nothing brought it
back. The player and the F5 copy wear different clothes here from the start: what is worn after a close is the copy's."""
import re

from _steady_fixture import cut, faults, new, run, src

plugin = (src / "plugin.cpp").read_text()
anatomy = (src / "anatomy.inc").read_text()
bare = (src / "bare.inc").read_text()
imports = (src / "local_garment.inc").read_text()


def fn(text, start):
    return cut(text, start, "\n}\n") + "\n}\n"


def arr(name, text):
    body = text[text.index(name + "["):]
    return [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]+)u", body[body.index("{") + 1:body.index("};")])]


# a body's two halves and the layers of the game's own that belong to them (tests/anatomy.py picks them the same way)
tables, zb, fem = ((src / f).read_text() for f in ("zrox_tables.hpp", "zrox_bare.hpp", "female_colours.inc"))
upper, lower = set(arr("BODY_UPPER", tables)), set(arr("BODY_LOWER", tables))
match = [(int(a, 16), int(b, 16)) for a, b in re.findall(r"\{0x([0-9A-F]+)u,0x([0-9A-F]+)u\}", zb.split("BARE_MATCH")[1].split("};")[0])]
zone = {int(h, 16): int(z) for h, z in re.findall(r"\{0x([0-9a-f]+)u, (\d),", fem)}
UP, UP_LAYER = next((a, b) for a, b in match if a in upper and zone.get(b) == 1)
LOW, LOW_LAYER = next((a, b) for a, b in match if a in lower and zone.get(b) == 0)

common = faults + r"""
#include <algorithm>
#include <iterator>
#include <unordered_map>
#include <unordered_set>
#include "zrox_tables.hpp"
#include "zrox_bare.hpp"
#include "male_colours.inc"
#include "female_colours.inc"
struct Item{uint32_t h=0,v=0;bool operator==(const Item& o)const{return h==o.h&&v==o.v;}};
using Items=std::vector<Item>;
template<size_t N>bool in(const uint32_t(&a)[N],uint32_t h){return std::binary_search(a,a+N,h);}
bool contains(const Items& v,uint32_t h){return std::any_of(v.begin(),v.end(),[&](const Item& i){return i.h==h;});}
constexpr uint32_t PERSCHAR_LUCIA=0xD058819Fu,PERSCHAR_JASON=0x072B3FF4u,OUTFIT_MAX_ITEMS=255,INVALID_MODEL_ID=0x3FFFFF;
constexpr uint64_t DEFAULT_SOURCE_MODEL=0x95460BFDB3907738ull,WOMAN=0x1111,OTHER=0x3333,MAN=0x2222;
double g_now=100;
std::vector<std::string> lines;
void logf(const char* f,...){char b[1200];va_list v;va_start(v,f);vsnprintf(b,sizeof b,f,v);va_end(v);lines.push_back(b);if(getenv("SHOW"))puts(b);}
bool said(const char* s){return std::any_of(lines.begin(),lines.end(),[&](const std::string& l){return l.find(s)!=std::string::npos;});}
struct Cfg{
    bool enabled=true,body_meshes=true,bare_copies=true,shape=false,frame=false,custom_looks=false,still_layers=true,take_off_back=true;
    uint64_t src_model=WOMAN;int anatomy[2]={0,0};std::set<uint32_t> remove;
}g_cfg;
uint64_t g_src_active=0;
// Clothes: 0x1.. tops, 0x2.. trousers, 0x3.. a suit over both, 0x4.. shoes. Their places are read some seconds into the game.
bool places_read=true;
uint32_t wd_slot(uint32_t h){return places_read&&h<0x1000?h>>8:0;}
int wd_kind_of(uint32_t h){switch(wd_slot(h)){case 1:return 1;case 2:return 10;case 3:return 8;case 4:return 15;default:return -1;}}
bool wd_full_body(int k){return k==8;}
bool ol_clothing(uint32_t h){return h<0x1000;}
int wd_sex_of_model(uint64_t m){return m==MAN?2:m?1:0;}
Items body;              // what the played one wears
int dressings=0;         // whole outfits the game was asked to put on
"""

look = common + r"""
constexpr uint32_t UP=@UP@,UP_LAYER=@UP_LAYER@,LOW=@LOW@,LOW_LAYER=@LOW_LAYER@,PV=zb::PLAIN_VARIANT;
bool full_pick(uint32_t,uint64_t){return false;}
bool full_pending(uint32_t){return false;}
bool g_bs_on=false;struct{uint64_t model=0;uint32_t who=0;}g_bs;
struct{uint32_t who=0;uint64_t model=0;}g_ol;
bool ol_on(){return false;}
struct IdOut{uint32_t v[2]{1,1};};
bool model_outfit_loaded(uint32_t,const IdOut&){return true;}
uint32_t coll_new(){return 7;}
bool coll_valid(uint32_t c){return c==7;}
bool coll_insert(uint32_t,uint32_t,uint32_t){return true;}
void coll_release(uint32_t){}
int g_tag=0;
int bn_tag_on(uint64_t){return g_tag;}
void bn_tag_set(uint64_t,bool on){g_tag=on;}
struct Site{uint32_t rva;std::vector<uint8_t> bytes;};
namespace body_preset{bool body_of(uint32_t,int&,uint64_t&){return false;}}
@BARE@
@LAYERS@
// ---- the look machine around its compare
bool src_clothes(){return true;}
bool src_default(){return false;}
bool is_wearable(uint32_t h){return h<0x1000;}
bool is_old(uint32_t){return false;}
bool wd_main_set_piece(uint32_t,uint32_t){return false;}
bool wd_main_set_kind(uint32_t,uint32_t){return false;}
std::unordered_set<uint32_t> g_nostick,g_stuck;
@CONVERGED@
constexpr uint32_t HEAD=0x5000,HAIR=0x5100,HAIR2=0x5200;
Items own={{HEAD,0},{HAIR,0},{UP,PV},{LOW,PV}};   // the look's own pieces
Items want_from(const Items& now){
    Items w=own;
    for(const auto& i:now)if(ol_clothing(i.h))w.push_back(i);  // retain_layers: the clothes are those she wears
    const int sex=bn_lucia_sex();
    bn_dress(w,&now,PERSCHAR_LUCIA,sex?sex:1,sex?g_cfg.src_model:0,"Lucia");
    return w;
}
std::string dump(const Items& v){std::string s;char b[16];for(const auto& i:v)snprintf(b,sizeof b,"%08x ",i.h),s+=b;return s;}
void noshow_seed(uint64_t,int,const Items&){}
void noshow_note(uint64_t,int,const Items&){}
struct{bool on=false,look_in=false;uintptr_t ptr=0;}g_subj;
bool full_reselect(uint32_t){return false;}
struct{uintptr_t submitted=0;}g_lc;
bool gt_same_clothes(const Items&,const Items&){return true;}
bool gt_handles(const Items&){return false;}
bool src_lost_fresh(){return false;}
namespace story_body{struct LookProof{static LookProof from(const Items&){return {};}bool mismatch(const Items&)const{return false;}};}
std::string g_last_want_dump;std::vector<std::pair<std::string,double>> g_want_recent;
int g_fail_streak=0,g_dress_waited=0;uint32_t g_src_head=HEAD,g_old_word=0,g_old_hold=0;double g_next=0;bool g_applied_once=false;
void old_release(){}
bool dress(int,const Items& w,const char*){++dressings;body=w;return true;}
void machine(){
    static int head_rounds=0;
    const int ped=1;const uintptr_t pptr=0x5000;
    if(g_now<g_next)return;
    g_next=g_now+0.5;
    const auto now=body;
    const auto want=want_from(now);
@STEP@
}
void go(double s){for(const double end=g_now+s;g_now<end;g_now+=0.05)machine();}
// F5 closes: what the copy wears goes on the player, in one write
void close_with(Items copy){++dressings;body=std::move(copy);}
Items with(Items clothes,bool layers){
    Items v=own;
    v.insert(v.end(),clothes.begin(),clothes.end());
    if(layers)for(const uint32_t h:{UP_LAYER,LOW_LAYER,uint32_t(BN_HAIR)})v.push_back({h,PV});
    return v;
}
bool layers_on(){return contains(body,UP_LAYER)&&contains(body,LOW_LAYER);}
int main(int,char** a){
    const std::string name=a[1];
    for(const auto& p:zb::BARE_OWNERS){BnOwner o;o.name=p.b;o.word=1;g_bn_owners.push_back(o);}
    g_bn_state=1;
    body=with({{0x101,0},{0x201,0},{0x401,0}},false);
    go(2);
    if(dressings){printf("not a calm start: dressed %d times\n",dressings);return 1;}
    const Items copy={{0x102,0},{0x202,0},{0x402,0}};      // other clothes on the F5 copy than on her
    const auto clothes=[&]{return contains(body,0x102)&&contains(body,0x202)&&contains(body,0x402)&&!contains(body,0x101)&&!contains(body,0x201);};
    const auto done=[&](int n,const char* wrong){
        if(!clothes()){puts("she does not wear what the copy wore");return 1;}
        if(dressings!=n){printf("%s: dressed %d times\n",wrong,dressings);return 1;}
        return 0;
    };
    if(name=="close"){               // the copy had been bare for a while: the layers still lie under its clothes
        close_with(with(copy,true));go(30);
        return done(1,"F5 is closed, and she is put into the same clothes once more");
    }
    if(name=="late_places"){         // F5 closed before Modmee knew the places of the game's pieces
        places_read=false;close_with(with(copy,true));go(1);
        places_read=true;go(30);
        return done(1,"the places of the pieces are read, and she is dressed once more for it");
    }
    if(name=="hair"){                // another piece differs as well: one dressing puts all of it right
        auto worn=with(copy,true);std::erase_if(worn,[](Item i){return i.h==HAIR;});worn.push_back({HAIR2,0});
        close_with(worn);go(30);
        if(!contains(body,HAIR)||contains(body,HAIR2)||layers_on()){puts("a real difference was not put right");return 1;}
        return done(2,"a real difference");
    }
    if(name=="bare"){                // no top: the body is seen, its layers belong on it
        close_with(with({{0x202,0},{0x402,0}},false));go(30);
        if(!layers_on()){puts("a body that is seen lacks its layers");return 1;}
        if(dressings!=2){printf("dressed %d times\n",dressings);return 1;}
        // and dressed again, they may stay: nobody sees them
        close_with(with(copy,true));go(30);
        return done(3+(@NEW@?0:1),"dressed again over it");
    }
    if(name=="chosen"){              // the body chosen on the Anatomy rows: as it was, those pieces are asked for by name
        g_cfg.anatomy[0]=2;close_with(with(copy,true));go(30);
        return !layers_on()||done(1,"chosen by hand and worn");
    }
    if(name=="old"){                 // modmee.ini still_layers=0
        g_cfg.still_layers=false;close_with(with(copy,true));go(30);
        if(layers_on()){puts("still_layers=0 is not 0.42.2");return 1;}
        return done(2,"still_layers=0 is not 0.42.2");
    }
    return 2;
}
"""

off = common + r"""
namespace vise{struct NativeHandle{uint64_t lo=0,hi=0;bool valid()const{return lo||hi;}};}
bool alive=true;
vise::NativeHandle real_player_ped(){return {alive?7ull:0ull,0};}
Items capture(vise::NativeHandle){return body;}
bool g_dress_soft=false;
std::set<uint32_t> refused;   // pieces the game does not take now
bool dress(vise::NativeHandle,const Items& w,const char*){
    if(!g_dress_soft){puts("not a soft request");exit(1);}
    if(std::any_of(w.begin(),w.end(),[](const Item& i){return refused.count(i.h);}))return false;
    ++dressings;body=w;return true;
}
uint32_t g_who_played=PERSCHAR_LUCIA;
enum class Stage{Init,Ready};Stage g_stage=Stage::Ready;
bool brings=true,whole=false;                      // the look goes with its person's clothes; a whole pick
bool src_clothes(){return brings;}
bool full_pick(uint32_t,uint64_t){return whole;}
bool src_never(uint32_t){return false;}
Items g_src_items={{0x5000,0},{0x101,0},{0x201,0}};
struct{uint32_t who=PERSCHAR_JASON;uint64_t model=0;}g_ol;
bool ol_on(){return g_ol.model!=0;}
bool ol_cross(){return g_ol.model&&wd_sex_of_model(g_ol.model)==1;}
const Items& person_cloth(uint64_t){static const Items c={{0x105,0},{0x205,0}};return c;}
namespace ai{
struct Added{uint32_t kit=0;std::string label;uint32_t place=0,v=0;bool in_cat=true;};
std::vector<Added> g_items;
Added* added(uint32_t h){for(auto& a:g_items)if(a.kit==h)return &a;return nullptr;}
@PUT@
}
Items rest(){Items r;for(const auto& i:body)if(wd_slot(i.h)==1)r.push_back(i);return r;}
std::string tops(){std::string s;char b[16];for(const auto& i:rest())snprintf(b,sizeof b,"%x ",i.h),s+=b;return s;}
int is(const char* want,const char* wrong){if(tops()==want)return 0;printf("%s: on the chest is \"%s\", not \"%s\"\n",wrong,tops().c_str(),want);return 1;}
int main(int,char** a){
    const std::string name=a[1];
    using namespace ai;
    // imports: two tops, a pair of trousers, a suit
    g_items={{0x181,"imported top",1},{0x182,"second top",1},{0x281,"imported trousers",2},{0x381,"imported suit",3}};
    const auto wear=[](uint32_t h,uint32_t without=0){return put(*added(h),true,without);};
    const auto take=[](uint32_t h){return put(*added(h),false);};
    // F5 is closed: the copy's clothes are on her, other ones than she wore before
    body={{0x5000,0},{0x101,0},{0x201,0},{0x401,0}};
    body={{0x5000,0},{0x102,3},{0x202,0},{0x402,0}};
    if(name=="top"){
        if(!wear(0x181)||is("181 ","worn"))return 1;
        if(!take(0x181)||is("102 ","an imported top is taken off"))return 1;
        if(body.size()!=4||std::find(body.begin(),body.end(),Item{0x102,3})==body.end()){puts("not the piece she wore, in its colour");return 1;}
        return dressings==2?0:(printf("dressed %d times\n",dressings),1);
    }
    if(name=="two"){                 // a second import over the first: the clothes come back, not the first import
        wear(0x181);wear(0x182);
        if(is("182 ","the second one worn"))return 1;
        take(0x182);
        if(is("102 ","the second import is taken off"))return 1;
        wear(0x181);wear(0x181);take(0x181);     // "Wear" pressed twice
        return is("102 ","worn twice and taken off");
    }
    if(name=="given_up"){            // the garment did not show its picture: its plain sister took its place (retire)
        wear(0x181);wear(0x182,0x181);take(0x182);
        return is("102 ","the plain one is taken off");
    }
    if(name=="old_import"){          // worn since before this start: what the look brings along for the place
        body={{0x5000,0},{0x181,0},{0x202,0}};take(0x181);
        if(is("101 ","an import from an earlier start"))return 1;
        body={{0x5000,0},{0x181,0},{0x202,0}};brings=false;take(0x181);
        if(is("","her own clothes, nobody knows which"))return 1;
        // on him: a look that brings its person's clothes, then his own
        g_who_played=PERSCHAR_JASON;g_ol.model=WOMAN;body={{0x5000,0},{0x181,0}};take(0x181);
        if(is("105 ","a look of the other sex on him"))return 1;
        g_ol.model=0;body={{0x5000,0},{0x181,0}};take(0x181);
        return is("","his own clothes, nobody knows which");
    }
    if(name=="look_changed"){        // another look since: not the old one's top
        wear(0x181);g_cfg.src_model=OTHER;g_src_items={{0x5000,0},{0x109,0}};take(0x181);
        return is("109 ","the look was changed meanwhile");
    }
    if(name=="covered"){             // something else covers the place by now, or nothing was there before
        wear(0x181);body.push_back({0x301,0});take(0x181);
        if(is("","a suit is worn by now"))return 1;
        body={{0x5000,0},{0x202,0}};wear(0x181);take(0x181);
        if(is("","the chest was bare before"))return 1;
        body={{0x5000,0},{0x102,0}};wear(0x181);body.push_back({0x103,0});take(0x181);
        return is("103 ","another top is on already");
    }
    if(name=="refused"){             // the game does not take the piece now: the import comes off all the same
        wear(0x181);refused.insert(0x102);
        if(!take(0x181)||contains(body,0x181)){puts("the import cannot be taken off any more");return 1;}
        if(is("","refused"))return 1;
        if(@NEW@&&!said("did not take what 'imported top' had replaced")){puts("nothing in the log");return 1;}
        body={{0x5000,0},{0x202,0}};
        if(take(0x181)||(alive=false,take(0x181))){puts("not worn, or nobody there, and asked for all the same");return 1;}
        return 0;
    }
    if(name=="old"){                 // modmee.ini take_off_back=0
        g_cfg.take_off_back=false;wear(0x181);take(0x181);
        return is("","take_off_back=0 is not 0.42.2");
    }
    return 2;
}
"""
layers = (cut(bare, "bool bn_sorted(", "constexpr uint32_t RVA_BN_TAG_SET") + cut(bare, "bool g_bn_tag_pending", "void bn_tick()") + fn(bare, "int bn_ask(")
          + fn(bare, "bool bn_insertable(") + cut(bare, "constexpr uint64_t BN_STORY_LUCIA", "// ---- Naked puts")
          + cut(bare, "bool bn_owner_loaded(", "bool bn_story_owner(") + cut(bare, "bool bn_layer_ready(", "// Adds the body's layers"))
step = cut(plugin, "    std::vector<Item> missing, extra;\n    const uint64_t look_model", "    if (g_cfg.shape) {\n        do_shape(pptr);\n        g_shape_hold = pptr;")
converged = cut(plugin, "bool converged(const std::vector<Item>& now", "// Frame size. Every character model")
put = cut(imports, "// take_off_back: what each import took off" if new else "// the played one: its pieces now with (on) or without (off)", "void remove(const std::string& arg)")
for key, text in (("@BARE@", layers), ("@LAYERS@", cut(anatomy, "std::mutex g_bn_mx;", "// bn_tick: while a list")), ("@CONVERGED@", converged), ("@STEP@", step),
                  ("@UP@", f"{UP:#x}u"), ("@UP_LAYER@", f"{UP_LAYER:#x}u"), ("@LOW@", f"{LOW:#x}u"), ("@LOW_LAYER@", f"{LOW_LAYER:#x}u")):
    look = look.replace(key, text)
off = off.replace("@PUT@", put)
flag = str(new).lower()
run({"steady_dress": (look.replace("@NEW@", flag), [(s,) for s in ("close", "late_places", "hair", "bare", "chosen", "old")]),
     "steady_take_off": (off.replace("@NEW@", flag), [(s,) for s in ("top", "two", "given_up", "old_import", "look_changed", "covered", "refused", "old")])},
    ("-DMODMEE_ANATOMY",))
print("PASS clothes stay as they were chosen: no second dressing after F5, and Take off gives back what an import had replaced")

"""Exercise the live F5-to-player colour handoff with simulated game materials."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

src = Path(__file__).resolve().parents[1] / "source" / "src"
body = (src / "garment_rgb.inc").read_text()
session = body[body.index("std::vector<Choice> choices;"):body.rindex("} // namespace clothing_rgb")]
plugin = (src / "plugin.cpp").read_text()
shop = (src / "shopui.inc").read_text()
hsv = shop[shop.index("SuCol su_hsv("):shop.index("\n}", shop.index("SuCol su_hsv("))+2]
colours = (src / "material_colours.inc").read_text()
colour = colours[colours.index("struct Colour {"):colours.index("    void draw(", colours.index("struct Colour {"))]
guard = plugin[plugin.index("bool clothing_rgb::eligibleWorld()"):]
guard = guard[:guard.index("\n}\n") + 3].replace("clothing_rgb::eligibleWorld", "eligibleWorld")  # this function only
code = r"""
#include "garment_rgb.hpp"
#include "core/material.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
constexpr int P_WHO=1;
struct {bool open=true; int page=1; bool cmp=false; int top=0,sel=0;std::string search;} g_cc;
int cc_wd_index(int page){return page;}
int g_wd_sel[5]{};
int wd_kind_of(uint32_t){return 0;}
struct CcRow {bool on=true; uint32_t dye_item=10; int dye_rgb=-1,dye_h=0,dye_s=0,dye_v=0;};
struct CcView {std::string keys;std::vector<std::string> labels;uint32_t dye_session=0;std::vector<CcRow> rows;};
struct SuCol {float r,g,b,a;};
""" + hsv + r"""
struct Piece {std::string label;};
Piece hoodie{"Basic zipped hoodie"};
namespace wd { Piece PIECES[]={hoodie,hoodie}; }
Piece* wd_find(uint32_t h){return h==12 ? wd::PIECES : h==10 ? wd::PIECES+1 : nullptr;}
struct Kit {std::vector<uint32_t> items;};
std::vector<Kit> g_wd_kits={{{10,13}}};
std::vector<uint32_t> g_wd_seen={10,11};
bool contains(const std::vector<uint32_t>& v,uint32_t h){return std::find(v.begin(),v.end(),h)!=v.end();}
struct {bool active=false;bool current()const{return active;}}g_wd_fitting;
Piece* wd_extra(uint32_t){return nullptr;}
std::string wd_label(Piece p){return p.label;}
std::string cc_upper(std::string s){return s;}
std::vector<int> g_wd_strip_kinds;
void cc_row(CcView& v,int,const std::string& label,int=0,int=0,const std::string& = {}){v.labels.push_back(label);}
namespace material_rgb {
int garmentTrack=17, garmentHost=P_WHO;
bool garmentPage=true;
""" + colour + r"""
void draw(CcView& v,const std::string& name,int){v.labels.push_back(name);}} garment;
bool clothes(){return g_cc.page==3 || g_cc.page==4;}
bool garmentActive(){return garmentPage && garmentHost==g_cc.page && (g_cc.page==P_WHO||clothes());}
}
namespace clothing_rgb {
constexpr int next=973, prev=976, apply=974, reset=975, toggle=972;
uint32_t g_cc_who=7, g_who_played=7, g_wd_gen=1;
struct {int kind=-1;} g_clothcolour;
struct {bool on=false;} g_pe;
double g_now=1;
bool g_load_screen=false, g_load_now=false, saving=false;
bool& open=material_rgb::garmentPage;
int revision=1, calls=0;
uint32_t session=1;
void prime();
std::string g_cc_note;
std::vector<Snapshot> worn;
std::vector<Preview> edits;
size_t current=0;
bool busy(){return saving;}

uintptr_t actor(){return 1;}
uintptr_t real_player_ptr(){return 2;}
struct CcDoll {enum State {Off,On} st=Off;} g_doll;
struct {bool on=false;double since=0;} g_subj;
uint32_t g_load_over_gen=0;
struct {bool pending=false;} g_cc_release;
bool g_bs_on=false;
uintptr_t g_doll_leaving=0;
bool ch_hold(){return false;}
bool activity_holds_target(uint32_t){return false;}
bool who_fresh(){return true;}
""" + guard + r"""
bool profile(){return true;}
void keep(const std::vector<Choice>&){}
void recall(std::vector<Choice>&){}
enum PieceStage:int{stLayered=0,stForced,stLists,stNotReady,stNoPreset,stFields,stNoTable,stNoBlock,stKeptBlock};
int censusStage=-1, anyBits=0;
int stageOf(uint32_t){return censusStage;}
const char* stageName(int){return "stub";}
bool anyRoute(int bit){return (anyBits&bit)!=0;}
void logf(const char*,...){}
bool safe_read(uintptr_t a,void* p,size_t n){memcpy(p,(void*)a,n);return true;}
Snapshot doll,player;
bool ignored=false;
bool sample(uintptr_t ped,unsigned slot, Snapshot& s){
    auto& a=ped==1?doll:player;
    if(a.g.slot!=slot)return false;
    s=a;
    return true;
}
bool invoke(const Garment& g,uintptr_t arg){
    auto& a=g.actor==1?doll:player;
    ++calls;
    if(ignored)return true;
    // Restore: the piece's own preset, or (no preset, route 2) the default block 0.
    if(arg==g.preset){a.offset=g.preset?3840:0;return true;}
    uintptr_t tab=0,param=0;
    safe_read(arg+8,&tab,8);
    safe_read(tab+0x80,&param,8);
    Parameter entry{};
    safe_read(param,&entry,sizeof entry);
    a.offset=0x1000000+unpack(entry.value);
    return true;
}
""" + session + r"""
}
#include "garment_live.inc"
namespace clothing_rgb {
void advance(int n=3){while(n--){g_now+=1;sync();}}
void edit(int action){
    worn={doll};
    g_now++;
    press(action,revision);
}
void check(){
    std::array<uint8_t,0x1d8> outer{};
    std::array<uint8_t,0x100> inner{};
    doll.params={{tile,0xff212121,0,0,0}};
    auto &g=doll.g;
    g.actor=1;g.slot=5;g.size=1;g.item=10;g.place=11;g.piece=50;
    g.preset=uintptr_t(outer.data());g.table=uintptr_t(inner.data());
    g.colours=uintptr_t(doll.params.data());
    memcpy(outer.data()+8,&g.table,8);memcpy(inner.data()+0x7c,&g.size,4);
    memcpy(inner.data()+0x80,&g.colours,8);
    doll.offset=3840;player=doll;player.g.actor=2;player.g.slot=14;
    g_cc.page=4;open=false;worn.clear();
    CcView missing;
    assert(!clothesPanel(missing) && missing.labels.empty());
    press(toggle,revision);assert(!open);
    worn={player};
    assert(!clothesPanel(missing) && missing.labels.empty());
    worn={doll};fault=true;
    assert(!clothesPanel(missing) && missing.labels.empty());
    fault=false;
    CcView accessories;
    assert(!clothesPanel(accessories) && accessories.labels.empty());
    press(toggle,revision);accessories={};
    assert(clothesPanel(accessories) && accessories.labels.front()=="Back to accessories");
    press(toggle,revision);assert(!open && !calls);
    g_cc.page=3;open=false;worn={doll};
    CcView menu;
    assert(!clothesPanel(menu) && menu.labels.empty());
    press(toggle,revision);menu={};
    assert(clothesPanel(menu) && menu.labels.size()==4);
    assert(menu.labels[0]=="Back to clothes" && menu.labels[1]==hoodie.label);
    assert(menu.labels[2]=="Colour" && menu.labels[3]=="Done");
    press(toggle,revision);menu={};
    assert(!clothesPanel(menu) && !open && calls==0);
    press(toggle,revision);
    material_rgb::garment.rgb=0xff0018;
    saving=true;edit(apply);assert(!calls);
    saving=false;edit(apply);assert(calls==1 && choices.size()==1);
    menu={};assert(clothesPanel(menu) && menu.labels.back()=="Restore original colour");
    g_cc.page=P_WHO;open=false;press(toggle,revision);
    assert(material_rgb::garmentHost==P_WHO && open);
    g_cc.open=false;
    saving=true;advance();saving=false;
    // An idle NPC list can retain an unrelated pointer long after the copy goes.
    g_doll.st=CcDoll::On;advance();g_doll.st=CcDoll::Off;
    g_cc_release.pending=true;advance();g_cc_release.pending=false;
    g_doll_leaving=real_player_ptr();advance();assert(calls==1);
    g_doll_leaving=actor();assert(eligibleWorld());
    g_who_played=9;advance();g_who_played=7;
    player.g.item=11;advance();player.g.item=10;player.g.piece=51;
    advance(1);assert(calls==1);
    ++g_load_over_gen;
    advance(1);assert(calls==1 && choices[0].pending);
    ignored=true;advance(1);ignored=false;
    assert(calls==2 && choices[0].pending && player.offset==3840);
    advance(1);assert(calls==3 && !choices[0].pending && player.offset==0x1ff0018);
    advance(100);assert(calls==3);
    for(int visit=0;visit<12;++visit){
        g_cc.open=true;doll.offset=3840;edits.clear();
        advance();assert(doll.offset==player.offset && edits.size()==1);
        g_cc.open=false;advance();
    }
    g_cc.open=true;
    material_rgb::garment.rgb=0x0995f5;
    edit(apply);assert(doll.offset==0x10995f5&&player.offset==0x1ff0018);
    edit(reset);assert(doll.offset==3840);
    g_cc.open=false;advance();assert(player.offset==3840&&choices.empty());
    g_pe.on=true;g_cc.open=true;material_rgb::garment.rgb=0x0995f5;edit(apply);
    assert(choices.empty()&&doll.offset==0x10995f5);
    edit(reset);assert(doll.offset==3840);
    g_pe.on=false;material_rgb::garment.rgb=0x0995f5;edit(apply);g_cc.open=false;advance();
    assert(player.offset==0x10995f5);
    g_cc.open=true;edit(reset);
    player.offset=7680;
    auto before=calls;g_cc.open=false;advance();
    assert(choices.empty()&&player.offset==7680&&calls==before);
    g_cc.open=true;g_cc.page=3;open=false;g_pe.on=false;
    edits.clear();choices.clear();doll.offset=3840;worn={doll};current=0;g_now+=5;
    CcView card;card.rows.resize(4);card.rows[1].dye_item=11;card.rows[2].on=false;card.rows[3].dye_item=0;
    decorate(card);auto& row=card.rows.front();
    assert(card.dye_session==session && row.dye_rgb>=0);
    for(int i=1;i<4;++i) assert(card.rows[i].dye_rgb<0);
    auto drag=[&](int hue){cardColour(row,false,(hue<<14)|(100<<7)|100);processLive();};
    drag(240);assert(calls==before+1 && doll.offset==0x10000ff);
    drag(0);drag(60);drag(120);assert(calls==before+1);
    g_now+=.11;processLive();assert(calls==before+2 && doll.offset==0x100ff00);
    drag(240);++session;g_now+=.2;processLive();assert(calls==before+2);
    drag(120);assert(calls==before+2);
    cardColour(row,false,(100<<7)|100);assert(pending.generation);++g_load_over_gen;g_now+=.2;processLive();assert(calls==before+2);
    cardColour(row,false,(100<<7)|100);assert(pending.generation);++g_wd_gen;g_now+=.2;processLive();assert(calls==before+2);
    puts("PASS material generation change, ignored renderer request and delayed wheel cancellation");
    cardColour(row,true,0);processLive();
    assert(open && material_rgb::garment.rgb==0x00ff00 && calls==before+2);
    material_rgb::garment.rgb=0x123456;processLive();assert(doll.offset==0x1123456);
    material_rgb::garment.rgb=0x806040;processLive();assert(calls==before+3);
    processLive(true);assert(doll.offset==0x1806040 && calls==before+4);
    material_rgb::garment.rgb=0xffffff;processLive();++g_cc_who;g_now+=.3;processLive();--g_cc_who;
    assert(calls==before+4);
    edit(reset);processLive();assert(doll.offset==3840 && calls==before+5);
    press(toggle,revision);assert(!open);
    worn.clear();requestCard(10,0);processLive();assert(!open && requested.item);
    worn={doll};saving=true;processLive();assert(!open);
    saving=false;processLive();assert(open && !requested.item && g_cc.sel==2);
    press(toggle,revision);assert(!open);
    requestCard(12,0);saving=true;g_now+=4;processLive();assert(requested.item && !open);
    saving=false;g_wd_fitting.active=true;g_now+=4;processLive();assert(requested.item && !open);
    g_wd_fitting.active=false;processLive();assert(open && !requested.item);
    press(toggle,revision);assert(!open);
    worn.push_back(doll);worn.back().g.item=13;
    assert(locate(12)==worn.size() && locate(10)==0);
    worn.pop_back();
    requestCard(11,0);processLive();assert(!open);
    g_now+=3.01;processLive();assert(!open && !requested.item && g_cc_note.find("No editable")!=std::string::npos);
    requestCard(10,0);++g_load_over_gen;processLive();assert(!open && !requested.item);
    requestCard(10,0);++g_wd_gen;processLive();assert(!open && !requested.item);
    requestCard(10,0);++g_cc_who;processLive();--g_cc_who;assert(!open && !requested.item);
    requestCard(10,0);g_cc.page=4;processLive();assert(!open && !requested.item);
    requestCard(10,0);processLive(true);assert(!open && !requested.item);
    assert(calls==before+5);
    puts("PASS per-card fitting, unsupported and stale cards, closed panel has no global picker");
    puts("PASS inline and expanded live colour, coalescing, reset, stale owner and garment");
    puts("PASS Clothes panel, F5 colour handoff, 12 reopens, repeated edits, NPC isolation, save and stale restore guards");
}
}
int main(){clothing_rgb::check();}
"""
with TemporaryDirectory() as tmp:
    runner = Path(tmp) / "session"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-g", "-Isource/src",
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-no-pie", "-x", "c++", "-", "-o", str(runner)], cwd=src.parents[1],
                   input=code, text=True, check=True)
    subprocess.run([str(runner)], check=True)

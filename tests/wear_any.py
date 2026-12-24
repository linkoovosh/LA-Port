#!/usr/bin/env python3
"""Test the wardrobe fit option.

The real wd_garment_arg (wear.inc) over stand-ins: with wear_any=1 a garment made for the other body with no cut of
this body's goes on as it is (no "No matching fit"); a matching cut is still preferred; a piece with no kit is still
refused (nothing to put on); wear_any=0 is as before. Plus wiring: the ini key, the list for anyone, people's outfits and
stock pieces without a sex filter, the wardrobe note."""
import pathlib, re, subprocess, sys, tempfile

root = pathlib.Path(__file__).resolve().parents[1]
src = root / 'source' / 'src'
wear = (src / 'wear.inc').read_text()
wear_ui = (src / 'wear_ui.inc').read_text()
creator = (src / 'creator.inc').read_text()
plugin = (src / 'plugin.cpp').read_text()


def fn(text, head):
    i = text.index(head)
    j = text.index('{', i)
    d = 0
    for k in range(j, len(text)):
        d += text[k] == '{'
        d -= text[k] == '}'
        if d == 0:
            return text[i:k + 1]
    raise SystemExit('unbalanced ' + head)


assert "int layered_clothing = 0;" in plugin
assert r'"layered_clothing=0\n"' in plugin
assert "bool g_stack_clothes = false;" in wear
checks = 0


def must(text, s, what):
    global checks
    if s not in text:
        raise SystemExit('FAIL wiring: ' + what)
    checks += 1


must(plugin, 'else if (k == "wear_any") c.wear_any = on;', 'ini key read')
must(plugin, 'bool wear_any = true;', 'on by default')
must(plugin, '"wear_any=1\\n"', 'default ini has it')
must(plugin, 'g_wd_wear_any = g_cfg.wear_any;', 'config reaches the wardrobe')
must(fn(wear_ui, 'int wd_ui_sex()'), 'return g_wd_wear_any ? 0 : wd_clothing_body();', 'clothes honour the saved preference')
must(wear_ui, 'return !g_pe.on && body && (g_wd_wear_any || wd_fits_sex(x.sex, body));', 'stock pieces listed for anyone')
must(wear_ui, '(g_wd_wear_any || wd_fits_sex(x.sex, body)) && x.h == s.item', 'stock pieces go on anyone')
must(wear_ui, 'else if (page != 3 && !wheel)', 'old browse control cannot override the clothes filter')
must(wear_ui, 'if (page == 3)\n        wd_clothes_filter_row(v);', 'clothes filter remains accessible in both modes')
must(creator, 'case A_WD_CLOTHES_FILTER:\n        wd_clothes_filter_press(chip);', 'clothes choice reaches handler')
must(creator, 'if (!g_wd_wear_any && !wd_fits_sex(x.sex, sex))', "people's outfits: their whole outfit")
must(creator, "if ((!g_wd_wear_any && !wd_fits_sex(o.sex, body))", "people's outfits listed for anyone")
if 'did not fit' in fn(wear_ui, 'bool wd_check_fitting('):
    raise SystemExit('FAIL wiring: the wardrobe still says a piece did not fit')
checks += 1

garg = fn(wear, 'int wd_garment_arg(int arg, int body)')
CPP = r'''
#include <cstdint>
#include <cstdio>
#include <map>
#include <vector>
namespace wd { struct Piece { uint16_t name; uint8_t cat, var, sex; }; }
// catalog: 0 a men's shirt with a women's cut (1), 2 a men's-only jacket, 3 a women's top, 4 a men's shirt with no kit,
// 5 a nameless men's piece
wd::Piece PIECES_[] = {{10, 1, 0, 1}, {10, 1, 0, 2}, {11, 3, 0, 1}, {12, 1, 0, 2}, {13, 1, 0, 1}, {0, 1, 0, 1}};
namespace wd { Piece* const PIECES = PIECES_; constexpr size_t N = 6; }
struct WdExtra { uint32_t h; uint8_t sex; };
std::vector<WdExtra> g_wd_extra = {{0x500, 1}, {0x501, 2}};
constexpr int WD_XARG = 100000;
bool g_wd_wear_any = true;
bool wd_garment(int k) { return k >= 0 && k <= 16; }
bool wd_arg_ok(int a) { return (a >= 0 && a < int(wd::N)) || (a >= WD_XARG && a < WD_XARG + int(g_wd_extra.size())); }
bool wd_arg_extra(int a) { return a >= WD_XARG; }
int wd_arg_kind(int a) { return a >= WD_XARG ? 1 : wd::PIECES[a].cat; }
inline bool wd_fits_sex(uint8_t piece_sex, int sex) { return piece_sex == 0 || sex == 0 || (sex == 2 && piece_sex == 1) || (sex == 1 && piece_sex == 2); }
bool wd_fits(const wd::Piece& p, int sex) { return wd_fits_sex(p.sex, sex); }
bool wd_usable(const wd::Piece& p) { return &p - wd::PIECES != 4; }
bool wd_extra_usable(uint32_t) { return true; }
// range-for over wd::PIECES in the real code
namespace wd { inline Piece* begin_() { return PIECES; } }
''' + garg.replace('for (const auto& q : wd::PIECES)', 'for (const auto& q : PIECES_)') + r'''
int fails = 0, n = 0;
void expect(bool ok, const char* what) { ++n; if (!ok) { ++fails; printf("FAIL %s\n", what); } }
int main()
{
    const int WOMAN = 1, MAN = 2;
    expect(wd_garment_arg(0, MAN) == 0, "a man's shirt on a man: itself");
    expect(wd_garment_arg(0, WOMAN) == 1, "a man's shirt on a woman: her cut of it (Matching fit)");
    expect(wd_garment_arg(2, WOMAN) == 2, "wear_any: a man's jacket with no women's cut goes on Lucia as it is");
    expect(wd_garment_arg(3, MAN) == 3, "wear_any: a women's top goes on Jason as it is");
    expect(wd_garment_arg(5, WOMAN) == 5, "wear_any: a nameless men's piece goes on as it is");
    expect(wd_garment_arg(4, WOMAN) == -1, "a piece with no kit: still nothing to put on");
    expect(wd_garment_arg(WD_XARG + 0, WOMAN) == WD_XARG + 0, "wear_any: a man's own piece (people) on Lucia");
    g_wd_wear_any = false;
    expect(wd_garment_arg(2, WOMAN) == -1, "wear_any=0: as before, no matching fit");
    expect(wd_garment_arg(3, MAN) == -1, "wear_any=0: a women's top refused on Jason");
    expect(wd_garment_arg(0, WOMAN) == 1, "wear_any=0: the matching cut still used");
    expect(wd_garment_arg(WD_XARG + 0, WOMAN) == -1, "wear_any=0: a man's own piece refused on Lucia");
    printf("wear_any: %d checks, %d failed\n", n, fails);
    return fails != 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    c = pathlib.Path(d) / 'w.cpp'
    c.write_text(CPP)
    exe = pathlib.Path(d) / 'w'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-Wall', '-fsanitize=address,undefined', str(c), '-o', str(exe)], check=True)
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    print(r.stdout.strip())
    if r.returncode:
        sys.exit('FAIL wear_any behaviour')
# Compile the real filter controls, config writer and garment eligibility against
# a tiny catalogue. Exercise the Settings entry as well as the Clothes row.
filtercode = r'''
#include <cmath>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <vector>
#include <string>
#include <algorithm>
#include <iterator>
#include <atomic>
#include <map>
#define MM_BASE "modmee"
#define MM_NAME "modmee"
#define MOVEFILE_REPLACE_EXISTING 1
std::filesystem::path g_dir=".";
double g_cfg_check=0,g_now=0;
int g_cfg_time=0;
bool deny=false;
void logf(const char*,...){}
using DWORD=unsigned long;
constexpr DWORD ERROR_FILE_NOT_FOUND=2,ERROR_PATH_NOT_FOUND=3;
DWORD GetLastError(){return 2;}
FILE* _wfopen(const char* p,const wchar_t* m){return fopen(p,m[0]=='r'?"rb":"wb");}
bool MoveFileExW(const char* src,const char* dst,int){return !deny && !std::rename(src,dst);}
std::string trim(std::string s){
    auto i=s.find_first_not_of(" \r\n\t");
    return i==s.npos?"":s.substr(i,s.find_last_not_of(" \r\n\t")-i+1);
}
bool g_wd_wear_any=true,g_wd_all=false,g_wd_keep_search=false;
bool v2=false;
bool dv2_on(){return v2;}
int orig=2,copied=0;
uint32_t g_cc_who=12;
struct {bool on=false;} g_pe;
struct {int page=3,top=0;bool cmp=false;std::string search="jacket";}g_cc;
struct {int kind=-1;}g_clothcolour;
std::string g_cc_note;
int wd_body_sex(){return orig;}
namespace body_preset {bool body_of(uint32_t who,int& sex,uint64_t& model){sex=copied;model=25;return who==12 && copied!=0;}}
bool cc_is_wd(int n){return n>=0&&n<5;}
int cc_wd_index(int n){return n;}
enum {A_WD_CLOTHES_FILTER=11};
struct CcView {std::string label,flags;};
void cc_row(CcView& v,int k,const char* name,int id,int arg,const char* mask) {
    assert(k==7 && id==A_WD_CLOTHES_FILTER && arg==0);
    v.label=name;v.flags=mask;
}
struct Config {int stock_cards=2,layered_clothing=0,pad=1;bool enabled=false,custom_looks=false,f5_clean_cards=false,wear_any=true,ini_once=false;float ui_scale=1.f;std::string language,pad_open="RB+RIGHT",editor_key="F5";} g_cfg;
bool g_stack_clothes=false,g_solo_preview=false;
int g_wd_outer=0,g_wd_yield=0,plans=0;
double g_wd_copy_next=1;
void su_prev_back(const char*){}
void wd_finish_fitting(){}
void wd_resume_outer(){++plans;}
std::string content(){
    std::ifstream f("modmee.ini",std::ios::binary);
    return {std::istreambuf_iterator<char>(f),{}};
}
void load_cfg(bool){
    Config c;
    std::ifstream in("modmee.ini");
    for(std::string line;std::getline(in,line);){
        const auto at=line.find('=');
        if(at==std::string::npos)continue;
        const auto k=trim(line.substr(0,at));
        bool on=trim(line.substr(at+1))=="1";
        const auto v=trim(line.substr(at+1));
        if(false){}
''' + '\n'.join(line for line in plugin.splitlines() if any(f'else if (k == "{k}")' in line for k in ('wear_any', 'layered_clothing', 'pad', 'pad_open'))) + '\n' + plugin[plugin.index('        else if (k == "ui_scale") {'):plugin.index('        else if (k == "close_hold")')] + r'''
    }
    g_cfg=c;
''' + '\n'.join(line for line in plugin.splitlines() if 'g_wd_wear_any = g_cfg.wear_any;' in line or ' = g_cfg.layered_clothing ==' in line) + r'''
}
''' + (plugin[plugin.index('std::map<std::string, std::string> g_ini_wait;'):plugin.index('void ini_set(const char* key, const std::string& value)\n{')] + fn(plugin,'void ini_set(const char* key, const std::string& value)\n{')).replace('MM_BASE L".ini','MM_BASE ".ini') + '\n' + fn(plugin,'void lk_write(const char* key, bool on) {') + r'''
bool un_manual_on(){return false;}
struct Language {struct Pack{std::string name,code;};std::vector<Pack> packs;std::string code;
 int index_of(const std::string&)const{return 0;}void scan(){}void load(std::string){}bool known(std::string){return true;}}g_ui_language;
std::string ui_lang_safe_code(std::string s){return s;}
std::atomic<int> g_lk_want[2],g_lk_naked;
''' + creator[creator.index('namespace cpad {\nconstexpr uint32_t START'):creator.index('struct CcPadPage {')] + fn(creator,'uint32_t cc_pad_combo(') + '\n' + creator[creator.index('constexpr int SU_CLOTHES_FILTER'):creator.index('void su_settings_rows(')] + '\n' + fn(creator,'void su_setting_press(') + '\n' + fn(creator,'void wd_layer_mode(int mode)\n{') + '\n' + '\n'.join(fn(wear_ui,head) for head in ('int wd_clothing_body()', 'int wd_ui_sex()', 'void wd_clothes_filter_row(', 'void wd_clothes_filter_press(')) + r'''
struct WdExtra { uint32_t h,v;int kind,sex;std::string label,low;bool stock; };
struct SuPpOutfit {std::vector<uint32_t> xs;};
struct Item {uint32_t h,v;};
std::vector<WdExtra> g_wd_extra={{11,1,3,1,"A's jacket","",true},{12,2,3,2,"A's shirt","",false},{13,4,3,0,"A's top","",false},{14,2,3,1,"A's coat","",false}};
bool wd_extra_usable(uint32_t h){return h!=14;}
bool wd_garment(int k){return k==3;}
bool wd_item_in(const std::vector<Item>& items,uint32_t h){for(auto x:items)if(x.h==h)return true;return false;}
''' + fn(wear,'inline bool wd_fits_sex(') + '\n' + fn(wear_ui,'bool wd_extra_visible(') + '\n' + fn(creator,'int su_pp_pick(') + r'''
int main(){
    const std::string original="# keep\r\nother=value\r\n";
    std::ofstream("modmee.ini",std::ios::binary)<<original<<"wear_any=1\r\n";
    CcView v;wd_clothes_filter_row(v);
    assert(v.label=="Clothing filter\x1f" "Fits body|All clothes" && v.flags=="01");
    int idx=-1;
    auto menu=su_settings();
    for(size_t i=0;i<menu.size();++i)if(menu[i].rows[0]==SU_CLOTHES_FILTER)idx=int(i);
    assert(idx>=0 && su_setting_now(menu[idx])==1 && menu[idx].chips[0]=="Fits body" && menu[idx].chips[1]=="All clothes");
    assert(!wd_ui_sex());
    g_clothcolour.kind=3;
    wd_clothes_filter_press(0);
    assert(!g_wd_wear_any && g_clothcolour.kind==-1 && g_wd_keep_search && g_cc.search=="jacket");
    assert(content()==original+"wear_any=0\r\n");
    assert(su_setting_now(menu[idx])==0);
    g_wd_wear_any=true;load_cfg(true);assert(!g_wd_wear_any);
    wd_clothes_filter_row(v);assert(v.flags=="10");
    const SuPpOutfit outfit{{0,1,2,3}};
    for(int dv:{0,1})for(int browse:{0,1}){
        v2=dv;g_wd_all=browse;copied=0;
        assert(wd_ui_sex()==2);
        assert(wd_extra_visible(g_wd_extra[0],wd_ui_sex()));
        assert(!wd_extra_visible(g_wd_extra[1],wd_ui_sex()));
        assert(!wd_extra_visible(g_wd_extra[3],wd_ui_sex()));
        std::map<int,std::vector<Item>> picks;
        assert(su_pp_pick(outfit,wd_clothing_body(),&picks,nullptr)==2 && picks[3][0].h==11);
        copied=1;
        assert(wd_ui_sex()==1);
        assert(!wd_extra_visible(g_wd_extra[0],wd_ui_sex()));
        assert(wd_extra_visible(g_wd_extra[1],wd_ui_sex()));
        assert(wd_extra_visible(g_wd_extra[2],wd_ui_sex()));
        picks.clear();assert(su_pp_pick(outfit,wd_clothing_body(),&picks,nullptr)==2 && picks[3][0].h==12);
        g_pe.on=true;assert(wd_ui_sex()==2);g_pe.on=false;
        su_setting_press(idx,1);
        assert(g_wd_wear_any && wd_ui_sex()==0);
        g_cc.page=0;assert(wd_ui_sex()==(browse?0:orig));g_cc.page=3;
        assert(wd_extra_visible(g_wd_extra[0],0) && wd_extra_visible(g_wd_extra[1],0));
        assert(!wd_extra_visible(g_wd_extra[3],0) && su_pp_pick(outfit,wd_clothing_body(),nullptr,nullptr)==3);
        wd_clothes_filter_press(-1);assert(!g_wd_wear_any);
    }
    int before=g_cc.top;
    wd_clothes_filter_press(0);wd_clothes_filter_press(2);assert(g_cc.top==before);
    deny=true;wd_clothes_filter_press(1);
    assert(!g_wd_wear_any && g_cc.top==before && g_cc_note.find("Could not save")!=std::string::npos);
    deny=false;g_cc.cmp=true;wd_clothes_filter_press(1);assert(!g_wd_wear_any);
    g_cc.cmp=false;g_cc.page=9;su_setting_press(idx,-1);
    assert(g_wd_wear_any && content()==original+"wear_any=1\r\n" && !g_wd_keep_search);
    int layers=-1;
    for(size_t i=0;i<menu.size();++i)if(menu[i].rows[0]==SU_CLOTHING_LAYERS)layers=int(i);
    assert(layers>=0 && menu[layers].head=="Wardrobe" && menu[layers].label=="Layered clothing");
    assert(!g_stack_clothes && !g_solo_preview && su_setting_now(menu[layers])==0);
    std::ofstream("modmee.ini",std::ios::app)<<"layered_clothing=bad\n";
    load_cfg(true);
    assert(!g_stack_clothes && !g_solo_preview);
    std::ofstream("modmee.ini",std::ios::binary)<<original<<"wear_any=1\r\nlayered_clothing=1\n";
    load_cfg(true);
    assert(g_stack_clothes && su_setting_now(menu[layers])==1);
    deny=true;su_setting_press(layers,0);
    assert(g_stack_clothes && !plans && g_cc_note.find("Could not save")!=std::string::npos);
    deny=false;su_setting_press(layers,0);
    assert(!g_stack_clothes && !g_solo_preview && plans==1 && g_wd_copy_next==0);
    g_stack_clothes=true;load_cfg(true);
    assert(!g_stack_clothes && su_setting_now(menu[layers])==0);
    wd_layer_mode(2);load_cfg(true);
    assert(!g_stack_clothes && g_solo_preview && su_setting_now(menu[layers])==0);
    g_wd_yield=1;su_setting_press(layers,-1);
    assert(g_stack_clothes && !g_solo_preview && !g_wd_yield && plans==3);
    assert(content()==original+"wear_any=1\r\nlayered_clothing=1\n");
    // #98: the controller shortcut in Settings
    const std::string before98=content();
    auto padrow=[]{auto m=su_settings();for(size_t i=0;i<m.size();++i)if(m[i].rows[0]==SU_PAD_OPEN)return int(i);return -1;};
    const int pad=padrow();
    assert(pad>=0);
    auto row=[&]{return su_settings()[pad];};
    auto now=[&]{return su_setting_now(row());};
    auto file=[&](const std::string& text){std::ofstream("modmee.ini",std::ios::binary)<<text;load_cfg(true);};
    assert(row().label=="Open with a controller" && row().chips.size()==4 && now()==0);  // as before: RB + Right
    su_setting_press(pad,3);
    assert(now()==3 && content()==before98+"pad_open=off\n" && !cc_pad_combo(g_cfg.pad_open,nullptr));
    assert(g_cc_note=="Controller shortcut off. F5 opens the editor.");
    for(int k:{0,1,2,3,0}){
        su_setting_press(pad,k);
        uint32_t last=0;
        assert(now()==k && content()==before98+"pad_open="+SU_PAD_BUTTONS[k]+"\n" && (cc_pad_combo(g_cfg.pad_open,&last)!=0)==(k!=3));
    }
    su_setting_press(pad,-1);assert(now()==1);  // the next one
    file("pad_open=rb + dpad_right\n");assert(now()==0 && row().chips.size()==4);  // the same buttons, spelled another way
    file("pad_open=FOO+RIGHT\n");assert(now()==3);  // not a combination: the mod treats it as off
    file("pad_open=VIEW+B\n");
    assert(row().chips.size()==5 && row().chips[4]=="VIEW+B" && now()==4);  // the player's own stays a choice
    su_setting_press(pad,3);assert(now()==3 && row().chips.size()==5);
    su_setting_press(pad,4);assert(now()==4 && content()=="pad_open=VIEW+B\n");
    file("pad=0\n");assert(now()==3);
    su_setting_press(pad,3);assert(!g_cfg.pad && now()==3);  // off stays off
    su_setting_press(pad,1);assert(g_cfg.pad && now()==1 && content()=="pad=1\npad_open=LB+RIGHT\n");
    deny=true;su_setting_press(pad,3);
    assert(now()==1 && g_cc_note=="Could not save the controller setting.");
    deny=false;
    // #93: the size of the editor's pages in Settings
    su_setting_press(pad,1);  // (the choice refused above is still waiting to be written)
    file("# keep\r\nother=value\r\n");
    const int size=[]{auto m=su_settings();for(size_t i=0;i<m.size();++i)if(m[i].rows[0]==SU_MENU_SIZE)return int(i);return -1;}();
    assert(size>=0 && size<pad+1);
    auto sizes=[&]{return su_settings()[size];};
    auto chosen=[&]{return su_setting_now(sizes());};
    assert(sizes().label=="Menu size" && sizes().chips==(std::vector<std::string>{"60%","75%","100%","125%","140%"}) && chosen()==2 && g_cfg.ui_scale==1.f);
    const char* wanted[]={"0.60","0.75","1.00","1.25","1.40"};
    for(int k:{0,1,2,3,4,2}){
        su_setting_press(size,k);
        assert(chosen()==k && content()==std::string("# keep\r\nother=value\r\nui_scale=")+wanted[k]+"\n" && g_cc_note=="Menu size "+sizes().chips[k]+".");
        assert(g_cfg.ui_scale==float(atof(wanted[k])));
    }
    su_setting_press(size,-1);assert(chosen()==3);  // the next one
    su_setting_press(size,4);su_setting_press(size,-1);assert(chosen()==0);  // and round
    // A size of the player's own from the file stays a choice. Nothing, a word, 0 or less is the default, the rest is held in the range.
    file("ui_scale=0.9\n");assert(sizes().chips.size()==6 && sizes().chips[5]=="90%" && chosen()==5);
    su_setting_press(size,2);assert(chosen()==2 && sizes().chips.size()==6);
    su_setting_press(size,5);assert(chosen()==5 && content()=="ui_scale=0.90\n");
    for(const char* none:{"","abc","0","-1","nan","inf"}){file(std::string("ui_scale=")+none+"\n");assert(g_cfg.ui_scale==1.f && chosen()==2);}
    file("ui_scale=0.01\n");assert(g_cfg.ui_scale==.3f);
    file("ui_scale=50\n");assert(g_cfg.ui_scale==2.f && sizes().chips.back()=="200%");
    deny=true;su_setting_press(size,0);
    assert(g_cfg.ui_scale==2.f && g_cc_note=="Could not save the menu size." && content()=="ui_scale=50\n");
    deny=false;
    puts("PASS menu size in Settings: every choice, a size of the player's own, no number, out of range, failed write");
    puts("PASS controller shortcut in Settings: every choice, off, a combination of the player's own, pad=0, failed write");
    puts("PASS layered clothing in Settings, Classic and Solo, failed write and reload");
    puts("PASS clothing filter: both controls, both bodies, copied body, separate NPC and hair filters, unavailable pieces, saved preferences and write failure");
}
'''
with tempfile.TemporaryDirectory() as d:
    file=pathlib.Path(d)/'filter.cpp'
    file.write_text(filtercode)
    subprocess.run(['clang++','-std=c++20','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all',str(file),'-o',d+'/filter'],check=True)
    subprocess.run([d+'/filter'],cwd=d,check=True)
print(f'PASS wear_any: any clothes on anyone, matching cut preferred, no-kit refused, 0 = as before ({checks} wiring checks)')

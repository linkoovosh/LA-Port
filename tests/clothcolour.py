"""Exercise the native wardrobe picker with the real catalogue, without a game."""
import subprocess
import sys
import tempfile
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from material_colours import exchange

src = Path(__file__).resolve().parents[1] / "source/src"

def part(file, start, end="\n}"):
    body = (src / file).read_text()
    a = body.index(start)
    b = body.index(end, a)
    return body[a:b + (2 if end == "\n}" else 0)] + "\n"

code = r'''
#include <algorithm>
#include <cassert>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include "wardrobe.inc"
using namespace std;
struct Item { uint32_t h, v; bool operator==(const Item&) const = default; };
struct Row { string text; int act,arg; bool on; int kind; int pic=0; uint32_t key=0; string var; };
struct CcView { string keys; vector<Row> rows; };
void cc_row(CcView& v,int kind, const string& s,int a=0,int i=0,const string& = {},bool on=false) {
    v.rows.push_back({s,a,i,on,kind});
}
void cc_row_slider(CcView& v,const string& label,const string&,float,float,float,float,bool,int a,int i){
    cc_row(v,1,label,a,i);
}
enum { A_NONE=0, A_WD_PIECE=1, A_WD_DEFAULT, HC_N=2, P_WHO=-30, P_FACE=-3 };
std::filesystem::path g_dir;
string g_cc_note;
uint64_t GetTickCount64(){return 5000;}
constexpr uint32_t PERSCHAR_LUCIA=1, PERSCHAR_JASON=2;
uint32_t g_cc_who=PERSCHAR_LUCIA;
struct {bool on=false;} g_pe;
struct { int page=3,top=0; string search; bool cmp=false; } g_cc;
bool cc_is_wd(int p) {return p>=0 && p<5;}
int cc_wd_index(int p) {return p;}
string cr_default_word(){ return "default"; }
bool g_wear_cross=false;
bool g_wd_slots_done=true;
int g_wd_sel[5]={};
vector<Item> g_wd_seen;
unordered_map<uint32_t,uint32_t> g_wd_slot;
'''
code += part("wear.inc", "constexpr int WD_N =", "double wd_ms()")
code += part("wear.inc", "uint32_t wd_slot(uint32_t h)")
code += part("wear.inc", "std::vector<uint32_t> wd_places(uint32_t h)")
code += '#include "face_copy.inc"\n'  # WearSet::face (Copy face)
code += part("wear.inc", "bool wd_usable(const wd::Piece& p)", "// What a body wears with the set")
code += part("wear.inc", "void wd_write(FILE*", "WearSet g_wear;")
code += part("wear_ui.inc", "std::string wd_lower(std::string s)")
code += part("wear_ui.inc", "const std::vector<uint16_t>& wd_kind_list(int k)")
code += part("wear_ui.inc", "const std::string& wd_label_lower(size_t i)")
code += part("wear_ui.inc", "struct WdSearch {", "// ---- People's own pieces")
code += part("creator.inc", "std::string cc_upper(std::string s)")
code += part("creator.inc", "std::string cc_flags(int n, int on)\n{")
code += part("shopui.inc", "struct SuCol {", "constexpr SuCol SU_WHITE")
code += part("shopui.inc", "SuCol su_hsv(")
code += part("shopui.inc", "bool su_var_cols(")
code += r'''
#include "clothcolour.inc"
int main(int argc,char** argv) {
    namespace rgb = material_rgb;
    assert(argc == 2);
    g_dir=argv[1];
    int count=0;
    g_cc.page=P_WHO;
    if (rgb::load(g_dir).ticket.empty()) {
        CcView face, clothes;
        g_cc.page=P_FACE;
        rgb::rows(face);
        assert(face.rows.front().text=="SHARED IRIS RGB");
        rgb::wheel(rgb::first,120,100,100);
        rgb::press(rgb::save);
        assert(!rgb::session.sent && rgb::shared(g_dir).entries[0].colour.rgb==0x00ff00);
        g_cc.page=3;
        g_clothcolour.kind=-1;
        rgb::rows(clothes);
        assert(clothes.rows.empty() && !rgb::target(rgb::first));
        g_cc.page=P_WHO;
        rgb::rows(clothes);
        assert(clothes.rows.empty() && !rgb::target(rgb::first+3));
        rgb::wheel(rgb::first+3,240,100,100);
        rgb::press(rgb::save);
        auto copy=rgb::shared(g_dir);
        assert(!copy.entries[3].colour.edited && copy.entries[0].colour.rgb==0x00ff00);
        g_cc.page=P_FACE;
        rgb::wheel(rgb::first,0,0,0,true);
        rgb::press(rgb::save);
        assert(!rgb::shared(g_dir).entries[0].colour.edited && !rgb::saveProfile(g_dir,copy));
        rgb::wheel(rgb::first,120,100,100);
        rgb::press(rgb::save);
        puts("PASS hidden shared fabric wheel, iris edits, independent reset and stale profile refusal");
        return 0;
    }
    if (rgb::load(g_dir).stockCopy) {
        CcView face, clothes;
        g_cc.page=P_FACE;
        rgb::rows(face);
        assert(face.rows.front().text=="STOCK IRIS RGB - EXPORT");
        rgb::wheel(rgb::first,120,100,100);
        g_cc.page=3;
        g_clothcolour.kind=-1;
        rgb::rows(clothes);
        assert(clothes.rows.empty() && !rgb::target(rgb::first+1));
        g_cc.page=P_WHO;
        rgb::rows(clothes);
        assert(clothes.rows.front().text=="STOCK TEXTURE RGB - EXPORT");
        rgb::press(rgb::next);
        assert(rgb::session.current==1 && !rgb::target(rgb::first));
        rgb::wheel(rgb::first+1,240,100,100);
        rgb::press(rgb::save);
        assert(rgb::session.sent);
        return 0;
    }
    CcView preview;
    rgb::rows(preview);
    assert(rgb::session.entries.size()==2);
    for(auto& row:preview.rows)count+=row.pic==30;
    assert(count==1 && rgb::session.entries[0].colour.rgb==0x123456);
    assert(rgb::owns(rgb::garmentTrack) && !rgb::target(rgb::garmentTrack));
    rgb::garmentPage=true;
    assert(!rgb::target(rgb::first));
    rgb::wheel(rgb::garmentTrack,240,100,100);
    assert(rgb::garment.rgb==0x0000ff && rgb::stock.rgb==0x808080);
    rgb::channel(rgb::garmentTrack*3,true,1.f,0,false);
    assert(rgb::garment.rgb==0xff00ff);
    g_cc.cmp=true;
    assert(!rgb::target(rgb::garmentTrack));
    g_cc.cmp=false;
    g_cc.page=3;
    assert(!rgb::target(rgb::garmentTrack));
    rgb::garmentHost=3;
    assert(rgb::clothes() && rgb::target(rgb::garmentTrack));
    rgb::wheel(rgb::garmentTrack,120,100,100);
    assert(rgb::garment.rgb==0x00ff00 && !rgb::target(rgb::stockTrack));
    g_cc.page=4;
    assert(rgb::clothes() && !rgb::target(rgb::garmentTrack));
    rgb::garmentHost=4;
    assert(rgb::target(rgb::garmentTrack));
    g_cc.page=P_FACE;
    rgb::session.current=1;
    assert(!rgb::target(rgb::first+1));
    CcView eyes;
    rgb::rows(eyes);
    assert(!eyes.rows.empty() && rgb::target(rgb::first) && !rgb::target(rgb::first+1));
    rgb::press(rgb::next);
    assert(rgb::session.current==0);
    assert(!rgb::iris({"Iriscope"}) && !rgb::iris({"Eyes"}) && rgb::iris({"IRIS (3 head)"}));
    g_cc.page=P_WHO;
    rgb::garmentHost=P_WHO;
    rgb::garmentPage=false;
    auto saved=rgb::session;
    rgb::session.stockCopy=true;
    rgb::session.entries[1].name="Fabric";
    g_cc.page=3;
    g_clothcolour.kind=-1;
    CcView textile;
    rgb::rows(textile);
    assert(textile.rows.empty() && !rgb::target(rgb::first+1));
    g_cc.page=P_WHO;
    rgb::rows(textile);
    rgb::session.current=1;
    assert(textile.rows.front().text=="STOCK TEXTURE RGB - EXPORT");
    assert(!rgb::target(rgb::first) && rgb::target(rgb::first+1));
    rgb::channel((rgb::first+1)*3,true,1.f,0,false);
    assert(rgb::session.entries[1].colour.edited);
    assert(!rgb::publish(g_dir,rgb::session));
    g_cc.page=3;
    g_cc.search="shirt";
    assert(!rgb::target(rgb::first+1));
    g_cc.search.clear();
    g_cc.page=P_FACE;
    CcView stockEyes;
    rgb::rows(stockEyes);
    assert(stockEyes.rows.front().text=="STOCK IRIS RGB - EXPORT");
    assert(rgb::target(rgb::first) && !rgb::target(rgb::first+1));
    rgb::session=saved;
    g_cc.page=P_WHO;
    assert(!rgb::target(rgb::garmentTrack) && rgb::session.entries[0].colour.rgb==0x123456);
    for(int h=0;h<360;++h)for(int s:{0,17,40,70,100})for(int v:{0,30,60,100}){
        rgb::wheel(rgb::first,h,s,v);
        auto c=rgb::session.entries[0].colour;
        assert(c.rgb>=0 && c.rgb<=0xffffff && c.h==h && c.s==s && c.v==v);
        auto back=c;
        back.read(c.rgb);
        assert(abs(back.v-c.v)<=1);
    }
    rgb::wheel(rgb::first,0,0,0,true);
    assert(rgb::session.entries[0].colour.rgb==0x123456);
    rgb::wheel(rgb::first,360,100,100);
    rgb::channel(rgb::first*3,true,NAN,0,false);
    rgb::press(rgb::previous);
    assert(rgb::session.current==1);
    rgb::wheel(rgb::first,240,100,100);
    assert(rgb::session.entries[0].colour.rgb==0x123456);
    rgb::wheel(rgb::first+1,120,100,100);
    assert(rgb::session.entries[1].colour.rgb==0x00ff00);
    for(int channel=0;channel<3;++channel)for(int n=0;n<256;++n){
        int shift=(2-channel)*8;
        int before=rgb::session.entries[1].colour.rgb;
        rgb::channel((rgb::first+1)*3+channel,true,float(n)/255.f,0,false);
        assert(rgb::session.entries[1].colour.rgb==((before&~(255<<shift))|(n<<shift)));
    }
    g_pe.on=true;
    rgb::wheel(rgb::first+1,0,0,0);
    g_pe.on=false;
    assert(rgb::session.entries[1].colour.rgb==0xffffff);
    rgb::press(rgb::save);
    assert(rgb::session.sent && !rgb::publish(g_dir,rgb::session));
    assert(!rgb::owns(0) && !rgb::owns(1) && rgb::owns(rgb::first+95) && !rgb::owns(rgb::first+96));
    g_cc.page=3;
    rgb::wheel(rgb::first+1,0,0,0);
    assert(rgb::session.entries[1].colour.rgb==0xffffff);
    set<tuple<int,int,int>> designs;
    int presets=0, switched=0, sorted=0, accessories=0;
    g_wd_kits.resize(size(wd::PIECES));
    for (auto& kit:g_wd_kits) kit.items.push_back(1);
    g_wd_read=g_wd_kits.size();
    for (const auto& p:wd::PIECES) {
        int k=p.cat;
        if (!clothcolour_available(k) || !p.name) continue;
        WearSet w;
        w.kinds[k]={{p.h, WD_BASE}};
        auto before=w.kinds;
        g_cc.page=(k>=17 && k<=25)||k>=39 ? 4 : 3;
        g_wd_sel[g_cc.page]=k;
        clothcolour_press(k,1);
        rgb::wheel(rgb::stockTrack,235,90,80);
        CcView v;
        assert(clothcolour_rows(v,k,0,w));
        float best=-1;
        bool hasWheel=false;
        for(auto& r:v.rows) {
            if(r.pic==30)hasWheel=true;
            if(r.act==A_WD_PIECE && hasWheel){
                float score=clothcolour_score(r.arg);
                assert(score>=best);
                best=score;
            }
        }
        sorted+=hasWheel;
        accessories+=hasWheel && g_cc.page==4;
        int hits=0, other=-1;
        set<string> labels;
        for (auto& r:v.rows) if(r.act==A_WD_PIECE) {
            assert(r.kind==6);
            auto& alt=wd::PIECES[r.arg];
            assert(p.name==alt.name && p.cat==alt.cat && p.sex==alt.sex);
            assert(labels.insert(r.text).second);
            if(r.on) {assert(p.h==alt.h); ++hits;}
            else other=r.arg;
        }
        assert(hits==1 && w.kinds==before);
        if(other<0) continue;
        designs.emplace(k,p.name,p.sex);
        ++presets;
        if (!switched++) {
            auto& q=wd::PIECES[other];
            g_wd_seen=w.kinds[k];
            WearSet empty;
            assert(clothcolour_current(empty,k,0)==&p);
            g_wd_seen.push_back({q.h,WD_BASE});
            assert(!clothcolour_current(empty,k,0));
            assert(clothcolour_current(w,k,0)==&p);
            empty.kinds[k]={};
            assert(!clothcolour_current(empty,k,0));
            g_wd_slot[q.h]=9;
            CcView filtered;
            assert(clothcolour_rows(filtered,k,0,w));
            auto present=[](const CcView& page,int i) {
                for(auto& r:page.rows) if(r.act==A_WD_PIECE && r.arg==i) return true;
                return false;
            };
            // One accepted variant missing its slot. Previewing the known one
            // must not redirect the selection by rebuilding a different list.
            assert(present(filtered,other));
            WearSet preview;
            preview.kinds[k]={{q.h,WD_BASE}};
            CcView tried;
            assert(clothcolour_rows(tried,k,0,preview));
            assert(tried.rows.size()==filtered.rows.size());
            for(size_t i=0;i<tried.rows.size();++i)
                assert(tried.rows[i].arg==filtered.rows[i].arg);
            g_wd_slot[p.h]=10;
            filtered={};
            assert(clothcolour_rows(filtered,k,0,w));
            for (auto& r:filtered.rows) assert(r.act!=A_WD_PIECE || r.arg!=other);
            g_wd_slot.erase(q.h);
            g_wd_slot[1]=9;
            g_wd_kits[&p-wd::PIECES].items={p.h};
            filtered={};
            assert(clothcolour_rows(filtered,k,0,w) && !present(filtered,other));
            g_wd_kits[&p-wd::PIECES].items={1};
            g_wd_slots_done=false;
            filtered={};
            assert(clothcolour_rows(filtered,k,0,w) && !present(filtered,other));
            g_wd_slots_done=true;
            g_wd_slot.clear();
            g_wd_kits[other].items.clear();
            filtered={};
            assert(clothcolour_rows(filtered,k,0,w));
            for (auto& r:filtered.rows) assert(r.act!=A_WD_PIECE || r.arg!=other);
            g_wd_kits[other].items.push_back(1);
            char id[11];
            snprintf(id,sizeof id,"0X%08x",q.h);
            g_cc.search=id;
            filtered={};
            assert(clothcolour_rows(filtered,k,0,w) && present(filtered,other));
            for (auto& r:filtered.rows) assert(r.act!=A_WD_PIECE || r.arg==other);
            g_cc.search="never_a_colour";
            filtered={};
            assert(clothcolour_rows(filtered,k,0,w));
            for (auto& r:filtered.rows) assert(r.act!=A_WD_PIECE);
            g_cc.search.clear();
            g_pe.on=true;
            assert(!clothcolour_rows(filtered,k,0,w));
            clothcolour_press(k,1);
            assert(g_clothcolour.kind==-1);
            g_pe.on=false;
            clothcolour_press(k,1);
            g_cc_who=PERSCHAR_JASON;
            assert(!clothcolour_rows(filtered,k,0,w));
            clothcolour_press(k,1);
            g_wear_cross=true;
            assert(!clothcolour_rows(filtered,k,0,w));
            g_wear_cross=false;
            assert(w.kinds==before);
            w.kinds[k]={{q.h,WD_BASE}};
            FILE* f=tmpfile(); assert(f);
            wd_write(f,w); rewind(f);
            char line[200]; assert(fgets(line,sizeof line,f)); fclose(f);
            WearSet loaded;
            assert(wd_read_line(line,loaded));
            assert(loaded.kinds==w.kinds && clothcolour_current(loaded,k,0)==&q);
        }
    }
    assert(designs.size()>600 && presets>2900 && sorted>1000 && accessories>0);
    printf("PASS RGB sliders and export, %d sorted presets including %d accessories.\n",sorted,accessories);
    printf("PASS %zu design/fit groups with %d native variations. Owner, NPC, fit, slot, search, refusal and save checks passed.\n",designs.size(),presets);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / "clothcolour"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined", "-I", src,
                    "-x", "c++", "-", "-o", binary], input=code, text=True, check=True)
    # Drive the production file exchange with the compiled editor on the first poll.
    rows = {0: ("123456", "Iris"), 1: ("FFFFFF", "Boots")}
    with patch("material_colours.time.sleep", lambda _: subprocess.run([binary, tmp], check=True)):
        assert exchange(Path(tmp), rows, timeout=60) == {1: "FFFFFF"}
        assert exchange(Path(tmp), rows, timeout=60, stock=True) == {0: "00FF00", 1: "0000FF"}
    assert not list(Path(tmp).glob("modmee_*"))
    from shared_colours import PROFILE, init, profile
    init(Path(tmp), [], [])
    subprocess.run([binary, tmp], check=True)
    assert profile(Path(tmp) / PROFILE) == {"429453b7a2eb9980": "00FF00"}

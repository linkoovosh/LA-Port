"""Exercise the real pack reader and queue decision without Windows or game access."""
from pathlib import Path
import subprocess,tempfile,struct,sys

src=Path(__file__).resolve().parents[1]/'source/src'
queue=(src/'thumbs.inc').read_text()
i=queue.index('int tb_need(')
need=queue[i:queue.index('\n}',i)+2]
shop=(src/'shopui.inc').read_text()
def function(source,name):
    i=source.index(name+'(')
    return source[i:source.index('\n}',i)+2]
swatches='\n'.join(function(shop,'int su_card_'+name) for name in ('head','end','shown'))
keytype=queue[queue.index('struct TbQKey {'):queue.index('std::string tb_page_id()')]
cpp=r'''
#include <algorithm>
#include <atomic>
#include <thread>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
using BYTE=unsigned char;
#define _ftelli64 ftell
#define _fseeki64 fseek
FILE* _wfopen(const wchar_t* name,const wchar_t*){
    std::wstring n(name);
    return fopen(std::string(n.begin(),n.end()).c_str(),"rb");
}
std::wstring g_su_thumb_dir=L"./";
int logs=0;
void (*g_su_log)(const char*)=[](const char*){++logs;};
#include "stockcards.inc"
struct { int stock_cards=2; } g_cfg;
struct { bool has(uint32_t) {return false;} } g_wd_copy_skip;
struct { uint32_t cur=666; } g_tbl;
bool tb_no_pictures(int k){return k==32||k==34;}
bool tb_own_colour(int){return false;}
int body=1;
int tb_body(){return body;}
int tb_have(uint32_t,uint32_t){return 2;}
'''+need+keytype+r'''
struct CcRow { uint32_t key; int pic; bool on=false; int kind=6, act=1, arg=1; std::string text,var; };
struct CcView { int sel; std::vector<CcRow> rows; };
struct TbItem { int arg; uint32_t key; int kind; std::string text; double pri; bool retake; };
std::vector<TbItem> g_tbq;
struct { std::atomic<int> gen=0,lo=0,hi=1,n=3; } g_su_vis;
struct { double retake_idle=2; int near_lines=2; } g_tbt;
struct { bool open=true; int page=1; } g_cc;
double g_now=1;
int g_wd_sel[]={1};
uint32_t g_tb_gen=1;
const int SU_GRID_COLS=3,A_WD_PIECE=1,WD_NPAGES=1;
bool g_tb_all=false,blocked=false;
bool tb_capture_blocked(){return blocked;}
bool cc_is_wd(int){return true;}
int cc_wd_index(int){return 0;}
std::string tb_page_id(){return "grid";}
double tb_idle(){return 6;}
bool hc_wheel_only(int){return false;}
bool wd_arg_ok(int){return true;}
int wd_arg_kind(int){return 0;}
int wd_ui_sex(){return 1;}
std::vector<int> wd_page_kinds(int,int){return {1,2};}
int neighbour=0;
void tb_kind_items(int,int,double,std::vector<TbItem>&,size_t,bool){++neighbour;}
'''+swatches+function(queue,'bool tb_stock_page')+function(queue,'void tb_queue')+r'''
int main(){
    for(const auto* f:{L"bad",L"overlap",L"duplicate",L"overflow",L"short",L"missing",L"portrait"}){
        StockCards pack;
        assert(!pack.read(f));
    }
    su_stock_init(2); su_stock_init(2); su_stock_stop(); su_stock_poll();
    assert(logs==1);
    auto pack=g_stock.load();
    assert(pack && pack->images.size()==3);
    assert(su_stock_has(1,77)&&su_stock_has(2,77)&&su_stock_has(0,89));
    assert(!su_stock_has(9,77)&&!su_stock_has(1,89));
    assert(tb_need(77,0)==0&&tb_need(99,0)==1&&tb_need(0,0)==0);
    CcView v{0,{{77,50},{99,51},{90,52}}};
    tb_queue(v);
    assert(g_tbq.empty() && neighbour==0);
    v.sel=1; tb_queue(v);
    assert(g_tbq.size()==1 && g_tbq.at(0).key==99);
    v.sel=0; tb_queue(v);
    assert(g_tbq.empty());
    v.sel=-1; v.rows[1].on=true; tb_queue(v);
    assert(g_tbq.size()==1 && g_tbq.at(0).key==99);
    g_su_vis.lo=g_su_vis.hi=2; ++g_su_vis.gen; tb_queue(v);
    assert(g_tbq.size()==1 && g_tbq.at(0).key==90);
    g_tb_all=true; tb_queue(v);
    assert(g_tbq.size()==2 && neighbour>0);
    g_tb_all=false;blocked=true;tb_queue(v);
    assert(g_tbq.empty());
    blocked=false;g_cfg.stock_cards=1;tb_queue(v);
    assert(g_tbq.size()==3);
    puts("PASS actual queue, idle stock page, hidden and selected swatch, visible import, explicit all and capture off");
    for(int mode:{0,1,2}){
        g_cfg.stock_cards=mode; su_stock_init(mode);
        assert(tb_need(77,31)==(mode==2?0:1));
    }
    pack->find(1,77)->failed.store(true);
    assert(tb_need(77,0)==1);
    body=2; assert(tb_need(77,33)==0);
    assert(tb_need(88,32)==0 && tb_need(88,34)==0);
    puts("PASS MSC1 index, malformed inputs, cross-body clash, all modes, missing/import, decode failure, colour wheels");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)
    blob=bytes(range(64))
    checksum=2166136261
    for b in blob: checksum=((checksum^b)*16777619)&0xffffffff
    def write(file,rows,blob=blob):
        (path/file).write_bytes(struct.pack('<4sI',b'MSC1',len(rows))+b''.join(
            struct.pack('<5I',body,key,off,64,checksum) for body,key,off in rows)+blob)
    write('stock.msc',[(1,77,68),(2,77,68),(0,89,68)])
    write('duplicate',[(1,77,48),(1,77,48)])
    write('overlap',[(1,77,48),(2,77,49)],blob+bytes(1))
    write('overflow',[(2,77,0xffffffff)])
    write('portrait',[(9,77,28)])
    write('bad',[(1,77,28)],blob[::-1])
    (path/'short').write_bytes(b'MSC1')
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-I',str(src),
                    '-x','c++','-','-o','test'],input=cpp.encode(),cwd=tmp,check=True)
    write('progress.msc',[(1,76,28)])  # full pack must win
    subprocess.run([str(path/'test')],cwd=tmp,check=True)
    (path/'stock.msc').replace(path/'progress.msc')
    subprocess.run([str(path/'test')],cwd=tmp,check=True)

"""Verify that only active capture tickets show Taking picture."""
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory
source=(Path(__file__).resolve().parents[1]/'source/src/thumbs.inc').read_text()
def fun(name):
    i=source.index(name)
    return source[i:source.index('\n}',i)+2]+'\n'
code=r"""
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <vector>
struct TbItem{uint32_t key;};
struct TbTicket{bool done;std::vector<TbItem>items;};
std::vector<TbTicket> g_tb_tix;
bool blocked=true;
bool tb_capture_blocked(){return blocked;}
""" + fun('bool tb_in_flight_ticket(') + fun('int tb_card_status(')+ r"""
int main(){
    g_tb_tix={{false,{{1}}},{true,{{2}}}};
    assert(tb_card_status(0,0,1)==0);
    blocked=false;
    assert(tb_card_status(0,0,1)==1 && tb_card_status(0,0,2)==0);
    for(int n=3;n<=208;++n)assert(tb_card_status(0,0,n)==0);
    assert(tb_card_status(1,0,1)==0 && tb_card_status(0,1,1)==0);
    assert(tb_card_status(0,3,1)==2 && tb_card_status(3,1,1)==0);
    g_tb_tix.front().done=true;
    assert(tb_card_status(0,0,1)==0);
    puts("PASS 208 cards, disabled, cached, failed, queued, capturing and complete");
}
"""
with TemporaryDirectory() as d:
    exe=Path(d)/'cards'
    subprocess.run(['clang++','-std=c++20','-x','c++','-','-o',str(exe)],input=code.encode(),check=True)
    subprocess.run([str(exe)],check=True)

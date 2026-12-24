"""Game-free tests for bilingual ranking and numeric input."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
src=root/'source/src'
code=r'''
#include "core/find_value.hpp"
#include "core/regional.hpp"
#include <cassert>
using namespace finder;
int main(){
    std::vector<Destination> rows;
    auto add=[&](std::string label,int slot){
        Destination d;
        d.label=label;d.arg=slot;d.terms=normalize(label);
        rows.push_back(d);
    };
    add("Hair colour 发色",1);add("Reset all hair color",2);
    add("Nose bridge 鼻梁 Face 脸",3);add("Alex A",4);add("Alex B",5);
    assert(rank(rows,"COLOR hair")==std::vector<int>({0,1}));
    assert(rank(rows,"hair COLOUR")[0]==0);
    assert(rank(rows,"鼻梁 face")==std::vector<int>({2}));
    assert(rank(rows,"鼻梁 clothes").empty());
    assert(rank(rows,"Alex")==std::vector<int>({3,4}));
    assert(rows[3]!=rows[4]);
    auto stale=rows[3];rows.erase(rows.begin()+3);
    assert(std::find(rows.begin(),rows.end(),stale)==rows.end());
    Range mm{-5,5,"mm"};
    float x=0;
    for(auto s:{"nan","+-1","+inf","-inf","-","0..1","1,2.3","1e8","12 mm","", "１", "999999999999999999999999999999999"})
        assert(!mm.fraction(s,x));
    for(auto s:{"1.26","+1,26"}){
        assert(mm.fraction(s,x));assert(std::round((x*10-5)*2)==3);
    }
    assert(mm.fraction("-9",x)&&x==0);assert(mm.fraction("999",x)&&x==1);
    regional::Group g;
    for(int i=0;i<14;i++){
        float start=(i%2?-.28f:.92f);
        float changed=g.target(true,i,start,1,-.4f,1.2f);
        assert(changed<=1.2f&&changed>start);
        for(int n=0;n<400;n++){
            float reset=g.target(true,i,changed,0,-.4f,1.2f);
            assert(std::abs(reset-start)<.0001f);
            changed=g.target(true,i,reset,1,-.4f,1.2f);
        }
    }
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'find'
    subprocess.run(['clang++','-std=c++20','-Wall','-Wextra','-Werror','-I',src,'-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)
print('PASS multiword bilingual ranking, aliases, duplicate and stale address, finite numeric grammar, clamps and 5600 regional reset cycles')

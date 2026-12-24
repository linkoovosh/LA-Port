"""Build the standalone core and replay the catalogue with and without a local capture."""
from pathlib import Path
from tempfile import TemporaryDirectory
import re
import subprocess

root=Path(__file__).resolve().parents[1]
src=root/'source/src'

def local_capture():
    path=root.parent/'deepdive-places/a/modmee_places.txt'
    if not path.exists():
        return ''
    data=(src/'people_adult.inc').read_text()
    def keys(name):
        body=data.split(name+'[',1)[1].split('};',1)[0]
        return {int(h,16) for h in re.findall(r'0x([a-fA-F0-9]+)ULL',body)}
    allow=keys('ADULT_MODELS')-keys('CHILD_MODELS')
    groups=[]
    active=False
    for line in path.read_text().splitlines():
        fields=line.split()
        if not fields: continue
        if fields[0]=='person':
            active=int(fields[1],16) in allow
            if active: groups.append([])
        elif active and fields[0]=='piece':
            groups[-1].append(' '.join(fields[1:4]))
    assert len(groups)==244
    return ''.join(str(len(g))+'\n'+'\n'.join(g)+'\n' for g in groups)

fixture=(root/'tests/story_visibility.cpp').read_text().split('#include "story_body.inc"')[0]
fixture+=r'''
#include "story_body.inc"
int main(){
    using namespace story_body;
    unsigned checked=0,rows=0,count=0,mutations=0;
    auto verify=[&](const List& row,const std::vector<unsigned>& places){
        const auto expected=LookProof::from(row);
        auto same=row;
        std::reverse(same.begin(),same.end());
        assert(!expected.mismatch(same));
        for (size_t i=0;i<row.size();++i){
            const auto sl=places[i];
            if (!(essential(sl)||sl==hair||sl==colour||sl==shape_slot)) continue;
            auto changed=row;
            changed[i].v^=1;
            assert(expected.mismatch(changed));
            changed.erase(changed.begin()+i);
            assert(expected.mismatch(changed));
            mutations+=2;
        }
    };
    for (auto p:ps::PIECES){
        assert(!in(zt::CHILD_ITEMS,p.h));
        assert(appearance_slots::baked_slot(p.h)==p.slot);
        verify({{p.h,base}},{p.slot});
        ++checked;
    }
    assert(checked==3562);
    printf("PASS %u captured IDs, %u single-piece mutations\n",checked,mutations);
    mutations=0;
    while(scanf("%u",&count)==1){
        List row;
        std::vector<unsigned> places;
        assert(count>0 && count<=255);
        while(count--){
            Item item;unsigned slot;
            assert(scanf("%x%x%x",&item.h,&item.v,&slot)==3);
            assert(!in(zt::CHILD_ITEMS,item.h));
            row.push_back(item);places.push_back(slot);
        }
        verify(row,places);++rows;
    }
    if(rows) printf("PASS %u complete captured outfits, %u missing or changed detail mutations\n",rows,mutations);
    else puts("Optional complete-outfit dump unavailable");
}
'''
with TemporaryDirectory() as tmp:
    exe=Path(tmp)/'core'
    common=['clang++','-std=c++20','-O1','-fsanitize=address,undefined','-I',src,'-o',exe]
    subprocess.run(common+[root/'tests/core.cpp'],check=True)
    subprocess.run([exe],check=True)
    subprocess.run(common+['-x','c++','-'],input=fixture,text=True,check=True)
    subprocess.run([exe],input=local_capture(),text=True,check=True)

"""NPC wardrobe must not infer story ownership from shared teeth or skin.
Exercise real wd_merge, satisfaction, story guard and NPC composition.
"""
from pathlib import Path
import subprocess,sys,tempfile
here=Path(__file__).resolve().parent
root=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else here.parent
src=root/'source/src'
f=root/'tests/garment.py'
ns={'__file__':str(f)}
exec(f.read_text().split('\ncode+=r"""')[0],ns)
section=ns['section']
code=ns['code'].split('int wardrobe_test()')[0]
assert 'bool wd_satisfied(' in code
assert 'wd_merge(g_pe.look ? g_pe.look_items : npc_own(), wd_without_swapped(w, sw), false, false)' in (src/'wear_ui.inc').read_text()
code=code.replace('namespace zt { constexpr uint32_t CHILD_ITEMS[]={0xffffffffu}; }','#include "zrox_tables.hpp"')
code=code.replace('std::vector<Item> wd_head_guard(const std::vector<Item>& c){return c;}','')
code+=r'''
using Row=std::vector<Item>;
constexpr uint32_t PERSCHAR_LUCIA=0xd058819f, PERSCHAR_JASON=0x072b3ff4;
template<size_t N>bool in(const uint32_t (&a)[N],uint32_t h){return std::binary_search(a,a+N,h);}
bool is_wearable(uint32_t h){return in(zt::WARDROBE,h)||in(zt::CLOTHING,h);}
std::map<uint32_t,uint32_t> slots;
uint32_t wd_slot(uint32_t h){auto it=slots.find(h);return it==slots.end()?0:it->second;}
#include "story_body.inc"
int choice=-1;
int cc_look_now(){return choice;}
int cc_head_now(){return -1;}
struct {bool enabled=false,look_head=true;}g_cfg;
uint32_t g_cc_who=0;  // whose set it is
struct OlState{enum {Off,On} st=Off;Row items;}g_ol;
Row g_src_items;
struct NpcEdit{Row look_items,look_id;WearSet wear;};
int pg_cls(uint32_t){return 0;}
'''+section('wear_ui.inc','template<size_t N> void wd_add_story_head','// a piece in the places of the face worn now')+section('creator.inc','std::vector<Item> pg_want(','// The people of the world with a change')+r'''
int main(){
    using namespace story_body;
    int failures=0, changed=0,total=0,empty=0,guards=0;
    unsigned n;
    char label[50];
    while(scanf("%49s%u",label,&n)==2){
        Row original;slots.clear();
        unsigned h,v,p;
        for(unsigned i=0;i<n;i++){
            assert(scanf("%x%x%x",&h,&v,&p)==3);slots[h]=p;original.push_back({h,v});
        }
        const auto ref=inspect(original);
        assert(ref.h.h && ref.f.h && ref.u.h && ref.l.h);
        const int first=failures;
        const auto live=slots;
        for(int warm:{0,1}){
            slots=live;if(!warm)slots.clear();
            for(int look:{-1,1}){
                choice=look;
                if(!wd_satisfied(original,{},false,false))++empty;
                for(int kind:{0,31,36,38}){
                    WearSet set;
                    const int sex=std::string(label)=="Billy"?2:1;
                    for(const auto& q:wd::PIECES)if(q.cat==kind && wd_fits(q,sex) && !contains(original,q.h) && !in(zt::CHILD_ITEMS,q.h)){
                        set.kinds[kind]={wd_arg_item(int(&q-wd::PIECES))};break;
                    }
                    assert(set.has(kind));const auto pick=set.kinds.at(kind).front();
                    auto row=wd_merge(original,set,false,false);
                    const auto once=row;
                    NpcEdit e;e.wear=set;
                    assert(row==pg_want(e,original,nullptr));
                    e.look_items=original;assert(row==pg_want(e,{},nullptr));
                    assert(contains(row,pick.h));
                    ++total;
                    if(contains(row,0x144e6ee3) || contains(row,0x1ffa54dc))++changed;
                    slots=live;
                    auto got=inspect(row);
                    if(got.h!=ref.h || got.f!=ref.f || got.u!=ref.u || got.l!=ref.l)++failures;
                    if(!warm)slots.clear();
                    if(got.h==ref.h && got.f==ref.f)assert(wd_satisfied(once,set,false,false));
                }
            }
        }
        if(first!=failures)printf("%s original=%08x wrong=%d\n",label,ref.h.h,failures-first);
    }
    choice=-1;slots.clear();
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        g_cc_who=who;
        Row ownRow;
        if(who==PERSCHAR_LUCIA)for(auto x:lucia)ownRow.push_back({x.h,x.variant});
        else for(auto x:jason)ownRow.push_back({x.h,x.variant});
        WearSet set;set.kinds[0]={{0xabcd1234,base}};
        for(int mode:{0,1,2}){
            auto input=ownRow;
            if(mode)std::erase_if(input,[](Item x){return place(x.h)==head||place(x.h)==face;});
            if(mode==2)input.push_back({0xda41b1ae,base});
            assert(own(who,inspect(wd_merge(input,set))));
            assert(wd_satisfied(input,{})==(mode==0));++guards;
        }
    }
    printf("NPC identity failures=%d/%d story substitutions=%d false empty mismatches=%d story controls=%d\n",failures,total,changed,empty,guards);
    assert(total>0 && guards==6);
    return failures||empty?19:0;
}
'''
# Real core slots from the local 1.0.2.1 catalogue. No personal snapshots.
samples={
    'Mandy':('da41b1ae','9342c964','806b7d17','2d338191','9a20772d'),
    'Vicki':('e76ee9cc','d8e95667','0e906361','322b75c7','9a20772d'),
    'Billy':('e8f3995d','f8185625','6219b6a2','d2d31d4a','9bb292b4')}
keys=['378ad10c','ea24b45e','3817131d','44925bfd','96edae5c']
rows={k:[h+' 44e21c90 '+s for h,s in zip(v,keys)] for k,v in samples.items()}
if len(sys.argv)>2:
    rows={};name=None
    for line in Path(sys.argv[2]).read_text().splitlines():
        a=line.split()
        if not a:continue
        if a[0]=='person':
            name=' '.join(a[4:])
            if name in samples:rows[name]=[]
        if a[0]=='piece' and name in samples:rows[name].append(' '.join(a[1:4]))
    for k,row in samples.items():assert set(h+' 44e21c90 '+s for h,s in zip(row,keys))<=set(rows[k])
data=''.join(name+' '+str(len(row))+'\n'+'\n'.join(row)+'\n' for name,row in rows.items())
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'test'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I',src,'-x','c++','-','-o',exe],input=code,text=True,cwd=d,check=True)
    sys.exit(subprocess.run([exe],input=data,text=True,cwd=d).returncode)

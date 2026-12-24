"""Offline wardrobe changes between callbacks, native choices and shared mask slots."""
from pathlib import Path
import subprocess
import tempfile

fixture = Path(__file__).resolve().with_name('garment.py')
ctx = {'__file__': str(fixture)}
exec(fixture.read_text().split('with TemporaryDirectory() as d:')[0], ctx)
src, part = ctx['src'], ctx['section']
code = ctx['code'].split('// A hover can finish')[0]
code = code.replace('namespace zt { constexpr uint32_t CHILD_ITEMS[]={0xffffffffu}; }',
                    '#include "zrox_tables.hpp"\n#include "people_pieces.inc"')
code = code.replace('bool enabled=true;', 'bool enabled=true,body_meshes=true;')
code = code[:code.index('namespace story_body {')] + part('plugin.cpp','template <size_t N>\nbool in(', 'std::string flags_of(') + '#include "story_body.inc"\n' + code[code.index('const wd::Piece* wd_piece_of_item('):]
# The game can answer our write with fewer pieces than asked for, and with a second call for the same list.
once = '    int poll(Handle,const Outfit* expected=nullptr){assert(st==1);assert(!expected||*expected==queue);worn=queue;++applies;++g_story_dresses;drop();return 1;}'
assert code.count(once) == 1
code = code.replace(once, once.replace('drop();return 1;', 'drop();if(after_put)after_put();return 1;'))
code = code.replace('struct Put {', 'std::function<void()> after_put;\nstruct Put {', 1)
code = '#include <functional>\n' + code
# Replace the garment harness's single-kind stubs with the production slot lookup.
code = code.replace('std::unordered_set<uint32_t> g_wd_mask_ids;', '')
slot_stub, = (s for s in code.splitlines() if s.startswith('uint32_t wd_slot(') and '{' in s)
code = code.replace(slot_stub, '')
a, b = code.index('int wd_kind_of('), code.index('bool wd_fits_sex(')
code = code[:a] + part('wear.inc','struct WdKit {','double wd_ms()') + r"""
std::unordered_map<uint32_t,uint32_t> g_wd_slot;
std::unordered_map<uint32_t,int> g_wd_slot_kind;
std::vector<std::vector<uint32_t>> g_wd_kind_slots(WD_N);
int wd_kind_by_page(uint32_t){return -1;}
""" + part(
    'wear.inc','uint32_t wd_slot(', '// the catalog piece a worn') + part(
    'wear.inc','std::vector<uint32_t> wd_places(', '// Slots with no loaded shop') + part(
    'wear.inc','std::unordered_set<uint32_t> g_wd_mask_ids;', '// A hair style the game') + code[b:]
code = code.replace('bool wd_in_kind(int k,uint32_t h){return wd_kind_of(h)==k;}',
                    part('wear.inc','bool wd_in_kind(', '// a catalog piece the game takes'))
code += part('item_defs.inc','constexpr uint32_t NK_TYPE_', 'int g_nk_def') + r"""
uint32_t definition=0;
uint32_t nk_def_type(uint32_t){return definition;}
bool nk_has(const uint32_t* t,size_t n,uint32_t h){return std::binary_search(t,t+n,h);}
""" + 'bool nk_defined_clothing(' + (src/'item_defs.inc').read_text().split('bool nk_defined_clothing(')[1] + part(
    'other_look.inc','bool ol_clothing(', 'struct OlState') + r"""
constexpr uint64_t vicki=0x63073D1EE4A0783Aull;
struct PersonRead { Outfit items; };
struct OlState {enum {Hold,On} st=On; uint32_t who=PERSCHAR_JASON;
    uint64_t model=0,cloth_model=0; bool exact=false,read_only=false;Outfit items,own,own_cloth,exact_clothes;} g_ol;
PersonRead fixture;
bool person_load(uint64_t model,PersonRead& r){assert(model==vicki);r=fixture;return true;}
""" + part('other_look.inc','const std::vector<Item>& person_cloth(uint64_t model)\n{',
           'std::vector<Item> gt_game_cloth(uint32_t who);') + r"""
const auto OL_JASON=PERSCHAR_JASON;
bool g_ol_bare=false;
Outfit g_ol_dress;
int g_cc_marks=0;
int wd_sex_of_model(uint64_t model){return model==vicki?1:0;}
void wd_sex_sync(){}
int skin_mark(uint32_t){return 0;}
void marks_note(const char*,const std::string&){}
void bn_keep_into(auto&,const auto&,auto,int){}
void bn_ready_into(auto&,int){}
bool full_pick(uint32_t,uint64_t){return false;}
Outfit gt_game_cloth(uint32_t){return {};}
bool un_manual_on(){return false;}
Outfit retain_layers(uint32_t,Outfit look,const Outfit&,const Outfit*){return look;}
""" + part(
    'other_look.inc','bool ol_cross() {', '// A list read back') + r"""
void slot(uint32_t h,uint32_t place,int k){
    g_wd_slot[h]=place;
    g_wd_slot_kind.emplace(place,k);
    g_wd_kind_slots[k].push_back(place);
}
void extra(Item item,int k,uint64_t model){
    g_wd_extra_of[item.h]=g_wd_extra.size();
    g_wd_extra.push_back({item.h,item.v,k,0,model});
}
unsigned looks=0;
// #112: a closed collar and a necklace share no place, and the game still wears only one of them. It takes the garment
// off when the necklace comes back (players' logs: the top 2e253f6e with c3a087dc in 0.40.1, the dress 0e758813 with
// 33b535e4 in 0.41.1). The garment has to come back at once, the other jewellery stays, and a new outfit of the game's
// is never undone.
unsigned taken_off(){
    struct Case { uint32_t who; Item cloth,gem,watch,other; };
    const Case cases[]={
        {PERSCHAR_LUCIA,{0x2e253f6e,WD_BASE},{0xc3a087dc,WD_BASE},{0x4a5c93b6,WD_BASE},{0x9e7e7a99,WD_BASE}},
        {PERSCHAR_LUCIA,{0x0e758813,WD_BASE},{0x33b535e4,WD_BASE},{0x4a5c93b6,WD_BASE},{0x9e7e7a99,WD_BASE}},
        {PERSCHAR_JASON,{0x29bb85ee,WD_BASE},{0x0eb4140c,WD_BASE},{0xddaa75d6,WD_BASE},{0x15dad4dc,WD_BASE}},
    };
    const Item shoes{0x7a11ab1e,WD_BASE};
    enum {Quiet,Echo,Missed,NewOutfit,TakenOff,WatchToo,Never,Count};
    unsigned bad=0,done=0;
    uint32_t place=0x51000000;
    for(const auto& c:cases){
        g_who_played=g_cc_who=c.who;sex=c.who==PERSCHAR_JASON?2:1;
        slot(c.gem.h,++place,22);slot(c.watch.h,0x7fe84e9e,23);slot(c.cloth.h,++place,wd_find(c.cloth.h)->cat);slot(c.other.h,++place,wd_find(c.other.h)->cat);
        for(Item i:{c.cloth,c.gem,c.watch,c.other})assert(wd_fits(*wd_find(i.h),sex));
        for(int mode=0;mode<Count;++mode)for(bool late:{false,true}){
            garment::tick(false);++actor;++g_load_over_gen;g_now+=30;g_gt_game.clear();
#ifdef GARMENT_CLASHES
            garment::clashes.clear();
#endif
            g_wear={};g_wear.kinds[22]={c.gem};g_wear.kinds[23]={c.watch};
            const auto refuse=[&]{
                const bool gem=contains(worn,c.gem.h),watch=contains(worn,c.watch.h);
                if(gem || (mode==WatchToo && watch))std::erase(worn,c.cloth);
                if(mode==Never && applies)std::erase(worn,c.cloth);
            };
            unsigned puts=0;
            after_put=[&]{
                ++puts;
                const Outfit asked=worn;
                refuse();
                if(mode==Echo || mode==WatchToo || (mode==Never && late)){  // the second call, with the very same list
                    ++g_story_dresses;g_gt_game[c.who]={g_now,asked,true};
                }
                if(mode==Missed){++g_story_dresses;}                       // a call the gate did not see
                if(mode==NewOutfit && puts==1){                            // the game dresses the person anew right then
                    worn={c.other,shoes};++g_story_dresses;g_gt_game[c.who]={g_now,worn,true};
                }
                if(mode==TakenOff && puts==1){                             // the garment is taken off on purpose
                    worn={shoes,c.watch,c.gem};++g_story_dresses;g_gt_game[c.who]={g_now,worn,true};
                }
            };
            worn={c.cloth,shoes};applies=0;
            for(int n=0;n<40;++n){g_now+=late?.45:.1;garment::tick(true);}
            const bool cloth=contains(worn,c.cloth.h),gem=contains(worn,c.gem.h),watch=contains(worn,c.watch.h);
            bool ok=true;
            if(mode==Quiet || mode==Echo)ok=cloth && !gem && watch && puts==2;
            if(mode==WatchToo)ok=cloth && !gem && !watch && puts==3;
            if(mode==Missed)ok=puts<=2;       // not provable: left as before, and no endless repeats
            if(mode==NewOutfit)ok=!cloth && contains(worn,c.other.h) && gem && watch;
            if(mode==TakenOff)ok=!cloth && gem && watch && puts==1;
            if(mode==Never)ok=puts<=4;
            ok&=contains(worn,shoes.h);
            if(!ok)printf("  %08x case %d late=%d: garment %d necklace %d watch %d after %u writes\n",c.cloth.h,mode,late,cloth,gem,watch,puts);
            bad+=!ok;++done;
            if(mode!=Quiet || !cloth)continue;
            // With another top the necklace comes back. With the first one it stays off, without another try.
            worn={c.other,shoes,c.watch};
            for(int n=0;n<40;++n){g_now+=.2;garment::tick(true);}
            const bool back=contains(worn,c.gem.h) && contains(worn,c.other.h);
            const auto before=puts;
            worn={c.cloth,shoes,c.watch};
            for(int n=0;n<40;++n){g_now+=.2;garment::tick(true);}
            const bool calm=worn==Outfit({c.cloth,shoes,c.watch}) && puts==before;
            if(!back || !calm)printf("  %08x other top: necklace back %d, first top left alone %d\n",c.cloth.h,back,calm);
            bad+=!back+!calm;done+=2;
        }
    }
    after_put=nullptr;garment::tick(false);g_wear={};g_gt_game.clear();
    printf("jewellery that takes a garment off: %u wrong of %u\n",bad,done);
    return bad;
}
int main(){
    // An accepted wrap can use the same physical slot as a named hat.
    const Item wrap{0x0d659f20,WD_BASE},named{0x5f5ca9d3,WD_BASE};
    const Item vickiCloth{0x0505c0fb,WD_BASE}, tint{0x2ad6cf0d,WD_BASE};
    Item band{};
    for(auto p:pp::PIECES)if(pp::MODELS[p.owner]==vicki && p.h==0x11d8b4d8)band={p.h,p.v};
    assert(band.h && !is_wearable(band.h) && is_wearable(vickiCloth.h) && is_known_identity(tint.h));
    fixture.items={vickiCloth,band,tint};
    assert(person_cloth(vicki)==Outfit{vickiCloth});
    slot(band.h,0xe42fa6f7,24);
    slot(wrap.h,0xb8f8d0ae,17);
    slot(named.h,0xb8f8d0ae,19);
    assert(!ol_clothing(wrap.h) && !ol_clothing(band.h)); // slot alone cannot authorize a piece
    extra(band,24,vicki);
    extra(wrap,19,0);
    g_wd_mask_ids.insert(wrap.h);
    g_wd_extra_done=true;
    unsigned cache=person_cloth(vicki)!=Outfit({vickiCloth,band});
    assert(!ol_clothing(tint.h) && !ol_clothing(NK_JASON_LAYER));
    unsigned bleed=0,lost=0,changes=0,pending=0,guards=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        const bool jason=who==PERSCHAR_JASON;
        g_who_played=g_cc_who=who;
        sex=jason?2:1;
        const Item hat{jason?0x35d3d400u:0xcc4bf060u,WD_BASE};
        const Item gloves{jason?0xd63d6549u:0x51a1206fu,0x5a11};
        const Item shirt{jason?0x29bb85eeu:0x1d93b99cu,WD_BASE};
        const Item next{jason?0x15dad4dcu:0x9e7e7a99u,WD_BASE};
        const Item watch{jason?0xddaa75d6u:0x4a5c93b6u,WD_BASE};
        const Item newer{jason?0x617aea39u:0x5bee36d9u,0x7539};
        slot(hat.h,0xb8f8d0ae,17);
        slot(gloves.h,0xeabe0032,26);
        slot(watch.h,0x7fe84e9e,23);
        slot(newer.h,0x7fe84e9e,23);
        for(Item i:{hat,gloves,shirt,next,watch,newer})assert(wd_fits(*wd_find(i.h),sex));
        for(Item i:{hat,gloves,shirt,watch,wrap,named}){
            lost+=!ol_clothing(i.h);
            definition=NK_KIND_HAIR;assert(!ol_clothing(i.h));definition=0;
        }
        if(jason){
            g_wear={};g_ol.items={tint};
            const Outfit native={shirt,gloves,watch,wrap};
            looks+=ol_want(native)!=Outfit({tint,shirt,gloves,watch,wrap});
            g_ol.model=vicki;
            g_wear.kinds[19]={wrap};
            looks+=ol_want(native)!=Outfit({tint,vickiCloth,band,wrap});
            g_wear.kinds[19].clear();
            looks+=ol_want(native)!=Outfit({tint,vickiCloth,band});
            g_ol={};g_wear={};
        }
        for(Item i:{hat,wrap,named}){
            const int kind=wd_kind_of(i.h), other=kind==19?17:19;
            WearSet w;w.kinds[other]={};
            const Outfit original={shirt,gloves,i,watch};
            bleed+=wd_merge(original,w)!=original || !wd_worn_in(original,other).empty();
            w.kinds[other]={kind==19?hat:wrap};
            auto replacement=wd_merge(original,w);
            assert(!contains(replacement,i.h) && contains(replacement,gloves.h) && contains(replacement,watch.h));
        }
        auto tick=[](double dt){g_now+=dt;garment::tick(true);};
        for(bool remove:{false,true})for(bool late:{false,true})for(bool variant:{false,true}){
            garment::tick(false);g_wear={};++g_load_over_gen;g_now+=10;
            char line[96];
            snprintf(line,sizeof line,remove?"wearwas 23 %08x:%08x":"wear 23 %08x:%08x",watch.h,watch.v);
            assert(wd_read_line(line,g_wear));
            if(remove)assert(wd_read_line("wear 23",g_wear));
            worn={shirt,gloves,wrap};if(remove)worn.push_back(watch);
            const auto start=applies;
            tick(0);tick(.1);assert(applies==start+1 && contains(worn,watch.h)!=remove);
            if(!late)tick(.7);
            worn={variant?Item{shirt.h,1234}:next,gloves,wrap};if(remove)worn.push_back(watch);
            if(late)tick(.7);
            auto expected=worn;
            if(remove)std::erase(expected,watch);else expected.push_back(watch);
            for(int n=0;n<12;++n)tick(1.);
            changes+=worn!=expected || applies!=start+2;
            // The game can change only the hand or remove the wrist item.
            std::erase(worn,watch);worn[1].v++;
            const auto native=worn;
            auto applied=applies;
            for(int n=0;n<6;++n)tick(1.);
            assert(worn==native && applies==applied);
            // A later native wrist choice, even with a different variant, owns that slot.
            std::erase(worn,watch);worn.push_back(newer);
            auto later=worn;auto calls=applies;
            for(int n=0;n<6;++n)tick(1.);
            assert(worn==later && calls==applies);++guards;
            // Reload the same file with that newer native choice still equipped.
            ++g_load_over_gen;for(int n=0;n<6;++n)tick(1.);
            assert(worn==later && calls==applies);++guards;
        }
        for(int mode=0;mode<6;++mode){
            garment::tick(false);g_wear={};g_wear.kinds[23]={watch};worn={shirt,gloves};
            auto before=applies;
            tick(4);assert(garment::pending());
            if(mode==0)worn.back().v++;
            if(mode==1)++actor;
            if(mode==2)++g_load_over_gen;
            if(mode==3)++g_wd_gen;
            if(mode==4)g_pe.on=true;
            if(mode==5)worn.push_back(newer);
            auto live=worn;tick(.1);assert(!garment::pending() && worn==live && applies==before);++guards;
            g_pe.on=false;
            if(mode==0 || mode==5){
                worn={shirt,gloves};
                for(int n=0;n<10;++n)tick(1.);
                pending+=worn!=Outfit({shirt,gloves,watch}) || applies!=before+1;
            }
        }
    }
    printf("wrong outfit transitions %u/16, cancelled request recovery %u/4, mask/hat bleed %u/6, lost clothing classifications %u/12, Vicki cache %u/1, Jason/Vicki looks %u/3, guards passed %u/44\n",
           changes,pending,bleed,lost,cache,looks,guards);
    assert(guards==44);
    const unsigned stripped=taken_off();
    return changes+pending+bleed+lost+cache+looks+stripped;
}
"""
with tempfile.TemporaryDirectory() as d:
    exe = Path(d)/'accessories'
    subprocess.run(['clang++','-std=c++20','-O0','-g0','-fsanitize=address,undefined','-I',src,
                    '-x','c++','-','-o',exe] + (['-DGARMENT_CLASHES'] if 'std::vector<Clash> clashes;' in (Path(src)/'garment.inc').read_text() else []), input=code, text=True, check=True)
    subprocess.run([exe], check=True)

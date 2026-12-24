"""Offline replay of the player and mirror gate using a selected whole look."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess, sys
root = Path(__file__).resolve().parents[1]
fixture = (root/'tests/garment.py').read_text()
exec(fixture[:fixture.index('# Exercise the production transaction')])
code = code[:code.index('int wardrobe_test()')]
code = code.replace('namespace zt { constexpr uint32_t CHILD_ITEMS[]={0xffffffffu}; }', '#include "zrox_tables.hpp"\n#include "appearance_slots.hpp"')
code = code.replace('const auto*p=wd_find(h);return p?p->cat:-1;', '''if(auto p=wd_find(h))return p->cat;
    for(auto p:ps::PLACES)if(p.slot==wd_slot(h))return p.kind;
    return -1;''')
code = code.replace('return wd_fits_sex(p.sex,sex);','return hairfit::fits(p,sex);').replace('bool wd_fits_sex(', '#include "hairfit.inc"\nbool wd_fits_sex(')
code += r"""
using Row=std::vector<Item>;
constexpr uint32_t PERSCHAR_LUCIA=0xd058819f, PERSCHAR_JASON=0x072b3ff4, GT_MAX=255, OL_JASON=PERSCHAR_JASON;
template<size_t N> bool in(const uint32_t (&a)[N],uint32_t h){return std::binary_search(a,a+N,h);}
bool is_wearable(uint32_t h){return in(zt::WARDROBE,h)||in(zt::CLOTHING,h);}
std::map<unsigned,unsigned> slots;
uint32_t wd_slot(uint32_t h){return slots.count(h)?slots.at(h):0;}
#include "story_body.inc"
const wd::Piece* wd_piece_of_item(uint32_t h){return wd_find(h);}
struct Owner{bool in;double last;};std::map<uint64_t,Owner> g_wd_owner;
int wd_hold_set(const WearSet&){return 2;}
#include "story_style.inc"
story_style::Baseline g_native_style;
uint32_t g_who_played,g_cc_who,g_load_over_gen=1,g_wd_gen=3,g_cc_marks;
uint64_t g_full_model;
int sex;
bool g_game_cut,g_load_now,g_load_screen,g_bs_on,g_wear_cross,g_gt_test,g_story_editor_hide,g_story_manual,loading,activity;
bool g_gt_on=true,g_ol_bare,g_wheel_picked,saving;
bool story_saving(){return saving;}
struct {bool on=false,open=false;} g_subj,g_cc,g_pe;
struct {bool dress_v2=false,salon_picks=true,custom_looks=true,enabled=true,body_meshes=true,glasses=true,skip_noise=false;
    uint64_t src_model;std::unordered_set<unsigned> skip,remove;} g_cfg;
enum class Stage {Ready}; Stage g_stage=Stage::Ready;
struct OlState {enum State {Hold,On} st=On;unsigned who=PERSCHAR_JASON;uint64_t model,cloth_model;Row items,own,own_cloth;} g_ol;
bool ol_on(){return g_who_played==PERSCHAR_JASON;}
Row g_src_items,g_ol_dress;
WearSet g_wear;
const WearSet* g_wd_bake_saved=nullptr;
uintptr_t player=123;
uintptr_t real_player_ptr(){return player;}
uint32_t gt_who_of(uintptr_t){return g_who_played;}
int wd_main_sex(uint32_t){return sex;}
bool full_pending(uint32_t){return loading;}
bool full_pick(uint32_t w,uint64_t m){return w==g_cc_who && g_full_model && m==g_full_model;}
bool shower_active(uint32_t){return activity;}
bool un_manual_on(){return false;}
bool orig_due_for(uint32_t){return false;}
bool game_layers(uint32_t w){return g_gt_on && w==g_who_played && !g_bs_on && !g_pe.on && !g_gt_test && !activity;}
bool gt_active(uint32_t){return g_gt_on;}
bool gt_copy_activity(uint32_t){return false;}
bool ol_clothing(uint32_t h){return is_wearable(h);}
bool ol_cross(){return false;}
bool story_ok(uint32_t w,const Row& row){
    auto s=story_body::inspect(row);
    return story_body::own(w,s)||story_body::selected(s,row,w==PERSCHAR_LUCIA?g_src_items:g_ol.items,g_cfg.body_meshes,w);
}
Row story_restore(uint32_t,Row,Row){return {};}
const Row* story_look(uint32_t w){  // story_repair.inc (hollow_fix): the played one's chosen look, as story_ok above
    // (production also returns Jason's look while it is being applied, OlState::Apply: this harness's OlState has only
    //  Hold and On, so for every state it can reach this is the production answer - review 12-19, finding 9)
    if(w==PERSCHAR_LUCIA && g_cfg.enabled && g_stage==Stage::Ready && !g_src_items.empty()) return &g_src_items;
    if(w==PERSCHAR_JASON && g_ol.who==w && ol_on() && !g_ol.items.empty()) return &g_ol.items;
    return nullptr;
}
struct {Row outfit,asked;uint32_t who=0;}g_activity;
bool keep_whole_layers(unsigned,const Row&,const Row&){return false;}
const Row& person_cloth(uint64_t){static const Row v;return v;}
Row gt_game_cloth(unsigned){return {};}
void wd_sex_sync(){}
int skin_mark(uint32_t){return 0;}
void marks_note(const char*,const std::string&){}
std::string g_custom_text;
constexpr unsigned SRC_NOISE_LAYER=7,SRC_GLASSES=8;
bool src_never(uint32_t){return false;}
bool is_body_mesh(uint32_t h){return story_body::place(h)==story_body::upper || story_body::place(h)==story_body::lower;}
Row wd_on_main(Row w,uint32_t){return g_wear.empty()?w:wd_merge(w,g_wear);}
Row retain_layers(uint32_t,Row,const Row&,const Row* = nullptr);
""" + section('dressgate.inc','struct ShowerOutfit {','ShowerOutfit g_shower;') + section(
    'dressgate.inc','bool gt_preview_piece(const Item& i)\n{','bool gt_copy_activity(') + section(
    'dressgate.inc','void gt_whole_hair(', 'std::vector<Item> companion_clothes(') + section(
    'dressgate.inc','// Keep the selected face/body. Every garment','// Sample the played actor') + section(
    'plugin.cpp','std::vector<Item> want_from_plain(', '    const bool cross = src_cross()') + r"""
    assert(false);return {};
}
""" + section('plugin.cpp','std::vector<Item> want_from(const std::vector<Item>& lucia) {','\n') + section(
    'other_look.inc','std::vector<Item> ol_want(', '// A list read back') + section(
    'dressgate.inc','// dress2 (dress_v2_game.inc sets these', 'std::string gt_diff(') + section(
    'dressgate.inc','std::vector<Item> gt_copy_want(', 'bool activity_answer(') + r"""
#include "dress_v2.inc"
""" + section('dress_v2_game.inc','dv2::Memory g_dv2_mem;', '// ---- the dress gate\'s own-body path') + section(
    'dress_v2_game.inc','void dv2_note_played(', '// ---- the F5 copy:') + section(
    'dress_v2_game.inc','std::vector<Item> dv2_copy_want(', '// ---- a request that drops') + r"""
int main(){
    unsigned fail=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        bool lucia=who==PERSCHAR_LUCIA;
        sex=lucia?1:2;
        g_who_played=g_cc_who=who;
        g_cfg.enabled=lucia;
        g_cfg.src_model=g_ol.model=g_full_model=lucia?0x63073D1EE4A0783Aull:0x7BECE0542858499Bull;
        Row& actor=lucia?g_src_items:g_ol.items;
        unsigned n;
        assert(scanf("%u",&n)==1 && n && n<255);
        while(n--){Item i;unsigned sl;assert(scanf("%x%x%x",&i.h,&i.v,&sl)==3);actor.push_back(i);slots[i.h]=sl;}
        assert(story_ok(who,actor) && !story_body::own(who,story_body::inspect(actor)));
        Row orig;
        auto add=[&](const auto& list){for(auto p:list)orig.push_back({p.h,p.variant});};
        if(lucia)add(story_body::lucia);else add(story_body::jason);
        g_native_style.observe(player,++g_load_over_gen,orig,who);
        auto show=[&](const Row& row){return gt_want(who,row);};
        auto mirror=[&](const Row& row){return g_cfg.dress_v2 ? dv2_copy_want(who,row) : gt_copy_want(who,row);};
        auto tick=[&](const Row& row){return lucia?want_from(row):ol_want(row);};
        auto replace=[](Row row,int k,Item i){
            std::erase_if(row,[&](Item old){return wd_kind_of(old.h)==k || story_body::place(old.h)==(k==31?story_body::hair:story_body::colour);});
            row.push_back(i);return row;};
        auto strip=[](Row row){std::erase_if(row,[](Item x){int k=wd_kind_of(x.h);return k==31 || k==32;});return row;};
        for(bool v2 : {false,true}){
            g_cfg.dress_v2=v2;
            g_dv2_admit=v2?dv2_admit_hook:nullptr;
            dv2_note_played(who,player,actor);
            fprintf(stderr,"Barber mode dress_v2=%d on %s\n",v2,lucia?"Vicki":"Jason swap");
            const Row normal=show(actor);
            // Shared accessories mark the Jason capture as mixed. An empty result
            // asks for no substitution. Keep that behaviour and test upkeep separately.
            assert(lucia?(!normal.empty() && story_ok(who,normal)):normal.empty());
            if(!lucia){
                // A native wardrobe change must keep the selected body.
                // Simulate two outfits, then add and remove each wheel item.
                const unsigned gear[]={0x0b33daf3,0x7c0f552b,0x2a434c52};
                auto check=[&](const Row& clothes){
                    Row request=orig;
                    request.insert(request.end(),clothes.begin(),clothes.end());
                    auto played=show(request);
                    assert(!played.empty());
                    for(const auto& row:{played,mirror(request),tick(played)}){
                        assert(story_body::selected(story_body::inspect(row),row,actor,true,who));
                        Row got;
                        for(auto i:row) if(gt_preview_piece(i))got.push_back(i);
                        assert(got==clothes);
                    }
                };
                for(auto shirt:{0x250779e3u,0xdc09f658u}){
                    Row clothes{{shirt,WD_BASE},{0x29f12aa7,WD_BASE}};
                    check(clothes);
                    for(auto h:gear){
                        clothes.push_back({h,WD_BASE});
                        check(clothes);
                        clothes.pop_back();
                        check(clothes);
                    }
                }
                puts("PASS Jason wardrobe, hat, glasses and armour on player, mirror and upkeep");
            }
            const Item dye{0x321a31ce,WD_BASE};
            const Row base=tick(actor);
            const Item example{lucia?0x0099fbbcu:0x02a9c05cu,WD_BASE};
            const Row hair=replace(actor,31,example), tint=replace(actor,32,dye);
            const Row both=replace(hair,32,dye);
            assert(tick(hair)==replace(base,31,example));
            assert(tick(tint)==replace(base,32,dye));
            assert(tick(tick(both))==tick(both));
            auto direct=[&](const Row& incoming){Row out=base;gt_whole_hair(who,incoming,out);return out;};
            for(auto flag:{&g_game_cut,&g_load_now,&g_load_screen,&g_bs_on,&g_wear_cross,&g_gt_test,&g_story_manual,
                           &g_story_editor_hide,&g_cc.open,&g_subj.on,&g_pe.on,&loading}){
                *flag=true; assert(direct(both)==base); *flag=false;
            }
            // The game saves a few seconds after a purchase: the new cut stays on (#125).
            saving=true; assert(direct(both)==both && tick(both)==both); saving=false;
            g_cfg.custom_looks=false;assert(direct(both)==base);g_cfg.custom_looks=true;
            auto other=both;
            std::erase_if(other,[](auto i){return story_body::place(i.h)==story_body::head;});
            assert(direct(other)==base);
            other.push_back({lucia?0x1ffa54dcu:0x144e6ee3u,WD_BASE});
            assert(direct(other)==base);
            auto clash=hair;
            clash.push_back({example.h,77});
            assert(direct(clash)==base);
            const Item chosen{lucia?0x1d013211u:0x1db87671u,WD_BASE};
            assert(story_style::allowed(chosen,31,sex));
            g_wear.kinds[31]={chosen};
            auto pinned=replace(base,31,g_wear.kinds[31][0]);
            auto kept=pinned;
            gt_whole_hair(who,both,kept);
            assert(kept==replace(pinned,32,dye) && g_wear.kinds[31][0]==chosen);
            g_wear={};
            g_wear.kinds[32]={{0x1f0805bf,WD_BASE}};
            pinned=replace(base,32,g_wear.kinds[32][0]);kept=pinned;
            gt_whole_hair(who,both,kept);
            assert(kept==replace(pinned,31,example) && g_wear.kinds[32][0].h==0x1f0805bf);
            g_wear={};
            if(lucia){
                // IDs from the report. Two have a live slot only, one has a baked slot only.
                const unsigned reported[]={0xdb36e947,0x655ef880,0x9321322f,0xd5ce1398,0xe177ac06,
                    0x5063c02a,0x9ab945d0,0xcad7df59,0x03872713,0x058f561c,0x027e576d};
                auto verify=[&](const Row& row, Item expected){
                    assert(std::count(row.begin(),row.end(),expected)==1 && story_ok(who,row));
                    assert(!contains(row,0x49ac91c5) && !contains(row,0xee000004));
                };
                for(auto id:reported){
                    const Item cut{id,WD_BASE};
                    if(id!=0x03872713)slots[id]=story_body::hair;
                    else assert(appearance_slots::baked_slot(id)==story_body::hair);
                    auto request=replace(actor,31,cut);
                    if(request.size()==35) {
                        request.resize(32);
                        request.push_back(cut);
                    }
                    auto nativeRequest=replace(orig,31,cut);
                    verify(mirror(request),cut);
                    const auto shown=mirror(request);
                    assert(!contains(mirror(actor),id));
                    if (v2) {
                        assert(dv2_played_fresh(who)->items==actor);
                        ++g_load_over_gen;
                        assert(mirror(request)==gt_copy_want(who,request));
                        --g_load_over_gen;
                    }
                    verify(mirror(nativeRequest),cut);
                    verify(show(request),cut);
                    verify(tick(request),cut);
                    assert(shown==mirror(request) && show(actor)==normal && g_wear.empty());
                    g_game_cut=true;
                    assert(!contains(mirror(request),id) && !contains(mirror(nativeRequest),id));
                    assert(story_ok(who,mirror(request)));
                    g_game_cut=false;
                    slots.erase(id);
                }
                const Item unknown{0xdead7865,WD_BASE};
                assert(direct(replace(actor,31,unknown))==base);
                slots[0x03872713]=story_body::upper;
                assert(direct(replace(actor,31,{0x03872713,WD_BASE}))==base);
                slots.erase(0x03872713);
                puts("PASS all 11 reported cuts on Vicki and native mirror inputs, cancellation, cutscene and unknown slots");
            }

            if(!lucia && contains(actor,0x776b20b8) && actor.size()==7){
                // Same donor, only the shared accessory changes. An empty
                // gate answer is never scored as a successful substitution.
                const Row shared=actor;
                for(bool mixed:{false,true}){
                    actor=shared;
                    if(!mixed)std::erase_if(actor,[](Item i){return i.h==0x776b20b8;});
                    assert(story_ok(who,actor) && story_body::inspect(actor).mixed(who)==mixed);
                    int cuts=0, pass=0, fresh=0, stale=0, updated=0, maintained=0;
                    for(auto p:wd::PIECES){
                        if(p.cat!=31 || !wd_fits(p,sex) || contains(actor,p.h))continue;
                        ++cuts;
                        const Item cut{p.h,WD_BASE};
                        const auto req=replace(replace(actor,31,cut),32,dye);
                        for(int k:{0,31,32}){
                            const Item pin=k==31?Item{cut.h==0x1db87671u?0x02a9c05cu:0x1db87671u,WD_BASE}:Item{0x1f0805bf,WD_BASE};
                            if(k)assert(story_style::allowed(pin,k,sex));
                            dv2_note_played(who,player,actor);
                            if(k)g_wear.kinds[k]={pin};
                            auto correct=[&](const Row& row){
                                return !row.empty() && story_body::selected(story_body::inspect(row),row,actor,true,who)
                                    && story_style::single(row,31)==(k==31?pin:cut)
                                    && story_style::single(row,32)==(k==32?pin:dye);
                            };
                            auto gate=[&](const Row& row){return mixed?row.empty():correct(row);};
                            auto played=show(req);
                            pass+=gate(played);
                            fresh+=gate(mirror(req));
                            if(v2)assert(dv2_played_fresh(who)->items==actor);
                            ++g_load_over_gen;
                            if(v2)assert(!dv2_played_fresh(who));
                            stale+=gate(mirror(req));
                            --g_load_over_gen;
                            dv2_note_played(who,player,played.empty()?req:played);
                            updated+=gate(mirror(req));
                            maintained+=correct(tick(req));
                            if(k)assert(g_wear.kinds.at(k)==Row{pin});
                            g_wear={};
                        }
                    }
                    const int n=cuts*3;
                    fprintf(stderr,"Jason v2=%d %s %d cuts x 3 (shop/F5 cut/F5 dye): player=%d pre-pick=%d stale=%d refreshed=%d upkeep=%d\n",
                        v2,mixed?"passthrough":"active",cuts,pass,fresh,stale,updated,maintained);
                    assert(cuts==154);
                    if(!mixed && v2){
                        const auto req=replace(replace(actor,31,example),32,dye);
                        g_wear.kinds[31]={chosen};
                        const auto verified=show(req);
                        assert(story_style::single(verified,31)==chosen);
                        // A pin is never evidence by itself. Reject a missing
                        // first pass, a conflicting variant and a stale actor.
                        auto blocked=[&](const Row& preview){
                            Row result=actor;
                            gt_whole_hair(who,req,result,&preview);
                            assert(!contains(result,chosen.h));
                        };
                        blocked(actor);
                        blocked(replace(verified,31,{chosen.h,99}));
                        for(auto flag:{&g_game_cut,&loading,&g_load_now,&g_cc.open,&g_subj.on}){
                            *flag=true;blocked(verified);*flag=false;
                        }
                        g_cfg.skip.insert(chosen.h);blocked(verified);g_cfg.skip.clear();
                        auto old=player;player=0;blocked(verified);player=old;
                        g_wear={};
                    }
                    fail+=5*n-pass-fresh-stale-updated-maintained;
                    auto foreign=actor;
                    foreign.insert(foreign.begin(),{0x144e6ee3,WD_BASE});
                    assert(show(foreign).empty() && mirror(foreign).empty());
                }
                actor=shared;
                dv2_note_played(who,player,actor);
            }
            int count=0,native=0,played=0,copy=0,keep=0,cutscene=0,cancel=0;
            for(auto p:wd::PIECES){
                if(p.cat!=31 || !wd_fits(p,sex))continue;
                const Item cut{p.h,WD_BASE};
                if(contains(actor,p.h))continue;
                ++count;
                auto salon=replace(replace(actor,31,cut),32,dye);
                auto matches=[&](const Row& r){return story_style::single(r,31)==cut && story_style::single(r,32)==dye && story_ok(who,r);};
                const bool changed=matches(show(replace(replace(orig,31,cut),32,dye)));
                assert(changed==!contains(orig,p.h)); // existing stock cut is the native baseline
                native+=changed;
                auto a=show(salon),b=mirror(salon),c=tick(salon);
                if(!lucia)assert(a.empty() && b.empty());
                else assert(!a.empty() && !b.empty());
                played+=lucia?matches(a):a.empty();
                copy+=lucia?matches(b):b.empty();
                keep+=matches(c);
                assert(strip(normal)==strip(a) && strip(mirror(actor))==strip(b) && strip(tick(actor))==strip(c));
                g_game_cut=true;
                cutscene+=show(salon)==normal && mirror(salon)==mirror(actor) && tick(salon)==tick(actor);
                g_game_cut=false;
                cancel+=show(actor)==normal && tick(actor)==base && g_wear.empty();
            }
            printf("%s %d compatible cuts + dye: native input %d, swapped input %d, mirror %d, upkeep %d, cutscene unchanged %d, cancel %d\n",
                 lucia?"Vicki substitutions":"Dre'Quan guarded passthrough",count,native,played,copy,keep,cutscene,cancel);
            assert(count==(lucia?108:154) && cutscene==count && cancel==count);
            fail+=3*count-played-copy-keep;
        }
    }
    return fail ? 3:0;
}
"""
capture = Path(sys.argv[2]) if len(sys.argv)==3 and sys.argv[1]=='--capture' else None
keys=['63073d1ee4a0783a','7bece0542858499b']
rows = {k:[] for k in keys}
if capture is not None:
    print('Using local captured outfits',flush=True)
    key=None
    for line in capture.read_text().splitlines():
        fields=line.split()
        if not fields:continue
        if fields[0]=='person':key=fields[1].lower()
        elif fields[0]=='piece' and key in rows:rows[key].append(' '.join(fields[1:4]))
else:
    print('Using synthetic outfits',flush=True)
    for index,key in enumerate(keys):
        for n,slot in enumerate(['378ad10c','3817131d','44925bfd','ea24b45e','864b03ae','83bc550a']):
            rows[key].append(f'ee0000{index}{n} 44e21c90 {slot}')
    rows[keys[1]].append('776b20b8 44e21c90 bc5d1108')
data=''.join(str(len(rows[key]))+'\n'+'\n'.join(rows[key])+'\n' for key in keys)
with TemporaryDirectory() as folder:
    exe=Path(folder)/'replay'
    subprocess.run(['clang++','-std=c++20','-O1','-fsanitize=address,undefined','-I',src,'-x','c++','-','-o',exe],input=code,text=True,check=True)
    sys.exit(subprocess.run([exe],input=data,text=True).returncode)

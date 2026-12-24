"""Replay item changes through Jason's active-look state and body repair tick."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "source/src"
look = (src / "other_look.inc").read_text()
gate = (src / "dressgate.inc").read_text()
wait = gate[gate.index("bool ol_recovery_wait(bool mirror)"):].split("\n}", 1)[0] + "\n}\n"
compose = look[look.index("std::vector<Item> ol_want("):].split("\n}", 1)[0] + "\n}\n"
layers = gate[gate.index("std::vector<Item> retain_layers("):].split("\n}", 1)[0] + "\n}\n"
shower = gate[gate.index("struct ShowerOutfit {"):gate.index("ShowerOutfit g_shower;")]
native = gate[gate.index("std::vector<Item> story_restore("):gate.index("std::string gt_diff(")]
copy = gate[gate.index("std::vector<Item> gt_copy_want("):gate.index("bool activity_answer(")]
miss = gate.index("    auto want = gt_want(who, game);", gate.index("void gt_missed_me()"))
replay = gate[miss:gate.index("    const char* name =", miss)]
fixture = (root / "tests/story_visibility.cpp").read_text().split("int main()")[0]
state = look[look.index("struct OlState {"):look.index("void ol_word_drop(")]
active = look[look.index("    case OlState::On: {"):look.index("    case OlState::Cached: {")]
assert "o.fresh" in active and "o.was_on = true" in active
# 0.41.2 (core/redress.hpp): the whole look's re-dress rule (look_redress). Older trees have neither.
redress = (src / "core/redress.hpp").exists()
fixture = (fixture[:fixture.index("struct OlState {")] + ('#include "core/redress.hpp"\n' if redress else "") + """
struct SpawnTask {};
struct IdOut {};
constexpr uint32_t INVALID_MODEL_ID=0, OL_JASON=PERSCHAR_JASON;
""" + state + fixture[fixture.index("struct BodySwap {"):])
fixture = fixture.replace('body_meshes=true;', 'body_meshes=true, custom_looks=true' + (', look_redress=true;' if redress else ';'))
fixture = fixture.replace("bool fs_head_visible(uintptr_t,uint32_t){return false;}", """
bool headSeen;
bool fs_head_visible(uintptr_t actor,uint32_t who){
    return headSeen && actor==real_player_ptr() && who==PERSCHAR_JASON;
}""")
fixture = fixture.replace('bool on=false; uint32_t real_who=0;', 'bool on=false,cross=false; uint32_t real_who=0,who=0;')
code = fixture + r"""
bool mf_editor_open(){return g_cc.open;}
bool g_ol_kick, g_ol_kick_real, g_ol_kick_force, g_ol_bare;
bool ol_try_cached(uint64_t){return false;}
bool ol_cross(){return false;}
bool working, g_game_cut;
bool wd_at_work(){return working;}
""" + wait + r"""
bool wd_main_set_piece(uint32_t,uint32_t){return false;}
bool wd_main_set_kind(uint32_t,uint32_t){return false;}
std::vector<uint32_t> wd_places(uint32_t h){return {h};}
bool wd_share_place(const std::vector<uint32_t>& a,const std::vector<uint32_t>& b){return a==b;}
const List& person_cloth(uint64_t){static const List empty; return empty;}
constexpr Item shirt{0xdc09f658,0x1e2f0834}, extra{0x18cd978d,story_body::base};
bool ol_clothing(uint32_t h){return h==shirt.h || h==extra.h;}
constexpr unsigned GT_MAX=255;
int g_cc_marks;
List g_ol_dress;
std::vector<int> g_wd_kind_slots{1};
int wd_main_sex(uint32_t){return 2;}
bool game_layers(uint32_t){return true;}
constexpr Item watch{0x4fe62ba4,story_body::base};
bool gt_preview_piece(Item i){return ol_clothing(i.h) || i.h==watch.h;}
bool full_pending(uint32_t){return false;}
bool full_pick(uint32_t,uint64_t){return false;}
void wd_sex_sync(){}
int skin_mark(uint32_t){return 0;}
void marks_note(const char*,const std::string&){}
bool changeFace;
List wd_on_main(List l,uint32_t){
    if(changeFace) for(auto& i:l) if(i.h==0x90355d25) i.v=0x6fa34840;
    return l;
}
List gt_game_cloth(uint32_t){return {};}
// This active-look fixture has no confirmed full pick. body_presets.py exercises both real retention branches.
bool keep_whole_layers(uint32_t,const List&,const List&){return false;}
void gt_whole_hair(uint32_t,const List&,List&){}  // No catalogue in this fixture. See barber_swaps.py.
List retain_layers(uint32_t,List,const List&,const List* = nullptr);
""" + shower + layers + compose + r"""
bool g_load_now,g_wheel_picked;
uint32_t gt_who_of(uintptr_t){return g_who_played;}
bool gt_active(uint32_t){return true;}
bool gt_copy_activity(uint32_t){return false;}
bool shower_active(uint32_t){return false;}
struct {List outfit;} g_activity;
List want_from(const List&){assert(false);return {};}
bool g_wear_cross=false,g_gt_test=false;
int g_wear;
struct { List preview(uintptr_t,uint32_t,const List&,const List& selected,int,uint32_t){return selected;} } g_native_style;
""" + native + copy + r"""
""" + ("""struct {int shown;} g_salon;  // the shops' choices: tests/salon_picks.py
constexpr bool bought=false;
bool salon_lay(uint32_t,List&,int,uint64_t){return false;}
void salon_bought(uint32_t){}
""" if "salon_lay(" in replay else "") + r"""
// Stop at the decision to build a replacement after a missed player callback.
bool would_replay(const List& game,const List& shown){
    const auto who=PERSCHAR_JASON;
    bool queued=false;
    [&]{
""" + replay + r"""
        queued=true;
    }();
    return queued;
}
void shop(){
    const auto who=PERSCHAR_JASON;
    g_who_played=g_cc_who=who;
    List body;
    for(auto p:story_body::jason) body.push_back({p.h,p.variant});
    for(bool before:{false,true}) for(bool interleaved:{false,true}){
        auto game=body;
        game.insert(interleaved?game.begin()+2:game.end(),shirt);
        if(before) game.push_back(watch);
        // A later one-piece change may pass through while a full outfit
        // loads. A reorder alone must never create such a pending outfit.
        assert(gt_want(who,game)==game);
        assert(gt_copy_want(who,game)==game);
        auto shown=game;
        if(before) shown.back().v=0xb8ccc339;
        else shown.push_back(watch);
        assert(!would_replay(game,shown));
        assert(!would_replay(shown,game)); // native cancellation
        assert(gt_copy_want(who,shown)==shown);
        g_game_cut=true;
        assert(would_replay(game,shown)); // a scripted change still wins
        g_game_cut=false;
        auto mixed=shown;
        mixed.insert(mixed.begin(),{0x144e6ee3,story_body::base});
        assert(would_replay(game,mixed));
        assert(gt_copy_want(who,mixed).empty());
        auto damaged=shown;
        std::erase_if(damaged,[](Item i){return story_body::essential(story_body::place(i.h));});
        assert(would_replay(game,damaged));
        changeFace=true;
        assert(would_replay(game,shown));
        assert(story_body::inspect(gt_copy_want(who,game)).f.v==0x6fa34840);
        changeFace=false;
        game.push_back({});
        assert(gt_copy_want(who,game).empty());
    }
    puts("Jason shop: native order, watch changes, cancellation and body repairs passed");
}
void tick(){
    auto& o=g_ol;
    switch(o.st){
""" + active + r"""
    default: assert(false);
    }
}
using namespace story_body;
const List donor{{0xc98dae8b,base},{0x8c352341,base},{0x6326fdcb,base}};
List stock, damaged;
void init(bool add){
    g_who_played=g_cc_who=PERSCHAR_JASON;
    model=CC_DOLL_JASON; g_now+=100; ++g_load_over_gen;
    g_ol={}; g_ol.who=PERSCHAR_JASON; g_ol.st=OlState::On;
    g_ol.items=donor; g_ol.model=11; g_ol.fresh=true;
    g_story_fix={}; g_gt_game.clear(); g_gt_pend=-1; g_subj.on=false;
    headSeen=false; visible=1; alpha=255; writes=asks=0;
    stock=story_restore(PERSCHAR_JASON,{shirt},{});
    assert(own(PERSCHAR_JASON,inspect(stock)));
    for(auto i:stock) if(!ol_clothing(i.h)) g_ol.own.push_back(i);
    damaged=stock;
    std::erase_if(damaged,[](Item i){return essential(place(i.h));});
    assert(stripped(PERSCHAR_JASON,damaged));
    if(add) stock.push_back(extra);
    worn=ol_want(stock); app.clear();
    assert(story_ok(PERSCHAR_JASON,worn));
}
int main(){
    shop();
    int retries=0, retained=0;
    for(bool add:{false,true}){
        init(add);
        // The game completes a native clothing request before the first readback.
        worn=stock; ++g_story_dresses;
        const auto expected=ol_want(worn);
        assert(contains(expected,extra.h)==add && expected.back()==(add ? extra : shirt));
        tick();
        retries+=g_ol.st==OlState::Find && g_ol.was_on && g_ol.tries==1 &&
                 g_ol.settled.empty() && g_ol.stays.empty() && g_ol.items==donor;
        g_ol.st=OlState::Hold;
        assert(ol_want(worn)==expected);
        g_ol.st=OlState::Apply; requested=expected;
        assert(story_collection_ok(me,2));
        init(add); worn=stock; g_gt_pend=1;
        tick(); assert(ol_on() && g_ol.fresh && !g_ol.tries);
        g_gt_pend=-1; working=true; g_now+=1;
        tick(); assert(ol_on() && g_ol.fresh && !g_ol.tries);
        working=false; worn=ol_want(stock); g_now+=1;
        tick(); assert(ol_on() && !g_ol.fresh && g_ol.settled==worn);
        init(add); worn=stock; g_subj.on=true;
        tick(); assert(ol_on() && !g_ol.tries);
        // Only the played character's same-body editor copy can recover
        // through an open panel. Keep all other busy reasons intact.
        for (int why=0; why<9; ++why) {
            init(add); worn=stock; g_cc.open=true;
            g_subj.on=why!=1; g_subj.cross=why==2;
            g_subj.who=why==3?PERSCHAR_LUCIA:PERSCHAR_JASON;
            g_subj.real_who=why==4?PERSCHAR_LUCIA:PERSCHAR_JASON;
            working=why==5; g_game_cut=why==6; g_gt_pend=why==7?1:-1;
            g_story_manual=why==8?1:0;
            tick();
            assert((g_ol.st==OlState::Find)==(why==0));
            assert(g_ol.tries==(why==0?1:0) && !g_ol.played.actor);
            g_cc.open=working=g_game_cut=false;
            g_subj={};g_story_manual=0;
        }
        init(add); tick(); g_now+=1;
        worn=stock; g_ol.tries=4; g_ol.at=g_now;
        tick(); assert(ol_on() && g_ol.tries==4);
        g_now+=6; tick(); assert(g_ol.st==OlState::Find && g_ol.tries==5);
        init(add);
        tick(); assert(ol_on() && g_ol.settled==worn && !g_ol.fresh);
        g_now+=1;
        if(add) worn.pop_back(); else worn.push_back(extra);
        tick(); assert(ol_on() && !g_ol.tries);
        for(int mode:{0,1,2}){
            init(add); advance(60);
            // A dress can omit the head while the renderer catches up.
            worn.erase(worn.begin());
            const auto expected=worn;
            gt_note_game(PERSCHAR_JASON,mode ? damaged : stock,true);
            if(mode==2) app={donor.front()};
            ++g_story_dresses; ++g_wd_gen;
            advance(7); headSeen=true; advance(60);
            retained+=!writes && !asks && ol_on() && worn==expected;
            requested=expected; assert(!story_collection_ok(me,2));
        }
        // The same omission without a rendered head must still be repaired.
        init(add); advance(60); worn.erase(worn.begin()); ++g_story_dresses;
        advance(80); assert(writes==1 && own(PERSCHAR_JASON,inspect(worn)));
        init(add); worn=damaged; app=donor; headSeen=true; ++g_story_dresses;
        advance(80); assert(ol_on() && g_ol.items==donor && writes==1 && own(PERSCHAR_JASON,inspect(worn)));
        init(add); worn.erase(worn.begin()); headSeen=true; app={{0x144e6ee3,base}};
        advance(80); assert(writes==1 && own(PERSCHAR_JASON,inspect(worn)));
        init(add); g_gt_on=false; advance(60);
        worn.erase(worn.begin()); g_story_fix.outfit=0;
        advance(7); headSeen=true; advance(40);
        assert(!writes && ol_on()); g_gt_on=true;
    }
    printf("Jason add/remove: %d/2 stock reversions retried, %d/6 selected looks retained\n",retries,retained);
    return retries!=2 || retained!=6;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "jason"
    subprocess.run(["clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined",
                    "-I", src, "-x", "c++", "-", "-o", exe], input=code, text=True, check=True)
    subprocess.run([exe], check=True)

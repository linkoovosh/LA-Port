"""bodysteal (12-15): the stolen body (Copy -> Body) reaches the world, lines up across sexes, skin matches the head.

Part 1 reads the sources (switches, wiring). Part 2 builds the real body_presets.inc, story_body.inc, the editor's file /
Undo code and the close path with the same stand-ins as tests/body_presets.py (its fixture, a new main) and runs:
a Body copy under a copied head, Body then Head (the close set), a request our own close re-dress overtook (retried, never
reverted; bounded, then it waits for an outfit event), a body of the other sex (controls laid on the rig, Lucia's joining
piece with body_align=2, the anatomy's sex), skin match (measured tones -> per-zone amounts, saved, one Undo step) and
skin.inc's per-zone packing."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "source" / "src"
results = []


def check(name, ok, why=""):
    results.append((name, bool(ok)))
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else " - " + why), flush=True)


def read(name):
    return (SRC / name).read_text(encoding="utf-8", errors="replace")


def between(text, start, end):
    a = text.find(start)
    if a < 0:
        return ""
    b = text.find(end, a + len(start))
    return text[a:b] if b > 0 else ""


body, story, plugin, creator, cm, skin = (read(n) for n in ("body_presets.inc", "story_body.inc", "plugin.cpp", "creator.inc", "copy_modes.inc", "skin.inc"))
dv2g, gate = read("dress_v2_game.inc"), read("dressgate.inc")

# ---- Part 1: the sources
check("switches: body_keep=1, body_align=1, skin_match=1 by default, read from modmee.ini and in the template",
      all(s in plugin for s in ("bool body_keep = true;", "int body_align = 1;", "int skin_match = 1;", '"body_keep=1\\n"', '"body_align=1\\n"', '"skin_match=1\\n"',
                                'k == "body_keep"', 'k == "body_align"', 'k == "skin_match"')), "a switch is missing")
check("skin_owner=1 by default (0.42.0, a look's head is matched by its person's own body tone), read from modmee.ini and in the template",
      all(x in plugin for x in ("bool skin_owner = true;", '"skin_owner=1\\n"', 'k == "skin_owner"', "config: skin_owner=%d")), "a switch is missing")
check("1. a body is checked against any adult head worn (Checked::head_ok in worn() and compose(), the hook set by body_presets.inc)",
      "head_ok(who, seen.h) && seen.u == pair.u" in story and "head_ok(who, seen.h) && seen.u == base.u" in story and "g_bp_head_copied = head_copied;" in body
      and "in(zt::HEADS, h)" in between(body, "bool head_copied(", "\n}\n"), "head still binds the body")
check("1. the tick's base check takes the copied head too (job.checked.head_ok)", "job.checked.head_ok(target.who,s.h)" in body, "tick unchanged")
check("1. Lucia's head-from path: the chosen body follows the new head (follow(), never across another look)",
      "follow();" in between(body, "void tick()", "\n}\n") and "now.look != saved.look" in between(body, "void follow()", "\n}\n"), "no follow")
check("1. an overtaken request is asked again (race) at both places that gave the choice up, a preview still fails",
      body.count('race("') == 2 and "fail(why);" in between(body, "void race(", "\n}\n") and "raceTries" in body, "no retry")
check("1. the close set carries the saved body even when the copy never confirmed it (closing: check + compose, logged)",
      "check(saved,c)" in between(body, "Items closing(", "\n}\n") and "goes into the close set" in body, "close set unchanged")
check("1. own body: their body controls (and size) off in the same Undo step (own_shape), skin matched again",
      "body_preset::own_shape(had);" in cm and 'body_preset::match_skin("own body back")' in cm, "own body keeps the donor's controls")
check("2. a body of the other sex: controls laid on the rig (aligned / shape_for), size, joining piece (body_align=2)",
      "out.controls = aligned(out.controls, j);" in body and "body_preset::shape_for(donor.model, donor.dofs)" in cm and "body_preset::size_of(donor.model, donor)" in cm and "g_cc_size = size;" in cm
      and "std::clamp(r.frame, CC_MIN_SIZE, CC_MAX_SIZE)" in body
      and "out.drop_join = g_cfg.body_align >= 2" in body, "alignment not wired")
check("3. skin.inc: per-zone amounts in the table the stub reads, the stub, the rebuild, the F5 copy (no neck estimate on top)",
      all(s in skin for s in ("std::atomic<int> zones{0};", "zones = sk_who_zones(model)", "sk_zone_tone(tone, shift, z, zones)", "t_sk_zones = zones;",
                              "local.zones = g_cc.cmp ? 0 : sk_zpack(g_cc_zone);", "e->zones = sk_zpack(g_cc_zone);")), "zones not wired")
check("3. skin match: saved with the character (skinzone), in Undo (CcSnap), reset with the Body page and a new file",
      'fprintf(f, "skinzone %d %d %d\\n"' in creator and 'sscanf(line, "skinzone %d %d %d"' in creator and "std::copy(std::begin(g_cc_zone), std::end(g_cc_zone), s.zone);" in creator
      and creator.count("g_cc_zone[0] = g_cc_zone[1] = g_cc_zone[2] = 0;") >= 2, "not saved")
people = between(creator, "    } else if (g_cc.page == P_PEOPLE) {", "    } else if (g_cc.page == P_PELOOK && g_pe.on) {")
check("3. the Copy page's Skin match row (Body to head | Head to body | Off) and its press",
      'cc_row(v, 7, "Skin match\\x1f" "Body to head|Head to body|Off", A_SKIN_MATCH' in people and "case A_SKIN_MATCH:" in creator and "cpy_skin_press(chip)" in creator,
      "no row")
check("3. a Body copy and a Head copy match the skin (Head: in the dispatch, cpy_head itself untouched - headsteal owns it)",
      'body_preset::match_skin(("body from " + name).c_str())' in cm and 'body_preset::match_skin(("head of " + r.text).c_str())' in cm
      and "match_skin" not in between(cm, "void cpy_head(", "\n}\n"), "not matched")

# ---- Part 2: the real code (tests/body_presets.py's fixture, a new main)
bp_py = (ROOT / "tests" / "body_presets.py").read_text()
ns = {"__file__": str(ROOT / "tests" / "body_presets.py")}
exec(compile(bp_py[:bp_py.index("with tempfile.TemporaryDirectory()")], "body_presets.py", "exec"), ns)
code = ns["code"]
head = code[:code.index("int main(){")]
# Copy face's story check (face_copy_ui.inc fc_story_ok: the outfit judged with the story's own head under the copied one);
# the shared fixture stubs it to false ("no copied face here") - here it is set by the test (S1, S2)
stub = 'bool fc_story_ok(uint32_t,const std::vector<Item>&){return false;}'
assert head.count(stub) == 1
head = head.replace(stub, 'bool (*g_test_fc)(uint32_t,const std::vector<Item>&) = nullptr;\n'
                          'bool fc_story_ok(uint32_t w,const std::vector<Item>& i){return g_test_fc && g_test_fc(w,i);}')


def fn(text, start):
    return between(text, start, "\n}\n") + "\n}\n"


zones = between(skin, "int sk_zpack(", "\nstruct SkList {")  # sk_zpack, sk_zof, sk_zone_extra, sk_zone_tone
MAIN = zones + r"""
int checks=0;
#define CHECK(x) do{ if(!(x)){fprintf(stderr,"FAILED line %d: %s\n",__LINE__,#x);return 1;} ++checks; }while(0)
std::vector<std::pair<uint32_t,float>> g_jason_dofs_seed;
void setup(uint32_t who){
    bp::forget();g_cc_undo.clear();g_cc_redo.clear();g_ol={};g_cfg={};
    g_cc_who=g_who_played=g_subj.real_who=g_subj.who=who;
    const bool j=who==PERSCHAR_JASON;
    sex=j?2:1;
    model=j?CC_DOLL_JASON:g_lucia_model;
    g_cc.open=g_subj.on=true;++g_subj.since;
    g_ol.who=who;g_ol_kick=j;g_head_active=0;
    worn=rebuild(who,{{1,base}},[](unsigned){return false;});
    g_src_head=inspect(worn).h.h;
    if(j){for(auto& i:worn){if(place(i.h)==face)i.v=0x6fa34840;if(place(i.h)==hair)i.v=0x2324;}}
    else worn.push_back({0xc3705dc9u,0x2324});
    worn.push_back({0xdc09f658,0x123});
    worn.push_back({0x77448899,0x8899});
    g_wear={};g_cc_over.clear();g_cc_size=0;g_cc_zone[0]=g_cc_zone[1]=g_cc_zone[2]=0;
    reject=corrupt=refused=lost=waiting=drop_once=false;resident_now=true;
}
const Item copied{zt::HEADS[4],base};
void copy_head(){  // Copy -> Head: the face rides on the set; the copy's re-dress puts it on
    for(auto& i:worn)if(place(i.h)==head)i=copied;
    g_wear.face.model=ids[4];g_wear.face.pieces={copied};g_wear.face.places={facecopy::P_HEAD};g_wear.face.name="Person4";
}
template<class F> bool until(F f,int n){while(n--){if(f())return true;step();}return f();}
int main(){
    g_test_fc=[](uint32_t w,const std::vector<Item>& items){
        if(!g_wear.face.on())return false;
        const Item own=inspect(rebuild(w,{{1,base}},[](unsigned){return false;})).h;
        List under=items;
        for(auto& i:under)for(const auto& p:g_wear.face.pieces)if(i.h==p.h)i=own;
        return story_ok_plain(w,under);
    };
    std::filesystem::create_directory("modmee_people");
    for(int i=0;i<8;i++){
        ids.push_back(i==6?CHILD_MODELS[0]:ADULT_MODELS[i]);
        g_people.push_back({"test"+std::to_string(i),"Person"+std::to_string(i)});
        tags[i].skin=1;
        file(i,parts(i));
    }
    int s1=0,s3=0;
    for(uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        const bool j=who==PERSCHAR_JASON;
        // ---- S1 (test14): Body copies with a copied head on - the body meshes must change
        for(bool keep:{false,true}){
            setup(who);g_cfg.body_keep=keep;
            copy_head();
            const List before=worn;
            bp::open();CcView v;bp::rows(v);
            CHECK(bp::take(ids[2],"Person2").empty());
            step(12);
            if(keep){
                CHECK(inspect(worn).u==parts(2)[1] && inspect(worn).l==parts(2)[2] && inspect(worn).h==copied && bp::kept.id==bp::saved);
                CHECK(without(worn)==without(before));  // head, hair, clothes stay
                CHECK(bp::take(ids[3],"Person3").empty());step(12);  // a second Body copy under the same head
                CHECK(inspect(worn).u==parts(3)[1] && inspect(worn).h==copied);
                ++s1;
            } else
                CHECK(inspect(worn).u==inspect(before).u);  // test12/test14: the upper never changed
            bp::leave();
        }
        // ---- S2: Body, then a Head copy - the body stays chosen and is in the close set
        setup(who);g_cfg.body_keep=true;
        bp::open();{CcView v;bp::rows(v);}
        CHECK(bp::take(ids[2],"Person2").empty());step(12);
        CHECK(inspect(worn).u==parts(2)[1]);
        copy_head();step(8);
        CHECK(bp::saved.body==ids[2] && bp::active.worn(who,worn) && inspect(worn).u==parts(2)[1]);
        List own=worn;bp::replace(own,bp::active.base);
        List closed=bp::closing(own,false);
        CHECK(inspect(closed).u==parts(2)[1] && inspect(closed).l==parts(2)[2] && inspect(closed).h==copied);
        bp::kept={};closed=bp::closing(own,false);  // never confirmed on the copy: checked and composed at the close
        CHECK(inspect(closed).u==parts(2)[1]);
        g_cfg.body_keep=false;  // test12: the copied head unbinds the body
        CHECK(!bp::active.worn(who,worn) && inspect(bp::closing(own,false)).u==inspect(own).u);
        g_cfg.body_keep=true;
        // the copied head off again (own head back): the body stays
        for(auto& i:worn)if(place(i.h)==head)i=inspect(own).h.h?inspect(rebuild(who,{{1,base}},[](unsigned){return false;})).h:i;
        g_wear.face={};step(8);
        CHECK(bp::saved.body==ids[2] && bp::active.worn(who,worn));
        bp::leave();
        // ---- S3: the world transfer overtaken by our own close re-dress: asked again, never reverted
        for(bool keep:{false,true}){
            setup(who);g_cfg.body_keep=keep;
            const List start=worn;
            bp::open();{CcView v;bp::rows(v);}
            CHECK(bp::take(ids[2],"Person2").empty());step(12);
            CHECK(inspect(worn).u==parts(2)[1]);
            bp::leave();g_cc.open=g_subj.on=false;worn=start;
            waiting=true;
            CHECK(until([]{return bp::job.put.st!=0;},20));
            worn.back().v++;  // the close re-dress / composer wrote the outfit meanwhile
            waiting=false;step(2);
            if(!keep){
                CHECK(bp::saved.body!=ids[2]);  // test12: "Outfit changed or incomplete. Previous choice kept." - the choice reverted
                continue;
            }
            CHECK(bp::saved.body==ids[2] && bp::tries==1);
            step(15);
            CHECK(inspect(worn).u==parts(2)[1] && bp::played.id==bp::saved && bp::tries==0);
            // bounded: overtaken five times - it stops asking (nothing polled) until the next outfit event
            worn=start;bp::played={};bp::active={};bp::kept={};
            for(int k=0;k<5;++k){
                waiting=true;
                CHECK(until([]{return bp::job.put.st!=0;},40));
                worn.back().v++;waiting=false;step(1);
            }
            CHECK(bp::gave.on && bp::saved.body==ids[2] && bp::tries==0);
            const List held=worn;const int w0=writes;
            step(60);
            CHECK(worn==held && writes==w0 && !bp::job.actor);
            ++g_wd_gen;  // an outfit event (a wardrobe change)
            step(15);
            CHECK(inspect(worn).u==parts(2)[1] && !bp::gave.on);
            ++s3;
        }
        // ---- S4: a body of the other sex (copy_any_sex=1): controls laid on this rig, joining piece, anatomy's sex
        setup(who);g_cfg.copy_any_sex=true;g_cfg.body_align=2;
        g_lucia_dofs={{0x722b3991u,.2f},{0x334633c1u,.3f}};
        g_jason_dofs={{0x722b3991u,.5f},{0x334633c1u,.1f}};
        {
            bp::Checked c;
            CHECK(bp::check(bp::current(ids[5]),c) && c.cross && c.sex==3-sex);
            float v=-9;for(auto& p:c.controls)if(p.first==0x722b3991u)v=p.second;
            const float mine=j?.5f:.2f,kind=j?.2f:.5f;
            CHECK(std::fabs(v-(mine+(.65f-kind)))<1e-5f);  // their difference from their sex's story body, on this body
            CHECK(c.drop_join==!j);
            if(!j){
                List l=worn;
                CHECK(std::any_of(l.begin(),l.end(),[](Item i){return place(i.h)==bp_story_join;}));
                c.compose(who,l);
                CHECK(inspect(l).u==parts(5)[1] && std::none_of(l.begin(),l.end(),[](Item i){return place(i.h)==bp_story_join;}));
                bp::active=c;
                const List back=bp::before_look(who,l);
                CHECK(std::any_of(back.begin(),back.end(),[](Item i){return i.h==bp_story_join_piece;}));
            }
            bp::active=c;
            int s=j?2:1;uint64_t m=0;
            CHECK(bp::body_of(who,s,m) && s==3-sex && m==ids[5]);
            g_cfg.body_align=0;s=j?2:1;m=0;
            CHECK(!bp::body_of(who,s,m) && s==(j?2:1) && !m);
            g_cfg.body_align=1;bp::Checked c1;
            CHECK(bp::check(bp::current(ids[5]),c1) && c1.cross && !c1.drop_join);
            g_cfg.body_align=0;bp::Checked c0;
            CHECK(bp::check(bp::current(ids[5]),c0) && c0.cross && !c0.drop_join);
            float v0=-9;for(auto& p:c0.controls)if(p.first==0x722b3991u)v0=p.second;
            CHECK(std::fabs(v0-.65f)<1e-5f);  // body_align=0: as read (test12)
            g_cfg.body_align=1;
            // shape_for: a same-sex body's controls as read; the other sex's laid on (a control this rig lacks: dropped)
            const bp::Shape dofs{{0x722b3991u,.65f},{0xabcdu,.4f}};
            CHECK(bp::shape_for(ids[2],dofs)==dofs);
            const auto a=bp::shape_for(ids[5],dofs);
            CHECK(a.size()==1 && a[0].first==0x722b3991u);
            CHECK(bp::cross_of(ids[5]) && !bp::cross_of(ids[2]));
            bp::active={};
        }
        g_lucia_dofs.clear();g_jason_dofs.clear();
    }
    // ---- S5: skin match - measured tones -> per-zone amounts
    {
        bp::Rgb h{170,125,99,true},u{97,68,56,true},l{120,90,70,true},none{};
        int z[3];
        bp::amounts(1,h,u,l,z);
        CHECK(z[0]==0 && z[1]==bp::points(u,h) && z[1]<0 && z[2]<0);  // bodyback: the calibration is bodyback.py's (S5)  // a darker body under a lighter head: lighter
        bp::amounts(2,h,u,l,z);
        CHECK(z[0]==bp::points(h,u) && z[0]>0 && !z[1] && !z[2]);  // the head darker to meet the body
        bp::amounts(2,h,none,l,z);CHECK(z[0]==bp::points(h,l));
        bp::amounts(0,h,u,l,z);CHECK(!z[0]&&!z[1]&&!z[2]);
        bp::amounts(1,h,bp::Rgb{h.r+5,h.g+5,h.b+5,true},none,z);CHECK(!z[1]&&!z[2]);  // close: left alone; unmeasured: left alone
        bp::amounts(1,bp::Rgb{255,255,255,true},bp::Rgb{0,0,0,true},none,z);CHECK(z[1]==-60);  // capped
        // match_skin on what is worn: Lucia's own head (its own torso stands for it) over Person2's body
        setup(PERSCHAR_LUCIA);
        UN_SKIN.clear();
        UN_SKIN.push_back({0x492eee75u,base,1,170,125,99});
        UN_SKIN.push_back({parts(2)[1].h,base,1,97,68,56});
        UN_SKIN.push_back({parts(2)[2].h,base,0,120,90,70});
        std::sort(UN_SKIN.begin(),UN_SKIN.end(),[](auto a,auto b){return a.item<b.item;});
        bp::saved={PERSCHAR_LUCIA,0,0,ids[2]};
        // the compiled table first (BN_SKIN: Lucia's torso 156/121/99), the local one for what it lacks
        const bp::Rgb torso=bp::measured({0x492eee75u,base},1);
        CHECK(torso.known && torso.r==156 && torso.g==121 && torso.b==99);
        CHECK(bp::measured({0x0badf00du,base},1).known==false);
        UN_SKIN.push_back({0x0badf00du,base,1,11,22,33});
        std::sort(UN_SKIN.begin(),UN_SKIN.end(),[](auto a,auto b){return a.item<b.item;});
        const bp::Rgb seeded=bp::measured({0x0badf00du,base},1);
        CHECK(seeded.known && seeded.r==11 && seeded.b==33);
        const bp::Rgb mu=bp::measured(parts(2)[1],1),ml=bp::measured(parts(2)[2],0);
        int want[3];
        bp::amounts(1,torso,mu,ml,want);
        g_cfg.skin_match=1;
        bp::match_skin("test");
        CHECK(g_cc_zone[0]==0 && g_cc_zone[1]==want[1] && g_cc_zone[2]==want[2] && (want[1] || want[2]));  // Lucia's own head: her torso stands for it
        bp::amounts(2,torso,mu,ml,want);
        g_cfg.skin_match=2;bp::match_skin("test");
        CHECK(g_cc_zone[0]==want[0] && !g_cc_zone[1] && !g_cc_zone[2]);  // (Person2's torso is close to Lucia's: no change)
        // a copied head (Copy face) is the head matched: a light one over Person2's body
        UN_SKIN.push_back({0x0badf00eu,base,2,250,240,230});
        std::sort(UN_SKIN.begin(),UN_SKIN.end(),[](auto a,auto b){return a.item<b.item;});
        g_wear.face.model=ids[4];g_wear.face.pieces={{0x0badf00eu,base}};g_wear.face.places={facecopy::P_HEAD};g_wear.face.name="Person4";
        bp::match_skin("test");
        CHECK(g_cc_zone[0]==bp::points(bp::measured({0x0badf00eu,base},2),mu) && g_cc_zone[0]>0);  // the head darker to meet the body
        g_cfg.skin_match=1;bp::match_skin("test");
        CHECK(!g_cc_zone[0] && g_cc_zone[1]<0 && g_cc_zone[2]<0);  // the body lighter to meet the light head
        g_wear.face={};
        g_cfg.skin_match=0;bp::match_skin("test");
        CHECK(!g_cc_zone[0]&&!g_cc_zone[1]&&!g_cc_zone[2]);
        // #114: the head of a picked look over Lucia's or Jason's own body. Such a head has no measured tone of its own (Mandy's:
        // in four players' logs, and nothing was matched). Its person's own torso stands for it, as for a copied head
        for(const uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
            const bool j=who==PERSCHAR_JASON;
            const Item own_u=bp::native_of(who,upper),own_l=bp::native_of(who,lower);
            const int k=j?6+1:4;
            auto look=parts(k);
            look[0]={0xda41b1aeu,base};  // a head without a measured tone (one from the logs)
            file(k,look);
            CHECK(!bp::measured(look[0],2).known && bp::measured(look[1],1).known);
            auto wear=[&]{
                setup(who);
                if(j)g_ol.st=OlState::On,g_ol.model=ids[k],g_ol.items=look;else g_cfg.enabled=true,g_cfg.src_model=ids[k],g_src_items=look;
                CHECK(bp::current(0).look==ids[k]);
                bp::saved={who,ids[k],0,bp::original};
                return 0;
            };
            if(wear())return 1;
            int want[3];
            const bp::Rgb theirs=bp::measured(look[1],1);
            bp::amounts(1,theirs,bp::measured(own_u,1),bp::measured(own_l,0),want);
            CHECK(want[1] || want[2]);
            g_cfg.skin_match=1;g_cfg.skin_owner=true;
            CHECK(bp::match_skin("own body back")=="Skin: the body's tone is moved to meet the head's.");
            CHECK(!g_cc_zone[0] && g_cc_zone[1]==want[1] && g_cc_zone[2]==want[2]);
            // the same from what is worn, at an outfit event: it stays, and comes by itself after a load
            const Seen now{{},look[0],own_u,own_l};
            bp::match_worn(who,now,"test");
            CHECK(g_cc_zone[1]==want[1] && g_cc_zone[2]==want[2]);
            g_cc_zone[0]=g_cc_zone[1]=g_cc_zone[2]=0;
            bp::match_worn(who,now,"test");
            CHECK(g_cc_zone[1]==want[1] && g_cc_zone[2]==want[2]);
            // head to body: the head moves
            g_cfg.skin_match=2;bp::match_skin("test");
            CHECK(g_cc_zone[0]==bp::points(theirs,bp::measured(own_u,1)) && !g_cc_zone[1] && !g_cc_zone[2]);
            // the look's own body under it: one person, nothing to move
            g_cfg.skin_match=1;bp::saved={who,ids[k],0,0};
            bp::match_worn(who,Seen{{},look[0],look[1],look[2]},"test");
            CHECK(!g_cc_zone[0] && !g_cc_zone[1] && !g_cc_zone[2]);
            // a head of nobody chosen: not guessed at
            bp::saved={who,ids[k],0,bp::original};
            bp::match_worn(who,Seen{{},{0x66e4bb62u,base},own_u,own_l},"test");
            CHECK(!g_cc_zone[0] && !g_cc_zone[1] && !g_cc_zone[2]);
            // skin_owner=0: as 0.41.2, no match for it and the note says so
            g_cfg.skin_owner=false;
            CHECK(bp::match_skin("test")=="Skin: this head or body is not measured - no match for it.");
            CHECK(!g_cc_zone[0] && !g_cc_zone[1] && !g_cc_zone[2]);
            // the person's record is read only later (a first session): a miss is not remembered
            g_cfg.skin_owner=true;
            file(k,parts(k));bp::match_skin("test");  // (their record shows another head: not theirs)
            CHECK(!g_cc_zone[1] && !g_cc_zone[2]);
            file(k,look);bp::match_skin("test");
            CHECK(g_cc_zone[1]==want[1] && g_cc_zone[2]==want[2]);
            file(k,parts(k));
            g_ol={};g_src_items.clear();g_cfg.enabled=false;g_cfg.src_model=0;
            g_cc_zone[0]=g_cc_zone[1]=g_cc_zone[2]=0;
        }
        setup(PERSCHAR_LUCIA);
        bp::saved={PERSCHAR_LUCIA,0,0,ids[2]};
        // saved with the character, one Undo step
        g_cfg.skin_match=1;
        const size_t steps=g_cc_undo.size();
        cc_mark(0x5B0E);bp::match_skin("undo");
        const int z1=g_cc_zone[1],z2=g_cc_zone[2];
        CHECK(g_cc_undo.size()==steps+1 && (z1 || z2));
        cc_save_to("bs.txt",false);
        g_cc_zone[0]=g_cc_zone[1]=g_cc_zone[2]=0;
        cc_load_from("bs.txt",nullptr);
        CHECK(g_cc_zone[1]==z1 && g_cc_zone[2]==z2);
        cc_undo(false);
        CHECK(!g_cc_zone[0] && !g_cc_zone[1] && !g_cc_zone[2]);
        cc_undo(true);
        CHECK(g_cc_zone[1]==z1 && g_cc_zone[2]==z2);
        UN_SKIN.clear();
    }
    // ---- S6: skin.inc's per-zone packing (one int: the stub reads the three together)
    {
        const int zz[3]={-19,25,-60};
        const int p=sk_zpack(zz);
        CHECK(sk_zof(p,0)==-19 && sk_zof(p,1)==25 && sk_zof(p,2)==-60);
        CHECK(sk_zone_tone(10,0,0,p)==-9 && sk_zone_tone(10,0,1,p)==35 && sk_zone_tone(10,0,4,p)==35 && sk_zone_tone(10,0,2,p)==-50 && sk_zone_tone(10,0,3,p)==10);
        CHECK(sk_zone_tone(10,4,1)==14 && sk_zone_tone(10,4,0)==10 && sk_zone_tone(0,0,1,0)==0);  // as before without zones
        const int big[3]={100,-100,100};
        CHECK(sk_zone_tone(90,0,0,sk_zpack(big))==100 && sk_zone_tone(-90,0,1,sk_zpack(big))==-100);
    }
    printf("PASS bodysteal: %d checks - body under a copied head x%d, close set, %d bounded retries, cross-sex, skin match, zones\n",checks,s1,s3);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    cpp = Path(d) / "bodysteal.cpp"
    cpp.write_text(head + MAIN)
    b = subprocess.run(["clang++", "-std=c++20", "-O0", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-I" + str(SRC), str(cpp),
                        "-o", str(cpp.with_suffix(""))], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if b.returncode:
        print(b.stdout[-6000:])
        check("bodysteal builds offline (real body_presets.inc, story_body.inc, editor file / Undo, close path)", False, "does not compile")
    else:
        check("bodysteal builds offline (real body_presets.inc, story_body.inc, editor file / Undo, close path)", True)
        r = subprocess.run([str(cpp.with_suffix(""))], cwd=d, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=300)
        print(r.stdout[-3000:])
        check("bodysteal behaviour: Body under a copied head, Body then Head, overtaken requests, cross-sex, skin match",
              r.returncode == 0 and "PASS bodysteal" in r.stdout, "a check failed")

failed = [n for n, ok in results if not ok]
print(f"bodysteal: {len(results) - len(failed)}/{len(results)} checks passed")
sys.exit(1 if failed else 0)

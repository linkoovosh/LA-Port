"""bodyback (12-15): a stolen body that will not come off + skin match from what is WORN (the seam at the neck).

Part 1 reads the sources (switches, wiring). Part 2 builds the real body_presets.inc, story_body.inc, the editor's file /
Undo code and the close path with tests/body_presets.py's stand-ins (its fixture, a new main) and runs: own body after a
stuck stolen body (the composer, the close set, the one bounded re-dress at an outfit event, Surprise me - Clothes' base),
skin zones from the worn items (a mismatched pair -> zones; one person's -> cleared; a load -> computed), the load wait,
and the calibration (re-derived from the compiled BN_SKIN table)."""
from pathlib import Path
import math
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


body, plugin, creator, cm, orig, skin, male = (read(n) for n in (
    "body_presets.inc", "plugin.cpp", "creator.inc", "copy_modes.inc", "orig.inc", "skin.inc", "male_colours.inc"))
tick = between(body, "void tick()", "\nstd::vector<int> catalog")

# ---- Part 1: the sources
check("switches: body_back=1 and skin_match_gain=100 by default, read from modmee.ini and in the template",
      all(s in plugin for s in ("bool body_back = true;", "int skin_match_gain = 100;", '"body_back=1\\n"', '"skin_match_gain=100\\n"',
                                'k == "body_back"', 'k == "skin_match_gain"')), "a switch is missing")
check("1. own body: the composer (dress gate own path, the copy's base, Surprise me - Clothes) never keeps a person's body",
      'own_back(who, items, "an outfit composed")' in between(body, "void compose(uint32_t who, Items& items)", "\n}\n")
      and "if (g_cfg.body_back && own_now(who))" in between(body, "void compose(uint32_t who, Items& items)", "\n}\n"),
      "compose unchanged")
check("1. own body: the close set and the game's stored appearance (one verified orig_store_repair per actor and load)",
      'own_back(g_cc_who, items, "the close set");' in between(body, "Items closing(", "\n}\n")
      and "body_preset::own_back(who, fixed, nullptr)" in orig and "guard.backed = true;" in orig
      and "orig_store_repair(who, body, fixed," in orig, "close set / stored appearance not wired")
check("1. own body: only plain adult body meshes that are no story character's piece, never a child's",
      all(s in between(body, "uint32_t stray_place(", "\n}\n") for s in ("zt::CHILD_ITEMS", "identity_piece(story_body::lucia",
                                                                         "identity_piece(story_body::jason", "zt::BODY_UPPER", "zt::BODY_LOWER")),
      "stray_place too wide")
check("1. own body: not under a look, a full look, a body swap, a person edit, a cross copy or a preview / body job",
      all(s in between(body, "bool own_now(", "\n}\n") for s in ("!saved.body", "!preview.body", "job.target.body", "!g_bs_on", "!g_pe.on",
                                                                 "!g_subj.cross", "!current(0).look", "!full_pending(who)",
                                                                 "g_cfg.body_back")), "own_now too wide")
check("1. the mismatch is read at an outfit event, logged, and put right by one re-dress (job.back), never polled again",
      "watch_worn();" in tick and "!watch.due) return;" in tick and "job.back = true" in tick and "body back: mismatch" in body
      and "give_back(" in between(body, "void fail(", "\n}\n") and "give_back(" in between(body, "void race(", "\n}\n"),
      "watch not wired")
check("1. the copy modes line says what the ped wears (worn_line) next to the record",
      "body_preset::worn_line().c_str()" in between(cm, "void cpy_log(", "\n}\n") and "capture(ped)" in between(body, "std::string worn_line()", "\n}\n"),
      "copy modes line from the record only")
check("1. an own choice is never reverted to the person's body by a failed or overtaken request (body_back)",
      "!(g_cfg.body_back && !saved.body)" in between(body, "void fail(", "\n}\n")
      and "(!saved.body && !g_cfg.body_back)" in between(body, "void race(", "\n}\n"), "own choice can revert")
check("2. skin match from what is worn: match_worn at the watch, one person's pair clears, logged with why",
      'match_worn(who, s, copy ? "worn by the F5 copy" : "worn by the played one")' in body and "one person's, no match" in body,
      "match_worn missing")
check("3. calibration: ratio of luminances (std::log), SKIN_PER_LN, the gain, still capped at 60 with the 8-step dead band",
      "std::log(ratio)" in body and "constexpr double SKIN_PER_LN = 93.0;" in body and "g_cfg.skin_match_gain" in body
      and "std::abs(a - b) <= 8" in body and "-60, 60" in between(body, "int points(", "\n}\n"), "calibration")
check("3. the Copy page's Skin note says which way to go by hand (Skin tone moves head and body alike; skin_match_gain)",
      "skin_match_gain" in between(cm, "std::string cpy_skin_line()", "\n}\n") and "cannot close it" in cm, "no hand note")
check("3. the Copy page's Match strength row (Less | As measured | More | Much more -> skin_match_gain, one Undo step, matched again)",
      'A_SKIN_GAIN, 0, cc_flags(4, cpy_gain_chip())' in creator and "case A_SKIN_GAIN:" in creator and "cpy_gain_press(chip)" in creator
      and 'ini_set("skin_match_gain"' in cm and "body_preset::rematch();" in between(cm, "void cpy_gain_press(", "\n}\n")
      and "body_preset::rematch();" in between(cm, "void cpy_skin_press(", "\n}\n") and "    , A_SKIN_GAIN" in creator, "no strength row")
check("5. the body repair: the same body repaired 3 times on one actor in one load stops (one line), a new press resets it; "
      "its own-body list never carries a person's body",
      "STORY_SAME_REPAIRS = 3" in read("story_repair.inc") and "g_story_loop = StoryLoop{};" in read("story_repair.inc")
      and 'g_bp_own_back(who, want, "the body repair")' in read("story_repair.inc") and "g_bp_own_back = own_back;" in body, "repair loop unbounded")
check("6. GUESS T-BB10: an outfit record that reads empty while she is visible is put back once per actor and load",
      "story_empty_tick(who, ptr);" in read("story_repair.inc") and "e.tried = true;" in read("story_repair.inc")
      and "g_story_outfit_back = orig_game_baseline;" in orig, "no empty-record re-establish")
check("4. a saved body's record not readable right after a load is waited for (bounded 20 s), not failed for 10 s",
      "if (wait_records(target)) return;" in tick and "g_now - loadWait.since > 20" in body, "no load wait")

# calibration re-derived from the compiled table: 100 points over ln(L99/L1) of the measured adult upper bodies
rows = [tuple(int(x) for x in m.groups()) for m in re.finditer(r"\{0x[0-9a-f]+u, 0x[0-9a-f]+u, (-?\d+), (\d+), (\d+), (\d+)\}",
                                                               male[male.index("BN_SKIN[]"):])]
L = sorted((3 * r + 6 * g + b) // 10 for p, r, g, b in rows if p == 1)
lo, hi = L[len(L) // 100], L[-len(L) // 100 - 1]
k = 100 / math.log(hi / lo)
check(f"3. SKIN_PER_LN 93 = 100 / ln({hi}/{lo}) from BN_SKIN's {len(L)} upper bodies (1st..99th percentile) = {k:.1f}",
      len(L) > 100 and abs(k - 93.0) < 1.5, f"{k:.2f}")
# skin.inc: the Body page's Skin tone moves the head too (zone 0 in the mask, sk_zone_tone returns tone for zone 0)
check("3. verified: Skin tone moves the head as well as the body (zone mask 0x17 has zone 0) - so it cannot close a neck line",
      "constexpr int SK_ZMASK = 0x17;" in skin and "const int t = zone == 1 || zone == 2 || zone == 4 ? tone + shift : tone;" in skin,
      "skin.inc changed")

# proven from data: own_back can never take an anatomy layer for a person's body - Scenes' / anatomy.inc's male pieces
# (BN_DONORS) and the female layers (BN_FLAYER) are none of them in zt::BODY_UPPER / BODY_LOWER
zr = read("zrox_tables.hpp")


def table(name):
    i = zr.index("uint32_t " + name + "[")
    return set(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]+)", zr[i + len(name) + 20:zr.index("};", i)]))


plain = table("BODY_UPPER") | table("BODY_LOWER")
donors = set(int(x, 16) for x in re.findall(r"\{0x([0-9a-f]+)u, 0x[0-9a-f]+u, -1,", male[male.index("BN_DONORS"):male.index("BN_SKIN[]")]))
fem = read("female_colours.inc")
layers = set(int(x, 16) for x in re.findall(r"\{0x([0-9a-f]+)u,", fem[fem.index("BN_FLAYER"):]))
check(f"1. proven from data: none of the {len(donors)} male anatomy pieces or {len(layers)} female layers is a plain body mesh "
      f"({len(plain)} in zt::BODY_UPPER/LOWER) - own_back never touches the anatomy",
      donors and layers and not (donors | layers) & plain, "an anatomy piece is a body mesh")

# ---- Part 2: the real code (tests/body_presets.py's fixture, a new main)
bp_py = (ROOT / "tests" / "body_presets.py").read_text()
ns = {"__file__": str(ROOT / "tests" / "body_presets.py")}
exec(compile(bp_py[:bp_py.index("with tempfile.TemporaryDirectory()")], "body_presets.py", "exec"), ns)
code = ns["code"]
head = code[:code.index("int main(){")]
# the outfit id the game reports (story_visibility.cpp: always 1) - S7 sets it to 0 (the owner's empty record)
stub = "uint32_t equipped_outfit(Ped) { return 1; }"
assert head.count(stub) == 1
head = head.replace(stub, "uint32_t g_test_outfit = 1;\nuint32_t equipped_outfit(Ped) { return g_test_outfit; }")

MAIN = r"""
int checks=0;
#define CHECK(x) do{ if(!(x)){fprintf(stderr,"FAILED line %d: %s\n",__LINE__,#x);return 1;} ++checks; }while(0)
void setup(uint32_t who){
    bp::forget();g_cc_undo.clear();g_cc_redo.clear();g_ol={};g_cfg={};
    bp::watch={};bp::loadWait={};bp::taken={};bp::gave={};bp::tries=0;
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
template<class F> bool until(F f,int n){while(n--){if(f())return true;step();}return f();}
Item nat(uint32_t who,uint32_t sl){return bp::native_of(who,sl);}
int main(){
    std::filesystem::create_directory("modmee_people");
    for(int i=0;i<8;i++){
        ids.push_back(i==6?CHILD_MODELS[0]:ADULT_MODELS[i]);
        g_people.push_back({"test"+std::to_string(i),"Person"+std::to_string(i)});
        tags[i].skin=1;
        file(i,parts(i));
    }
    // the test people's bodies are measured in the compiled BN_SKIN (zt::BODY_UPPER/LOWER[n]); Person4's upper is dark
    // (97/68/56), Lucia's and Jason's own torsos 156/121/99 and 173/130/111
    // A cancelled clothes transaction must never make an incoming whole
    // look appear to be a request for Jason's own body.
    setup(PERSCHAR_JASON);
    for (auto state : {OlState::Hold, OlState::Apply}) {
        g_ol.st=state; g_ol.model=ids[2]; g_ol.items=parts(2);
        List selected=g_ol.items;
        bp::compose(PERSCHAR_JASON,selected);
        CHECK(selected==g_ol.items);
    }
    UN_SKIN.clear();
    int s1=0;
    for(uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        const Item nu=nat(who,upper),nl=nat(who,lower);
        CHECK(nu.h==(who==PERSCHAR_JASON?0xb9bab173u:0x492eee75u) && nl.h==(who==PERSCHAR_JASON?0x25789079u:0x07d27af3u));
        // ---- S1 (owner's 01:26 log): Body copy, then "Back to the original" forgets the record while the ped keeps the body
        setup(who);g_cfg.body_keep=true;
        bp::open();{CcView v;bp::rows(v);}
        CHECK(bp::take(ids[2],"Person2").empty());step(12);
        CHECK(inspect(worn).u==parts(2)[1] && inspect(worn).l==parts(2)[2]);
        const List stolen=worn;
        bp::forget();  // creator.inc's Back to the original / reset: active = kept = played = {}, saved = {}
        // the composer (the dress gate's own path, the copy's base = Surprise me - Clothes' base, the wardrobe keeper)
        List c=stolen;bp::compose(who,c);
        CHECK(inspect(c).u==nu && inspect(c).l==nl && without(c)==without(stolen) && c.size()==stolen.size());
        // the person's piece under the own one in the same list: one own piece left
        List twice=stolen;twice.insert(twice.begin(),nu);bp::compose(who,twice);
        CHECK(std::count(twice.begin(),twice.end(),nu)==1 && inspect(twice).u==nu);
        // the close set
        const List closed=bp::closing(stolen,false);
        CHECK(inspect(closed).u==nu && inspect(closed).l==nl && without(closed)==without(stolen));
        // body_back=0: as test18 (kept as clothes)
        g_cfg.body_back=false;
        {List k=stolen;bp::compose(who,k);CHECK(inspect(k).u==parts(2)[1]);CHECK(inspect(bp::closing(stolen,false)).u==parts(2)[1]);}
        g_cfg.body_back=true;
        // a copy on the other rig (cross): untouched
        g_subj.cross=true;{List k=stolen;bp::compose(who,k);CHECK(inspect(k).u==parts(2)[1]);}g_subj.cross=false;
        // the copy modes line reads the ped
        const std::string line=bp::worn_line();
        CHECK(line.find("upper "+[]( uint32_t h){char b[12];snprintf(b,sizeof b,"%08x",h);return std::string(b);}(parts(2)[1].h))!=std::string::npos
              && line.find("NOT the body chosen")!=std::string::npos);
        // once at the outfit event: read twice (settled), the mismatch logged, ONE re-dress, the own body on the copy
        const int w0=writes;
        CHECK(until([]{return bp::watch.due || bp::job.back;},10));
        CHECK(until([&]{return inspect(worn).u==nu;},30));
        CHECK(until([]{return !bp::job.actor;},10));  // read back
        CHECK(inspect(worn).l==nl && without(worn)==without(stolen) && !bp::watch.due && writes==w0+1);
        CHECK(bp::saved.body==0 && !bp::active.id.body);
        // nothing more asked without an outfit event (the job's own changed() was one: the next read finds her own body)
        step(10);
        const int w1=writes;step(60);
        CHECK(writes==w1 && bp::watch.done);
        // the one re-dress fails (the game refuses): no second ask until the next outfit event, the choice untouched
        worn=stolen;++g_wd_gen;reject=true;
        CHECK(until([]{return bp::job.back;},12));
        CHECK(until([]{return !bp::job.actor;},60));
        CHECK(!bp::watch.due && bp::saved.body==0 && g_cc_note.find("Body preset")==std::string::npos);
        reject=false;const int w2=writes;step(40);
        CHECK(writes==w2 && inspect(worn).u==parts(2)[1]);
        ++g_wd_gen;  // the next outfit event: asked once more
        CHECK(until([&]{return inspect(worn).u==nu;},40));
        // the played one (the editor closed): the same
        g_cc.open=g_subj.on=false;worn=stolen;++g_wd_gen;
        CHECK(until([&]{return inspect(worn).u==nu;},40));
        ++s1;
        // ---- S2: own body (Copy -> Body own row / Undo) while the stolen pair is still the active one: never re-chosen
        setup(who);
        bp::open();{CcView v;bp::rows(v);}
        CHECK(bp::take(ids[2],"Person2").empty());step(12);
        CHECK(inspect(worn).u==parts(2)[1] && bp::active.id.body==ids[2]);
        {List k=worn;bp::compose(who,k);CHECK(inspect(k).u==parts(2)[1]);}  // chosen: the composer keeps it
        CHECK(bp::take_own().empty());
        {List k=worn;bp::compose(who,k);CHECK(inspect(k).u==nu);}  // own now: the stale pair is never composed again
        // the request for her own body overtaken by an outfit write: asked again, never reverted to Person2's body
        waiting=true;
        CHECK(until([]{return bp::job.put.st!=0;},20));
        worn.back().v++;waiting=false;step(2);
        CHECK(bp::saved.body==0);
        CHECK(until([&]{return inspect(worn).u==nu;},40));
        CHECK(bp::saved.body==0 && !bp::active.id.body);
        // ---- S3: skin zones from the worn items
        setup(who);g_cfg.skin_match=1;
        bp::open();{CcView v;bp::rows(v);}
        CHECK(bp::take(ids[4],"Person4").empty());  // a dark body under the story head
        g_cc_zone[0]=g_cc_zone[1]=g_cc_zone[2]=0;  // the record's match left out (take() alone): the worn one must do it
        auto settled=[&]{return inspect(worn).u==parts(4)[1] && !bp::job.actor && bp::watch.same() && bp::watch.done;};
        CHECK(until(settled,40));
        const bp::Rgb h=bp::measured(nu,1),u=bp::measured(parts(4)[1],1),l=bp::measured(parts(4)[2],0);
        int z[3];bp::amounts(1,h,u,l,z);
        CHECK(h.known && u.known && l.known && (z[1] || z[2]));
        CHECK(g_cc_zone[0]==z[0] && g_cc_zone[1]==z[1] && g_cc_zone[2]==z[2]);
        // head to body (mode 2): the head moves
        g_cfg.skin_match=2;++g_wd_gen;
        CHECK(until(settled,20));
        bp::amounts(2,h,u,l,z);
        CHECK(z[0] && g_cc_zone[0]==z[0] && !g_cc_zone[1] && !g_cc_zone[2]);
        // a load with an older save (no skinzone line): computed again once the outfit settled
        g_cc_zone[0]=g_cc_zone[1]=g_cc_zone[2]=0;++g_load_over_gen;
        CHECK(until(settled,20));
        CHECK(g_cc_zone[0]==z[0]);
        // one person's pair (her own body back): cleared
        CHECK(bp::take_own().empty());
        CHECK(until([&]{return inspect(worn).u==nu && !g_cc_zone[0] && !g_cc_zone[1] && !g_cc_zone[2];},60));
        // skin_match=0: the zones stay as they were (the row's choice)
        g_cfg.skin_match=0;g_cc_zone[1]=7;++g_wd_gen;step(20);CHECK(g_cc_zone[1]==7);
        // ---- S4: the load wait - the record not readable for 2 s after a load: no failure, the body goes on when it is
        for(bool back:{true,false}){
            setup(who);g_cfg.body_back=back;
            bp::open();{CcView v;bp::rows(v);}
            CHECK(bp::take(ids[3],"Person3").empty());step(12);
            CHECK(inspect(worn).u==parts(3)[1]);
            // a hot-swap / load: the played one in her own body, the record saved, the people file not there yet
            const List own=rebuild(who,{{1,base}},[](unsigned){return false;});
            bp::leave();g_cc.open=g_subj.on=false;
            const bp::Choice keep=bp::saved;
            bp::forget();bp::select(keep);
            worn=own;++g_load_over_gen;
            const auto f=person_file(ids[3]);
            std::filesystem::rename(f,"hidden.txt");
            g_cc_note.clear();
            step(10);  // 2 s
            if(back) CHECK(g_cc_note.find("Unavailable")==std::string::npos && bp::saved.body==ids[3]);
            else CHECK(g_cc_note.find("Unavailable")!=std::string::npos);
            std::filesystem::rename("hidden.txt",f);
            const double t0=g_now;
            CHECK(until([]{return inspect(worn).u==parts(3)[1];},120));
            if(back) CHECK(g_now-t0<2.0); else CHECK(g_now-t0>6.0);  // test18: ~10 s in her own body
        }
    }
    // ---- S6 (test log 01:33-01:37): a body repair that the game's answer undoes every time - 146 puts in 4 minutes.
    // Each put makes the game dress again (a dress event re-arms the repair, attempts at 0) and the same person's body comes
    // back: now 3 repairs of the same body on this actor in this load, then it stops (one line), until a new Repair press.
    for(uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(bool back:{true,false}){
        setup(who);g_cfg.body_back=back;
        g_cc.open=g_subj.on=false;
        List stuck=rebuild(who,{{1,base}},[](unsigned){return false;});
        for(auto& i:stuck){if(place(i.h)==upper)i=parts(2)[1];if(place(i.h)==lower)i=parts(2)[2];}
        worn=stuck;app.clear();lost=true;  // the game's answer: the same body back
        g_story_fix={};g_story_loop={};g_story_manual=who;
        const int w0=writes;int seen=writes;
        for(int k=0;k<1000;++k){  // 250 s
            g_now+=.25;story_repair_tick();
            if(writes!=seen){seen=writes;++g_story_dresses;}  // the game dresses again after our put
        }
        if(back) CHECK(writes-w0==3 && g_story_loop.n>3 && !g_story_manual && inspect(worn).u==parts(2)[1]);
        else CHECK(writes-w0>20);  // test18: the endless re-apply (the owner's 146 in 4 minutes)
        // a new Repair press may try again (bounded again)
        if(back){
            g_story_loop={};g_story_manual=who;++g_story_dresses;const int w1=writes;  // story_request: a new press
            for(int k=0;k<400;++k){g_now+=.25;story_repair_tick();if(writes!=seen){seen=writes;++g_story_dresses;}}
            CHECK(writes-w1==3);
        }
        lost=false;g_story_manual=0;
    }
    // a legitimate repair that verifies (a cutscene strips her again and again): never blocked - 6 strips, 6 repairs
    for(uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        setup(who);g_cc.open=g_subj.on=false;app.clear();
        const List own=rebuild(who,{{1,base}},[](unsigned){return false;});
        g_story_fix={};g_story_loop={};
        const int w0=writes;
        for(int strip=0;strip<6;++strip){
            List bad=own;std::erase_if(bad,[](Item i){return essential(place(i.h));});
            worn=bad;++g_story_dresses;  // the game strips the body (a cutscene)
            for(int k=0;k<60;++k){g_now+=.25;story_repair_tick();}
            CHECK(inspect(worn).u==bp::native_of(who,upper));
        }
        CHECK(writes-w0==6);
    }
    // The first post-mission inspection succeeds. The same outfit is
    // stripped later with no second dress callback.
    for (uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON}) {
        setup(who);g_cc.open=g_subj.on=false;app.clear();
        worn=rebuild(who,{{1,base}},[](unsigned){return false;});
        g_story_fix={};g_story_loop={};g_story_manual=0;
        const int before=writes;
        for(int i=0;i<10;++i){g_now+=.25; story_repair_tick();}
        CHECK(writes==before);
        std::erase_if(worn,[](Item i){return essential(place(i.h));});
        for(int i=0;i<60;++i){g_now+=.25; story_repair_tick();}
        CHECK(writes==before+1 && inspect(worn).u==bp::native_of(who,upper));
        for(int i=0;i<500;++i){g_now+=.25; story_repair_tick();}
        CHECK(writes==before+1 && !g_story_fix.armed && !g_story_fix.follow_up);
    }
    // ---- S7 GUESS T-BB10 (test log from 01:37): the outfit record reads EMPTY (outfit id 0) while she is visible -
    // after 10 s the game's stored outfit goes on ONCE per actor and load; an id that is not 0 (streaming) never does
    for(uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        setup(who);g_cc.open=g_subj.on=false;
        const List own=rebuild(who,{{1,base}},[](unsigned){return false;});
        static List stored;stored=own;
        g_story_outfit_back=[](uint32_t){return stored;};
        g_story_fix={};g_story_empty={};
        worn.clear();g_test_outfit=1;
        const int w0=writes;
        for(int k=0;k<80;++k){g_now+=.25;story_repair_tick();}
        CHECK(writes==w0 && worn.empty());  // the id is not 0: a streaming read, nothing put on
        g_test_outfit=0;
        for(int k=0;k<30;++k){g_now+=.25;story_repair_tick();}
        CHECK(writes==w0);  // not yet 10 s
        for(int k=0;k<40;++k){g_now+=.25;story_repair_tick();}
        CHECK(writes==w0+1 && worn==own && g_story_empty.tried);
        worn.clear();
        for(int k=0;k<400;++k){g_now+=.25;story_repair_tick();}
        CHECK(writes==w0+1);  // once per actor and load
        g_cfg.body_back=false;++g_load_over_gen;
        for(int k=0;k<100;++k){g_now+=.25;story_repair_tick();}
        CHECK(writes==w0+1);  // body_back=0: as test18
        g_test_outfit=1;g_story_outfit_back=nullptr;
    }
    // ---- S5: the calibration - the ratio of the luminances, 93 points per ln, the gain, the dead band, the cap
    {
        g_cfg={};
        const bp::Rgb head{156,121,99,true},body{181,138,123,true};  // the test log: L 129 head side, L 149 body
        CHECK(bp::points(head,body)==(int)std::lround(93.0*std::log(129.0/149.0)) && bp::points(head,body)==-13);
        g_cfg.skin_match_gain=200;CHECK(bp::points(head,body)==-27);
        g_cfg.skin_match_gain=0;CHECK(bp::points(head,body)==0);
        g_cfg.skin_match_gain=100;
        CHECK(bp::points(head,bp::Rgb{head.r+5,head.g+5,head.b+5,true})==0);  // a gap of 8 or less: left alone
        CHECK(bp::points(bp::Rgb{1,1,1,true},bp::Rgb{255,255,255,true})==-60);  // capped
        CHECK(bp::points(head,bp::Rgb{})==0);  // not measured
    }
    UN_SKIN.clear();
    printf("PASS bodyback: %d checks - own body after a stuck body x%d, the composer, the close set, one re-dress, skin from worn, load wait, calibration\n",checks,s1);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    cpp = Path(d) / "bodyback.cpp"
    cpp.write_text(head + MAIN)
    b = subprocess.run(["clang++", "-std=c++20", "-O0", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-I" + str(SRC), str(cpp),
                        "-o", str(cpp.with_suffix(""))], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if b.returncode:
        print(b.stdout[-6000:])
        check("bodyback builds offline (real body_presets.inc, story_body.inc, editor file / Undo, close path)", False, "does not compile")
    else:
        check("bodyback builds offline (real body_presets.inc, story_body.inc, editor file / Undo, close path)", True)
        r = subprocess.run([str(cpp.with_suffix(""))], cwd=d, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=300)
        print(r.stdout[-4000:])
        check("bodyback behaviour: own body after a stuck body, one bounded re-dress, skin from worn, load wait, calibration",
              r.returncode == 0 and "PASS bodyback" in r.stdout, "a check failed")

failed = [n for n, ok in results if not ok]
print(f"bodyback: {len(results) - len(failed)}/{len(results)} checks passed")
sys.exit(1 if failed else 0)

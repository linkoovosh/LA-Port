"""One person's head, skin, body and height on Lucia or Jason, the own hair and everything else kept (pull request #59) - no
game needed.

The request asked for a person's face, body and size on Lucia under her own hair. Copy -> Head and Copy -> Body did all of
it but two things, and this test runs the real code of all three:
1. what was there already: with a person's head and body on, the barber's cut, the hair colour and every other piece are
   the same as before, piece by piece and colour by colour, for both leads;
2. the height: "Their height too" (modmee.ini copy_height, off by default), on, off, Undo, own body back, the saved
   character, a height never read, a body of the other sex, a story character's body;
3. the head of a look: 100 heads of adults the game has are not on the mod's list of heads. Their look counted as one with
   no head. They are found by their place now; a head of the list is found as before.
On 0.42.1 parts 2 and 3 fail."""
from pathlib import Path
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


body, plugin, creator, modes = (read(n) for n in ("body_presets.inc", "plugin.cpp", "creator.inc", "copy_modes.inc"))
height = "bool height_switch(" in body

# ---- the sources
check("copy_height is off by default, read from modmee.ini and in the template",
      all(s in plugin for s in ("bool copy_height = false;", '"copy_height=0\\n"', 'k == "copy_height"')), "no switch")
people = between(creator, "    } else if (g_cc.page == P_PEOPLE) {", "    } else if (g_cc.page == P_PELOOK && g_pe.on) {")
check("the row stands under Copy -> Body only, with its press",
      'if (mode == CPY_BODY)\n                cc_row(v, 7, "Their height too\\x1f" "Off|On", A_COPY_HEIGHT, 0, cc_flags(2, g_cfg.copy_height ? 1 : 0));' in people
      and "case A_COPY_HEIGHT:" in creator and "cpy_height_press(chip);" in creator, "no row")
check("a copied body asks one place for its size, the own body takes the same size off",
      "body_preset::size_of(donor.model, donor)" in modes and "size_is(size_of(m, r))" in between(body, "void own_shape(", "\n}\n"), "two rules")

# ---- the real code, on the fixture of tests/body_presets.py (its actors, records, files and Undo)
fixture = (ROOT / "tests" / "body_presets.py").read_text()
ns = {"__file__": str(ROOT / "tests" / "body_presets.py")}
exec(compile(fixture[:fixture.index("with tempfile.TemporaryDirectory()")], "body_presets.py", "exec"), ns)
head = ns["code"][:ns["code"].index("int main(){")]
stub = "bool fc_story_ok(uint32_t,const std::vector<Item>&){return false;}"
slot = "uint32_t wd_slot(uint32_t) { return 0; }"
assert head.count(stub) == 1 and head.count(slot) == 1
head = head.replace(stub, "bool (*g_test_fc)(uint32_t,const std::vector<Item>&) = nullptr;\n"
                          "bool fc_story_ok(uint32_t w,const std::vector<Item>& i){return g_test_fc && g_test_fc(w,i);}")
head = head.replace(slot, "std::map<uint32_t,uint32_t> g_live_places;  // the game's own places, empty until they are read\n"
                          "uint32_t wd_slot(uint32_t h) { const auto i = g_live_places.find(h); return i == g_live_places.end() ? 0 : i->second; }")
finder = between(plugin, "constexpr uint32_t SRC_HEAD_ITEM_DEFAULT", ";") + ";\n" + between(plugin, "void src_head_from(", "\n}\n") + "\n}\n"
MAIN = finder + "\n#define HEIGHT " + ("1" if height else "0") + r"""
int checks=0,failed=0;
void expect(bool ok,const char* what,int line){++checks;if(!ok&&++failed<=12)printf("  line %d: %s\n",line,what);}
#define CHECK(x) expect(bool(x),#x,__LINE__)
void setup(uint32_t who){  // Lucia or Jason with a barber's cut and beard, two accessories, own colours of each piece
    bp::forget();g_cc_undo.clear();g_cc_redo.clear();g_ol={};g_cfg={};
    g_cc_who=g_who_played=g_subj.real_who=g_subj.who=who;
    const bool j=who==PERSCHAR_JASON;
    sex=j?2:1;
    model=j?CC_DOLL_JASON:g_lucia_model;
    g_cc.open=g_subj.on=true;++g_subj.since;
    g_ol.who=who;g_ol_kick=j;g_head_active=0;
    worn=rebuild(who,{{1,base}},[](unsigned){return false;});
    g_src_head=inspect(worn).h.h;
    for(auto& i:worn){
        if(place(i.h)==face&&j)i.v=0x6fa34840;
        if(place(i.h)==hair)i.v=0x2324;
        if(place(i.h)==colour)i.v=0x5155;
    }
    if(!j)worn.push_back({0xc3705dc9u,0x2324});
    worn.push_back({0xdc09f658,0x123});
    worn.push_back({0x77448899,0x8899});
    g_wear={};g_cc_over.clear();g_cc_size=0;g_cc_zone[0]=g_cc_zone[1]=g_cc_zone[2]=0;
    reject=corrupt=refused=lost=waiting=drop_once=false;resident_now=true;
}
void tall(int i,float size){
    PersonRead r;r.model=ids[i];r.stature=1.77f;r.frame=size;r.items=parts(i);
    r.dofs={{0x722b3991u,.65f},{0x334633c1u,.99f}};
    person_save(r);
}
List rest(List v){
    std::erase_if(v,[](Item i){return place(i.h)==upper||place(i.h)==lower||place(i.h)==head;});
    return v;
}
bool near(float a,float b){return std::fabs(a-b)<1e-4f;}
void part(const char* name,int& from,int& bad){
    printf("%s %s: %d checks, %d wrong\n",failed==bad?"PASS":"FAIL",name,checks-from,failed-bad);
    from=checks;bad=failed;
}
int main(){
    g_test_fc=[](uint32_t w,const std::vector<Item>& items){  // the story's checks look at the own head under a copied one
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
        tall(i,1.f);
    }
    int from=0,bad=0;
    // ---- 1. one person's head and body, both ways round: the rest is as it was
    for(uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON})for(int k:{2,3})for(bool head_first:{true,false}){
        setup(who);
        const List before=worn;
        auto take_head=[&]{  // Copy -> Head: the face rides on the set, the copy's re-dress puts it on
            const Item theirs=parts(k)[0];
            for(auto& i:worn)if(place(i.h)==head)i=theirs;
            g_wear.face.model=ids[k];g_wear.face.pieces={theirs};g_wear.face.places={facecopy::P_HEAD};g_wear.face.name="Person"+std::to_string(k);
            step(8);
        };
        if(head_first)take_head();
        bp::open();{CcView v;bp::rows(v);}
        CHECK(bp::take(ids[k],"Person"+std::to_string(k)).empty());
        step(12);
        if(!head_first)take_head();
        const auto now=inspect(worn);
        CHECK(now.h==parts(k)[0] && now.u==parts(k)[1] && now.l==parts(k)[2]);
        CHECK(rest(worn)==rest(before));
        CHECK(std::count_if(worn.begin(),worn.end(),[](Item i){return place(i.h)==hair&&i.v==0x2324;})>=1);
        CHECK(std::count_if(worn.begin(),worn.end(),[](Item i){return place(i.h)==colour&&i.v==0x5155;})==1);
        CHECK(g_wear.kinds.empty());
        bp::leave();
    }
    part("the own hair, its colour and everything worn stay under one person's head and body",from,bad);
#if HEIGHT
    // ---- 2. the height
    tall(2,1.f);tall(3,1.07f);tall(4,0.f);tall(5,1.1f);
    for(uint32_t who:{PERSCHAR_LUCIA,PERSCHAR_JASON}){
        setup(who);
        PersonRead r;
        auto size=[&](int i){CHECK(person_load(ids[i],r));return bp::size_of(ids[i],r);};
        // off: as before, only a body of the other sex brings one (body_align)
        CHECK(!g_cfg.copy_height && size(2)==0 && size(3)==0 && size(4)==0);
        g_cfg.body_align=1;CHECK(near(size(5),1.1f));
        g_cfg.body_align=0;CHECK(size(5)==0);
        g_cfg.copy_height=true;
        CHECK(near(size(2),1.f) && near(size(3),1.07f) && size(4)==0 && near(size(5),1.1f));
        r.frame=NAN;CHECK(bp::size_of(ids[2],r)==0);
        r.frame=INFINITY;CHECK(bp::size_of(ids[2],r)==0);
        r.frame=-1;CHECK(bp::size_of(ids[2],r)==0);
        r.frame=9;CHECK(near(bp::size_of(ids[2],r),CC_MAX_SIZE));
        r.frame=.1f;CHECK(near(bp::size_of(ids[2],r),CC_MIN_SIZE));
        g_cfg.copy_height=false;g_cfg.body_align=1;
        // nobody's body on: the switch alone, no Undo step
        std::string whose;bool read=true;
        CHECK(!bp::height_switch(true,whose,read) && whose.empty() && !read && g_cfg.copy_height && g_cc_undo.empty() && g_cc_size==0);
        CHECK(!bp::height_switch(false,whose,read) && !g_cfg.copy_height && g_cc_undo.empty());
        // a person's body on: their height at once, one Undo step, off again
        bp::open();{CcView v;bp::rows(v);}
        CHECK(bp::take(ids[3],"Person3").empty());step(12);
        const auto steps=g_cc_undo.size();
        CHECK(bp::height_switch(true,whose,read) && whose=="Person3" && read && near(g_cc_size,1.07f) && g_cc_undo.size()==steps+1);
        CHECK(!bp::height_switch(true,whose,read) && near(g_cc_size,1.07f) && g_cc_undo.size()==steps+1);
        cc_undo(false);CHECK(g_cc_size==0 && bp::saved.body==ids[3]);
        cc_undo(true);CHECK(near(g_cc_size,1.07f));
        // kept with the character
        CHECK(cc_save_to("tall.txt",true));
        g_cc_size=0;CHECK(cc_load_from("tall.txt",nullptr) && near(g_cc_size,1.07f));
        whose.clear();CHECK(bp::height_switch(false,whose,read) && whose=="Person3" && g_cc_size==0 && !g_cfg.copy_height);
        // a height set by hand is not theirs: the switch and the own body leave it
        CHECK(bp::height_switch(true,whose,read));
        g_cc_size=1.2f;
        CHECK(!bp::height_switch(false,whose,read) && near(g_cc_size,1.2f));
        g_cfg.copy_height=true;bp::own_shape(ids[3]);CHECK(near(g_cc_size,1.2f));
        g_cc_size=1.07f;bp::own_shape(ids[3]);CHECK(g_cc_size==0);
        g_cfg.copy_height=false;g_cc_size=1.07f;bp::own_shape(ids[3]);CHECK(near(g_cc_size,1.07f));  // (off: as before)
        g_cc_size=0;
        // a height nobody has read yet: said, nothing done
        bp::saved={who,0,0,ids[4]};whose.clear();
        {const auto n=g_cc_undo.size();CHECK(!bp::height_switch(true,whose,read) && whose=="Person4" && !read && g_cc_size==0 && g_cc_undo.size()==n);}
        // the other sex: switched off, the size body_align gives stays; without body_align it goes
        bp::saved={who,0,0,ids[5]};g_cfg.copy_height=false;g_cc_size=1.1f;
        CHECK(!bp::height_switch(false,whose,read) && near(g_cc_size,1.1f));
        // ... and Off never puts a height on: one set by hand since then stays
        g_cfg.copy_height=true;g_cc_size=1.2f;
        {const auto n=g_cc_undo.size();CHECK(!bp::height_switch(false,whose,read) && near(g_cc_size,1.2f) && g_cc_undo.size()==n && !g_cfg.copy_height);}
        g_cc_size=1.1f;
        g_cfg.body_align=0;CHECK(bp::height_switch(false,whose,read) && g_cc_size==0);
        CHECK(bp::height_switch(true,whose,read) && near(g_cc_size,1.1f));
        g_cfg.body_align=1;
        // a story character's body, the own body, a child's record, the other lead's choice: nothing
        for(const auto choice:{bp::Choice{who,0,0,bp::storyKey(who==PERSCHAR_JASON?-2:-3)},bp::Choice{who,0,0,bp::original},bp::Choice{who,0,0,ids[6]},
                               bp::Choice{who==PERSCHAR_JASON?PERSCHAR_LUCIA:PERSCHAR_JASON,0,0,ids[3]},bp::Choice{}}){
            bp::saved=choice;g_cc_size=1.03f;const auto n=g_cc_undo.size();
            for(bool on:{true,false})CHECK(!bp::height_switch(on,whose,read) && near(g_cc_size,1.03f) && g_cc_undo.size()==n);
        }
        bp::saved={};g_cc_size=0;bp::leave();
    }
    part("their height: off as before, on, off, Undo, own body, saved character, never read, other sex, story bodies",from,bad);
#else
    puts("FAIL their height: a person of the same sex brings none, there is no switch for it");++failed;++bad;
#endif
    // ---- 3. the head of a look
    {
        std::vector<uint32_t> listed(std::begin(zt::HEADS),std::end(zt::HEADS)),own;
        for(const auto& p:ps::PIECES)if(p.slot==head&&!std::binary_search(listed.begin(),listed.end(),p.h)&&p.h!=SRC_HEAD_ITEM_DEFAULT)own.push_back(p.h);
        CHECK(own.size()>=90);
        g_live_places.clear();
        for(uint32_t h:own){
            g_src_head=1;src_head_from({{0xc3705dc9u,base},parts(2)[1],{h,base},parts(2)[2]});
            CHECK(g_src_head==h);
        }
        printf("  %zu heads of adults are not on the list of %zu\n",own.size(),listed.size());
        // the game's own places, for a head neither list knows
        g_src_head=1;src_head_from({parts(2)[1],{0x0badf00du,base}});CHECK(!g_src_head);
        g_live_places[0x0badf00du]=head;
        g_src_head=1;src_head_from({parts(2)[1],{0x0badf00du,base}});CHECK(g_src_head==0x0badf00du);
        // as before: a head of the list comes first wherever it stands, then the built-in person's, and no head is no head
        src_head_from({{own[0],base},{0x0badf00du,base},{listed[7],base}});CHECK(g_src_head==listed[7]);
        src_head_from({{own[0],base},{SRC_HEAD_ITEM_DEFAULT,base}});CHECK(g_src_head==SRC_HEAD_ITEM_DEFAULT);
        g_src_head=1;src_head_from({parts(2)[1],parts(2)[2],{0xc3705dc9u,base}});CHECK(!g_src_head);
        g_src_head=1;src_head_from({});CHECK(!g_src_head);
        for(uint32_t h:zt::CHILD_ITEMS){g_src_head=1;src_head_from({{h,base}});CHECK(!g_src_head || std::binary_search(listed.begin(),listed.end(),h));}
        g_live_places.clear();
    }
    part("the head of a look is found by its place when it is not on the list",from,bad);
    printf("%d checks, %d wrong\n",checks,failed);
    return failed!=0;
}
"""
with tempfile.TemporaryDirectory() as d:
    cpp = Path(d) / "copy_person.cpp"
    cpp.write_text(head + MAIN)
    b = subprocess.run(["clang++", "-std=c++20", "-O0", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-I" + str(SRC), str(cpp),
                        "-o", str(cpp.with_suffix(""))], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if b.returncode:
        print(b.stdout[-6000:])
        check("the real code builds offline", False, "does not compile")
    else:
        r = subprocess.run([str(cpp.with_suffix(""))], cwd=d, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=300)
        print(r.stdout[-5000:])
        check("one person's head, body and height on both leads, their head found, the own hair kept", r.returncode == 0, "see above")

wrong = [n for n, ok in results if not ok]
print(f"copy_person: {len(results) - len(wrong)}/{len(results)} passed")
sys.exit(1 if wrong else 0)

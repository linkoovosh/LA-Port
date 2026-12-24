"""GUESS LMB-J (0.41.2, ini companion_hair=1): the main character not played keeps the hair of a look that has its own.

Report 12-20 (LMB 0.7.0, Jason with Raymond's look; the player's video at 65-68 s): after the swap to Lucia the
companion Jason showed Raymond's face and hoodie with Jason's own short stock hair. CompanionChoice::valid (creator.inc)
reads head and body only, so companion_tick took that row for "the look is on"; and story_style took the stock cut as his
native cut, so a recomposed look lost its hair as well. This replays the production companion_tick (dressgate.inc, from
the clothes line to companion_answer) on the lucia_style harness with the production CompanionChoice reads, and checks
the pure helpers (core/redress.hpp 3) and the wiring (ini switch, companion_tick, companion_answer, README).
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
src = root / 'source/src'
failures = []


def check(name, ok):
    print(('PASS ' if ok else 'FAIL ') + name)
    if not ok:
        failures.append(name)


# The lucia_style harness: the real catalogue, story_style, delivery and the production companion_tick section.
text = (root / 'tests/lucia_style.py').read_text()
scope = {'__file__': str(root / 'tests/lucia_style.py'), '__name__': 'harness'}
exec(text[:text.index('with TemporaryDirectory() as directory:')], scope)
code = scope['code']
section = scope['section']
code = code[:code.index('int main(){')]
# The real tables map Jason's stock cut and Lucia's two to the hair place (story_body.inc); the harness's place() is h.
code = code.replace('uint32_t place(uint32_t h){return h;}',
                    'uint32_t place(uint32_t h){return h==0x6324c736u || h==0x02b84ee7u || h==0xc3705dc9u ? hair : h;}', 1)
fake = re.search(r'struct \{Row source\{donor\};bool valid\(const Row& row\)\{return contains\(row,donor\.h\);\}.*?\} choice;\n',
                 code, re.S)
assert fake, 'lucia_style fake choice not found'
reads = section('creator.inc', '    // GUESS LMB-J (0.41.2, ini companion_hair=1', '};\nCompanionChoice read_companion(')
code = code[:fake.start()] + r"""
struct Choice {
    uint32_t who=PERSCHAR_JASON;
    Row source;
    uint64_t model=4;
    bool native=false;
    bool valid(const Row& row) const {return contains(row,donor.h);}
""" + reads + r"""
} choice;
""" + code[fake.end():]
code += r"""
int failed;
void ok(const char* what,bool good){printf("%s %s\n",good?"PASS":"FAIL",what);if(!good)++failed;}
int main(){
    // core/redress.hpp 3 on plain numbers: 1..9 hair, 1 the stock cut.
    {
        auto hair=[](int i){return i<10;}; auto stock=[](int i){return i==1;};
        using V=std::vector<int>;
        ok("redress: the look's own hair, only the stock cut shown -> true",redress::stock_hair_shown(V{20,5},V{20,30,1},hair,stock));
        ok("redress: two stock pieces and nothing else -> true",redress::stock_hair_shown(V{5},V{1,1},hair,stock));
        ok("redress: the look's hair shown -> false",!redress::stock_hair_shown(V{20,5},V{20,5},hair,stock));
        ok("redress: stock and another hair shown -> false",!redress::stock_hair_shown(V{20,5},V{1,7},hair,stock));
        ok("redress: no hair shown (a hat) -> false",!redress::stock_hair_shown(V{20,5},V{20,30},hair,stock));
        ok("redress: a look without hair, or with only the stock cut -> false",
           !redress::stock_hair_shown(V{20},V{20,1},hair,stock) && !redress::stock_hair_shown(V{20,1},V{20,1},hair,stock));
        ok("redress: without() drops every stock piece, keeps order",redress::without(V{1,20,1,30},stock)==V{20,30});
    }
    const Item lookHair=cut;   // the look's own hair (catalogue cut 31, not Jason's stock cut)
    const Item lucia1{0x02b84ee7,WD_BASE},lucia2{0xc3705dc9,WD_BASE};
    choice.source={donor,lookHair};
    choice.keep_hair=true;
    const Row video{donor,clothes,saved};  // 65-68 s: the look's face and hoodie, Jason's stock cut
    ok("reads: the look's head with Jason's stock cut is valid() (0.41.1) but not complete()",
       choice.valid(video) && !choice.complete(video));
    ok("reads: the look's head with the look's hair is complete()",choice.complete({donor,clothes,lookHair}));
    ok("reads: a barber cut the game put on (not the stock cut) is left alone",choice.complete({donor,clothes,haircut}));
    ok("reads: no hair shown (a hat) is left alone",choice.complete({donor,clothes}));
    ok("reads: the stock cut and the look's hair both shown is left alone",choice.complete({donor,clothes,saved,lookHair}));
    ok("reads: style_native drops the stock cut only",wd_exact_same(choice.style_native({donor,clothes,saved,a}),{donor,clothes,a}));
    ok("reads: style_native keeps a row that is not stock-only",
       choice.style_native({donor,clothes,lookHair,saved})==Row({donor,clothes,lookHair,saved}));
    ok("reads: not the look (no donor) stays not complete",!choice.complete({head,clothes,lookHair}));
    choice.keep_hair=false;
    ok("reads: keep_hair off (companion_hair=0 or a saved salon cut) gives 0.41.1",
       choice.complete(video) && choice.style_native(video)==video);
    choice.keep_hair=true;
    choice.source={donor};
    ok("reads: a look with no hair of its own gives 0.41.1",choice.complete(video));
    choice.source={donor,saved};
    ok("reads: a look whose hair is the stock cut gives 0.41.1",choice.complete(video));
    choice.source={donor,lookHair};
    choice.native=true;
    ok("reads: a native choice (no person's look) gives 0.41.1",choice.complete(video));
    choice.native=false; choice.model=0;
    ok("reads: no model gives valid()'s answer",choice.complete(video)==choice.valid(video));
    choice.model=4; choice.who=PERSCHAR_LUCIA;
    ok("reads: Lucia's stock cuts 02b84ee7 and c3705dc9 count, Jason's does not",
       !choice.complete({donor,clothes,lucia1}) && !choice.complete({donor,clothes,lucia2}) && choice.complete(video));
    choice.who=PERSCHAR_JASON;

    // Production companion_tick (dressgate.inc) on the video's row.
    auto run=[&](bool keep,Row shown){
        actorState={};g_gt_outs.clear();writes=0;worn.clear();ready=false;
        choice.keep_hair=keep;
        step(shown);
        const bool queued=actorState.pending();
        ready=true;
        step(shown);
        return queued;
    };
    g_companion_style={};
    ok("companion_tick, companion_hair=0: the stock cut passes as the look, nothing is put on (0.41.1, the video)",
       !run(false,video) && writes==0);
    ok("companion_tick, companion_hair=1: the look goes back on with its own hair, clothes stay the game's",
       run(true,video) && writes==1 && wd_exact_same(worn,{donor,lookHair,clothes}) && !contains(worn,saved.h));
    const auto styleRow=actorState.style_row;
    ok("companion_tick: the request's style row has the look's hair, not the stock cut",
       wd_exact_same(styleRow,{donor,lookHair}));
    ok("companion_answer: the game's next re-dress with the stock cut matches the queued look (style_native)",
       g_companion_style.companion(choice.source,choice.style_native(video))==styleRow);
    ok("companion_answer: without style_native the stock cut would replace the look's hair (0.41.1 refused to hand it)",
       g_companion_style.companion(choice.source,video)!=styleRow);
    // Verify: the put-on shown -> confirmed; the stock cut shown again -> not confirmed, dropped after 3 s.
    actorState.observe(0,worn,choice.complete(worn),true);
    ok("verify: the look with its hair is confirmed",actorState.confirmed());
    run(true,video);
    actorState.observe(0,video,choice.complete(video),true);
    const bool waiting=actorState.verifying();
    g_now+=3.1;
    actorState.observe(0,video,choice.complete(video),true);
    ok("verify: the stock cut shown again is not confirmed (waits, then dropped after 3 s)",
       waiting && !actorState.confirmed() && !actorState.verifying() && actorState.index<0);
    // Settled: the look with its hair shown -> no further put-on (no loop, no timer).
    actorState={};g_gt_outs.clear();writes=0;ready=true;
    for(int i=0;i<50;++i) step({donor,lookHair,clothes});
    ok("settled: the look with its own hair shown, 50 steps: nothing put on",writes==0 && !actorState.pending());
    ok("companion_tick, a barber cut (not the stock cut) shown: nothing put on (0.41.1)",!run(true,{donor,clothes,haircut}) && writes==0);
    choice.source={donor};
    ok("companion_tick, a look without hair: nothing put on (0.41.1)",!run(true,video) && writes==0);
    choice.source={donor,lookHair};
    // A saved salon cut decides the hair (companion_tick sets keep_hair=false then); here the pick is the stock cut.
    g_companion_style.picks.kinds[31]={saved};
    ok("companion_tick, keep_hair off with a saved stock cut: the look keeps that pick, nothing put on",!run(false,video) && writes==0);
    g_companion_style={};
    return failed?1:0;
}
"""
with TemporaryDirectory() as directory:
    exe = Path(directory) / 'companion_hair'
    build = subprocess.run(['clang++', '-std=c++20', '-O0', '-fsanitize=address,undefined', '-I', src,
                            '-x', 'c++', '-', '-o', exe], cwd=directory, input=code, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    check('replay: builds (production companion_tick section, CompanionChoice reads, story_style, redress)',
          build.returncode == 0)
    if build.returncode:
        print(build.stdout[-4000:])
    else:
        run = subprocess.run([exe], cwd=directory, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        print(run.stdout.rstrip())
        check('replay: every case passed under ASan/UBSan', run.returncode == 0 and 'FAIL' not in run.stdout)

# Wiring: the switch, where the reads are used, the stock cuts' hair place, README.
plugin = (src / 'plugin.cpp').read_text()
gate = (src / 'dressgate.inc').read_text()
creator = (src / 'creator.inc').read_text()
body = (src / 'story_body.inc').read_text()
readme = (root / 'README.md').read_text()
tick = gate[gate.index('bool companion_tick('):gate.index('void companion_answer(')]
answer = gate[gate.index('void companion_answer('):gate.index('void gt_cb(GtRegs* r)\n{')]
check('ini: companion_hair defaults on, is read, written to a new ini and logged with the other two',
      'bool companion_hair = true;' in plugin and 'k == "companion_hair"' in plugin and '"companion_hair=1\\n"' in plugin and
      'config: own_target=%d look_redress=%d companion_hair=%d' in plugin and 'int(g_cfg.companion_hair)' in plugin)
check('companion_tick: keep_hair from the switch, off when a salon cut is saved (or cleared) for them',
      'choice.keep_hair=g_cfg.companion_hair && !(g_cfg.custom_looks && g_companion_style.picks.has(story_style::cut));' in tick)
check('companion_tick: complete() decides "the look is on" and verifies a put-on; style_native feeds story_style',
      'const bool identity=choice.complete(shown);' in tick and 'const bool valid=choice.complete(now);' in tick and
      'g_companion_style.companion(valid ? now : choice.source,choice.style_native(now),' in tick)
check('companion_tick: a put-on for the hair says so in the log',
      "the look's hair goes \"\n                 \"back on (GUESS, companion_hair=1)" in tick)
check('companion_answer: the game\'s re-dress is compared without the stock cut',
      'g_companion_style.companion(c.source,c.style_native(game))!=a.style_row' in answer)
check('the stock cuts are hair in the real tables (Jason 6324c736; Lucia 02b84ee7, c3705dc9)',
      '{0x6324c736,hair}' in body and '{0x02b84ee7,hair}' in body and 'if (h == 0xc3705dc9) return hair;' in body and
      'story_body::place(i.h)==story_body::hair' in reads)
check('no timer: the reads use no clock and companion_tick still acts only on a re-dress event',
      'g_now' not in reads and 'a.seq!=seq' in tick)
check('README: the companion_hair row', '| `companion_hair` | 1 (the default; new in 0.41.2)' in readme)
if failures:
    print('companion_hair: FAILED ' + ', '.join(failures))
    sys.exit(1)
print('companion_hair: all passed')

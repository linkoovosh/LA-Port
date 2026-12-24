"""0.41.2: a swapped main character (Jason with Raymond's look, Lucia with Sam's) on LMB.

Report 12-20 (LMB 0.7.0): the character not played went back to the game's own look whenever clothes changed, until
the player switched to them, and Jason lost Raymond's hair. Two fixes, both GUESSES with an ini switch (0 = 0.41.1):

  own_target   (GUESS LMB-C): the dress gate's callback (dressgate.inc gt_cb) dropped every re-dress of the main
                character not played while any put-on of the mod's own was under way (one process-wide count). Each
                put-on now says which ped it is for (GtOwn, core/redress.hpp OwnTargets).
  look_redress (GUESS LMB-H): Jason's whole look (other_look.inc) counted a piece of the look that went off with a
                clothing change as one the game drops by itself; the second time it stayed off until the next load.

Four parts: the pure rules (core/redress.hpp), the production gate callback and GtOwn replayed with the LMB timing, the
production whole-look tick replayed with clothing changes (the jason_retry fixture), and the wiring in the sources.
Run with python3 tests/lmb_swap.py.
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / 'source/src'
plugin = (src / 'plugin.cpp').read_text()
gate = (src / 'dressgate.inc').read_text()
other = (src / 'other_look.inc').read_text()
failed = []


def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + ('' if ok or not detail else ' - ' + detail))
    if not ok:
        failed.append(name)


def part(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def function(text, start):
    return part(text, start, '\n}\n') + '\n}\n'


def build_run(name, code, tmp):
    exe = Path(tmp) / name
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', str(src), '-x', 'c++', '-', '-o', str(exe), '-pthread'], cwd=tmp, input=code, text=True, check=True)
    out = subprocess.run([str(exe)], cwd=tmp, text=True, capture_output=True)
    sys.stdout.write(out.stdout)
    if out.returncode:
        sys.stdout.write(out.stderr[-4000:])
        failed.append(name + ' exit ' + str(out.returncode))


# ---- 1. The rules alone (core/redress.hpp) ----------------------------------------------------------------------------
unit = r'''
#include <cstdio>
#include <map>
#include <random>
#include <thread>
#include <vector>
#include "core/redress.hpp"
int fails;
void check(const char* name, bool ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", name); fails += !ok; }
using redress::OwnTargets;
// 0.41.1's count of pieces gone by themselves (other_look.inc), word for word but for the names: the reference.
std::vector<uint32_t> old_count(const std::vector<uint32_t>& shown, std::vector<uint32_t>& flaky, std::map<uint32_t,int>& drops,
                                std::vector<uint32_t>& drop_seen, const std::vector<uint32_t>& want0, const std::vector<uint32_t>& cur)
{
    std::vector<uint32_t> made;
    auto has = [](const std::vector<uint32_t>& v, uint32_t h) { return std::find(v.begin(), v.end(), h) != v.end(); };
    for (uint32_t h : shown) {
        const bool off = !has(flaky, h) && has(want0, h) && !has(cur, h);
        const auto it = std::find(drop_seen.begin(), drop_seen.end(), h);
        if (off && it == drop_seen.end()) {
            drop_seen.push_back(h);
            if (++drops[h] >= 2) {
                flaky.push_back(h);
                made.push_back(h);
            }
        } else if (!off && it != drop_seen.end())
            drop_seen.erase(it);
    }
    return made;
}
int main()
{
    {
        OwnTargets t;
        const uintptr_t jason = 0x1000, lucia = 0x2000;
        check("nothing under way: no ped covered", !t.covers(jason) && !t.covers(lucia) && !t.covers(0));
        const int s = t.claim(jason);
        check("a put-on for Jason covers Jason alone", s >= 0 && t.covers(jason) && !t.covers(lucia) && !t.covers(0));
        const int b = t.claim(0);
        check("a put-on whose ped is not known covers every ped (as 0.41.1)", b == OwnTargets::BLIND && t.covers(lucia));
        t.release(b);
        check("... until it is over", !t.covers(lucia) && t.covers(jason));
        t.release(s);
        check("released: nothing covered", !t.covers(jason));
        t.release(OwnTargets::NONE);
        check("NONE (own_target=0) releases nothing", !t.covers(jason) && !t.covers(lucia));
        int slots[OwnTargets::N];
        for (int i = 0; i < OwnTargets::N; ++i) slots[i] = t.claim(0x5000 + i * 16);
        const int full = t.claim(jason);
        check("a ninth put-on at once is not known: covers every ped", full == OwnTargets::BLIND && t.covers(lucia));
        t.release(full);
        for (int i = 0; i < OwnTargets::N; ++i) t.release(slots[i]);
        check("all released: nothing covered", !t.covers(lucia) && !t.covers(jason) && !t.covers(0x5000));
        const int again1 = t.claim(jason), again2 = t.claim(jason);
        t.release(again1);
        check("two put-ons for one ped: covered until the second is over", t.covers(jason));
        t.release(again2);
        check("... and then not", !t.covers(jason));
        // threads: each claims and releases its own ped; a reader never sees a ped that is not under way
        std::atomic<bool> bad{false};
        std::vector<std::thread> th;
        for (int k = 0; k < 4; ++k)
            th.emplace_back([&, k] {
                for (int i = 0; i < 20000; ++i) {
                    const int s = t.claim(0x9000 + k * 16);
                    if (!t.covers(0x9000 + k * 16)) bad = true;
                    t.release(s);
                }
            });
        for (int i = 0; i < 20000; ++i)
            if (t.covers(0x7777)) bad = true;
        for (auto& x : th) x.join();
        check("four threads: no ped covered that has no put-on under way, all released after", !bad && !t.covers(0x9000) && !t.covers(0x7777));
    }
    {
        using redress::other_is_game;
        check("nothing of the mod's own under way: the game's (0.41.1 too)", other_is_game(0, true, false) && other_is_game(0, false, true));
        check("own_target=0: any put-on of the mod's own hides it (0.41.1)", !other_is_game(1, false, false) && !other_is_game(3, false, true));
        check("own_target=1, the put-on is for another ped: the game's (the fix)", other_is_game(1, true, false));
        check("own_target=1, the put-on is for this ped (or not known): the mod's own", !other_is_game(1, true, true));
    }
    {
        redress::Budget b;
        bool ok = true;
        for (int i = 0; i < 5; ++i) { ok = ok && !b.full(i); b.note(i); }
        check("five put-backs: not full", ok && !b.full(5));
        b.note(5);
        check("six put-backs in 5 s: full", b.full(5.5) && b.full(29.9));
        check("... free once the oldest is 30 s old", !b.full(30.0) && !b.full(31));
        b.note(31);
        check("a seventh at 31 s: the oldest kept is 1 s old - free (the window is 6 in 30 s)", !b.full(31) && !b.full(32));
        b.said = true; b.note(40);
        check("a note clears the guard's said flag", !b.said);
    }
    {
        redress::Turn t;
        check("first pass: no picture yet - not a re-dress", !t.step({3, 1, 2}));
        check("same pieces in another order, twice: not a re-dress", !t.step({2, 1, 3, 3}));
        check("a piece more (a hat): a re-dress", t.step({1, 2, 3, 9}));
        check("the same again: not", !t.step({9, 3, 2, 1}));
        check("a piece fewer: a re-dress", t.step({1, 2, 3}));
        t.reset();
        check("after a reset: no picture - not a re-dress", !t.step({7}));
    }
    {
        // A piece (the look's hair, 0xA) goes off with three clothing changes and comes back each time.
        std::vector<uint32_t> flaky, seen; std::map<uint32_t,int> drops; int spared = 0;
        const std::vector<uint32_t> shown{0xA, 0xB};
        auto pass = [&](bool turned, bool on) {
            return redress::count_drops(shown, flaky, drops, seen, turned, [&](uint32_t h) { return h == 0xA && !on; }, &spared);
        };
        for (int i = 0; i < 3; ++i) { pass(true, false); pass(false, false); pass(false, true); }
        check("hair gone with three re-dresses: never flaky, never counted", flaky.empty() && drops[0xA] == 0 && spared == 3);
        // 12-09 (Cal): the piece goes by itself, nothing else changed: the second going makes it flaky (as before)
        pass(false, false); pass(false, true);
        const auto made = pass(false, false);
        check("a piece gone by itself twice: flaky at the second (12-09 kept)", made == std::vector<uint32_t>{0xA} && flaky == std::vector<uint32_t>{0xA});
    }
    {
        // Not turned, count_drops is 0.41.1's count: random passes, both sides compared.
        std::mt19937 rng(41);
        bool same = true;
        for (int run = 0; run < 400 && same; ++run) {
            std::vector<uint32_t> fa, fb, sa, sb, shown;
            std::map<uint32_t,int> da, db;
            for (uint32_t h = 1; h <= 6; ++h) if (rng() % 4) shown.push_back(h);
            for (int p = 0; p < 30 && same; ++p) {
                std::vector<uint32_t> want0, cur;
                for (uint32_t h = 1; h <= 7; ++h) { if (rng() % 5) want0.push_back(h); if (rng() % 3) cur.push_back(h); }
                auto has = [](const std::vector<uint32_t>& v, uint32_t h) { return std::find(v.begin(), v.end(), h) != v.end(); };
                const auto ma = old_count(shown, fa, da, sa, want0, cur);
                const auto mb = redress::count_drops(shown, fb, db, sb, false, [&](uint32_t h) { return has(want0, h) && !has(cur, h); });
                same = ma == mb && fa == fb && da == db && sa == sb;
            }
        }
        check("look_redress off (or no re-dress): the count is 0.41.1's, 12000 random passes", same);
    }
    printf("unit: %d failed\n", fails);
    return fails != 0;
}
'''

# ---- 2. The production gate callback and GtOwn, with the LMB timing ----------------------------------------------------
own_block = part(plugin, 'std::atomic<int> g_gt_own{0};', 'void tw_before_apply(')
actor_of = function(plugin, 'uintptr_t gt_own_actor_of(vise::NativeHandle h)\n{')
gt_cb = function(gate, 'void gt_cb(GtRegs* r)\n{')
gate_host = r'''
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "core/redress.hpp"
#define __try try
#define __except(x) catch (...)
using DWORD = unsigned long;
struct SRWLOCK { bool held = false; };
bool TryAcquireSRWLockExclusive(SRWLOCK* l) { if (l->held) return false; l->held = true; return true; }
void ReleaseSRWLockExclusive(SRWLOCK* l) { l->held = false; }
DWORD g_thread = 2;  // the game's thread in the callback; the mod's tick is thread 1
DWORD GetCurrentThreadId() { return g_thread; }
namespace vise { struct NativeHandle { uint64_t lo = 0, hi = 0; bool valid() const { return lo != 0; } }; }
struct GtRegs { uint64_t rcx = 0, rdx = 0, pad[16] = {}; };
// Peds: the played Jason, Lucia (the main character not played, with Sam's look), a passer-by.
const uintptr_t me = 0x10000100, lucia = 0x10000200, passer = 0x10000300;
uintptr_t g_base = 0x140000000;
bool g_spawn_ok = true;
int walks = 0;
uintptr_t real_player_ptr() { return me; }
uint32_t gt_who_of(uintptr_t p) { return p == me ? 12 : p == lucia ? 11 : 0; }
bool pg_listed(uintptr_t) { return false; }
vise::NativeHandle entity_guid(uintptr_t p) { return {p ^ 0xABC0000, 7}; }
vise::NativeHandle handle_of(uintptr_t p) { return entity_guid(p); }
uintptr_t ped_ptr_by_handle(vise::NativeHandle h)
{
    ++walks;  // the pool walk
    for (uintptr_t p : {me, lucia, passer})
        if (entity_guid(p).lo == h.lo && entity_guid(p).hi == h.hi) return p;
    return 0;
}
bool safe_read(uintptr_t p, void* out, size_t n) { if (p < 0x10000) return false; memcpy(out, reinterpret_cast<void*>(p), n); return true; }
template <class T> bool rd(uintptr_t, T& x) { x = T{}; return true; }
struct Dresses { std::vector<uintptr_t> seen; uint64_t note(uintptr_t p) { seen.push_back(p); return seen.size(); } };
Dresses g_other_dresses, g_person_dresses;
std::atomic<uint32_t> g_story_dresses{0};
SRWLOCK g_gt_mx;
std::atomic<DWORD> g_gt_mx_owner{0}, g_gt_inside_tid{0};
std::atomic<uint32_t> g_gt_busy{0}, g_gt_own_seen{0}, g_gt_faults{0}, g_gt_calls{0}, g_gt_me_missed{0}, g_gt_tick_no{0}, g_gt_other_amid{0};
bool g_gt_test = false;
int g_gt_cur = -1;
double g_now = 100, g_gt_own_at = -100;
std::atomic<bool> g_gt_own_far{false};
uint32_t g_gt_waited = 0;
std::atomic<uintptr_t> g_gt_copy_missed{0}, g_pg_missed{0};
struct GtCopy { int cur = -1; };
GtCopy* gt_copy_of(uintptr_t, bool) { return nullptr; }
struct GtPerson { uintptr_t ptr = 0; int cur = -1; };
std::vector<GtPerson> g_gt_people;
int gt_out_of_look(const uint8_t*) { return 1; }
redress::Echo g_gt_echo;  // the game's second call for what was just put on (0.42.0; tests/dress_echo.py)
std::atomic<uint32_t> g_gt_echoes{0};
std::atomic<uint32_t> g_gt_tops{0}, g_gt_other_tops{0};  // single pieces on top, counted for the log
bool gt_lock_wait() { return false; }
int answered = 0, missed = 0, bodies = 0;
void gt_miss_note(uintptr_t, const uint8_t*, uint32_t) { ++missed; }
void companion_answer(GtRegs*, uintptr_t, uint64_t) { ++answered; }
void gt_copy_body_safe(GtRegs*, const uint8_t*, uint64_t, uint64_t, uintptr_t) { ++bodies; }
void gt_person_body_safe(GtRegs*, const uint8_t*, uint64_t, uint64_t, uintptr_t, uint64_t) { ++bodies; }
void gt_body_safe(GtRegs*, const uint8_t*, uint64_t, uint64_t) { ++bodies; }
''' + own_block + actor_of + gt_cb + r'''
int fails;
void check(const char* name, bool ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", name); fails += !ok; }
uint8_t g_look[12] = {1, 2, 3, 4, 5, 6, 7, 8, 0x20, 0, 0, 0};  // an outfit (not one piece on top)
// The game re-dresses Lucia (from its own thread) - counted for the tick's companion repair?
bool game_redresses_lucia()
{
    const size_t before = g_other_dresses.seen.size();
    GtRegs r;
    r.rcx = lucia;
    r.rdx = reinterpret_cast<uintptr_t>(g_look);
    gt_cb(&r);
    return g_other_dresses.seen.size() == before + 1 && g_other_dresses.seen.back() == lucia;
}
int main()
{
    for (bool fix : {false, true}) {
        g_gt_own_target = fix;
        printf("own_target=%d\n", int(fix));
        g_other_dresses.seen.clear();
        answered = 0;
        check("nothing of the mod's own under way: Lucia's re-dress is counted and answered", game_redresses_lucia() && answered == 1);
        {
            // LMB timing: the mod's tick (thread 1, holding the gate's lock) is putting Jason's look on while the game
            // re-dresses Lucia on its own thread.
            g_gt_mx.held = true, g_gt_mx_owner = 1;
            const int w0 = walks;
            GtOwn own(handle_of(me));
            check("the played one's put-on is told without the pool walk", walks == w0);
            const uint32_t amid = g_gt_other_amid.load();
            const bool counted = game_redresses_lucia();
            if (fix)
                check("a put-on for Jason under way: Lucia's re-dress is counted for the tick (the fix)", counted && g_gt_other_amid.load() == amid + 1);
            else
                check("a put-on for Jason under way: Lucia's re-dress is dropped (0.41.1 - the report)", !counted);
            check("... never answered inside the callback while the tick holds the lock", answered == 1);
            g_gt_mx.held = false, g_gt_mx_owner = 0;
        }
        check("over: g_gt_own back to 0, nothing covered", g_gt_own.load() == 0 && !g_gt_own_peds.covers(lucia) && !g_gt_own_peds.covers(me));
        {
            GtOwn own(handle_of(lucia));  // the mod's own put-on for Lucia (companion_tick -> apply_request)
            check("the mod's own put-on for Lucia: her re-dress is the mod's own, not counted", !game_redresses_lucia());
        }
        {
            GtOwn own(lucia);  // layer_equip: by actor
            check("by actor (layer equip) for Lucia: not counted", !game_redresses_lucia());
        }
        {
            GtOwn own(me);
            check(fix ? "by actor for Jason: Lucia's re-dress counted" : "by actor for Jason: dropped (0.41.1)", game_redresses_lucia() == fix);
        }
        {
            g_spawn_ok = false;  // the game's entity->handle routine not verified: the put-on's ped is not known
            GtOwn own(handle_of(me));
            check("a put-on whose ped is not known: dropped, as 0.41.1", !game_redresses_lucia());
            g_spawn_ok = true;
        }
        {
            GtOwn own(vise::NativeHandle{});  // no handle
            check("no handle: dropped, as 0.41.1", !game_redresses_lucia());
        }
        {
            GtOwn a(handle_of(me));
            {
                GtOwn b(handle_of(lucia));
                check("two put-ons at once (Jason, Lucia): Lucia's is the mod's own", !game_redresses_lucia());
            }
            check(fix ? "Lucia's over, Jason's still under way: counted" : "Lucia's over, Jason's still under way: dropped (0.41.1)", game_redresses_lucia() == fix);
        }
        {
            GtRegs r;
            r.rcx = passer;
            r.rdx = reinterpret_cast<uintptr_t>(g_look);
            const size_t before = g_other_dresses.seen.size();
            GtOwn own(handle_of(me));
            gt_cb(&r);
            check("a passer-by (no main character) is never counted", g_other_dresses.seen.size() == before);
        }
        check("all over: nothing left under way", g_gt_own.load() == 0 && !g_gt_own_peds.covers(lucia) && !g_gt_own_peds.covers(passer));
    }
    printf("gate: %d failed\n", fails);
    return fails != 0;
}
'''

# ---- 3. The production whole-look tick: clothing changes on Jason with another person's look --------------------------
look_code = None
try:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import jason_retry
    driver = (root / 'tests/jason_retry.cpp').read_text()
    look_code = jason_retry.code[:jason_retry.code.index(driver)] + driver[:driver.index('int main(){')]
except Exception as e:  # a tree without the fixture: the parts above still run
    check('jason_retry fixture builds', False, repr(e))
look_main = r'''
// The look's 9a20772d (not clothing, not head or body) stands for Raymond's hair; clothes[0] (clothing) for a hat from
// the item wheel. A clothing change: the hat goes on or off and the look's hair goes off with it.
const Item lhair{0x9a20772d,base};
int fails;
void expect(const char* name, bool ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", name); fails += !ok; }
bool has_hair() { return contains(worn,lhair.h); }
bool hair_flaky() { return std::find(g_ol.flaky.begin(),g_ol.flaky.end(),lhair.h)!=g_ol.flaky.end(); }
void change(bool hat)
{
    std::erase_if(worn,[](Item i){return i.h==lhair.h;});
    if(hat) worn.push_back(clothes[0]); else std::erase_if(worn,[](Item i){return i.h==clothes[0].h;});
    ++g_story_dresses;
}
void alone() { std::erase_if(worn,[](Item i){return i.h==lhair.h;}); }
void start(bool fix)
{
    everything=staging=false;layers=g_cfg.body_meshes=true;
    init();g_cfg.look_redress=fix;
}
int main()
{
    for(bool fix:{false,true}){
        printf("look_redress=%d\n",int(fix));
        start(fix);
        expect("the look is on with its hair",ol_on() && has_hair() && wearing(A));
        change(true);run(24);
        expect("first clothing change: the hair goes back on",has_hair() && !hair_flaky());
        change(false);run(24);
        if(fix) expect("second clothing change: the hair goes back on (the fix)",has_hair() && !hair_flaky() && wearing(A));
        else expect("second clothing change: the hair stays off, marked the game's own (0.41.1 - the report)",!has_hair() && hair_flaky());
        change(true);run(24);
        if(fix) expect("third: on again, nothing marked, clothes kept",has_hair() && g_ol.flaky.empty() && contains(worn,clothes[0].h));
        else expect("third: still off until the next load (0.41.1)",!has_hair());
        // 12-09 (Cal): a piece of the look that goes off by itself, nothing else changed, is the game's own at the second going
        start(fix);
        alone();run(24);
        expect("a piece gone by itself: put back the first time",has_hair() && !hair_flaky());
        alone();run(24);
        expect("... the second time it is the game's own (12-09 kept)",!has_hair() && hair_flaky());
        if(!fix) continue;
        // normal play: clothes changed now and then (14 s apart): the hair goes back on every time
        start(fix);
        bool every=true;
        const int a0=applies;
        for(int i=0;i<8;++i){change(i%2==0);run(56);every=every && has_hair() && !hair_flaky();}
        expect("eight clothing changes 14 s apart: the hair back after each",every && applies-a0==8);
        // many at once: bounded by the look's own budget (6 tries, then waits for F5), no endless put-ons
        start(fix);
        const int a1=applies;
        for(int i=0;i<20;++i){change(i%2==0);run(4);}
        run(400);
        expect("twenty changes a second apart: put-ons bounded (6 at most)",applies-a1<=6 && applies-a1>=1);
    }
    printf("look: %d failed\n",fails);
    return fails!=0;
}
'''

with tempfile.TemporaryDirectory() as tmp:
    build_run('lmb_unit', unit, tmp)
    build_run('lmb_gate', gate_host, tmp)
    if look_code is not None:
        build_run('lmb_look', look_code + look_main, tmp)

# ---- 4. The wiring in the sources --------------------------------------------------------------------------------------
check('gt_cb: the main character not played is the game\'s by redress::other_is_game with the put-ons\' peds',
      'redress::other_is_game(g_gt_own.load(), g_gt_own_target, g_gt_own_peds.covers(ped))' in gt_cb and
      'else if (w && g_gt_own.load() == 0)' not in gt_cb)
# Every source file of both game modules (modmee_core and the character .bin), any variable name: the first PC build
# of 0.41.2 failed on two default-constructed ones this check had missed (characters/single.inc, model_outfit.inc).
sources = [f for f in sorted(src.rglob('*')) if f.suffix in ('.cpp', '.inc', '.hpp', '.h') and f.is_file()]
plain = [f'{f.relative_to(src)}: {m.group(0)}' for f in sources for m in re.finditer(r'\bGtOwn\s+\w+\s*(;|\{\s*\}|\(\s*\))', f.read_text())]
uses = {str(f.relative_to(src)): len(re.findall(r'\bGtOwn\s+\w+\s*\(\s*[^)\s]', f.read_text())) for f in sources}
uses = {k: v for k, v in uses.items() if v}
check('every put-on of the mod\'s own says which ped it is for (no GtOwn without a ped, in any source file)',
      not plain and uses == {'plugin.cpp': 2, 'native_outfit_1021.inc': 1, 'layer_equip_1021.inc': 1,
                             'characters/single.inc': 1, 'characters/model_outfit.inc': 1}, f'plain={plain} uses={uses}')
check('the character photo and the model copy name their ped (photo::equip h, the copy v.copy)',
      'GtOwn owned(h);' in (src / 'characters/single.inc').read_text() and
      'GtOwn owned(v.copy);' in (src / 'characters/model_outfit.inc').read_text())
check('apply_request and the two collection put-ons pass the handle; the layer equip the actor',
      'GtOwn own(ped);' in (src / 'native_outfit_1021.inc').read_text() and
      'GtOwn own(actor);' in (src / 'layer_equip_1021.inc').read_text() and plugin.count('GtOwn own(ped);') == 2)
cfg = part(plugin, 'struct Config {', '\n};\n')
check('ini: own_target and look_redress default on, read, written to a new ini and logged',
      'bool own_target = true;' in cfg and 'bool look_redress = true;' in cfg and
      'k == "own_target"' in plugin and 'k == "look_redress"' in plugin and
      '"own_target=1\\n"' in plugin and '"look_redress=1\\n"' in plugin and
      'g_gt_own_target = c.own_target;' in plugin and 'config: own_target=%d look_redress=%d' in plugin)
tick = function(gate, 'bool companion_tick(') if 'bool companion_tick(' in gate else ''
check('companion: put-backs counted and held to 6 in 30 s (loop guard), only with own_target=1',
      'g_gt_own_target && !a.pending() && a.repairs.full(g_now)' in gate and 'a.repairs.note(g_now);' in gate and
      'redress::Budget repairs;' in gate)
check('whole look: the re-dress picture is taken after the look\'s own put-on and on every pass',
      other.count('o.turn.step(others_of(cur))') == 2 and 'o.turn.reset();' in other)
check('whole look: drops counted by redress::count_drops with the re-dress; pieces back with a re-dress join his picture',
      'redress::count_drops(o.shown, o.flaky, o.drops, o.drop_seen, turned,' in other and
      'o.settled.push_back(i);' in part(other, 'if (turned && !came.empty()) {', '} else if (!came.empty()'))
check('whole look: look_redress=0 gives 0.41.1 (no re-dress seen)', '&& g_cfg.look_redress;' in other)
readme = (root / 'README.md').read_text()
check('README: the two ini lines and the 0.41.2 note', '`own_target`' in readme and '`look_redress`' in readme and '0.41.2' in readme)

print('lmb_swap: ' + ('all passed' if not failed else f'{len(failed)} failed: ' + '; '.join(failed)))
sys.exit(1 if failed else 0)

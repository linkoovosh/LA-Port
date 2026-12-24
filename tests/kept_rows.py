"""A starred wardrobe row must still be there after the game was started again.

Rows with a number for a name ("Hairstyle 85CF0F27") come from the pieces the game has loaded when the list is made,
and the row of a copied person's piece is made while copying. Neither is in Modmee's own tables, so the next start of
the game can come without them. Every run of the compiled program below is one start of the game: the same folder,
another set of loaded pieces. The list is built by the mod's own code.

    python3 tests/kept_rows.py [another tree]
"""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).resolve().parents[1]).resolve()
src = root / 'source/src'


def part(file, first, after):
    text = (src / file).read_text()
    i = text.index(first)
    return text[i:text.index(after, i)]


code = r'''
#include <algorithm>
#include <cassert>
#include <charconv>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "zrox_tables.hpp"
#include "people_slots.inc"
#include "core/favorites.hpp"
#if __has_include("core/kept_rows.hpp")
#include "core/kept_rows.hpp"
#endif
std::filesystem::path g_dir;
void logf(const char* f,...){va_list a;va_start(a,f);printf("log ");vprintf(f,a);printf("\n");va_end(a);}
struct {bool body_meshes=true,favorite_rows=true,one_budget=true;int dress_v2=1;} g_cfg;
double tick_spent(){return 0;}  // (tests/long_ticks.py has the shared budget)
double tick_room(double want,double,bool){return want;}
''' + part('plugin.cpp', 'struct Item {', 'bool g_pool_ok') + part(
    'plugin.cpp', 'template <size_t N>\nbool in(', 'bool is_known_identity('
) + r'''
namespace story_body {
struct Look{struct{uint32_t h=0;}u;};
bool complete_lower(uint64_t,std::vector<Item>&){return false;}
Look inspect(const std::vector<Item>&){return {};}
}
float src_stature(uintptr_t){return 0;}
constexpr float SRC_MIN_STATURE = 1.29f;
FILE* _wfopen(const char* p,const wchar_t* mode){return fopen(p,*mode==L'r'?"rb":"wb");}
constexpr int MOVEFILE_WRITE_THROUGH=8,MOVEFILE_REPLACE_EXISTING=1;
bool locked=false;
bool MoveFileExW(const char* a,const char* b,int){return !locked && !std::rename(a,b);}
bool DeleteFileW(const char* p){return !std::remove(p);}
uint64_t _strtoui64(const char* p,char** e,int base){return strtoull(p,e,base);}
''' + part('plugin.cpp', '#include "people_adult.inc"', '// The outfit a saved look') + part(
    'snapshot_files.inc', 'bool publish_file(', 'bool save_snapshot('
) + r'''
#include "face_copy.inc"
// An outfit of one piece: the game takes what it has loaded.
bool held=false;
uint32_t current=0;
uint32_t coll_new();
bool coll_valid(uint32_t c){return c==1;}
bool taken=true,whole=true,busy=false;
bool coll_insert(uint32_t,uint32_t h,uint32_t){current=h;return taken;}
std::vector<Item> coll_items(uint32_t,bool* complete=nullptr){if(complete)*complete=whole;return {{current,1}};}
uint32_t coll_new(){assert(!held);held=!busy;return held?1:0;}
void coll_release(uint32_t){held=false;}
int appear_sub(uint32_t){return -1;}
bool yields=false;
double wd_ms(){static double t=0;return yields?(t+=.01):0;}
double g_now=100;
''' + part('wear.inc', '#include "wardrobe.inc"', 'double wd_ms()') + part(
    'wear.inc', 'void wd_kits_tick(', 'void wd_slots_tick('
) + part('wear.inc', 'uint32_t wd_slot(uint32_t h)', "// A hair style the game's barbers") + part(
    'wear.inc', '#include "people_pieces.inc"', '// fits the body: sex 1'
) + part('wear.inc', 'bool wd_usable(', '// fits the body:') + part(
    'wear.inc', 'const char* const WD_SHORT[]', 'static_assert(std::size(WD_SHORT)'
) + r'''
struct CcRow {int act=0,arg=0;uint64_t favorite_key=0;};
constexpr int A_WD_PIECE=1;
struct {int page=0;bool cmp=false,loaded=true,open=true;} g_cc;
bool cc_is_wd(int){return true;}
std::string g_cc_note;
void su_prev_back(const char*){}
namespace saved_part {struct Recent {};}
''' + (src / 'wardrobe_favorites.inc').read_text() + part(
    'wear_ui.inc', 'std::string wd_lower(', '// the body in the editor'
) + r'''
std::vector<std::pair<std::string,std::string>> g_people;
namespace vise::game { uint64_t model_hash64(const char* s){return std::stoull(s);} }
int cc_tag(const std::string&){return 0;}
int cc_sex(const std::string&,int){return 1;}
bool dv2_on(){return true;}
int dv2_kind(uint32_t h){return wd_kind_of(h);}
''' + part('wear_ui.inc', 'const char* const WD_ONE[]', '// ---- lookfilter:') + part(
    'dress_v2_game.inc', 'int dv2_extra_add(', '// ---- the switch: modmee.ini dress_v2'
) + r'''
bool g_load_screen=false, g_who_played=true;
bool real_player_ptr(){return true;}
void tk_lap(const char*){}
void wd_slots_tick(int,WdSlice){g_wd_slots_done=true;}
void step(){
''' + part('creator.inc', '    if ((!g_wd_slots_done || !g_wd_extra_done || g_wd_refresh)', '    // Resolve once on outfit/lead changes') + r'''
}
uint64_t number(const std::string& s){return std::stoull(s,nullptr,16);}
#if __has_include("wardrobe_kept.inc")
bool waits(const WdExtra& x){return x.back;}
#else
bool waits(const WdExtra&){return false;}
#endif
// The row of a piece in the list (of the piece in one state, if that is given).
int row_of(const std::vector<std::string>& a,size_t state){
    int row=-1;
    for(const auto& kind:g_wd_extra_kind)for(const auto i:kind){
        const auto& x=g_wd_extra[i];
        if(x.stock || x.h!=uint32_t(number(a[1])) || (a.size()>state && x.v!=uint32_t(number(a[state]))))continue;
        assert(row<0);
        row=int(i);
    }
    assert(row>=0);
    return row;
}
// folder, loaded pieces (piece@place,...), then what the player does once the list is there
int main(int argc,char** argv){
    g_dir=argv[1];
    // The shop's pieces sit in the real places of their kind: that is what gives a place its kind.
    std::map<int,std::vector<uint32_t>> places;
    for(const auto& p:ps::PLACES)places[p.kind].push_back(p.slot);
    size_t turn=0;
    for(const auto& p:wd::PIECES){const auto& v=places[p.cat];g_wd_slot[p.h]=v.empty()?1000+p.cat:v[turn++%v.size()];}
    g_wd_slot[zt::HEADS[0]]=0xC0C0C0C0;  // the place of the heads: no wardrobe row may sit there
    std::string all=argv[2];
    for(size_t i=0;i+17<=all.size();i+=18)g_wd_slot[uint32_t(number(all.substr(i,8)))]=uint32_t(number(all.substr(i+9,8)));
    for(auto m:pp::MODELS)g_people.emplace_back(std::to_string(m),"Person");
    int first=3;
    if(argc>first && !strcmp(argv[first],"yield")){yields=true;++first;}
    if(argc>first && !strcmp(argv[first],"off")){g_cfg.favorite_rows=false;++first;}  // modmee.ini favorite_rows=0
    int steps=0;
    while(!g_wd_extra_done){assert(!g_wd_unavailable && ++steps<200000);step();}
    if(yields)assert(steps>50);
    for(int i=first;i<argc;++i){
        std::vector<std::string> a;
        std::string t=argv[i];
        for(size_t at=0;;){const auto e=t.find(':',at);a.push_back(t.substr(at,e-at));if(e==t.npos)break;at=e+1;}
        if(a[0]=="lock")locked=true;
#if __has_include("wardrobe_kept.inc")
        else if(a[0]=="click"){  // may the row go on? the game takes it (1), refuses it (0), has no time (2)
            taken=a[2]=="1";busy=a[2]=="2";
            const bool ready=wd_kept_wake(size_t(row_of(a,3)));
            assert(!held);
            printf("click %d\n",int(ready));
            taken=true;busy=false;
        }
#endif
        else if(a[0]=="copy"){  // copy:piece:state:owner:kind:name
            const int e=dv2_extra_add(uint32_t(number(a[1])),uint32_t(number(a[2])),number(a[3]),std::stoi(a[4]),a[5]);
            printf("copied %d\n",e);
        }else if(a[0]=="import"){  // as local_garment.inc list_in does it
            WdExtra x;x.h=uint32_t(number(a[1])),x.v=1,x.kind=5,x.label="My vest",x.low="my vest";
            g_wd_slot[x.h]=0x1D4C528Au;
            g_wd_extra_of[x.h]=uint32_t(g_wd_extra.size());
            g_wd_extra_kind[5].insert(g_wd_extra_kind[5].begin(),uint32_t(g_wd_extra.size()));
            g_wd_extra.push_back(x);
        }else if(a[0]=="seen"){  // what the rest of Modmee knows of a piece: its row, whose it is, its place
            const auto* x=wd_extra(uint32_t(number(a[1])));
            printf("seen %d %016llx %08x\n",int(x!=nullptr),(unsigned long long)(x?x->model:0),wd_slot(uint32_t(number(a[1]))));
        }else if(a[0]=="two"){  // two:piece:state:state - the first is worn: is the other a change, and which says "on now"?
            const Item on{uint32_t(number(a[1])),uint32_t(number(a[2]))},to{on.h,uint32_t(number(a[3]))};
            printf("two %d %d %d\n",int(wd_state_change(on,to)),int(wd_marked({on},on)),int(wd_marked({on},to)));
        }else if(a[0]=="star"){  // the star of a row, on or off
            assert(wd_load_favorites());
            CcRow row{A_WD_PIECE,WD_XARG+row_of(a,2)};
            row.favorite_key=wd_favorite_key(row.arg);
            wd_toggle_favorite(row);
            printf("note %s\n",g_cc_note.c_str());
        }else assert(false);
    }
    wd_load_favorites();
    size_t listed=0;
    for(size_t k=0;k<WD_N;++k)for(const auto i:g_wd_extra_kind[k]){
        const auto& x=g_wd_extra.at(i);
        assert(x.kind==int(k) && (x.stock || x.featured || x.low==wd_lower(x.label)));
        if(waits(x))assert(wd_extra(x.h)!=&x);
        else if(!x.stock){const auto* y=wd_extra(x.h);assert(y && (y==&x || y->v!=x.v));}
        ++listed;
        printf("row %08x:%08x %d %016llx %d %d %d %s\n",x.h,x.v,x.kind,(unsigned long long)x.model,int(x.sex),
               int(g_wd_favorites.has(WdFavorites::key(x.h,x.v))),int(x.stock!=nullptr),x.label.c_str());
    }
    assert(listed<=g_wd_extra.size());  // less: a copied piece took over from the row that was put back
    // what the restart test puts into a file by hand
    if(argc==3){
        assert(g_wd_library.protectedSlots.count(0xC0C0C0C0));
        printf("ids child=%08x head=%08x body=%08x bare=%08x pubic=%08x person=%08x shop=%08x childmodel=%016llx protected=c0c0c0c0\n",
            zt::CHILD_ITEMS[0],zt::HEADS[0],zt::BODY_UPPER[0],zt::BARE_LAYERS[0],zt::PUBIC[0],pp::PIECES[0].h,wd::PIECES[0].h,
            (unsigned long long)CHILD_MODELS[0]);
    }
}
'''

HAIR, HAIR2 = 0x864B03AE, 0x5438003C
SHOES = 0xD7C6BADD
A, B, C = 0x85CF0F27, 0x8722E103, 0x8D58A332
BASE = 0x44E21C90
STREET = 0x6DB272CD165157FA
failed = []
count = 0


def check(what, ok):
    global count
    count += 1
    if not ok:
        failed.append(what)
        print('FAIL', what)


class Folder:
    """One player's folder. start(): the game is started, the list is made, the player does something."""

    def __init__(self, exe, base):
        self.exe = exe
        self.dir = Path(tempfile.mkdtemp(dir=base))

    def start(self, loaded, *what):
        given = ','.join(f'{h:08x}@{p:08x}' for h, p in loaded)
        r = subprocess.run([self.exe, self.dir, given, *what], text=True, capture_output=True)
        assert r.returncode == 0, r.stderr[-3000:]
        self.log = [l for l in r.stdout.splitlines() if not l.startswith('row ')]
        rows = []
        for l in r.stdout.splitlines():
            if l.startswith('row '):
                _, item, kind, owner, sex, star, stock, label = l.split(' ', 7)
                h, v = (int(x, 16) for x in item.split(':'))
                rows.append((h, v, int(kind), int(owner, 16), int(sex), int(star), int(stock), label))
        return rows

    def person(self, model, items, tall=1.70):
        d = self.dir / 'modmee_people'
        d.mkdir(exist_ok=True)
        (d / f'modmee_person_{model:016x}.txt').write_text(
            f'person {model:016x} {tall} 1.0\n' + ''.join(f'item {h:08x} {v:08x}\n' for h, v in items) + 'sure 1\n')

    def stars(self, *keys):
        self.fav.write_text('Modmee favorites 1\n' + ''.join(f'{h:08x}:{v:08x}\n' for h, v in sorted(keys)) + 'end\n')

    def keep(self, *rows):
        self.kept.write_text('Modmee favorite rows 1\n' + ''.join(
            f'{h:08x}:{v:08x} {place:08x} {owner:016x} {kind:02d} {sex} {label}\n' for h, v, place, owner, kind, sex, label in rows) + 'end\n')

    @property
    def fav(self):
        return self.dir / 'modmee_favorites.txt'

    @property
    def kept(self):
        return self.dir / 'modmee_favorite_rows.txt'


def of(rows, h):
    return [r for r in rows if r[0] == h and not r[6]]


def rest(rows, *hs):
    """The other rows in their order, without the stars."""
    return [r[:5] + r[6:] for r in rows if r[0] not in hs]


with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'kept'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-g1', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined',
                    '-I', src, '-x', 'c++', '-', '-o', exe], input=code, text=True, check=True)
    new = lambda: Folder(exe, tmp)
    others = [(B, HAIR), (C, HAIR), (0x0A0A0A0A, SHOES), (0x0B0B0B0B, HAIR2)]
    with_a = [(A, HAIR), *others]
    plain = new().start(others)
    plain_a = new().start(with_a)
    ids = new()
    ids.start(others)
    ids = dict(x.split('=') for x in next(l for l in ids.log if l.startswith('ids ')).split()[1:])
    ids = {k: int(v, 16) for k, v in ids.items()}
    adult = [(ids['head'], 1), (0x11111111, 1), (0x22222222, 1)]
    print(f'{len(plain)} rows without the piece, {len(plain_a)} with it')
    check('a loaded piece without a name is a numbered row', of(plain_a, A) == [(A, BASE, 31, 0, 0, 0, 0, 'Hairstyle 85CF0F27')])
    check('a piece that is not loaded has no row', not of(plain, A))

    # 1. "Hairstyle 85CF0F27" gets a star, and the next start of the game comes without the piece.
    p = new()
    r = p.start(with_a, f'star:{A:08x}')
    check('the star is on', of(r, A)[0][5] == 1 and 'note Added to favorites - Hairstyle 85CF0F27' in p.log)
    r = p.start(others)
    check('a starred numbered hairstyle is still listed after a restart', of(r, A) == [(A, BASE, 31, 0, 0, 1, 0, 'Hairstyle 85CF0F27')])
    check('no other row is lost, added or moved', rest(r, A) == rest(plain))
    r = p.start(others)
    check('and after one more restart', len(of(r, A)) == 1)
    r = p.start(with_a)
    check('listed once when the game has it loaded again', rest(r) == rest(plain_a) and of(r, A)[0][5] == 1)
    r = p.start(others, 'yield')
    check('the same in small steps', len(of(r, A)) == 1 and rest(r, A) == rest(plain))
    if of(r, A):
        r = p.start(others, f'star:{A:08x}', f'star:{A:08x}')
        check('off and on again keeps it', len(of(p.start(others), A)) == 1)
        p.start(others, f'star:{A:08x}')
    r = p.start(others)
    check('without its star it is as before', rest(r) == rest(plain) and (not p.kept.exists() or b'85cf0f27' not in p.kept.read_bytes()))

    # 2. Hair copied from a person of the street, in a colour of theirs.
    p = new()
    p.person(STREET, adult)
    H, V = 0x1234ABCD, 0x2E1280D4
    copy = f'copy:{H:08x}:{V:08x}:{STREET:016x}:31:Local woman'
    want = [(H, V, 31, STREET, 0, 1, 0, "Local woman's hair")]
    r = p.start([(H, HAIR), *others], f'star:{H:08x}')          # the numbered row of the same piece, base colour
    p.start([(H, HAIR), *others], f'star:{H:08x}')
    p = new()
    p.person(STREET, adult)
    r = p.start([*others], copy)
    check('a copied piece gets a row', len(of(r, H)) == 1)
    check('a copied piece without a star is not kept', not of(p.start(others), H))
    # The place is known because the person stands there with the piece loaded; its row is made by the copy.
    p.start([*others, (H, 0x00000BAD)], copy, f'star:{H:08x}')  # (a place without a kind: no numbered row)
    r = p.start([*others, (H, 0x00000BAD)])
    check('starred hair of a copied person is listed after a restart, with its owner, name and colour', of(r, H) == want)
    r = p.start(others)
    check('also when the game has not loaded it', of(r, H) == want and rest(r, H) == rest(plain))

    # 3. Stars from an older version: only the number is in the file.
    p = new()
    p.stars((A, BASE), (H, V))
    p.person(STREET, adult)
    r = p.start(others)
    check('an older star alone cannot bring a row', not of(r, A) and not of(r, H) and rest(r) == rest(plain))
    p.start(with_a)
    r = p.start(others)
    check('an older star is kept from the first start that has the piece', len(of(r, A)) == 1 and of(r, A)[0][5] == 1)
    p.start([*others, (H, 0x00000BAD)], copy)
    r = p.start(others)
    check('an older star of a copied piece is kept once it is copied again', of(r, H) == want and len(of(r, A)) == 1)

    # 4. The file is not trusted.
    if (root / 'source/src/wardrobe_kept.inc').exists():
        CHILD, NOBODY, SMALL, WITHCHILD = ids['childmodel'], 0xAAAA000000000001, 0xAAAA000000000002, 0xAAAA000000000003
        p = new()
        p.person(CHILD, adult)
        p.person(SMALL, adult, tall=1.10)
        p.person(WITHCHILD, [*adult, (ids['child'], 1)])
        bad = [
            (ids['child'], BASE, HAIR, 0, 31, 0, "a child's piece"),
            (ids['head'], BASE, HAIR, 0, 31, 0, 'a head'),
            (ids['body'], BASE, HAIR, 0, 31, 0, 'a body'),
            (ids['bare'], BASE, HAIR, 0, 31, 0, 'a bare layer'),
            (ids['pubic'], BASE, HAIR, 0, 31, 0, 'pubic hair'),
            (ids['shop'], 5, HAIR, 0, 31, 0, 'a shop piece'),
            (0x02B84EE7, 5, HAIR, 0, 31, 0, "Lucia's hair again"),
            (0x764295AB, BASE, HAIR, 0, 31, 0, 'the empty parent'),
            (0x30000001, BASE, HAIR, CHILD, 31, 0, "a child's hair"),
            (0x30000002, BASE, HAIR, NOBODY, 31, 0, 'hair of nobody known'),
            (0x30000003, BASE, HAIR, SMALL, 31, 0, 'hair of somebody small'),
            (0x30000004, BASE, HAIR, WITHCHILD, 31, 0, "hair of somebody in a child's piece"),
            (0x30000005, BASE, 0x00000BAD, 0, 31, 0, 'a place without a kind'),
            (0x30000007, BASE, ids['protected'], STREET, 31, 0, "a piece in a body's place"),
            (B, 7, HAIR, 0, 31, 0, 'another colour of a loaded piece'),
        ]
        good = (0x30000006, BASE, HAIR, STREET, 31, 0, 'fine')
        p.person(STREET, adult)
        p.keep(*bad, good)
        p.stars(*[(x[0], x[1]) for x in [*bad, good]])
        r = p.start(others)
        check('nothing but the sound row comes back from an edited file', rest(r, good[0]) == rest(plain) and len(of(r, good[0])) == 1)
        # A piece of a listed person whose row the adults-only list leaves out: the table decides, not the file.
        p = new()
        p.keep((ids['person'], 77, HAIR, 0, 31, 0, 'a table piece'))
        p.stars((ids['person'], 77))
        check("a piece of the people's table never comes from the file", rest(p.start(others)) == rest(plain))
        # Damaged files stay as they are, and stars go on working.
        for text in ('', 'x', 'Modmee favorite rows 1\n85cf0f27\nend\n', 'Modmee favorite rows 2\nend\n',
                     f'Modmee favorite rows 1\n{A:08x}:{BASE:08x} {HAIR:08x} {0:016x} 31 0 \nend\n',
                     f'Modmee favorite rows 1\n{A:08x}:{BASE:08x} {HAIR:08x} {0:016x} 31 0 x\tx\nend\n',
                     f'Modmee favorite rows 1\n' + f'{A:08x}:{BASE:08x} {HAIR:08x} {0:016x} 31 0 twice\n' * 2 + 'end\n'):
            p = new()
            p.kept.write_text(text)
            r = p.start(with_a, f'star:{A:08x}')
            check(f'a damaged file is left alone: {text[:40]!r}', p.kept.read_text() == text and of(r, A)[0][5] == 1 and rest(r) == rest(plain_a))
        p = new()
        p.start(with_a, f'star:{A:08x}')
        before = p.kept.read_bytes()
        p.fav.write_text('broken')
        r = p.start(others)
        check('unreadable favorites: the rows wait', p.kept.read_bytes() == before and p.fav.read_text() == 'broken' and rest(r) == rest(plain))
        p = new()
        r = p.start(with_a, 'lock', f'star:{A:08x}')
        check('a full disk: no star and no row', of(r, A)[0][5] == 0 and not p.kept.exists() and not list(p.dir.glob('*.pending')))
        # A row that was put back stands in the list, and nothing else sees it until it is clicked. Then the game is
        # asked for a piece without an owner; a piece with an owner is as on the day it was copied.
        p = new()
        p.person(STREET, adult)
        p.start([*with_a, (H, 0x00000BAD)], f'star:{A:08x}', copy, f'star:{H:08x}')
        said = lambda: [l for l in p.log if l.startswith(('click ', 'seen '))]
        unseen, seen_a = f'seen 0 {0:016x} {0:08x}', f'seen 1 {0:016x} {HAIR:08x}'
        a, h = f'seen:{A:08x}', f'seen:{H:08x}'
        p.start(others, a, h)
        check('nothing but the list sees a row that was put back', said() == [unseen, unseen])
        r = p.start(others, f'click:{A:08x}:0', a, f'click:{A:08x}:2', a, f'click:{A:08x}:1', a, f'click:{A:08x}:0', a)
        check('refused or no time: as before; taken: an ordinary row, and not asked again',
              said() == ['click 0', unseen, 'click 0', unseen, 'click 1', seen_a, 'click 1', seen_a])
        check('and listed once all the time', len(of(r, A)) == 1 and rest(r, A, H) == rest(plain))
        p.start(others, f'click:{B:08x}:0', f'click:{H:08x}:0', h)
        check('a loaded piece and a piece with an owner are not asked about',
              said() == ['click 1', 'click 1', f'seen 1 {STREET:016x} {0x0BAD:08x}'])
        p.start(with_a, f'click:{A:08x}:0', a)
        check('nor a starred piece the game has loaded', said() == ['click 1', seen_a])
        # The same hair is copied again while its row from an earlier session waits: one row, the new one with its owner.
        r = p.start(others, copy, h, f'click:{H:08x}:0')
        check('copied again: one row, with its owner at once', of(r, H) == want and said() == [f'seen 1 {STREET:016x} {0:08x}', 'click 1'])
        copy_a = f'copy:{A:08x}:{BASE:08x}:{STREET:016x}:31:Local woman'
        r = p.start(others, copy_a, a)
        check('a copy takes over from the numbered row that waits', of(r, A) == [(A, BASE, 31, STREET, 0, 1, 0, "Local woman's hair")] and
              said() == [f'seen 1 {STREET:016x} {0:08x}'])
        r = p.start(others)
        check('and from then on it is known whose it is', of(r, A) == [(A, BASE, 31, STREET, 0, 1, 0, "Local woman's hair")])
        r = p.start(others, f'copy:{H:08x}:{V + 1:08x}:{STREET:016x}:31:Local woman')
        check('a copy in another colour is a row of its own', sorted(x[1] for x in of(r, H)) == [V, V + 1] and rest(r, A, H) == rest(plain))
        p = new()
        p.person(STREET, adult)
        p.start(others, copy, f'star:{H:08x}')
        r = p.start([*others, (H, HAIR)], h, f'click:{H:08x}:0:{V:08x}', h)
        check('the numbered row of the same piece stays beside it', sorted((x[1], x[3], x[5]) for x in of(r, H)) == [(V, STREET, 1), (BASE, 0, 0)] and
              said() == [f'seen 1 {0:016x} {HAIR:08x}', 'click 1', f'seen 1 {STREET:016x} {HAIR:08x}'])
        # Two rows of one piece: a click on the other row changes the state on the body, and only the row in the worn
        # state says "on now" (stock_states.inc). The model of the row that was clicked last is the one that is held.
        OTHER = 0xAAAA000000000004
        two = lambda a, b: f'two:{H:08x}:{a:08x}:{b:08x}'
        said = lambda: [l for l in p.log if l.startswith(('click ', 'seen ', 'two '))]
        p.start([*others, (H, HAIR)], two(BASE, V), two(V, BASE), f'click:{H:08x}:0:{V:08x}', two(BASE, V), two(V, BASE))
        check('a loaded piece and its starred row in another state are told apart',
              said() == ['two 1 1 0', 'two 1 1 0', 'click 1', 'two 1 1 0', 'two 1 1 0'])
        p.start(others, two(V, BASE), two(V, V))
        check('a piece with one row is as before', said() == ['two 0 1 1', 'two 0 1 1'])
        p.person(OTHER, adult)
        copy_b = f'copy:{H:08x}:{V + 1:08x}:{OTHER:016x}:31:Other woman'
        r = p.start(others, copy_b, two(V, V + 1), h, f'click:{H:08x}:0:{V:08x}', h, f'click:{H:08x}:0:{V + 1:08x}', h)
        whose = lambda m: f'seen 1 {m:016x} {0:08x}'
        check('also when the second row comes by a copy, and the model follows the click',
              said() == ['two 1 1 0', whose(OTHER), 'click 1', whose(STREET), 'click 1', whose(OTHER)])
        p.start(others, copy, two(V, V + 1), two(V, BASE))
        check('copied again in the same state: one row, one state', said() == ['two 0 1 1', 'two 0 1 1'])
        p.start(others, copy_b, f'star:{H:08x}:{V + 1:08x}')
        r = p.start(others, two(V, V + 1), f'click:{H:08x}:0:{V + 1:08x}', h, f'click:{H:08x}:0:{V:08x}', h)
        check('two starred states of one piece: two rows after a restart, each with its own model',
              sorted((x[1], x[3], x[5]) for x in of(r, H)) == [(V, STREET, 1), (V + 1, OTHER, 1)] and
              said() == ['two 1 1 0', 'click 1', whose(OTHER), 'click 1', whose(STREET)])
        # A copied piece whose place nobody knew.
        p = new()
        p.person(STREET, adult)
        p.start(others, copy, f'star:{H:08x}')
        r = p.start(others, f'click:{H:08x}:0', h)
        check('an unknown place stays unknown', of(r, H) == want and said() == ['click 1', f'seen 1 {STREET:016x} {0:08x}'])
        r = p.start([*others, (H, 0x00000BAD)])
        check('and does not stand against the real one', of(r, H) == want)
        # An imported garment has a file of its own.
        p = new()
        p.start(others, 'import:0c0c0c0c', 'star:0c0c0c0c')
        check('an imported garment is not kept here', b'0c0c0c0c' in p.fav.read_bytes() and not p.kept.exists())
        # favorite_rows=0 in modmee.ini: as in 0.42.1. No row is kept or put back, the file of the rows is neither read
        # nor written, and stars and copies work as they did.
        p = new()
        p.person(STREET, adult)
        p.start(with_a, 'off', f'star:{A:08x}')
        check('off: a new star is saved, its row is not', b'85cf0f27' in p.fav.read_bytes() and not p.kept.exists() and
              'note Added to favorites - Hairstyle 85CF0F27' in p.log)
        r = p.start(others, 'off', copy, f'star:{H:08x}')
        check('off: also for a copied piece', of(r, H) == want and not p.kept.exists())
        r = p.start(others, 'off')
        check('off: no row comes back', rest(r) == rest(plain) and not p.kept.exists() and not any('favorite' in l for l in p.log))
        r = p.start(with_a, 'off', f'star:{A:08x}')
        check('off: a star is taken off as before', of(r, A)[0][5] == 0 and b'85cf0f27' not in p.fav.read_bytes() and rest(r) == rest(plain_a))
        p = new()
        p.person(STREET, adult)
        p.start(with_a, copy, f'star:{A:08x}', f'star:{H:08x}')
        files = lambda: (p.fav.read_bytes(), p.kept.read_bytes(), p.kept.stat().st_mtime_ns)
        before = files()
        check('on: two rows are kept', before[1].count(b'\n') == 4)
        r = p.start(others, 'off')
        check('off: rows kept before stay in their file and out of the list', rest(r) == rest(plain) and files() == before and
              not any('favorite' in l for l in p.log))
        p.start(with_a, 'off', copy, f'star:{H:08x}', f'star:{H:08x}')
        check('off: neither a copy nor a star writes there', files() == before)
        r = p.start(others)
        check('on again: they are back', len(of(r, A)) == 1 and of(r, H) == want and files() == before)
        p.kept.write_text('damaged')
        r = p.start(with_a, 'off', f'star:{B:08x}')
        check('off: a damaged file is not even read', p.kept.read_text() == 'damaged' and of(r, B)[0][5] == 1 and
              not any('unreadable' in l for l in p.log))
        for where, needle in (('source/src/plugin.cpp', '"favorite_rows=1\\n"'), ('source/src/plugin.cpp', 'k == "favorite_rows"'),
                              ('source/src/plugin.cpp', 'config: favorite_rows=%d'), ('README.md', '| `favorite_rows` |')):
            check(f'the switch stands in {where}: {needle}', needle in (root / where).read_text(encoding='utf-8'))
        # Rows every start has are not kept.
        p = new()
        p.start(others, 'star:02b84ee7')
        check("Lucia's own hair needs no kept row", not p.kept.exists())
        # The limit.
        many = [(0x40000000 + i, BASE, HAIR, 0, 31, 0, f'Hairstyle {0x40000000 + i:08X}') for i in range(512)]
        p = new()
        p.keep(*many)
        p.stars(*[(x[0], x[1]) for x in many])
        before = p.kept.read_bytes()
        r = p.start(with_a, f'star:{A:08x}')
        check('512 rows come back', len(r) == len(plain_a) + 512 and len({x[0] for x in r if not x[6]}) == len([x for x in r if not x[6]]))
        check('one more star is saved, its row is not', p.kept.read_bytes() == before and b'85cf0f27' in p.fav.read_bytes())
        check('in small steps too', p.start(with_a, 'yield') == p.start(with_a))
    else:
        failed.append('this tree keeps no rows')

print(f'kept rows: {count - len([f for f in failed if f != "this tree keeps no rows"])} of {count} checks passed')
if failed:
    sys.exit(f'{len(failed)} failed')

"""Extract the actual matching function and introduce duplicate target cuts."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
src=root/'source/src'
ui=(src/'gtafits_ui.inc').read_text()
code=r'''
#include <cassert>
#include <cstdio>
#include "gtafits.hpp"
using namespace gtafits;
namespace wd {
struct P {uint32_t h; int cat,name,var,sex;};
const char* STR[]={"","Sports Socks","White","Black"};
P PIECES[]={{1,16,1,2,2},{2,16,1,2,1},{3,16,1,2,1},{4,16,0,2,2}};
using Piece=P;
}
const wd::Piece* wd_find(uint32_t h){return h>=1&&h<=4?&wd::PIECES[h-1]:nullptr;}
bool su_outfit_kind(int k){return k==16;}
bool wd_garment(int k){return k==16;}
bool wd_fits(wd::Piece p,int body){return 3-p.sex==body;}
bool wd_usable(wd::Piece p){return true;}
uint32_t failedFit=0;
bool wd_hidden_fit(uint32_t h){return h==failedFit;}
bool splitPlaces=true;
std::vector<int> wd_places(uint32_t h){return {h==3&&splitPlaces?17:16};}
''' + ui[ui.index('struct Pick {'):ui.index('struct Screen {')] + ui[ui.index('std::string fullName'):ui.index('bool clash(')] + r'''
int main(){
    Tag t{"Sports Socks (White)",1};
    assert(resolve(t,1,1).reason=="Ambiguous variant");
    // Two cuts with the same name and colour in the same places are one choice.
    splitPlaces=false;
    assert(resolve(t,1,1).arg==1&&resolve(t,1,1).adapted);
    splitPlaces=true;
    // GTAFits keeps accents; the wardrobe is ASCII.
    assert(plain("Ombr\xc3\xa9 Tom\xc3\xa1s Perd\xc3\xb3n \xc3\x91 \xc3\x97")=="Ombre Tomas Perdon N \xc3\x97");
    assert(resolve({"Sports Socks (Whit\xc3\xa9)",1},2,2).arg==0);
    // An ID the wardrobe lacks: one exact name for this body, else nothing.
    assert(resolve({"Sports Socks (White)",99},2,2).arg==0&&resolve({"Sports Socks (White)",99},2,2).named);
    assert(resolve({"Sports Socks (White)",99},1,1).reason=="ID unavailable");
    assert(resolve({"Sports Socks (Plaid)",99},2,2).reason=="ID unavailable");
    assert(resolve({"Sports Socks (White)",0},2,2).reason=="No item ID");
    // A catalog ID without a name: the ID is exact, the colour must agree, no other cut is guessed.
    assert(resolve({"Pressed Pants (White)",4},2,2).arg==3&&resolve({"Pressed Pants (White)",4},2,2).idOnly);
    assert(resolve({"Pressed Pants (Black)",4},2,2).reason=="Name or colour mismatch");
    assert(resolve({"Pressed Pants (White)",4},1,1).reason=="No matching cut");
    // A piece the game dropped before stays selectable, flagged.
    failedFit=1;
    assert(resolve({"Sports Socks (White)",1},2,2).arg==0&&resolve({"Sports Socks (White)",1},2,2).failed);
    failedFit=0;
    assert(!resolve({"Sports Socks (White)",1},2,2).failed);
    // A couple page: a piece it tags for this character too is taken in this body's cut, any other of the partner's is not (#93).
    // Tags and leads count alike: 1 Jason, 2 Lucia. The body number in a piece's `sex` as well; wd_fits() has it the other way round.
    assert(resolve(t,3,1).reason=="Other character");
    splitPlaces=false;
    for(int who:{0,2})assert(resolve({t.label,1,who},3,1).reason=="Other character");
    for(int who:{1,3})assert(resolve({t.label,1,who},3,1).arg==1&&resolve({t.label,1,who},3,1).adapted);
    for(int who:{0,1})assert(resolve({t.label,2,who},3,2).reason=="Other character");
    for(int who:{2,3})assert(resolve({t.label,2,who},3,2).arg==0&&resolve({t.label,2,who},3,2).adapted);
    assert(resolve({t.label,1,0},3,2).arg==0&&!resolve({t.label,1,0},3,2).adapted);  // her own cut needs no other, tagged or not
    splitPlaces=true;
    assert(resolve({t.label,1,3},3,1).reason=="Ambiguous variant");
    wd::PIECES[2].var=3;
    assert(resolve(t,1,1).arg==1&&resolve(t,1,1).adapted);
    wd::PIECES[1].var=3;
    assert(resolve(t,1,1).arg==-1);
    assert(resolve(t,2,2).arg==0&&!resolve(t,2,2).adapted);
    t.label="Sports Socks (Black)"; assert(resolve(t,2,2).arg==-1);
    puts("PASS ambiguous and absent cuts refused, a couple's pieces only for the character they are tagged for, exact colour and ID required");
    puts("PASS accents folded, same-place duplicate cuts, unknown IDs by one exact name, nameless IDs by colour, earlier dropped pieces flagged");
}
'''
with tempfile.TemporaryDirectory() as folder:
    exe=Path(folder)/'match'
    subprocess.run(['clang++','-std=c++20','-I',src,'-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)

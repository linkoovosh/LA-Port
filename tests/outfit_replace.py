"""ui3 (12-19): olib::Store::replaceAt - an outfit's MORE -> Replace. The old file is copied to removed\\ first, the new
bytes are written to a new file and read back, the old file is checked again, then renamed over. A changed file, a
retired number, bad bytes or a missing file leave everything as it was. Native, temp folder only."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / 'source/src'

prog = r'''
#include "outfitlib.h"
#include <cassert>
#include <cstdio>
#include <iostream>
static std::string slurp(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});}
static void put(const std::filesystem::path& p,const std::string& b){std::ofstream f(p,std::ios::binary);f<<b;}
static int fail=0;
static void check(bool ok,const char* what){printf("%s %s\n",ok?"PASS":"FAIL",what);fail+=!ok;}
int main(int argc,char** argv){
    namespace fs=std::filesystem;
    const fs::path d(argv[1]);
    const std::string A="modmee outfit\nsex 1\nname Beach\nwear 8 1A2B3C4D\n", B="modmee outfit\nsex 1\nname Night out\nwear 8 11112222\nwear 9 33334444\n";
    put(d/"outfit_3.txt",A);
    olib::Store s;s.setDir(d);s.scan();
    const uint32_t fpA=olib::fingerprint(A);
    fs::path kept;
    // 1) the normal case: B over A, A kept in removed\ under a -replaced- name, no temp file left
    check(s.replaceAt(3,fpA,B,kept)==olib::Made::Ok,"replace: Ok");
    check(slurp(d/"outfit_3.txt")==B,"replace: the place has the new bytes");
    check(!kept.empty()&&fs::exists(kept)&&slurp(kept)==A,"replace: the old bytes are kept in removed");
    check(kept.parent_path().filename()=="removed"&&kept.filename().string().find("-replaced-outfit_3.txt")!=std::string::npos,"replace: kept as removed\\<stamp>-<k>-replaced-outfit_3.txt");
    int left=0;for(auto& e:fs::directory_iterator(d))left+=e.path().extension()==".new";
    check(left==0,"replace: no temp file left");
    // 2) a stale fingerprint (the file changed since it was listed): nothing written, nothing kept
    fs::path kept2;
    check(s.replaceAt(3,fpA,A,kept2)==olib::Made::Exists&&kept2.empty(),"stale: refused (Exists), nothing kept");
    check(slurp(d/"outfit_3.txt")==B,"stale: the place keeps its bytes");
    // 3) bad bytes, place 0, a missing file
    check(s.replaceAt(3,olib::fingerprint(B),"not an outfit\n",kept2)==olib::Made::Bad,"bad bytes: refused");
    check(slurp(d/"outfit_3.txt")==B,"bad bytes: the place keeps its bytes");
    check(s.replaceAt(0,1,B,kept2)==olib::Made::Bad,"place 0: refused");
    check(s.replaceAt(7,olib::fingerprint(B),A,kept2)==olib::Made::Exists&&!fs::exists(d/"outfit_7.txt"),"missing: refused, nothing made");
    // 4) a retired number (removed this session) is never written again
    fs::path moved;
    check(s.remove(3,olib::fingerprint(B),moved)==olib::Gone::Ok,"remove: Ok");
    put(d/"outfit_3.txt",A);  // someone else's file appears there
    check(s.replaceAt(3,fpA,B,kept2)==olib::Made::Bad&&slurp(d/"outfit_3.txt")==A,"retired: refused, their file stays");
    int removed=0;for([[maybe_unused]] auto& e:fs::directory_iterator(d/"removed"))++removed;
    check(removed==2,"removed\\ holds the replaced copy and the removed file");
    printf("%s outfit replace (%d failed)\n",fail?"FAIL":"PASS",fail);
    return fail?1:0;
}
'''

with tempfile.TemporaryDirectory() as tmp:
    t = Path(tmp)
    (t / 'main.cpp').write_text(prog)
    exe = t / 'replace'
    subprocess.run(['clang++', '-std=c++20', '-O1', '-Wall', '-Werror', '-fsanitize=address,undefined', '-I', str(src), str(t / 'main.cpp'), '-o', str(exe)], check=True)
    data = t / 'saved'
    data.mkdir()
    r = subprocess.run([str(exe), str(data)], capture_output=True, text=True)
    print(r.stdout, end='')
    if r.returncode:
        raise SystemExit(r.stderr or 'outfit replace failed')

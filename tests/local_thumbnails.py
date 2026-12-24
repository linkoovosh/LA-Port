"""Replay local artwork browsing and misses using the actual renderer cache."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

shop=(Path(__file__).resolve().parents[1]/'source/src/shopui.inc').read_text()
def part(start,stop):
    a=shop.index(start)
    return shop[a:shop.index(stop,a)]

code=r'''
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cwchar>
#include <string>
#include <unordered_map>
using ULONGLONG=uint64_t;
constexpr int MAX_PATH=260;
unsigned reads=0,decoded=0,released=0;
uint64_t now=1;
struct ID2D1RenderTarget {};
struct ID2D1Bitmap { void Release(){++released;delete this;} };
template<class T> void su_rel(T*& p){if(p)p->Release();p=nullptr;}
uint64_t GetTickCount64(){return now;}
constexpr int INVALID_FILE_ATTRIBUTES=-1;
bool present=true;
int GetFileAttributesW(const wchar_t*){++reads;return present?0:-1;}
''' + part('std::wstring g_su_thumb_dir;', 'int g_su_tbody =') + part(
    'std::unordered_map<uint64_t, SuThumb> g_stock_thumbs;', 'ID2D1Bitmap* su_decode(') + r'''
bool valid=true;
ID2D1Bitmap* su_decode(ID2D1RenderTarget*,SuThumb& t,const wchar_t*,void*,unsigned){
    if(!valid)return nullptr;
    ++decoded;++g_su_thumbs_have;return t.bm=new ID2D1Bitmap{};
}
''' + part('ID2D1Bitmap* su_thumb(', 'ID2D1Bitmap* su_stock_thumb(') + r'''
int main(){
    ID2D1RenderTarget rt;
    g_su_thumb_dir=L"fixture/";
    auto get=[&](unsigned i,int body=0){return su_thumb(&rt,i,body);};
    auto* hot=get(1);
    for(unsigned i=2;i<=2554;++i){
        assert(get(i)&&hot==get(1));
        assert(decoded-released==g_su_thumbs.size()&&decoded-released<=96);
    }
    assert(decoded==2554&&released==2458&&get(1,2)!=hot);
    present=false;
    for(unsigned i=1;i<=5000;++i)assert(!get(i,3));
    assert(g_su_missing.size()==4096 && g_su_thumbs.size()==96 && get(1)==hot);
    unsigned before=reads;
    assert(!get(5000,3)&&reads==before);
    now+=10000;present=true;valid=false;
    assert(!get(5000,3)&&reads==before+1);
    valid=true;assert(!get(5000,3));
    su_thumbs_gen(1);assert(get(5000,3));
    assert(!get(0)&&g_su_thumbs_have==96);
    su_thumbs_free();su_thumbs_free();
    assert(g_su_missing.empty()&&g_su_thumbs.empty()&&decoded==released&&!g_su_thumbs_have);
    puts("PASS local cache, 2554 images, 5000 misses, expiry, corrupt file, refresh, body isolation and balanced release");
}
'''
with TemporaryDirectory() as tmp:
    exe=Path(tmp)/'thumbnails'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-x','c++','-','-o',str(exe)],input=code.encode(),check=True)
    subprocess.run([str(exe)],check=True)

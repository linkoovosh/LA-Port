"""A runner may put its own lock in the place of the game's, another mod a plain hook (#129). Exactly these two forms are accepted, nothing near them."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1]/'source/src'
plugin = (src/'plugin.cpp').read_text()

def part(first, after):
    i = plugin.index(first)
    return plugin[i:plugin.index(after,i)]

code = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
''' + part('struct Site {','const Site S_OUTFIT_REQUEST') + part('constexpr uint32_t IMAGE_SIZE_1021','\n') + r'''
using DWORD=unsigned;
enum {MEM_COMMIT=0x1000,PAGE_GUARD=0x100,PAGE_NOACCESS=1,PAGE_READONLY=2,PAGE_EXECUTE=0x10,PAGE_EXECUTE_READ=0x20,
      PAGE_EXECUTE_READWRITE=0x40,PAGE_EXECUTE_WRITECOPY=0x80};
struct MEMORY_BASIC_INFORMATION { const void* BaseAddress; const void* AllocationBase; size_t RegionSize; DWORD State,Protect; };
constexpr uintptr_t image=0x7ff700000000ull, runner=image-0x20000;   // the runner's own code lies near the game's image
constexpr uintptr_t hooks=image-0x230000;                            // ... and a hook library keeps its jumps near it too
uintptr_t g_base=image;
DWORD runner_protect=PAGE_EXECUTE_READ;
bool VirtualQuery(const void* p,MEMORY_BASIC_INFORMATION* out,size_t) {
    const uintptr_t a=uintptr_t(p);
    if(a>=runner && a<runner+0x1000){*out={(void*)runner,(void*)runner,0x1000,MEM_COMMIT,runner_protect};return true;}
    if(a>=hooks && a<hooks+0x1000){*out={(void*)hooks,(void*)hooks,0x1000,MEM_COMMIT,runner_protect};return true;}
    if(a>=image && a<image+IMAGE_SIZE_1021){*out={(void*)image,(void*)image,IMAGE_SIZE_1021,MEM_COMMIT,PAGE_EXECUTE_READ};return true;}
    return false;
}
std::vector<uint8_t> lock_now=S_LOCK_ENTER.bytes, leave_now=S_LOCK_LEAVE.bytes;
bool safe_read(uintptr_t a,void* out,size_t n){
    const auto& b=a==image+S_LOCK_ENTER.rva ? lock_now : a==image+S_LOCK_LEAVE.rva ? leave_now : S_OUTFIT_LOOKUP.bytes;
    assert(n==b.size());
    memcpy(out,b.data(),n);
    return true;
}
''' + part('enum class PoolResult','// Capture only the first failure') + r'''
std::vector<uint8_t> jump(const std::vector<uint8_t>& own,uint32_t rva,uintptr_t to){
    auto b=own;
    const int32_t distance=int32_t(int64_t(to)-int64_t(image+rva+5));
    b[0]=0xE9;
    memcpy(b.data()+1,&distance,4);
    for(int i=5;i<12;++i)b[i]=0xCC;
    return b;
}
int main(){
    const auto own=S_LOCK_ENTER.bytes;
    assert(site_ok(S_LOCK_ENTER) && site_ok(S_LOCK_LEAVE) && site_ok(S_OUTFIT_LOOKUP));
    // as Larp More Better writes it: e9 distance, seven cc, then the game's own bytes 12 to 15
    const auto theirs=jump(own,S_LOCK_ENTER.rva,runner+0x40);
    lock_now=theirs;
    assert(site_ok(S_LOCK_ENTER));
    for(int p:{PAGE_EXECUTE,PAGE_EXECUTE_READWRITE,PAGE_EXECUTE_WRITECOPY}){runner_protect=p;assert(site_ok(S_LOCK_ENTER));}
    // the jump has to end in code
    for(int p:{int(PAGE_READONLY),int(PAGE_NOACCESS),PAGE_EXECUTE_READ|PAGE_GUARD}){runner_protect=p;assert(!site_ok(S_LOCK_ENTER));}
    runner_protect=PAGE_EXECUTE_READ;
    lock_now=jump(own,S_LOCK_ENTER.rva,runner+0x100000);          // nothing is mapped there
    assert(!site_ok(S_LOCK_ENTER));
    // ... and outside the game's image: a jump within the game is a different function, not a lock of the runner's
    for(uintptr_t to:{image,image+0x100000,image+IMAGE_SIZE_1021-1}){lock_now=jump(own,S_LOCK_ENTER.rva,to);assert(!site_ok(S_LOCK_ENTER));}
    // any other change of any byte refuses
    for(size_t i=5;i<own.size();++i){
        lock_now=theirs;
        lock_now[i]^=0x10;
        assert(!site_ok(S_LOCK_ENTER));
    }
    lock_now=theirs;lock_now[0]=0xE8;assert(!site_ok(S_LOCK_ENTER));
    // An ordinary hook on it (#129): the jump's five bytes are the first three instructions, the rest is the game's own.
    const auto hook=[&](uintptr_t to){auto b=own;memcpy(b.data(),jump(own,S_LOCK_ENTER.rva,to).data(),5);return b;};
    const auto hooked=hook(runner+0x40);
    lock_now=hooked;
    assert(site_ok(S_LOCK_ENTER) && site_ok(S_LOCK_LEAVE) && site_ok(S_OUTFIT_LOOKUP));
    // the sixteen bytes of the player's log, as they are
    const std::vector<uint8_t> logged{0xe9,0x4b,0xb5,0xdc,0xff,0x57,0x55,0x53,0x48,0x83,0xec,0x28,0x8b,0x69,0x1c,0x48};
    assert(logged==hook(image-0x22ff70));
    lock_now=logged;
    for(int p:{PAGE_EXECUTE,PAGE_EXECUTE_READ,PAGE_EXECUTE_READWRITE,PAGE_EXECUTE_WRITECOPY}){runner_protect=p;assert(site_ok(S_LOCK_ENTER));}
    for(int p:{int(PAGE_READONLY),int(PAGE_NOACCESS),PAGE_EXECUTE_READ|PAGE_GUARD}){runner_protect=p;assert(!site_ok(S_LOCK_ENTER));}
    runner_protect=PAGE_EXECUTE_READ;
    // the same limits: code outside the game's image, and no other byte changed
    for(uintptr_t to:{image,image+0x100000,image+IMAGE_SIZE_1021-1,runner+0x100000}){lock_now=hook(to);assert(!site_ok(S_LOCK_ENTER));}
    for(size_t i=5;i<own.size();++i)for(int bit:{1,0x10,0x80}){lock_now=hooked;lock_now[i]^=bit;assert(!site_ok(S_LOCK_ENTER));}
    for(int first:{0xE8,0xEB,0x41,0xFF}){lock_now=hooked;lock_now[0]=uint8_t(first);assert(!site_ok(S_LOCK_ENTER));}
    for(int filled=6;filled<=16;++filled){                       // the fill of the runner's form ends at twelve bytes and nowhere else
        lock_now=hooked;
        for(int i=5;i<filled;++i)lock_now[i]=0xCC;
        assert(site_ok(S_LOCK_ENTER)==(filled==12));
    }
    lock_now=own;
    leave_now=S_LOCK_LEAVE.bytes;memcpy(leave_now.data(),jump(leave_now,S_LOCK_LEAVE.rva,runner+0x40).data(),5);
    assert(!site_ok(S_LOCK_LEAVE));                              // lock-leave gets no such rule
    leave_now=S_LOCK_LEAVE.bytes;
    for(size_t i=0;i<own.size();++i){lock_now=own;lock_now[i]^=1;assert(!site_ok(S_LOCK_ENTER));}
    // and no other function may look like that
    lock_now=own;
    const auto own_leave=leave_now;
    leave_now=jump(own_leave,S_LOCK_LEAVE.rva,runner+0x40);
    assert(!site_ok(S_LOCK_LEAVE));

    // Another mod's function in front of lock-leave (#127): e9 distance, one cc, then the game's own bytes 6 to 15.
    // Refused as in 0.42.0 unless modmee.ini asks for it; then in this one form only.
    const auto front=[&](uintptr_t to){auto b=jump(own_leave,S_LOCK_LEAVE.rva,to);for(size_t i=6;i<b.size();++i)b[i]=own_leave[i];return b;};
    const auto fronted=front(runner+0x80);
    leave_now=fronted;
    assert(!g_leave_front && !site_ok(S_LOCK_LEAVE));
    g_leave_front=true;
    assert(site_ok(S_LOCK_LEAVE) && site_ok(S_LOCK_ENTER) && site_ok(S_OUTFIT_LOOKUP));
    for(int p:{int(PAGE_READONLY),int(PAGE_NOACCESS),PAGE_EXECUTE_READ|PAGE_GUARD}){runner_protect=p;assert(!site_ok(S_LOCK_LEAVE));}
    runner_protect=PAGE_EXECUTE_READ;
    for(uintptr_t to:{image,image+0x100000,image+IMAGE_SIZE_1021-1,runner+0x100000}){leave_now=front(to);assert(!site_ok(S_LOCK_LEAVE));}
    for(size_t i=5;i<own_leave.size();++i){leave_now=fronted;leave_now[i]^=0x10;assert(!site_ok(S_LOCK_LEAVE));}
    leave_now=fronted;leave_now[0]=0xE8;assert(!site_ok(S_LOCK_LEAVE));
    leave_now=fronted;leave_now[5]=own_leave[5];assert(!site_ok(S_LOCK_LEAVE));   // five bytes only
    leave_now=jump(own_leave,S_LOCK_LEAVE.rva,runner+0x40);assert(!site_ok(S_LOCK_LEAVE));   // twelve bytes: lock-enter's form
    leave_now=own_leave;assert(site_ok(S_LOCK_LEAVE));
    // the switch is for lock-leave alone
    lock_now=own;memcpy(lock_now.data(),jump(own,S_LOCK_ENTER.rva,runner+0x80).data(),6);
    assert(!site_ok(S_LOCK_ENTER));
    lock_now=theirs;assert(site_ok(S_LOCK_ENTER));
    puts("PASS the runner's own lock and a plain hook on lock-enter in their exact forms, another mod's function in front of lock-leave only when asked for; every other change refuses");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'lock'
    subprocess.run(['clang++','-std=c++20','-O1','-Wall','-Werror','-Wno-int-to-pointer-cast','-fsanitize=address,undefined','-x','c++','-','-o',exe],
                   input=code,text=True,check=True)
    subprocess.run([exe],check=True)
# The iris pool and an imported character's pool ask the same question the same way: one check, no second copy of the bytes.
iris,imported=((src/name).read_text() for name in ('iris_live.inc','characters/pool.inc'))
assert 'site_ok(S_LOCK_ENTER)' in iris
assert 'bool abi() { return iris_live::pool::abi(); }' in imported and '0x41,' not in imported
for text in (iris,imported):
    assert '0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x28' not in text \
        and '0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x28' not in text
print('PASS one check of the lock for the editor, the irises and imported characters')

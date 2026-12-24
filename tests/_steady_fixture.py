"""Shared by tests/steady_*.py: stand-ins for Windows' fault handling, and one way to build and run a small program.

The programs must also build on the sources of 0.42.2 (14afb44), which have no core/steady.hpp: there they show what went
wrong. That is why every use of the new files is behind `new`."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

root = Path(__file__).resolve().parents[1]
src = root / "source" / "src"
new = (src / "steady.inc").exists()


def cut(text, start, stop, after=0):
    a = text.index(start, after)
    return text[a:text.index(stop, a + 1)]


# A real fault: the program reads or writes memory that is not there. Linux says so with a signal; the handler fills in what
# Windows would hand over and throws it, so that everything on the way out is taken down as with /EHa on Windows.
faults = r"""
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <ucontext.h>
#include <utility>
#include <vector>
#undef __try                                // the library's own word for it: every header above is read by now
#define MODMEE_FAULT_TEST
struct EXCEPTION_RECORD{uint32_t ExceptionCode=0;void* ExceptionAddress=nullptr;uint32_t NumberParameters=0;uintptr_t ExceptionInformation[15]={};};
struct EXCEPTION_POINTERS{EXCEPTION_RECORD* ExceptionRecord;};
struct Seh{EXCEPTION_RECORD r;};            // not a std::exception: a catch for C++ errors lets it through, as on Windows
enum{EXCEPTION_CONTINUE_SEARCH=0,EXCEPTION_EXECUTE_HANDLER=1};
// __try { a } __except (filter) { b }: a runs, and when a fault comes out of it that the filter wants, b.
struct SehRun{
    bool begun=false,hit=false,done=false;EXCEPTION_RECORD r;
    bool go(){if(!begun)return begun=true;if(hit&&!done)return done=true;return false;}
};
#define __try for(SehRun seh_c;seh_c.go();) if(!seh_c.hit) try
#define __except(filter) catch(Seh& seh_){seh_c.hit=true;seh_c.r=seh_.r;EXCEPTION_POINTERS seh_p{&seh_c.r};(void)seh_p;if((filter)!=EXCEPTION_EXECUTE_HANDLER)throw;}else
#define GetExceptionInformation() (&seh_p)
inline void seh_signal(int,siginfo_t* i,void* u){
    const auto& regs=static_cast<ucontext_t*>(u)->uc_mcontext.gregs;
    Seh s;s.r.ExceptionCode=0xC0000005u;s.r.ExceptionAddress=reinterpret_cast<void*>(regs[REG_RIP]);s.r.NumberParameters=2;
    s.r.ExceptionInformation[0]=regs[REG_ERR]&2?1:0;s.r.ExceptionInformation[1]=reinterpret_cast<uintptr_t>(i->si_addr);
    throw s;
}
inline void seh_on(){struct sigaction a{};a.sa_sigaction=seh_signal;a.sa_flags=SA_SIGINFO|SA_NODEFER;sigaction(SIGSEGV,&a,nullptr);sigaction(SIGBUS,&a,nullptr);}
__attribute__((noinline)) void read_gone(uintptr_t at){(void)*reinterpret_cast<volatile int*>(at);}
__attribute__((noinline)) void write_gone(uintptr_t at){*reinterpret_cast<volatile int*>(at)=1;}
// through pointers nobody can see through: the compiler must believe that the call can throw
void (*volatile bad_read)(uintptr_t)=read_gone;
void (*volatile bad_write)(uintptr_t)=write_gone;
[[noreturn]] inline void raise_code(uint32_t code){Seh s;s.r.ExceptionCode=code;throw s;}
"""


def run(programs, flags=()):
    """programs: name -> source, or (source, [arguments of the first run, of the second ...]). Built with the sanitizers."""
    programs = {n: p if isinstance(p, tuple) else (p, [()]) for n, p in programs.items()}
    with TemporaryDirectory() as tmp:
        t = Path(tmp)
        for name, (code, _) in programs.items():
            (t / (name + ".cpp")).write_text(code)
        built = [subprocess.Popen(["clang++", "-std=c++20", "-O1", "-g1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wall", "-Wextra", "-Wno-unused-function",
                                   "-Wno-unused-parameter", "-Wno-unused-variable", "-Wno-missing-field-initializers", "-Wno-format-security", "-Wno-return-type", "-Wno-dangling-else",
                                   *flags, "-I", str(src), str(t / (name + ".cpp")), "-o", str(t / name), "-pthread"]) for name in programs]
        bad = [n for n, p in zip(programs, built) if p.wait()]
        assert not bad, "does not build: " + ", ".join(bad)
        failed = [" ".join([name, *args]) for name, (_, runs) in programs.items() for args in runs if subprocess.run([str(t / name), *args]).returncode]
        assert not failed, "failed: " + ", ".join(failed)

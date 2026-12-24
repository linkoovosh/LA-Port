"""Run explicitly from a Windows console. The supervisor never imports the renderer."""
import argparse
import ctypes as C
import os
from pathlib import Path
import re
import subprocess as sp
import sys
import time

HERE = Path(__file__).resolve().parent
GAME = re.compile(r'larp|vodka|americaslauncher|game[_-]?scarlett|gta[ _-]?(6|vi)|'
                  r'grand[ _-]?theft[ _-]?auto|xenia|^vise(?:[_.-]|$)|^ahoy|^vicecity', re.I)


def processes():
    # Process names only. Incomplete enumeration, including mid-snapshot errors, stops us.
    from ctypes import wintypes as W
    class Entry(C.Structure):
        _fields_ = [('size', W.DWORD), ('usage', W.DWORD), ('pid', W.DWORD),
                    ('heap', C.c_size_t), ('module', W.DWORD), ('threads', W.DWORD),
                    ('parent', W.DWORD), ('priority', W.LONG), ('flags', W.DWORD),
                    ('name', W.WCHAR * 260)]
    k = C.WinDLL('kernel32', use_last_error=True)
    k.CreateToolhelp32Snapshot.restype = W.HANDLE
    snap = k.CreateToolhelp32Snapshot(2, 0)
    if snap in (None, C.c_void_p(-1).value):
        raise C.WinError(C.get_last_error())
    h = W.HANDLE(snap)
    try:
        entry = Entry()
        entry.size = C.sizeof(entry)
        if not k.Process32FirstW(h, C.byref(entry)):
            raise C.WinError(C.get_last_error())
        names = []
        while True:
            names.append(entry.name)
            if not k.Process32NextW(h, C.byref(entry)):
                if C.get_last_error() != 18:  # ERROR_NO_MORE_FILES
                    raise C.WinError(C.get_last_error())
                return names
    finally:
        k.CloseHandle(h)


class Job:
    """An unnamed, non-inheritable job. Closing its sole handle stops only this tree."""
    def __init__(self):
        from ctypes import wintypes as W
        if C.sizeof(C.c_void_p) != 8:
            raise RuntimeError('Use 64-bit Python')
        self.k = k = C.WinDLL('kernel32', use_last_error=True)
        k.CreateJobObjectW.restype = W.HANDLE
        self.handle = W.HANDLE(k.CreateJobObjectW(None, None))
        if not self.handle.value:
            raise C.WinError(C.get_last_error())
        # x64 JOBOBJECT_EXTENDED_LIMIT_INFORMATION, BasicLimitInformation.LimitFlags
        info = C.create_string_buffer(144)
        C.c_uint32.from_buffer(info, 16).value = 0x2000  # KILL_ON_JOB_CLOSE
        if not k.SetInformationJobObject(self.handle, 9, info, C.sizeof(info)):
            error = C.WinError(C.get_last_error())
            self.close()
            raise error

    def attach(self, child):
        if not self.k.AssignProcessToJobObject(self.handle, C.c_void_p(int(child._handle))):
            raise C.WinError(C.get_last_error())

    def close(self):
        self.k.CloseHandle(self.handle)


def check(snapshot, extra):
    names = snapshot()
    if not names or not all(names):
        raise RuntimeError('Cannot establish process state')
    for name in names:
        if GAME.search(name) or name.lower().removesuffix('.exe') in extra:
            raise RuntimeError('Game or runner detected. Paused. Run again after closing it.')


def supervise(command, extra, snapshot=processes, job_factory=Job, **kwargs):
    check(snapshot, extra)
    job = job_factory()
    child = None
    try:
        child = sp.Popen(command, stdin=sp.PIPE, **kwargs)
        job.attach(child)
        check(snapshot, extra)
        # No worker imports, file access or grandchildren before containment and recheck.
        child.stdin.write(b'go\n')
        child.stdin.close()
        last = start = time.monotonic()
        while child.poll() is None:
            check(snapshot, extra)
            now = time.monotonic()
            if now - last >= 30:
                print(f'Working, {now-start:.0f}s elapsed. Ctrl+C to pause.', flush=True)
                last = now
            time.sleep(.25)
        return child.returncode
    finally:
        job.close()
        if child:
            if not child.stdin.closed:
                child.stdin.close()
            child.wait(timeout=10)


def options():
    p = argparse.ArgumentParser(description='Build offline local wardrobe previews. Close the game first.')
    p.add_argument('--game', type=Path, help='1.0.2.1 folder, or set MODMEE_GAME')
    p.add_argument('--source', type=Path, help='Modmee source root, or set MODMEE_SOURCE')
    p.add_argument('--plugins', type=Path, help='publish the verified default cards into an installed Modmee plugins folder')
    p.add_argument('--out', type=Path, help='dedicated private local cache directory')
    p.add_argument('--six-zip', type=Path, default=HERE/'SixNG-v0.49.0-windows-x64.zip')
    p.add_argument('--three', type=Path, default=HERE/'three.module.js')
    p.add_argument('--node', default='node.exe')
    p.add_argument('--browser', type=Path)
    p.add_argument('--body', choices=['female', 'male', 'other', 'both'], default='female')
    p.add_argument('--slots', default='watch', help='ordered comma list or all')
    p.add_argument('--story', action='store_true', help='finish both story bodies after selection')
    p.add_argument('--npc', action='store_true', help='also process selected NPC items')
    p.add_argument('--all', action='store_true', help='complete story then NPCs after selection')
    p.add_argument('--format', choices=['png','webp'], default='png')
    p.add_argument('--strict', action='store_true', help='full archive hash instead of file stamps and samples')
    p.add_argument('--runner', action='append', default=[], help='additional process basename, repeatable')
    return p.parse_args()


if __name__ == '__main__':
    a = options()
    if any(not re.fullmatch(r'[^/\\:]+',n) for n in a.runner):
        sys.exit('Use only executable names for --runner')
    if os.name != 'nt' or sys.version_info < (3,11):
        sys.exit('Requires Windows x64 and Python 3.11+')
    # The isolated child waits for permission before adding the trusted source directory.
    gate = ("import sys; sys.stdin.buffer.readline()==b'go\\n' or sys.exit(4);"
            "sys.path.insert(0,sys.argv.pop(1));from generate import main;main()")
    try:
        sys.exit(supervise([sys.executable, '-I', '-B', '-u', '-c', gate, str(HERE), *sys.argv[1:]],
                           {n.lower().removesuffix('.exe') for n in a.runner},
                           creationflags=sp.BELOW_NORMAL_PRIORITY_CLASS | sp.CREATE_NEW_PROCESS_GROUP))
    except KeyboardInterrupt:
        sys.exit('Paused. Repeat the same command to resume.')
    except Exception as e:
        sys.exit(f'Stopped safely: {e}')

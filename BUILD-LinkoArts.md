# Building LinkoArts' modmee_core.dll

On Windows with Visual Studio 2022 (x64 tools), against the VISE headers at tag v0.8.0 (`sdk/include` and
`core/include` of github.com/letilav0/VISE, MIT). The flags are those of `source/CMakeLists.txt` for the `modmee_core`
target, and `LINKOARTS_LEAN` (no imports, no network):

    call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
    cl /nologo /std:c++20 /O2 /MT /W3 /EHa /utf-8 /bigobj /DLOOK_ONLY /DLINKOARTS_LEAN /D_CRT_SECURE_NO_WARNINGS /DNDEBUG ^
       /I<VISE>\sdk\include /I<VISE>\core\include /Isource\src /LD source\src\plugin.cpp source\src\thumbcap.cpp ^
       /Fe:modmee_core.dll /link /DLL gdi32.lib

Build from a folder whose path has only ASCII letters if `cl` is run from a .cmd file.
The loader, Modmee's own and unchanged, is built from the same source:

    cl /nologo /std:c++20 /O2 /MT /W3 /EHa /utf-8 /bigobj /DLOOK_ONLY /D_CRT_SECURE_NO_WARNINGS /DNDEBUG ^
       /I<VISE>\sdk\include /I<VISE>\core\include /Isource\src /LD source\src\loader.cpp /Fe:modmee.asi /link /DLL

The DLL goes where Modmee's does: `plugins\modmee_core\modmee_core.dll`, the loader to `plugins\modmee.asi`. Nothing else of Modmee's package is needed. `python tools/linkoarts_package.py <folder with both> <zip>` makes the players' package. `plugins\linkoarts_names.ru.tsv` (the Russian
names the player reads) goes into the game's `plugins` folder, beside `modmee.ini`. `python tools/ru/make.py` writes that file again and stops when a
piece, a colour or a slider of the catalogue has no Russian name.

The test of the outside entry's part that needs no game:

    cl /nologo /std:c++20 /W4 /EHsc /utf-8 /Isource\src tests\editor_link.cpp /Fe:editor_link.exe && editor_link.exe

## The table of settings, the probe

    python tools/ru/make.py        the Russian names
    python tools/settings.py       tools/settings.tsv: every setting of Modmee, its place in the window, its line in the look, who sees it
    cl /nologo /std:c++20 /W4 /EHsc /utf-8 /Isource\src tests\own_colours.cpp /Fe:own_colours.exe && own_colours.exe
    cl /nologo /std:c++20 /W4 /EHsc /utf-8 /Isource\src tests\cam_fly.cpp /Fe:cam_fly.exe && cam_fly.exe
    cl /nologo /std:c++20 /W4 /EHsc /utf-8 /Isource\src tests\other_person.cpp /Fe:other_person.exe && other_person.exe
    cl /nologo /std:c++20 /W4 /EHsc /utf-8 /Isource\src tests\look_body.cpp /Fe:look_body.exe && look_body.exe
    cl /nologo /std:c++20 /W4 /EHsc /utf-8 /Isource\src tests\sunny_spot.cpp /Fe:sunny_spot.exe && sunny_spot.exe
    python tests\taken_off.py
    python tests\handed_over.py
    python tests\ready_person.py
    python tests\peer_shape.py

`tools/settings.py check` fails when a slider, a kind of piece or an action of the editor has no place in the window and no
reason for it. The two last columns are what a sweep in the game saw (`tools/settings_seen.json`).

`/DLINKOARTS_PROBE` adds `source/src/probe.inc`: the editor's entry worked from a text file in `plugins`, for tests in the
game without the mod and the window. Never in a build for players.

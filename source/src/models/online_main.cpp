// SPDX-License-Identifier: GPL-3.0-or-later
// modmee_online.exe - Modmee Online: everything of F5 -> Models that talks to Sketchfab or VRoid Hub. F5 starts it for one
// request at a time, in a job object that ends it with the game or on Cancel, and reads its lines:
//   PROGRESS <pct> <text> | M <page, card or picture> | OK <answer> | FAIL <reason>
//   models --provider sf|hub --mode search  --query TEXT --sort N --cursor TEXT --plugins DIR
//   models --provider sf|hub --mode load    --id ID --check TEXT --plugins DIR
//   models --provider sf     --mode login   opens Modmee's Sketchfab window (websession.hpp); only with F5's pipes
//   models --provider sf     --mode session | logout
// It converts nothing and reads no file the player picked: that is modmee_garment.exe, which has no network code.
#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include "garment_studio/gs_util.hpp"

namespace mgs::models { int runWindows(const std::map<std::string, std::string>&); }

int wmain(int argc, wchar_t** argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    std::vector<std::string> v;
    for (int i = 1; i < argc; ++i)
        v.push_back(mgs::u8(std::filesystem::path(argv[i])));
    if (v.size() == 1 && v[0] == "--version") {
        puts("Modmee Online 1 (" MODMEE_VERSION ")");
        return 0;
    }
    if (v.empty() || v[0] != "models") {
        puts("FAIL usage: modmee_online models --provider sf|hub --mode search|load|login|session|logout ...");
        return 2;
    }
    std::map<std::string, std::string> options;
    for (size_t i = 1; i + 1 < v.size(); i += 2) {
        if (v[i].rfind("--", 0) != 0) {
            puts("FAIL bad arguments");
            return 2;
        }
        options[v[i]] = v[i + 1];
    }
    return mgs::models::runWindows(options);
}

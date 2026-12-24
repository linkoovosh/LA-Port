// Where FurrVI's launcher and VicePeds keep their files, and Modmee's own switches for them. Only reading, and only while
// F5's Clothes page asks.
//
// modmee.ini: furrvi_studio=0          Modmee looks at none of it
//             furrvi_looks_file=<path>  another file of saved looks
//             furrvi_workshop=<path>    the folder with FurrVI Studio's Workshop projects (each a full path on one of the PC's drives)
#pragma once
#include "furrvi_looks.hpp"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace furrvi {
// A file up to `most` bytes; one byte more says it is longer.
inline std::string whole(const std::filesystem::path& p, size_t most) {
    std::string s;
    std::ifstream f(p, std::ios::binary);
    char b[16384];
    while (f && s.size() <= most) {
        f.read(b, static_cast<std::streamsize>((std::min)(sizeof b, most + 1 - s.size())));
        s.append(b, static_cast<size_t>(f.gcount()));
    }
    return s;
}
// A path written in UTF-8, or in the PC's own code page when an old editor saved it. Empty when it is neither: Windows'
// library throws at such text.
inline std::filesystem::path utf8(std::string_view s) {
    try {
        return std::filesystem::path(std::u8string(s.begin(), s.end()));
    } catch (const std::exception&) {
    }
    try {
        return std::filesystem::path(std::string(s));
    } catch (const std::exception&) {
        return {};
    }
}
// A full path on one of the PC's own drives (on Linux, where only the tests run: any full path).
inline bool own_drive(std::string_view s) {
#ifdef _WIN32
    return local_path(s);
#else
    return local_path(s) || s.starts_with('/');
#endif
}
inline std::filesystem::path environment(const char* name) {
#ifdef _WIN32
    wchar_t b[1024];
    const DWORD n = GetEnvironmentVariableW(std::wstring(name, name + std::char_traits<char>::length(name)).c_str(), b, 1024);
    return n && n < 1024 ? std::filesystem::path(b) : std::filesystem::path();
#else
    const char* b = std::getenv(name);
    return b ? std::filesystem::path(b) : std::filesystem::path();
#endif
}
// The launcher's folder in the player's profile (empty: no profile folder known).
inline std::filesystem::path config() {
    const auto p = environment("APPDATA");
    return p.empty() ? p : p / "com.furrvi.launcher";
}
// Is there one VicePeds character in the folder? (its first 200 entries)
inline bool any_character(const std::filesystem::path& dir) {
    std::error_code e;
    int seen = 0;
    for (auto it = std::filesystem::directory_iterator(dir, e); !e && it != std::filesystem::directory_iterator() && seen < 200; it.increment(e), ++seen)
        if (const auto x = it->path().extension(); x == ".character" || x == ".CHARACTER") return true;
    return false;
}
struct Files {
    bool on = true;       // furrvi_studio
    bool own = false;     // the looks file is the one named in modmee.ini
    bool saved = false;   // there is a looks file
    bool studio = false;  // something of FurrVI Studio's is there
    bool there = false;   // there is something to show: the Studio's, or VicePeds characters
    std::filesystem::path looks;
    std::filesystem::path workshop;    // the folder with the Workshop projects (empty: not known)
    std::filesystem::path characters;  // the folder with the .character files (empty: there are none)
};
// Asked at most every five seconds; modmee.ini is read again only when it changed. `mod`: the folder modmee.ini is in.
inline const Files& files(const std::filesystem::path& mod, bool now = false) {
    using Clock = std::chrono::steady_clock;
    static Files f;
    static std::string looks, workshop;
    static std::filesystem::path from;
    static std::filesystem::file_time_type changed{};
    static Clock::time_point next{};
    const auto t = Clock::now();
    if (!now && from == mod && t < next) return f;
    next = t + std::chrono::seconds(5);
    std::error_code e;
    const auto at = std::filesystem::last_write_time(mod / "modmee.ini", e);
    bool on = f.on;
    if (now || from != mod || e || at != changed) {
        const auto text = e ? std::string() : whole(mod / "modmee.ini", kMaxBytes);
        changed = e ? std::filesystem::file_time_type{} : at;
        from = mod;
        on = ini(text, "furrvi_studio") != "0";
        looks = ini(text, "furrvi_looks_file");
        workshop = ini(text, "furrvi_workshop");
    }
    f = {};
    f.on = on;
    f.own = !looks.empty();
    if (!f.on) return f;
    const auto dir = config();
    if (f.own) f.looks = own_drive(looks) ? utf8(looks) : std::filesystem::path();
    else if (!dir.empty()) f.looks = dir / "studio" / "looks" / "looks.txt";
    f.saved = !f.looks.empty() && std::filesystem::is_regular_file(f.looks, e);
    // The launcher does not write down where the Workshop is. The project of the body it wears lies in it.
    std::string project = workshop;
    if (project.empty() && !dir.empty()) {
        const auto active = whole(dir / "studio" / "body" / "active.txt", 4096);
        project = trim(std::string_view(active).substr(0, active.find('\n')));
        if (project.starts_with("\xEF\xBB\xBF")) project.erase(0, 3);
        if (own_drive(project)) f.workshop = utf8(project).parent_path();
    } else if (own_drive(project)) f.workshop = utf8(project);
    if (!f.workshop.empty() && !std::filesystem::is_directory(f.workshop, e)) f.workshop.clear();
    f.studio = f.saved || !f.workshop.empty() || (!dir.empty() && std::filesystem::is_directory(dir / "studio", e));
    f.characters = environment("FURRVI_VICEPEDS_DIR");
    if (f.characters.empty()) f.characters = mod / "Custom Characters";
    if (!any_character(f.characters)) f.characters.clear();
    f.there = f.studio || !f.characters.empty();
    return f;
}
}  // namespace furrvi

// A fake VISE written from VISE's docs/native-wardrobe-store.md: the functions, their return codes, their limits, and what a
// load or a reload of the game's tables takes away. For vise_wardrobe.cpp (the steps) and vise_wardrobe_game.cpp (the calls).
#pragma once
#include "vise_wardrobe.hpp"

#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <thread>

static int g_bad = 0;
#define CHECK(x)                                                    \
    do {                                                            \
        if (!(x))                                                   \
            printf("  line %d: %s\n", __LINE__, #x), ++g_bad;       \
    } while (0)
#define SAME(a, b)                                                                                                       \
    do {                                                                                                                 \
        const auto a_ = (a);                                                                                             \
        const auto b_ = (b);                                                                                             \
        if (!(a_ == b_))                                                                                                 \
            printf("  line %d: %s is '%s', not '%s'\n", __LINE__, #a, say(a_).c_str(), say(b_).c_str()), ++g_bad;        \
    } while (0)
static std::string say(const std::string& s) { return s; }
static std::string say(const char* s) { return s; }
static std::string say(double v) { return std::to_string(v); }

constexpr uint32_t BASE = 0x44E21C90u, PLACE_TOP = 0x3F50F104u, PLACE_HAT = 0x9925C067u;
constexpr uint32_t JASON_TEE = 0x1001, JASON_SHIRT = 0x1002, LUCIA_TEE = 0x2001, BOTH_TEE = 0x3001, JASON_CAP = 0x1101, NO_RECORD = 0x1009;

struct Reply {
    vw::Env::Answer a;
    int64_t v;
};

struct Fake : vw::Env {
    // the game
    int played = 1;
    std::map<uint32_t, uint32_t> records{{JASON_TEE, 7}, {JASON_SHIRT, 7}, {LUCIA_TEE, 7}, {BOTH_TEE, 7}, {JASON_CAP, 9}};  // item -> category
    std::map<uint32_t, uint32_t> owned[3];                  // item -> slot
    std::vector<uint32_t> menu[3];                          // the wardrobe's lists
    std::map<uint32_t, uint32_t> place_of{{JASON_TEE, PLACE_TOP}, {JASON_SHIRT, PLACE_TOP}, {LUCIA_TEE, PLACE_TOP}, {BOTH_TEE, PLACE_TOP},
                                          {JASON_CAP, PLACE_HAT}, {NO_RECORD, PLACE_TOP}};
    // VISE
    bool old = false, off = false, ready = true;
    std::map<uint32_t, uint32_t> mod;                       // item -> its template
    std::map<uint32_t, std::string> names;
    size_t limit = 256;
    // the game's clothing list as Modmee fills it
    std::map<uint32_t, uint32_t> pieces;                    // item -> place it takes when added
    std::set<uint32_t> in_list;
    int room = 1000;
    // the test
    std::map<uint64_t, std::deque<Reply>> next;             // answers to give before the normal ones
    std::map<uint64_t, Reply> always;
    std::map<uint64_t, int> calls;
    std::vector<std::string> lines;
    std::vector<uint32_t> took;
    int total = 0, empty_calls = 0;
    std::function<void()> on_call;

    Fake()
    {
        menu[1] = {JASON_TEE, BOTH_TEE, JASON_SHIRT, JASON_CAP, NO_RECORD};
        menu[2] = {BOTH_TEE, LUCIA_TEE};
        owned[1] = {{JASON_SHIRT, 0x51}, {JASON_CAP, 0x52}};
        owned[2] = {{LUCIA_TEE, 0x61}};
    }
    Answer native(uint64_t h, const uint64_t* a, uint32_t n, int64_t& v) override
    {
        ++total, ++calls[h];
        if (on_call)
            on_call();
        if (old)
            return NoSuch;
        if (auto it = next.find(h); n && it != next.end() && !it->second.empty()) {
            const Reply r = it->second.front();
            it->second.pop_front();
            v = r.v;
            return r.a;
        }
        if (auto it = always.find(h); n && it != always.end()) {
            v = it->second.v;
            return it->second.a;
        }
        const auto want = [&](uint32_t k) { return empty_calls += !n, n == k; };
        switch (h) {
        case vw::ITEM_INFO_ADD: {
            if (!want(2))
                return Refused;
            const auto item = uint32_t(a[0]), like = uint32_t(a[1]);
            v = 0;
            if (off || !ready || !item || !like || (!records.count(like) && !mod.count(like)) || (!mod.count(item) && mod.size() >= limit))
                return Ok;
            mod.emplace(item, like);  // a second call keeps the first template
            v = 1;
            return Ok;
        }
        case vw::ITEM_INFO_FIND:  // the game's own table only
            if (!want(1))
                return Refused;
            v = records.count(uint32_t(a[0])) ? 0x7FF612340000 + int64_t(a[0]) : 0;
            return Ok;
        case vw::ITEM_SET_NAME: {
            if (!want(2))
                return Refused;
            const char* w = reinterpret_cast<const char*>(uintptr_t(a[1]));
            const size_t len = w ? strnlen(w, 257) : 0;
            if (!a[0] || !len || len > 255)
                return Refused;
            for (size_t i = 0; i < len; ++i)
                if (static_cast<unsigned char>(w[i]) < 0x20 || w[i] == 0x7F)
                    return Refused;
            v = off || !ready ? -1 : !mod.count(uint32_t(a[0])) ? -3 : 1;
            if (v == 1)
                names[uint32_t(a[0])] = w;
            return Ok;
        }
        case vw::ITEM_SET_ADD_LIKE: {
            if (!want(2))
                return Refused;
            v = off || !ready ? -1 : 0;
            for (int l = 1; l <= 2 && !v; ++l)
                ;
            if (v)
                return Ok;
            for (int l = 1; l <= 2; ++l) {
                auto& m = menu[l];
                const auto it = std::find(m.begin(), m.end(), uint32_t(a[1]));
                if (it != m.end() && std::find(m.begin(), m.end(), uint32_t(a[0])) == m.end())
                    m.insert(it + 1, uint32_t(a[0])), ++v;
            }
            return Ok;
        }
        case vw::WARDROBE_SLOT_OF: {
            if (!want(1))
                return Refused;
            const auto item = uint32_t(a[0]);
            v = 0;
            if (off || !ready)
                return Ok;
            if (auto it = owned[played].find(item); it != owned[played].end())
                v = it->second;
            else if (auto rec = records.find(item); rec != records.end())
                for (const auto& [o, slot] : owned[played])
                    if (records.count(o) && records[o] == rec->second)
                        v = slot;
            return Ok;
        }
        case vw::WARDROBE_GRANT_V: {
            if (!want(4))
                return Refused;
            const auto item = uint32_t(a[0]), slot = uint32_t(a[1]);
            if (off || !ready)
                v = -1;
            else if (!mod.count(item))
                v = -3;
            else if (!slot)
                v = -7;
            else
                v = owned[played].emplace(item, slot).second ? 0 : 1;
            return Ok;
        }
        case vw::WARDROBE_HAS_ITEM:
            if (!want(2))
                return Refused;
            v = owned[played].count(uint32_t(a[1]));
            return Ok;
        }
        return NoSuch;
    }
    int piece(vw::Garment& g, bool& added, std::string& why) override
    {
        const auto it = pieces.find(g.item);
        if (it == pieces.end()) {
            why = "its kit is missing";
            return -1;
        }
        if (!in_list.count(g.item)) {
            if (int(in_list.size()) >= room) {
                why = "the game has no room for more";
                return -2;
            }
            in_list.insert(g.item);
            added = true;
        }
        g.place = it->second, g.state = BASE;
        return 1;
    }
    std::vector<Stand> stand_ins(int lead, uint32_t place) override
    {
        std::vector<Stand> out;
        for (uint32_t h : menu[lead])
            if (place_of.count(h) && place_of[h] == place)
                out.push_back({{h, BASE}, std::find(menu[3 - lead].begin(), menu[3 - lead].end(), h) != menu[3 - lead].end()});
        return out;
    }
    bool in_wardrobe(int lead, uint32_t item) override { return std::find(menu[lead].begin(), menu[lead].end(), item) != menu[lead].end(); }
    void chosen(const vw::Garment& g) override { took.push_back(g.stand.item); }
    void log(const std::string& s) override { lines.push_back(s); }
    int said(const char* s) const
    {
        return int(std::count_if(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(s) != l.npos; }));
    }
    void reload()  // the game reads its tables again: the menu's lists are the game's own
    {
        for (auto& m : menu)
            std::erase_if(m, [&](uint32_t h) { return mod.count(h) > 0; });
    }
};

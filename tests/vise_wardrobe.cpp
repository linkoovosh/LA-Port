// The logic of vise_wardrobe.hpp against a fake VISE (vise_wardrobe_fake.hpp). No game, no real VISE.
#include "vise_wardrobe_fake.hpp"

static vw::Garment garment(uint32_t item, int lead, std::string label)
{
    vw::Garment g;
    g.item = item, g.lead = lead, g.label = std::move(label);
    return g;
}

struct Rig {
    Fake f;
    vw::Keeper k{f};
    double now = 100;
    uint64_t epoch = 1;
    std::vector<vw::Garment> have;
    void add(uint32_t item, int lead, std::string label, uint32_t place = PLACE_TOP)
    {
        f.pieces[item] = place;
        have.insert(have.begin(), garment(item, lead, std::move(label)));
        k.list(have);
    }
    void run(double seconds)  // 20 ticks a second
    {
        for (const double end = now + seconds; now < end; now += 1.0 / 20)
            k.tick(now, f.played, epoch);
    }
    const vw::Garment& of(uint32_t item) const
    {
        static const vw::Garment none;
        for (const auto& g : k.garments())
            if (g.item == item)
                return g;
        return none;
    }
};

// ---- names ----

static void names()
{
    using vw::clean_name;
    SAME(clean_name("Summer dress"), "Summer dress");
    SAME(clean_name("  Robe  d'été \t n\u00ba 1 \n"), "Robe d'été nº 1");
    SAME(clean_name("ドレス 👗 赤"), "ドレス 👗 赤");
    SAME(clean_name("~r~Red~s~ <b>top</b>"), "-r-Red-s- (b)top(/b)");
    SAME(clean_name(""), "Imported clothes");
    SAME(clean_name(" \x01\x7f\x1f "), "Imported clothes");
    SAME(clean_name(std::string("a\0b", 3)), "a b");
    SAME(clean_name("a\xC2\xA0" "b\xC2\x85" "c"), "a b c");  // a hard space, a C1 control character
    SAME(clean_name("bad \xFF\xFE\xC0\xAF\xE2\x82 end"), "bad end");
    SAME(clean_name("\xED\xA0\x80x\xF4\x90\x80\x80y\xF0\x80\x80\x80z\xE0\x80\x80"), "xyz");  // half characters, too large, overlong
    SAME(clean_name("cut \xF0\x9F\x91"), "cut");
    const std::string long_a(400, 'a');
    SAME(clean_name(long_a), std::string(255, 'a'));
    std::string dress;
    for (int i = 0; i < 100; ++i)
        dress += "é👗";  // 6 bytes
    SAME(clean_name(dress).size(), size_t(254));  // 42 times 6 and one é: the next character would not fit
    SAME(clean_name(std::string(255, 'x') + " y"), std::string(255, 'x'));
    SAME(clean_name(std::string(254, 'x') + " y"), std::string(254, 'x'));  // never a space at the end
    SAME(clean_name(std::string(253, 'x') + " y"), std::string(253, 'x') + " y");
    for (uint32_t seed = 1; seed < 4000; ++seed) {  // anything goes in, only words VISE takes come out
        std::string s;
        uint32_t x = seed * 2654435761u;
        for (uint32_t n = seed % 300; n--;)
            x = x * 1664525 + 1013904223, s += char(x >> 24);
        const std::string c = clean_name(s);
        CHECK(!c.empty() && c.size() <= 255 && clean_name(c) == c && c.front() != ' ' && c.back() != ' ');
        CHECK(std::none_of(c.begin(), c.end(), [](char b) { return static_cast<unsigned char>(b) < 0x20 || b == 0x7F || b == '~' || b == '<' || b == '>'; }));
    }
}

// ---- the way of a garment into the wardrobe ----

static void normal()
{
    Rig r;
    CHECK(r.k.offered());
    SAME(r.f.empty_calls, 4);
    CHECK(r.f.mod.empty() && r.f.names.empty() && r.f.owned[1].size() == 2);
    r.add(0xA1, 1, "Blue shirt");
    r.add(0xA2, 1, "Cap ~ red", PLACE_HAT);
    r.add(0xB1, 2, "Robe d'été");
    r.run(5);
    SAME(r.f.total, 4);  // off: nothing but the four probes
    r.k.on(true);
    r.run(20);
    CHECK(r.k.settled());
    SAME(r.k.count(1, vw::Garment::Done), 2);
    SAME(r.k.count(2, vw::Garment::Done), 0);
    // the shirt Jason owns is the stand-in, not the one that Lucia has too, nor the first in the list
    SAME(r.f.mod[0xA1], uint32_t(JASON_SHIRT));
    SAME(r.f.mod[0xA2], uint32_t(JASON_CAP));
    SAME(r.f.names[0xA1], "Blue shirt");
    SAME(r.f.names[0xA2], "Cap - red");
    SAME(r.f.owned[1][0xA1], 0x51u);
    SAME(r.f.owned[1][0xA2], 0x52u);
    const auto& m = r.f.menu[1];
    const auto at = std::find(m.begin(), m.end(), 0xA1u);
    CHECK(at != m.end() && at != m.begin() && at[-1] == JASON_SHIRT);
    // Lucia's garment is nowhere yet, and Jason's are not in Lucia's menu
    CHECK(!r.f.mod.count(0xB1) && !r.f.owned[1].count(0xB1) && r.f.menu[2].size() == 2);
    SAME(r.f.said("listed 'Blue shirt' (000000a1) for Jason like 00001002, slot 00000051, added"), 1);
    SAME(r.f.said("2 of 2 garment(s) of Jason are in the game's wardrobe"), 1);
    SAME(r.k.status(1), "2 of 2 garments in Jason's wardrobe.");
    SAME(r.k.status(2), "0 of 1 garment in Lucia's wardrobe.");
    // then Lucia is played
    r.f.played = 2;
    r.run(20);
    CHECK(r.k.settled());
    SAME(r.f.mod[0xB1], uint32_t(LUCIA_TEE));
    SAME(r.f.names[0xB1], "Robe d'été");
    CHECK(r.f.owned[2].count(0xB1) && !r.f.owned[1].count(0xB1) && !r.f.owned[2].count(0xA1));
    CHECK(std::find(r.f.menu[1].begin(), r.f.menu[1].end(), 0xB1u) == r.f.menu[1].end());
    SAME(r.k.status(2), "1 of 1 garment in Lucia's wardrobe.");
    // and Jason again: everything is there, nothing is added twice
    const size_t rows = r.f.menu[1].size(), own = r.f.owned[1].size();
    r.f.played = 1;
    r.run(20);
    CHECK(r.k.settled() && r.f.menu[1].size() == rows && r.f.owned[1].size() == own);
    SAME(r.f.said("owned already"), 0);  // (their lines are in the log already)
    const int calls = r.f.total;
    r.run(3600);
    SAME(r.f.total, calls);  // settled: not one call in an hour
    CHECK(r.f.lines.size() < 12);
    // the next start of the game: the save has the item, the row is built again around it
    Rig next;
    next.add(0xA1, 1, "Blue shirt");
    next.f.owned[1][0xA1] = 0x51;
    next.k.on(true);
    next.run(20);
    SAME(next.f.said("listed 'Blue shirt' (000000a1) for Jason like 00001002, slot 00000051, owned already"), 1);
    SAME(next.f.names[0xA1], "Blue shirt");
}

// the best stand-in there is, in each case
static void stand_ins()
{
    const auto like = [](std::vector<uint32_t> menu1, std::vector<uint32_t> menu2, std::map<uint32_t, uint32_t> owned) {
        Rig r;
        r.f.menu[1] = std::move(menu1), r.f.menu[2] = std::move(menu2), r.f.owned[1] = std::move(owned);
        r.add(0xA1, 1, "x");
        r.k.on(true);
        r.run(400);
        CHECK(r.k.settled());
        return r.f.mod.count(0xA1) ? r.f.mod[0xA1] : 0u;
    };
    SAME(like({JASON_TEE, JASON_SHIRT}, {}, {{JASON_SHIRT, 5}}), uint32_t(JASON_SHIRT));           // owned
    SAME(like({JASON_TEE, JASON_SHIRT}, {}, {{0x77, 5}, {BOTH_TEE, 6}}), uint32_t(JASON_TEE));     // not owned: the slot of its category
    SAME(like({BOTH_TEE, JASON_TEE}, {BOTH_TEE}, {{BOTH_TEE, 5}}), uint32_t(JASON_TEE));           // only Jason's before one of both
    SAME(like({BOTH_TEE}, {BOTH_TEE}, {{BOTH_TEE, 5}}), uint32_t(BOTH_TEE));                       // nothing else there
    SAME(like({NO_RECORD, JASON_TEE}, {}, {{NO_RECORD, 4}, {JASON_TEE, 5}}), uint32_t(JASON_TEE));  // without a record it cannot be copied
    SAME(like({JASON_CAP}, {}, {{JASON_CAP, 5}}), 0u);                                             // another place on the body
    SAME(like({JASON_TEE}, {}, {}), 0u);                                                           // no slot of that kind known
    SAME(like({}, {}, {}), 0u);
}

struct Case {
    const char* what;
    uint64_t fn;
    Reply reply;
    enum End { In, Out, Fault, NoVise } always, twice;  // the end when it always answers that, and when only the first two times
};

// Every answer of every function, once for good and once for the first two calls only. Whatever happens, the calls come to an end.
static void answers()
{
    using vw::Env;
    using C = Case;
    const Case cases[] = {
        {"add: not ready", vw::ITEM_INFO_ADD, {Env::Ok, 0}, C::Out, C::In},
        {"add: error", vw::ITEM_INFO_ADD, {Env::Refused, 0}, C::Out, C::In},
        {"add: missing", vw::ITEM_INFO_ADD, {Env::NoSuch, 0}, C::NoVise, C::NoVise},
        {"find: none", vw::ITEM_INFO_FIND, {Env::Ok, 0}, C::Out, C::In},
        {"find: missing", vw::ITEM_INFO_FIND, {Env::NoSuch, 0}, C::In, C::In},
        {"find: error", vw::ITEM_INFO_FIND, {Env::Refused, 0}, C::In, C::In},
        {"slot: none", vw::WARDROBE_SLOT_OF, {Env::Ok, 0}, C::Out, C::In},
        {"slot: error", vw::WARDROBE_SLOT_OF, {Env::Refused, 5}, C::Out, C::In},
        {"slot: missing", vw::WARDROBE_SLOT_OF, {Env::NoSuch, 0}, C::NoVise, C::NoVise},
        {"has: no", vw::WARDROBE_HAS_ITEM, {Env::Ok, 0}, C::In, C::In},
        {"has: missing", vw::WARDROBE_HAS_ITEM, {Env::NoSuch, 1}, C::In, C::In},
        {"name: done", vw::ITEM_SET_NAME, {Env::Ok, 1}, C::In, C::In},
        {"name: the game's words", vw::ITEM_SET_NAME, {Env::Ok, 2}, C::In, C::In},
        {"name: not ready", vw::ITEM_SET_NAME, {Env::Ok, -1}, C::Out, C::In},
        {"name: fault", vw::ITEM_SET_NAME, {Env::Ok, -2}, C::Fault, C::Fault},
        {"name: not added", vw::ITEM_SET_NAME, {Env::Ok, -3}, C::In, C::In},
        {"name: text refused", vw::ITEM_SET_NAME, {Env::Ok, -4}, C::In, C::In},
        {"name: not published", vw::ITEM_SET_NAME, {Env::Ok, -5}, C::In, C::In},
        {"name: off", vw::ITEM_SET_NAME, {Env::Ok, -6}, C::In, C::In},
        {"name: bad words", vw::ITEM_SET_NAME, {Env::Refused, 0}, C::In, C::In},
        {"name: missing", vw::ITEM_SET_NAME, {Env::NoSuch, 0}, C::In, C::In},
        {"list: in one", vw::ITEM_SET_ADD_LIKE, {Env::Ok, 1}, C::In, C::In},
        {"list: in none", vw::ITEM_SET_ADD_LIKE, {Env::Ok, 0}, C::Out, C::Out},
        {"list: not ready", vw::ITEM_SET_ADD_LIKE, {Env::Ok, -1}, C::Out, C::In},
        {"list: fault", vw::ITEM_SET_ADD_LIKE, {Env::Ok, -2}, C::Fault, C::Fault},
        {"list: error", vw::ITEM_SET_ADD_LIKE, {Env::Refused, 3}, C::Out, C::In},
        {"list: missing", vw::ITEM_SET_ADD_LIKE, {Env::NoSuch, 0}, C::NoVise, C::NoVise},
        {"grant: added", vw::WARDROBE_GRANT_V, {Env::Ok, 0}, C::In, C::In},
        {"grant: owned", vw::WARDROBE_GRANT_V, {Env::Ok, 1}, C::In, C::In},
        {"grant: not ready", vw::WARDROBE_GRANT_V, {Env::Ok, -1}, C::Out, C::In},
        {"grant: no wardrobe", vw::WARDROBE_GRANT_V, {Env::Ok, -2}, C::Out, C::In},
        {"grant: no record", vw::WARDROBE_GRANT_V, {Env::Ok, -3}, C::Out, C::In},
        {"grant: not made", vw::WARDROBE_GRANT_V, {Env::Ok, -4}, C::Out, C::Out},
        {"grant: refused", vw::WARDROBE_GRANT_V, {Env::Ok, -5}, C::Out, C::Out},
        {"grant: fault", vw::WARDROBE_GRANT_V, {Env::Ok, -6}, C::Fault, C::Fault},
        {"grant: no slot", vw::WARDROBE_GRANT_V, {Env::Ok, -7}, C::Out, C::Out},
        {"grant: map -8", vw::WARDROBE_GRANT_V, {Env::Ok, -8}, C::Out, C::In},
        {"grant: map -9", vw::WARDROBE_GRANT_V, {Env::Ok, -9}, C::Out, C::In},
        {"grant: map -10", vw::WARDROBE_GRANT_V, {Env::Ok, -10}, C::Out, C::In},
        {"grant: another item", vw::WARDROBE_GRANT_V, {Env::Ok, -11}, C::Out, C::Out},
        {"grant: an answer nobody knows", vw::WARDROBE_GRANT_V, {Env::Ok, -99}, C::Out, C::In},
        {"grant: error", vw::WARDROBE_GRANT_V, {Env::Refused, 0}, C::Out, C::In},
        {"grant: missing", vw::WARDROBE_GRANT_V, {Env::NoSuch, 0}, C::NoVise, C::NoVise},
    };
    for (const auto& c : cases)
        for (const bool always : {true, false}) {
            const int before = g_bad;
            Rig r;
            if (always)
                r.f.always[c.fn] = c.reply;
            else
                r.f.next[c.fn] = {c.reply, c.reply};
            r.add(0xA1, 1, "Blue shirt");
            r.k.on(true);
            r.run(900);
            const int calls = r.f.total;
            const auto end = always ? c.always : c.twice;
            const auto& g = r.of(0xA1);
            switch (end) {
            case C::In:
                CHECK(g.step == vw::Garment::Done && r.k.settled() && r.k.mode() == vw::Keeper::On);
                SAME(r.k.status(1), "1 of 1 garment in Jason's wardrobe.");
                break;
            case C::Out:
                CHECK(g.step == vw::Garment::GivenUp && !g.why.empty() && r.k.settled() && r.k.mode() == vw::Keeper::On);
                CHECK(r.k.status(1).find("'Blue shirt' is not in: ") != std::string::npos);
                SAME(r.f.said("is not in the game's wardrobe: "), 1);
                break;
            case C::Fault:
                CHECK(r.k.mode() == vw::Keeper::Faulted);
                SAME(r.f.said("OFF until the game starts again"), 1);
                CHECK(r.k.status(1).starts_with("Off until the game starts again: "));
                break;
            case C::NoVise:
                CHECK(r.k.mode() == vw::Keeper::NoVise);
                SAME(r.f.said("this VISE does not have the functions"), 1);
                SAME(r.k.status(1), "Needs VISE 0.9.5 or newer.");
                break;
            }
            CHECK(calls < 200);
            r.run(1200);
            SAME(r.f.total, calls);  // an end is an end
            CHECK(r.f.lines.size() <= 4);
            r.epoch++;  // a load is a new chance, but not after a fault
            r.f.always.clear(), r.f.next.clear();
            r.run(60);
            if (end == C::Fault || end == C::NoVise)
                SAME(r.f.total, calls);
            else
                CHECK(r.of(0xA1).step == vw::Garment::Done);
            if (g_bad != before)
                printf("  ^ %s, %s\n", c.what, always ? "always" : "twice");
        }
}

static void old_vise()
{
    Rig r;
    r.f.old = true;
    CHECK(!r.k.offered());
    SAME(r.f.total, 1);
    r.add(0xA1, 1, "x");
    r.run(100);
    SAME(r.f.total, 1);
    // the same when it is switched on without asking first
    r.k.on(true);
    r.run(1000);
    CHECK(r.k.mode() == vw::Keeper::NoVise);
    CHECK(r.f.total < 60 && r.f.owned[1].size() == 2 && r.f.mod.empty());
}

static void a_fault_stays()
{
    Rig r;
    r.add(0xA1, 1, "x");
    r.add(0xA2, 1, "y");
    r.f.next[vw::WARDROBE_GRANT_V] = {{vw::Env::Ok, -6}};
    r.k.on(true);
    r.run(60);
    const int calls = r.f.total;
    CHECK(r.k.mode() == vw::Keeper::Faulted);
    for (const bool yes : {false, true, false, true}) {
        r.k.on(yes);
        r.epoch++, r.f.played = 3 - r.f.played;
        r.add(0xA3 + r.epoch, 1, "z");
        r.run(100);
    }
    CHECK(r.k.mode() == vw::Keeper::Faulted);
    SAME(r.f.total, calls);
    SAME(int(r.f.lines.size()), 1);
}

// a load and a reload of the game's tables: the lists are the game's own again, the names and records stay
static void reload()
{
    Rig r;
    for (uint32_t i = 0; i < 5; ++i)
        r.add(0xA0 + i, 1, "shirt " + std::to_string(i));
    r.k.on(true);
    r.run(60);
    SAME(r.k.count(1, vw::Garment::Done), 5);
    const int named = r.f.calls[vw::ITEM_SET_NAME];
    for (int i = 0; i < 20; ++i) {
        r.f.reload();
        SAME(r.f.menu[1].size(), size_t(5));
        if (i % 2)  // and another save: the garments are not owned there
            std::erase_if(r.f.owned[1], [](const auto& o) { return o.first < 0x1000; });
        ++r.epoch;
        r.run(60);
        CHECK(r.k.settled());
        SAME(r.f.menu[1].size(), size_t(10));
        SAME(r.f.owned[1].size(), size_t(7));
    }
    SAME(r.f.calls[vw::ITEM_SET_NAME], named);
    SAME(r.f.mod.size(), size_t(5));
    // the log: one line per garment, one more when it was really added again, and the sum once
    SAME(r.f.said("listed '"), 5 + 10 * 5);
    SAME(r.f.said("owned already"), 0);
    SAME(r.f.said("5 of 5 garment(s) of Jason"), 1);
    // not ready for a while after a load
    r.f.ready = false, ++r.epoch;
    r.f.reload();
    r.run(15);
    CHECK(!r.k.settled());
    r.f.ready = true;
    r.run(60);
    SAME(r.f.menu[1].size(), size_t(10));
}

static void rename_and_remove()
{
    Rig r;
    r.add(0xA1, 1, "Old");
    r.add(0xA2, 1, "Other");
    r.k.on(true);
    r.run(30);
    SAME(r.f.names[0xA1], "Old");
    // the same list again: nothing to do
    int calls = r.f.total;
    r.k.list(r.have);
    r.run(30);
    SAME(r.f.total, calls);
    r.have[1].label = "New ~name~";
    r.k.list(r.have);
    CHECK(!r.k.settled());
    r.run(30);
    SAME(r.f.names[0xA1], "New -name-");
    SAME(r.f.said("renamed 'Old' to 'New -name-' (000000a1)"), 1);
    SAME(r.f.mod.size(), size_t(2));
    SAME(r.f.owned[1].size(), size_t(4));
    // removed: VISE has no way back, the row says so until the next start
    const auto a1 = r.have[1];
    r.have.erase(r.have.begin() + 1);
    r.k.list(r.have);
    r.run(30);
    SAME(r.f.names[0xA1], "New -name- (removed)");
    SAME(r.f.said("'New -name-' (000000a1) is removed: its row says so until the game starts again"), 1);
    SAME(r.k.count(1), 1);
    calls = r.f.total;
    r.k.list(r.have);
    ++r.epoch;
    r.f.reload();
    r.run(30);
    CHECK(std::find(r.f.menu[1].begin(), r.f.menu[1].end(), 0xA1u) == r.f.menu[1].end());  // after a load not in the menu either
    CHECK(std::find(r.f.menu[1].begin(), r.f.menu[1].end(), 0xA2u) != r.f.menu[1].end());
    // and saved again (the same model imported once more has the same item)
    r.have.push_back(a1);
    r.k.list(r.have);
    r.run(30);
    SAME(r.f.names[0xA1], "New -name-");
    SAME(r.k.count(1, vw::Garment::Done), 2);
    // a very long name keeps the word at its end
    r.have[1].label = std::string(300, 'w');
    r.k.list(r.have);
    r.run(30);
    SAME(r.f.names[0xA1], std::string(255, 'w'));
    r.have.pop_back();
    r.k.list(r.have);
    r.run(30);
    SAME(r.f.names[0xA1], std::string(245, 'w') + " (removed)");
    // removed before it ever got in: nothing is said
    calls = r.f.calls[vw::ITEM_SET_NAME];
    r.f.ready = false;
    r.add(0xA7, 1, "never in");
    r.run(1);
    r.have.erase(r.have.begin());
    r.k.list(r.have);
    r.f.ready = true;
    r.run(300);
    SAME(r.f.calls[vw::ITEM_SET_NAME], calls);
    // switched off while something waits: no call
    r.have[0].label = "Later";
    r.k.on(false);
    r.k.list(r.have);
    calls = r.f.total;
    r.run(100);
    SAME(r.f.total, calls);
    r.k.on(true);
    r.run(30);
    SAME(r.f.names[0xA2], "Later");
}

static void many()
{
    {
        Rig r;
        r.k.on(true);
        r.run(60);
        CHECK(r.k.settled());
        SAME(r.f.total, 0);
        SAME(int(r.f.lines.size()), 0);
        SAME(r.k.status(1), "No saved garment for Jason yet. Import one under Custom clothing.");
    }
    Rig r;
    for (uint32_t i = 0; i < 200; ++i)
        r.f.pieces[0x100 + i] = PLACE_TOP, r.have.insert(r.have.begin(), garment(0x100 + i, 1 + int(i & 1), "garment " + std::to_string(i)));
    r.k.list(r.have);
    r.k.on(true);
    int most = 0, before = 0;
    for (int i = 0; i < 60 * 300; ++i, r.now += 1.0 / 60) {
        r.k.tick(r.now, r.f.played, r.epoch);
        most = std::max(most, r.f.total - before), before = r.f.total;
    }
    CHECK(r.k.settled());
    CHECK(most <= 6);  // the calls of one tick
    SAME(r.k.count(1, vw::Garment::Done), 32);
    SAME(r.f.mod.size(), size_t(32));
    CHECK(r.f.mod.count(0x100 + 198) && r.f.mod.count(0x100 + 198 - 62) && !r.f.mod.count(0x100 + 198 - 64));  // the newest
    SAME(r.k.status(1), "32 of 100 garments in Jason's wardrobe. There is room for 32; the newest go in first when the game starts.");
    SAME(r.f.said("32 of 100 garment(s) of Jason are in the game's wardrobe (there is room for no more)"), 1);
    r.f.played = 2;
    r.run(300);
    SAME(r.k.count(2, vw::Garment::Done), 20);
    // one more while all places are taken: those that are in stay in and keep their names
    r.add(0x900, 1, "brand new");
    r.f.played = 1;
    r.run(300);
    SAME(r.k.count(1, vw::Garment::Done), 32);
    CHECK(!r.f.mod.count(0x900));
    CHECK(std::none_of(r.f.names.begin(), r.f.names.end(), [](const auto& n) { return n.second.find("(removed)") != std::string::npos; }));
    // one of them is removed: its place goes to the newest
    std::erase_if(r.have, [](const vw::Garment& g) { return g.item == 0x100 + 198; });
    r.k.list(r.have);
    r.run(60);
    CHECK(r.f.mod.count(0x900));
    SAME(r.f.names[0x100 + 198], "garment 198 (removed)");
    // the garment that is due on the body goes first
    Rig q;
    for (uint32_t i = 0; i < 10; ++i)
        q.add(0x100 + i, 1, "garment");
    q.k.first(0x103);
    q.k.first(0x999);  // unknown
    q.k.on(true);
    q.run(5.5);
    CHECK(q.f.mod.count(0x103) && q.f.mod.size() == 1);
}

static void no_room()
{
    {
        Rig r;
        r.f.room = 3;
        for (uint32_t i = 0; i < 9; ++i)
            r.add(0x100 + i, 1, "garment");
        r.k.on(true);
        r.run(100);
        CHECK(r.k.settled());
        SAME(r.k.count(1, vw::Garment::Done), 3);
        SAME(r.k.count(1, vw::Garment::GivenUp), 6);
        SAME(r.f.said("the game has no room for more"), 1);
    }
    {
        Rig r;  // other mods took nearly all of VISE's 256 places
        r.f.limit = 2;
        for (uint32_t i = 0; i < 4; ++i)
            r.add(0x100 + i, 1, "garment");
        r.k.on(true);
        r.run(2000);
        CHECK(r.k.settled());
        SAME(r.k.count(1, vw::Garment::Done), 2);
        CHECK(r.f.total < 400);
    }
    {
        Rig r;  // a garment without its kit does not stop the next one
        r.add(0x101, 1, "good");
        r.add(0x102, 1, "broken");
        r.f.pieces.erase(0x102);
        r.k.on(true);
        r.run(30);
        SAME(r.k.count(1, vw::Garment::Done), 1);
        SAME(r.k.status(1), "1 of 2 garments in Jason's wardrobe. 'broken' is not in: its kit is missing.");
    }
}

// switching off and on, the other lead and a load at any moment: never two of anything, always done in the end
static void any_moment()
{
    for (uint32_t seed = 1; seed <= 300; ++seed) {
        Rig r;
        uint32_t x = seed;
        const auto roll = [&](uint32_t n) { return x = x * 1664525 + 1013904223, (x >> 16) % n; };
        for (uint32_t i = 0; i < 6; ++i)
            r.add(0x100 + i, 1 + int(i & 1), "g" + std::to_string(i));
        r.k.on(true);
        for (int i = 0; i < 60; ++i) {
            switch (roll(6)) {
            case 0:
                r.k.on(roll(2));
                break;
            case 1:
                r.f.played = 3 - r.f.played;
                break;
            case 2:
                r.f.reload(), ++r.epoch;
                break;
            case 3:
                r.f.ready = roll(3) != 0;
                break;
            case 4:
                r.have[roll(6)].label = "n" + std::to_string(i);
                r.k.list(r.have);
                break;
            case 5:
                r.f.next[r.f.next.size() % 2 ? vw::ITEM_INFO_ADD : vw::ITEM_SET_ADD_LIKE].push_back({roll(2) ? vw::Env::Refused : vw::Env::Ok, 0});
                break;
            }
            r.run(double(roll(40)) / 10);
        }
        r.f.ready = true, r.f.next.clear();
        r.k.on(true);
        for (int l = 1; l <= 2; ++l) {
            r.f.played = l, ++r.epoch;
            r.f.reload();
            r.run(60);
            CHECK(r.k.settled());
            SAME(r.k.count(l, vw::Garment::Done), 3);
            auto m = r.f.menu[l];
            std::sort(m.begin(), m.end());
            CHECK(std::adjacent_find(m.begin(), m.end()) == m.end());
            for (const auto& g : r.have) {
                CHECK((r.f.owned[l].count(g.item) > 0) == (g.lead == l));
                if (g.lead == l)
                    SAME(r.f.names[g.item], g.label);
            }
        }
        if (g_bad) {
            printf("  ^ seed %u\n", seed);
            return;
        }
    }
}

// what it costs while it is off and while everything is in
static void cost()
{
    using clock = std::chrono::steady_clock;
    Rig r;
    for (uint32_t i = 0; i < 32; ++i)
        r.add(0x100 + i, 1, "garment");
    const auto time = [&] {
        double best = 1e9;
        for (int k = 0; k < 5; ++k) {
            const auto t0 = clock::now();
            for (int i = 0; i < 2000000; ++i)
                r.k.tick(1000.0 + i, 1, r.epoch);
            best = std::min(best, std::chrono::duration<double, std::nano>(clock::now() - t0).count() / 2000000);
        }
        return best;
    };
    const double off = time();
    SAME(r.f.total, 0);
    r.k.on(true);
    r.run(120);
    CHECK(r.k.settled());
    const int calls = r.f.total;
    const double in = time();
    SAME(r.f.total, calls);
    printf("  per tick: %.1f ns while off, %.1f ns with 32 garments in\n", off, in);
    CHECK(off < 200 && in < 200);
}

// ---- the save ----

struct Block {  // the game's save object with its private copy
    std::vector<std::vector<vw::Pair>> pairs;
    std::vector<std::vector<uint8_t>> outfits;
    std::vector<uint8_t> records, self = std::vector<uint8_t>(0x28);
    struct Outfit {
        uint32_t key;
        std::vector<vw::Pair> v;
    };
    explicit Block(const std::vector<std::pair<uint32_t, std::vector<Outfit>>>& people)
    {
        records.resize(people.size() * 0x130, 0xCD);
        size_t all = 0;
        for (const auto& p : people)
            all += p.second.size();
        pairs.reserve(all), outfits.reserve(people.size());
        for (size_t i = 0; i < people.size(); ++i) {
            const auto& [who, list] = people[i];
            outfits.emplace_back(list.size() * 0x30, uint8_t(0xAB));
            for (size_t k = 0; k < list.size(); ++k) {
                pairs.push_back(list[k].v);
                uint8_t* o = outfits.back().data() + k * 0x30;
                put(o + 0x00, list[k].key);
                put(o + 0x08, uint32_t(list[k].v.size()));
                put(o + 0x0C, uint32_t(list[k].v.size()));
                put(o + 0x10, pairs.back().data());
            }
            uint8_t* r = records.data() + i * 0x130;
            put(r, who);
            put(r + 0x10, outfits.back().data());
            put(r + 0x18, uint16_t(list.size()));
        }
        put(self.data() + 0x10, records.data());
        put(self.data() + 0x18, uint16_t(people.size()));
    }
    template <class T>
    static void put(uint8_t* a, T v)
    {
        memcpy(a, &v, sizeof v);
    }
    uintptr_t at() const { return reinterpret_cast<uintptr_t>(self.data()); }
    std::vector<vw::Pair> read(size_t who, size_t k) const
    {
        const uint8_t* o = outfits[who].data() + k * 0x30;
        uint32_t n;
        const vw::Pair* p;
        memcpy(&n, o + 0x0C, 4), memcpy(&p, o + 0x10, 8);
        return {p, p + n};
    }
};
static std::string say(const std::vector<vw::Pair>& v)
{
    std::string s;
    char b[32];
    for (const auto& p : v)
        snprintf(b, sizeof b, "%x/%x ", p.item, p.state), s += b;
    return s;
}

static void save()
{
    enum : uint32_t { TEE = 0x10, JACKET, JEANS, SHOES, HAIR, DRESS_J, DRESS_L, ST_TOP, ST_LEG, ST_FEET, ST_VEST,
                      O_TOP = 0x90, O_LEG, O_FEET, O_HAT, O_VEST, O_TOP2, O_BARE, O_LEG_BARE, STRANGER = 0x777 };
    auto table = std::make_unique<vw::SaveTable>();
    using P = vw::Part;
    CHECK(table->set(O_TOP, P::Upper, {ST_TOP, 1}) && table->set(O_LEG, P::Legs, {ST_LEG, 2}) && table->set(O_FEET, P::Feet, {ST_FEET, 3}));
    CHECK(table->set(O_HAT, P::Extra, {0x55, 4}) && table->set(O_VEST, P::Outer, {ST_VEST, 5}) && table->set(O_TOP2, P::Upper, {ST_TOP, 1}));
    CHECK(table->set(O_BARE, P::Upper, {}) && table->set(O_LEG_BARE, P::Legs, {}) && !table->set(0, P::Upper, {1, 1}));
    vw::Cover cover;
    cover.upper = {TEE, JACKET, DRESS_J, DRESS_L, ST_TOP, ST_VEST};
    cover.legs = {JEANS, DRESS_J, DRESS_L, ST_LEG};
    cover.one_piece[0] = {DRESS_J, 7}, cover.one_piece[1] = {DRESS_L, 8};
    using V = std::vector<vw::Pair>;
    struct T {
        const char* what;
        uint32_t who;
        V in, out;
    };
    const T tests[] = {
        {"nothing of ours", vw::WHO_JASON, {{HAIR, 1}, {TEE, 2}, {JEANS, 3}}, {{HAIR, 1}, {TEE, 2}, {JEANS, 3}}},
        {"a stranger's unknown piece stays", vw::WHO_JASON, {{STRANGER, 1}, {TEE, 2}}, {{STRANGER, 1}, {TEE, 2}}},
        {"top", vw::WHO_JASON, {{HAIR, 1}, {O_TOP, 2}, {JEANS, 3}}, {{HAIR, 1}, {ST_TOP, 1}, {JEANS, 3}}},
        {"top next to a jacket", vw::WHO_JASON, {{JACKET, 1}, {O_TOP, 2}, {JEANS, 3}}, {{JACKET, 1}, {ST_TOP, 1}, {JEANS, 3}}},
        {"dress, nothing on the legs", vw::WHO_LUCIA, {{HAIR, 1}, {O_TOP, 2}, {SHOES, 3}}, {{HAIR, 1}, {DRESS_L, 8}, {SHOES, 3}}},
        {"the same for Jason", vw::WHO_JASON, {{O_TOP, 2}}, {{DRESS_J, 7}}},
        {"somebody else has no one-piece", 0x1234, {{O_TOP, 2}}, {{ST_TOP, 1}}},
        {"bottoms", vw::WHO_JASON, {{TEE, 1}, {O_LEG, 2}}, {{TEE, 1}, {ST_LEG, 2}}},
        {"both", vw::WHO_LUCIA, {{O_TOP, 1}, {O_LEG, 2}, {O_FEET, 3}, {O_HAT, 4}}, {{ST_TOP, 1}, {ST_LEG, 2}, {ST_FEET, 3}}},
        {"hat only", vw::WHO_LUCIA, {{O_HAT, 4}, {TEE, 1}, {JEANS, 1}}, {{TEE, 1}, {JEANS, 1}}},
        {"open vest over a tee", vw::WHO_JASON, {{TEE, 1}, {O_VEST, 1}, {JEANS, 1}}, {{TEE, 1}, {JEANS, 1}}},
        {"open vest over nothing", vw::WHO_JASON, {{O_VEST, 1}, {JEANS, 1}}, {{ST_VEST, 5}, {JEANS, 1}}},
        {"open vest over a garment", vw::WHO_JASON, {{O_VEST, 1}, {O_TOP, 1}, {JEANS, 1}}, {{ST_TOP, 1}, {JEANS, 1}}},
        {"the stand-in is worn already", vw::WHO_JASON, {{ST_TOP, 9}, {O_TOP, 1}, {JEANS, 1}}, {{ST_TOP, 9}, {JEANS, 1}}},
        {"and after it", vw::WHO_JASON, {{O_TOP, 1}, {JEANS, 1}, {ST_TOP, 9}}, {{JEANS, 1}, {ST_TOP, 9}}},
        {"two tops, one stand-in", vw::WHO_JASON, {{O_TOP, 1}, {O_TOP2, 1}, {JEANS, 1}}, {{ST_TOP, 1}, {JEANS, 1}}},
        {"no stand-in known for the top", vw::WHO_JASON, {{O_BARE, 1}, {JEANS, 1}}, {{DRESS_J, 7}, {JEANS, 1}}},
        {"nor for the legs", vw::WHO_JASON, {{O_TOP, 1}, {O_LEG_BARE, 1}}, {{DRESS_J, 7}}},
        {"no stand-in and nobody's one-piece", 0x1234, {{O_BARE, 1}, {HAIR, 1}}, {{HAIR, 1}}},
        {"empty", vw::WHO_JASON, {}, {}},
    };
    for (const auto& t : tests) {
        const int before = g_bad;
        Block b({{t.who, {{0x99, t.in}}}});
        std::vector<vw::SavedOutfit> notes;
        const auto r = vw::patch_copy(b.at(), *table, cover, [&](const vw::SavedOutfit& o) { notes.push_back(o); });
        SAME(b.read(0, 0), t.out);
        CHECK(!r.odd);
        const bool changed = t.in != t.out;
        SAME(r.changed, uint32_t(changed));
        SAME(notes.size(), size_t(changed));
        if (changed) {
            SAME(notes[0].who, t.who);
            SAME(notes[0].key, 0x99u);
            SAME(size_t(notes[0].n_with), t.out.size());
            for (size_t i = 0; i < t.out.size(); ++i)
                SAME(notes[0].with[i], t.out[i].item);
            const auto ours = std::count_if(t.in.begin(), t.in.end(), [](const vw::Pair& p) { return p.item >= O_TOP && p.item <= O_LEG_BARE; });
            SAME(int64_t(notes[0].n_ours), int64_t(ours));
        }
        // a second time over the same copy finds nothing
        SAME(vw::patch_copy(b.at(), *table, cover, [&](const vw::SavedOutfit&) { CHECK(false); }).changed, 0u);
        SAME(b.read(0, 0), t.out);
        if (g_bad != before)
            printf("  ^ %s\n", t.what);
    }
    {  // several people and outfits, with the untouched bytes around them
        const V big(256, {HAIR, 1});
        V with = big;
        with[100] = {O_TOP, 1};
        Block b({{0x5, {{1, {{TEE, 1}}}}}, {vw::WHO_JASON, {{2, {{O_TOP, 1}, {JEANS, 1}}}, {3, with}, {4, {}}}}, {0x6, {}}, {vw::WHO_LUCIA, {{5, {{O_HAT, 1}, {TEE, 1}}}}}});
        const auto recs = b.records;
        int notes = 0;
        const auto r = vw::patch_copy(b.at(), *table, cover, [&](const vw::SavedOutfit& o) {
            ++notes;
            CHECK(o.n_with <= vw::SavedOutfit::WITH && o.n_ours == 1);
        });
        CHECK(recs == b.records && !r.odd);
        SAME(r.outfits, 4u);
        SAME(r.changed, 3u);
        SAME(r.replaced, 2u);
        SAME(r.left_out, 1u);
        SAME(notes, 3);
        SAME(b.read(1, 1)[100].item, uint32_t(DRESS_J));
        SAME(b.read(1, 1).size(), size_t(256));
        SAME(b.read(3, 0), (V{{TEE, 1}}));
        CHECK(b.outfits[1][0x18] == 0xAB && b.outfits[1][0x2F] == 0xAB);
    }
    // a copy that looks different: hands off
    const auto spoiled = [&](auto&& f) {
        Block b({{vw::WHO_JASON, {{2, {{O_TOP, 1}, {JEANS, 1}}}}}});
        f(b);
        int notes = 0;
        const auto r = vw::patch_copy(b.at(), *table, cover, [&](const vw::SavedOutfit&) { ++notes; });
        CHECK(notes == 0 && r.changed == 0 && b.pairs[0][0].item == O_TOP);
        return r.odd;
    };
    CHECK(spoiled([](Block& b) { b.put(b.self.data() + 0x10, uintptr_t(0)); }));
    CHECK(spoiled([](Block& b) { b.put(b.self.data() + 0x10, uintptr_t(0x7FFF12345679)); }));
    CHECK(spoiled([](Block& b) { b.put(b.self.data() + 0x18, uint16_t(5000)); }));
    CHECK(!spoiled([](Block& b) { b.put(b.self.data() + 0x18, uint16_t(0)); }));
    CHECK(spoiled([](Block& b) { b.put(b.records.data() + 0x18, uint16_t(2000)); }));
    CHECK(spoiled([](Block& b) { b.put(b.records.data() + 0x10, uintptr_t(0x44)); }));
    CHECK(spoiled([](Block& b) { b.put(b.outfits[0].data() + 0x0C, uint32_t(257)); }));
    CHECK(spoiled([](Block& b) { b.put(b.outfits[0].data() + 0x0C, uint32_t(3)); }));  // more than there is room for
    CHECK(spoiled([](Block& b) { b.put(b.outfits[0].data() + 0x10, uintptr_t(0x2)); }));
    // the table only grows, to its end
    auto t = std::make_unique<vw::SaveTable>();
    for (uint32_t i = 1; i <= 2000; ++i)
        CHECK(t->set(i, P::Upper, {i + 1, i}) == (i <= vw::SaveTable::MAX));
    SAME(t->size(), vw::SaveTable::MAX);
    CHECK(t->set(5, P::Feet, {77, 78}));
    P part{};
    vw::Pair st;
    CHECK(t->find(5, part, st) && part == P::Feet && st == (vw::Pair{77, 78}) && !t->find(1500, part, st));
}

// the game saves on a thread of its own while the tick changes the table and reads what was replaced
static void threads()
{
    auto table = std::make_unique<vw::SaveTable>();
    table->set(1, vw::Part::Upper, {2, 2});
    vw::Cover cover;
    cover.legs = {9};
    auto hand = std::make_unique<vw::Handoff>();
    std::atomic<bool> stop{false};
    std::atomic<int> wrong{0}, lost{0};
    std::thread game([&] {
        for (int i = 0; i < 30000; ++i) {
            Block b({{vw::WHO_JASON, {{uint32_t(i), {{1, 1}, {9, 9}}}}}});
            auto* batch = hand->begin();
            lost += !batch;
            vw::patch_copy(b.at(), *table, cover, [&](const vw::SavedOutfit& o) {
                if (batch && batch->n < vw::Handoff::MAX)
                    batch->v[batch->n++] = o;
            });
            if (batch)
                hand->end();
            const uint32_t s = b.read(0, 0)[0].item;
            wrong += s != 2 && s != 3;
        }
        stop = true;
    });
    int got = 0, i = 0;
    int64_t last = -1;
    while (!stop || hand->waiting()) {
        table->set(1, vw::Part::Upper, {2u + (++i & 1), 0});
        if (i % 64 == 0)
            table->set(uint32_t(1000 + i % 60000), vw::Part::Extra, {});
        hand->take([&](const vw::Handoff::Batch& b) {
            got += int(b.n);
            CHECK(b.n == 1 && b.v[0].who == vw::WHO_JASON && int64_t(b.v[0].key) > last && b.v[0].n_ours == 1 && b.v[0].n_with == 2);
            last = b.v[0].key;
        });
    }
    game.join();
    SAME(wrong.load(), 0);
    CHECK(got > 0 && last == 29999 - (lost.load() && last != 29999 ? 29999 - last : 0));
    CHECK(!hand->take([](const vw::Handoff::Batch&) {}));
    // a save that broke off, and a reader that did: the next save can write again
    CHECK(hand->begin() && !hand->begin());
    hand->drop();
    CHECK(!hand->waiting() && hand->begin());
    hand->end();
    int thrown = 0;
    try {
        hand->take([](const vw::Handoff::Batch&) { throw std::bad_alloc(); });
    } catch (const std::bad_alloc&) {
        ++thrown;
    }
    CHECK(thrown == 1 && !hand->waiting() && hand->begin());
}

// ---- the file with what goes back on ----

static bool operator==(const vw::Memory::Outfit& a, const vw::Memory::Outfit& b)
{
    return a.who == b.who && a.key == b.key && a.ours == b.ours && a.with == b.with;
}

static void memory()
{
    using vw::Memory;
    vw::SavedOutfit s;
    s.who = vw::WHO_LUCIA, s.key = 0xABC, s.n_ours = 2, s.n_with = 3;
    s.ours[0] = {0xDEADBEEF, 0x10}, s.ours[1] = {0x91, 0};
    s.with[0] = 0x10, s.with[1] = 0x20, s.with[2] = 0xFFFFFFFF;
    const auto o = Memory::from(s);
    Memory m;
    const auto off = [](const Memory::Outfit&) { return false; };
    CHECK(m.saved({o}, off));
    CHECK(!m.saved({o}, off));  // the same again: no writing
    SAME(m.text(), "Modmee game wardrobe 1\noutfit d058819f 00000abc ours deadbeef:00000010 00000091:00000000 with 00000010 00000020 ffffffff\nend\n");
    CHECK(!m.of(s.who, s.key));  // it is on the body now
    const auto back = Memory::parse(m.text());
    CHECK(back.size() == 1 && back[0] == o && back[0].due);
    CHECK(Memory::parse("") .empty() && Memory::parse("something else\noutfit 1 2 ours 1:2 with 3\n").empty());
    SAME(Memory::parse("Modmee game wardrobe 1\r\noutfit 1 2 ours 3:4 with 5\r\nend\r\n").size(), size_t(1));
    SAME(Memory::parse("Modmee game wardrobe 1\n\nrubbish\noutfit\noutfit 1\noutfit 1 2\noutfit 1 2 ours\noutfit 1 2 ours with\noutfit 1 2 ours 3 with 4\n"
                       "outfit 1 2 ours 3:4 with\noutfit 1 2 ours :4 with 5\noutfit 1 2 ours 3: with 5\noutfit 1 2 ours 0:4 with 5\noutfit 1 2 ours 3:4 with 5 with 6\n"
                       "outfit x 2 ours 3:4 with 5\noutfit 1 2 ours 3:4 with 123456789\noutfit 1 2 with 5 ours 3:4\noutfit 7 8 ours 3:4 with 5").size(), size_t(1));
    std::string huge = std::string(Memory::TITLE) + "\n";
    for (int i = 0; i < 500; ++i)
        huge += "outfit 1 2 ours 3:4 with 5\n";
    SAME(Memory::parse(huge).size(), Memory::MAX);
    std::string wide = std::string(Memory::TITLE) + "\noutfit 1 2 ours";
    for (int i = 0; i < 500; ++i)
        wide += " 3:4";
    CHECK(Memory::parse(wide + " with 5\n").empty());
    for (size_t cut = 0; cut < m.text().size(); ++cut)  // cut off anywhere
        CHECK(Memory::parse(std::string_view(m.text()).substr(0, cut)).size() <= 1);
    // the stored outfit after a load
    CHECK(Memory::same(o, {0xFFFFFFFF, 0x20, 0x10, 0x77}));
    CHECK(!Memory::same(o, {0x20, 0x10, 0x77}));                  // one is missing: another outfit
    CHECK(!Memory::same(o, {0xFFFFFFFF, 0x20, 0x10, 0xDEADBEEF}));  // ours is on already
    CHECK(!Memory::same(Memory::Outfit{}, {1, 2}));
    // a save while a garment is not back on yet does not forget it
    m.loaded();
    CHECK(m.of(s.who, s.key) && !m.of(s.who, 1) && !m.of(1, s.key));
    vw::SavedOutfit t = s;
    t.key = 0xDEF;
    CHECK(m.saved({Memory::from(t)}, off));
    CHECK(m.v.size() == 2 && m.of(s.who, 0xABC) && !m.of(s.who, 0xDEF));
    // looked at and done with: the next save without ours clears it
    m.of(s.who, 0xABC)->due = false;
    CHECK(m.saved({}, off) && m.v.empty() && !m.saved({}, off));
    // back on the body only: the save has its stand-in, so it stays as long as it is worn
    m.saved({o}, off), m.loaded();
    m.of(s.who, s.key)->on = true, m.v[0].due = false;
    int asked = 0;
    CHECK(m.of(s.who, s.key) == &m.v[0]);  // (the game may dress the lead from the stored outfit any time)
    CHECK(!m.saved({}, [&](const Memory::Outfit& x) { return ++asked, x == o; }) && asked == 1 && m.v.size() == 1 && m.v[0].on);
    m.loaded();
    CHECK(m.v[0].due && !m.v[0].on);  // and is due again after the next load
    m.v[0].due = false, m.v[0].on = true;
    vw::SavedOutfit again = s;  // the player put it on in the wardrobe since then: the save's own line counts
    again.n_ours = 1;
    CHECK(m.saved({Memory::from(again)}, [](const Memory::Outfit&) { return true; }) && m.v.size() == 1 && m.v[0].ours.size() == 1 && !m.v[0].on);
    m.v[0].on = true;
    CHECK(m.saved({}, off) && m.v.empty());  // taken off since then
    // never more than it can hold, the newest stay
    std::vector<Memory::Outfit> lots;
    for (uint32_t i = 0; i < 100; ++i)
        t.key = i, lots.push_back(Memory::from(t));
    m.saved(lots, off);
    CHECK(m.v.size() == Memory::MAX && m.v.back().key == 99);
}

// ---- the wardrobe's lists ----

struct Mem {  // a piece of the game's memory
    std::map<uintptr_t, std::vector<uint8_t>> at;
    uintptr_t top = 0x10000000;
    size_t reads = 0;
    uintptr_t give(size_t n)
    {
        const uintptr_t a = top;
        at[a].resize(n);
        top += (n + 0xFFF) & ~size_t(0xFFF);
        return a;
    }
    template <class T>
    void put(uintptr_t a, T v)
    {
        auto it = std::prev(at.upper_bound(a));
        memcpy(it->second.data() + (a - it->first), &v, sizeof v);
    }
    bool operator()(uintptr_t a, void* out, size_t n)
    {
        ++reads;
        auto it = at.upper_bound(a);
        if (it == at.begin())
            return false;
        --it;
        if (a - it->first + n > it->second.size())
            return false;
        memcpy(out, it->second.data() + (a - it->first), n);
        return true;
    }
    uintptr_t entries(const std::vector<uint32_t>& v)
    {
        if (v.empty())
            return 0;
        const uintptr_t p = give(v.size() * 0x18);
        for (size_t i = 0; i < v.size(); ++i)
            put(p + i * 0x18, v[i]), put(p + i * 0x18 + 4, 0x99u);
        return p;
    }
    uintptr_t node(const std::vector<uint32_t>& items, const std::vector<uintptr_t>& kids)
    {
        const uintptr_t n = give(0x38), e = entries(items);
        uintptr_t k = 0;
        if (!kids.empty()) {
            k = give(kids.size() * 8);
            for (size_t i = 0; i < kids.size(); ++i)
                put(k + i * 8, kids[i]);
        }
        put(n + 0x18, k), put(n + 0x20, uint16_t(kids.size()));
        put(n + 0x28, e), put(n + 0x30, uint16_t(items.size()));
        return n;
    }
    uintptr_t db(const std::vector<std::tuple<uint32_t, std::vector<uint32_t>, std::vector<uintptr_t>>>& sets)
    {
        const uintptr_t d = give(0x40), r = give(sets.size() * 0x28);
        put(d + 0x10, r), put(d + 0x18, uint16_t(sets.size()));
        for (size_t i = 0; i < sets.size(); ++i) {
            const auto& [hash, items, kids] = sets[i];
            const uintptr_t rec = r + i * 0x28, e = entries(items);
            uintptr_t k = 0;
            if (!kids.empty()) {
                k = give(kids.size() * 8);
                for (size_t j = 0; j < kids.size(); ++j)
                    put(k + j * 8, kids[j]);
            }
            put(rec, hash);
            put(rec + 0x08, k), put(rec + 0x10, uint16_t(kids.size()));
            put(rec + 0x18, e), put(rec + 0x20, uint16_t(items.size()));
        }
        return d;
    }
};
static std::string say(const std::vector<uint32_t>& v)
{
    std::string s;
    for (uint32_t h : v)
        s += std::to_string(h) + " ";
    return s;
}

static void lists()
{
    using L = std::vector<uint32_t>;
    L out;
    {
        Mem m;
        const auto shirts = m.node({5, 6, 5}, {}), tops = m.node({4}, {shirts}), hats = m.node({7, 0, 3}, {}), empty = m.node({}, {});
        const auto db = m.db({{0x11, {1}, {}}, {vw::SET_JASON, {3}, {tops, 0, empty, hats}}, {vw::SET_LUCIA, {}, {}}});
        CHECK(vw::set_items(m, db, vw::SET_JASON, out));
        SAME(out, (L{3, 4, 5, 6, 7}));  // in menu order, each once
        CHECK(vw::set_items(m, db, vw::SET_LUCIA, out) && out.empty());
        CHECK(!vw::set_items(m, db, 0x12345, out) && out.empty());
        for (const uintptr_t bad : {uintptr_t(0), uintptr_t(8), uintptr_t(0x999999990), db + 1})
            CHECK(!vw::set_items(m, bad, vw::SET_JASON, out));
        // a node whose memory is gone
        m.at.erase(shirts);
        CHECK(!vw::set_items(m, db, vw::SET_JASON, out));
    }
    {  // a node that is its own child, and a count that cannot be
        Mem m;
        const auto a = m.node({1}, {0});
        uintptr_t k;
        m(a + 0x18, &k, 8);
        m.put(k, a);
        const auto db = m.db({{vw::SET_JASON, {}, {a}}});
        CHECK(vw::set_items(m, db, vw::SET_JASON, out));
        SAME(out, (L{1}));
        CHECK(m.reads < 200);
        m.put(a + 0x30, uint16_t(60000));
        CHECK(!vw::set_items(m, db, vw::SET_JASON, out));
    }
    {  // many nodes that point to all others: an end after a while
        Mem m;
        std::vector<uintptr_t> n(40);
        for (auto& x : n)
            x = m.node({9}, std::vector<uintptr_t>(40, 0));
        for (const auto x : n) {
            uintptr_t k;
            m(x + 0x18, &k, 8);
            for (size_t i = 0; i < 40; ++i)
                m.put(k + i * 8, n[i]);
        }
        const auto db = m.db({{vw::SET_JASON, {}, n}});
        CHECK(!vw::set_items(m, db, vw::SET_JASON, out));
        CHECK(m.reads < 1000000);
    }
}

int main(int argc, char** argv)
{
    const std::pair<const char*, void (*)()> all[] = {
        {"names", names}, {"normal", normal}, {"stand-ins", stand_ins}, {"answers", answers}, {"old-vise", old_vise}, {"fault", a_fault_stays},
        {"reload", reload}, {"rename-remove", rename_and_remove}, {"many", many}, {"no-room", no_room}, {"any-moment", any_moment}, {"cost", cost},
        {"save", save}, {"threads", threads}, {"memory", memory}, {"lists", lists},
    };
    int ran = 0;
    for (const auto& [name, f] : all) {
        if (argc > 1 && std::none_of(argv + 1, argv + argc, [n = name](const char* a) { return !strcmp(a, n); }))
            continue;
        const int before = g_bad;
        const auto t0 = std::chrono::steady_clock::now();
        f();
        printf("%s %s (%.1f s)\n", g_bad == before ? "ok  " : "FAIL", name, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        ++ran;
    }
    printf("%d checks, %d wrong\n", ran, g_bad);
    return g_bad || !ran ? 1 : 0;
}

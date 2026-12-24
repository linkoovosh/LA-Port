// watchnote.inc - reports #42 (0.31.17) and #128, and a comment of #28: a watch Jason has put on cannot be seen, from the
// game's own wardrobe and from F5. No log so far tells which of three things happens: it is taken off again, it is on but the
// game has no model for it, or it is on with its model and something hides it. This file only writes lines into modmee.log, so
// that the next log can tell. It changes nothing in the game.
// What a body wears is read from the game's own list, as garment_rgb.inc and garment_picture.inc do: *(ped+28) -> *(+150): how
// many pieces +1C, their rows *(+20) of 110 bytes (the piece +10, its place +1C, three marks +24), their models *(+30), 50 bytes
// a piece with one model for each of its three detail levels (+0, +18, +30).
struct WatchNote {
    static constexpr uint32_t WATCHES = 0x7FE84E9E, LEFT_BRACELET = 0x192E2C0B;  // the two places F5's page Watches fills
    static constexpr uint64_t WAIT = 3000;                                      // (ms) a model may take this long to come in
    struct Worn {
        uint32_t piece = 0;
        int levels = 0;  // detail levels the game has a model for
        uint32_t marks = 0;
    };
    // false: not readable now - nothing is concluded from that
    static bool read(uintptr_t body, std::vector<Worn>& out)
    {
        const auto at = [](uintptr_t p, size_t off) {
            uintptr_t v = 0;
            return p > 0x10000 && rd(p + off, v) && v > 0x10000 && !(v & 7) && !(v >> 47) ? v : uintptr_t(0);
        };
        const uintptr_t look = at(at(body, 0x28), 0x150), rows = at(look, 0x20), models = at(look, 0x30);
        uint32_t n = 0, with = 0;
        out.clear();
        if (!rows || !models || !rd(look + 0x1C, n) || !n || n > 224 || !rd(look + 0x28, with) || with < n)
            return false;
        for (uint32_t i = 0; i < n; ++i) {
            const uintptr_t row = rows + size_t(0x110) * i;
            uint32_t place = 0;
            Worn w;
            if (!rd(row + 0x1C, place) || !rd(row + 0x10, w.piece))
                return false;
            if ((place != WATCHES && place != LEFT_BRACELET) || !w.piece || w.piece == 0xffffffffu)
                continue;
            for (size_t level = 0; level < 3; ++level)
                w.levels += at(models + size_t(80) * i, 24 * level) != 0;
            for (size_t k = 0; k < 3; ++k) {
                uint8_t b = 0;
                rd(row + 0x24 + k, b);
                w.marks = w.marks << 8 | b;
            }
            out.push_back(w);
        }
        return true;
    }
    enum What { SEEN, NO_MODEL, LATE, OFF };
    struct Say {
        What what = SEEN;
        Worn watch;
        uint64_t after = 0;  // (ms) since it came on
    };
    struct On {
        Worn watch;
        uint64_t since = 0, turned = 0;  // when it came on, and when its model came or went
        bool told = false, bare = false;
    };
    uintptr_t body = 0;
    std::vector<On> on;
    std::vector<uint32_t> known;  // said once to be on with a model: not said again after a respawn or for the next copy
    std::vector<Say> tick(uint64_t now, uintptr_t who, const std::vector<Worn>& worn)
    {
        std::vector<Say> say;
        if (who != body)  // another body, and what the last one had on is no news
            body = who, on.clear();
        for (size_t i = 0; i < on.size();) {
            const uint32_t piece = on[i].watch.piece;
            if (std::any_of(worn.begin(), worn.end(), [&](const Worn& w) { return w.piece == piece; })) {
                ++i;
                continue;
            }
            say.push_back({OFF, on[i].watch, now - on[i].since});
            known.erase(std::remove(known.begin(), known.end(), piece), known.end());
            on.erase(on.begin() + static_cast<ptrdiff_t>(i));
        }
        for (const Worn& w : worn) {
            auto o = std::find_if(on.begin(), on.end(), [&](const On& x) { return x.watch.piece == w.piece; });
            if (o == on.end())
                o = on.insert(on.end(), On{w, now, now});
            if (!o->watch.levels != !w.levels)
                o->turned = now;
            o->watch = w;
            const bool heard = std::find(known.begin(), known.end(), w.piece) != known.end();
            if (w.levels && (!o->told || o->bare)) {
                if (o->bare || !heard)
                    say.push_back({o->bare ? LATE : SEEN, w, now - o->since});
                if (!heard)
                    known.push_back(w.piece);
                o->told = true, o->bare = false;
            } else if (!w.levels && !o->bare && now - o->turned >= WAIT) {
                say.push_back({NO_MODEL, w, now - o->since});
                known.erase(std::remove(known.begin(), known.end(), w.piece), known.end());
                o->told = o->bare = true;
            }
        }
        return say;
    }
};
WatchNote g_wn_played, g_wn_copy;
void wn_say(const char* whose, vise::NativeHandle body, const WatchNote::Say& s)
{
    static int lines = 0;
    if (lines >= 60) {  // per start of the game
        if (lines++ == 60)
            logf("watch note (#128): no more of these lines until the game is started again");
        return;
    }
    ++lines;
    char how[200];
    if (s.what == WatchNote::OFF) {
        double at = -1;  // the last outfit of ours that went onto this body
        for (const ApplyNote& a : g_apply_notes)
            if (body.valid() && same_h(a.h, body))
                at = std::max(at, a.at);
        char ours[64] = "none so far";
        if (at >= 0)
            snprintf(ours, sizeof ours, "%.1f s ago", g_now - at);
        snprintf(how, sizeof how, "is off again after %.1f s (the last outfit the mod put on this body: %s; one still on its way: %d)", s.after / 1000.0, ours,
                 coll_valid(g_pending) || g_gt_pend >= 0);
    } else if (s.what == WatchNote::NO_MODEL)
        snprintf(how, sizeof how, "is on, but the game has NO model for it, %.1f s after it came on: nothing is drawn", s.after / 1000.0);
    else
        snprintf(how, sizeof how, "is on and the game has its model%s, %.1f s after it came on (%d of 3 detail levels)",
                 s.what == WatchNote::LATE ? " now" : "", s.after / 1000.0, s.watch.levels);
    std::string with;
    if (s.what != WatchNote::OFF && body.valid()) {
        char b[24];
        for (const Item& i : capture(body)) {
            snprintf(b, sizeof b, " %08x:%08x", i.h, i.v);
            with += b;
        }
        if (!with.empty())
            with = "; all that is worn:" + with;
    }
    logf("watch note (#128): %s %08x (%s) %s; marks %06x, F5 %s%s", whose, s.watch.piece, wd_names({s.watch.piece}).c_str(), how, s.watch.marks,
         g_cc.open ? "open" : "closed", with.c_str());
}
void wn_tick()
{
    static double next = 0;
    if (!g_base || g_stage == Stage::Init || (g_now < next && next - g_now < 1.0))
        return;
    next = g_now + 0.25;
    if (in_load())
        return;
    const uint64_t now = GetTickCount64();
    std::vector<WatchNote::Worn> worn;
    const uintptr_t me = real_player_ptr();
    if (me && WatchNote::read(me, worn)) {
        const auto say = g_wn_played.tick(now, me, worn);
        const vise::NativeHandle h = say.empty() ? vise::NativeHandle{} : real_player_ped();
        for (const auto& s : say)
            wn_say(g_who_played == PERSCHAR_JASON ? "Jason's watch" : g_who_played == PERSCHAR_LUCIA ? "Lucia's watch" : "the watch of the played one",
                   h.valid() && exists(h) ? h : vise::NativeHandle{}, s);
    }
    // F5's copy: only its memory is read here, everything else about it belongs to the script that made it
    const uintptr_t copy = g_cc.open ? cc_doll_ptr() : 0;
    if (copy && copy != me && WatchNote::read(copy, worn))
        for (const auto& s : g_wn_copy.tick(now, copy, worn))
            wn_say("the watch of F5's copy", vise::NativeHandle{}, s);
}

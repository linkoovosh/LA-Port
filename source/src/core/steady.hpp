#pragma once
// What keeps one error, one lost key press or one stopped game script from becoming the end of the mod.
// Only decisions live here: no Windows, no game. steady.inc, creator.inc and posehook.inc do what is decided here,
// tests/steady_*.py run it. Two ideas are Villain Wear's (each part of the mod fails on its own; a hook goes in front of
// another mod's jump instead of refusing it), see NOTICE-villain-wear.md; the code is Modmee's own.
#include <cstdint>

namespace steady {

// One part of the tick (the hair, the eye colours, the editor ...). A fault costs that part this one tick. Three within a
// short time and it rests: one second, then two, four ... at most half a minute. That is also for the runners' sake: they
// write a report of every fault, and one of them waits for its log file each time. A part that comes back from five rests
// with the same trouble stays off until the game is started again. A vital part (the editor, the tick as a whole) never
// stays off. Both script hosts drop the whole mod after the first fault that reaches them.
struct Part {
    const char* name = "";
    bool vital = false;
    uint32_t faults = 0, row = 0, rests = 0;
    uint64_t last = 0, rest_until = 0;
    bool off = false;
    enum Next { Goes, Rests, Stops };
    static constexpr uint32_t row_most = 3, rests_most = 5;
    static constexpr uint64_t near_ms = 10000, calm_ms = 60000, rest_first = 1000, rest_most = 30000;
    bool ready(uint64_t now) const { return !off && now >= rest_until; }
    uint64_t rest() const { return rest_until > last ? rest_until - last : 0; }
    Next fault(uint64_t now)
    {
        const uint64_t since = faults && now >= last ? now - last : 0;
        if (since > near_ms)
            row = 0;
        if (since > calm_ms)
            rests = 0;  // a minute without one: whatever it was is over
        ++faults, last = now;
        if (++row < row_most)
            return Goes;
        row = 0;
        if (!vital && rests >= rests_most) {
            off = true;
            return Stops;
        }
        const uint64_t ms = rest_first << (rests < 5 ? rests : 5);
        rest_until = now + (ms < rest_most ? ms : rest_most);
        ++rests;
        return Rests;
    }
};

// The F5 window has a thread of its own. It stays in front and keeps the keyboard and the mouse also when the game no
// longer runs the mod (a loading screen, a stopped script, a script host that dropped the mod): nobody reads F5 or Esc then,
// which looks like a frozen game. So the window itself watches when its input was read last.
// Only the picture goes away, nothing is decided for the player: once the input is read again the window is back, or the
// editor closes because F5 or the X was pressed meanwhile.
// GUESS: the times. A loading screen puts it away after LOAD ms, a press of F5 / Esc / X that nobody answers after ASKED
// ms, and without any press SILENT ms.
struct PanelGuard {
    static constexpr uint64_t load_ms = 250, asked_ms = 1000, silent_ms = 8000, back_ms = 150, fresh_ms = 400;
    enum Say { Nothing, Hide, Show };
    enum Why { None, Loading, Asked, Silent };
    bool hidden = false;
    Why why = None;
    uint64_t asked = 0, fresh_since = 0, load_since = 0;
    // beat: when the input was read last. ask: F5, Esc or the X was pressed since the last call
    Say step(uint64_t now, uint64_t beat, bool open, bool loading, bool ask)
    {
        if (!open) {
            *this = PanelGuard{};
            return Nothing;
        }
        const uint64_t age = now > beat ? now - beat : 0;
        const bool fresh = !loading && age < fresh_ms;
        if (!loading)
            load_since = 0;
        else if (!load_since)
            load_since = now ? now : 1;
        if (ask && !asked)
            asked = now ? now : 1;
        if (fresh) {
            asked = 0;  // the editor reads its input: it answers by itself
            if (!hidden)
                return Nothing;
            if (!fresh_since)
                fresh_since = now ? now : 1;
            if (now - fresh_since < back_ms)
                return Nothing;  // a close that was asked for meanwhile comes first: no window flashing up for it
            hidden = false, fresh_since = 0, why = None;
            return Show;
        }
        fresh_since = 0;
        if (hidden)
            return Nothing;
        why = load_since && now - load_since >= load_ms ? Loading
              : asked && now - asked >= asked_ms && age >= asked_ms ? Asked
              : age >= silent_ms ? Silent : None;
        hidden = why != None;
        return hidden ? Hide : Nothing;
    }
};

// The editor's own key, asked for once a tick. A press that is over before the next tick (a slow frame), or that falls into
// a tick in which Windows names no window as the one in front (one is just going away), was lost without a word: "F5 does
// nothing". Now it waits up to LATE ms. A press while another program is in front is that program's and is dropped at once.
//   edge     it went down in this tick
//   down     it is held now
//   tapped   Windows: it was pressed since it was asked last (GetAsyncKeyState's low bit; another program may take it)
//   own      when the F5 window itself heard it go down (GetTickCount64, 0: never)
struct EditorKey {
    static constexpr uint64_t late_ms = 500, gap_ms = 1000;  // GUESS
    uint64_t last = 0, seen = 0, pressed = 0;
    bool was_down = false;
    bool wants(uint64_t now, bool edge, bool down, bool tapped, uint64_t own)
    {
        const bool running = last && now >= last && now - last <= gap_ms;  // no old press from before a pause of the mod
        const bool missed = !edge && !down && !was_down && ((tapped && running) || own > seen);
        last = now, was_down = down;
        if (edge || down || missed)
            seen = now;  // known from now on: the window can hear about the same press a little later
        if (edge || missed)
            pressed = now;
        if (pressed && now - pressed > late_ms)
            pressed = 0;
        return pressed != 0;
    }
    void taken() { pressed = 0; }
};

// The pad was taken away by one script thread of the game and only that thread can give it back. When the thread is gone (a
// save was loaded, its mission ended) the release never came, and F5 did not open again until the game was started anew.
// GUESS: how long it is waited for. The debt stays noted: the thread pays it should it run again after all.
struct OwnerWait {
    static constexpr uint64_t gone_ms = 10000;
    static constexpr uint32_t gone_ticks = 120;
    uint64_t since = 0;
    uint32_t others = 0;
    void rest() { since = 0, others = 0; }  // the thread ran, or the game is loading: counted from the beginning
    bool gone(uint64_t now)  // another thread runs the mod
    {
        if (!since)
            since = now ? now : 1;
        ++others;
        return now - since >= gone_ms && others >= gone_ticks;
    }
};

// A jump at the start of a game routine and where it leads. The forms seen in other mods' public source:
//   E9 rel32                   five bytes (VISE's own hook, MinHook)
//   FF 25 00000000 <address>   fourteen bytes (Kerosene, Villain Wear, Modmee), rest filled with 90
// LEN: the bytes the jump itself takes. Behind it only the routine's own bytes or a filling of 90 / CC are taken: anything
// else is code this mod does not know. ORIG: the routine's own first N bytes.
struct Jump {
    uint64_t to = 0;
    uint32_t len = 0;
    explicit operator bool() const { return len != 0; }
};
inline Jump jump_at(const uint8_t* now, const uint8_t* orig, uint32_t n, uint64_t site)
{
    Jump j{};
    if (n >= 5 && now[0] == 0xE9) {
        int32_t rel = 0;
        for (int i = 0; i < 4; ++i)
            rel |= static_cast<int32_t>(static_cast<uint32_t>(now[1 + i]) << (8 * i));
        j = {site + 5 + static_cast<uint64_t>(static_cast<int64_t>(rel)), 5};
    } else if (n >= 14 && now[0] == 0xFF && now[1] == 0x25 && !(now[2] | now[3] | now[4] | now[5])) {
        for (int i = 0; i < 8; ++i)
            j.to |= static_cast<uint64_t>(now[6 + i]) << (8 * i);
        j.len = 14;
    } else
        return {};
    uint32_t own = n;  // from here on the routine's own bytes stand
    while (own > j.len && now[own - 1] == orig[own - 1])
        --own;
    for (uint32_t i = j.len; i < own; ++i)
        if ((now[i] != 0x90 && now[i] != 0xCC) || now[i] != now[j.len])
            return {};
    return j;
}

}  // namespace steady

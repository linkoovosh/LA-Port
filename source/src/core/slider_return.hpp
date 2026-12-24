#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace modmee {
// Whose is a body control right now, the player's or the game's? One of these per body (#29, #36, #55).
//
// While the game dresses a body (a load, a mission's start, the first second of F5's copy) it writes the body's values
// two or three times, a moment apart, and then leaves them alone. Up to 0.41.2 that counted as an animation: the
// control was the game's until the game was started again, so sliders went back for the rest of the session. Here:
//  - The third read in a row that is not ours (or the second, `pause` later) hands the control to the game, as before,
//    so an animated one is held no longer than it was.
//  - A value that has then stood still for `quiet` is asked for again, with one write. One that keeps moving is an
//    animation and is not.
//  - Taken back within `stood` of that write, it is asked for later, `asks` times after a dress.
//  - `purse`: the writes that no dress explains. It fills up only while our value stands on the body, so two sides
//    that take turns run it empty whatever their rhythm is. Then the game has the control until a fresh start: no
//    fight is endless.
// A fresh start is a new object: a load is over, F5 opens, another character is played, a shower or sleep is over, the
// game has made a new body.
struct SliderReturn {
    enum class Turn { Write, Same, Given, Waiting };  // Waiting: the game's for now, asked for soon
    static constexpr float same = 1e-4f;
    static constexpr double quiet = 0.55;
    static constexpr double pause = 0.05;
    static constexpr double unseen = 0.5;  // not looked at for this long: what stands there now is no answer to our last write
    static constexpr double stood = 2.0;
    static constexpr int asks = 3;
    static constexpr int moving = 8;       // so many new values of the game's while it has the control: animated
    static constexpr double purse = 40, refill = 0.5;  // a write for every two seconds ours stood

    struct Control {
        float game = 0, ours = 0;
        double at = -1, set = -1, back = -1;  // last looked at, last written, last won back by asking
        double still = 0, due = 0;            // the game's value stands since; not asked before
        double left = purse;
        uint64_t dress = 0;
        int n = 0, vain = 0, moves = 0;
        bool given = false, asked = false;
        bool tried = false;  // asked for since the game took it, and it kept it
    };
    std::unordered_map<uint32_t, Control> controls;  // only controls the game has set back at least once
    // What happened since the last report: one line in the log for a whole pass.
    struct News {
        int handed = 0, asked = 0, back = 0, stays = 0;
        uint32_t id = 0;
        float game = 0, ours = 0;
        bool any() const { return handed || asked || back || stays; }
    } news;

    bool knows(uint32_t id) const { return controls.count(id) != 0; }
    bool given(uint32_t id) const
    {
        const auto it = controls.find(id);
        return it != controls.end() && it->second.given;
    }
    // The game has it for now and is not asked again yet. F5's copy is not finished before that; a control asked for in
    // vain no longer holds it up, the later asks go on behind it.
    bool open(uint32_t id) const
    {
        const auto it = controls.find(id);
        return it != controls.end() && it->second.given && !it->second.tried;
    }
    size_t given() const
    {
        return static_cast<size_t>(std::count_if(controls.begin(), controls.end(), [](const auto& c) { return c.second.given; }));
    }
    void forget(uint32_t id) { controls.erase(id); }

    // One look at one control. `dress`: any number that changes when this body has been dressed. `loading`: an outfit
    // of ours is on its way and will set the values back once more, so nothing is asked before it is on.
    Turn step(uint32_t id, bool has, float game, float ours, double now, uint64_t dress, bool loading)
    {
        const bool is_ours = has && std::fabs(game - ours) <= same;
        auto it = controls.find(id);
        if (it == controls.end()) {
            if (is_ours)
                return Turn::Same;
            it = controls.emplace(id, Control{}).first;
            it->second.ours = ours;
            it->second.dress = dress;
        }
        Control& c = it->second;
        if (c.at == now)  // the hold of every frame and the full pass see the same tick
            return c.given ? Turn::Given : Turn::Same;
        const bool away = c.at >= 0 && now - c.at > unseen;
        if (std::fabs(c.ours - ours) > same) {  // another value is wanted: a slider was moved, another look
            c = Control{};
            c.ours = ours;
            c.dress = dress;
        }
        c.at = now;
        const bool dressed = c.dress != dress;
        c.dress = dress;
        if (c.given)
            return taken(c, id, is_ours, game, now, dressed, away, loading);
        if (is_ours) {
            c.n = 0;
            return Turn::Same;
        }
        if (c.set >= 0)
            c.left = std::min(purse, c.left + refill * (now - c.set));
        if (dressed || away)
            c.n = 0;
        if (!dressed)
            c.left -= 1;
        ++c.n;
        if (c.left >= 0 && c.n < 3 && !(c.n == 2 && now - c.set >= pause)) {
            c.set = now;
            return Turn::Write;
        }
        const bool soon = !dressed && c.back >= 0 && now - c.back < stood;
        c.given = true;
        c.tried = false;
        c.n = 0;
        c.game = game, c.still = now;
        c.vain = soon ? c.vain + 1 : 0;
        c.due = now + wait(c);
        tell(news.handed, c, id);
        return may_ask(c) ? Turn::Waiting : Turn::Given;
    }

private:
    static bool may_ask(const Control& c) { return c.vain < asks && c.moves < moving && c.left >= 1; }
    static double wait(const Control& c) { return quiet * (1 << std::min(c.vain, asks)); }
    void tell(int& count, const Control& c, uint32_t id)
    {
        ++count;
        news.id = id, news.game = c.game, news.ours = c.ours;
    }
    Turn won(Control& c, uint32_t id, double now)
    {
        c.given = c.asked = false;
        c.n = 0;
        c.set = c.back = now;
        tell(news.back, c, id);
        return Turn::Same;
    }
    // The game has the control.
    Turn taken(Control& c, uint32_t id, bool is_ours, float game, double now, bool dressed, bool away, bool loading)
    {
        const bool could = may_ask(c);
        if (c.asked) {  // the answer to the write of an earlier tick
            if (is_ours)
                return won(c, id, now);
            c.asked = false;
            if (!away)
                ++c.vain, c.tried = true;
            c.due = now + wait(c);
        }
        if (std::fabs(game - c.game) > same) {
            c.game = game, c.still = now;
            if (!dressed)
                ++c.moves;
        } else if (away)
            c.still = now;
        if (dressed)
            c.vain = 0, c.due = now + quiet;
        if (!may_ask(c)) {
            if (could)
                tell(news.stays, c, id);
            return Turn::Given;
        }
        if (loading || now < c.due || now - c.still < quiet)
            return Turn::Waiting;
        if (is_ours)  // the game has put the same value there itself
            return won(c, id, now);
        c.asked = true;
        c.left -= 1;
        c.set = now;
        tell(news.asked, c, id);
        return Turn::Write;
    }
};
}

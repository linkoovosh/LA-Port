#pragma once
#include <algorithm>

// An eye colour somebody chose is asked for again (0.42.4, #138; modmee.ini: eye_again).
//
// The game builds a character's eyes anew with every change of the look: clothes, a mask, glasses, the other character, a
// load, somebody else's look. Up to 0.42.3 each of these gave the colour one try. When that try came too early, or the game
// wrote its own texture a moment later, or the new eyes came while Modmee was still dressing, the colour was given up and
// nothing asked for it again: in players' logs it was gone for 15 seconds to 12 minutes, until something else happened.
//
// Now a colour that came off, and a try that failed for a reason that passes, is followed by another try after a pause that
// grows, eight times at most. The count starts anew when the look changes again, or after the colour had stayed on for a
// while. So Modmee and the game never take turns without an end: a colour the game takes off every time from the same eyes
// is left alone after eight tries. And a look that is built all the time gets twenty tries in a row, then one in five seconds.
namespace modmee {
struct EyeAgain {
    static constexpr double PAUSE[] = {0.15, 0.6, 1.5, 3, 6, 12, 20, 30};  // s before each try, 73 s in all
    static constexpr int MOST = int(sizeof PAUSE / sizeof *PAUSE);
    static constexpr double STAYED = 8;             // s on the eyes: the next loss begins with the short pause again
    static constexpr double IN_A_ROW = 20, ONE = 5; // tries in a row at most, however often the look changes; s until there is one more
    int tries = 0;           // planned since the look changed
    double at = -1;          // when the next try is due; < 0: none
    double on = -1;          // since when the colour is on the eyes; < 0: it is not
    double left = IN_A_ROW;  // tries that were left at `spent`
    double spent = 0;        // when the last one began

    double may(double now) const { return std::min(IN_A_ROW, left + (now - spent) / ONE); }
    bool due(double now) const { return at >= 0 && now >= at && may(now) >= 1; }
    // A try begins, planned here or asked for by an event.
    void begin(double now)
    {
        left = std::max(0., may(now) - 1);
        spent = now;
        at = -1;
    }
    // The colour came off, or a try failed for a reason that passes. false: no more tries until the look changes.
    bool lost(double now)
    {
        if (on >= 0 && now - on >= STAYED) tries = 0;
        on = at = -1;
        if (tries >= MOST) return false;
        at = now + PAUSE[tries++];
        return true;
    }
    // The look changed: what failed before may go now. soon: a try within half a second (no other event asks for one).
    void look(double now, bool soon)
    {
        tries = 0;
        if (soon && (at < 0 || at > now + 0.4)) at = now + 0.4;
    }
    void is_on(double now)
    {
        if (on < 0) on = now;
        at = -1;
    }
};
}  // namespace modmee

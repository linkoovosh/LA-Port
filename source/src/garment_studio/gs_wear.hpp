#pragma once
// Modmee Garment Studio: what a Wear did, kept for F5 (0.41.2).
// A Wear is asked for while F5 is open and done when F5 closes (garment_studio.inc world_tick). Until 0.41.1 only the
// last outcome was kept, it showed only inside Custom clothing, and some outcomes wrote no modmee.log line, so a Wear
// that did nothing could look like a Wear that never ran. Here every outcome is kept (the newest three) with whether it
// failed; garment_studio.inc shows them on the Clothes page and in Custom clothing the next time F5 opens, and writes
// each one to modmee.log as it happens.
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace mgs::wear {

struct Notes {
    struct N {
        std::string text;
        bool bad = false;
    };
    std::vector<N> v;
    bool seen = false;  // shown on the Clothes page while F5 was open: dropped when F5 closes again

    void add(std::string text, bool bad)
    {
        if (text.empty())
            return;
        v.erase(std::remove_if(v.begin(), v.end(), [&](const N& n) { return n.text == text; }), v.end());
        v.push_back(N{std::move(text), bad});
        if (v.size() > 3)
            v.erase(v.begin(), v.end() - 3);
        seen = false;
    }
    bool empty() const { return v.empty(); }
    bool bad() const
    {
        return std::any_of(v.begin(), v.end(), [](const N& n) { return n.bad; });
    }
    std::string text() const
    {
        std::string s;
        for (const auto& n : v)
            s += (s.empty() ? "" : " ") + n.text;
        return s;
    }
    void clear()
    {
        v.clear();
        seen = false;
    }
};

// A Wear waits while the studio's tick is held (plugin.cpp: the game loads or saves, a cutscene, an imported character
// switched in or shown). Until 0.41.1 it waited without a word. note(): the note for it, once per reason while F5 is
// closed; empty = nothing new. ran(): the tick ran again (the next hold is noted again).
struct Wait {
    std::string why;
    std::string note(size_t pending, bool f5_open, const std::string& reason)
    {
        if (!pending || f5_open) {
            why.clear();
            return {};
        }
        if (why == reason)
            return {};
        why = reason;
        return std::string(pending == 1 ? "Waiting to put on your garment" : "Waiting to put on your garments") + " while " + reason +
               "; it goes on when that ends.";
    }
    void ran() { why.clear(); }
};

// A Wear's 30 s for a short transition at the close (import_ui.inc iu::busy: the editor's copy, which leaves in the
// pass after the close, or the wardrobe's put-on on its way) count from when F5 closed. 0.41.2, a bug until 0.41.1:
// they counted from the press of Wear, which is made while F5 is open, so a Wear pressed 30 s or more before F5 closed
// was dropped in the first pass after the close ("Not worn: Wait for free roam with Layered fit enabled.") - the copy
// still stands then. asked: Wear pressed; closed: the first pass that saw F5 closed.
inline bool may_wait(double asked, double closed, double now, double budget = 30.0)
{
    return now - std::max(asked, closed) < budget;
}

// A Wear waits while a put-on asked before it is still on its way. The game takes one outfit request at a time here
// (plugin.cpp dress(): a new request replaces one that waits), and each put-on is built from the body as it is when
// asked, so a Wear asked in between drops the other put-on or is dropped or taken off by it (garment_studio.inc
// put_on_its_way):
// - always (0.41.2, a bug until 0.41.1): the put-on of a Wear before it - of two Wears in one F5 visit only the
//   second went on;
// - GUESS (ini wear_waits=1, 0 = as 0.41.1): Modmee's own put-ons for the close (the changed set, the look, the
//   original outfit).
// At most `cap` s from its first wait; then it goes on anyway.
struct Hold {
    enum Step { Go, Wait, Capped };
    bool on = false;   // it has waited
    double since = 0;  // its first wait
    std::string why;   // the reason last written to modmee.log
    // busy: what is still on its way (empty: nothing). fresh: a reason not written yet (one modmee.log line each)
    Step step(const std::string& busy, double now, double cap, bool& fresh)
    {
        fresh = false;
        if (busy.empty())
            return Go;
        if (!on)
            on = true, since = now;
        if (now - since >= cap)
            return Capped;
        fresh = why != busy;
        why = busy;
        return Wait;
    }
};

// Looks at a garment that went on with its own picture (garment_studio.inc picture_look, GUESS garment_picture=1): 5, 10 and
// 15 s after the put-on, while the game still loads its files and its picture. Nothing is put on again but once, from the
// plain kit, when the piece is there at the third look and shows something else.
struct Looks {
    enum Step { Again, Shown, Gone, Unknown, Plain };
    int n = 0;
    // on: the played body still wears the piece. drawn: 1 its own picture, 0 another or nothing, -1 cannot be read
    Step step(bool on, int drawn)
    {
        if (!on)
            return Gone;
        if (drawn > 0)
            return Shown;
        if (++n < 3)
            return Again;
        return drawn < 0 ? Unknown : Plain;
    }
};

// The one look a few seconds after a put-on (a look only: nothing is put on again - the owner's no-polling rule).
// worn: the pieces the played body wears now. Empty: the import is still on.
inline std::string after_put(const std::vector<uint32_t>& worn, uint32_t item, const std::string& label, const std::string& lead)
{
    if (std::find(worn.begin(), worn.end(), item) != worn.end())
        return {};
    return "Not worn: '" + label + "' went on " + lead + ", but the game took it off again within seconds. See modmee.log.";
}

}  // namespace mgs::wear

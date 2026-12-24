// ------------------------------------------------------------------------------------------------
// core/redress.hpp (0.41.2) - three rules for a game re-dress while a person's look is on (pure: no game, no natives).
//
// Report 12-20 (LMB 0.7.0; Jason with Raymond's look, Lucia with Sam's): the character not played went back to the
// game's own look whenever clothes changed on the played one, until the player switched to them; Jason lost
// Raymond's hair. Two causes in the code:
//
// 1. OwnTargets (GUESS LMB-C, ini own_target=1). The dress gate (dressgate.inc gt_cb) told a put-on of the mod's own
//    from the game's by one process-wide count (g_gt_own). While any put-on of the mod's own was under way, on any
//    thread and for any ped, a re-dress of the main character not played was taken for the mod's own and dropped
//    before it was counted. The fix for the character not played (companion_tick) runs only on a counted re-dress,
//    so nothing put the selected look back. Now each put-on also says which ped it is for. A re-dress of another ped
//    in that time is the game's and is counted. A put-on whose ped cannot be told counts for every ped, as before.
//
// 2. Turn and count_drops (GUESS LMB-H, ini look_redress=1). Jason's whole look (other_look.inc) counts a piece of
//    the look that went off "by itself" (12-09: two of Cal's pieces came and went every few seconds). At the second
//    going the piece is not put back until the next load. A hat or glasses from the item wheel, or the game's own
//    outfit going on, take the hair of the look off too, and that was counted as well: Raymond's hair stayed off
//    after the second clothing change. Now a pass where pieces on him that are not the look's changed is a
//    re-dress. A piece of the look that came or went with it is put back and not counted.
//
// 3. stock_hair_shown and without (GUESS LMB-J, ini companion_hair=1). Same video, 65-68 s: after the swap to Lucia,
//    the companion Jason showed Raymond's face and hoodie with Jason's own short stock hair. The companion's check
//    (creator.inc CompanionChoice::valid) reads head and body only, so that row passed as "the look is on"; and when
//    the look was put together again, story_style took the stock cut as his native cut and it replaced the look's
//    hair. Now, while the look has a hair of its own and the only hair shown is the stock cut, the look is not on yet,
//    and the stock cut is not offered as the native one.
//
// All three are GUESSES: made from the code, the player's video and LMB's sources, not tried in the game. 0 in
// modmee.ini gives back 0.41.1's behaviour.
//
// 4. Echo (0.42.0): the game's second call for an outfit the mod has just put on, see the class below.
// 5. Steps (GUESS, 0.42.1, ini start_dress=1): a dress the game does in two steps while it loads, see the class below.
// ------------------------------------------------------------------------------------------------
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace redress {

// The peds the mod's own put-ons are for while they are under way (any thread).
class OwnTargets {
public:
    static constexpr int N = 8;
    static constexpr int NONE = -2;   // not claimed (own_target=0): release does nothing
    static constexpr int BLIND = -1;  // the ped is not known: covers every ped until released
    // A put-on begins: >= 0 the slot that holds its ped; BLIND when the ped is not known or every slot is taken.
    int claim(uintptr_t ped)
    {
        if (ped)
            for (int i = 0; i < N; ++i) {
                uintptr_t free = 0;
                if (slot_[i].compare_exchange_strong(free, ped))
                    return i;
            }
        blind_.fetch_add(1);
        return BLIND;
    }
    // The put-on is over.
    void release(int s)
    {
        if (s >= 0 && s < N)
            slot_[s].store(0);
        else if (s == BLIND)
            blind_.fetch_sub(1);
    }
    // May a re-dress of this ped now be one of the mod's own put-ons?
    bool covers(uintptr_t ped) const
    {
        if (blind_.load() > 0)
            return true;
        for (const auto& s : slot_)
            if (ped && s.load() == ped)
                return true;
        return false;
    }

private:
    std::atomic<uintptr_t> slot_[N] = {};
    std::atomic<int> blind_{0};
};

// The gate's view of a re-dress of the main character not played (gt_cb, #17): true = the game's (counted, and the
// selected look is put back on them), false = the mod's own (left as it is).
// own: put-ons of the mod's own under way; targeted: own_target=1; covered: OwnTargets::covers(that ped).
inline bool other_is_game(int own, bool targeted, bool covered)
{
    if (own == 0)
        return true;  // nothing of the mod's own under way: the game's (as in 0.41.1)
    return targeted && !covered;  // 0.41.1 dropped every one of these
}

// A loop guard for the put-backs of the character not played (companion_tick): at most `max` in `window` seconds.
// If the game answers each put-back with a re-dress of its own, the two would otherwise take turns without end.
struct Budget {
    static constexpr int max = 6;
    static constexpr double window = 30.0;
    double at[max] = {};
    unsigned n = 0;
    bool said = false;
    bool full(double now) const { return n >= unsigned(max) && now - at[n % max] < window; }
    void note(double now)
    {
        at[n % max] = now;
        ++n;
        said = false;
    }
};

// Jason's whole look: was this pass a re-dress? `others` are the pieces on him that are not the look's (his clothes,
// his own pieces); a change of them since the last pass is one.
class Turn {
public:
    bool step(std::vector<uint32_t> others)
    {
        std::sort(others.begin(), others.end());
        others.erase(std::unique(others.begin(), others.end()), others.end());
        const bool turned = known_ && others != seen_;
        seen_ = std::move(others);
        known_ = true;
        return turned;
    }
    void reset()
    {
        seen_.clear();
        known_ = false;
    }

private:
    std::vector<uint32_t> seen_;
    bool known_ = false;
};

// One pass of the whole look's count of pieces gone by themselves (other_look.inc, 12-09): each going of a piece the
// look showed is counted once; the second going makes it flaky (not put back until the next load). off(h): the piece
// is asked for and not on him. With turned, a piece that went is noted as gone but not counted (*spared counts them).
// Returns the pieces made flaky by this pass.
template <class Off>
std::vector<uint32_t> count_drops(const std::vector<uint32_t>& shown, std::vector<uint32_t>& flaky, std::map<uint32_t, int>& drops,
                                  std::vector<uint32_t>& drop_seen, bool turned, Off off, int* spared = nullptr)
{
    std::vector<uint32_t> made;
    auto is_flaky = [&](uint32_t h) { return std::find(flaky.begin(), flaky.end(), h) != flaky.end(); };
    for (uint32_t h : shown) {
        const bool gone = !is_flaky(h) && off(h);
        const auto it = std::find(drop_seen.begin(), drop_seen.end(), h);
        if (gone && it == drop_seen.end()) {
            drop_seen.push_back(h);
            if (turned) {
                if (spared)
                    ++*spared;
                continue;
            }
            if (++drops[h] >= 2) {
                flaky.push_back(h);
                made.push_back(h);
            }
        } else if (!gone && it != drop_seen.end())
            drop_seen.erase(it);
    }
    return made;
}

// ------------------------------------------------------------------------------------------------
// 3. GUESS LMB-J (ini companion_hair=1): the hair of the look on the character not played (creator.inc
//    CompanionChoice::complete and style_native; dressgate.inc companion_tick and companion_answer). hair and stock
//    are tests of one item: "a hair piece" and "this character's own stock cut".

// True when the look has a hair of its own (one that is not the stock cut) and the only hair shown is the stock cut.
// False when no hair is shown (a hat or an outfit can take it), when any other hair is shown (the look's own, or a
// barber cut the game put on), and when the look has no hair of its own or only the stock cut (0.41.1: nothing to keep).
template <class Row, class Hair, class Stock>
bool stock_hair_shown(const Row& look, const Row& shown, Hair hair, Stock stock)
{
    if (std::none_of(look.begin(), look.end(), [&](const auto& i) { return hair(i) && !stock(i); }))
        return false;
    bool stocked = false;
    for (const auto& i : shown) {
        if (!hair(i))
            continue;
        if (!stock(i))
            return false;
        stocked = true;
    }
    return stocked;
}

// The row without the pieces stock says are the stock cut (order kept).
template <class Row, class Stock>
Row without(Row row, Stock stock)
{
    row.erase(std::remove_if(row.begin(), row.end(), stock), row.end());
    return row;
}

// ------------------------------------------------------------------------------------------------
// 4. Echo (0.42.0). Reports #107, #99 and #103: a hat, glasses or a mask from the item wheel went on only at the second
//    press, or never. The logs of three players show why. When a pick's files are not in yet, the gate keeps the worn
//    outfit on and lets the new one follow. 10 to 35 ms later the game dresses the person once more, with the very
//    collection it was just given. That second call was taken for a new wish of the game: it raised the dress count,
//    and the outfit on its way was dropped as out of date. All 15 presses with such a second call were lost; the 24
//    without one went on within 0.21 s. The same call follows the mod's own put-ons (Reset, Wear, closing the
//    editor), which then never counted as settled.
//
//    The class remembers what was handed over or put on, per person. The same 12 bytes asked for the same person
//    within `window` are that second call: the game dresses them as before, and nothing else happens. Any other
//    request for that person forgets the rows, so a real change of clothes is never taken for one.
//    window is shorter than the 0.55 s the body controls wait after a dress, so they always run after the last one.
class Echo {
public:
    static constexpr int N = 16;
    static constexpr double window = 0.5;
    void put(uintptr_t ped, const uint8_t* look12, double now)
    {
        const Hold hold(busy_);
        if (!hold.on || !ped)
            return;
        Row* to = &rows_[0];
        for (auto& r : rows_) {
            if (r.ped == ped && !std::memcmp(r.look, look12, sizeof(r.look))) {
                to = &r;
                break;
            }
            if (to->ped && (!r.ped || r.at < to->at))
                to = &r;  // an empty row, or the oldest one
        }
        to->ped = ped;
        to->at = now;
        std::memcpy(to->look, look12, sizeof(to->look));
    }
    bool is(uintptr_t ped, const uint8_t* look12, double now)
    {
        const Hold hold(busy_);
        if (!hold.on || !ped)
            return false;
        for (const auto& r : rows_)
            if (r.ped == ped && now - r.at < window && r.at - now < window && !std::memcmp(r.look, look12, sizeof(r.look)))
                return true;
        return false;
    }
    void clear(uintptr_t ped)
    {
        const Hold hold(busy_);
        if (!hold.on)
            return;
        for (auto& r : rows_)
            if (r.ped == ped)
                r = {};
    }

private:
    struct Row {
        uintptr_t ped = 0;
        double at = 0;
        uint8_t look[12] = {};
    };
    // Dress calls come from several of the game's threads. Never waited for: a call that finds the rows in use goes on
    // as if there were none (as before 0.42.0).
    struct Hold {
        std::atomic_flag& flag;
        bool on = false;
        explicit Hold(std::atomic_flag& f) : flag(f)
        {
            for (int i = 0; i < 256 && !on; ++i)
                on = !flag.test_and_set(std::memory_order_acquire);
        }
        ~Hold()
        {
            if (on)
                flag.clear(std::memory_order_release);
        }
        Hold(const Hold&) = delete;
        Hold& operator=(const Hold&) = delete;
    };
    std::atomic_flag busy_ = ATOMIC_FLAG_INIT;
    Row rows_[N];
};

// ------------------------------------------------------------------------------------------------
// 5. Steps (GUESS, 0.42.1, ini start_dress=1). Report #125, a player's log of 0.41.2: after both of two game starts the
//    game never dressed Jason again. The gym locker then changed only Lucia, and Jason did not take over what Lucia put
//    on at the item wheel. "Repair Jason body", a put-on of the mod's own, ended it.
//
//    The game puts some outfits on in two steps (Jason's, in every log so far): it calls its dress routine, and 10 to
//    150 ms later once more, marked as forced and with the same 12 bytes. Only that second call puts the outfit on. In
//    both starts the mod's outfit was still loading at the first step, which was left to the game, and in by the second,
//    which got the mod's. In four other starts of that player both steps were left to the game: Jason stayed dressable.
//
//    Certain, from the game's own code: the first step lists the person as a user of its outfit, and the second takes
//    them off the list of the outfit it is given. Given another one, the first outfit keeps them on its list.
//    Not known: why that ends the dressing of Jason. The same swap in free play did no harm in the logs of eight
//    players. So the rule is kept to where it did: while the game loads (loading screen, black screen or a fade to
//    black) the second step keeps what the first one got, and the mod's outfit follows from its tick, the way it does
//    whenever its files are late.
//
//    Used under the gate's lock only.
class Steps {
public:
    static constexpr double window = 1.0;  // the longest time between two steps in the logs is 0.15 s
    // A call of the game's for the played character. second: it is marked as forced. loading: the game loads now.
    // True: the second step of a dress that belongs to a load.
    bool in_load(uintptr_t ped, const uint8_t* look12, bool second, bool loading, double now)
    {
        if (second)
            return loading || (loading_ && ped && ped == ped_ && now - at_ < window && at_ - now < window &&
                               !std::memcmp(look_, look12, sizeof look_));
        ped_ = ped;
        at_ = now;
        loading_ = loading;
        std::memcpy(look_, look12, sizeof look_);
        return false;
    }

private:
    uintptr_t ped_ = 0;
    double at_ = 0;
    bool loading_ = false;
    uint8_t look_[12] = {};
};

}  // namespace redress

#pragma once
#include <utility>
// Value-only delivery protocol. The host owns native resources, advances
// the owner key on replacement, and supplies observations and deadlines.
namespace modmee {
enum class Phase { Idle, Loading, AwaitingRead, Matched, Diverged, Failed };
enum class Evidence { Pending, Match, Mismatch };

template<class Key, class Draft>
class Delivery {
    Key owner{};
    Draft draft{};
    Phase phase=Phase::Idle;
public:
    const Key& key() const { return owner; }
    const Draft& expected() const { return draft; }
    Phase state() const { return phase; }
    bool loading() const { return phase==Phase::Loading; }
    bool awaiting() const { return phase==Phase::AwaitingRead; }
    void reset() { *this={}; }
    void begin(Key id, Draft request) {
        owner=id;
        draft=std::move(request);
        phase=Phase::Loading;
    }
    bool accept(Key id, bool ok) {
        if (!loading() || !(owner==id)) return false;
        phase=ok ? Phase::AwaitingRead : Phase::Failed;
        return true;
    }
    // Returns true exactly once, to authorize the commit. A delayed
    // callback for an older key cannot fail or commit a newer draft.
    bool observe(Key id, Evidence result) {
        if (!awaiting() || !(owner==id) || result==Evidence::Pending) return false;
        phase=result==Evidence::Match ? Phase::Matched : Phase::Diverged;
        return phase==Phase::Matched;
    }
};

inline Evidence readback(bool matches, bool expired) {
    return matches ? Evidence::Match : expired ? Evidence::Mismatch : Evidence::Pending;
}
}

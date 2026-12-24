#pragma once
#include <cstdint>

// Script-thread values only. UI events copy the sequence, never a pointer.
// Reopening the editor on the same actor is a new visit.
namespace appearance {
struct Owner {
    uintptr_t actor;
    uint32_t who, load;
    double visit;
    bool copy;
    bool operator==(const Owner&) const = default;
};

inline uint64_t next_sequence() {
    static uint64_t value = 0;
    return ++value;
}

struct Preview {
    Owner owner{};
    uint64_t sequence{};
    static Preview begin(Owner target) { return {target, next_sequence()}; }
    bool current(Owner now) const { return sequence && owner == now; }
};

// A loading button and an Apply button can occupy the same row. Only a
// successful readback creates an Apply receipt. Repeated matching reads are
// idempotent. A mismatch invalidates the receipt even on the same actor.
class VerifiedPreview {
    Preview draft{};
    uint64_t receipt{};
public:
    void begin(Owner target) { draft = Preview::begin(target); receipt = 0; }
    const Preview& snapshot() const { return draft; }
    bool current(Owner now) const { return draft.current(now); }
    void observe(bool matched) {
        if (!matched || !draft.sequence) receipt = 0;
        else if (!receipt) receipt = next_sequence();
    }
    bool verified() const { return receipt != 0; }
    uint64_t apply_id() const { return receipt ? receipt : draft.sequence; }
    uint64_t cancel_id() const { return draft.sequence; }
};

// The same hair card or slider can reappear after a load. A model/row hash
// alone cannot distinguish an old click from one on the new actor.
class ViewSession {
    Preview visible{};
    bool cross{};
public:
    uint64_t observe(Owner now, bool otherBody) {
        if (!visible.current(now) || cross != otherBody) {
            visible = Preview::begin(now);
            cross = otherBody;
        }
        return visible.sequence;
    }
};

// Only a successful submission for the same character, load and visit
// suppresses another refresh. Renderer loss invalidates presentation alone.
struct Presentation {
    Owner owner{};
    bool pending=false;
    bool active() const { return owner.actor!=0; }
    bool due(Owner now) const { return active() && (pending || !(owner==now)); }
    void record(Owner now,bool sent) { owner=now; pending=!sent; }
};

enum class FaceAction { Check, Keep, Cancel };
enum class FaceEffect { Continue, Commit, Restore, RestoreOtherSet, Abandon };

inline FaceEffect face_action(FaceAction action, Preview session, Owner now,
                              bool npc, bool otherSet, bool samePage, bool ownsDraft) {
    if (npc || !ownsDraft || session.owner.who != now.who) return FaceEffect::Abandon;
    if (otherSet) return FaceEffect::RestoreOtherSet;
    if (!samePage || !session.current(now) || action == FaceAction::Cancel) return FaceEffect::Restore;
    return action == FaceAction::Keep ? FaceEffect::Commit : FaceEffect::Continue;
}
}

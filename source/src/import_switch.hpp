#pragma once
#include "appearance_session.hpp"

namespace appearance {
// The module callback runs synchronously. After Start, cancellation must
// continue stepping the module in drain mode until it releases its resources.
class ImportSwitch {
public:
    enum class Mode { Model, SeparateBody };
    enum class Phase { Idle, Waiting, Running, Draining };
    struct Slot {
        int index;
        uint32_t kit;
        bool operator==(const Slot&) const = default;
    };
    struct Target {
        uintptr_t actor;
        uint32_t character, load;
        Slot slot;
        bool operator==(const Target&) const = default;
    };

    Mode mode() const { return requested; }
    bool pending() const { return phase == Phase::Waiting; }
    bool running() const { return phase == Phase::Running || draining(); }
    bool draining() const { return phase == Phase::Draining; }
    bool busy() const { return phase != Phase::Idle; }
    uint64_t sequence() const { return serial; }
    bool matches(Target now) const { return busy() && target == now; }
    bool accepts(Target now) const { return phase == Phase::Running && matches(now); }
    // The slot has synchronously confirmed retirement or parked its
    // single verified request. Keep the same UI ticket and cancellation.
    bool resume(Target now,bool interruptedBySave) {
        if (!running() || !matches(now) || resumed || cancelledByUser ||
            (draining() && !interruptedBySave)) return false;
        phase=Phase::Waiting;
        resumed=true;
        return true;
    }
    bool arm(Target next, Mode mode = Mode::Model) {
        if (busy() || !next.actor || !next.character || !next.slot.kit ||
            next.slot.index < 0 || next.slot.index >= 8) return false;
        target = next;
        requested = mode;
        serial = next_sequence();
        phase = Phase::Waiting;
        return true;
    }
    bool start(Target now) {
        if (!pending() || !matches(now)) return false;
        phase = Phase::Running;
        return true;
    }
    void cancel(bool forSave=false) {
        if(!forSave)cancelledByUser=true;
        if (pending()) finish();
        else if (running()) phase = Phase::Draining;
    }
    void finish() {
        target = {};
        serial = 0;
        resumed=cancelledByUser=false;
        phase = Phase::Idle;
    }
private:
    Mode requested = Mode::Model;
    Phase phase = Phase::Idle;
    Target target{};
    uint64_t serial = 0;
    bool resumed=false,cancelledByUser=false;
};
}

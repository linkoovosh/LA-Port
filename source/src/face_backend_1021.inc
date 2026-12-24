// Script thread. All offsets and native calls for the sculptor's position
// stream live here. Header validation, renderer discovery and the callbacks
// remain private to the 1.0.2.1 primitives in facemesh and face_display.
#include "appearance_session.hpp"
struct FaceBackend1021 {
    using Words = std::vector<uint64_t>;
    enum class Result { Stale, Fault, Written };
    static appearance::Owner current() {
        return {player_ptr(), g_subj.on ? g_subj.who : g_who_played, g_load_over_gen,
                g_subj.on ? g_subj.since : 0, g_subj.on};
    }
    const appearance::Owner owner = current();
    const uintptr_t stream;

    explicit FaceBackend1021(const FmHead& head) : stream(head.at) {}
    bool attached(const FmHead& head) const {
        return owner.actor && stream && stream == head.at && current() == owner &&
               fm_ped_head(owner.actor) == stream;
    }
    bool read(const FmHead& head, Words& out) const {
        if (!head.n || head.n!=out.size() || !attached(head)) return false;
        Words observed(head.n);
        if (!fm_read(stream + 0x80, observed.data(), observed.size() * sizeof(uint64_t)) ||
            !attached(head)) return false;
        out.swap(observed);
        return true;
    }
    static Result replace(const FmHead& head, const Words& expected, const Words& next) {
        if (next.size() != head.n || !fm_holds(head, expected)) return Result::Stale;
        if (!fm_write(head.at + 0x80, reinterpret_cast<const uint8_t*>(next.data()),
                      next.size() * sizeof(uint64_t))) return Result::Fault;
        return fm_holds(head,next) ? Result::Written : Result::Stale;
    }
    Result write(const FmHead& head, const Words& next) const {
        if (!attached(head)) return Result::Stale;
        return replace(head, head.mine ? head.cur : head.orig, next);
    }
    bool submit(const FmHead& head, const Words& words) const {
        return attached(head) && fm_present(head, words);
    }
    // A detached stream can only be restored to its original, only while
    // every position is still ours. Never send it a new slider value.
    static bool release(const FmHead& head) {
        if (!head.mine || replace(head, head.cur, head.orig) != Result::Written) return false;
        fm_present(head, head.orig);
        return true;
    }
};

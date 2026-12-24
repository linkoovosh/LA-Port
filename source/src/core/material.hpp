#pragma once
#include <cstdint>

namespace modmee::material {
struct Session {
    uintptr_t actor;
    uint32_t who,load,wardrobe;
    double visit;
    bool editor,npc;
    bool operator==(const Session&) const = default;
};
enum class Result { Stale, Refused, Changed, Unchanged, Applied };

// A native success means the renderer accepted the command. Publish only
// after the same object, design and route report a different material block.
template<class Snapshot,class Current,class Read,class Write>
Result commit(const Snapshot& target,Snapshot& after,Current current,Read read,Write write) {
    Snapshot before;
    if (!current() || !read(before) || before!=target || !current()) return Result::Stale;
    if (!write()) return Result::Refused;
    if (!current() || !read(after) || !current()) return Result::Changed;
    if (after.g!=target.g || after.params!=target.params || after.route!=target.route ||
        after.donor!=target.donor) return Result::Changed;
    return after.offset==target.offset ? Result::Unchanged : Result::Applied;
}
}

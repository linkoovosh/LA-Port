#pragma once
#include <cstddef>

namespace modmee::mesh {
enum class Outcome { Applied, Stale, Reverted, Interrupted };

// A renderer can replace a stream between any pair of operations. Each
// write and reversal must independently prove ownership in its adapter.
template<class Check,class Write,class Undo>
Outcome submit(std::size_t n,Check current,Write write,Undo undo) {
    if (!n) return Outcome::Stale;
    for (std::size_t i=0;i<n;++i)
        if (!current(i)) return Outcome::Stale;
    std::size_t done=0;
    while (done<n && write(done)) ++done;
    bool verified=done==n;
    for (std::size_t i=0;verified && i<n;++i) verified=current(i);
    if (verified) return Outcome::Applied;
    bool reversed=true;
    while (done) if (!undo(--done)) reversed=false;
    return reversed ? Outcome::Reverted : Outcome::Interrupted;
}
}

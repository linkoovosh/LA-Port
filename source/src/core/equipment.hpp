#pragma once
#include "delivery.hpp"
#include <cstdint>
#include <cstddef>

namespace modmee {
// The collection builder takes a mutable list. Only the frozen request is
// evidence of what the editor asked for. A rollback is a separate request.
template<class Row>
class Equipment {
    Delivery<uint64_t,Row> delivery;
    uint64_t generation=0;
    bool rollback=false;
public:
    void start(const Row& wanted, bool restoring=false) {
        rollback=restoring;
        delivery.begin(++generation,wanted);
    }
    const Row& expected() const {return delivery.expected();}
    bool restoring() const {return rollback;}
    bool reading() const {return delivery.awaiting();}
    bool accepted() { return delivery.accept(generation,true); }
    bool verify(const Row& actual) {
        return delivery.observe(generation,readback(actual==expected(),false));
    }
};

// A face may have separate eyes and teeth. Test the effective variant of
// each requested layer without requiring unrelated gear to remain fixed.
template<class Face,class Row,class Place>
bool face_present(const Face& face,const Row& worn,Place place) {
    if (!face.on()) return false;
    for (std::size_t i=0;i<face.pieces.size();++i) {
        auto it=worn.rbegin();
        while (it!=worn.rend() && place(it->h)!=face.places[i]) ++it;
        if (it==worn.rend() || !(*it==face.pieces[i])) return false;
    }
    return true;
}
}

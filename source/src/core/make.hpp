#pragma once
// make.hpp - LinkoArts (fork): whose body a piece without a name is cut for, and what it is a colour of.
// The game keeps one entry per piece; its first state names the mesh it is drawn with. A shirt in twelve colours is twelve
// entries with one mesh, and one of them being in the shops' catalogue (or on a known person) tells the other eleven.
#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>
namespace modmee::make {
enum : uint8_t { MEN = 1, WOMEN = 2 };

struct Entry {
    uint64_t mesh = 0, picture = 0;
    uint32_t place = 0;
};
struct Kin {
    uint8_t sexes = 0;  // MEN | WOMEN: who is known to wear this mesh; 0 nobody
    int named = -1;     // the first piece of the catalogue with it
};
class Index {
  public:
    std::unordered_map<uint32_t, Entry> of;  // piece -> what it is made of

    const Entry* find(uint32_t piece) const {
        const auto it = of.find(piece);
        return it == of.end() ? nullptr : &it->second;
    }
    // `sex` as the catalogue has it: 1 men, 2 women, 0 anyone
    void known(uint32_t piece, int sex, int named) {
        const Entry* e = find(piece);
        if (!e || !e->mesh) return;
        Kin& k = kin_[e->mesh];
        k.sexes |= sex == 1 ? MEN : sex == 2 ? WOMEN : MEN | WOMEN;
        if (k.named < 0) k.named = named;
    }
    Kin kin(uint32_t piece) const {
        const Entry* e = find(piece);
        const auto it = e && e->mesh ? kin_.find(e->mesh) : kin_.end();
        return it == kin_.end() ? Kin{} : it->second;
    }
    void clear() { of.clear(), kin_.clear(); }

  private:
    std::unordered_map<uint64_t, Kin> kin_;
};
// the catalogue's way again: 1 men, 2 women, 0 both
inline uint8_t sex_of(const Kin& k) { return k.sexes == MEN ? 1 : k.sexes == WOMEN ? 2 : 0; }

// How a garment sits on a body (1 a woman's, 2 a man's, 0 not known).
enum class Sits { Well, Uneven, Through };
// `upper`: worn on the chest. A cut that is not a woman's lets a woman's chest through: that is never offered.
inline Sits sits(bool garment, bool upper, bool known, int sex, int body) {
    if (!garment || !body) return Sits::Well;
    if (known && (sex == 0 || (sex == 1 && body == 2) || (sex == 2 && body == 1))) return Sits::Well;
    return upper && body == 1 ? Sits::Through : Sits::Uneven;
}
}  // namespace modmee::make

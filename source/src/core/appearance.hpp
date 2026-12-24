#pragma once
// No game IDs or memory access. The host translates native slots to
// independent appearance layers and supplies value types for each piece.
namespace modmee {
enum class Layer { Other, Head, Upper, Lower, Eyes, Shape, Hair, Dye, Count };
inline const char* label(Layer layer) {
    switch (layer) {
    case Layer::Head: return "head";
    case Layer::Upper: return "upper body";
    case Layer::Lower: return "lower body";
    case Layer::Eyes: return "eyes";
    case Layer::Shape: return "body shape";
    case Layer::Hair: return "hair";
    case Layer::Dye: return "hair colour";
    default: return nullptr;
    }
}
template<class Part>
class Appearance {
    static constexpr unsigned count=static_cast<unsigned>(Layer::Count);
    Part cells[count]{};
    bool present[count]{};
public:
    // For single-occupant slots the last row wins. An absent slot makes
    // no demand. Decorations and multi-part kits have their own rules.
    template<class Row, class Classifier>
    static Appearance resolve(const Row& row,Classifier classify) {
        Appearance out;
        for (const auto& item:row) {
            const auto slot=static_cast<unsigned>(classify(item));
            if (slot==0 || slot>=count) continue;
            out.cells[slot]=item;
            out.present[slot]=true;
        }
        return out;
    }
    Layer difference(const Appearance& seen) const {
        for (unsigned i=1;i<count;++i)
            if (present[i] && (!seen.present[i] || !(cells[i]==seen.cells[i])))
                return static_cast<Layer>(i);
        return Layer::Other;
    }
};
}

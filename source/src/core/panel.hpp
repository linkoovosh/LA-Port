#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace modmee::panel {
// aspect * (2 * midpoint / width - 1) with the panel occupying [0,pw).
inline float camera_ratio(int pw,int height) {
    return pw>0 && height>0 ? static_cast<float>(pw)/static_cast<float>(height) : 0.f;
}

// A logical line can contain several cards and each card can have swatches.
// Every member shares the same measured bounds. Pixel intervals are half open.
struct ImportButton {
    float x,y,w,h;
    bool contains(float px,float py) const {
        return px>=x && px<x+w && py>=y && py<y+h;
    }
};
inline ImportButton import_button(float scale) {
    return {24*scale,188*scale,164*scale,42*scale};
}

// The size that fits the game's window: 1 at 1080 lines.
inline float window_size(int height) { return std::clamp(height/1080.f,.75f,2.5f); }
// The size of everything the editor draws: what fits the game's window times the player's ui_scale (#93).
// At 1 it is the window's own to the last bit. Smaller ends where the small words can still be read. Larger ends at the room
// a 5:4 window always had: narrower than that, the top bar runs into the character's name, and lower the list holds no
// whole card.
inline float size(float window,int width,int height,float scale) {
    if (!(scale==scale)) scale=1.f;  // not a number
    const float least=std::min(window,.5f), most=std::max(window,std::min(width/1350.f,height/740.f));
    return std::clamp(window*std::clamp(scale,.3f,2.f),least,most);
}

struct Range { int first, end; };
class Layout {
    struct Line { int first, top; };
    std::vector<Line> lines;
    std::vector<int> membership;
    int height=0;
    int next(int y) const {
        return static_cast<int>(std::upper_bound(lines.begin(),lines.end(),y,
            [](int px,const Line& l){return px<l.top;})-lines.begin());
    }
    int first(int i) const {
        return i>=static_cast<int>(lines.size()) ? static_cast<int>(membership.size()) : lines[i].first;
    }
public:
    template<class Measure>
    void build(int n,Measure measure) {
        lines.clear();
        membership.clear();
        height=0;
        for (int i=0;i<n;++i) {
            const int h=measure(i);
            if (h>0 || lines.empty()) {
                lines.push_back({i,height});
                height+=std::max(1,h);
            }
            membership.push_back(static_cast<int>(lines.size())-1);
        }
    }
    int top(int row) const {
        return row<0 ? 0 : row>=static_cast<int>(membership.size()) ? height : lines[membership[row]].top;
    }
    int extent(int row) const {
        if (row<0 || row>=static_cast<int>(membership.size())) return 0;
        return top(first(membership[row]+1))-top(row);
    }
    int hit(int y) const { return y<0 || y>=height ? -1 : first(next(y)-1); }
    Range visible(int lo,int hi) const {
        if (hi<=lo || hi<=0 || lo>=height || lines.empty()) return {0,0};
        return {first(std::max(0,next(lo)-1)),first(next(hi-1))};
    }
};

// A frame only becomes interactive after the OS accepted the bitmap.
// An unsuccessful device reset must not spin the renderer every message.
struct Presentation {
    uint32_t version=0;
    uint64_t retry=0;
    int failures=0;
    bool ready=false;
    bool due(uint32_t v,bool dirty,uint64_t now) const {
        return now>=retry && (dirty || !ready || v!=version);
    }
    void complete(uint32_t v,bool ok,uint64_t now) {
        ready=ok;
        if (ok) { version=v; retry=0; failures=0; }
        else {
            failures=std::min(6,failures+1);
            retry=now+(16u<<(failures-1));
        }
    }
};
}

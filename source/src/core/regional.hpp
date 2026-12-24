#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Private editor offsets. The saved data remains the actual individual controls.
// Record the *realized* change so a saturated member comes back exactly at zero.
// Subtract it from the next reading to preserve intervening fine adjustments.
namespace regional {
struct Group {
    // The native profile can contain independent overrides on both inputs.
    // Keep the originals even when a paired slider encodes only their difference.
    struct Pair {
        bool captured=false,hasMore=false,hasLess=false;
        float more=0,less=0,expected=0;
    };
    std::array<Pair,14> original{};
    float amount=0;
    std::array<float,14> applied{};
    float target(bool muscle,int i,float current,float value,float lo,float hi,bool integral=false) {
        // Modmee paired fat order, then muscle order (same as imported slots).
        static constexpr float weights[2][14]={
            {.75f,1,.9f,.55f,.8f,.4f,.85f,.9f,.35f,.55f,.95f,.65f},
            {.9f,.6f,.75f,.8f,1,.75f,.65f,.55f,.5f,1,.9f,1,.75f,.8f}};
        float start=std::clamp(current-applied[i],lo,hi);
        float delta=weights[muscle][i]*value;
        float result=std::clamp(start+(integral?std::round(delta):delta),lo,hi);
        applied[i]=result-start;
        amount=value;
        return result;
    }
};
using State=std::array<Group,2>;
struct Spread {
    int count=0;
    float first=0;
    bool mixed=false;
    void add(float value){
        if(!count++)first=value;
        else if(std::fabs(value-first)>.0001f)mixed=true;
    }
};
}

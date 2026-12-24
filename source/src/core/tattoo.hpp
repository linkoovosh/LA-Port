#pragma once
#include <string>
#include <string_view>
namespace modmee::ink {
enum Area { Head, Front, Back, Arms, Hands, Legs, Feet, Other, Count };
inline constexpr const char* names[Count] = {
    "Head and neck","Torso front","Back","Arms","Hands and wrists","Legs","Feet and ankles","Other"
};
// The exact placement is more specific than the broad appearance page.
// Match the limb first so the back of a knee never becomes a back piece.
inline Area area(std::string_view s) {
    auto has=[&](std::string_view part){return s.find(part)!=std::string_view::npos;};
    if (has("hand")||has("finger")||has("thumb")||has("wrist")) return Hands;
    if (has("foot")||has("ankle")||has("feet")) return Feet;
    if (has("arm")||has("elbow")||has("shoulder")) return Arms;
    if (has("leg")||has("thigh")||has("knee")||has("hip")) return Legs;
    if (has("neck")||has("ear")||has("face")||has("temple")||has("brow")||has("head")) return Head;
    if (has("back")) return Back;
    if (has("chest")||has("ribs")||has("stomach")||has("collar")||has("torso")) return Front;
    return Other;
}
struct Browser {
    static constexpr int All=-1;
    int selected=All,results=All;
    int tabs[Count+1]={All},size=0;
    bool focus=false;
    std::string last;
    int& area(){return last.empty()?selected:results;}
    int rebuild(const std::string& query,unsigned visible) {
        if(last!=query){last=query;results=All;}
        size=1;
        int active=0;
        for(int i=0;i<Count;++i)if(visible&(1u<<i)){
            if(area()==i)active=size;
            tabs[size++]=i;
        }
        if(!active)area()=All;
        return active;
    }
    bool pick(int index){
        if(index<0 || index>=size || tabs[index]==area())return false;
        area()=tabs[index];focus=true;
        return true;
    }
};
}

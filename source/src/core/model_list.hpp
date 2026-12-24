#pragma once
#include <string>
namespace modmee::models {
// Optional status export. Older slot modules continue to use the step API.
enum Stage { Unknown=0, Checking=1, Creating=2, Dressing=3, First=4, Second=5,
             Returning=6, Complete=7, Held=8, Loading=10, Timeout=20, Save=30, Readback=31, SceneChanged=32,
             CheckingReturn=33 };
inline std::string progress(int stage,bool actor){
    if(stage>=Loading && stage<=Loading+3)return "Loading character   "+std::to_string(stage-Loading)+" / 3";
    switch(stage){
    case Checking:return "Checking the scene...";
    case Creating:return "Creating preview...";
    case Dressing:return "Fitting the outfit...";
    case First:return "Checking textures...";
    case Second:return "Finishing the preview...";
    case Returning:return "Restoring the original character...";
    default:return actor?"Verifying both views...":"Loading model and textures...";
    }
}
inline std::string problem(int result,int stage) {
    if(result==-7)return "0 of 3 meshes available. Check again when the game has loaded them.";
    if(result<=-8 && result>=-10)
        return std::to_string(-7-result)+" of 3 meshes loaded. Retry this model.";
    if(result==-3&&stage==CheckingReturn)return "Preview removed. Retry to finish the safety checks.";
    if(result==-3&&stage==SceneChanged)return "Nearby outfits changed. Retry this model.";
    if(result==-3&&stage==Save)return "Save interrupted the preview. Retry this model.";
    if(result==-3)return "Previous model still closing. Retry in a moment.";
    if(result==-4)return "An earlier preview is still in use. Choose another character.";
    if(stage>=Timeout && stage<=Timeout+3)
        return "Only "+std::to_string(stage-Timeout)+" of 3 meshes loaded. This preview is unavailable.";
    if(stage==Save)return "A save interrupted loading. Slot cleanup could not be verified.";
    if(stage==SceneChanged)return "Nearby outfits changed. Slot cleanup could not be verified.";
    if(stage==Readback)return "Preview did not match the model. Check the slot files.";
    if(result==-6)return "Could not confirm cleanup. Choose another character.";
    return "Model verification failed. Check the slot log.";
}
struct Slot {
    std::string name,reason;
    bool installed=false,ready=false,worked=false,retry=false;
    int meshes=-1;
    std::string credit;
    bool needsRestart=false;
    // A stream marked loaded with no drawable is different from an
    // unsubmitted request. Never suppress an initial load or a partial one.
    bool emptyRequest(int names,int loaded,int usable,int own){
        if(!retry || meshes!=0 || names!=3 || loaded!=3 || own!=1 || usable<0 || usable>3)return false;
        meshes=usable;
        if(usable==3)reason.clear();
        return usable==0;
    }
    int priority()const{
        if(!ready)return 0;
        if(meshes==3)return worked?6:5;
        if(meshes>=0)return meshes?2:1;
        return worked?4:3;
    }
    std::string status(bool current)const{
        if(ready && retry && meshes==0)return "0 / 3";
        if(!reason.empty())return retry?"Retry":"Unavailable";
        if(!ready)return needsRestart?"Restart needed":"Check files";
        if(current)return "Selected";
        return worked?"Played":"Ready";
    }
};

// Resolve the whole chain before hiding any row. A retry link names a
// specific older kit. Same display names alone never combine two models.
inline int groupCopies(Slot (&slots)[8],const int (&older)[8],int& choice) {
    int roots[8]{},depth[8]{},best[8];
    for(int& v:best)v=-1;
    for(int i=0;i<8;i++){
        int p=i;
        unsigned seen=0;
        while(older[p]>=0 && older[p]<8){
            if(seen&(1u<<p)){p=i;depth[i]=0;break;}
            seen|=1u<<p;p=older[p];++depth[i];
        }
        roots[i]=p;
        if(!slots[i].installed)continue;
        auto& b=best[p];
        if(b<0 || slots[i].priority()>slots[b].priority() ||
           (slots[i].priority()==slots[b].priority() && depth[i]>depth[b]))b=i;
    }
    int hidden=0;
    for(int i=0;i<8;i++){
        const auto b=best[roots[i]];
        if(!slots[i].installed || b<0 || b==i || !slots[b].ready)continue;
        if(choice==i)choice=b;
        slots[i].installed=slots[i].ready=false;
        ++hidden;
    }
    return hidden;
}
}

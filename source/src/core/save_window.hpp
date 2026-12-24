#pragma once
#include <cstdint>
namespace modmee {
// Predict only after two similar consecutive intervals. A missed save
// expires the estimate. This only postpones starting a new request.
// Every actual save/load guard still applies during the entire import.
struct SaveWindow {
    uint64_t last=0,period=0;
    bool regular=false;
    void started(uint64_t now){
        auto delta=now-last;
        regular=last && delta>=30000 && delta<=300000 && period>=30000 &&
            delta+2000>=period && period+2000>=delta;
        period=last?delta:0;
        last=now;
    }
    bool soon(uint64_t now)const{
        return regular && now>=last && now+16000>=last+period && now<last+period+2000;
    }
};
}

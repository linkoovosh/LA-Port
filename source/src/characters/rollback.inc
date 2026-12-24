// Only return a slot if it still carries our exact temporary handle and resource bit.
struct MageHeld {uint32_t slot,raw,prior;uint8_t tag,priorTag;};
std::vector<MageHeld> borrowed;
bool matches(uint32_t slot,uint32_t expected,uint8_t bit){
    uint32_t handle=0;uint8_t flag=0;
    return slot_get(slot,&handle,&flag)&&handle==expected&&flag==bit;
}
bool restoreOne(uint32_t slot,uint32_t prior,uint8_t priorTag){
    if(matches(slot,prior,priorTag))return true;
    for(auto& x:borrowed)
        if(x.slot==slot&&x.prior==prior&&x.priorTag==priorTag)
            return imp::seh_loaded(slot)==0&&matches(slot,x.raw,x.tag)&&
                   imp::seh_swap(slot,prior,priorTag)&&matches(slot,prior,priorTag);
    return false;
}
bool restored(){
    for(auto& x:borrowed)if(!matches(x.slot,x.prior,x.priorTag))return false;
    return true;
}

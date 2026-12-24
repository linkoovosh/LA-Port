#pragma once
#include <cstdint>
#include <cstddef>
#include <string_view>
#include <vise.hpp>

// Prefix of the Win64 ScriptHook VI C table through ABI 1.5 native_exists.
// Contract checked against the MIT VISE compatibility SDK, compat/shvi/shvi.h.
// This path uses only the host supplied at load time. No VISE runtime required.
namespace modmee::scripts {
struct Host {
    uint32_t size;
    uint16_t major,minor;
    void (*log)(const char*);
    void *name,*build;
    int (*blocked)();
    void *script;
    void (*remove)(void*);
    void *wait;
    void (*init)(uint64_t);
    void (*push)(uint64_t);
    uint64_t* (*call)();
    void *globals,*keyboard;
    int (*tick)(void*,void(*)(void*),void*);
    void *entities,*entity,*statics,*present,*unpresent;
    int (*exists)(uint64_t);
};
static_assert(offsetof(Host,tick)==104 && offsetof(Host,exists)==152 && sizeof(Host)==160);
inline bool supported(const Host* a){
    return a && a->size>=sizeof(Host) && a->major==1 && a->minor>=5 &&
        a->blocked && a->tick && a->remove && a->exists && a->init && a->push && a->call && !a->blocked();
}
inline vise_status_t VISE_CALL invoke(void* p,uint64_t hash,vise_native_ctx_v1* c){
    if(!p || !hash || !c || c->size!=sizeof(*c) || c->flags || c->arg_count>VISE_NATIVE_MAX_ARGS)
        return VISE_ERR_INVALID_ARG;
    auto host=static_cast<const Host*>(p);
    c->return_count=0;
    if(host->blocked() || host->exists(hash)!=1)return VISE_ERR_UNAVAILABLE;
    host->init(hash);
    for(uint32_t i=0;i<c->arg_count;++i)host->push(c->args[i]);
    const auto data=host->call();
    if(!data)return VISE_ERR_UNAVAILABLE;
    // This editor uses at most two cells, including handles and packed vectors.
    c->returns[0]=data[0];c->returns[1]=data[1];c->return_count=2;
    return VISE_OK;
}
}

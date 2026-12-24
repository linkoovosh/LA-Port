#pragma once
#include <vise.hpp>
#include <cstddef>

// VISE adds slots at the end of the host table. The editor uses only
// the 1.1 prefix. A newer build SDK must not raise its runtime minimum.
// The numbered character plugin independently requires the full hooks ABI.
namespace modmee::compat {
static_assert(VISE_ABI_MAJOR == 1 && VISE_ABI_MINOR >= 1);
inline constexpr unsigned editor_minor = 1;
inline constexpr unsigned editor_bytes =
    offsetof(vise_host_api_v1, resolve_native_name) + sizeof(vise_host_api_v1::resolve_native_name);
static_assert(sizeof(void*) == 8 && editor_bytes == 88);
inline vise_status_t editor(const vise_host_api_v1* host) {
    if (!host) return VISE_ERR_INVALID_ARG;
    if (host->size < editor_bytes || host->abi_major != 1 || host->abi_minor < editor_minor)
        return VISE_ERR_ABI_MISMATCH;
    if (!host->query_capability || !host->register_tick || !host->unregister_tick || !host->invoke_native)
        return VISE_ERR_NOT_SUPPORTED;
    return VISE_OK;
}
inline constexpr unsigned model_minor = 6;
inline bool models(const vise_host_api_v1* host) {
#if VISE_ABI_MINOR >= 6
    constexpr auto hooks_bytes =
        offsetof(vise_host_api_v1, unregister_hook) + sizeof(vise_host_api_v1::unregister_hook);
    static_assert(hooks_bytes == 232);
    // A capability flag alone cannot guarantee that a hook can be removed.
    // Read neither slot until the host has supplied the entire pair.
    return editor(host) == VISE_OK && host->abi_minor >= model_minor && host->size >= hooks_bytes &&
           host->register_hook && host->unregister_hook && vise::Host(host).has_capability("hooks");
#else
    (void)host;
    return false;
#endif
}
}

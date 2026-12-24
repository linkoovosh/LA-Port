// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string_view>

namespace mgs::models {
// Source-reviewed build inputs shared by the editor and helper. Enable each
// provider only after confirmation of S256 enforcement, secretless exchange,
// exact redirect, scope and registration. No runtime override or fallback.
struct Registration {
    bool publicS256;
    std::string_view client, scope;
    constexpr bool enabled() const {
        constexpr auto allowed="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~";
        return publicS256 && !client.empty() && client.size()<=255 &&
            client.find_first_not_of(allowed)==client.npos && !scope.empty() &&
            scope.size()<=64 && scope.find_first_not_of(allowed)==scope.npos;
    }
};
inline constexpr Registration registration(bool hub){
    return hub ? Registration{false,"","default"} : Registration{false,"",""};
}
} // namespace mgs::models

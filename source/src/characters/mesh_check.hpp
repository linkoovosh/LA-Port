#pragma once
#include "core/mesh_manifest.hpp"
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")

namespace modmee {
// Called at module initialization, never in the rendering or script loop.
inline bool mesh_matches(const std::filesystem::path& path,const MeshManifest::Entry& entry) {
    std::ifstream input(path,std::ios::binary | std::ios::ate);
    if (!input || input.tellg()<0 || uint64_t(input.tellg())!=entry.bytes) return false;
    input.seekg(0);
    struct Sha256 {
        BCRYPT_ALG_HANDLE provider=nullptr;
        BCRYPT_HASH_HANDLE hash=nullptr;
        ~Sha256() {
            if (hash) BCryptDestroyHash(hash);
            if (provider) BCryptCloseAlgorithmProvider(provider,0);
        }
    } sha;
    if (BCryptOpenAlgorithmProvider(&sha.provider,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0 ||
        BCryptCreateHash(sha.provider,&sha.hash,nullptr,0,nullptr,0,0)<0) return false;
    std::array<unsigned char,16384> block{};
    uint64_t total=0;
    while (input.read(reinterpret_cast<char*>(block.data()),block.size()) || input.gcount()) {
        const auto count=static_cast<ULONG>(input.gcount());
        total+=count;
        if (total>entry.bytes || BCryptHashData(sha.hash,block.data(),count,0)<0) return false;
    }
    unsigned char digest[32];
    if (!input.eof() || input.bad() || total!=entry.bytes ||
        BCryptFinishHash(sha.hash,digest,sizeof digest,0)<0) return false;
    constexpr char hex[]="0123456789abcdef";
    std::string actual;
    for (auto b:digest) {
        actual+=hex[b>>4];
        actual+=hex[b&15];
    }
    return actual==entry.digest;
}
}

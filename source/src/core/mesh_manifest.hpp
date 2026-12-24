#pragma once
#include <array>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>

namespace modmee {
// Deliberately restricted to the ASCII keys, unsigned numbers and hex
// digests written by the FR1 packer. No paths are taken from this file.
struct MeshManifest {
    struct Entry {
        uint64_t bytes=0;
        std::string digest;
        uint64_t offset=0;
    };
    std::array<Entry,3> entries{};
    static constexpr size_t limit=16384;
    static constexpr const char* suffix[3]={"","+hi","+lo"};

    static bool parse(std::string_view text,const std::string& base,MeshManifest& result) {
        if (text.size()>limit) return false;
        auto skip=[&] {
            const auto pos=text.find_first_not_of(" \t\r\n");
            text.remove_prefix(pos==text.npos ? text.size() : pos);
        };
        auto take=[&](char c) {
            skip();
            if (text.empty() || text.front()!=c) return false;
            text.remove_prefix(1);
            return true;
        };
        auto word=[&](std::string_view& value) {
            if (!take('"')) return false;
            auto end=text.find('"');
            if (end==text.npos) return false;
            value=text.substr(0,end);
            text.remove_prefix(end+1);
            return true;
        };
        auto integer=[&](uint64_t& value) {
            skip();
            if (text.empty()) return false;
            auto p=text.data();
            auto n=std::from_chars(p,p+text.size(),value);
            if (n.ec!=std::errc{} || (n.ptr-p>1 && *p=='0')) return false;
            text.remove_prefix(n.ptr-p);
            return true;
        };
        MeshManifest staged;
        if (!take('{')) return false;
        for (int i=0;i<3;++i) {
            std::string_view key;
            if ((i && !take(',')) || !word(key) || !take(':') || !take('{')) return false;
            int k=0;
            while (k<3 && key!=base+suffix[k]) ++k;
            if (k==3 || staged.entries[k].bytes) return false;
            auto& e=staged.entries[k];
            bool offset=false;
            do {
                if (!word(key) || !take(':')) return false;
                if (key=="bytes") {
                    if (e.bytes || !integer(e.bytes) || !e.bytes) return false;
                } else if (key=="sha256") {
                    std::string_view hash;
                    if (!e.digest.empty() || !word(hash) || hash.size()!=64 ||
                        hash.find_first_not_of("0123456789abcdef")!=hash.npos) return false;
                    e.digest=hash;
                } else if (key=="joaat_at") {
                    if (offset || !integer(e.offset)) return false;
                    offset=true;
                } else return false;
            } while (take(','));
            if (!take('}') || e.digest.empty() || !e.bytes ||
                (offset && (e.bytes<4 || e.offset>e.bytes-4))) return false;
        }
        if (!take('}')) return false;
        skip();
        if (!text.empty()) return false;
        result=std::move(staged);
        return true;
    }

    static bool verify(const std::filesystem::path& folder,const std::string& base,auto matches) {
        std::ifstream input(folder/"manifest.txt",std::ios::binary);
        if (!input) return false;
        std::string text(limit+1,'\0');
        input.read(text.data(),text.size());
        if (!input.eof() || input.bad()) return false;
        text.resize(static_cast<size_t>(input.gcount()));
        MeshManifest parsed;
        if (!parse(text,base,parsed)) return false;
        for (int i=0;i<3;++i)
            if (!matches(folder/(base+suffix[i]+".zdd"),parsed.entries[i])) return false;
        return true;
    }
};
}

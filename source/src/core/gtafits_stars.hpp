// SPDX-License-Identifier: GPL-3.0-or-later
// GTAFits stars: a local list of starred outfits, kept beside the wardrobe
// favorites. Titles and thumbnail file names are stored with the ids so the
// Starred section works offline and after a restart.
#pragma once
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace modmee::gtafits {
struct Stars {
    struct Entry {
        uint32_t id = 0;
        std::string title, file;
    };
    static constexpr size_t maxEntries = 4096, maxTitle = 80, maxFile = 200;
    static constexpr std::string_view heading = "Modmee GTAFits stars 1\n";
    static constexpr std::string_view footer = "end\n";
    // Room for every entry at its longest (an id of 10 digits, two tabs, a line end): a full list is never saved short.
    static constexpr size_t maxBytes = heading.size() + footer.size() + maxEntries * (10 + 1 + maxTitle + 1 + maxFile + 1);
    std::vector<Entry> entries;  // newest starred first

    // Without control characters and at most cap bytes, never cut inside a character: titles keep their Latin accents.
    static std::string clean(std::string_view in, size_t cap) {
        std::string out;
        for (unsigned char c : in)
            if (c >= 32 && c != 127) out += char(c);
        if (out.size() > cap) {
            size_t n = cap;
            while (n && (static_cast<unsigned char>(out[n]) & 0xC0) == 0x80) --n;
            out.resize(n);
        }
        return out;
    }
    bool has(uint32_t id) const {
        for (const auto& e : entries)
            if (e.id == id) return true;
        return false;
    }
    const Entry* find(uint32_t id) const {
        for (const auto& e : entries)
            if (e.id == id) return &e;
        return nullptr;
    }
    // Adds the id at the front (newest first) or removes it. Returns false
    // for an invalid id or when the list is at its entry cap.
    bool toggle(uint32_t id, const std::string& title, const std::string& file) {
        if (!id) return false;
        for (auto it = entries.begin(); it != entries.end(); ++it)
            if (it->id == id) {
                entries.erase(it);
                return true;
            }
        if (entries.size() >= maxEntries) return false;
        Entry e{id, clean(title, maxTitle), clean(file, maxFile)};
        if (e.title.empty()) e.title = "Outfit " + std::to_string(id);
        entries.insert(entries.begin(), std::move(e));
        return true;
    }
    std::string encode() const {
        std::string s(heading);
        size_t count = 0;
        for (const auto& e : entries) {
            if (!e.id || count++ >= maxEntries) break;
            const std::string title = clean(e.title.empty() ? "Outfit " + std::to_string(e.id) : e.title, maxTitle);
            const std::string file = clean(e.file, maxFile);
            char idb[16];
            std::snprintf(idb, sizeof idb, "%u", unsigned(e.id));
            const std::string line = std::string(idb) + "\t" + title + "\t" + file + "\n";
            if (s.size() + line.size() + footer.size() > maxBytes) break;
            s += line;
        }
        return s.append(footer);
    }
    bool read(std::string_view data) {
        if (data.size() > maxBytes || !data.starts_with(heading) || !data.ends_with(footer))
            return false;
        data.remove_prefix(heading.size());
        data.remove_suffix(footer.size());
        std::vector<Entry> next;
        std::set<uint32_t> seen;
        while (!data.empty()) {
            if (next.size() >= maxEntries) return false;
            const size_t nl = data.find('\n');
            if (nl == std::string_view::npos) return false;
            const std::string_view line = data.substr(0, nl);
            data.remove_prefix(nl + 1);
            const size_t t1 = line.find('\t');
            if (t1 == std::string_view::npos) return false;
            const size_t t2 = line.find('\t', t1 + 1);
            if (t2 == std::string_view::npos || line.find('\t', t2 + 1) != std::string_view::npos)
                return false;
            const std::string_view ids = line.substr(0, t1);
            const std::string_view title = line.substr(t1 + 1, t2 - t1 - 1);
            const std::string_view file = line.substr(t2 + 1);
            if (ids.empty() || ids.size() > 10 || (ids.size() > 1 && ids.front() == '0'))
                return false;
            uint32_t id = 0;
            const auto r = std::from_chars(ids.data(), ids.data() + ids.size(), id);
            if (r.ec != std::errc{} || r.ptr != ids.data() + ids.size() || !id ||
                !seen.insert(id).second)
                return false;
            if (title.empty() || title.size() > maxTitle || file.size() > maxFile)
                return false;
            for (unsigned char c : title)
                if (c < 32 || c == 127) return false;
            for (unsigned char c : file)
                if (c < 32 || c == 127) return false;
            next.push_back({id, std::string(title), std::string(file)});
        }
        entries.swap(next);
        return true;
    }
};
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: what the player chose in F5, as a small text file the hidden converter reads.
// Every field is checked; anything unknown or out of range refuses the whole plan.
#pragma once
#include "gs_fit.hpp"

namespace mgs {

constexpr const char* PLAN_TITLE = "Modmee garment plan 1";

struct Plan {
    fs::path source;            // the picked file (read in place, never copied)
    std::string credit; // retained on edit and refit
    std::string source_sha256;  // as inspected: a changed file is refused
    uint64_t source_size = 0;
    int sex = 2;                // 1 Jason's body (mr1), 2 Lucia's (fr1)
    Kind kind = Kind::Top;
    std::vector<int> parts;     // chosen meshes (indices of the inspected list); empty: refused
    int colours = 8;            // at most this many fabric regions (1..8)
    bool finished = false;      // already fitted to the body: its shape stays as it is (gs_finished.hpp)
    fit::Adjust adjust;
    std::array<int, 8> region_rgb{-1, -1, -1, -1, -1, -1, -1, -1};  // player's colour per region, -1: as read from the file
    std::string label;          // the name shown in F5
    fs::path reference;         // an extra folder of decoded reference files (optional)

    std::string text() const
    {
        std::string s = std::string(PLAN_TITLE) + "\n";
        s += "source " + u8(source) + "\n";
        s += "source_sha256 " + source_sha256 + "\n";
        s += "source_size " + std::to_string(source_size) + "\n";
        s += "sex " + std::to_string(sex) + "\n";
        s += std::string("kind ") + kind_key(kind) + "\n";
        // canonical: sorted, each once (as parse_plan keeps them), so a plan and its read-back share one shape key
        std::vector<int> ps = parts;
        std::sort(ps.begin(), ps.end());
        ps.erase(std::unique(ps.begin(), ps.end()), ps.end());
        s += "parts";
        for (size_t i = 0; i < ps.size(); ++i)
            s += (i ? "," : " ") + std::to_string(ps[i]);
        s += "\n";
        s += "colours " + std::to_string(colours) + "\n";
        if (finished)
            s += "finished 1\n";
        char b[256];
        snprintf(b, sizeof b, "size %.4f\nwidth %.4f\ndepth %.4f\nlength %.4f\noffset %.4f %.4f %.4f\nturn %.2f %.2f %.2f\n", adjust.size, adjust.width,
                 adjust.depth, adjust.length, adjust.offset[0], adjust.offset[1], adjust.offset[2], adjust.yaw, adjust.pitch, adjust.roll);
        s += b;
        for (int i = 0; i < 8; ++i)
            if (region_rgb[size_t(i)] >= 0)
                s += "region " + std::to_string(i) + " " + rgb_hex(uint32_t(region_rgb[size_t(i)])) + "\n";
        s += "label " + label_text(label) + "\n";
        if (!credit.empty()) s += "credit " + credit + "\n";
        if (!reference.empty())
            s += "reference " + u8(reference) + "\n";
        s += "end\n";
        return s;
    }
    // the fields that decide the fitted geometry (colour overrides and the label do not)
    std::string shape_key() const
    {
        Plan p = *this;
        p.region_rgb.fill(-1);
        p.label.clear();
        return sha256_hex(p.text());
    }
};

inline bool parse_float(const std::string& s, float lo, float hi, float& out)
{
    char* end = nullptr;
    const float v = strtof(s.c_str(), &end);
    if (!end || *end || !std::isfinite(v) || v < lo || v > hi)
        return false;
    out = v;
    return true;
}

inline Plan parse_plan(const std::string& text)
{
    Plan p;
    const auto lines = split(text, '\n');
    if (lines.empty() || trim(lines[0]) != PLAN_TITLE)
        fail("the plan is not a Modmee garment plan");
    bool end = false, have_source = false, have_parts = false;
    for (size_t i = 1; i < lines.size(); ++i) {
        const std::string l = lines[i].size() && lines[i].back() == '\r' ? lines[i].substr(0, lines[i].size() - 1) : lines[i];
        if (l.empty())
            continue;
        if (end)
            fail("the plan has text after its end");
        const auto sp = l.find(' ');
        const std::string key = l.substr(0, sp), rest = sp == std::string::npos ? std::string() : l.substr(sp + 1);
        const auto w = words(rest);
        auto bad = [&]() { fail("the plan has a bad line: " + key); };
        if (key == "end")
            end = true;
        else if (key == "source") {
            if (rest.empty() || rest.size() > 1024)
                bad();
            p.source = from_u8(rest), have_source = true;
        } else if (key == "source_sha256") {
            if (rest.size() != 64 || rest.find_first_not_of("0123456789abcdef") != std::string::npos)
                bad();
            p.source_sha256 = rest;
        } else if (key == "source_size") {
            char* e = nullptr;
            p.source_size = strtoull(rest.c_str(), &e, 10);
            if (!e || *e)
                bad();
        } else if (key == "sex") {
            if (rest != "1" && rest != "2")
                bad();
            p.sex = rest[0] - '0';
        } else if (key == "kind") {
            if (!kind_from_key(rest, p.kind))
                bad();
        } else if (key == "parts") {
            p.parts.clear();
            for (const auto& x : split(rest, ',')) {
                char* e = nullptr;
                const long v = strtol(x.c_str(), &e, 10);
                if (x.empty() || !e || *e || v < 0 || v >= long(src::MAX_PARTS))
                    bad();
                p.parts.push_back(int(v));
            }
            std::sort(p.parts.begin(), p.parts.end());
            p.parts.erase(std::unique(p.parts.begin(), p.parts.end()), p.parts.end());
            have_parts = !p.parts.empty();
        } else if (key == "colours") {
            if (rest.size() != 1 || rest[0] < '1' || rest[0] > '8')
                bad();
            p.colours = rest[0] - '0';
        } else if (key == "finished") {
            if (rest != "1")
                bad();
            p.finished = true;
        } else if (key == "size") {
            if (!parse_float(rest, 0.5f, 2.0f, p.adjust.size))
                bad();
        } else if (key == "width") {
            if (!parse_float(rest, 0.5f, 2.0f, p.adjust.width))
                bad();
        } else if (key == "depth") {
            if (!parse_float(rest, 0.5f, 2.0f, p.adjust.depth))
                bad();
        } else if (key == "length") {
            if (!parse_float(rest, 0.5f, 2.0f, p.adjust.length))
                bad();
        } else if (key == "offset") {
            if (w.size() != 3)
                bad();
            for (int k = 0; k < 3; ++k)
                if (!parse_float(w[size_t(k)], -0.5f, 0.5f, p.adjust.offset[size_t(k)]))
                    bad();
        } else if (key == "turn") {
            if (w.size() != 3 || !parse_float(w[0], -180.f, 180.f, p.adjust.yaw) || !parse_float(w[1], -90.f, 90.f, p.adjust.pitch) ||
                !parse_float(w[2], -90.f, 90.f, p.adjust.roll))
                bad();
        } else if (key == "region") {
            uint64_t rgb = 0;
            if (w.size() != 2 || w[0].size() != 1 || w[0][0] < '0' || w[0][0] > '7' || w[1].size() != 6 || !parse_hex(w[1], rgb))
                bad();
            p.region_rgb[size_t(w[0][0] - '0')] = int(rgb);
        } else if (key == "label") {
            p.label = label_text(rest);
        } else if (key == "credit") {
            if (!p.credit.empty() || rest.size()>2400 || rest.find_first_of("\r\n\t|")!=std::string::npos) bad();
            p.credit=rest;
        } else if (key == "reference") {
            if (rest.empty() || rest.size() > 1024)
                bad();
            p.reference = from_u8(rest);
        } else
            fail("the plan has an unknown line: " + label_text(key, 20));
    }
    if (!end || !have_source || !have_parts)
        fail("the plan is incomplete");
    return p;
}

}  // namespace mgs

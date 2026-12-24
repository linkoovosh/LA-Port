// SPDX-License-Identifier: GPL-3.0-or-later
// Which file to download from a Sketchfab download answer. Pure: no network, no files.
//
// Two answer shapes exist:
//  * the documented API (api.sketchfab.com/v3/models/{uid}/download, token sign-in):
//      {"glb":{"url":"https://<cdn>/…","size":N,"expires":300},"gltf":{…},"usdz":{…}}
//  * the site's own answer to a signed-in browser (/i/models/{uid}/download), measured 12-19:
//      {"status":"Authorized","latest":{"glb":[{"url":"/i/archives/latest?archiveType=glb&model=<uid>
//       &textureMaxResolution=2048","size":N,"textureMaxResolution":2048},…],"gltf":[…],"usdz":[…],"source":[…]}}
//    Its addresses are same-site pages that answer {"url":"https://<cdn>/…","size":N}.
// Addresses are never followed as given: a CDN address must pass cdn(), a same-site address is rebuilt here
// from the model id and a number, so the page can only ever be asked for that one archive.
#pragma once
#include "catalog.hpp"
#include <cstdio>
#include <cstring>
#include <tuple>

namespace mgs::models::delivery {

// GLB textures up to this size look the same in the game and keep the converter fast.
constexpr long long PreferredTexture = 2048;

struct Plan {
    enum Kind { None, Direct, Archive } kind = None;
    bool gltf = false;   // a .zip of glTF files, not one GLB
    string url;          // Direct: CDN address; Archive: same-site archive path
    long long size = -1; // advertised bytes, -1 = not given
    string reason;       // None: why, naming what Sketchfab offered
};

struct Address {
    string url;
    long long size = -1;
};

// "/i/archives/latest?archiveType=glb&model=<32 hex>[&textureMaxResolution=<1-5 digits>]" (or archiveType=gltf).
// Exactly this; nothing else with a query passes.
inline bool archivePath(const string& p)
{
    const string head = "/i/archives/latest?archiveType=";
    if (p.size() > 160 || !p.starts_with(head))
        return false;
    size_t at = head.size();
    string type;
    for (const char* t : {"gltf", "glb"})
        if (p.compare(at, strlen(t), t) == 0 && p.size() > at + strlen(t) && p[at + strlen(t)] == '&') {
            type = t;
            break;
        }
    if (type.empty())
        return false;
    at += type.size();
    if (p.compare(at, 7, "&model=") != 0)
        return false;
    at += 7;
    if (p.size() < at + 32 || !ident(p.substr(at, 32), false))
        return false;
    at += 32;
    if (at == p.size())
        return true;
    const string tail = "&textureMaxResolution=";
    if (type != "glb" || p.compare(at, tail.size(), tail) != 0)
        return false;
    const string digits = p.substr(at + tail.size());
    return !digits.empty() && digits.size() <= 5 && digits[0] != '0' &&
           digits.find_first_not_of("0123456789") == string::npos;
}

inline string archiveFor(const string& id, bool gltf, long long texture)
{
    string p = "/i/archives/latest?archiveType=" + string(gltf ? "gltf" : "glb") + "&model=" + id;
    if (!gltf && texture > 0)
        p += "&textureMaxResolution=" + std::to_string(texture);
    return p;
}

namespace detail {
struct Offer {
    Plan::Kind kind = Plan::None;
    string url;
    long long size = -1, texture = 0;
};

inline string megabytes(long long n)
{
    char b[32];
    std::snprintf(b, sizeof b, "%.0f MB", double(n) / 1e6);
    return b;
}

// How often a key appears in a same-site query; value = its (last) value.
inline int query(const string& q, const string& key, string& value)
{
    int seen = 0;
    size_t at = 0;
    while (at <= q.size()) {
        size_t end = q.find('&', at);
        if (end == string::npos)
            end = q.size();
        const string part = q.substr(at, end - at);
        if (part.rfind(key + "=", 0) == 0) {
            value = part.substr(key.size() + 1);
            ++seen;
        }
        at = end + 1;
    }
    return seen;
}

// One entry of either shape. A same-site address must name this model and this archive type.
inline Offer offer(const V& v, const string& id, bool gltf)
{
    Offer o;
    if (!v.is_obj())
        return o;
    const string& url = v["url"].str();
    if (v["size"].index() >= 0)
        o.size = v["size"].index();
    if (v["textureMaxResolution"].index() > 0 && v["textureMaxResolution"].index() <= 65536)
        o.texture = v["textureMaxResolution"].index();
    if (url.starts_with("https://")) {
        if (cdn(url, false, false)) {
            o.kind = Plan::Direct;
            o.url = url;
        }
        return o;
    }
    if (!url.starts_with("/i/archives/latest?") || url.size() > 300)
        return o;
    const string q = url.substr(url.find('?') + 1);
    string type, model, t;
    if (query(q, "archiveType", type) != 1 || type != (gltf ? "gltf" : "glb") || query(q, "model", model) != 1 || model != id)
        return o;
    // Each key once: an entry that says two things is not used. glTF archives have no texture choice (dropped).
    long long texture = 0;
    const int textures = query(q, "textureMaxResolution", t);
    if (textures > 1)
        return o;
    if (textures == 1 && !gltf) {
        if (t.empty() || t.size() > 5 || t[0] == '0' || t.find_first_not_of("0123456789") != string::npos)
            return o;
        texture = std::stoll(t);
    }
    o.url = archiveFor(id, gltf, texture);
    if (!archivePath(o.url))
        return {};
    o.kind = Plan::Archive;
    if (texture)
        o.texture = texture;
    return o;
}

inline std::vector<Offer> offers(const V& download, const string& id, const char* key)
{
    std::vector<Offer> out;
    const bool gltf = string(key) == "gltf";
    auto add = [&](const V& v) {
        if (v.is_arr()) {
            for (size_t i = 0; i < v.size() && i < 16; ++i)
                out.push_back(offer(v[i], id, gltf));
        } else if (v.is_obj())
            out.push_back(offer(v, id, gltf));
    };
    add(download[key]);
    add(download["latest"][key]);
    return out;
}

inline bool present(const V& download, const char* key)
{
    for (const V* v : {&download[key], &download["latest"][key]})
        if ((v->is_arr() && v->size()) || v->is_obj())
            return true;
    return false;
}

// Best usable offer: fits the limit; known size before unknown; then the highest texture size up to
// PreferredTexture; then the smallest file.
inline const Offer* best(const std::vector<Offer>& all)
{
    const Offer* pick = nullptr;
    auto rank = [](const Offer& o) {
        const long long t = o.texture > 0 && o.texture <= PreferredTexture ? o.texture : 0;
        return std::make_tuple(o.size >= 0 ? 1 : 0, t, o.size >= 0 ? -o.size : 0LL);
    };
    for (const auto& o : all) {
        if (o.kind == Plan::None || o.size > (long long)MaxModel)
            continue;
        if (!pick || rank(o) > rank(*pick))
            pick = &o;
    }
    return pick;
}
}  // namespace detail

// What to download, or why nothing can be.
inline Plan plan(const V& download, const string& id)
{
    using namespace detail;
    Plan p;
    if (!ident(id, false)) {
        p.reason = "Invalid model selection.";
        return p;
    }
    const auto glb = offers(download, id, "glb");
    if (const Offer* o = best(glb)) {
        p.kind = o->kind, p.url = o->url, p.size = o->size;
        return p;
    }
    const auto zip = offers(download, id, "gltf");
    if (const Offer* o = best(zip)) {
        p.kind = o->kind, p.url = o->url, p.size = o->size, p.gltf = true;
        return p;
    }
    // Nothing usable: say what was there.
    long long smallest = -1;
    for (const auto* list : {&glb, &zip})
        for (const auto& o : *list)
            if (o.kind != Plan::None && o.size > (long long)MaxModel && (smallest < 0 || o.size < smallest))
                smallest = o.size;
    if (smallest > 0) {
        p.reason = "This model's download is " + megabytes(smallest) + ", over the 96 MiB limit. Use a permitted local file.";
        return p;
    }
    string offered;
    for (const char* k : {"glb", "gltf", "usdz", "source"})
        if (present(download, k)) {
            const string name = string(k) == "glb" ? "GLB" : string(k) == "gltf" ? "glTF" : string(k) == "usdz" ? "USDZ" : "source files";
            offered += (offered.empty() ? "" : ", ") + name;
        }
    if (offered.empty())
        p.reason = "Sketchfab offered no file for this model. Use a permitted local file.";
    else if (present(download, "glb") || present(download, "gltf"))
        p.reason = "Sketchfab offered " + offered + " in an unexpected form. Nothing was downloaded. Use a permitted local file.";
    else
        p.reason = "Sketchfab offers only " + offered + " for this model, no GLB or glTF. Use a permitted local file.";
    return p;
}

// The answer of a same-site archive address: a CDN address and its size.
inline Address address(const V& answer)
{
    Address a;
    if (!answer.is_obj())
        fail("Sketchfab did not return a file address. Retry.");
    a.url = answer["url"].str();
    if (!cdn(a.url, false, false))
        fail("Sketchfab returned an unknown file host. Nothing was downloaded.");
    if (answer["size"].index() >= 0)
        a.size = answer["size"].index();
    if (a.size > (long long)MaxModel)
        fail("This model's download is " + detail::megabytes(a.size) + ", over the 96 MiB limit. Use a permitted local file.");
    return a;
}

}  // namespace mgs::models::delivery

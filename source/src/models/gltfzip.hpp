// SPDX-License-Identifier: GPL-3.0-or-later
// A Sketchfab glTF archive (.zip with scene.gltf, scene.bin, textures/...) packed into one binary GLB, in memory.
// Nothing is written to disk and no address in the scene is followed: only files inside the archive, by relative
// name, are read. Only .gltf, .bin, .png and .jpg/.jpeg entries are opened; other entries (license.txt) are
// skipped. Sizes are capped before and while inflating, names cannot leave the archive, checksums are verified.
// The result then goes through the same checks as any downloaded GLB (checkContainer, decode).
#pragma once
#include "catalog.hpp"
#include "../garment_studio/gs_inflate.hpp"
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

namespace mgs::models::gltfzip {

constexpr size_t MaxEntries = 4096;
constexpr size_t MaxScene = 16u << 20;  // the .gltf text

namespace detail {
struct Entry {
    string name;
    uint16_t flags = 0, method = 0;
    uint32_t crc = 0;
    uint64_t packed = 0, size = 0, local = 0;
};

[[noreturn]] inline void damaged() { fail("The glTF archive is damaged. Use a permitted local file."); }

inline string extension(const string& name)
{
    const auto dot = name.rfind('.');
    if (dot == string::npos || name.find('/', dot) != string::npos)
        return {};
    string x = name.substr(dot + 1);
    for (char& c : x)
        c = char(std::tolower((unsigned char)c));
    return x;
}

// "a/b/c.png" with no empty, "." or ".." part, no drive, no backslash, no control character.
inline bool safeName(const string& n)
{
    if (n.empty() || n.size() > 260 || n[0] == '/' || n.find_first_of("\\:") != string::npos)
        return false;
    for (unsigned char c : n)
        if (c < 32 || c == 127)
            return false;
    size_t at = 0;
    for (;;) {
        const size_t end = n.find('/', at);
        const string part = n.substr(at, end == string::npos ? string::npos : end - at);
        if (part.empty() || part == "." || part == "..")
            return false;
        if (end == string::npos)
            return true;
        at = end + 1;
    }
}

inline std::vector<Entry> directory(const std::vector<uint8_t>& z)
{
    Bytes b(z);
    if (z.size() < 22)
        damaged();
    size_t end = string::npos;
    const size_t lowest = z.size() > 22 + 65535 ? z.size() - 22 - 65535 : 0;
    for (size_t at = z.size() - 22 + 1; at-- > lowest;)
        if (b.u32(at) == 0x06054b50) {
            end = at;
            break;
        }
    if (end == string::npos)
        damaged();
    const size_t count = b.u16(end + 10), bytes = b.u32(end + 12), first = b.u32(end + 16);
    if (b.u16(end + 4) || b.u16(end + 6) || b.u16(end + 8) != count)
        fail("Split archives are not supported. Use a permitted local file.");
    if (count == 0xffff || bytes == 0xffffffff || first == 0xffffffff)
        fail("ZIP64 archives are not supported. Use a permitted local file.");
    if (!count || count > MaxEntries || !b.has(first, bytes) || first + bytes > end)
        damaged();
    std::vector<Entry> out;
    out.reserve(count);
    size_t at = first;
    for (size_t i = 0; i < count; ++i) {
        if (!b.has(at, 46) || at + 46 > first + bytes || b.u32(at) != 0x02014b50)
            damaged();
        Entry e;
        e.flags = b.u16(at + 8);
        e.method = b.u16(at + 10);
        e.crc = b.u32(at + 16);
        e.packed = b.u32(at + 20);
        e.size = b.u32(at + 24);
        const size_t name = b.u16(at + 28), extra = b.u16(at + 30), note = b.u16(at + 32);
        e.local = b.u32(at + 42);
        if (at + 46 + name + extra + note > first + bytes)
            damaged();
        e.name.assign(reinterpret_cast<const char*>(z.data()) + at + 46, name);
        at += 46 + name + extra + note;
        out.push_back(std::move(e));
    }
    return out;
}

inline std::vector<uint8_t> extract(const std::vector<uint8_t>& z, const Entry& e)
{
    Bytes b(z);
    if (e.flags & 1)
        fail("Encrypted archives are not supported. Use a permitted local file.");
    if (e.packed == 0xffffffff || e.size == 0xffffffff)
        fail("ZIP64 archives are not supported. Use a permitted local file.");
    if (e.size > MaxModel)
        fail("The glTF files are over the 96 MiB limit. Use a permitted local file.");
    if (!b.has(e.local, 30) || b.u32(e.local) != 0x04034b50)
        damaged();
    const uint64_t start = e.local + 30 + b.u16(e.local + 26) + b.u16(e.local + 28);
    if (!b.has(start, e.packed))
        damaged();
    std::vector<uint8_t> out;
    if (e.method == 0) {
        if (e.packed != e.size)
            damaged();
        out.assign(z.begin() + start, z.begin() + start + e.size);
    } else if (e.method == 8) {
        // The stated size is the hard output limit: a stream that unpacks to more stops there.
        try {
            out = inflate::raw(z.data() + start, e.packed, e.size);
        } catch (const Error&) {
            damaged();
        }
        if (out.size() != e.size)
            damaged();
    } else
        fail("The glTF archive uses an unsupported compression. Use a permitted local file.");
    if (crc32(out.data(), out.size()) != e.crc)
        damaged();
    return out;
}

// RFC 3986 percent-decoding for a relative URI ('+' stays '+').
inline string decodeUri(const string& s)
{
    string r;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = s[i];
        if (c == '%') {
            uint64_t x = 0;
            if (i + 2 >= s.size() || !parse_hex(s.substr(i + 1, 2), x))
                fail("External content is disabled.");
            c = (unsigned char)x;
            i += 2;
        }
        r += char(c);
    }
    return r;
}

// The archive name a relative URI of the scene refers to ("./" parts dropped, ".." refused).
inline string resolve(const string& folder, const string& uri)
{
    if (uri.empty() || uri.size() > 1024 || uri.find(':') != string::npos || uri[0] == '/' || uri.find_first_of("\\?#") != string::npos)
        fail(uri.starts_with("data:") ? "Embedded data in the glTF scene is not supported. Use a permitted local file."
                                      : "External content is disabled.");
    const string path = folder + decodeUri(uri);
    string out;
    size_t at = 0;
    for (;;) {
        const size_t end = path.find('/', at);
        const string part = path.substr(at, end == string::npos ? string::npos : end - at);
        if (part == "..")
            fail("External content is disabled.");
        if (!part.empty() && part != ".")
            out += (out.empty() ? "" : "/") + part;
        if (end == string::npos)
            break;
        at = end + 1;
    }
    if (!safeName(out))
        fail("External content is disabled.");
    return out;
}

// ---- writing JSON back (numbers keep their exact double value) ----
inline void quote(const string& s, string& out)
{
    out += '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += char(c);
        } else if (c < 0x20) {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", c);
            out += b;
        } else
            out += char(c);
    }
    out += '"';
}

inline void write(const V& v, string& out, int depth = 0)
{
    if (depth > 64)
        fail("the model's JSON is nested too deeply");
    switch (v.kind) {
    case V::Null: out += "null"; break;
    case V::Bool: out += v.b ? "true" : "false"; break;
    case V::Number: {
        char b[40];
        if (std::floor(v.n) == v.n && std::fabs(v.n) < 9.0e15)
            std::snprintf(b, sizeof b, "%lld", (long long)v.n);
        else
            std::snprintf(b, sizeof b, "%.17g", v.n);
        out += b;
        break;
    }
    case V::String: quote(v.s, out); break;
    case V::Array:
        out += '[';
        for (size_t i = 0; i < v.a.size(); ++i) {
            if (i)
                out += ',';
            write(v.a[i], out, depth + 1);
        }
        out += ']';
        break;
    case V::Object:
        out += '{';
        for (size_t i = 0; i < v.keys.size() && i < v.a.size(); ++i) {
            if (i)
                out += ',';
            quote(v.keys[i], out);
            out += ':';
            write(v.a[i], out, depth + 1);
        }
        out += '}';
        break;
    }
}

inline V number(double n)
{
    V v;
    v.kind = V::Number;
    v.n = n;
    return v;
}
inline V text(const string& s)
{
    V v;
    v.kind = V::String;
    v.s = s;
    return v;
}
inline V* field(V& o, const string& key)
{
    if (!o.is_obj())
        return nullptr;
    for (size_t i = 0; i < o.keys.size() && i < o.a.size(); ++i)
        if (o.keys[i] == key)
            return &o.a[i];
    return nullptr;
}
inline void set(V& o, const string& key, V v)
{
    if (V* f = field(o, key)) {
        *f = std::move(v);
        return;
    }
    o.keys.push_back(key);
    o.a.push_back(std::move(v));
}
inline void erase(V& o, const string& key)
{
    for (size_t i = 0; i < o.keys.size() && i < o.a.size(); ++i)
        if (o.keys[i] == key) {
            o.keys.erase(o.keys.begin() + i);
            o.a.erase(o.a.begin() + i);
            return;
        }
}
inline void put32(std::vector<uint8_t>& d, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        d.push_back(uint8_t(v >> (8 * i)));
}
inline void align(std::vector<uint8_t>& d)
{
    while (d.size() % 4)
        d.push_back(0);
}
[[noreturn]] inline void tooBig() { fail("The glTF files are over the 96 MiB limit. Use a permitted local file."); }
}  // namespace detail

// The archive's single .gltf scene with its buffers and PNG/JPEG textures, as one GLB (one buffer, no URIs).
inline std::vector<uint8_t> pack(std::vector<uint8_t> zip)
{
    using namespace detail;
    const auto entries = directory(zip);
    std::map<string, size_t> byName;
    std::set<string> skipped;  // safe names that are never opened
    const Entry* scene = nullptr;
    uint64_t declared = 0;
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (!e.name.empty() && e.name.back() == '/')
            continue;  // a folder
        if (!safeName(e.name))
            fail("The glTF archive has an unsafe file name. Use a permitted local file.");
        const string x = extension(e.name);
        if (x != "gltf" && x != "bin" && x != "png" && x != "jpg" && x != "jpeg") {
            skipped.insert(e.name);
            continue;  // license.txt, readme, other texture formats: not opened
        }
        if (!byName.emplace(e.name, i).second)
            fail("The glTF archive lists a file twice. Use a permitted local file.");
        if (x == "gltf") {
            if (scene)
                fail("The glTF archive holds more than one scene. Use a permitted local file.");
            scene = &e;
        }
        declared += e.size;
        if (declared > MaxModel)
            tooBig();
    }
    if (!scene)
        fail("The glTF archive holds no .gltf scene. Use a permitted local file.");
    if (scene->size > MaxScene)
        fail("The glTF scene text is too large. Use a permitted local file.");
    // Everything opened together stays within what the archive declares for its opened files (<= MaxModel), so a
    // file named by several buffers or images cannot make this unpack more.
    uint64_t opened = 0;
    auto open = [&](const Entry& e) {
        opened += e.size;
        if (opened > MaxModel)
            tooBig();
        return extract(zip, e);
    };
    const auto sceneText = open(*scene);
    V doc = json::parse(reinterpret_cast<const char*>(sceneText.data()), sceneText.size());
    if (!doc.is_obj() || doc["asset"]["version"].str() != "2.0")
        fail("Unsupported model format.");
    const auto slash = scene->name.rfind('/');
    const string folder = slash == string::npos ? string{} : scene->name.substr(0, slash + 1);
    auto file = [&](const V& uri, bool image) -> const Entry& {
        if (!uri.is_str())
            fail("Unsupported model format.");
        const string name = resolve(folder, uri.str());
        const auto it = byName.find(name);
        if (it != byName.end())
            return entries[it->second];
        if (skipped.count(name))
            fail(image ? "Only PNG and JPEG textures can be packed. Use a permitted local file." : "Unsupported model format.");
        fail("The glTF scene names a file missing from the archive. Use a permitted local file.");
    };

    // Make sure every array that is changed exists before taking pointers into the document.
    if (!doc.has("bufferViews")) {
        V views;
        views.kind = V::Array;
        set(doc, "bufferViews", std::move(views));
    }
    V* buffers = field(doc, "buffers");
    V* views = field(doc, "bufferViews");
    V* images = field(doc, "images");
    if (!buffers || !buffers->is_arr() || buffers->a.empty() || buffers->a.size() > 64 || !views->is_arr() ||
        (images && !images->is_arr()))
        fail("Unsupported model format.");

    std::vector<uint8_t> bin;
    std::vector<uint64_t> base, length;
    for (const auto& buffer : buffers->a) {
        const long long n = buffer["byteLength"].index();
        if (n < 0 || !buffer.has("uri"))
            fail("Unsupported model format.");
        const auto data = open(file(buffer["uri"], false));
        if (uint64_t(n) > data.size())
            fail("A glTF buffer is shorter than its stated length. Use a permitted local file.");
        align(bin);
        base.push_back(bin.size());
        length.push_back(uint64_t(n));
        if (bin.size() + uint64_t(n) > MaxModel)
            tooBig();
        bin.insert(bin.end(), data.begin(), data.begin() + n);
    }
    for (auto& view : views->a) {
        const long long k = view["buffer"].index(), at = view.has("byteOffset") ? view["byteOffset"].index() : 0,
                        n = view["byteLength"].index();
        if (!view.is_obj() || k < 0 || size_t(k) >= base.size() || at < 0 || n < 0 || uint64_t(at) + uint64_t(n) > length[k])
            fail("A glTF view points outside its buffer. Use a permitted local file.");
        set(view, "buffer", number(0));
        set(view, "byteOffset", number(double(base[k] + uint64_t(at))));
    }
    if (images)
        for (auto& image : images->a) {
            if (!image.is_obj())
                fail("Unsupported model format.");
            if (!image.has("uri"))
                continue;  // already a buffer view
            const auto& e = file(image["uri"], true);
            const string x = extension(e.name);
            if (x != "png" && x != "jpg" && x != "jpeg")
                fail("Only PNG and JPEG textures can be packed. Use a permitted local file.");
            const auto data = open(e);
            const bool png = x == "png";
            if (png ? (data.size() < 8 || memcmp(data.data(), "\x89PNG\r\n\x1a\n", 8))
                    : (data.size() < 3 || memcmp(data.data(), "\xff\xd8\xff", 3)))
                fail("A texture is not the image its name says. Use a permitted local file.");
            align(bin);
            if (bin.size() + data.size() > MaxModel)
                tooBig();
            V view;
            view.kind = V::Object;
            set(view, "buffer", number(0));
            set(view, "byteOffset", number(double(bin.size())));
            set(view, "byteLength", number(double(data.size())));
            bin.insert(bin.end(), data.begin(), data.end());
            erase(image, "uri");
            set(image, "bufferView", number(double(views->a.size())));
            set(image, "mimeType", text(png ? "image/png" : "image/jpeg"));
            views->a.push_back(std::move(view));
        }
    {
        V one;
        one.kind = V::Object;
        set(one, "byteLength", number(double(bin.size())));
        buffers->a.assign(1, std::move(one));
    }
    // The archive is no longer needed: free it before the GLB is assembled.
    std::vector<uint8_t>().swap(zip);

    string js;
    write(doc, js);
    while (js.size() % 4)
        js += ' ';
    align(bin);
    const uint64_t total = 12 + 8 + uint64_t(js.size()) + 8 + bin.size();
    if (js.size() > MaxScene || total > MaxModel)
        tooBig();
    std::vector<uint8_t> out;
    out.reserve(size_t(total));
    put32(out, 0x46546C67);  // "glTF"
    put32(out, 2);
    put32(out, uint32_t(total));
    put32(out, uint32_t(js.size()));
    put32(out, 0x4E4F534A);  // "JSON"
    out.insert(out.end(), js.begin(), js.end());
    put32(out, uint32_t(bin.size()));
    put32(out, 0x004E4942);  // "BIN\0"
    out.insert(out.end(), bin.begin(), bin.end());
    return out;
}

}  // namespace mgs::models::gltfzip

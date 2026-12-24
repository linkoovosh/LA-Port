// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: garments from outside the game, read for fitting. Inspired by Vice City Studio's
// garment_source.rs (DVS-code, GPL-3.0): what comes out is in glTF's axes (y up, facing +z) and the file's own
// units, skinned vertices where their bones put them, each part with its colour and picture.
// Only the picked file and the files it names are read: for a .gltf beside it, for an .obj also in the folders of the
// same download. Nothing is written.
#pragma once
#include "gs_image.hpp"
#include "gs_json.hpp"
#include <cctype>
#include <memory>
#include <tuple>
#include <unordered_map>

namespace mgs::src {

constexpr uint64_t MODEL_LIMIT = 256ull << 20;   // the picked file
constexpr uint64_t SIDE_LIMIT = 192ull << 20;    // all files beside it together
constexpr size_t MAX_VERTICES = 2'000'000, MAX_TRIANGLES = 2'000'000, MAX_PARTS = 1024;
// A character import runs beside the game with at most 2 GB (custom_rig.py TRIANGLES holds the same number).
constexpr size_t CHARACTER_TRIANGLES = 500'000;

/// The two parts of a GLB. Older exporters neither pad their blocks nor count the padding: the next block then starts
/// right where the last one ends, or the padding is there and its bytes are missing from the length.
struct GlbChunks {
    const uint8_t *json = nullptr, *bin = nullptr;
    size_t json_size = 0, bin_size = 0;
};
inline GlbChunks glb_chunks(const uint8_t* p, size_t n)
{
    constexpr uint32_t JSON = 0x4E4F534Au, BIN = 0x004E4942u;
    if (n < 12 || memcmp(p, "glTF", 4))
        fail("the file is not a GLB model");
    const Bytes b(p, n);
    if (b.u32(4) != 2)
        fail("only glTF 2.0 models are read");
    const size_t total = b.u32(8);
    if (total > n)
        fail("the model file ends early");
    GlbChunks out;
    auto block = [&](size_t at) {
        if (at + 8 > total)
            return false;
        const uint32_t type = b.u32(at + 4);
        return (type == JSON || type == BIN) && b.u32(at) <= total - at - 8;
    };
    for (size_t at = 12; at + 8 <= total;) {
        const uint32_t len = b.u32(at), type = b.u32(at + 4);
        if (len > total - at - 8)
            fail("the model file has a damaged block");
        if (type == JSON && !out.json)
            out.json = p + at + 8, out.json_size = len;
        else if (type == BIN && !out.bin)
            out.bin = p + at + 8, out.bin_size = len;
        const size_t end = at + 8 + size_t(len), padded = (end + 3) & ~size_t(3);
        at = padded != end && block(end) && !block(padded) ? end : padded;
    }
    return out;
}

struct Part {
    std::string name, material;
    std::vector<V3> pos, nrm;
    std::vector<V2> uv;                          // empty: none
    std::vector<uint32_t> idx;
    std::vector<std::array<uint16_t, 8>> joints;  // bones of Source::bones; empty: hangs on none
    std::vector<std::array<float, 8>> weights;
    std::array<uint8_t, 3> colour{160, 160, 160};  // sRGB; with a picture, what it is seen through
    std::vector<std::array<uint8_t, 3>> tint;      // colours painted onto the points (sRGB); empty: none
    int picture = -1;                              // Source::pictures
    bool skinned() const { return !joints.empty(); }
    size_t triangles() const { return idx.size() / 3; }
};
struct Bone {
    std::string name;
    int parent = -1;
    V3 at{0, 0, 0};
};
struct Source {
    std::map<std::string,std::string> resources;
    std::string credit;
    std::string format;  // glb, gltf, vrm, obj, stl, ply
    std::vector<Part> parts;
    std::vector<Bone> bones;
    std::vector<image::Picture> pictures;
    std::vector<image::Picture> large;  // the same ones as fine as the garment's own picture shows them; empty: no finer
    std::vector<std::string> notes;     // for the player: textures that could not be read, flips
    void add_picture(const image::Rgba& im)
    {
        size_t held = 0;
        for (const auto& p : large)
            held += p.px.size() * 4;
        const uint32_t most = held < 192u << 20 ? 2048 : held < 256u << 20 ? 1024 : 0;  // (a file may bring hundreds)
        pictures.push_back(image::Picture::from(im));
        large.push_back(std::max(im.w, im.h) > 512 && most ? image::Picture::from(im, most) : image::Picture{});
    }
};

inline uint8_t to_srgb(float v)
{
    v = std::clamp(v, 0.f, 1.f);
    const float s = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.f / 2.4f) - 0.055f;
    return uint8_t(std::clamp(int(std::lround(s * 255.f)), 0, 255));
}

// A name beside the picked file: no folders above it, no drive, no URL. %XX decoded.
inline bool beside(const fs::path& dir, const std::string& uri, fs::path& out)
{
    std::string name;
    for (size_t i = 0; i < uri.size(); ++i) {
        if (uri[i] == '%' && i + 2 < uri.size()) {
            uint64_t v = 0;
            if (!parse_hex(uri.substr(i + 1, 2), v))
                return false;
            name += char(v);
            i += 2;
        } else
            name += uri[i];
    }
    for (auto& c : name)
        if (c == '\\')
            c = '/';
    if (name.empty() || name.size() > 200 || name[0] == '/' || name.find(':') != std::string::npos || name.find('\0') != std::string::npos)
        return false;
    for (const auto& w : split(name, '/'))
        if (w.empty() || w == "." || w == "..")
            return false;
    out = dir / from_u8(name);
    return true;
}

inline std::vector<uint8_t> base64(const std::string& s, size_t at)
{
    static const auto table = [] {
        std::array<int8_t, 256> t;
        t.fill(-1);
        const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i)
            t[uint8_t(a[i])] = int8_t(i);
        return t;
    }();
    std::vector<uint8_t> out;
    out.reserve((s.size() - at) * 3 / 4);
    uint32_t acc = 0;
    int n = 0;
    for (size_t i = at; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == '=')
            break;
        if (c == ' ' || c == '\n' || c == '\r')
            continue;
        const int v = table[c];
        if (v < 0)
            fail("an embedded resource is damaged (base64)");
        acc = acc << 6 | uint32_t(v);
        if (++n == 4) {
            out.push_back(uint8_t(acc >> 16)), out.push_back(uint8_t(acc >> 8)), out.push_back(uint8_t(acc));
            acc = 0, n = 0;
        }
    }
    if (n == 2)
        out.push_back(uint8_t(acc >> 4));
    else if (n == 3)
        out.push_back(uint8_t(acc >> 10)), out.push_back(uint8_t(acc >> 2));
    else if (n == 1)
        fail("an embedded resource is damaged (base64)");
    return out;
}

// ---------------------------------------------------------------- glTF
class Gltf {
public:
    Gltf(const fs::path& path, const Job& job) : path_(path), dir_(path.parent_path()), job_(job) {}

    Source run()
    {
        return decode(read_file(path_, MODEL_LIMIT, "model file"));
    }
    Source decode(const std::vector<uint8_t>& file)
    {
        std::string ext = lower(u8(path_.extension()));
        out_.format = ext == ".vrm" ? "vrm" : ext == ".gltf" ? "gltf" : "glb";
        const uint8_t* jp = nullptr;
        size_t jn = 0;
        if (file.size() >= 12 && !memcmp(file.data(), "glTF", 4)) {
            const GlbChunks c = glb_chunks(file.data(), file.size());
            if (!c.json)
                fail("the model file has no glTF description");
            jp = c.json, jn = c.json_size;
            if (c.bin)
                glb_bin_.assign(c.bin, c.bin + c.bin_size);
        } else {
            if (out_.format != "gltf")
                fail("the file is not a GLB model");
            jp = file.data();
            jn = file.size();
        }
        job_.step(4, "reading the model");
        doc_ = json::parse(reinterpret_cast<const char*>(jp), jn);
        if (!doc_.is_obj())
            fail("the model's description is not a glTF object");
        const auto& ext1=doc_["extensions"]["VRMC_vrm"];
        const auto& ext0=doc_["extensions"]["VRM"];
        if(ext1.is_obj() || ext0.is_obj()){
            out_.format="vrm";
            if(ext1.is_obj()&&ext0.is_obj())fail("Conflicting avatar conditions. Choose a single VRM version.");
            const auto& m=ext1.is_obj()?ext1["meta"]:ext0["meta"];
            if(!m.is_obj())fail("Missing avatar conditions. Check the original VRM metadata.");
            if(!path_.empty()){
                // VRM 1 defaults are onlyAuthor, no violent use, modification prohibited.
                const auto mod=m["modification"].str();
                const auto licence=m["licenseName"].str();
                const bool permitted=ext1.is_obj()
                    ? m["avatarPermission"].str()=="everyone"&&m["allowExcessivelyViolentUsage"].b&&
                      (mod=="allowModification"||mod=="allowModificationRedistribution")
                    : m["allowedUserName"].str()=="Everyone"&&m["violentUssageName"].str()=="Allow"&&
                      (licence=="CC0"||licence=="CC_BY"||licence=="CC_BY_SA"||licence=="CC_BY_NC"||licence=="CC_BY_NC_SA");
                if(!permitted)fail("Avatar conditions need explicit avatar, editing and violent-use rights. Choose an eligible original.");
            }
            std::string author=m["author"].str();
            for(auto& person:m["authors"].items()){
                if(author.size()>256)break;
                author+=(author.empty()?"":", ")+person.str();
            }
            out_.credit="Local VRM / "+author+" / "+m["name"].str()+m["title"].str()+
                " / "+m["licenseName"].str()+m["licenseUrl"].str()+" / "+m["otherLicenseUrl"].str()+" / "+m["otherPermissionUrl"].str()+
                " / "+m["modification"].str()+" "+m["avatarPermission"].str()+m["allowedUserName"].str();
        }else if(out_.format=="vrm")fail("The selected VRM has no avatar extension.");
        else if(!doc_["asset"]["copyright"].str().empty())out_.credit=doc_["asset"]["copyright"].str();
        for(char& c:out_.credit)if((unsigned char)c<32||c=='|'||c==127)c=' ';
        if(out_.credit.size()>1100)fail("Long attribution. Check the model credits before importing.");
        out_.credit=trim(out_.credit);
        check_extensions();
        load_buffers();
        load_pictures();
        load_materials();
        job_.step(12, "reading meshes and bones");
        place_nodes();
        load_bones();
        load_meshes();
        if (out_.parts.empty())
            fail("there is no triangle mesh in the file");
        return std::move(out_);
    }

private:
    fs::path path_, dir_;
    const Job& job_;
    json::Value doc_;
    Source out_;
    std::vector<uint8_t> glb_bin_;
    std::vector<std::vector<uint8_t>> buffers_;
    uint64_t side_ = 0;
    std::vector<int> texture_picture_;  // texture -> picture (-1)
    struct Mat {
        std::string name;
        std::array<float, 4> base{1, 1, 1, 1};
        int texture = -1, set = 0;
        std::array<float, 6> move{1, 0, 0, 0, 1, 0};  // KHR_texture_transform: how the picture lies on the mesh
        V2 on_picture(float u, float v) const { return {move[0] * u + move[1] * v + move[2], move[3] * u + move[4] * v + move[5]}; }
        void use(const json::Value& t)
        {
            texture = int(t["index"].index());
            set = int(std::max(0ll, t["texCoord"].index()));
            const auto& x = t["extensions"]["KHR_texture_transform"];
            if (!x.is_obj())
                return;
            if (x.has("texCoord"))
                set = int(std::max(0ll, x["texCoord"].index()));
            const float r = float(x["rotation"].num()), c = std::cos(r), n = std::sin(r);
            const float su = float(x["scale"][0].num(1)), sv = float(x["scale"][1].num(1));
            // counter-clockwise, as in the example of the extension and as Blender and three.js do it
            move = {c * su, n * sv, float(x["offset"][0].num()), -n * su, c * sv, float(x["offset"][1].num())};
        }
    };
    std::vector<Mat> mats_;
    std::vector<Mat4> world_;
    std::vector<int> parent_;
    std::vector<int> bone_of_node_;
    bool vrm0_ = false;

    void check_extensions()
    {
        for (const auto& e : doc_["extensionsRequired"].items()) {
            const std::string n = e.str();
            if (n == "KHR_draco_mesh_compression" || n == "EXT_meshopt_compression" || n == "KHR_meshopt_compression")
                fail("the model is compressed (" + n + "): export it again without compression");
            if (n != "KHR_materials_pbrSpecularGlossiness" && n != "KHR_texture_transform" && n != "KHR_materials_unlit" &&
                n != "KHR_materials_emissive_strength" && n.rfind("VRM", 0) != 0)
                out_.notes.push_back("ignored required extension " + n);
        }
        for (const auto& e : doc_["extensionsUsed"].items())
            if (e.str() == "VRM")
                vrm0_ = true;
        if (vrm0_)
            out_.notes.push_back("VRM 0.x faces -z: turned to face the front");
    }
    std::vector<uint8_t> side_file(const std::string& uri, const char* what)
    {
        fs::path p;
        if (path_.empty() || !beside(dir_, uri, p))
            fail(std::string("the model refers to a ") + what + " outside its folder or by a web address");
        for(auto q=p.parent_path();q!=dir_&&!q.empty()&&q!=q.parent_path();q=q.parent_path())
            if(is_link(q))fail("Move the model and textures into a regular folder.");
        const auto d = read_file(p, SIDE_LIMIT, what);
        auto key=sha256_hex(uri),hash=sha256_hex(d);
        if(out_.resources.emplace(key,hash).first->second!=hash)fail("Resource changed during inspection.");
        side_ += d.size();
        if (side_ > SIDE_LIMIT)
            fail("the files beside the model are too large together");
        return d;
    }
    void load_buffers()
    {
        const auto& bufs = doc_["buffers"];
        if (bufs.size() > 64)
            fail("the model has too many buffers");
        for (size_t i = 0; i < bufs.size(); ++i) {
            const auto& b = bufs[i];
            const long long n = b["byteLength"].index();
            if (n < 0)
                fail("a buffer of the model has no length");
            std::vector<uint8_t> d;
            const std::string uri = b["uri"].str();
            if (!b.has("uri")) {
                if (i != 0 || glb_bin_.empty())
                    fail("the model refers to a missing binary block");
                d = glb_bin_;
            } else if (uri.rfind("data:", 0) == 0) {
                const auto comma = uri.find(',');
                if (comma == std::string::npos || uri.find(";base64") > comma)
                    fail("an embedded buffer is not base64");
                d = base64(uri, comma + 1);
            } else
                d = side_file(uri, "buffer file");
            if (d.size() < size_t(n))
                fail("a buffer of the model is shorter than it says");
            d.resize(size_t(n));
            buffers_.push_back(std::move(d));
        }
        glb_bin_.clear();
        glb_bin_.shrink_to_fit();
    }
    Bytes view(long long index)
    {
        const auto& views = doc_["bufferViews"];
        if (index < 0 || size_t(index) >= views.size())
            fail("the model refers to a missing buffer view");
        const auto& v = views[size_t(index)];
        const long long b = v["buffer"].index(), off = v.has("byteOffset") ? v["byteOffset"].index() : 0, n = v["byteLength"].index();
        if (b < 0 || size_t(b) >= buffers_.size() || off < 0 || n < 0)
            fail("a buffer view of the model is damaged");
        return Bytes(buffers_[size_t(b)]).sub(size_t(off), size_t(n));
    }
    struct Acc {
        Bytes data;
        size_t count = 0, stride = 0, size = 0;  // size: bytes of one element
        int comp = 0, n = 0;
        bool norm = false;
        std::shared_ptr<std::vector<uint8_t>> own;  // a sparse accessor put together
    };
    static int kind_of(const json::Value& a)
    {
        const long long k = a["componentType"].index();
        return k > 0 && k < 10000 ? int(k) : 0;
    }
    Acc accessor(long long index, const char* what)
    {
        const auto& accs = doc_["accessors"];
        if (index < 0 || size_t(index) >= accs.size())
            fail(std::string("the model refers to missing ") + what);
        const auto& a = accs[size_t(index)];
        const auto& sparse = a["sparse"];
        Acc r;
        r.comp = kind_of(a);
        r.norm = a["normalized"].kind == json::Value::Bool && a["normalized"].b;
        const std::string t = a["type"].str();
        r.n = t == "SCALAR" ? 1 : t == "VEC2" ? 2 : t == "VEC3" ? 3 : t == "VEC4" ? 4 : t == "MAT4" ? 16 : 0;
        const int cs = r.comp == 5120 || r.comp == 5121 ? 1 : r.comp == 5122 || r.comp == 5123 ? 2 : r.comp == 5125 || r.comp == 5126 ? 4 : 0;
        const long long count = a["count"].index();
        if (!r.n || !cs || count < 0 || size_t(count) > 16'000'000)
            fail(std::string("the model has damaged ") + what);
        r.count = size_t(count);
        r.size = size_t(cs) * size_t(r.n);
        if (!a.has("bufferView")) {  // all zero
            static const std::vector<uint8_t> zeros(64, 0);
            r.data = Bytes(zeros.data(), zeros.size());
            r.stride = 0;
            if (sparse.is_obj())
                fill(r, sparse, what);
            return r;
        }
        const long long vi = a["bufferView"].index();
        const Bytes v = view(vi);
        const long long stride = doc_["bufferViews"][size_t(vi)].has("byteStride") ? doc_["bufferViews"][size_t(vi)]["byteStride"].index() : 0;
        r.stride = stride > 0 ? size_t(stride) : r.size;
        const long long off = a.has("byteOffset") ? a["byteOffset"].index() : 0;
        if (off < 0 || r.stride < r.size || r.stride > 256)
            fail(std::string("the model has damaged ") + what);
        const size_t need = r.count ? size_t(off) + r.stride * (r.count - 1) + r.size : 0;
        if (need > v.n)
            fail(std::string("the model's ") + what + " point outside their buffer");
        r.data = v.sub(size_t(off), v.n - size_t(off));
        if (sparse.is_obj())
            fill(r, sparse, what);
        return r;
    }
    // sparse data: a list of the elements that differ from the rest (or from nought), as shape keys and small edits are kept
    void fill(Acc& r, const json::Value& sparse, const char* what)
    {
        const auto& si = sparse["indices"];
        const auto& sv = sparse["values"];
        const long long n = sparse["count"].index();
        const int comp = kind_of(si);
        const size_t is = comp == 5121 ? 1 : comp == 5123 ? 2 : comp == 5125 ? 4 : 0;
        if (n < 1 || size_t(n) > r.count || !is || r.count * r.size > (512u << 20))
            fail(std::string("the model has damaged ") + what);
        const Bytes at = view(si["bufferView"].index()), values = view(sv["bufferView"].index());
        const long long ao = si.has("byteOffset") ? si["byteOffset"].index() : 0, vo = sv.has("byteOffset") ? sv["byteOffset"].index() : 0;
        if (ao < 0 || vo < 0 || size_t(ao) + size_t(n) * is > at.n || size_t(vo) + size_t(n) * r.size > values.n)
            fail(std::string("the model's ") + what + " point outside their buffer");
        auto own = std::make_shared<std::vector<uint8_t>>(r.count * r.size, uint8_t(0));
        if (r.stride)
            for (size_t i = 0; i < r.count; ++i)
                memcpy(own->data() + i * r.size, r.data.p + i * r.stride, r.size);
        for (size_t k = 0; k < size_t(n); ++k) {
            const size_t o = size_t(ao) + k * is, i = is == 1 ? at.u8(o) : is == 2 ? at.u16(o) : at.u32(o);
            if (i >= r.count)
                fail(std::string("the model has damaged ") + what);
            memcpy(own->data() + i * r.size, values.p + size_t(vo) + k * r.size, r.size);
        }
        r.own = own;
        r.data = Bytes(own->data(), own->size());
        r.stride = r.size;
    }
    static float comp_f(const Acc& a, size_t i, int k)
    {
        if (!a.stride && a.data.n == 64)
            return 0.f;
        const size_t at = i * a.stride + size_t(k) * (a.size / size_t(a.n));
        switch (a.comp) {
        case 5126: return a.data.f32(at);
        case 5121: return a.norm ? a.data.u8(at) / 255.f : float(a.data.u8(at));
        case 5123: return a.norm ? a.data.u16(at) / 65535.f : float(a.data.u16(at));
        case 5120: return a.norm ? std::max(-1.f, int8_t(a.data.u8(at)) / 127.f) : float(int8_t(a.data.u8(at)));
        case 5122: return a.norm ? std::max(-1.f, int16_t(a.data.u16(at)) / 32767.f) : float(int16_t(a.data.u16(at)));
        case 5125: return float(a.data.u32(at));
        }
        return 0.f;
    }
    static uint32_t comp_u(const Acc& a, size_t i, int k)
    {
        if (!a.stride && a.data.n == 64)
            return 0;
        const size_t at = i * a.stride + size_t(k) * (a.size / size_t(a.n));
        switch (a.comp) {
        case 5121: return a.data.u8(at);
        case 5123: return a.data.u16(at);
        case 5125: return a.data.u32(at);
        }
        fail("the model stores indices in an unknown way");
    }
    void load_pictures()
    {
        const auto& images = doc_["images"];
        const auto& textures = doc_["textures"];
        std::vector<int> pic_of_image(images.size(), -1);
        std::vector<char> tried(images.size(), 0);
        // The alpha of a picture means nothing in a material that is not see-through (alphaMode, OPAQUE unless it says so):
        // some files keep other things there, and the cloth must not lose its colour for them.
        std::vector<char> see_through(images.size(), 0);
        const auto image_of = [&](long long t) {
            if (t < 0 || size_t(t) >= textures.size())
                return -1ll;
            const auto& tx = textures[size_t(t)];
            const auto& x = tx["extensions"];
            return tx.has("source") ? tx["source"].index() : x["MSFT_texture_dds"].is_obj() ? x["MSFT_texture_dds"]["source"].index() : x["EXT_texture_webp"]["source"].index();
        };
        for (const auto& m : doc_["materials"].items()) {
            const std::string mode = m["alphaMode"].str();
            if (mode.empty() || mode == "OPAQUE")
                continue;
            for (const auto* t : {&m["pbrMetallicRoughness"]["baseColorTexture"], &m["extensions"]["KHR_materials_pbrSpecularGlossiness"]["diffuseTexture"]})
                if (const long long im = t->is_obj() ? image_of((*t)["index"].index()) : -1; im >= 0 && size_t(im) < see_through.size())
                    see_through[size_t(im)] = 1;
        }
        auto picture = [&](long long im) -> int {
            if (im < 0 || size_t(im) >= images.size())
                return -1;
            if (tried[size_t(im)])
                return pic_of_image[size_t(im)];
            tried[size_t(im)] = 1;
            const auto& m = images[size_t(im)];
            const std::string label = m["name"].str().empty() ? "texture " + std::to_string(im) : "texture '" + label_text(m["name"].str(), 30) + "'";
            try {
                job_.check();
                std::vector<uint8_t> d;
                if (m.has("bufferView")) {
                    const Bytes b = view(m["bufferView"].index());
                    d.assign(b.p, b.p + b.n);
                } else {
                    const std::string uri = m["uri"].str();
                    if (uri.rfind("data:", 0) == 0) {
                        const auto comma = uri.find(',');
                        if (comma == std::string::npos)
                            fail("an embedded texture is damaged");
                        d = base64(uri, comma + 1);
                    } else
                        d = side_file(uri, "texture file");
                }
                auto rgba = image::decode(d.data(), d.size());
                if (!see_through[size_t(im)])
                    for (size_t i = 3; i < rgba.px.size(); i += 4)
                        rgba.px[i] = 255;
                out_.add_picture(rgba);
                pic_of_image[size_t(im)] = int(out_.pictures.size() - 1);
            } catch (const Error& e) {
                out_.notes.push_back(label + " not used: " + e.what() + "; its material colour is used instead");
            }
            return pic_of_image[size_t(im)];
        };
        // Only the colour pictures are opened. Normal, roughness and other maps stay unread: they need not even be there.
        std::vector<char> colour(textures.size(), 0);
        const auto want = [&](const json::Value& holder, const char* name) {
            if (!holder.has(name))
                return;
            const long long t = holder[name]["index"].index();
            if (t >= 0 && size_t(t) < colour.size())
                colour[size_t(t)] = 1;
        };
        for (const auto& m : doc_["materials"].items()) {
            want(m["pbrMetallicRoughness"], "baseColorTexture");
            want(m["extensions"]["KHR_materials_pbrSpecularGlossiness"], "diffuseTexture");
        }
        texture_picture_.assign(textures.size(), -1);
        for (size_t t = 0; t < textures.size(); ++t) {
            const auto& tx = textures[t];
            if (!colour[t])
                continue;
            if (tx.has("source"))
                texture_picture_[t] = picture(tx["source"].index());
            else if (const auto& x = tx["extensions"]; x["MSFT_texture_dds"].is_obj())
                texture_picture_[t] = picture(x["MSFT_texture_dds"]["source"].index());
            else if (x["EXT_texture_webp"].is_obj())
                texture_picture_[t] = picture(x["EXT_texture_webp"]["source"].index());
            else if (x.size())
                out_.notes.push_back("texture " + std::to_string(t) + " uses a packed format (unsupported): export the model with PNG or JPEG textures; its material colour is used instead");
        }
    }
    void load_materials()
    {
        const auto& ms = doc_["materials"];
        for (size_t i = 0; i < ms.size(); ++i) {
            const auto& m = ms[i];
            Mat r;
            r.name = m["name"].str();
            const auto& pbr = m["pbrMetallicRoughness"];
            const auto& f = pbr["baseColorFactor"];
            if (f.size() == 4)
                for (int k = 0; k < 4; ++k)
                    r.base[size_t(k)] = float(f[size_t(k)].num(1));
            if (pbr.has("baseColorTexture"))
                r.use(pbr["baseColorTexture"]);
            const auto& sg = m["extensions"]["KHR_materials_pbrSpecularGlossiness"];
            if (sg.is_obj() && r.texture < 0) {
                const auto& d = sg["diffuseFactor"];
                if (d.size() == 4)
                    for (int k = 0; k < 4; ++k)
                        r.base[size_t(k)] = float(d[size_t(k)].num(1));
                if (sg.has("diffuseTexture"))
                    r.use(sg["diffuseTexture"]);
            }
            mats_.push_back(r);
        }
    }
    Mat4 local(const json::Value& n)
    {
        Mat4 m;
        const auto& mm = n["matrix"];
        if (mm.size() == 16) {
            for (int i = 0; i < 16; ++i)
                m.m[size_t(i)] = float(mm[size_t(i)].num(i % 5 == 0 ? 1 : 0));
            return m;
        }
        V3 t{0, 0, 0}, s{1, 1, 1};
        std::array<float, 4> q{0, 0, 0, 1};
        if (n["translation"].size() == 3)
            for (int k = 0; k < 3; ++k)
                t[size_t(k)] = float(n["translation"][size_t(k)].num());
        if (n["rotation"].size() == 4)
            for (int k = 0; k < 4; ++k)
                q[size_t(k)] = float(n["rotation"][size_t(k)].num(k == 3 ? 1 : 0));
        if (n["scale"].size() == 3)
            for (int k = 0; k < 3; ++k)
                s[size_t(k)] = float(n["scale"][size_t(k)].num(1));
        const float ql = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        if (ql > 1e-8f)
            for (auto& c : q)
                c /= ql;
        return trs(t, q, s);
    }
    void place_nodes()
    {
        const auto& nodes = doc_["nodes"];
        if (nodes.size() > 100000)
            fail("the model has too many nodes");
        world_.assign(nodes.size(), Mat4{});
        parent_.assign(nodes.size(), -1);
        std::vector<char> seen(nodes.size(), 0);
        std::vector<int> roots;
        const auto& scenes = doc_["scenes"];
        long long sc = doc_["scene"].index();
        if (sc < 0 && scenes.size())
            sc = 0;
        if (sc >= 0 && size_t(sc) < scenes.size()) {
            for (const auto& r : scenes[size_t(sc)]["nodes"].items())
                if (r.index() >= 0 && size_t(r.index()) < nodes.size())
                    roots.push_back(int(r.index()));
        } else {
            std::vector<char> child(nodes.size(), 0);
            for (size_t i = 0; i < nodes.size(); ++i)
                for (const auto& c : nodes[i]["children"].items())
                    if (c.index() >= 0 && size_t(c.index()) < nodes.size())
                        child[size_t(c.index())] = 1;
            for (size_t i = 0; i < nodes.size(); ++i)
                if (!child[i])
                    roots.push_back(int(i));
        }
        Mat4 top;
        if (vrm0_) {  // half a turn about y
            top.at(0, 0) = -1;
            top.at(2, 2) = -1;
        }
        std::vector<std::pair<int, Mat4>> todo;
        for (int r : roots)
            todo.push_back({r, top});
        while (!todo.empty()) {
            auto [i, m] = todo.back();
            todo.pop_back();
            if (seen[size_t(i)])
                continue;  // (a cycle or a second scene root: the first place wins)
            seen[size_t(i)] = 1;
            world_[size_t(i)] = m * local(nodes[size_t(i)]);
            for (const auto& c : nodes[size_t(i)]["children"].items()) {
                const long long ci = c.index();
                if (ci >= 0 && size_t(ci) < nodes.size() && !seen[size_t(ci)]) {
                    parent_[size_t(ci)] = i;
                    todo.push_back({int(ci), world_[size_t(i)]});
                }
            }
        }
        placed_ = std::move(seen);
    }
    std::vector<char> placed_;
    void load_bones()
    {
        const auto& nodes = doc_["nodes"];
        bone_of_node_.assign(nodes.size(), -1);
        for (const auto& skin : doc_["skins"].items())
            for (const auto& j : skin["joints"].items()) {
                const long long n = j.index();
                if (n < 0 || size_t(n) >= nodes.size() || bone_of_node_[size_t(n)] >= 0)
                    continue;
                Bone b;
                b.name = nodes[size_t(n)]["name"].str();
                b.at = xform(world_[size_t(n)], V3{0, 0, 0});
                bone_of_node_[size_t(n)] = int(out_.bones.size());
                out_.bones.push_back(b);
                if (out_.bones.size() > 4096)
                    fail("the model has too many bones");
            }
        for (size_t n = 0; n < nodes.size(); ++n) {
            const int b = bone_of_node_[n];
            if (b < 0)
                continue;
            for (int up = parent_[n], guard = 0; up >= 0 && guard < 100000; up = parent_[size_t(up)], ++guard)
                if (bone_of_node_[size_t(up)] >= 0) {
                    out_.bones[size_t(b)].parent = bone_of_node_[size_t(up)];
                    break;
                }
        }
    }
    void load_meshes()
    {
        const auto& nodes = doc_["nodes"];
        const auto& meshes = doc_["meshes"];
        size_t verts = 0, tris = 0;
        for (size_t ni = 0; ni < nodes.size(); ++ni) {
            const auto& node = nodes[ni];
            const long long mi = node["mesh"].index();
            if (mi < 0 || size_t(mi) >= meshes.size() || !placed_[ni])
                continue;
            job_.check();
            const auto& mesh = meshes[size_t(mi)];
            const Mat4& M = world_[ni];
            // joints of this node's skin: (bone, joint world * inverse bind)
            std::vector<std::pair<int, Mat4>> joints;
            const long long si = node["skin"].index();
            if (si >= 0 && size_t(si) < doc_["skins"].size()) {
                const auto& skin = doc_["skins"][size_t(si)];
                std::vector<Mat4> inverse;
                if (skin.has("inverseBindMatrices")) {
                    const Acc a = accessor(skin["inverseBindMatrices"].index(), "bind matrices");
                    if (a.n != 16 || a.comp != 5126)
                        fail("the model's bind matrices are damaged");
                    for (size_t i = 0; i < a.count; ++i) {
                        Mat4 m;
                        for (int k = 0; k < 16; ++k)
                            m.m[size_t(k)] = comp_f(a, i, k);
                        inverse.push_back(m);
                    }
                }
                const auto& js = skin["joints"].items();
                for (size_t j = 0; j < js.size(); ++j) {
                    const long long n = js[j].index();
                    const bool ok = n >= 0 && size_t(n) < nodes.size();
                    const Mat4 w = ok ? world_[size_t(n)] : Mat4{};
                    joints.push_back({ok ? bone_of_node_[size_t(n)] : -1, j < inverse.size() ? w * inverse[j] : w});
                }
            }
            const auto& prims = mesh["primitives"];
            for (size_t pi = 0; pi < prims.size(); ++pi) {
                const auto& p = prims[pi];
                const long long mode = p.has("mode") ? p["mode"].index() : 4;
                if (mode != 4 && mode != 5 && mode != 6)
                    continue;  // points and lines
                if (p["extensions"].has("KHR_draco_mesh_compression"))
                    fail("the model is compressed (Draco): export it again without compression");
                const auto& at = p["attributes"];
                if (!at.has("POSITION"))
                    continue;
                const Acc pa = accessor(at["POSITION"].index(), "positions");
                if (pa.n != 3 || pa.comp == 5125 || !pa.count)  // (packed positions: the node or the bones bring them to size)
                    continue;
                Part part;
                part.name = node["name"].str().empty() ? mesh["name"].str() : node["name"].str();
                if (prims.size() > 1)
                    part.name += part.name.empty() ? "part " + std::to_string(pi) : " " + std::to_string(pi);
                if (part.name.empty())
                    part.name = "mesh " + std::to_string(out_.parts.size());
                const long long mat = p["material"].index();
                const Mat* mt = mat >= 0 && size_t(mat) < mats_.size() ? &mats_[size_t(mat)] : nullptr;
                part.material = mt ? mt->name : std::string();
                if (mt) {
                    part.colour = {to_srgb(mt->base[0]), to_srgb(mt->base[1]), to_srgb(mt->base[2])};
                    if (mt->texture >= 0 && size_t(mt->texture) < texture_picture_.size())
                        part.picture = texture_picture_[size_t(mt->texture)];
                }
                // indices (strips and fans as triangles)
                std::vector<uint32_t> raw;
                if (p.has("indices")) {
                    const Acc ia = accessor(p["indices"].index(), "indices");
                    if (ia.n != 1)
                        fail("the model's indices are damaged");
                    raw.resize(ia.count);
                    for (size_t i = 0; i < ia.count; ++i)
                        raw[i] = comp_u(ia, i, 0);
                } else {
                    raw.resize(pa.count);
                    std::iota(raw.begin(), raw.end(), 0u);
                }
                if (mode == 4)
                    part.idx = std::move(raw), part.idx.resize(part.idx.size() / 3 * 3);
                else
                    for (size_t i = 2; i < raw.size(); ++i) {
                        uint32_t a = mode == 6 ? raw[0] : raw[i - 2], b = raw[i - 1], c = raw[i];
                        if (mode == 5 && (i & 1))
                            std::swap(a, b);
                        part.idx.insert(part.idx.end(), {a, b, c});
                    }
                for (uint32_t v : part.idx)
                    if (v >= pa.count)
                        fail("a triangle of the model points past its vertices");
                // attributes
                std::vector<V3> pos(pa.count), nrm;
                for (size_t i = 0; i < pa.count; ++i)
                    pos[i] = {comp_f(pa, i, 0), comp_f(pa, i, 1), comp_f(pa, i, 2)};
                if (at.has("NORMAL")) {
                    const Acc na = accessor(at["NORMAL"].index(), "normals");
                    if (na.n == 3 && na.count == pa.count) {
                        nrm.resize(pa.count);
                        for (size_t i = 0; i < pa.count; ++i)
                            nrm[i] = {comp_f(na, i, 0), comp_f(na, i, 1), comp_f(na, i, 2)};
                    }
                }
                const std::string uvname = "TEXCOORD_" + std::to_string(mt ? mt->set : 0);
                const std::string uvkey = at.has(uvname) ? uvname : at.has("TEXCOORD_0") ? "TEXCOORD_0" : "";
                if (!uvkey.empty()) {
                    const Acc ua = accessor(at[uvkey].index(), "texture coordinates");
                    if (ua.n == 2 && ua.count == pa.count) {
                        part.uv.resize(pa.count);
                        for (size_t i = 0; i < pa.count; ++i)
                            part.uv[i] = mt ? mt->on_picture(comp_f(ua, i, 0), comp_f(ua, i, 1)) : V2{comp_f(ua, i, 0), comp_f(ua, i, 1)};
                    }
                }
                if (part.uv.empty())
                    part.picture = -1;
                if (at.has("COLOR_0")) {
                    const Acc ca = accessor(at["COLOR_0"].index(), "vertex colours");
                    if ((ca.n == 3 || ca.n == 4) && ca.count == pa.count && ca.comp != 5125) {
                        const float full = ca.comp == 5126 || ca.norm ? 1.f : ca.comp == 5121 ? 1.f / 255.f : 1.f / 65535.f;
                        part.tint.resize(pa.count);
                        for (size_t i = 0; i < pa.count; ++i)
                            for (int k = 0; k < 3; ++k)
                                part.tint[i][size_t(k)] = to_srgb(comp_f(ca, i, k) * full);
                    }
                }
                // skin
                std::vector<std::array<uint16_t, 8>> jw;
                std::vector<std::array<float, 8>> ww;
                if (!joints.empty() && at.has("JOINTS_0") && at.has("WEIGHTS_0")) {
                    jw.assign(pa.count, {});
                    ww.assign(pa.count, {});
                    for (int set = 0; set < 2; ++set) {
                        const std::string jn = "JOINTS_" + std::to_string(set), wn = "WEIGHTS_" + std::to_string(set);
                        if (!at.has(jn) || !at.has(wn))
                            continue;
                        const Acc ja = accessor(at[jn].index(), "joints"), wa = accessor(at[wn].index(), "weights");
                        if (ja.n != 4 || wa.n != 4 || ja.count != pa.count || wa.count != pa.count)
                            fail("the model's skin data are damaged");
                        for (size_t i = 0; i < pa.count; ++i)
                            for (int k = 0; k < 4; ++k) {
                                const uint32_t j = comp_u(ja, i, k);
                                const float w = comp_f(wa, i, k);
                                jw[i][size_t(set * 4 + k)] = uint16_t(std::min<uint32_t>(j, 65535));
                                ww[i][size_t(set * 4 + k)] = j < joints.size() && std::isfinite(w) && w > 0 ? w : 0.f;
                            }
                    }
                }
                // where it is: by its bones, else by its node
                part.pos.resize(pa.count);
                if (!nrm.empty())
                    part.nrm.resize(pa.count);
                bool any_skin = false;
                for (size_t i = 0; i < pa.count; ++i) {
                    float sum = 0;
                    if (!ww.empty())
                        for (int k = 0; k < 8; ++k)
                            sum += ww[i][size_t(k)];
                    if (sum > 1e-6f) {
                        any_skin = true;
                        V3 q{0, 0, 0}, d{0, 0, 0};
                        for (int k = 0; k < 8; ++k) {
                            const float w = ww[i][size_t(k)];
                            if (w <= 0)
                                continue;
                            const Mat4& J = joints[jw[i][size_t(k)]].second;
                            q = add(q, mul(xform(J, pos[i]), w / sum));
                            if (!nrm.empty())
                                d = add(d, mul(apply_normal(J, nrm[i]), w / sum));
                        }
                        part.pos[i] = q;
                        if (!nrm.empty())
                            part.nrm[i] = unit(d);
                    } else {
                        part.pos[i] = xform(M, pos[i]);
                        if (!nrm.empty())
                            part.nrm[i] = apply_normal(M, nrm[i]);
                    }
                    if (!finite(part.pos[i]) || std::fabs(part.pos[i][0]) > 1e5f || std::fabs(part.pos[i][1]) > 1e5f || std::fabs(part.pos[i][2]) > 1e5f)
                        fail("the model has a vertex that is not a number or lies too far out");
                }
                if (any_skin) {
                    part.joints.resize(pa.count);
                    part.weights.resize(pa.count);
                    for (size_t i = 0; i < pa.count; ++i)
                        for (int k = 0; k < 8; ++k) {
                            const float w = ww[i][size_t(k)];
                            const int b = w > 0 ? joints[jw[i][size_t(k)]].first : -1;
                            part.joints[i][size_t(k)] = uint16_t(b >= 0 ? b : 0);
                            part.weights[i][size_t(k)] = b >= 0 ? w : 0.f;
                        }
                }
                if (part.idx.empty())
                    continue;
                verts += part.pos.size(), tris += part.triangles();
                if (verts > MAX_VERTICES || tris > MAX_TRIANGLES || out_.parts.size() >= MAX_PARTS)
                    fail("the model is too large (at most 2 million vertices and triangles, 1024 meshes)");
                out_.parts.push_back(std::move(part));
            }
        }
    }
};

// ---------------------------------------------------------------- the files of one download
/// Finds the material and picture files an OBJ or PLY names, the way players have them on disk: where the file says,
/// beside the model, in a folder below it (textures/...), or in the pictures' folder next to the model's own
/// (source/ + textures/, as most sites pack them). A folder is looked through once, at most three levels and 4,000 files.
class Beside {
public:
    explicit Beside(const fs::path& model) : dir_(model.parent_path()), stem_(lower(u8(model.stem()))) {}
    static bool is_picture(const std::string& ext) { return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga" || ext == ".bmp" || ext == ".dds"; }
    bool find(const std::string& name, fs::path& out)
    {
        std::error_code ec;
        if (beside(dir_, name, out) && fs::is_regular_file(out, ec))
            return true;
        const std::string file = last(name);
        if (file.empty())
            return false;
        if (beside(dir_, file, out) && fs::is_regular_file(out, ec))
            return true;
        list();
        if (auto it = files_.find(lower(file)); it != files_.end()) {
            out = it->second;
            return true;
        }
        // the same picture saved in another format
        const auto dot = file.find_last_of('.');
        const std::string stem = lower(file.substr(0, dot)), ext = dot == std::string::npos ? "" : lower(file.substr(dot));
        if (ext == ".mtl")
            return false;
        for (const char* e : {".png", ".jpg", ".jpeg", ".tga", ".bmp", ".dds"})
            if (auto it = files_.find(stem + e); it != files_.end()) {
                out = it->second;
                return true;
            }
        return false;
    }
    /// A model whose files name no picture: one that carries the material's or the model's name and, when `sure` is
    /// wanted, says that it is the colour
    bool guess(const std::string& material, bool sure, fs::path& out)
    {
        list();
        static const char* const ends[] = {"", "_diffuse", "_albedo", "_basecolor", "_base_color", "_diff", "_color", "_colour", "_col", "_d", "_texture", "_tex",
                                           "-diffuse", "-albedo", "-basecolor", " diffuse", " albedo", " base color", " basecolor", "diffuse", "albedo", "basecolor"};
        for (const std::string& stem : {lower(last(material)), stem_})
            if (!stem.empty())
                for (const char* end : ends)
                    for (const char* e : {".png", ".jpg", ".jpeg", ".tga", ".bmp", ".dds"})
                        if (auto it = files_.find(stem + end + e); (*end || !sure) && it != files_.end()) {
                            out = it->second;
                            return true;
                        }
        return false;
    }

private:
    fs::path dir_;
    std::string stem_;
    std::map<std::string, fs::path> files_;  // lower-case name -> the one closest to the model
    bool listed_ = false;
    static std::string last(const std::string& name)
    {
        const auto slash = name.find_last_of("/\\");
        return slash == std::string::npos ? name : name.substr(slash + 1);
    }
    void add(const fs::path& root, int deepest)
    {
        std::error_code ec;
        if (is_link(root) || !fs::is_directory(root, ec))
            return;
        std::vector<std::pair<int, fs::path>> found;
        size_t seen = 0;
        for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (++seen > 4000)
                break;
            std::error_code quiet;
            if (it->is_directory(quiet)) {
                if (it.depth() >= deepest || is_link(it->path()))
                    it.disable_recursion_pending();
                continue;
            }
            const std::string ext = lower(u8(it->path().extension()));
            if ((is_picture(ext) || ext == ".mtl") && it->is_regular_file(quiet) && !is_link(it->path()))
                found.push_back({it.depth(), it->path()});
        }
        std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (auto& f : found)
            files_.emplace(lower(u8(f.second.filename())), f.second);
    }
    void list()
    {
        if (listed_)
            return;
        listed_ = true;
        add(dir_, 3);
        const fs::path up = dir_.parent_path();
        if (!up.empty() && up != dir_)
            for (const char* n : {"textures", "texture", "tex", "maps", "images", "materials", "Textures", "Texture", "Maps", "Images", "Materials"})
                add(up / n, 1);
    }
};
/// The pictures of a model that names them (OBJ, PLY): each file is read once, however many materials use it and however
/// they spell it, with a note when one cannot be used
struct Pictures {
    Source& out;
    Beside where;
    std::map<std::string, int> read;  // the name in the model, or "\n" + the material that names none
    uint64_t side = 0;
    Pictures(Source& s, const fs::path& model) : out(s), where(model) {}
    std::vector<uint8_t> file(const fs::path& p, const char* what)
    {
        auto d = read_file(p, SIDE_LIMIT, what);
        side += d.size();
        if (side > SIDE_LIMIT)
            fail("the files beside the model are too large together");
        return d;
    }
    int get(const std::string& name)
    {
        if (name.empty())
            return -1;
        if (auto it = read.find(name); it != read.end())
            return it->second;
        int r = -1;
        try {
            fs::path p;
            if (!where.find(name, p))
                fail("it is not in the model's folder");
            r = decode(p);
        } catch (const Error& e) {
            out.notes.push_back("texture '" + label_text(name, 30) + "' not used: " + e.what() + "; its material colour is used instead");
        }
        read[name] = r;
        return r;
    }
    int guess(const std::string& material, bool sure)
    {
        const std::string key = "\n" + material;
        if (auto it = read.find(key); it != read.end())
            return it->second;
        int r = -1;
        fs::path p;
        try {
            if (where.guess(material, sure, p)) {
                const size_t before = out.pictures.size();
                r = decode(p);
                if (out.pictures.size() > before)
                    out.notes.push_back("the model names no texture: used '" + label_text(u8(p.filename()), 40) + "' found with it");
            }
        } catch (const Error&) {
        }
        read[key] = r;
        return r;
    }

private:
    struct Seen {
        int picture = -1;
        std::string why;  // it cannot be used: the reason, for the next one that asks
    };
    std::map<std::string, Seen> files_;  // the file itself, in lower case as Windows compares names
    int decode(const fs::path& p)
    {
        const auto [it, fresh] = files_.emplace(lower(u8(p.lexically_normal())), Seen{});
        Seen& s = it->second;
        if (fresh) {
            try {
                const auto d = file(p, "texture file");
                out.add_picture(image::decode(d.data(), d.size()));
                s.picture = int(out.pictures.size() - 1);
            } catch (const Error& e) {
                s.why = e.what();
            }
        }
        if (s.picture < 0)
            fail(s.why);
        return s.picture;
    }
};

// ---------------------------------------------------------------- OBJ
/// The rest of a line after its first word: names of materials and files may hold spaces
inline std::string after_word(const std::string& line)
{
    const std::string t = trim(line);
    size_t i = 0;
    while (i < t.size() && !isspace(static_cast<unsigned char>(t[i])))
        ++i;
    return trim(t.substr(i));
}
/// "map_Kd -s 2 2 1 -o 0.5 0 0 Cloth Blue.png": the options in front, then the file name as it is
inline std::string map_name(std::string rest, V2& scale, V2& offset)
{
    static const std::map<std::string, int> takes{{"-blendu", 1}, {"-blendv", 1}, {"-cc", 1}, {"-clamp", 1}, {"-texres", 1}, {"-bm", 1}, {"-boost", 1},
                                                  {"-imfchan", 1}, {"-type", 1}, {"-mm", 2}, {"-o", 3}, {"-s", 3}, {"-t", 3}};
    auto first = [&] {
        size_t i = 0;
        while (i < rest.size() && !isspace(static_cast<unsigned char>(rest[i])))
            ++i;
        return rest.substr(0, i);
    };
    auto drop = [&](size_t n) { rest = trim(rest.substr(n)); };
    for (;;) {
        const std::string w = first();
        const auto it = takes.find(lower(w));
        if (it == takes.end())
            break;
        drop(w.size());
        for (int k = 0; k < it->second; ++k) {
            const std::string a = first();
            char* end = nullptr;
            const float f = strtof(a.c_str(), &end);
            const bool number = !a.empty() && end && !*end;
            if (it->second == 3 && !number)
                break;  // (-o, -s and -t take one to three numbers)
            if (number && k < 2 && std::isfinite(f)) {
                if (it->first == "-s")
                    scale[size_t(k)] = f;
                else if (it->first == "-o")
                    offset[size_t(k)] = f;
            }
            drop(a.size());
        }
    }
    if (rest.size() > 1 && rest.front() == '"' && rest.back() == '"')
        rest = rest.substr(1, rest.size() - 2);
    return rest;
}

inline Source read_obj(const fs::path& path, const Job& job)
{
    Source out;
    out.format = "obj";
    const auto data = read_file(path, MODEL_LIMIT, "model file");
    struct Mtl {
        std::array<float, 3> kd{0.63f, 0.63f, 0.63f};
        std::string map;
        V2 scale{1, 1}, offset{0, 0};
    };
    std::map<std::string, Mtl> mtls;
    Pictures pictures(out, path);
    auto num = [](const std::string& t, float& f) {
        char* end = nullptr;
        f = strtof(t.c_str(), &end);
        return end && *end == 0 && std::isfinite(f);
    };
    auto read_mtl = [&](const std::string& name) {
        fs::path p;
        if (name.empty() || !pictures.where.find(name, p))
            return false;
        const auto d = pictures.file(p, "material file");
        std::string current;
        for (const auto& ml : split(std::string(d.begin(), d.end()), '\n')) {
            const auto mw = words(ml);
            if (mw.empty())
                continue;
            if (mw[0] == "newmtl")
                current = after_word(ml), mtls[current] = Mtl{};
            else if (!mtls.count(current))
                continue;
            else if (mw[0] == "Kd" && mw.size() >= 4)
                for (int i = 0; i < 3; ++i) {
                    float f = 0;
                    if (num(mw[size_t(i + 1)], f))
                        mtls[current].kd[size_t(i)] = std::clamp(f, 0.f, 1.f);
                }
            else if ((mw[0] == "map_Kd" || mw[0] == "map_kd") && mw.size() >= 2) {
                Mtl& m = mtls[current];
                m.map = map_name(after_word(ml), m.scale, m.offset);
            } else if (mw[0] == "map_Ka" && mw.size() >= 2 && mtls[current].map.empty()) {
                Mtl& m = mtls[current];
                m.map = map_name(after_word(ml), m.scale, m.offset);
            }
        }
        return true;
    };
    bool any_mtl = false, coloured = false;
    std::vector<std::array<uint8_t, 3>> vc;  // colours behind the positions (ZBrush, MeshLab)
    std::vector<V3> v, vn;
    std::vector<V2> vt;
    struct Key {
        int v, t, n;
        bool operator<(const Key& o) const { return std::tie(v, t, n) < std::tie(o.v, o.t, o.n); }
    };
    struct Building {
        Part part;
        std::map<Key, uint32_t> at;
        bool any_uv = false, any_n = false;
    };
    std::vector<Building> parts;
    std::map<std::pair<std::string, std::string>, size_t> which;
    std::string object = "mesh", group, material;
    size_t current = SIZE_MAX;
    auto cur = [&]() -> Building& {
        if (current == SIZE_MAX) {
            const std::string name = group.empty() ? object : group;
            auto k = std::make_pair(name, material);
            auto it = which.find(k);
            if (it == which.end()) {
                if (parts.size() >= MAX_PARTS)
                    fail("the model has too many meshes");
                it = which.emplace(k, parts.size()).first;
                parts.emplace_back();
                parts.back().part.name = name;
                parts.back().part.material = material;
            }
            current = it->second;
        }
        return parts[current];
    };
    size_t verts = 0, tris = 0, line_no = 0;
    std::string line;
    const char* p = reinterpret_cast<const char*>(data.data());
    const char* e = p + data.size();
    while (p < e) {
        const char* q = static_cast<const char*>(memchr(p, '\n', size_t(e - p)));
        if (!q)
            q = e;
        line.assign(p, q);
        p = q < e ? q + 1 : e;
        if ((++line_no & 0xffff) == 0)
            job.check();
        const auto w = words(line);
        if (w.empty() || w[0][0] == '#')
            continue;
        const std::string& k = w[0];
        if (k == "v" && w.size() >= 4) {
            V3 a;
            for (int i = 0; i < 3; ++i)
                if (!num(w[size_t(i + 1)], a[size_t(i)]) || std::fabs(a[size_t(i)]) > 1e5f)
                    fail("the OBJ has a bad vertex on line " + std::to_string(line_no));
            v.push_back(a);
            if (v.size() > MAX_VERTICES)
                fail("the model is too large");
            std::array<uint8_t, 3> c{255, 255, 255};
            float f[3];
            if (w.size() >= 7 && num(w[4], f[0]) && num(w[5], f[1]) && num(w[6], f[2])) {
                const float full = f[0] > 1 || f[1] > 1 || f[2] > 1 ? 1.f : 255.f;
                for (int i = 0; i < 3; ++i)
                    c[size_t(i)] = uint8_t(std::clamp(int(std::lround(f[i] * full)), 0, 255));
                coloured = true;
            }
            vc.push_back(c);
        } else if (k == "vt" && w.size() >= 3) {
            V2 a{0, 0};
            if (!num(w[1], a[0]) || !num(w[2], a[1]))
                fail("the OBJ has a bad texture coordinate on line " + std::to_string(line_no));
            a[1] = 1.f - a[1];  // OBJ's v goes up, glTF's down
            vt.push_back(a);
        } else if (k == "vn" && w.size() >= 4) {
            V3 a;
            for (int i = 0; i < 3; ++i)
                if (!num(w[size_t(i + 1)], a[size_t(i)]))
                    fail("the OBJ has a bad normal on line " + std::to_string(line_no));
            vn.push_back(unit(a));
        } else if (k == "o" || k == "g") {
            std::string n = trim(line.substr(line.find(k) + k.size()));
            if (k == "o")
                object = n.empty() ? "mesh" : n, group.clear();
            else
                group = n;
            current = SIZE_MAX;
        } else if (k == "usemtl") {
            material = after_word(line);
            current = SIZE_MAX;
        } else if (k == "mtllib") {
            if (read_mtl(after_word(line)))
                any_mtl = true;
            else
                for (size_t i = 1; i < w.size(); ++i)
                    any_mtl |= read_mtl(w[i]);  // (several files in one line)
        } else if (k == "f" && w.size() >= 4) {
            Building& b = cur();
            std::vector<uint32_t> poly;
            for (size_t i = 1; i < w.size(); ++i) {
                const auto f = split(w[i], '/');
                auto idx = [&](size_t j, size_t n) -> int {
                    if (j >= f.size() || f[j].empty())
                        return -1;
                    char* end = nullptr;
                    const long x = strtol(f[j].c_str(), &end, 10);
                    if (!end || *end)
                        fail("the OBJ has a bad face on line " + std::to_string(line_no));
                    const long r = x < 0 ? long(n) + x : x - 1;
                    if (r < 0 || r >= long(n))
                        fail("a face of the OBJ points past its vertices (line " + std::to_string(line_no) + ")");
                    return int(r);
                };
                const Key key{idx(0, v.size()), idx(1, vt.size()), idx(2, vn.size())};
                if (key.v < 0)
                    fail("the OBJ has a face without a vertex (line " + std::to_string(line_no) + ")");
                auto it = b.at.find(key);
                if (it == b.at.end()) {
                    it = b.at.emplace(key, uint32_t(b.part.pos.size())).first;
                    b.part.pos.push_back(v[size_t(key.v)]);
                    b.part.uv.push_back(key.t >= 0 ? vt[size_t(key.t)] : V2{0, 0});
                    b.part.nrm.push_back(key.n >= 0 ? vn[size_t(key.n)] : V3{0, 0, 0});
                    b.part.tint.push_back(vc[size_t(key.v)]);
                    b.any_uv |= key.t >= 0;
                    b.any_n |= key.n >= 0;
                    if (++verts > MAX_VERTICES)
                        fail("the model is too large");
                }
                poly.push_back(it->second);
            }
            for (size_t i = 2; i < poly.size(); ++i)
                b.part.idx.insert(b.part.idx.end(), {poly[0], poly[i - 1], poly[i]});
            tris += poly.size() - 2;
            if (tris > MAX_TRIANGLES)
                fail("the model is too large");
        }
    }
    if (!any_mtl)  // the material file under the model's own name, when the model does not say or says it wrong
        any_mtl = read_mtl(u8(path.stem()) + ".mtl");
    for (auto& b : parts) {
        if (b.part.idx.empty())
            continue;
        if (!b.any_uv)
            b.part.uv.clear();
        if (!b.any_n)
            b.part.nrm.clear();
        if (!coloured)
            b.part.tint.clear();
        const auto it = mtls.find(b.part.material);
        if (it != mtls.end()) {
            const auto& m = it->second;
            b.part.colour = {to_srgb(m.kd[0]), to_srgb(m.kd[1]), to_srgb(m.kd[2])};
            if (!b.part.uv.empty()) {
                b.part.picture = pictures.get(m.map);
                if (b.part.picture >= 0)
                    for (auto& t : b.part.uv)  // (the options count from the picture's lower edge)
                        t = {t[0] * m.scale[0] + m.offset[0], 1.f - ((1.f - t[1]) * m.scale[1] + m.offset[1])};
            }
        }
        if (b.part.picture < 0 && !b.part.uv.empty() && !coloured && (it == mtls.end() || it->second.map.empty())) {
            // a material without a picture and in plain grey was most likely never set up: its files may still be there
            const auto& c = b.part.colour;
            const bool grey = std::max({c[0], c[1], c[2]}) - std::min({c[0], c[1], c[2]}) <= 2;
            if (!any_mtl || grey)
                b.part.picture = pictures.guess(b.part.material, any_mtl);
        }
        if (b.part.picture >= 0)
            b.part.colour = {255, 255, 255}, b.part.tint.clear();
        else if (coloured)
            b.part.colour = {255, 255, 255};
        out.parts.push_back(std::move(b.part));
    }
    if (out.parts.empty())
        fail("there is no mesh in the OBJ");
    return out;
}

// ---------------------------------------------------------------- STL: triangles and nothing else
inline Source read_stl(const fs::path& path, const Job& job)
{
    const auto d = read_file(path, MODEL_LIMIT, "model file");
    Source out;
    out.format = "stl";
    Part part;
    part.name = u8(path.stem());
    struct Hash {
        size_t operator()(const std::array<uint32_t, 3>& k) const { return size_t(k[0] * 73856093u ^ k[1] * 19349663u ^ k[2] * 83492791u); }
    };
    std::unordered_map<std::array<uint32_t, 3>, uint32_t, Hash> at;  // the file repeats every corner: one point per place
    auto corner = [&](V3 v) {
        std::array<uint32_t, 3> k;
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(v[size_t(i)]) || std::fabs(v[size_t(i)]) > 1e5f)
                fail("the model has a vertex that is not a number or lies too far out");
            if (v[size_t(i)] == 0)
                v[size_t(i)] = 0;  // (-0)
            memcpy(&k[size_t(i)], &v[size_t(i)], 4);
        }
        const auto it = at.emplace(k, uint32_t(part.pos.size()));
        if (it.second)
            part.pos.push_back(v);
        part.idx.push_back(it.first->second);
        if (part.idx.size() > MAX_TRIANGLES * 3)
            fail("the model is too large (at most 2 million triangles)");
    };
    const Bytes b(d);
    const uint64_t n = d.size() >= 84 ? b.u32(80) : 0;
    if (d.size() >= 84 && n && 84 + n * 50 <= d.size() && (84 + n * 50 == d.size() || memcmp(d.data(), "solid", 5))) {
        for (size_t t = 0; t < n; ++t) {
            if ((t & 0xffff) == 0)
                job.check();
            for (size_t c = 0; c < 3; ++c)
                corner({b.f32(84 + t * 50 + 12 + c * 12), b.f32(84 + t * 50 + 16 + c * 12), b.f32(84 + t * 50 + 20 + c * 12)});
        }
    } else {
        size_t line_no = 0;
        for (const auto& line : split(std::string(d.begin(), d.end()), '\n')) {
            if ((++line_no & 0xffff) == 0)
                job.check();
            const auto w = words(line);
            if (w.size() < 4 || lower(w[0]) != "vertex")
                continue;
            corner({strtof(w[1].c_str(), nullptr), strtof(w[2].c_str(), nullptr), strtof(w[3].c_str(), nullptr)});
        }
    }
    part.idx.resize(part.idx.size() / 3 * 3);
    if (part.idx.empty())
        fail("there is no mesh in the STL");
    out.parts.push_back(std::move(part));
    return out;
}

// ---------------------------------------------------------------- PLY: scans and MeshLab's own format
inline Source read_ply(const fs::path& path, const Job& job)
{
    const auto d = read_file(path, MODEL_LIMIT, "model file");
    Source out;
    out.format = "ply";
    struct Prop {
        std::string name;
        int type = 0, count = 0;  // count: the type of a list's length (0: one value)
    };
    struct Element {
        std::string name;
        uint64_t n = 0;
        std::vector<Prop> props;
    };
    auto type_of = [](const std::string& t) {  // bytes, + 10 signed, + 20 a fraction
        static const std::map<std::string, int> m{{"char", 11}, {"int8", 11}, {"uchar", 1}, {"uint8", 1}, {"short", 12}, {"int16", 12}, {"ushort", 2}, {"uint16", 2},
                                                  {"int", 14}, {"int32", 14}, {"uint", 4}, {"uint32", 4}, {"float", 24}, {"float32", 24}, {"double", 28}, {"float64", 28}};
        const auto it = m.find(t);
        if (it == m.end())
            fail("the PLY has values of an unknown kind");
        return it->second;
    };
    std::vector<Element> elements;
    std::string texture;
    int format = -1;  // 0 text, 1 little endian, 2 big endian
    size_t at = 0;
    for (bool end = false; !end;) {
        const auto* q = static_cast<const uint8_t*>(memchr(d.data() + at, '\n', d.size() - at));
        if (!q || at > (1u << 20))
            fail("the PLY has no complete header");
        const std::string line(d.begin() + std::ptrdiff_t(at), d.begin() + (q - d.data()));
        const auto w = words(line);
        if (!at && (w.empty() || w[0] != "ply"))
            fail("the file is not a PLY model");
        at = size_t(q - d.data()) + 1;
        if (w.empty())
            continue;
        if (w[0] == "end_header")
            end = true;
        else if (w[0] == "format" && w.size() > 1)
            format = w[1] == "ascii" ? 0 : w[1] == "binary_little_endian" ? 1 : w[1] == "binary_big_endian" ? 2 : -1;
        else if (w[0] == "comment" && w.size() > 2 && lower(w[1]) == "texturefile" && texture.empty())
            texture = after_word(after_word(line));
        else if (w[0] == "element" && w.size() > 2)
            elements.push_back({w[1], strtoull(w[2].c_str(), nullptr, 10), {}});
        else if (w[0] == "property" && w.size() > 2 && !elements.empty()) {
            if (w[1] == "list" && w.size() > 4)
                elements.back().props.push_back({w[4], type_of(w[3]), type_of(w[2])});
            else
                elements.back().props.push_back({w[2], type_of(w[1]), 0});
        }
    }
    if (format < 0)
        fail("the PLY has values of an unknown kind");
    auto value = [&](int type) -> double {
        const size_t n = size_t(type % 10);
        if (!format) {
            while (at < d.size() && isspace(d[at]))
                ++at;
            const size_t a = at;
            while (at < d.size() && !isspace(d[at]))
                ++at;
            if (a == at)
                fail("the PLY ends early");
            return strtod(std::string(d.begin() + std::ptrdiff_t(a), d.begin() + std::ptrdiff_t(at)).c_str(), nullptr);
        }
        if (n > d.size() - at)
            fail("the PLY ends early");
        uint8_t v[8] = {};
        for (size_t i = 0; i < n; ++i)
            v[i] = d[format == 1 ? at + i : at + n - 1 - i];
        at += n;
        auto as = [&](auto x) {
            memcpy(&x, v, sizeof x);
            return double(x);
        };
        switch (type) {
        case 1: return v[0];
        case 11: return as(int8_t{});
        case 2: return as(uint16_t{});
        case 12: return as(int16_t{});
        case 4: return as(uint32_t{});
        case 14: return as(int32_t{});
        case 24: return as(float{});
        default: return as(double{});
        }
    };
    Part part;
    part.name = u8(path.stem());
    bool normals_ = false, uv = false, colours = false;
    for (const auto& e : elements) {
        const bool vertex = e.name == "vertex", face = e.name == "face";
        if ((vertex && e.n > MAX_VERTICES) || (face && e.n > MAX_TRIANGLES) || e.n > 50'000'000)
            fail("the model is too large (at most 2 million vertices and triangles)");
        if (e.props.empty())
            continue;  // (nothing in the file, however many the header promises)
        if (vertex && part.pos.size() + e.n > MAX_VERTICES)
            fail("the model is too large (at most 2 million vertices and triangles)");
        std::vector<int> role(e.props.size(), -1);
        if (vertex)
            for (size_t i = 0; i < e.props.size(); ++i) {
                static const std::map<std::string, int> roles{{"x", 0}, {"y", 1}, {"z", 2}, {"nx", 3}, {"ny", 4}, {"nz", 5}, {"u", 6}, {"v", 7}, {"s", 6}, {"t", 7},
                                                              {"texture_u", 6}, {"texture_v", 7}, {"red", 8}, {"green", 9}, {"blue", 10},
                                                              {"diffuse_red", 8}, {"diffuse_green", 9}, {"diffuse_blue", 10}, {"r", 8}, {"g", 9}, {"b", 10}};
                if (const auto it = roles.find(lower(e.props[i].name)); it != roles.end() && !e.props[i].count)
                    role[i] = it->second, normals_ |= role[i] == 3, uv |= role[i] == 6, colours |= role[i] == 8;
            }
        for (uint64_t k = 0; k < e.n; ++k) {
            if ((k & 0xffff) == 0)
                job.check();
            double v[11] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1};
            for (size_t i = 0; i < e.props.size(); ++i) {
                const Prop& p = e.props[i];
                if (!p.count) {
                    const double x = value(p.type);
                    if (role[i] >= 0)
                        v[role[i]] = role[i] >= 8 && p.type < 20 ? x / (p.type % 10 == 1 ? 255.0 : 65535.0) : x;
                    continue;
                }
                const double n = value(p.count);
                if (!(n >= 0 && n <= 100000))  // (a length that is not a number is refused as well)
                    fail("the PLY has a damaged face");
                const bool corners = face && (p.name == "vertex_indices" || p.name == "vertex_index");
                std::vector<uint32_t> poly;
                for (int c = 0; c < int(n); ++c) {
                    const double x = value(p.type);
                    if (corners) {
                        if (!(x >= 0 && x < double(part.pos.size())))
                            fail("a face of the PLY points past its vertices");
                        poly.push_back(uint32_t(x));
                    }
                }
                for (size_t c = 2; c < poly.size(); ++c)
                    part.idx.insert(part.idx.end(), {poly[0], poly[c - 1], poly[c]});
                if (part.triangles() > MAX_TRIANGLES)
                    fail("the model is too large (at most 2 million vertices and triangles)");
            }
            if (!vertex)
                continue;
            const V3 a{float(v[0]), float(v[1]), float(v[2])};
            if (!finite(a) || std::fabs(a[0]) > 1e5f || std::fabs(a[1]) > 1e5f || std::fabs(a[2]) > 1e5f)
                fail("the model has a vertex that is not a number or lies too far out");
            part.pos.push_back(a);
            part.nrm.push_back(unit({float(v[3]), float(v[4]), float(v[5])}));
            part.uv.push_back({float(v[6]), 1.f - float(v[7])});
            std::array<uint8_t, 3> c;
            for (int q = 0; q < 3; ++q)
                c[size_t(q)] = uint8_t(std::clamp(int(std::lround(v[8 + q] * 255.0)), 0, 255));
            part.tint.push_back(c);
        }
    }
    if (part.idx.empty())
        fail("there is no mesh in the PLY");
    if (!normals_)
        part.nrm.clear();
    if (!uv)
        part.uv.clear();
    if (!colours)
        part.tint.clear();
    else
        part.colour = {255, 255, 255};
    if (uv) {
        Pictures pictures(out, path);
        part.picture = texture.empty() ? colours ? -1 : pictures.guess("", false) : pictures.get(texture);
        if (part.picture >= 0)
            part.colour = {255, 255, 255}, part.tint.clear();
    }
    out.parts.push_back(std::move(part));
    return out;
}

// ---------------------------------------------------------------- any
inline void finish(Source& s)
{
    // drop empty parts, make normals where there are none, turn round triangles facing against their normals
    s.parts.erase(std::remove_if(s.parts.begin(), s.parts.end(), [](const Part& p) { return p.idx.empty(); }), s.parts.end());
    for (auto& p : s.parts) {
        if (std::all_of(p.tint.begin(), p.tint.end(), [](const auto& c) { return c[0] == 255 && c[1] == 255 && c[2] == 255; }))
            p.tint.clear();  // (white: no colours of its own)
        if (p.nrm.size() != p.pos.size() || std::all_of(p.nrm.begin(), p.nrm.end(), [](const V3& n) { return n[0] == 0 && n[1] == 0 && n[2] == 0; })) {
            p.nrm.assign(p.pos.size(), V3{0, 0, 0});
            for (size_t t = 0; t + 2 < p.idx.size(); t += 3) {
                const V3 f = cross(sub(p.pos[p.idx[t + 1]], p.pos[p.idx[t]]), sub(p.pos[p.idx[t + 2]], p.pos[p.idx[t]]));
                for (int k = 0; k < 3; ++k)
                    p.nrm[p.idx[t + size_t(k)]] = add(p.nrm[p.idx[t + size_t(k)]], f);
            }
            for (auto& n : p.nrm)
                n = unit(n);
        } else {
            for (size_t t = 0; t + 2 < p.idx.size(); t += 3) {
                const uint32_t a = p.idx[t], b = p.idx[t + 1], c = p.idx[t + 2];
                const V3 f = cross(sub(p.pos[b], p.pos[a]), sub(p.pos[c], p.pos[a]));
                const V3 n = add(add(p.nrm[a], p.nrm[b]), p.nrm[c]);
                if (dot(f, n) < 0)
                    std::swap(p.idx[t + 1], p.idx[t + 2]);
            }
        }
    }
}

inline Source read(const fs::path& path, const Job& job)
{
    const std::string ext = lower(u8(path.extension()));
    Source s;
    if (ext == ".glb" || ext == ".gltf" || ext == ".vrm")
        s = Gltf(path, job).run();
    else if (ext == ".obj")
        s = read_obj(path, job);
    else if (ext == ".stl")
        s = read_stl(path, job);
    else if (ext == ".ply")
        s = read_ply(path, job);
    else if (ext == ".fbx")
        fail("an .fbx is read through Blender first");
    else
        fail("the file is not a model Modmee reads (.glb, .gltf, .vrm, .obj, .fbx, .stl or .ply)");
    finish(s);
    if (s.parts.empty())
        fail("there is no mesh in the file");
    return s;
}

}  // namespace mgs::src

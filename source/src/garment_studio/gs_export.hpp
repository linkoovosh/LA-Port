// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: a saved garment or an imported character as a .glb for other programs (FurrVI Studio, Blender).
// The shape as it stands in the game, skinned to the game's main joints under their own names, with its colours as one
// picture and its credit in the file. It goes into the folder the player chose, under a name that is still free.
//
// The joints' names and the places of the main ones were read from VicePeds' public skeleton files (MIT,
// NOTICE-furrvi-viceped.md). Fingers, toes and the small helper joints follow the main joint they hang on: a joint in a
// wrong place would bend the model in the next program.
#pragma once
#include "gs_image.hpp"
#include "gs_json.hpp"
#include "gs_library.hpp"

namespace mgs::exporting {
constexpr uint64_t kPiece = 64u << 20, kPicture = 64u << 20;
constexpr size_t kMost = 65535;  // points and triangles: the game's own limit, and FurrVI Studio's

struct Shape {
    std::string name, credit, what;  // what: "character", or the garment's kind
    int sex = 2;                     // whose body it stands on: 1 Jason, 2 Lucia
    std::vector<V3> pos, nrm;        // the game's axes
    std::vector<V2> uv;
    std::vector<std::array<uint32_t, body::INFLUENCES>> joint;  // by the hash of the joint's name
    std::vector<std::array<float, body::INFLUENCES>> weight;
    std::vector<uint32_t> idx;
    std::vector<uint8_t> png;
};

// ---------------------------------------------------------------- the joints
struct Main {
    const char* name;
    int up;             // the joint above it in this list (* joints: of the same side)
    V3 lucia, jason;    // rest place: x to the wearer's left, y backwards, z up; a * joint's right one has -x
    const char* close;  // the joints that move with it
};
// * is L or R.
inline const std::vector<Main>& mains()
{
    static const std::vector<Main> list{
        {"SKEL_Pelvis", -1, {0, 0, -.032f}, {0, .012f, .056f},
         "SKEL_ROOT BM_pelvis BM_*_Butt BM_*_Pelvis BM_pelvisFront BM_pelvisRear BM_pelvisRearLo BM_Stomach_low BM_Stomach_*_low BM_Stomach_WeaponTuck"},
        {"BM_Spine0", 0, {0, 0, -.020f}, {0, .024f, .059f},
         "SKEL_Spine_Root SKEL_Spine0 SKEL_Spine1 SKEL_Spine2 BM_*_Spine0 BM_*_RearSpine0 BM_RearSpine0 BM_Spine1 BM_*_Spine1 BM_Stomach BM_RearSpine1 "
         "BM_Spine2 BM_*_Spine2 BM_RearSpine2"},
        {"BM_Spine5", 1, {0, .044f, .321f}, {0, .074f, .421f},
         "SKEL_Spine3 SKEL_Spine4 SKEL_Spine5 SKEL_Spine6 BM_Spine3 BM_*_Spine3 BM_*_Spine3Pinch BM_StomachUpper BM_RearSpine3 BM_Spine4 BM_*_Spine4 "
         "BM_*_Breast BM_*_Bot_Breast BM_*_Top_Breast BM_Cleavage BM_RearSpine4 BM_RearSpine5 BM_*_Pectoralis BM_*_PectoralisLo SKEL_*_Collarbone "
         "SKEL_*_Clavicle BM_*_Clavicle BM_*_Trapezius BM_*_Scapula SKEL_*_Scapula SKEL_*_Acromion BM_*_Armpit"},
        {"BM_Neck1", 2, {0, .008f, .461f}, {0, .012f, .564f},
         "SKEL_Neck0 SKEL_Neck1 SKEL_Neck2 BM_Neck0 BM_Neck2 BM_*_Mastoid0 BM_*_Mastoid1 BM_*_Mastoid2 BM_*_NeckBack0 BM_*_NeckBack1 BM_*_NeckBack2 "
         "BM_Throat0 BM_Throat1 BM_Throat2 BM_*_Trap BM_HoodCollar"},
        {"BM_Head", 3, {0, -.016f, .555f}, {0, -.015f, .649f}, "SKEL_Head BM_*_Cheek BM_Chin BM_Occipitalis"},
        {"BM_*_UpperArm", 2, {.157f, .015f, .376f}, {.186f, .038f, .451f},
         "SKEL_*_UpperArm BM_*_UpperArmLo BM_*_Bicep BM_*_BicepDefinition BM_*_Tricep BM_*_Deltoid BM_*_DeltoidMid BM_*_DeltoidBack BM_*_DeltoidFront "
         "BM_*_DeltoidDefinition"},
        {"BM_*_Forearm", 5, {.361f, -.013f, .198f}, {.410f, .007f, .255f}, "SKEL_*_Forearm BM_*_Brachioradialis"},
        {"SKEL_*_Hand", 6, {.516f, -.161f, .046f}, {.563f, -.139f, .106f},
         "SKEL_*_Finger00 SKEL_*_Finger01 SKEL_*_Finger02 SKEL_*_Finger10 SKEL_*_Finger11 SKEL_*_Finger12 SKEL_*_Finger13 SKEL_*_Finger20 SKEL_*_Finger21 "
         "SKEL_*_Finger22 SKEL_*_Finger23 SKEL_*_Finger30 SKEL_*_Finger31 SKEL_*_Finger32 SKEL_*_Finger33 SKEL_*_Finger40 SKEL_*_Finger41 SKEL_*_Finger42 "
         "SKEL_*_Finger43"},
        {"BM_*_Thigh", 0, {.096f, -.001f, -.097f}, {.093f, -.008f, -.038f}, "SKEL_*_Thigh BM_*_ThighInner BM_*_Quadriceps BM_*_Hamstrings"},
        {"BM_*_Calf", 8, {.121f, .009f, -.510f}, {.128f, .006f, -.482f}, "SKEL_*_Calf"},
        {"BM_*_Foot", 9, {.149f, .064f, -.920f}, {.159f, .063f, -.902f},
         "SKEL_*_Foot BM_*_AnkleCounter BM_*_Metatarsals BM_*_Sole BM_*_ToeCrease BM_*_Toe SKEL_*_Toe0 SKEL_*_Toe10 SKEL_*_Toe20"},
    };
    return list;
}
inline std::string sided(std::string name, char side)
{
    if (const size_t at = name.find('*'); at != std::string::npos)
        name[at] = side;
    return name;
}
struct Joint {
    std::string name;
    int up = -1;
    V3 at{0, 0, 0};
};
struct Skeleton {
    std::vector<Joint> joints;    // the seventeen main joints, each after the one above it
    std::map<uint32_t, int> of;   // hash of a joint's name -> the main joint it is, or moves with
};
inline Skeleton skeleton(int sex)
{
    Skeleton s;
    const auto& list = mains();
    std::map<std::pair<int, char>, int> index;
    auto add_joint = [&](int i, char side) {
        const Main& m = list[size_t(i)];
        Joint j;
        j.name = sided(m.name, side ? side : 'L');
        j.at = sex == 1 ? m.jason : m.lucia;
        if (side == 'R')
            j.at[0] = -j.at[0];
        if (m.up >= 0) {
            const auto mine = index.find({m.up, side});
            j.up = mine != index.end() ? mine->second : index.at({m.up, 0});
        }
        const int n = int(s.joints.size());
        index[{i, side}] = n;
        s.of[joaat(j.name)] = n;
        for (const std::string& w : words(m.close))
            for (char c : {'L', 'R'})
                if (!side || side == c)
                    s.of.emplace(joaat(sided(w, c)), n);
        s.joints.push_back(std::move(j));
    };
    for (int i = 0; i < int(list.size()); ++i)
        if (!std::strchr(list[size_t(i)].name, '*'))
            add_joint(i, 0);
    for (char side : {'L', 'R'})
        for (int i = 0; i < int(list.size()); ++i)
            if (std::strchr(list[size_t(i)].name, '*'))
                add_joint(i, side);
    return s;
}

// ---------------------------------------------------------------- the .glb
inline std::string quoted(const std::string& s)
{
    std::string o = "\"";
    for (size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        const size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        bool whole = n && i + n <= s.size();
        for (size_t k = 1; whole && k < n; ++k)
            whole = (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
        if (!whole) {
            o += '?', ++i;
            continue;
        }
        if (n > 1)
            o.append(s, i, n);
        else if (c == '"' || c == '\\')
            o += '\\', o += char(c);
        else if (c == '\n')
            o += "\\n";
        else
            o += c < 32 || c == 127 ? ' ' : char(c);
        i += n;
    }
    return o + "\"";
}
inline std::string number(float v)
{
    char b[40];
    snprintf(b, sizeof b, "%.9g", double(v == 0 ? 0.f : v));
    return b;
}
inline std::string triple(const V3& p) { return "[" + number(p[0]) + "," + number(p[1]) + "," + number(p[2]) + "]"; }
inline V3 gltf_axes(const V3& p) { return {p[0], p[2], -p[1]}; }

inline std::vector<uint8_t> glb(const Shape& s)
{
    const size_t n = s.pos.size();
    if (!n || n > kMost || s.idx.empty() || s.idx.size() % 3 || s.idx.size() / 3 > kMost)
        fail("it has no points, or more than the game takes");
    if (s.nrm.size() != n || s.uv.size() != n || s.joint.size() != n || s.weight.size() != n || s.png.size() < 33)
        fail("internal: a list of the exported shape has the wrong length");
    if (const uint32_t top = *std::max_element(s.idx.begin(), s.idx.end()); top >= n)
        fail("a triangle of it points nowhere");
    const Skeleton bones = skeleton(s.sex);

    // Joints without a name Modmee knows go to the main joint nearest to the points they carry.
    std::map<uint32_t, int> of = bones.of;
    std::map<uint32_t, std::array<double, 4>> strange;
    for (size_t v = 0; v < n; ++v)
        for (size_t k = 0; k < body::INFLUENCES; ++k)
            if (s.weight[v][k] > 0 && !of.count(s.joint[v][k])) {
                auto& c = strange[s.joint[v][k]];
                for (size_t a = 0; a < 3; ++a)
                    c[a] += double(s.weight[v][k]) * s.pos[v][a];
                c[3] += s.weight[v][k];
            }
    for (const auto& [id, c] : strange) {
        const V3 centre{float(c[0] / c[3]), float(c[1] / c[3]), float(c[2] / c[3])};
        size_t best = 0;
        for (size_t j = 1; j < bones.joints.size(); ++j)
            if (len(sub(bones.joints[j].at, centre)) < len(sub(bones.joints[best].at, centre)))
                best = j;
        of[id] = int(best);
    }

    std::vector<uint8_t> bin;
    std::string views, accessors;
    size_t count = 0;
    auto view = [&](size_t from, const char* more) {
        views += std::string(count++ ? "," : "") + "{\"buffer\":0,\"byteOffset\":" + std::to_string(from) + ",\"byteLength\":" + std::to_string(bin.size() - from) + more + "}";
        while (bin.size() % 4)
            bin.push_back(0);
    };
    auto accessor = [&](int type, size_t many, const char* shape, const std::string& more) {
        accessors += std::string(accessors.empty() ? "" : ",") + "{\"bufferView\":" + std::to_string(count - 1) + ",\"componentType\":" + std::to_string(type) + ",\"count\":" +
                     std::to_string(many) + ",\"type\":\"" + shape + "\"" + more + "}";
    };
    constexpr const char* kPoints = ",\"target\":34962";
    V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    size_t from = 0;
    for (const V3& p : s.pos) {
        const V3 q = gltf_axes(p);
        for (size_t a = 0; a < 3; ++a) {
            if (!std::isfinite(q[a]) || std::fabs(q[a]) > 100)
                fail("a point of it is damaged");
            lo[a] = std::min(lo[a], q[a]), hi[a] = std::max(hi[a], q[a]);
            push<float>(bin, q[a]);
        }
    }
    view(from, kPoints), accessor(5126, n, "VEC3", ",\"min\":" + triple(lo) + ",\"max\":" + triple(hi));
    from = bin.size();
    for (const V3& p : s.nrm) {
        const bool good = std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]) && len(p) > 1e-6f;
        const V3 q = good ? unit(gltf_axes(p)) : V3{0, 1, 0};
        for (size_t a = 0; a < 3; ++a)
            push<float>(bin, q[a]);
    }
    view(from, kPoints), accessor(5126, n, "VEC3", "");
    from = bin.size();
    for (const V2& t : s.uv)
        for (size_t a = 0; a < 2; ++a)
            push<float>(bin, std::isfinite(t[a]) ? t[a] : 0.f);
    view(from, kPoints), accessor(5126, n, "VEC2", "");
    std::vector<std::array<float, 4>> weights(n);
    from = bin.size();
    for (size_t v = 0; v < n; ++v) {
        std::map<int, float> sum;
        float all = 0;
        for (size_t k = 0; k < body::INFLUENCES; ++k)
            if (const float w = s.weight[v][k]; std::isfinite(w) && w > 0)
                sum[of.at(s.joint[v][k])] += w, all += w;
        if (all <= 0)
            sum[0] = all = 1;
        std::vector<std::pair<float, int>> best;
        for (const auto& [j, w] : sum)
            best.push_back({w / all, j});
        std::sort(best.begin(), best.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
        if (best.size() > 4) {  // (the file has room for four: together they are all of it again)
            best.resize(4);
            const float kept = best[0].first + best[1].first + best[2].first + best[3].first;
            for (auto& x : best)
                x.first /= kept;
        }
        for (size_t k = 0; k < 4; ++k) {
            push<uint8_t>(bin, uint8_t(k < best.size() ? best[k].second : 0));
            weights[v][k] = k < best.size() ? best[k].first : 0.f;
        }
    }
    view(from, kPoints), accessor(5121, n, "VEC4", "");
    from = bin.size();
    for (const auto& w : weights)
        for (float x : w)
            push<float>(bin, x);
    view(from, kPoints), accessor(5126, n, "VEC4", "");
    from = bin.size();
    for (uint32_t i : s.idx)
        push<uint16_t>(bin, uint16_t(i));
    view(from, ",\"target\":34963"), accessor(5123, s.idx.size(), "SCALAR", "");
    from = bin.size();
    for (const Joint& j : bones.joints) {
        const V3 p = gltf_axes(j.at);
        for (float x : {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, -p[0], -p[1], -p[2], 1.f})
            push<float>(bin, x);
    }
    view(from, ""), accessor(5126, bones.joints.size(), "MAT4", "");
    from = bin.size();
    bin.insert(bin.end(), s.png.begin(), s.png.end());
    view(from, "");

    // node 0 is the mesh, the joints follow
    std::string nodes = "{\"name\":" + quoted(s.name) + ",\"mesh\":0,\"skin\":0}", joints;
    for (size_t j = 0; j < bones.joints.size(); ++j) {
        const Joint& b = bones.joints[j];
        const V3 at = b.up < 0 ? b.at : sub(b.at, bones.joints[size_t(b.up)].at);
        std::string below;
        for (size_t c = 0; c < bones.joints.size(); ++c)
            if (bones.joints[c].up == int(j))
                below += (below.empty() ? "" : ",") + std::to_string(c + 1);
        nodes += ",{\"name\":" + quoted(b.name) + ",\"translation\":" + triple(gltf_axes(at)) + (below.empty() ? "" : ",\"children\":[" + below + "]") + "}";
        joints += (j ? "," : "") + std::to_string(j + 1);
    }
    std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Modmee\"" + (s.credit.empty() ? "" : ",\"copyright\":" + quoted(s.credit)) +
                       ",\"extras\":{\"modmee\":{\"version\":1,\"what\":" + quoted(s.what) + ",\"body\":\"" + lib::lead_key(s.sex) + "\"}}},\"scene\":0,\"scenes\":[{\"nodes\":[0,1]}]"
                       ",\"nodes\":[" + nodes + "],\"meshes\":[{\"name\":" + quoted(s.name) +
                       ",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2,\"JOINTS_0\":3,\"WEIGHTS_0\":4},\"indices\":5,\"material\":0}]}]"
                       ",\"skins\":[{\"joints\":[" + joints + "],\"skeleton\":1,\"inverseBindMatrices\":6}]"
                       ",\"materials\":[{\"name\":" + quoted(s.name) + ",\"doubleSided\":true,\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0},\"metallicFactor\":0,\"roughnessFactor\":0.8}}]"
                       ",\"textures\":[{\"source\":0,\"sampler\":0}],\"samplers\":[{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":33071,\"wrapT\":33071}]"
                       ",\"images\":[{\"name\":\"colours\",\"mimeType\":\"image/png\",\"bufferView\":" + std::to_string(count - 1) + "}]"
                       ",\"accessors\":[" + accessors + "],\"bufferViews\":[" + views + "],\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]}";
    while (json.size() % 4)
        json += ' ';
    std::vector<uint8_t> out{'g', 'l', 'T', 'F'};
    push<uint32_t>(out, 2);
    push<uint32_t>(out, uint32_t(12 + 8 + json.size() + 8 + bin.size()));
    push<uint32_t>(out, uint32_t(json.size()));
    push<uint32_t>(out, 0x4E4F534Au);
    out.insert(out.end(), json.begin(), json.end());
    push<uint32_t>(out, uint32_t(bin.size()));
    push<uint32_t>(out, 0x004E4942u);
    out.insert(out.end(), bin.begin(), bin.end());
    return out;
}

// ---------------------------------------------------------------- what Modmee has
// A garment of the library. Modmee keeps up to eight colours for it, no picture: each colour is a field of a small one.
inline Shape garment(const fs::path& plugins, int sex, const std::string& id)
{
    if (!lib::valid_id(id) || (sex != 1 && sex != 2))
        fail("not a saved garment");
    const lib::Entry e = lib::check(lib::lead_dir(plugins, sex) / id);
    if (!e.ok)
        fail("this garment cannot be exported: " + e.problem);
    const Fitted f = mgf_read(read_file(e.dir / "fit.mgf", kPiece, "fitted garment"));
    Shape s;
    s.name = e.label, s.credit = e.credit, s.what = kind_key(e.kind), s.sex = f.sex;
    constexpr uint32_t side = 128, across = 4, down = 2;
    std::vector<uint8_t> rgba(size_t(side) * side * 4, 255);
    for (uint32_t y = 0; y < side; ++y)
        for (uint32_t x = 0; x < side; ++x) {
            const size_t r = std::min<size_t>(y / (side / down) * across + x / (side / across), f.colours.size() - 1);
            for (size_t k = 0; k < 3; ++k)
                rgba[(size_t(y) * side + x) * 4 + k] = f.colours[r][k];
        }
    s.png = image::png_write(side, side, rgba.data());
    // A triangle has one colour: a point on the border of two is there twice.
    std::map<std::pair<uint32_t, uint8_t>, uint32_t> made;
    for (size_t t = 0; t + 2 < f.idx.size(); t += 3) {
        const uint8_t a = f.region[f.idx[t]], b = f.region[f.idx[t + 1]], c = f.region[f.idx[t + 2]], r = b == c ? b : a;
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t v = f.idx[t + k];
            const auto [it, fresh] = made.try_emplace({v, r}, uint32_t(s.pos.size()));
            if (fresh) {
                s.pos.push_back(f.pos[v]), s.nrm.push_back(f.nrm[v]), s.joint.push_back(f.joint[v]), s.weight.push_back(f.weight[v]);
                s.uv.push_back({(float(r % across) + .5f) / across, (float(r / across) + .5f) / down});
            }
            s.idx.push_back(it->second);
        }
    }
    return s;
}
// An imported character: its full-detail file, unchanged since the import, and its picture.
inline Shape character(const fs::path& plugins, int n)
{
    if (n < 0 || n > 63)
        fail("not an imported character");
    const fs::path slot = plugins / "modmee_characters" / std::to_string(n);
    std::error_code ec;
    if (is_link(slot) || !fs::is_directory(slot, ec) || fs::exists(slot / "remove-pending.txt", ec))
        fail("this character is not there any more");
    fs::path file;
    int seen = 0;
    for (auto kit = fs::directory_iterator(slot / "kits", ec); !ec && kit != fs::directory_iterator() && seen < 200; kit.increment(ec)) {
        std::error_code e2;
        for (auto it = fs::directory_iterator(kit->path(), e2); !e2 && it != fs::directory_iterator() && ++seen < 200; it.increment(e2))
            if (u8(it->path().filename()).ends_with("_whole+hi.zdd")) {
                if (!file.empty())
                    fail("this character has more than one body file");
                file = it->path();
            }
    }
    if (file.empty())
        fail("this character's body file is missing");
    const auto data = read_file(file, kPiece, "character's body file");
    const std::string list = read_text(file.parent_path() / "manifest.txt", 1 << 20), stem = u8(file.stem());
    if (json::parse(list.data(), list.size())[stem]["sha256"].str() != sha256_hex(data))
        fail("this character's body file was changed since the import");
    Shape s;
    s.what = "character", s.sex = 2;  // (imported characters stand on Lucia's joints, whoever plays them)
    try {
        const size_t sys = Bytes(data).u32(8) & 0x7ffffff0;
        const zdd::Drawable d({data.begin() + 16, data.end()}, sys, stem);
        const auto g = d.geometry(0);
        const body::Body b = body::from_pieces(2, {{&d, 0}});
        if (d.geos.size() != 1 || g.uv0.size() != b.pos.size())
            fail("its body file has an unknown layout");
        s.pos = b.pos, s.nrm = b.nrm, s.uv = g.uv0;
        s.joint.resize(b.pos.size()), s.weight.resize(b.pos.size());
        for (size_t v = 0; v < b.pos.size(); ++v)
            std::copy(b.joint[v].begin(), b.joint[v].end(), s.joint[v].begin()), std::copy(b.weight[v].begin(), b.weight[v].end(), s.weight[v].begin());
        for (const auto& t : b.tris)
            s.idx.insert(s.idx.end(), t.begin(), t.end());
    } catch (const Error& e) {
        fail(std::string("this character's body file cannot be read: ") + e.what());
    }
    s.png = read_file(slot / "diffuse.png", kPicture, "character's picture");
    const Bytes p(s.png);
    auto big = [&](size_t at) { return uint32_t(p.u8(at)) << 24 | uint32_t(p.u8(at + 1)) << 16 | uint32_t(p.u8(at + 2)) << 8 | p.u8(at + 3); };
    if (s.png.size() < 33 || memcmp(p.p, "\x89PNG\r\n\x1a\n", 8) || !big(16) || big(16) > 4096 || !big(20) || big(20) > 4096)
        fail("this character's picture is damaged");
    s.name = trim(read_text(slot / "custom.txt", 4096));
    if (fs::is_regular_file(slot / "CREDIT.txt", ec))
        s.credit = trim(read_text(slot / "CREDIT.txt", 1 << 16)).substr(0, 4000);
    return s;
}

// ---------------------------------------------------------------- where it goes
// Why nothing is written into this folder; "" when it may. keep_out: folders of the game and of other mods.
inline std::string folder_problem(const fs::path& to, const std::vector<fs::path>& keep_out)
{
    std::error_code ec;
    if (to.empty() || !to.is_absolute() || to.lexically_normal() == to.root_path())
        return "Choose a folder on one of your drives.";
#ifdef _WIN32
    if (const std::wstring r = to.root_name().native(); r.size() != 2 || r[1] != L':')
        return "Choose a folder on one of your drives.";
#endif
    if (!fs::is_directory(to, ec))
        return "This folder is not there.";
    if (is_link(to))
        return "This folder is a link to another one. Choose the real one.";
    for (const auto& k : keep_out)
        if (!k.empty() && (fs::equivalent(k, to, ec) || inside(k, to)))
            return "This folder belongs to the game or to another mod. Modmee writes nothing there.";
    return {};
}
// F5 and the file's name are written in plain letters: does this name have any?
inline bool has_letters(const std::string& name)
{
    return std::any_of(name.begin(), name.end(), [](char c) { return c > 32 && c < 127 && c != '_' && c != '|'; });
}
// A name every Windows program can open.
inline std::string file_name(const std::string& label)
{
    if (!has_letters(label))
        return "Modmee export";
    std::string s;
    for (char c : label_text(label, 60))
        if (c = std::strchr("<>:\"/\\|?*", c) ? ' ' : c; c != ' ' || (!s.empty() && s.back() != ' '))
            s += c;
    while (!s.empty() && (s.back() == '.' || s.back() == ' '))
        s.pop_back();
    const std::string first = lower(trim(s.substr(0, s.find('.'))));
    const bool device = first == "con" || first == "prn" || first == "aux" || first == "nul" || first == "conin$" || first == "conout$" ||
                        (first.size() == 4 && (first.rfind("com", 0) == 0 || first.rfind("lpt", 0) == 0) && first[3] >= '0' && first[3] <= '9');
    return s.empty() ? "Modmee export" : device ? "Modmee " + s : s;
}
// Writes the file under a name that is free and returns it.
inline fs::path write(const Shape& s, const fs::path& to)
{
    const auto made = glb(s);
    const std::string name = file_name(s.name);
    for (int i = 1; i < 1000; ++i) {
        const fs::path p = to / from_u8(name + (i > 1 ? " " + std::to_string(i) : "") + ".glb");
        std::error_code ec;
        if (fs::exists(fs::symlink_status(p, ec)))
            continue;
        write_file_atomic(p, made);
        return p;
    }
    fail("there are too many files of this name in the folder");
}

// The imported characters: number and name.
inline std::vector<std::pair<int, std::string>> characters(const fs::path& plugins)
{
    std::vector<std::pair<int, std::string>> out;
    std::error_code ec;
    for (int i = 0; i < 8; ++i) {
        const fs::path slot = plugins / "modmee_characters" / std::to_string(i);
        if (!fs::is_regular_file(slot / "custom.txt", ec) || fs::exists(slot / "remove-pending.txt", ec) || !fs::is_directory(slot / "kits", ec))
            continue;
        try {
            const std::string name = read_text(slot / "custom.txt", 4096);
            out.push_back({i, has_letters(name) ? label_text(name, 60) : "Character " + std::to_string(i + 1)});
        } catch (const Error&) {
        }
    }
    return out;
}
}  // namespace mgs::exporting

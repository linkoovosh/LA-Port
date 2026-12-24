// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee Garment Studio: the steps the hidden converter runs for F5 (inspect, fit, save, build, reference).
// Inputs and outputs are files in one job folder; the picked garment is read in place and checked by its SHA-256.
#pragma once
#include "gs_atlas.hpp"
#include "gs_cover.hpp"
#include "gs_finished.hpp"
#include "gs_library.hpp"
#include "gs_preview.hpp"
#include "gs_size.hpp"

namespace mgs::pipe {

constexpr const char* INSPECT_TITLE = "Modmee garment inspect 1";
constexpr const char* FIT_TITLE = "Modmee garment fit 1";
constexpr size_t TRIANGLE_BUDGET = 40000;

inline std::string file_sha256(const fs::path& p, uint64_t& size)
{
    const auto d = read_file(p, src::MODEL_LIMIT, "model file");
    size = d.size();
    return sha256_hex(d);
}

// a mannequin or body part, by its name or material (a whole figure that is not the garment)
inline bool mannequin_name(const std::string& n)
{
    const std::string s = lower(n);
    static const char* const words_[] = {"mannequin", "manikin", "body", "skin", "avatar", "figure", "human", "dummy", "nude", "naked", "head", "eye",
                                         "teeth", "tongue", "lash", "brow", "hair", "nail", "base_mesh", "basemesh", "genesis", "model_body"};
    for (const char* w : words_)
        if (s.find(w) != std::string::npos)
            return true;
    return false;
}
inline bool mannequin_part(const src::Part& p, const Box& all)
{
    if (mannequin_name(p.name) || mannequin_name(p.material))
        return true;
    // a closed shape as tall as the whole file, beside other meshes: a body under the clothes
    const Box b = box_of(p.pos.begin(), p.pos.end());
    if (b.size()[1] < 0.85f * all.size()[1])  // (glTF: y up)
        return false;
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    for (size_t t = 0; t + 2 < p.idx.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            uint32_t a = p.idx[t + size_t(k)], c = p.idx[t + size_t((k + 1) % 3)];
            ++edges[{std::min(a, c), std::max(a, c)}];
        }
    size_t open = 0;
    for (const auto& e : edges)
        open += e.second == 1;
    return open * 50 < edges.size();
}
inline std::array<uint8_t, 3> part_colour(const src::Source& s, size_t pi)
{
    const auto& p = s.parts[pi];
    Work w;
    w.pos = p.pos, w.idx = p.idx, w.uv = p.uv, w.tint = p.tint, w.any_uv = !p.uv.empty();
    w.part.assign(p.pos.size(), 0);
    colour::Input in;
    in.pictures = &s.pictures;
    in.picture_of_part = {p.picture};
    in.colour_of_part = {p.colour};
    double sum[3] = {0, 0, 0};
    size_t n = 0;
    const size_t step = std::max<size_t>(1, w.triangles() / 500);
    for (size_t t = 0; t < w.triangles(); t += step) {
        const auto c = colour::colour_of(w, in, t);
        for (int k = 0; k < 3; ++k)
            sum[k] += c[size_t(k)];
        ++n;
    }
    if (!n)
        return p.colour;
    return {uint8_t(sum[0] / n + 0.5), uint8_t(sum[1] / n + 0.5), uint8_t(sum[2] / n + 0.5)};
}

// GUESS: the kind from the names first (AutoFit's classify patterns), else from where it sits on a mannequin in the file,
// else from its proportions
inline Kind suggest(const src::Source& s, const std::vector<char>& man)
{
    std::string names;
    for (size_t i = 0; i < s.parts.size(); ++i)
        if (!man[i])
            names += lower(s.parts[i].name + " " + s.parts[i].material + " ");
    struct P {
        Kind k;
        std::vector<const char*> w;
    };
    for (const auto& p : {P{Kind::Bag, {"backpack", "rucksack", "daypack", "bag"}}, P{Kind::Glasses, {"glasses", "sunglass", "eyewear", "spectacle"}},
                          P{Kind::Hat, {"hat", "beanie", "helmet", "cap"}}, P{Kind::Shoes, {"shoe", "boot", "sneaker", "slipper", "sandal", "heel"}},
                          P{Kind::Bottom, {"pants", "trouser", "shorts", "jean", "skirt", "legging"}}, P{Kind::Full, {"dress", "tunic", "gown", "jumpsuit", "overall"}},
                          P{Kind::Vest, {"vest", "gilet"}}, P{Kind::Top, {"top", "shirt", "jacket", "hoodie", "sweater", "tank", "camisole", "halter", "blouse", "coat"}}})
        for (const char* w : p.w)
            if (names.find(w) != std::string::npos)
                return p.k;
    Box g, m;
    for (size_t i = 0; i < s.parts.size(); ++i)
        for (const auto& v : s.parts[i].pos)
            (man[i] ? m : g).add(v);
    if (g.empty())
        return Kind::Top;
    if (!m.empty() && m.size()[1] > 0) {
        const float h = m.size()[1], bot = (g.lo[1] - m.lo[1]) / h, top = (g.hi[1] - m.lo[1]) / h;
        if (top < 0.25f)
            return Kind::Shoes;
        if (bot > 0.80f)
            return g.size()[1] < 0.35f * g.size()[0] ? Kind::Glasses : Kind::Hat;
        if (top > 0.70f)
            return bot < 0.35f ? Kind::Full : Kind::Top;
        if (top > 0.40f)
            return Kind::Bottom;
    }
    const V3 sz = g.size();  // glTF: x width, y height, z depth
    if (sz[1] < 0.45f * sz[0] && sz[2] > 0.6f * sz[0])
        return Kind::Hat;
    if (sz[1] > 1.45f * sz[0])
        return Kind::Bottom;
    return Kind::Top;
}

inline std::string inspect(const fs::path& source, const Job& job, src::Source* preview=nullptr)
{
    job.step(1, "reading " + label_text(u8(source.filename()), 60));
    uint64_t size = 0;
    const std::string sha = file_sha256(source, size);
    src::Source s = src::read(source, job);
    job.step(70, "looking at the meshes");
    Box all;
    for (const auto& p : s.parts)
        for (const auto& v : p.pos)
            all.add(v);
    std::vector<char> man(s.parts.size(), 0);
    size_t garments = 0;
    for (size_t i = 0; i < s.parts.size(); ++i)
        garments += !(man[i] = s.parts.size() > 1 && mannequin_part(s.parts[i], all));
    if (!garments)
        std::fill(man.begin(), man.end(), 0);  // every mesh looked like a body: let the player choose
    std::set<body::Key> joints;
    std::vector<std::string> bones;
    for (const auto& b : s.bones)
        bones.push_back(b.name);
    for (const auto& j : fit::joints_of(bones))
        if (j)
            joints.insert(*j);
    const bool trunk = fit::trunk_of([&] {
                           body::Joints j;
                           for (const auto& k : joints)
                               j[k] = {0, 0, float(k.first)};
                           return j;
                       }())
                           .has_value();
    std::string out = std::string(INSPECT_TITLE) + "\n";
    if(!s.credit.empty())out+="credit "+s.credit+"\n";
    out += "source_sha256 " + sha + "\nsource_size " + std::to_string(size) + "\nformat " + s.format + "\n";
    out += "kind " + std::string(kind_key(suggest(s, man))) + "\n";
    out += "bones " + std::to_string(s.bones.size()) + " " + std::to_string(joints.size()) + " " + (trunk ? "posable" : "boxed") + "\n";
    size_t textured = 0;
    for (size_t i = 0; i < s.parts.size(); ++i) {
        const auto& p = s.parts[i];
        const auto c = part_colour(s, i);
        textured += p.picture >= 0;
        out += "part " + std::to_string(i) + " " + std::to_string(p.triangles()) + " " + rgb_hex(uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2]) + " " +
               (p.picture >= 0 ? "1" : "0") + " " + (p.skinned() ? "1" : "0") + " " + (man[i] ? "1" : "0") + " " +
               label_text(p.name.empty() ? "mesh " + std::to_string(i) : p.name, 40) + "\n";
    }
    for (const auto& n : s.notes)
        out += "note " + label_text(n, 160) + "\n";
    if (!s.bones.empty() && !trunk)
        out += "note its bones are not recognised: it is fitted by its size\n";
    if (!textured)
        out += "note no readable texture: the material colours are used\n";
    out += "end\n";
    if(preview)*preview=std::move(s);
    return out;
}

struct Inspected {
    std::string sha256, format, credit;
    uint64_t size = 0;
    Kind kind = Kind::Top;
    int bones = 0, known = 0;
    bool posable = false;
    struct Part {
        int index = 0, triangles = 0;
        uint32_t rgb = 0;
        bool picture = false, skinned = false, mannequin = false;
        std::string name;
    };
    std::vector<Part> parts;
    std::vector<std::string> notes;
};
inline Inspected parse_inspect(const std::string& t)
{
    Inspected r;
    const auto lines = split(t, '\n');
    if (lines.empty() || trim(lines[0]) != INSPECT_TITLE)
        fail("the converter's answer is not readable");
    bool end = false;
    for (size_t i = 1; i < lines.size(); ++i) {
        const std::string l = trim(lines[i]);
        const auto w = words(l);
        if (w.empty())
            continue;
        if (w[0] == "end") {
            end = true;
            break;
        }
        if (w[0] == "source_sha256" && w.size() == 2)
            r.sha256 = w[1];
        else if (w[0] == "source_size" && w.size() == 2)
            r.size = strtoull(w[1].c_str(), nullptr, 10);
        else if (w[0] == "format" && w.size() == 2)
            r.format = w[1];
        else if (w[0] == "kind" && w.size() == 2)
            kind_from_key(w[1], r.kind);
        else if (w[0] == "bones" && w.size() == 4)
            r.bones = atoi(w[1].c_str()), r.known = atoi(w[2].c_str()), r.posable = w[3] == "posable";
        else if (w[0] == "part" && w.size() >= 7) {
            Inspected::Part p;
            p.index = atoi(w[1].c_str()), p.triangles = atoi(w[2].c_str());
            uint64_t rgb = 0;
            parse_hex(w[3], rgb);
            p.rgb = uint32_t(rgb);
            p.picture = w[4] == "1", p.skinned = w[5] == "1", p.mannequin = w[6] == "1";
            for (size_t k = 7; k < w.size(); ++k)
                p.name += (k > 7 ? " " : "") + w[k];
            if (p.name.empty())
                p.name = "mesh " + w[1];
            if (p.index >= 0 && size_t(p.index) == r.parts.size() && r.parts.size() < src::MAX_PARTS)
                r.parts.push_back(p);
        } else if (w[0]=="credit" && l.size()<=1110) r.credit=trim(l.substr(7));
        else if (w[0] == "note")
            r.notes.push_back(trim(l.substr(4)));
    }
    if (!end || r.sha256.size() != 64 || r.parts.empty())
        fail("the converter's answer is incomplete");
    return r;
}

// ---------------------------------------------------------------- fit
struct FitOut {
    Fitted f;
    std::string summary;
    std::vector<uint8_t> picture;  // the garment's own picture as the game stores one, without the player's colours (empty: none)
};
inline body::Body body_for(const fs::path& plugins, const fs::path& extra, int sex, std::vector<std::string>& notes, std::vector<uint32_t>* palette = nullptr)
{
    const ref::Set refs = ref::load(plugins, extra, sex);
    if (refs.has_body()) {
        std::vector<zdd::Drawable> d;
        const auto names = ref::body_names(sex);
        for (int i = 0; i < 3; ++i)
            d.emplace_back(refs.body[i]->data, refs.body[i]->virt, names[size_t(i)]);
        std::vector<body::Piece> pc{{&d[0], 0}, {&d[1], 1}, {&d[2], 2}};
        auto b = body::from_pieces(sex, pc);
        if (palette)
            *palette = b.palette;
        notes.push_back("fitted to the game's own body of " + std::string(lead_name(sex)));
        return b;
    }
    notes.push_back("fitted to Modmee's approximate body (the game's body files are not set up)");
    auto b = body::mannequin(sex);
    if (palette)
        *palette = b.palette;
    return b;
}

// as_0420: place it the way 0.42.0 did (modmee.ini garment_fit=0, and the way out when the new one fails): sleeves are only
// lowered, never laid onto the arms, and skin that shows through is left alone. Its colours are the same in both.
// muscles: see body::Body::muscles. Where the points of the garment lie does not depend on it.
inline FitOut fit(const Plan& plan, const fs::path& plugins, const Job& job, bool as_0420 = false, bool muscles = true)
{
    FitOut out;
    std::vector<std::string> notes;
    job.step(1, "checking " + label_text(u8(plan.source.filename()), 60));
    uint64_t size = 0;
    if (file_sha256(plan.source, size) != plan.source_sha256 || size != plan.source_size)
        fail("the garment file changed since it was chosen: choose it again");
    const src::Source s = src::read(plan.source, job);
    for (int p : plan.parts)
        if (size_t(p) >= s.parts.size())
            fail("a chosen mesh is not in the file any more: choose the file again");
    job.step(20, "reading the body");
    body::Body b = body_for(plugins, plan.reference, plan.sex, notes);
    b.as_0420 = as_0420, b.muscles = muscles && !as_0420;
    const size_t influences = b.muscles ? body::INFLUENCES : 4;
    body::Grid grid;
    grid.build(b);
    // the working mesh in the clothing space, still in the file's units
    Work w;
    w.weld_0420 = as_0420;
    colour::Input in;
    in.pictures = &s.pictures;
    bool tinted = false;
    for (int p : plan.parts)  // (a mesh without a layout shows its colour; the others keep their pictures)
        w.any_uv |= !s.parts[size_t(p)].uv.empty(), tinted |= !s.parts[size_t(p)].tint.empty();
    for (int pi : plan.parts) {
        const auto& p = s.parts[size_t(pi)];
        const uint32_t first = uint32_t(w.pos.size());
        const uint16_t part = uint16_t(in.picture_of_part.size());
        in.picture_of_part.push_back(p.uv.empty() ? -1 : p.picture);
        in.colour_of_part.push_back(p.colour);
        for (size_t v = 0; v < p.pos.size(); ++v) {
            w.pos.push_back(fit::to_clothing(p.pos[v]));
            w.nrm.push_back(fit::to_clothing(p.nrm[v]));
            w.uv.push_back(p.uv.empty() ? V2{0, 0} : p.uv[v]);
            w.part.push_back(part);
            if (tinted)
                w.tint.push_back(p.tint.empty() ? std::array<uint8_t, 3>{255, 255, 255} : p.tint[v]);
            if (p.skinned())
                w.sj.push_back(p.joints[v]), w.sw.push_back(p.weights[v]);
            else
                w.sj.push_back({}), w.sw.push_back({});
            w.skinned |= p.skinned();
        }
        for (uint32_t i : p.idx)
            w.idx.push_back(first + i);
    }
    if (w.idx.empty())
        fail("no mesh is chosen");
    if (!w.skinned)
        w.sj.clear(), w.sw.clear();
    job.step(30, "reading the colours");
    colour::refine(w, in, job);
    colour::sample(w, in);
    std::string painted;
    {
        job.step(36, "painting its picture");
        in.large = &s.large;
        const std::string plain = "the game shows it in one plain colour, its picture could not be made: ";
        try {
            Work with = w;
            const auto im = atlas::bake(with, in, job, painted);
            if (im.empty())
                notes.push_back(plain + painted);
            else {
                out.picture = pool::write(bc1::levels(im, job), job).bytes;
                w = std::move(with);
            }
        } catch (const Cancelled&) {
            throw;
        } catch (const std::exception& e) {
            notes.push_back(plain + reason(e));
        }
    }
    job.step(45, plan.finished ? "checking where it sits" : "fitting to the body");
    fit::Placement pl;
    bool worn = false;  // a hat or glasses that sit on the head already
    if (plan.finished) {
        const auto at = finished::place(w, s, b, grid, plan.kind);
        for (auto& p : w.pos)
            p[2] += at.lift;
        notes.push_back("already finished: its shape is kept as it is");
    } else {
        pl = fit::pose(w, s, b);
        if (!pl.posed) {
            if (!as_0420 && size::stand_up(w, plan.kind))
                pl.notes.push_back("set upright: it lies on its back in the file");
            auto shoes = as_0420 ? std::nullopt : size::take_shoes(w, plan.kind);
            const auto boxed = fit::by_box(w, plan.kind, b);
            pl.notes.insert(pl.notes.end(), boxed.notes.begin(), boxed.notes.end());
            pl.resized = boxed.resized;
            if (as_0420) {
                if (plan.kind == Kind::Top || plan.kind == Kind::Full || plan.kind == Kind::Vest)
                    for (int side : {1, 2})
                        if (const std::string said = fit::lower_sleeve(w, b, side); !said.empty())
                            pl.notes.push_back(said);
                fit::limbs_by_place(w, plan.kind, b);
            } else {
                if (plan.kind == Kind::Bottom)
                    if (const float k = size::waistband(w, b, boxed.resized); k != 1)
                        pl.notes.push_back("sized by its waist (" + fmt("%+.0f", double(k * 100 - 100)) + "%)");
                if (plan.kind == Kind::Shoes)
                    if (const std::string said = size::shoes(w, b); !said.empty())
                        pl.notes.push_back(said);
                fit::on_limbs(w, plan.kind, b, job, pl);
                if (shoes) {  // (as if they came in a file of their own)
                    fit::by_box(*shoes, Kind::Shoes, b);
                    const std::string said = size::shoes(*shoes, b);
                    pl.notes.push_back("the shoes in the file go on the feet" + (said.empty() ? said : ": " + said));
                    fit::limbs_by_place(*shoes, Kind::Shoes, b);
                    size::join(w, *shoes);
                }
            }
        } else if (mgs::rigid(plan.kind))
            fit::limbs_by_place(w, plan.kind, b);
        if (!as_0420 && mgs::rigid(plan.kind)) {
            std::string names = lower(plan.label);
            for (const auto& p : s.parts)
                names += " " + lower(p.name);
            const bool helmet = names.find("helmet") != std::string::npos || names.find("mask") != std::string::npos;
            const auto seat = plan.kind == Kind::Hat ? size::hat(w, b, pl.resized, helmet) : size::glasses(w, b, pl.resized);
            worn = seat.on;
            if (seat.on && std::fabs(seat.grown - 1) > 0.005f)
                pl.notes.push_back("sized by the head (" + fmt("%+.0f", double(seat.grown * 100 - 100)) + "%)");
        }
    }
    // a place that is no number would break every step below (the caller then takes the way of 0.42.0)
    auto placed = [&] {
        if (!std::all_of(w.pos.begin(), w.pos.end(), finite))
            fail("no place on the body was found for it");
    };
    placed();
    notes.insert(notes.end(), pl.notes.begin(), pl.notes.end());
    out.f.centre = box_of(w.pos.begin(), w.pos.end()).centre();
    fit::adjust(w.pos, w.nrm, plan.adjust);
    job.step(55, "gathering the colours");
    const auto paint = colour::paint(w, size_t(plan.colours), job);
    weld(w);
    job.step(65, plan.finished ? "measuring the distance to the body" : "keeping clear of the body");
    std::vector<char> under;
    if (!plan.finished && !as_0420) {
        const auto lifted = cover::over_skin(w, b, plan.kind, job);
        if (lifted.bare)
            notes.push_back("lifted over the skin where it showed through (up to " + fmt("%.0f", double(lifted.most * 1000)) + " mm)" +
                            (lifted.left ? ", " + std::to_string(lifted.left) + " places still open" : ""));
        const float aside = cover::off_head(w, b, plan.kind);
        if (aside > 0.004f)
            notes.push_back("cloth beside the head moved out by up to " + fmt("%.0f", double(aside * 1000)) + " mm");
        under = cover::covered(w, grid);
    }
    const auto clear = plan.finished ? finished::clearance(w, grid) : fit::push_out(w, grid, plan.kind, job, under, worn);
    placed();
    if (!plan.finished)
        normals(w);
    job.step(78, "binding to the body's joints");
    fit::Skin skin;
    if (plan.finished) {
        std::vector<uint32_t> open;
        skin = finished::own_skin(w, s, b, open);
        pl.posed = open.empty();
        if (!open.empty()) {
            const auto body_skin = fit::weigh(w, b, grid, plan.kind, job, influences);
            for (uint32_t v : open)
                skin.joint[v] = body_skin.joint[v], skin.weight[v] = body_skin.weight[v];
        }
        notes.push_back(open.empty() ? "it moves by its own weights" : open.size() == w.pos.size() ? "it moves by the body's weights (no bones with the game's names)"
                                     : std::to_string(open.size()) + " points without a game bone move by the body's weights");
    } else
        skin = fit::weigh(w, b, grid, plan.kind, job, influences);
    if (w.triangles() > TRIANGLE_BUDGET) {
        job.step(88, "making it lighter");
        const size_t before = w.triangles();
        fit::lighten(w, skin, TRIANGLE_BUDGET, job, influences);
        normals(w);
        notes.push_back("made lighter: " + std::to_string(before) + " -> " + std::to_string(w.triangles()) + " triangles");
    }
    if (w.pos.size() > MGF_MAX_VERTICES) {
        fit::same_points(w, skin, true);
        if (w.pos.size() > MGF_MAX_VERTICES && !out.picture.empty()) {  // (the borders of the picture made them)
            fit::same_points(w, skin, false);
            out.picture.clear();
            notes.push_back("the game shows it in one plain colour, its picture could not be made: too many points");
        }
    }
    if (w.pos.size() > MGF_MAX_VERTICES || w.triangles() > MGF_MAX_TRIANGLES)
        fail("the garment is too large for one piece: choose fewer meshes");
    // the result
    Fitted& f = out.f;
    f.sex = plan.sex, f.kind = plan.kind, f.posed = pl.posed, f.real_body = b.real, f.adjust = plan.adjust;
    f.pos = w.pos, f.nrm = w.nrm, f.uv = w.uv, f.region = w.region, f.weld = w.weld, f.idx = w.idx;
    f.joint = skin.joint, f.weight = skin.weight, f.every_joint = b.muscles;
    f.auto_colours = paint.colours, f.region_area = paint.area;
    f.colours = paint.colours;
    for (size_t r = 0; r < f.colours.size(); ++r)
        if (plan.region_rgb[r] >= 0)
            f.colours[r] = {uint8_t(plan.region_rgb[r] >> 16), uint8_t(plan.region_rgb[r] >> 8), uint8_t(plan.region_rgb[r])};
    // a light body for the preview: every third ring is enough for a silhouette
    {
        Work bw;
        bw.weld_0420 = as_0420;
        bw.pos = b.pos;
        bw.nrm = b.nrm;
        for (const auto& t : b.tris)
            bw.idx.insert(bw.idx.end(), {t[0], t[1], t[2]});
        bw.part.assign(bw.pos.size(), 0);
        bw.region.assign(bw.pos.size(), 0);
        weld(bw);
        fit::Skin none;
        none.joint.assign(bw.pos.size(), {});
        none.weight.assign(bw.pos.size(), {});
        if (bw.triangles() > 8000)
            fit::lighten(bw, none, 8000, job);
        f.body_pos = bw.pos;
        f.body_idx = bw.idx;
    }
    // the summary
    std::string t = std::string(FIT_TITLE) + "\n";
    t += "plan_sha256 " + sha256_hex(plan.text()) + "\nshape_key " + plan.shape_key() + "\nsource_sha256 " + plan.source_sha256 + "\n";
    t += std::string("body ") + (b.real ? "reference" : "mannequin") + "\nsex " + std::to_string(plan.sex) + "\nkind " + kind_key(plan.kind) + "\n";
    t += std::string("posed ") + (pl.posed ? "1" : "0") + "\n";
    t += "vertices " + std::to_string(f.pos.size()) + "\ntriangles " + std::to_string(f.triangles()) + "\nregions " + std::to_string(f.colours.size()) + "\n";
    for (size_t r = 0; r < f.colours.size(); ++r) {
        const auto& a = f.auto_colours[r];
        const auto& c = f.colours[r];
        t += "region " + std::to_string(r) + " " + rgb_hex(uint32_t(a[0]) << 16 | uint32_t(a[1]) << 8 | a[2]) + " " +
             rgb_hex(uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2]) + " " + fmt("%.4f", double(f.region_area[r])) + "\n";
    }
    t += "clearance " + std::to_string(clear.pushed) + " " + std::to_string(clear.inside_after) + " " + fmt("%.1f", double(clear.min_gap * 1000)) + " " +
         fmt("%.1f", double(clear.max_push * 1000)) + "\n";
    if (!out.picture.empty())
        t += "picture " + sha256_hex(out.picture) + " " + std::to_string(out.picture.size()) + " " + label_text(painted, 160) + "\n";
    if (clear.inside_after)
        notes.push_back(std::to_string(clear.inside_after) + " points stay inside the body: adjust the fit");
    if (clear.max_push > 0.06f)
        notes.push_back("pushed out up to " + fmt("%.0f", double(clear.max_push * 1000)) + " mm: try Size or Position");
    for (const auto& n : notes)
        t += "note " + label_text(n, 160) + "\n";
    for (const auto& n : s.notes)
        t += "note " + label_text(n, 160) + "\n";
    out.summary = t;  // (the fit.mgf hash line and "end" are added when it is written)
    return out;
}

// write the fit's files into a job folder; returns the fit.mgf SHA-256
inline std::string write_fit(const FitOut& r, const fs::path& job_dir)
{
    const auto mgf = mgf_write(r.f);
    write_file_atomic(job_dir / "fit.mgf", mgf);
    if (r.picture.empty()) {
        std::error_code ec;
        fs::remove(job_dir / picnote::PICTURE_NAME, ec);  // (the one of an earlier fit in this folder)
    } else
        write_file_atomic(job_dir / picnote::PICTURE_NAME, r.picture);
    const std::string sha = sha256_hex(mgf);
    write_text_atomic(job_dir / "fit.txt", r.summary + "mgf_sha256 " + sha + "\nend\n");
    preview::Image im;
    preview::render(r.f, r.f.pos, preview::View{}, im, 320, 400);
    write_file_atomic(job_dir / "preview.png", preview::to_png(im));
    return sha;
}

// a kit name from the fit: short, stable for the same fit
inline std::string kit_name(const std::string& fit_sha) { return "gs" + fit_sha.substr(0, 8); }

// The kits for a fitted garment, if the reference files are there; else nullopt and why.
// `from`: the folder with the garment's own picture beside the fit. With one there are two kits: the one that shows the
// picture, and the plain one of 0.42.0, which the game's side falls back to. A picture that cannot be used never fails the
// save: the plain kit is made and `why_plain` says what was wrong.
struct Kits {
    kit::Result plain;
    std::optional<kit::Result> picture;
};
inline std::optional<Kits> build_kits(const Fitted& f, const std::string& fit_sha, const Plan& plan, const fs::path& plugins, const fs::path& from,
                                      const fs::path& dest, const Job& job, std::string& why, std::string& why_plain)
{
    const ref::Set refs = ref::load(plugins, plan.reference, plan.sex);
    if (!refs.has_carrier()) {
        why = "the game reference files are not set up (Clothes > Custom clothing > Game files)";
        for (const auto& n : refs.notes)
            why += "; " + n;
        return std::nullopt;
    }
    std::vector<std::string> notes;
    std::vector<uint32_t> palette;
    (void)body_for(plugins, plan.reference, plan.sex, notes, &palette);
    const std::string label = plan.label.empty() ? "Garment" : plan.label;
    auto half = [&](int from_pct) {  // (two kits: one bar)
        Job j = job;
        if (job.progress)
            j.progress = [&job, from_pct](int pct, const std::string& text) { job.progress(from_pct + pct * 45 / 100, text); };
        return j;
    };
    Kits k;
    k.plain = kit::build(f, refs, palette, kit_name(fit_sha), label, dest, half(5));
    std::error_code ec;
    const fs::path file = from / picnote::PICTURE_NAME;
    if (!fs::is_regular_file(file, ec)) {
        why_plain = "it was fitted without a picture of its own";
        return k;
    }
    std::string name;
    try {
        job.step(50, "colouring its picture");
        pool::File p;
        p.bytes = read_file(file, pool::MOST, "picture file");
        auto levels = pool::read(p.bytes);
        if (auto im = bc1::decode(levels[0], bc1::SIDE); atlas::recolour(im, f))
            p = pool::write(bc1::levels(im, job), job);
        else {
            const auto head = pool::head(p.bytes);
            p.keys = head.keys, p.own = head.own;
        }
        name = "gp" + sha256_hex(fit_sha + " " + hex64(p.keys[p.own])).substr(0, 8);
        k.picture = kit::build(f, refs, palette, name, label, dest, half(50), &p);
    } catch (const Cancelled&) {
        throw;
    } catch (const std::exception& e) {
        why_plain = reason(e);
    }
    if (!k.picture && !name.empty())
        fs::remove_all(dest / ("additem-" + name), ec);
    return k;
}

}  // namespace mgs::pipe

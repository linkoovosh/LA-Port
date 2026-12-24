// Copy face (12-13): which of a donor's pieces are their face, and the story checks' view under a copied face.
// Needs the story bodies (story_body.inc), the tables (zt) and PERSCHAR_LUCIA / PERSCHAR_JASON. Pure, as face_copy.inc.
#pragma once
namespace facecopy {
static_assert(P_HEAD == story_body::head && P_FACE == story_body::face, "the face places are the story bodies' head and face");

template<size_t N> bool story_part(const story_body::Part (&parts)[N], uint32_t h)
{
    for (const auto& p : parts)
        if (p.h == h && (p.place == P_HEAD || p.place == P_FACE))
            return true;
    return false;
}

// Which of a donor's pieces are their face. "" when it can be copied, else the reason in plain words.
// place: story_body::place in the game (catalog + tables), a table in the tests. teeth (head_teeth=1, GUESS T-HB6): their
// teeth piece comes with the head when they wear one (the character's own teeth come off under it, back with the own head).
inline std::string pick(uint32_t who, const std::vector<Item>& donor, uint32_t (*place)(uint32_t), Face& out, bool teeth = g_head_teeth)
{
    out.pieces.clear();
    out.places.clear();
    if (donor.empty())
        return "no outfit of theirs has been read yet";
    auto child = [](uint32_t h) { return std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), h); };
    Item head{}, face{}, tooth{};
    for (const Item& i : donor) {  // the last piece wins a place, as on the body
        if (child(i.h))
            return "only adults can be copied";
        const uint32_t pl = place(i.h);
        if (pl == P_HEAD)
            head = i;
        else if (pl == P_FACE)
            face = i;
        else if (pl == P_TEETH)
            tooth = i;
    }
    if (!head.h)
        return "their face is not a separate piece the game can lend";
    for (const Item& i : {head, face}) {
        if (!i.h)
            continue;
        const bool lucia = story_part(story_body::lucia, i.h), jason = story_part(story_body::jason, i.h);
        if ((lucia && who == PERSCHAR_LUCIA) || (jason && who == PERSCHAR_JASON))
            return "that is already this character's own face - use Restore original face";
        if (lucia || jason)
            return "the other story character's face cannot be copied";
    }
    out.pieces.push_back(head);
    out.places.push_back(P_HEAD);
    if (face.h) {
        out.pieces.push_back(face);
        out.places.push_back(P_FACE);
    }
    if (teeth && tooth.h) {
        out.pieces.push_back(tooth);
        out.places.push_back(P_TEETH);
    }
    return {};
}

// An outfit judged by the story checks as if the face were not on: the face's pieces give way to the parts of the
// body under it (the story character's own, or those of the whole look worn). Only when the exact face is worn;
// anything else is left for the checks to judge as it is.
inline std::vector<Item> beneath(const std::vector<Item>& items, const Face& f, const std::vector<Item>& under, uint32_t (*place)(uint32_t))
{
    if (!f.on())
        return items;
    auto has = [](const std::vector<Item>& v, const Item& x) {
        return std::any_of(v.begin(), v.end(), [&](const Item& y) { return y.h == x.h && y.v == x.v; });
    };
    for (const Item& p : f.pieces)
        if (!has(items, p))
            return items;
    std::vector<Item> out;
    for (const Item& i : items)
        if (!has(f.pieces, i))
            out.push_back(i);
    for (const Item& u : under) {
        const uint32_t pl = place(u.h);
        if ((pl == P_HEAD || pl == P_FACE || (pl == P_TEETH && std::find(f.places.begin(), f.places.end(), P_TEETH) != f.places.end())) && !has(out, u))
            out.push_back(u);
    }
    return out;
}

}  // namespace facecopy

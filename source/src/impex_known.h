// impex_known.h - r301 (12-11): "does this game have the piece?" from the tables built into Modmee, no game calls.
// The importer used to ask only the shop catalog, the game's table of LOADED pieces (g_wd_slot: a person's piece is in
// it only while their outfit is in memory) and the people's pieces the wardrobe offers (g_wd_extra: only those with a
// wardrobe kind). A saved character's wearbase / xwearbase lines (what the body wore before) hold people's pieces of
// none of those - in game 12-11 an export -> import of Jason's character left 6 of them out (d0a8b0a3 64478c1f
// f1afb54b 3081f9b2 ba39e5ad, all in people_pieces.inc). Here: the catalog, ALL people's pieces read in the game and
// the game's piece tables (zrox_tables.hpp); a child's piece is never one (adults only). impex.inc asks this first,
// then the loaded tables, then the game itself (a test outfit).
// Needs wd::PIECES (wardrobe.inc), pp::PIECES (people_pieces.inc) and zt:: (zrox_tables.hpp) declared before it;
// tools/impex_test.cpp includes them the same way.
// It sits inside plugin.cpp's namespace (no std includes here, no namespace of its own: an inner "ix" would hide
// impex_fmt.h's ::ix there).
#pragma once

// 1: one of the game's pieces; 0: in none of the tables (the caller may ask the game); -1: a child's piece (refused)
inline int ix_table_piece(uint32_t h)
{
    if (!h)
        return 0;
    if (std::binary_search(std::begin(zt::CHILD_ITEMS), std::end(zt::CHILD_ITEMS), h))
        return -1;
    static const std::vector<uint32_t> listed = [] {
        std::vector<uint32_t> v;
        v.reserve(std::size(wd::PIECES) + std::size(pp::PIECES));
        for (const auto& p : wd::PIECES)
            v.push_back(p.h);
        for (const auto& p : pp::PIECES)
            v.push_back(p.h);
        std::sort(v.begin(), v.end());
        v.erase(std::unique(v.begin(), v.end()), v.end());
        return v;
    }();
    if (std::binary_search(listed.begin(), listed.end(), h))
        return 1;
    auto has = [h](const auto& a) { return std::binary_search(std::begin(a), std::end(a), h); };  // (the zt tables are sorted)
    if (has(zt::WARDROBE) || has(zt::CLOTHING) || has(zt::APPEAR) || has(zt::HEADS) || has(zt::BODY_UPPER) || has(zt::BODY_LOWER) ||
        has(zt::PUBIC) || has(zt::BARE_LAYERS) || has(zt::BOTTOMS))
        return 1;
    return 0;
}

// Related styles share a stock drawable, layer, slot, rig and base GUID.
// Keep the rows stable while preview changes the current item.
bool wd_stock_view(CcView& v, int k, const WearSet& w)
{
    if (g_pe.on || !clothcolour_available(k) || !g_wd_extra_done ||
        g_clothcolour.who != g_cc_who || g_clothcolour.cross != g_wear_cross ||
        g_clothcolour.kind != k || size_t(k) >= g_wd_extra_kind.size()) return false;
    const auto& on = w.has(k) ? w.kinds.at(k) : g_wd_seen;
    uint32_t id = 0;
    for (Item i : on) if (wd_kind_of(i.h) == k) {
        if (id) return false;
        id = i.h;
    }
    if (!id || wd_find(id)) return false; // retain the named shop colour picker
    const int body = wd_clothing_body();
    const auto& indices = g_wd_extra_kind[k];
    int family = 0;
    for (auto n : indices) {
        const auto& x = g_wd_extra[n];
        if (x.h == id && x.stock && body && (g_wd_wear_any || wd_fits_sex(x.sex, body)) && wd_extra_usable(x.h)) family = x.stock->family;
    }
    if (!family) return false;
    const WdSearch query(g_cc.search);
    std::unordered_set<uint32_t> members;
    for (auto n : indices) {
        const auto& x = g_wd_extra[n];
        if (x.stock && !x.stock->shop && x.stock->family == family && (g_wd_wear_any || wd_fits_sex(x.sex, body)) && wd_extra_usable(x.h))
            members.insert(x.h);
    }
    if (query.exact && !members.count(query.id)) {
        g_clothcolour = {};
        return false;
    }
    cc_row(v, 5, "All pieces|Colours & patterns", A_CLOTH_VIEW, k, cc_flags(2, 1));
    cc_row(v, 0, "Default", A_WD_DEFAULT, k, cr_default_word());
    std::vector<uint32_t> matched;
    for (auto n : indices) {
        const auto& x = g_wd_extra[n];
        if (members.count(x.h) && query.matches(x.h, x.low)) matched.push_back(n);
    }
    cc_row(v, 2, "STOCK STYLES");
    if (matched.empty()) cc_row(v, 4, "No matching styles. Clear the search to see all styles.");
    g_su_col0 = 0;
    su_wd_cards(v, k, {}, matched, matched.size(), &on);
    return true;
}

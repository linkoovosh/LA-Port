// item_defs.inc - what the game defines as an item: the kind of a piece no table names.
// Credit: KLVS and Z-ROX (GPL-3.0).
const Site NK_ITEMDEF_FIND{0x00B1ED80, {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x89, 0xd6, 0x48, 0x89, 0xcf, 0xe8, 0x80, 0xfb, 0xe1, 0xff}};
const Site NK_ITEMDEF_REG_READ{0x03339ED9, {0x48, 0x8b, 0x05, 0xc0, 0xd6, 0x87, 0x07}};
constexpr uint32_t NK_ITEMDEF_REGISTRY = 0x0ABB75A0;
constexpr uint32_t NK_TYPE_WEAPON = 0xE68A4A98u, NK_KIND_HAIR = 0xB9B40A57u;
constexpr uint32_t NK_JASON_LAYER = 0x7D49E472u;  // his own bare lower layer: stays on
int g_nk_def = -1;                                // -1 not checked, 0 not this build, 1 ok
bool nk_has(const uint32_t* t, size_t n, uint32_t h) { return std::binary_search(t, t + n, h); }
uint32_t nk_def_find(uintptr_t reg, uint32_t h)  // 0: no such item; ~0: fault
{
    auto find = reinterpret_cast<uintptr_t (*)(uintptr_t, uint32_t)>(g_base + NK_ITEMDEF_FIND.rva);
    uint32_t type = 0;
    __try {
        const uintptr_t rec = find(reg, h);
        if (rec && !safe_read(rec + 0x10, &type, sizeof type))
            type = 0;
        else if (rec && !type)
            type = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        type = 0xFFFFFFFFu;
    }
    return type;
}
uint32_t nk_def_type(uint32_t h)
{
    if (g_nk_def < 0)
        g_nk_def = (site_ok(NK_ITEMDEF_FIND) || site_fronted(NK_ITEMDEF_FIND)) &&  // VISE 0.9.5 answers for the items mods add
                           site_ok(NK_ITEMDEF_REG_READ) ? 1 : 0;
    uintptr_t reg = 0;
    if (g_nk_def != 1 || !rd(g_base + NK_ITEMDEF_REGISTRY, reg) || reg < 0x10000)
        return 0;
    const uint32_t t = nk_def_find(reg, h);
    if (t == 0xFFFFFFFFu) {
        g_nk_def = 0;
        logf("items: reading the item definitions faulted - switched off");
        return 0;
    }
    return t;
}
bool nk_defined_clothing(uint32_t h)
{
    if (h == NK_JASON_LAYER || nk_has(zt::PUBIC, std::size(zt::PUBIC), h))
        return false;
    const uint32_t t = nk_def_type(h);
    return t && t != NK_TYPE_WEAPON && t != NK_KIND_HAIR;
}

// A detached crown on the women's rig, even without a hat. The two mullets
// share a cut family with different meshes. Use the verified matching mesh in the
// effective outfit only. Never modify the saved selection, its colour, the
// other body's set, or an NPC outfit. Other cuts remain explicit choices.
namespace hairwear {
constexpr uint32_t undercut = 0x30d31103u, choppy = 0x5063c02au;
static_assert(hairfit::style(undercut).body == 2 && hairfit::style(choppy).body == 1 &&
              hairfit::style(undercut).family == hairfit::style(choppy).family && hairfit::style(choppy).hat);

bool use_fit[2] = {true, true};  // per protagonist, for this session
bool& enabled(uint32_t who) { return use_fit[who == PERSCHAR_JASON]; }

bool available(uint32_t who, const WearSet& w)
{
    if (who != g_cc_who || (who != PERSCHAR_LUCIA && who != PERSCHAR_JASON) || g_pe.on ||
        g_wear_cross != (who == PERSCHAR_JASON)) return false;
    const auto it = w.kinds.find(31);
    if (it == w.kinds.end() || it->second.size() != 1 || !(it->second.front() == Item{undercut, WD_BASE})) return false;
    const auto* p = wd_find(choppy);
    return p && p->cat == 31 && wd_usable(*p) && wd_main_sex(who) == 1;
}

bool active(uint32_t who, const WearSet& w) { return enabled(who) && available(who, w); }

const WearSet& visible(uint32_t who, const WearSet& saved, WearSet& scratch)
{
    if (!active(who, saved)) return saved;
    if (&saved != &scratch) scratch = saved;
    scratch.kinds.at(31).front().h = choppy;
    return scratch;
}

uint32_t selected(uint32_t who, const WearSet& w)
{
    if (g_pe.on || who != g_cc_who || who != g_who_played ||
        (g_subj.on && (g_subj.cross || g_subj.real_who != who)) || (who != PERSCHAR_JASON && who != PERSCHAR_LUCIA)) return 0;
    const auto it = w.kinds.find(31);
    if (it == w.kinds.end() || it->second.size() != 1) return 0;
    const auto* p = wd_find(it->second.front().h);
    return p && p->cat == 31 && wd_usable(*p) ? p->h : 0;
}

bool played(uint32_t who)
{
    return !g_pe.on && who == g_cc_who && who == g_who_played &&
           (who == PERSCHAR_LUCIA || who == PERSCHAR_JASON) &&
           (!g_subj.on || (g_subj.real_who == who && !g_subj.cross));
}

// A second catalogue cut alongside the exact visible selection is not
// evidence of a replacement. Neither are two conflicting base cuts without it.
bool mixed_cut(uint32_t who, const WearSet& w, const std::vector<Item>& items, Item other)
{
    if (!played(who) || g_cc.open || g_subj.on || other.v != WD_BASE) return false;
    const auto pick = w.kinds.find(31);
    if (pick == w.kinds.end() || pick->second.size() != 1) return false;
    const Item cut = active(who, w) ? Item{choppy, WD_BASE} : pick->second.front();
    const auto* p = wd_find(cut.h);
    const auto* q = wd_find(other.h);
    if (!p || p->cat != 31 || !wd_usable(*p) || !q || q->cat != 31 || other.h == cut.h) return false;
    if (std::find(items.begin(), items.end(), cut) != items.end())
        return std::none_of(items.begin(), items.end(), [&](Item i) { return i.h == other.h && i.v != other.v; });

    // Don't choose by read order. Duplicate copies of one new cut still
    // identify a choice. Leave variants to the game's usual handling.
    bool conflict = false;
    for (const auto& i : items) {
        const auto* piece = wd_find(i.h);
        if (!piece || piece->cat != 31) continue;
        if (i.v != WD_BASE || i.h == cut.h) return false;
        if (i.h != other.h) conflict = true;
    }
    return conflict;
}

// A delayed read can include the selected cut twice, or still include the
// one cut recorded at selection. Only trim a confirmed catalogue pair.
// In particular, a different variant or a new barber choice is not stale.
bool primary(uint32_t h)
{
    if (const auto* p = wd_find(h)) return p->cat == 31;
    // Stock Lucia has two non-shop cuts (story_body::place), also seen
    // before the wardrobe's slot-to-kind map has finished loading.
    if (h == 0x02b84ee7u || h == 0xc3705dc9u) return true;
    const auto places = wd_places(h);
    return places.size() == 1 && places.front() == 0x864b03aeu;
}

// The general merge restores other categories after the pick. A former
// hairstyle from their history must not win over this explicit choice.
// Duplicate IDs and recorded cuts are handled by trim at the call sites.
bool trim(uint32_t who, std::vector<Item>& items, const WearSet& effective)
{
    if (!played(who)) return false;
    const auto pick = effective.kinds.find(31);
    if (pick == effective.kinds.end() || pick->second.size() != 1) return false;
    const Item cut = pick->second.front();
    const auto* p = wd_find(cut.h);
    if (!p || p->cat != 31 || std::find(items.begin(), items.end(), cut) == items.end()) return false;

    const auto base = effective.base.find(31);
    Item old{};
    if (base != effective.base.end() && base->second.size() == 1) {
        const Item before = base->second.front();
        const auto* q = wd_find(before.h);
        if (before.h != cut.h && before.v == WD_BASE && q && q->cat == 31)
            old = before;
    }
    bool kept = false;
    return std::erase_if(items, [&](Item i) {
        if (old.h && i == old) return true;
        // Before classification a non-shop primary item can survive
        // beside the exact cut. Colour and auxiliary slots stay intact.
        if (!wd_find(i.h) && primary(i.h) && wd_usable(*p)) {
            // Keep an exact item restored from history. An unclassified
            // live layer alone still follows the existing primary slot rule.
            for (const auto& [kind, history] : effective.was)
                if (!effective.has(kind) && std::find(history.begin(), history.end(), i) != history.end())
                    return false;
            return true;
        }
        if (!(i == cut)) return false;
        if (kept) return true;
        kept = true;
        return false;
    }) != 0;
}

// Only switch the exact selected cut, leaving every other equipped piece in place.
bool switch_fit(std::vector<Item>& live, bool fitted)
{
    auto it = std::find(live.begin(), live.end(), Item{fitted ? undercut : choppy, WD_BASE});
    if (it == live.end() ||
        std::count_if(live.begin(), live.end(), [](Item i) { return wd_kind_of(i.h) == 31; }) != 1)
        return false;
    it->h = fitted ? choppy : undercut;
    return true;
}

// A load can keep the native outfit instead of going through the editor's merge.
bool repair(std::vector<Item>& live) { return switch_fit(live, true); }
// When the game owns the outfit, never impose a haircut that is absent.
// The only additional repair allowed here is a known stock cut beside
// the exact saved cut. Leave ambiguous barber and variant changes alone.
uint32_t reload_cut(uint32_t who, const WearSet& saved)
{
    if (active(who, saved)) return choppy;
    const auto h = selected(who, saved);
    if (!h || saved.kinds.at(31).front().v != WD_BASE) return 0;
    const auto rig = wd_main_sex(who);
    return rig && hairfit::style(h).body == rig ? h : 0;
}
bool restore(uint32_t who, const WearSet& saved, std::vector<Item>& live)
{
    const auto h = reload_cut(who, saved);
    if (!h) return false;
    const bool fitted = active(who, saved);
    const auto count = std::count_if(live.begin(), live.end(), [](Item i){ return primary(i.h); });
    if (count == 1) return fitted && repair(live);
    if (count != 2) return false;
    auto stock = [who](Item i){
        return i.v == WD_BASE && (who == PERSCHAR_JASON ? i.h == 0x6324c736u :
            i.h == 0x02b84ee7u || i.h == 0xc3705dc9u);
    };
    if (std::count_if(live.begin(), live.end(), stock) != 1) return false;
    const bool switchCut = fitted && std::count(live.begin(), live.end(), Item{undercut, WD_BASE}) == 1;
    if (!switchCut && std::count(live.begin(), live.end(), Item{h, WD_BASE}) != 1) return false;
    auto next = live;
    if (!std::erase_if(next, [&](Item i){ return i.h != h && stock(i); })) return false;
    if (switchCut && !repair(next)) return false;
    live.swap(next);
    return true;
}
} // namespace hairwear

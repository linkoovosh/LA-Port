// One live edit at a time. Card events and the full controls use the same
// checked copy-and-apply path. No renderer work runs on the window thread.
namespace clothing_rgb {
struct LiveEdit {
    uint32_t generation = 0, owner = 0, item = 0;
    size_t index = 0;
    int rgb = 0, page = 0;
    bool card = false;
    modmee::material::Session target{};
} pending;
int lastValue = -1;
double nextWrite = 0;
int visibleColour(const Snapshot& s)
{
    for (const auto& edit : edits)
        if (edit.matches(s)) return static_cast<int>(edit.rgb);
    return baseColour(s);
}
void prime()
{
    pending = {};
    if (current >= worn.size()) return;
    const auto& s = worn[current];
    const int base = baseColour(s);
    if (base < 0) return;
    auto& c = material_rgb::garment;
    c.base = base;
    c.reset();
    c.read(visibleColour(s));
    lastValue = c.rgb;
}
size_t locate(uint32_t item)
{
    // A shop kit can resolve into different item IDs on the fitted copy.
    // Never choose between two editable parts, nor guess by slot or name.
    const auto* p = wd_find(item);
    const auto n = p ? size_t(p - wd::PIECES) : g_wd_kits.size();
    size_t found = worn.size();
    for (size_t i=0; i<worn.size(); ++i) {
        if (worn[i].g.item != item) {
            if (n >= g_wd_kits.size()) continue;
            const auto& parts = g_wd_kits[n].items;
            if (std::find(parts.begin(), parts.end(), worn[i].g.item) == parts.end()) continue;
        }
        if (found != worn.size()) return worn.size();
        found = i;
    }
    return found;
}
bool cardReady()
{
    return g_cc.open && material_rgb::clothes() && !open && !g_pe.on && !g_cc.cmp &&
        !fault && !worn.empty() && !busy() && worn.front().g.actor == actor();
}
void decorate(CcView& v)
{
    v.dye_session = session;
    if (!cardReady()) return;
    for (auto& r : v.rows) {
        if (!r.dye_item || !r.on) continue;
        const auto i = locate(r.dye_item);
        if (i == worn.size()) continue;
        r.dye_rgb = visibleColour(worn[i]);
        if (r.dye_rgb < 0) continue;
        material_rgb::Colour c;
        c.read(r.dye_rgb);
        r.dye_h = c.h;
        r.dye_s = c.s;
        r.dye_v = c.v;
    }
}
void processLive(bool finish = false);
struct RequestedCard {
    uint32_t item = 0, who = 0, outfit = 0;
    int page = 0, kind = 0;
    uintptr_t copy = 0;
    double until = 0, deadline = 0;
    uint32_t load=0;
} requested;
void cancelCard() { requested = {}; }
void requestCard(uint32_t item, int kind)
{
    if (!item || !g_cc.open || !material_rgb::clothes() || g_pe.on || g_cc.cmp) return;
    pending = {};
    requested = {item,g_cc_who,g_wd_gen,g_cc.page,kind,actor(),g_now+3.0,g_now+12.0,g_load_over_gen};
    g_cc_note = "Checking the colour layers on this item...";
    logf("Custom colour: requested item %08x",item);
}
void openItem(size_t i)
{
    cancelCard();
    press(toggle,revision);
    if (!material_rgb::garmentActive()) return;
    current = i;
    prime();
    g_cc.sel = 2; // Back, name, wheel
    g_cc_note.clear();
    logf("Custom colour: opened item %08x",worn[i].g.item);
}
void checkCard()
{
    if (!requested.item) return;
    const auto q = requested;
    if (open || !material_rgb::clothes() || g_cc.page != q.page || g_cc_who != q.who ||
        g_load_over_gen!=q.load || g_wd_gen != q.outfit || g_wd_sel[cc_wd_index(g_cc.page)] != q.kind ||
        (q.copy && actor() && q.copy != actor())) {
        cancelCard();
        return;
    }
    if (!requested.copy) requested.copy = actor();
    if (!profile()) {
        cancelCard();
        g_cc_note = "Garment RGB unavailable on this build.";
        return;
    }
    if (busy() || !actor() || g_wd_fitting.current()) {
        if (g_now < q.deadline) {
            requested.until = std::min(q.deadline,g_now+3.0);
            return;
        }
        cancelCard();
        g_cc_note = "Still waiting for the outfit or save. Try Custom again.";
        return;
    }
    if (cardReady()) {
        const auto i = locate(q.item);
        if (i < worn.size() && visibleColour(worn[i]) >= 0) {
            openItem(i);
            return;
        }
    }
    if (g_now >= q.until) {
        cancelCard();
        const auto present = std::count_if(worn.begin(),worn.end(),[&](const auto& s){return s.g.item == q.item;});
        const bool fitted = contains(g_wd_seen,q.item);
        // The census (garment_rgb.inc) knows why a worn piece is not on the wheel.
        const int stage = stageOf(q.item);
        if (present > 1) g_cc_note = "Several layers match. Select a single piece to colour.";
        else if (!fitted) g_cc_note = "Item not confirmed on this outfit. Select it again to retry.";
        else if (stage == stForced && !anyRoute(1))
            g_cc_note = "This item has no colour layer of its own. Custom colour for it is a test (garment_any).";
        else if (stage == stNoPreset && !anyRoute(4))
            g_cc_note = "This item has no colour preset of its own. Custom colour for it is a test (garment_any).";
        else if (stage == stKeptBlock)
            g_cc_note = "This item takes its colour from a texture other people share. Its stock colours still work.";
        else if (stage == stNotReady)
            g_cc_note = "The item is still being put on. Try Custom again.";
        else g_cc_note = "No editable RGB layer on this fit. Its stock colours still work.";
        logf("Custom colour: item %08x on %08x, equipped=%d, matching=%zu, editable=%zu, census %s",
             q.item,q.who,int(fitted),size_t(present),worn.size(),stage < 0 ? "not worn" : stageName(stage));
    }
}
void cardColour(const CcRow& r, bool expand, int hsv)
{
    if (!r.dye_item || !r.on || r.dye_rgb < 0 || !cardReady()) return;
    const auto i = locate(r.dye_item);
    if (i == worn.size()) return;
    if (expand) {
        processLive(true);
        openItem(i);
        return;
    }
    const int h = (hsv >> 14) & 1023, s = (hsv >> 7) & 127, v = hsv & 127;
    if (h >= 360 || s > 100 || v > 100) return;
    const auto c = su_hsv(float(h), float(s)/100, float(v)/100);
    const int rgb = int(std::lround(c.r*255))*65536 + int(std::lround(c.g*255))*256 + int(std::lround(c.b*255));
    pending = {session,g_cc_who,worn[i].g.item,i,rgb,g_cc.page,true,materialSession()};
}
void processLive(bool finish)
{
    if (!g_cc.open || g_cc.cmp || g_pe.on || fault || g_load_now || g_load_screen) {
        cancelCard();
        pending = {};
        return;
    }
    if (finish) cancelCard();
    else checkCard();
    if (material_rgb::garmentActive() && current < worn.size() && material_rgb::garment.rgb != lastValue) {
        lastValue = material_rgb::garment.rgb;
        pending = {session,g_cc_who,worn[current].g.item,current,lastValue,g_cc.page,false,materialSession()};
    }
    if (!pending.generation) return;
    const auto edit = pending;
    if (edit.target!=materialSession() || edit.generation != session || edit.page != g_cc.page || edit.owner != g_cc_who ||
        edit.index >= worn.size() || worn[edit.index].g.item != edit.item ||
        worn[edit.index].g.actor != actor() || (edit.card ? !cardReady() : !material_rgb::garmentActive() || current != edit.index)) {
        pending = {};
        return;
    }
    if (busy() || (!finish && g_now < nextWrite)) return;
    pending = {};
    if (visibleColour(worn[edit.index]) == edit.rgb) return;
    const auto old = current;
    const int oldRGB = material_rgb::garment.rgb;
    current = edit.index;
    material_rgb::garment.rgb = edit.rgb;
    press(apply, revision, true);
    current = old;
    material_rgb::garment.rgb = oldRGB;
    nextWrite = g_now + 0.10;
}
} // namespace clothing_rgb

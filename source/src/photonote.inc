// photonote.inc - report #126 (0.41.2): with another person's look on, photo mode opens but calls itself unavailable and its
// camera stands still. The game does the same without any mod when the lead has certain outfits on, so the pieces of the look
// may be what it goes by (GUESS: which rule it asks is in one of its scripts). This file only writes two lines into modmee.log
// after a pause, so that a player's log can tell. It changes nothing in the game.
// While the game is paused (map, menus, photo mode) the mod's ticks stand still, and so does the world: the first tick after
// it finds what photo mode found. The game keeps the number of the last picture photo mode was on in:
//   GRAPHICS::_SET_PHOTO_MODE_ACTIVE_THIS_FRAME 0x3C15AD0 -> 0x3C24860 -> 0x28C0430
//   mov eax,[+ABBEF40] (this picture's number); mov [+692CF48],eax; ret      (-1: not once since the game started)
const Site S_PHOTO_ON{0x028C0430, {0x8b, 0x05, 0x0a, 0xeb, 0x2f, 0x08, 0x89, 0x05, 0x0c, 0xcb, 0x06, 0x04, 0xc3}};
constexpr uint32_t RVA_PHOTO_LAST = 0x0692CF48;
constexpr uint64_t PN_READY_TO_RENDER = 0x273014C35F437051ULL;   // IS_PED_READY_TO_RENDER (Ped) -> b: every piece is loaded
constexpr uint64_t PN_GAMEPLAY_CAM = 0xB7CB1BED799F158EULL;      // IS_GAMEPLAY_CAM_RENDERING () -> b
// The game's rules about outfits, a table of 0x30-byte rows sorted by their number: number +0, the tags that count +10 -> {u32
// tag, s8 points}, how many of them +18 (u16), the sum that meets the rule +26 (u8).
//   PED::_DOES_PED_MATCH_OUTFIT_CONDITION 0x3E83DB0 -> 0x3EB6250 -> 0xFA2820 looks the number up:
//   movzx r9d,[+AB569E8] (how many rows); test r9,r9; je; mov r8,[+AB569E0] (the rows)
// and 0x27A3BC0 adds up the points of every piece the ped really wears: with a look on, the pieces of that person.
const Site S_OUTFIT_RULES{0x00FA2838, {0x44, 0x0f, 0xb7, 0x0d, 0xa8, 0x41, 0xbb, 0x09, 0x4d, 0x85, 0xc9, 0x0f,
                                       0x84, 0x89, 0x00, 0x00, 0x00, 0x4c, 0x8b, 0x05, 0x90, 0x41, 0xbb, 0x09}};
constexpr uint32_t RVA_OUTFIT_RULES = 0x0AB569E0;
constexpr uint64_t PN_MEETS_RULE = 0x96E960A6566F49B5ULL;  // _DOES_PED_MATCH_OUTFIT_CONDITION (Ped, u32 number) -> b
constexpr uint32_t PN_TAG_KIND = 0x2F77D9;                 // the kind of tag the rules count
// The tags of one piece, the way 0x3E46150 gathers them: its entry in the game's list (+30 -> rows of 0x18 bytes: kind +0, how
// many +C, -> the tags +10; how many rows +38), then the entry that one is made from (+4), and so on.
std::vector<uint32_t> pn_tags(uint32_t piece)
{
    std::vector<uint32_t> tags;
#ifdef MODMEE_LOCAL_GARMENTS
    ai::Cat list;
    if (!ai::cat_read(list))
        return tags;
    for (int up = 0; piece && up < 8; ++up) {
        const uintptr_t e = ai::cat_find(list, piece);
        uintptr_t rows = 0;
        uint16_t n = 0;
        if (!e || !rd(e + 0x30, rows) || !rd(e + 0x38, n) || !rd(e + 4, piece))
            break;
        for (uint32_t i = 0; i < n && i < 256; ++i) {
            const uintptr_t row = rows + i * 0x18;
            uint32_t kind = 0, count = 0, tag = 0;
            uintptr_t at = 0;
            if (!rd(row, kind))
                break;
            if (kind != PN_TAG_KIND)
                continue;
            if (rd(row + 0x0C, count) && rd(row + 0x10, at))
                for (uint32_t k = 0; k < count && k < 64 && rd(at + k * 4, tag); ++k)
                    tags.push_back(tag);
            break;
        }
    }
#endif
    return tags;
}
// The rules the played ped meets, each with the points it takes and the pieces that bring them:
// "2 of 40: 1a2b3c4d (3: 1058a252 +2, 768f20fb +1), 5e6f7a8b (1: 1058a252 +1)"
std::string pn_rules(vise::NativeHandle me, const std::vector<Item>& worn)
{
    static int site = -1;
    if (site < 0)
        site = site_ok(S_OUTFIT_RULES);
    uintptr_t rows = 0;
    uint16_t n = 0;
    if (site != 1 || !rd(g_base + RVA_OUTFIT_RULES, rows) || !rd(g_base + RVA_OUTFIT_RULES + 8, n) || !n || n > 512)
        return "not readable";
    std::vector<std::vector<uint32_t>> tags;  // of the worn pieces: read once, for the first rule that is met
    std::string met;
    char t[64];
    int count = 0, left_out = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uintptr_t row = rows + i * 0x30;
        uint32_t number = 0;
        if (!rd(row, number))
            return "not readable";
        vise::NativeCall nc{};
        nc.push_handle(me);
        nc.push_u32(number);
        if (!call(PN_MEETS_RULE, nc) || !nc.return_bool())
            continue;
        ++count;
        if (met.size() > 3000) {  // (a log line holds 4 KB)
            ++left_out;
            continue;
        }
        uintptr_t at = 0;
        uint16_t kinds = 0;
        uint8_t takes = 0;
        if (!rd(row + 0x10, at) || !rd(row + 0x18, kinds) || !rd(row + 0x26, takes))
            kinds = 0;
        if (tags.empty())
            for (const Item& w : worn)
                tags.push_back(pn_tags(w.h));
        snprintf(t, sizeof t, "%s%08x (%u:", met.empty() ? "" : ", ", number, takes);
        met += t;
        int named = 0;
        for (size_t p = 0; p < worn.size(); ++p) {
            int points = 0;
            for (uint32_t k = 0; k < kinds && k < 64; ++k) {
                uint32_t tag = 0;
                int8_t worth = 0;
                if (rd(at + k * 8, tag) && rd(at + k * 8 + 4, worth) && std::find(tags[p].begin(), tags[p].end(), tag) != tags[p].end())
                    points += worth;
            }
            if (!points || ++named > 8)
                continue;
            snprintf(t, sizeof t, "%s %08x %+d", named > 1 ? "," : "", worn[p].h, points);
            met += t;
        }
        met += named > 8 ? ", ...)" : named ? ")" : " no piece)";
    }
    snprintf(t, sizeof t, "%d of %u%s", count, n, count ? ": " : "");
    std::string line = t + met;
    if (left_out)
        line += ", and " + std::to_string(left_out) + " more";
    return line;
}
struct PhotoNote {
    uint64_t last = 0;    // the last tick (ms)
    uint64_t on_at = 0;   // when photo mode was last found on since the tick before
    uint32_t pic = 0;     // the game's number at the last tick
    bool known = false;   // ... could be read then
    int pauses = 0, photos = 0;
    struct Say {
        bool on = false, photo = false;
        uint64_t gap = 0;  // how long the ticks stood still before this one (ms)
    };
    Say tick(uint64_t now, bool readable, uint32_t pic_now)
    {
        const uint64_t gap = last && now > last ? now - last : 0;
        const bool photo = readable && known && pic_now != pic && pic_now != 0xffffffffu;
        const bool goes_on = photo && on_at && now - on_at < 2000;  // (a runner whose ticks run on in photo mode: one line)
        last = now, pic = pic_now, known = readable;
        if (photo)
            on_at = now;
        if (gap < 1000 && (!photo || goes_on))
            return {};
        int& lines = photo ? photos : pauses;
        if (lines >= (photo ? 40 : 15))  // per start of the game; the pauses without photo mode are there to compare with
            return {};
        ++lines;
        return {true, photo, gap};
    }
} g_pn;
void pn_tick()
{
    if (!g_base || g_stage == Stage::Init)
        return;
    static int site = -1;
    if (site < 0) {
        site = site_ok(S_PHOTO_ON);
        if (!site)
            logf("photo mode note (#126): the game's photo mode mark is not where this version expects it - pauses are written without it");
    }
    uint32_t pic = 0;
    const bool can = site == 1 && rd(g_base + RVA_PHOTO_LAST, pic);
    const PhotoNote::Say s = g_pn.tick(GetTickCount64(), can, pic);
    if (!s.on || in_load())
        return;
    const uint32_t who = g_who_played;
    const uintptr_t actor = real_player_ptr();
    const vise::NativeHandle me = real_player_ped();
    const bool there = actor && me.valid() && exists(me);
    const std::vector<Item>* look = story_look(who);
    const std::vector<Item> worn = there ? capture(me) : std::vector<Item>{};
    size_t on = 0;
    if (look)
        for (const Item& i : *look)
            on += contains(worn, i.h);
    char wears[96];
    if (look)
        snprintf(wears, sizeof wears, "the look of %016llx, %zu of its %zu pieces on", static_cast<unsigned long long>(who == PERSCHAR_JASON ? g_ol.model : g_src_active),
                 on, look->size());
    else
        snprintf(wears, sizeof wears, "no look of another person");
    logf("photo mode note (#126): the game stood still for %.1f s, photo mode %s; %s played, model %016llx (%s body), %s; "
         "every piece loaded %d, cut scene %d, game camera %d, character change %d, body swap %d; an outfit of the mod still on its way %d; "
         "put on by the mod this minute: %ld outfits, %ld looks; F5 %s",
         s.gap / 1000.0, !can ? "not readable" : s.photo ? "was ON" : "was not on", who == PERSCHAR_JASON ? "Jason" : "Lucia",
         static_cast<unsigned long long>(sk_model_of(actor)),
         story_model(who, actor) ? "their own" : "another", wears, there ? bs_q(PN_READY_TO_RENDER, me) : -1, bs_ask(bsn::IS_CUTSCENE_PLAYING),
         bs_ask(PN_GAMEPLAY_CAM), bs_native_switching(), g_bs_on, coll_valid(g_pending) || g_ol.st == OlState::Apply,
         g_wc.outfit.load(std::memory_order_relaxed), g_wc.dress.load(std::memory_order_relaxed), g_cc.open ? "open" : "closed");
    if (there)
        logf("photo mode note (#126): the game's own outfit rules that are met (number, points it takes: the pieces that bring them): %s", pn_rules(me, worn).c_str());
}

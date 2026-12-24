// edpeers.inc - LinkoArts' fork of Modmee (GPL-3.0-or-later, like Modmee itself): the skin tone and the hair colour of
// other players' bodies. Another mod names the bodies and their colours (the command "peers" of editapi.inc); skin.inc and
// haircol_game.inc put them on like the played one's, by the body and never by its model: two players on one model keep
// each their own, and nobody gets the played one's.
struct EdPeer {
    uintptr_t ped = 0;
    uint64_t model = 0;  // as first seen: another person at the same address is not them
    int skin = 0;        // sk_pair
    HcSpec hair;
    // edshape.inc: as the lines of the look's text say, the game's own without them
    finish::Settings shape;
    float fit[CF_N] = {};
    float rear = 0;  // millimetres
    int wet = 0;     // percent
    uint32_t walk = 0;
    bool shaped() const { return shape.scaled() || rear != 0 || std::any_of(fit, fit + CF_N, [](float v) { return v != 0; }); }
    // One line; what is not known here is left out: another version's.
    void line(const std::string& l)
    {
        char key[24] = {};
        float v = 0;
        int n = 0, kind = 0;
        unsigned style = 0;
        if (l.starts_with("finish1 "))
            shape.parse(std::string_view(l).substr(8), false);
        else if (sscanf(l.c_str(), "fit %23s %f", key, &v) == 2 && std::isfinite(v)) {
            for (int c = 0; c < CF_N; ++c)
                if (!strcmp(CF_CTLS[c].key, key)) fit[c] = std::clamp(v, CF_CTLS[c].lo, FIT_HI);
        } else if (sscanf(l.c_str(), "jiggle rear_height %f", &v) == 1 && std::isfinite(v))
            rear = std::clamp(v, JG_CTLS[JG_HEIGHT].lo, JG_CTLS[JG_HEIGHT].hi);
        else if (sscanf(l.c_str(), "wet %d", &n) == 1)
            wet = std::clamp(n, 0, 100);
        else if (sscanf(l.c_str(), "walkstyle %d %x", &kind, &style) == 2 && (kind == 1 || kind == 2))
            walk = style;
    }
};
std::vector<EdPeer> g_ed_peers;  
double g_ed_peers_at = -1e9;
constexpr double ED_PEERS_KEEP = 15.0;  // the one who named them says so again before this many seconds
constexpr size_t ED_PEERS_MOST = 64, ED_PEERS_HAIR = 16, ED_LINES = 24;
const EdPeer* ed_peer(uintptr_t ped)
{
    for (const auto& p : g_ed_peers)
        if (p.ped == ped) return &p;
    return nullptr;
}

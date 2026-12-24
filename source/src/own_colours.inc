// LinkoArts (fork): the player's own dye of a worn piece and own iris colour, as part of the look's text. Modmee kept the
// dye for the session and the iris in a file of its own (modmee_iris.tsv): neither came back with a saved look.
//   dye <piece> <its place> <rgb>     a line per dyed piece (garment_rgb.inc puts it on wherever that piece is worn)
//   iris <rgb>                        iris_live.inc; "iris -" in the character's own file: the game's own eyes
namespace ownlook {
constexpr size_t MOST = 32;  // the newest stay
struct Dye {
    uint32_t item = 0, place = 0, rgb = 0;
    bool operator==(const Dye&) const = default;
};
std::map<uint32_t, std::vector<Dye>> g_dyes;  // by the story character
double g_hurry = 0;                           // until then the dye is looked at more often: one was just changed
bool g_iris_line = false;                     // the text being read had one
int iris_of(uint32_t who);                    // (below iris_live.inc) -1: the game's own
void iris_put(uint32_t who, int rgb);
std::vector<Dye>& dyes(uint32_t who) { return g_dyes[who]; }
void dye_put(uint32_t who, uint32_t item, uint32_t place, int rgb)  // < 0: as made
{
    auto& all = g_dyes[who];
    const auto at = std::find_if(all.begin(), all.end(), [&](const Dye& d) { return d.item == item && d.place == place; });
    if (rgb < 0) {
        if (at != all.end()) all.erase(at);
    } else if (at != all.end())
        at->rgb = static_cast<uint32_t>(rgb) & 0xffffff;
    else {
        if (all.size() >= MOST) all.erase(all.begin());
        all.push_back({item, place, static_cast<uint32_t>(rgb) & 0xffffff});
    }
    g_hurry = g_now + 2.0;
}
void write(FILE* f, uint32_t who, bool slot)
{
    if (const auto it = g_dyes.find(who); it != g_dyes.end())
        for (const Dye& d : it->second) fprintf(f, "dye %08x %08x %06x\n", d.item, d.place, d.rgb);
    if (const int rgb = iris_of(who); rgb >= 0)
        fprintf(f, "iris %06x\n", static_cast<unsigned>(rgb));
    else if (!slot)
        fprintf(f, "iris -\n");
}
void read_begin(uint32_t who) { g_dyes[who].clear(), g_iris_line = false; }
bool read_line(const char* line, uint32_t who)
{
    unsigned item = 0, place = 0, rgb = 0;
    char more = 0;
    if (!strncmp(line, "dye ", 4)) {
        if (sscanf(line, "dye %8x %8x %6x %c", &item, &place, &rgb, &more) == 3 && item && item != 0xffffffffu) dye_put(who, item, place, static_cast<int>(rgb));
        return true;
    }
    if (!strncmp(line, "iris ", 5)) {
        g_iris_line = true;
        iris_put(who, sscanf(line, "iris %6x %c", &rgb, &more) == 1 ? static_cast<int>(rgb) : -1);
        return true;
    }
    return false;
}
// A look without the line has the game's own eyes. The character's own file written before this fork says nothing of them.
void read_end(uint32_t who, bool slot)
{
    if (slot && !g_iris_line) iris_put(who, -1);
}
}  // namespace ownlook

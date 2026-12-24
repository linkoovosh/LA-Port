// old_look.inc - LinkoArts' fork of Modmee (GPL-3.0-or-later, like Modmee itself): the text of a character kept by an
// older LinkoArts server.
//
// Such a character is the person it sat on, the pieces it wore and its body, and sometimes the saved character's text of
// that time (0.35.2). Neither is a whole text: the base was put on by another mod, so the old text names no person, and
// holds what was picked in the editor and nothing of what the game or a shop had put on. Here the two are made one text,
// which cc_wear_path puts on as any other. Nothing is written anywhere: what the server keeps stays as it is.
namespace old_look {

struct Given {
    std::string person;       // the model the character sat on
    std::vector<Item> worn;   // every piece that was on, the head and the skin too
    std::string body;         // "<size>|<slider>:<value>,...", thousandths; the size less one, "-" for none
    std::string text;         // the saved character's text of that time, when there is one
    std::string own;          // without one: what a profile of this PC says of the same character (own_lines)
};

constexpr uint32_t HERO_HEADS[] = {0x144e6ee3u, 0x1ffa54dcu};  // Lucia's, Jason's

// "44E21C90AD9D1171": the variant, then the piece.
bool piece(const std::string& word, Item& out)
{
    if (word.size() != 16 || word.find_first_not_of("0123456789abcdefABCDEF") != word.npos) return false;
    out.v = static_cast<uint32_t>(strtoul(word.substr(0, 8).c_str(), nullptr, 16));
    out.h = static_cast<uint32_t>(strtoul(word.substr(8).c_str(), nullptr, 16));
    return out.h != 0;
}
bool nobody(const std::string& name) { return name.empty() || name == "?" || name.rfind("player_", 0) == 0; }

// The server of that time heard of the body and the pieces alone: the colours of the hair and the skin, the sheen and the
// shape of the face stayed in Modmee's profile on the player's PC. `profile` is of this character when every slider in it,
// and the size, is as the body was read, three of them at least moved, and half of its pieces were on. Then those lines of
// it, with what was picked of each kind, else nothing: the sliders are the server's, and the pieces too, but where the
// server had only the story hero's own (compose).
std::string own_lines(const Given& g, const std::string& profile)
{
    std::map<unsigned, int> body;
    const auto bar = g.body.find('|');
    if (bar == g.body.npos) return {};
    for (size_t at = bar + 1; at < g.body.size();) {
        const size_t end = std::min(g.body.find(',', at), g.body.size());
        unsigned id = 0;
        int milli = 0;
        if (sscanf(g.body.substr(at, end - at).c_str(), "%x:%d", &id, &milli) == 2) body[id] = milli;
        at = end + 1;
    }
    std::string out;
    int moved = 0, pieces = 0, on = 0;
    for (size_t at = 0; at < profile.size();) {
        const size_t end = std::min(profile.find('\n', at), profile.size());
        std::string line = profile.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const std::string word = line.substr(0, line.find(' '));
        unsigned id = 0;
        float v = 0;
        if (word == "size" && sscanf(line.c_str(), "size %f", &v) == 1) {
            const float was = 1.f + static_cast<float>(atoi(g.body.c_str())) / 1000.f;
            if (std::fabs((v > 0 ? v : 1.f) - was) > .002f) return {};
        } else if (word == "c" && sscanf(line.c_str(), "c %x %f", &id, &v) == 2) {
            const auto it = body.find(id);
            if (it == body.end()) continue;
            if (std::fabs(v * 1000.f - static_cast<float>(it->second)) > 2.f) return {};
            moved += std::fabs(v) > .005f;
        } else if (word == "wear") {
            if (line.find(':') != line.npos) out += line + "\n";
            for (size_t i = line.find(':'); i != line.npos; i = line.find(':', i + 1)) {
                if (i < 8 || sscanf(line.substr(i - 8, 8).c_str(), "%x", &id) != 1) continue;
                ++pieces;
                on += std::any_of(g.worn.begin(), g.worn.end(), [&](const Item& w) { return w.h == id; });
            }
        } else {
            for (const char* k : {"warmth", "skin", "skinzone", "finish1", "wet", "marks", "haircol", "face", "fit"})
                if (word == k) out += line + "\n";
        }
    }
    return moved >= 3 && pieces && on * 2 >= pieces ? out : std::string{};
}

// `named`: the kind of a piece the catalogue or a person's wardrobe names, -1 for none; `catalogue`: only the first.
// `placed`: the kind by its place on the body. `offered`: a slider the editor has. `heros`: the story hero's own piece.
template <class Named, class Catalogue, class Placed, class Offered, class Heros>
std::string compose(const Given& g, Named named, Catalogue catalogue, Placed placed, Offered offered, Heros heros)
{
    std::string out = "look " + g.person + "\n";
    std::set<int> told;
    bool size = false;
    for (size_t at = 0; at < g.text.size();) {
        const size_t end = std::min(g.text.find('\n', at), g.text.size());
        std::string line = g.text.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        if (line == "look" || line.rfind("look ", 0) == 0) {
            const std::string who = line.size() > 5 ? line.substr(5) : "";
            if (!nobody(who)) out = "look " + who + "\n" + out.substr(out.find('\n') + 1);
            continue;
        }
        int k = -1;
        if (sscanf(line.c_str(), "wear %d", &k) == 1) told.insert(k);
        float v = 0;
        size |= sscanf(line.c_str(), "size %f", &v) == 1;
        out += line + "\n";
    }
    char b[64];
    const auto bar = g.body.find('|');
    if (!size) {
        const float s = bar == g.body.npos || g.body[0] == '-' && bar == 1 ? 0.f : 1.f + static_cast<float>(atoi(g.body.c_str())) / 1000.f;
        snprintf(b, sizeof b, "size %.4f\n", s > 0 ? std::clamp(s, CC_MIN_SIZE, CC_MAX_SIZE) : 0.f);
        out += b;
    }
    // A text of that time has the sliders that were moved; without one they are taken as the body was read.
    if (g.text.empty() && bar != g.body.npos)
        for (size_t at = bar + 1; at < g.body.size();) {
            const size_t end = std::min(g.body.find(',', at), g.body.size());
            unsigned id = 0;
            int milli = 0;
            if (sscanf(g.body.substr(at, end - at).c_str(), "%x:%d", &id, &milli) == 2 && offered(id)) {
                snprintf(b, sizeof b, "c %08x %.4f\n", id, std::clamp(static_cast<float>(milli) / 1000.f, CC_MIN_CTL, CC_MAX_CTL));
                out += b;
            }
            at = end + 1;
        }
    std::map<int, std::string> picked;  // by the profile of this PC
    if (g.text.empty())
        for (size_t at = 0; at < g.own.size();) {
            const size_t end = std::min(g.own.find('\n', at), g.own.size());
            const std::string line = g.own.substr(at, end - at);
            at = end + 1;
            int k = -1;
            if (sscanf(line.c_str(), "wear %d", &k) == 1) picked[k] = line + "\n";
            else out += line + "\n";
        }
    // Read before the base was on: the body, the hair and the makeup of the story hero stay with the hero. What the
    // catalogue names is taken even so, unless the profile of this PC says what was picked in its place.
    const bool hero = std::any_of(g.worn.begin(), g.worn.end(), [](const Item& i) {
        return std::find(std::begin(HERO_HEADS), std::end(HERO_HEADS), i.h) != std::end(HERO_HEADS);
    });
    std::map<int, std::vector<Item>> kinds;
    std::set<int> players;  // kinds with a piece that is not the hero's
    for (const Item& i : g.worn) {
        int k = catalogue(i.h);
        const bool own = hero && heros(i.h), listed = k >= 0;
        if (!listed) k = named(i.h);
        if (k < 0) k = placed(i.h), k = k > 29 && !(hero && (k == 36 || k == 38)) ? -1 : k;
        if (k < 0 || k == 42 || told.count(k)) continue;
        const bool makeup = hero && !listed && k == 36;
        if (!own && !makeup) players.insert(k);
        if ((own && !listed) || makeup) {
            if (picked.count(k)) kinds[k];
            continue;
        }
        auto& row = kinds[k];
        if (row.size() < 64 && std::none_of(row.begin(), row.end(), [&](const Item& x) { return x.h == i.h; })) row.push_back(i);
    }
    for (const auto& [k, row] : kinds) {
        if (!players.count(k) && picked.count(k)) {
            out += picked[k];
            continue;
        }
        out += "wear " + std::to_string(k);
        for (const Item& i : row) {
            snprintf(b, sizeof b, " %08x:%08x", i.h, i.v);
            out += b;
        }
        out += "\n";
    }
    return out;
}
}  // namespace old_look

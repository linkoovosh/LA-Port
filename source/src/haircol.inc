// ---- Any colour for hair, beard and eyebrows: the choice and its lines in the character file ------------------------
// The game colours strand hair from a "colour set": four colour ramps (one for each of the four kinds of strand a
// groom mixes), each a row of 16 colours from the root to the tip. The choice below describes one set of our own for the
// hair of the head and one for beard, eyebrows and chest hair. Nothing here touches the game: haircol_game.inc enters
// the sets in the game's tables and names them on the character's hair (how the game does it: HANDOVER-feat-b.md).
constexpr int HC_N = 3;  // 0: the hair of the head; 1: beard, eyebrows and chest hair; 2: the lower (pubic) hair
// A snapshot of the rendered palette. Preserve even non-linear game gradients on
// untouched strands. Zero in either selector means all groups or the full length.
struct HcMapColours {
    uint32_t px[4][16] = {};
    bool operator==(const HcMapColours&) const = default;
};
struct HcPick {
    int group = 0, part = 0;
    bool operator==(const HcPick&) const = default;
};
HcPick g_hc_pick;
enum class HcMode { Base, Tips, Advanced };
HcMode g_hc_mode = HcMode::Base;
struct HcCol {
    bool on = false;
    int h = 0, s = 85, v = 65;      // the colour: hue 0..359, strength 0..100, brightness 0..100
    bool tip = false;               // the tips have a colour of their own
    int th = 45, ts = 70, tv = 85;  // (a blond tip on a red root until the sliders say otherwise)
    int streak = 0;                 // 0..100: how far strands are lighter and darker than each other
    bool mapped = false;
    HcMapColours colours;
    HcPick last;
    bool operator==(const HcCol&) const = default;
};
struct HcSpec {
    HcCol t[HC_N];
    bool any() const
    {
        for (const auto& c : t)
            if (c.on)
                return true;
        return false;
    }
    bool operator==(const HcSpec&) const = default;
};
HcSpec g_cc_hair;  // the edited character's (g_cc_who): kept in their character file with the sliders
// The words for a target in the log and the panel.
const char* hc_target_name(int t) { return t == 2 ? "lower hair" : t ? "beard and eyebrows" : "the hair"; }
const char* hc_target_title(int t) { return t == 2 ? "Lower hair" : t ? "Beard and brows" : "Hair"; }
const char* hc_note(int t);  // haircol_game.inc: why any colour does not show now, in the panel's words (nullptr: it does)

void hc_clamp(HcCol& c)
{
    c.h = ((c.h % 360) + 360) % 360;
    c.th = ((c.th % 360) + 360) % 360;
    c.s = std::clamp(c.s, 0, 100), c.v = std::clamp(c.v, 0, 100);
    c.ts = std::clamp(c.ts, 0, 100), c.tv = std::clamp(c.tv, 0, 100);
    c.streak = std::clamp(c.streak, 0, 100);
}
// hue, strength, brightness -> red, green, blue as the screen shows them (0..1)
void hc_rgb(int h, int s, int v, float out[3])
{
    const float S = std::clamp(s, 0, 100) / 100.f, V = std::clamp(v, 0, 100) / 100.f;
    const float hh = static_cast<float>(((h % 360) + 360) % 360) / 60.f;
    const int i = static_cast<int>(hh) % 6;
    const float f = hh - std::floor(hh), p = V * (1 - S), q = V * (1 - S * f), t = V * (1 - S * (1 - f));
    const float tab[6][3] = {{V, t, p}, {q, V, p}, {p, V, t}, {p, q, V}, {t, p, V}, {V, p, q}};
    for (int k = 0; k < 3; ++k)
        out[k] = tab[i][k];
}
// red, green, blue (0..255) -> hue, strength, brightness (the test command takes a colour as rrggbb)
void hc_hsv(int r, int g, int b, int& h, int& s, int& v)
{
    const float R = r / 255.f, G = g / 255.f, B = b / 255.f, mx = std::max({R, G, B}), mn = std::min({R, G, B}), d = mx - mn;
    float hh = 0;
    if (d > 1e-6f)
        hh = mx == R ? std::fmod((G - B) / d + 6.f, 6.f) : mx == G ? (B - R) / d + 2.f : (R - G) / d + 4.f;
    h = static_cast<int>(std::lround(hh * 60.f)) % 360;
    s = mx > 1e-6f ? static_cast<int>(std::lround(d / mx * 100.f)) : 0;
    v = static_cast<int>(std::lround(mx * 100.f));
}
const char* hc_hue_name(int h)
{
    h = ((h % 360) + 360) % 360;
    return h < 15 ? "red" : h < 40 ? "orange" : h < 70 ? "yellow" : h < 160 ? "green" : h < 200 ? "turquoise" : h < 255 ? "blue" : h < 290 ? "purple" : h < 345 ? "pink" : "red";
}
// what a colour is called in a row and in the log: "red, strong, dark"; grey shades by their brightness alone
std::string hc_words(int h, int s, int v)
{
    const char* light = v < 12 ? "black" : v < 35 ? "dark" : v < 70 ? "medium" : v < 92 ? "light" : "very light";
    if (s < 8)
        return v < 12 ? "black" : v > 92 ? "white" : std::string("grey, ") + light;
    if (v < 12)
        return "black";
    return std::string(hc_hue_name(h)) + (s < 40 ? ", soft, " : ", ") + light;
}
// the lines of the character file. Only a target that was touched has one, so a character without a colour of their own
// keeps the file they had; a build that does not know the line skips it.
void hc_write(FILE* f)
{
    for (int t = 0; t < HC_N; ++t) {
        const HcCol& c = g_cc_hair.t[t];
        if (!(c == HcCol{}))
            fprintf(f, "haircol %d %d %d %d %d %d %d %d %d %d\n", t, c.on ? 1 : 0, c.h, c.s, c.v, c.tip ? 1 : 0, c.th, c.ts, c.tv, c.streak);
        if (t == 0 && c.mapped && c.on) {
            // Old maps already contain their effects. New maps keep the
            // unmodified samples so turning streaks off restores each byte.
            fprintf(f, "hairmap%d %d %d ", (c.tip || c.streak) ? 2 : 1, c.last.group, c.last.part);
            for (const auto& row : c.colours.px)
                for (uint32_t p : row)
                    fprintf(f, "%06x", p & 0xffffffu);
            fputc('\n', f);
        }
    }
}
bool hc_read_line(const char* line, HcSpec& into = g_cc_hair)
{
    if (!strncmp(line, "hairmap1 ", 9) || !strncmp(line, "hairmap2 ", 9)) {
        HcCol& c = into.t[0];
        if (!c.on || strlen(line) < 13 || line[9] < '0' || line[9] > '4' || line[10] != ' ' ||
            line[11] < '0' || line[11] > '4' || line[12] != ' ')
            return true;
        const char* hex = line + 13;
        if (strspn(hex, "0123456789abcdefABCDEF") != 384 || (hex[384] && hex[384] != '\r' && hex[384] != '\n'))
            return true;
        for (auto& row : c.colours.px)
            for (uint32_t& p : row) {
                unsigned x = 0;
                sscanf(hex, "%6x", &x);
                p = 0xff000000u | x;
                hex += 6;
            }
        c.last = {line[9] - '0', line[11] - '0'};
        c.mapped = true;
        if (line[7]=='1') c.tip=false, c.streak=0;
        return true;
    }
    if (strncmp(line, "haircol ", 8))
        return false;
    int t = -1, on = 0;
    HcCol c;
    int tip = 0;
    const int n = sscanf(line + 8, "%d %d %d %d %d %d %d %d %d %d", &t, &on, &c.h, &c.s, &c.v, &tip, &c.th, &c.ts, &c.tv, &c.streak);
    if (n >= 5 && t >= 0 && t < HC_N) {
        c.on = on == 1;
        c.tip = n >= 9 && tip == 1;
        if (n < 9)
            c.th = HcCol{}.th, c.ts = HcCol{}.ts, c.tv = HcCol{}.tv;
        if (n < 10)
            c.streak = 0;
        hc_clamp(c);
        into.t[t] = c;
    }
    return true;  // ours, read or not
}
float hc_strand(float x, int group, int streak)
{
    static constexpr float lift[4] = {0.f, 0.55f, -0.45f, 0.25f};
    const float a=lift[group]*(std::clamp(streak,0,100)/100.f);
    return std::clamp(a>=0 ? x+(1.f-x)*a*0.6f : x*(1.f+a),0.f,1.f);
}
// the 4 x 4 stops of a set as the screen shows them (0..1): [strand kind][root .. tip][r g b]
void hc_stops(const HcCol& c, float out[4][4][3])
{
    float root[3], tip[3];
    hc_rgb(c.h, c.s, c.v, root);
    if (c.tip)
        hc_rgb(c.th, c.ts, c.tv, tip);
    else
        memcpy(tip, root, sizeof tip);
    // strands of kind 1 and 3 are lighter, of kind 2 darker; kind 0 is the colour as picked
    for (int r = 0; r < 4; ++r)
        for (int st = 0; st < 4; ++st) {
            const float w = static_cast<float>(st) / 3.f;
            for (int ch = 0; ch < 3; ++ch) {
                const float x = root[ch] + (tip[ch] - root[ch]) * w;
                out[r][st][ch] = hc_strand(x,r,c.streak);
            }
        }
}
// the game's own mixing for the 16 colours of a ramp (0x1E74CB0), with a straight curve: the stops are mixed in linear
// light (to the power 2.4), the result goes back to screen values, rounded to a byte. Packed as R, G, B, 255.
uint32_t hc_pack(const float c[3])
{
    uint32_t px = 0xFF000000u;
    for (int ch = 0; ch < 3; ++ch) {
        const float b = std::clamp(c[ch] * 255.f + 0.5f, 0.f, 255.f);
        px |= static_cast<uint32_t>(b) << (ch * 8);
    }
    return px;
}
void hc_bake_ramp(const float stops[4][3], uint32_t px[16], uint32_t& avg)
{
    float lin[4][3], sum[3] = {};
    for (int s = 0; s < 4; ++s)
        for (int ch = 0; ch < 3; ++ch)
            lin[s][ch] = std::pow(std::clamp(stops[s][ch], 0.f, 1.f), 2.4f);
    for (int i = 0; i < 16; ++i) {
        const float v = static_cast<float>(i) / 15.f;
        const float w0 = std::clamp(3.f * v, 0.f, 1.f), w1 = std::clamp(3.f * v - 1.f, 0.f, 1.f), w2 = std::clamp(3.f * v - 2.f, 0.f, 1.f);
        float out[3];
        for (int ch = 0; ch < 3; ++ch) {
            float x = lin[0][ch] + (lin[1][ch] - lin[0][ch]) * w0;
            x += (lin[2][ch] - x) * w1;
            x += (lin[3][ch] - x) * w2;
            sum[ch] += x;
            out[ch] = std::pow(x, 1.f / 2.4f);
        }
        px[i] = hc_pack(out);
    }
    float a[3];
    for (int ch = 0; ch < 3; ++ch)
        a[ch] = std::pow(sum[ch] / 16.f, 1.f / 2.4f);
    avg = hc_pack(a);
}

void hc_unpack(uint32_t p, float out[3]);
void hc_palette(const HcCol& c, HcMapColours& out)
{
    if (c.mapped) {
        out = c.colours;
        if (!c.streak && !c.tip) return;
        float tip[3];
        hc_rgb(c.th,c.ts,c.tv,tip);
        for (int r=0;r<4;++r) for (int j=0;j<16;++j) {
            float rgb[3];
            hc_unpack(c.colours.px[r][j],rgb);
            const float w=c.tip ? j/15.f : 0.f;
            for (int ch=0;ch<3;++ch)
                rgb[ch]=hc_strand(rgb[ch]+w*(tip[ch]-rgb[ch]),r,c.streak);
            out.px[r][j]=hc_pack(rgb);
        }
        return;
    }
    float stops[4][4][3];
    hc_stops(c, stops);
    uint32_t avg = 0;
    for (int r = 0; r < 4; ++r)
        hc_bake_ramp(stops[r], out.px[r], avg);
}
void hc_unpack(uint32_t p, float out[3])
{
    for (int ch = 0; ch < 3; ++ch)
        out[ch] = ((p >> (8 * ch)) & 255) / 255.f;
}
// Anchor samples are 0, 5, 10, 15. Only reblend the intervals touching
// the edited anchor. Changing another group must never rebake the first.
void hc_paint(HcCol& c, HcPick pick, int h, int s, int v)
{
    if (pick.group < 0 || pick.group > 4 || pick.part < 0 || pick.part > 4)
        return;
    if (pick == HcPick{}) {
        c = HcCol{};
    } else {
        if (!c.mapped || c.tip || c.streak) {
            hc_palette(c, c.colours);
            c.tip=false;
            c.streak=0;
        }
        c.mapped = true;
        float rgb[3];
        hc_rgb(h, s, v, rgb);
        for (int r = 0; r < 4; ++r) {
            if (pick.group && pick.group != r + 1)
                continue;
            auto& row = c.colours.px[r];
            if (!pick.part) {
                std::fill_n(row, 16, hc_pack(rgb));
                continue;
            }
            const int i = pick.part - 1;
            float st[4][3];
            for (int a = 0; a < 4; ++a)
                hc_unpack(row[5 * a], st[a]);
            memcpy(st[i], rgb, sizeof rgb);
            uint32_t baked[16], avg = 0;
            hc_bake_ramp(st, baked, avg);
            for (int j = std::max(0, 5*i - 4); j <= std::min(15, 5*i + 4); ++j)
                row[j] = baked[j];
            row[5*i] = hc_pack(rgb);
        }
    }
    c.on = true;
    c.h = h, c.s = s, c.v = v;
    c.last = pick;
}
// Base and tips share one picker. A tip edit never rewrites the underlying
// native palette. Advanced painting bakes the current gradient once, keeping
// the global streak strength adjustable on top of the raw strand samples.
void hc_edit(HcCol& c, HcMode mode, HcPick pick, int h, int s, int v)
{
    if (mode==HcMode::Tips) {
        c.on=c.tip=true;
        c.th=h; c.ts=s; c.tv=v;
    } else if (mode==HcMode::Base) {
        if (c.mapped && c.last!=HcPick{}) {
            // After detailed work a new base should not erase the tips,
            // middle anchors or the independent colours of the other rows.
            const int strength=c.streak;
            const bool tips=c.tip;
            c.streak=0; c.tip=false;
            hc_paint(c,{0,1},h,s,v);
            c.streak=strength; c.tip=tips;
        } else {
            c.on=true; c.mapped=false; c.colours={}; c.last={};
            c.h=h; c.s=s; c.v=v;
        }
    } else {
        const int strength=c.streak;
        c.streak=0;
        hc_paint(c,pick,h,s,v);
        c.streak=strength;
    }
    hc_clamp(c);
}
void hc_selected(const HcCol& c, HcPick pick, int& h, int& s, int& v)
{
    h = c.h, s = c.s, v = c.v;
    if (pick == c.last || !c.on)
        return;
    HcMapColours m;
    hc_palette(c, m);
    const uint32_t p = m.px[std::max(0, pick.group - 1)][5 * std::max(0, pick.part - 1)];
    hc_hsv(p & 255, (p >> 8) & 255, (p >> 16) & 255, h, s, v);
}

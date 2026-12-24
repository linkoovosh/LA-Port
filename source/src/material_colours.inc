// Shared wheel events have an eight-bit track number. Only 0..HC_N-1 are hair.
// File exchange is opt-in. The editor reads colour values, never a model or command.
namespace material_rgb {
// Track 18 belongs to the compact clothing wheel. Tracks 8..15 (free, between hair and stock): Garment Studio's eight
// fabric regions. Their RGB sliders use 24..47, below every other track's (stock 48..50 and up).
constexpr int stockTrack = 16, garmentTrack = 17, irisTrack = 19, first = 24, limit = 96, studioFirst = 8, studioCount = 8;
static_assert(HC_N <= studioFirst && studioFirst + studioCount <= stockTrack && first + limit <= 128);
constexpr int slider = 956, next = 957, previous = 958, save = 959;
struct Colour;
Colour* studioColour(int region);  // garment_studio.inc (nullptr: that region's wheel is not open)

struct Colour {
    int base = 0x808080, rgb = base;
    int h = 0, s = 0, v = 50;
    bool edited = false;

    void read(int value)
    {
        rgb = value;
        const int r = rgb >> 16, g = rgb >> 8 & 255, b = rgb & 255;
        const int mx = std::max({r, g, b}), d = mx - std::min({r, g, b});
        if (d) {
            const double sector = mx == r ? double(g-b)/d : mx == g ? 2.+double(b-r)/d : 4.+double(r-g)/d;
            h = (int(std::lround(60 * sector)) + 360) % 360;
        }
        if (mx) s = int(std::lround(100. * d / mx));
        v = int(std::lround(100. * mx / 255));
    }
    void reset() { h = s = 0; read(base); edited = false; }
    void draw(CcView& view, const std::string& name, int track) const
    {
        cc_row(view, 4, name, A_NONE, track);
        auto& row = view.rows.back();
        row.pic = 30;
        row.key = rgb;
        row.var = std::to_string(h) + "," + std::to_string(s) + "," + std::to_string(v) + ",1";
        for (int i = 0; i < 3; ++i) {
            const int shift = 16 - 8*i, x = rgb >> shift & 255, def = base >> shift & 255;
            cc_row_slider(view, i == 0 ? "Red" : i == 1 ? "Green" : "Blue", std::to_string(x),
                          float(x), 0, 255, float(def), x != def, slider, track * 3 + i);
            auto& bar = view.rows.back();
            bar.pic = 61 + i;
            bar.key = rgb;
        }
    }
};

#ifndef MODMEE_LOCAL_GARMENTS
Colour* studioColour(int) { return nullptr; }  // (builds without Garment Studio)
#endif

struct Entry {
    std::string name, key;
    Colour colour;
};
struct Session {
    std::string ticket;
    std::vector<Entry> entries;
    int current = 0;
    bool sent = false, stockCopy = false, profile = false;
};
Session session;
Colour stock, garment;
Colour irisColour;      // iris_live.inc: F5 Face iris colour
bool irisOpen = false;  // iris_live.inc drew its wheel on this page
bool garmentPage = false;
int garmentHost = P_WHO;
bool clothes() { return cc_is_wd(g_cc.page) && (cc_wd_index(g_cc.page) == 3 || cc_wd_index(g_cc.page) == 4); }
bool garmentActive() { return garmentPage && garmentHost == g_cc.page && (g_cc.page == P_WHO || clothes()); }
bool matching = false;
bool owns(int track)
{
    return track == stockTrack || track == garmentTrack || track == irisTrack || (track >= first && track < first + limit) ||
           (track >= studioFirst && track < studioFirst + studioCount);
}

// Only a dedicated iris material or a user-defined Iris mask is editable on Face.
// Never infer iris coverage from an eye or head texture.
bool iris(const Entry& item)
{
    auto label=item.name.substr(0,item.name.find_first_of(" (_-"));
    for(auto& c:label) if(c>='A' && c<='Z') c+=32;
    return label=="iris" || label=="irises";
}
bool visible(const Entry& item)
{
    if (g_cc.page == P_WHO) return !session.profile;
    return g_cc.page == P_FACE && iris(item);
}
bool materialPage()
{
    return size_t(session.current) < session.entries.size() && visible(session.entries[session.current]);
}

Colour* target(int track)
{
    if (g_cc.cmp) return nullptr;
    if (track >= studioFirst && track < studioFirst + studioCount) return g_pe.on ? nullptr : studioColour(track - studioFirst);
    if (track == garmentTrack) return garmentActive() ? &garment : nullptr;
    if (track == irisTrack) return irisOpen && g_cc.page == P_FACE && !g_pe.on ? &irisColour : nullptr;
    if (g_pe.on || garmentActive()) return nullptr;
    if (track == stockTrack) {
        if (!cc_is_wd(g_cc.page) || !clothcolour_available(g_clothcolour.kind) ||
            g_wd_sel[cc_wd_index(g_cc.page)] != g_clothcolour.kind ||
            g_clothcolour.who != g_cc_who || g_clothcolour.cross != g_wear_cross) return nullptr;
        return &stock;
    }
    if (!materialPage() || session.sent || track != first + session.current ||
        size_t(session.current) >= session.entries.size()) return nullptr;
    return &session.entries[session.current].colour;
}

void wheel(int track, int h, int s, int v, bool reset = false)
{
    auto* col = target(track);
    if (!col || h < 0 || h > 359 || s < 0 || s > 100 || v < 0 || v > 100) return;
    if (track == stockTrack) matching = !reset;
    if (reset) { col->reset(); return; }
    col->edited = true;
    col->h = h;
    col->s = s;
    col->v = v;
    const auto c = su_hsv(float(h), float(s)/100, float(v)/100);
    col->rgb = int(std::lround(c.r*255))*65536 + int(std::lround(c.g*255))*256 + int(std::lround(c.b*255));
}

void channel(int arg, bool drag, float pos, int step, bool reset)
{
    if (arg < 0 || !std::isfinite(pos)) return;
    auto* col = target(arg / 3);
    if (!col) return;
    const int shift = 16 - 8 * (arg % 3), old = col->rgb >> shift & 255;
    const int value = reset ? col->base >> shift & 255 :
        drag ? int(std::lround(std::clamp(pos, 0.f, 1.f)*255)) : std::clamp(old + std::clamp(step, -255, 255), 0, 255);
    col->read((col->rgb & ~(255 << shift)) | (value << shift));
    col->edited = !reset || col->rgb != col->base;
    if (arg / 3 == stockTrack) matching = true;
}

Session load(const std::filesystem::path& folder)
{
    Session result;
    const auto path = folder / "modmee_materials.tsv";
    std::error_code ec;
    if (std::filesystem::file_size(path, ec) > 8192 || ec) return {};
    std::ifstream input(path);
    std::string line;
    if (!std::getline(input, result.ticket) || result.ticket.size() != 32 ||
        result.ticket.find_first_not_of("0123456789abcdef") != std::string::npos) return {};
    while (std::getline(input, line)) {
        if (line == "@stock" && !result.stockCopy && result.entries.empty()) {
            result.stockCopy = true;
            continue;
        }
        if (line.size() < 8 || line.size() > 59 || line[6] != '\t' || result.entries.size() >= limit ||
            line.find_first_not_of("0123456789ABCDEF") != 6 ||
            !std::all_of(line.begin()+7, line.end(), [](char c) { return c >= 32 && c <= 126 && c != '|'; })) return {};
        Entry item;
        item.name = line.substr(7);
        if (std::from_chars(line.data(), line.data()+6, item.colour.base, 16).ec != std::errc{}) return {};
        item.colour.reset();
        result.entries.push_back(item);
    }
    if (!input.eof() || result.entries.empty()) return {};
    return result;
}

bool publish(const std::filesystem::path& folder, const Session& edit)
{
    const auto original = load(folder);
    if (edit.sent || edit.stockCopy != original.stockCopy || edit.ticket.empty() || edit.ticket != original.ticket ||
        edit.entries.size() != original.entries.size()) return false;
    std::string content = edit.ticket + "\n";
    for (size_t i = 0; i < edit.entries.size(); ++i) {
        const auto& e = edit.entries[i];
        if (e.name != original.entries[i].name || e.colour.base != original.entries[i].colour.base) return false;
        // A white multiplier on a red map is different from explicitly dyeing
        // it white. An untouched or reset entry leaves the original map alone.
        if (e.colour.edited) {
            char hex[9];
            snprintf(hex, sizeof hex, "%06X\n", unsigned(e.colour.rgb));
            content += hex;
        } else content += "-\n";
    }
    const auto dest = folder / ("modmee_rgb_" + edit.ticket + ".txt");
    const auto tmp = folder / ("modmee_rgb_" + edit.ticket + ".tmp");
    std::error_code ec;
    if (std::filesystem::exists(dest, ec) || ec) return false;
#ifdef _WIN32
    FILE* file = _wfopen(tmp.c_str(), L"wbx");
#else
    FILE* file = fopen(tmp.c_str(), "wbx");
#endif
    if (!file) return false;
    const bool full = fwrite(content.data(), 1, content.size(), file) == content.size();
    if (fclose(file) == 0 && full) {
        std::filesystem::rename(tmp, dest, ec);
        if (!ec) return true;
    }
    std::filesystem::remove(tmp, ec);
    return false;
}

// A shared profile holds only a map key, an optional hex value and a label.
// A one-time export request takes priority over the local profile.
Session shared(const std::filesystem::path& folder)
{
    Session result;
    const auto path = folder / "modmee_shared.tsv";
    std::error_code ec;
    if (std::filesystem::file_size(path, ec) > 4096 || ec) return {};
    std::ifstream input(path);
    std::string line;
    if (!std::getline(input, line) || line != "Modmee shared RGB 1") return {};
    result.stockCopy = true;
    result.ticket = line + "\n";
    while (std::getline(input, line)) {
        if (line.size() < 20 || line.size() > 76 || result.entries.size() >= 16 ||
            line.find_first_not_of("0123456789abcdef") != 16 || line[16] != '\t') return {};
        const auto tab = line.find('\t', 17);
        if (tab != 18 && tab != 23) return {};
        Entry item;
        item.key = line.substr(0, 16);
        item.name = line.substr(tab+1);
        if (item.name.size()>52 || (item.name.find("Iris ")!=0 && item.name.find("Fabric ")!=0) ||
            !std::all_of(item.name.begin(), item.name.end(), [](char c){return c>=32 && c<=126 && c!='|';}) ||
            std::any_of(result.entries.begin(), result.entries.end(), [&](const Entry& e){return e.key==item.key;}))
            return {};
        item.colour.reset();
        if (tab == 23) {
            int x = 0;
            if (line.find_first_not_of("0123456789ABCDEF",17) != tab ||
                std::from_chars(line.data()+17,line.data()+23,x,16).ec != std::errc{}) return {};
            item.colour.read(x);
            item.colour.edited = true;
        } else if (line[17] != '-') return {};
        result.entries.push_back(item);
        result.ticket += line + "\n";
    }
    if (!input.eof() || result.entries.empty()) return {};
    result.profile = true;
    return result;
}

bool saveProfile(const std::filesystem::path& folder, Session& edit)
{
    if (!edit.profile || edit.ticket != shared(folder).ticket || !load(folder).ticket.empty()) return false;
    std::string data = "Modmee shared RGB 1\n";
    for (const auto& item : edit.entries) {
        char hex[8];
        snprintf(hex, sizeof hex, "%06X", unsigned(item.colour.rgb));
        data += item.key + "\t" + (item.colour.edited ? hex : "-") + "\t" + item.name + "\n";
    }
    const auto tmp = folder / "modmee_shared.tmp";
#ifdef _WIN32
    FILE* file = _wfopen(tmp.c_str(), L"wbx");
#else
    FILE* file = fopen(tmp.c_str(), "wbx");
#endif
    if (!file) return false;
    const bool full = fwrite(data.data(), 1, data.size(), file) == data.size();
    std::error_code ec;
    if (fclose(file)==0 && full && shared(folder).ticket == edit.ticket) {
        std::filesystem::rename(tmp, folder / "modmee_shared.tsv", ec);
        if (!ec) {
            edit.ticket = data;
            return true;
        }
    }
    std::filesystem::remove(tmp,ec);
    return false;
}

void rows(CcView& view)
{
    static uint64_t due = 0;
    if (GetTickCount64() >= due) {
        due = GetTickCount64() + 500;
        auto fresh = load(g_dir);
        if (fresh.ticket.empty()) fresh = shared(g_dir);
        if (fresh.ticket != session.ticket) session = std::move(fresh);
    }
    if (session.sent || session.entries.empty()) return;
    const bool eyes = g_cc.page == P_FACE;
    if (g_pe.on || g_cc.cmp || garmentActive()) return;
    auto begin = session.entries.begin(), end = session.entries.end();
    auto firstVisible = std::find_if(begin, end, visible);
    if (firstVisible == end) return;
    if (!materialPage()) session.current = int(firstVisible - begin);
    const bool pack = session.stockCopy;
    if (session.profile) {
        cc_row(view, 2, "SHARED IRIS RGB");
        cc_row(view, 4, "Everyone using this map. Apply the profile before the next launch.");
    } else {
    cc_row(view, 2, pack ? (eyes ? "STOCK IRIS RGB - EXPORT" : "STOCK TEXTURE RGB - EXPORT")
                         : (eyes ? "IMPORTED IRIS RGB" : "IMPORTED MATERIALS"));
    cc_row(view, 4, pack ? "Shared map. Affects matching people after installation. No live preview."
                         : "Edits a GLB copy. Choose a material or masked region, then export.");
    }
    const auto count = std::count_if(begin, end, visible);
    if (count > 1) {
        const auto position = std::count_if(begin, begin + session.current, visible) + 1;
        cc_row(view, 0, "Next material", next, 0, std::to_string(position) + " / " + std::to_string(count));
        cc_row(view, 0, "Previous material", previous);
    }
    const auto& item = session.entries[session.current];
    item.colour.draw(view, item.name, first + session.current);
    if (session.profile)
        cc_row(view, 0, "Save shared colours", save, 0, item.colour.edited ? "Custom" : "Original");
    else if (std::any_of(session.entries.begin(), session.entries.end(), [](const auto& e) { return e.colour.edited; }))
        cc_row(view, 0, "Export colours", save, 0, pack ? "Write texture copy" : "Write GLB copy");
}

void press(int action)
{
    if (!materialPage() || g_pe.on || g_cc.cmp || session.sent || session.entries.empty()) return;
    if (action == save) {
        if (session.profile) {
            g_cc_note = saveProfile(g_dir, session) ? "Profile saved. Apply before launching again." : "Profile changed or busy. Check the file.";
            return;
        }
        session.sent = publish(g_dir, session);
        g_cc_note = session.sent ? "Colours sent. Check the export tool for the output file." : "Could not export. Check the GLB session.";
    } else if (action == next || action == previous) {
        const int n = int(session.entries.size());
        for(int i=0;i<n;i++) {
            session.current = (session.current + (action == next ? 1 : n-1)) % n;
            if (materialPage()) break;
        }
    }
}
}  // namespace material_rgb

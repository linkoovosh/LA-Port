// An imported garment made ready before it is put on (0.42.3, import_steps=1). Read inside local_garment.inc, in namespace ai.
//
// Until 0.42.2 the tick that put a garment on did everything at once: it read and checked the kit's files, checked or wrote the
// copy of its picture, walked every piece of the game's list for the names in use and copied three model files. The game stood
// still for it: 49 to 80 ms per garment in the runs of 23 Dec 2026. Only the last step needs the game. The rest is done from the
// press of Wear on, while F5 is still open:
//
//   files   beside the game (g_prep)       the kit's two texts, the head of each file, the list of hosts, the garment's picture
//   names   on the script thread, sliced   the names the game's list points at (SLICE ms a tick, the game's lock for that long)
//   copies  beside the game (g_prep)       a new live folder with the three files under the name of the host that is free
//
// add() then takes what was made and does the game's part: picture and name, bind, swap, insert, wear. It decides everything
// again: the host by the same gates, the list by asking each piece whether it still has the states it had. What does not hold
// any more (the kit was saved again, the host is taken) add() does by itself as before. Nothing in here calls the game except
// for the list's lock. A folder no file of which the game was given goes again when nobody wears the garment after all.
namespace ahead {

constexpr double SLICE = 1.0;      // ms a tick for the names
constexpr int MOST_TICKS = 600;    // (over 10 s) after that add() does all of it, as before
constexpr double FORGET = 60.0;    // s: nobody asked for a kit any more / the names are walked again

// One question to the system: what the kit's folder holds. Another text means that it was saved again.
std::string stamp(const std::filesystem::path& dir)
{
    std::vector<std::string> l;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e1, e2;
        const auto size = it->file_size(e1);
        const auto time = it->last_write_time(e2);
        l.push_back(mgs::u8(it->path().filename()) + " " + (e1 ? std::string("-") : std::to_string(size)) + " " +
                    (e2 ? std::string("-") : std::to_string(time.time_since_epoch().count())));
    }
    std::sort(l.begin(), l.end());
    std::string s;
    for (const auto& x : l)
        s += x + "\n";
    return s;
}

struct Files {  // made beside the game; read by the script thread once done is set
    std::string stamp, man, why, bad;  // the folder as it was read; manifest.txt; why there is no plan; the file that is not taken
    std::vector<PItem> plan;
    std::vector<Host> hosts;
    bool plan_ok = false, has_picture = false;
    garment_picture::Checked picture;
    std::atomic<bool> done{false};
};
struct Copies {
    struct One {
        std::string base;
        Host host;
        bool ok = false;
        std::string why;
    };
    std::filesystem::path live;  // the new folder (empty: it could not be made)
    std::vector<One> of;         // one for each file set of the garment
    std::atomic<bool> done{false};
};
struct Done {  // (also when something was thrown on the way: then what is there counts)
    std::atomic<bool>& flag;
    ~Done() { flag = true; }
};

// The names the list points at (refs_read), a slice at a time.
struct Names {
    std::unordered_set<uint64_t> in_use;
    std::vector<std::pair<uintptr_t, uint32_t>> seen;  // each piece's states as they were read: where, how many
    double at = -1, sliced = -1;                       // when it was through; the tick of the last slice
    int slices = 0;

    static std::pair<uintptr_t, uint32_t> states(uintptr_t piece)
    {
        std::pair<uintptr_t, uint32_t> s{0, 0};
        if (!rd(piece + 0x10, s.first) || !rd(piece + 0x08, s.second))
            s = {0, 0};
        return s;
    }
    bool walk(const WdSlice& slice)
    {
        if (at >= 0)
            return true;
        if (sliced == g_now)
            return false;  // (another garment had this tick's slice)
        sliced = g_now;
        const Lock lk;
        Cat c;
        if (!lk.held || !cat_read(c))
            return false;
        ++slices;
        while (seen.size() < c.cnt) {
            const uintptr_t p = c.dense + seen.size() * ITEM;
            seen.push_back(states(p));
            refs_item(p, in_use);
            if (!(seen.size() & 31) && slice.expired())
                return false;
        }
        at = g_now;
        return true;
    }
    // At the moment they are used: every piece that is new or has other states than before is read again.
    bool current(uint32_t* items, int* again)
    {
        *again = 0;
        const Lock lk;
        Cat c;
        if (at < 0 || !lk.held || !cat_read(c))
            return false;
        *items = c.cnt;
        seen.resize(c.cnt, {0, 0});
        for (uint32_t i = 0; i < c.cnt; ++i) {
            const uintptr_t p = c.dense + size_t(i) * ITEM;
            if (const auto now = states(p); now != seen[i])
                seen[i] = now, refs_item(p, in_use), ++*again;
        }
        return true;
    }
} g_names;

struct Kit {
    std::filesystem::path dir;
    bool only_picture = false;  // it is in the game's list already: its picture is looked at again, nothing else
    std::shared_ptr<Files> files;
    std::shared_ptr<Copies> copies;
    double since = 0, asked = 0;
    int ticks = 0;
    bool through = false;  // nothing to wait for any more
    bool given = false;    // the game was given a file of its folder: the folder stays, as every live folder

    Kit() = default;
    Kit(const Kit&) = delete;
    Kit& operator=(const Kit&) = delete;
    const Copies::One* copy(const std::string& base) const
    {
        if (through && copies && copies->done)
            for (const auto& o : copies->of)
                if (o.ok && o.base == base)
                    return &o;
        return nullptr;
    }
};
std::vector<std::shared_ptr<Kit>> g_kits;  // (in the order they were asked for)

void unmake(const Copies& c)
{
    std::error_code ec;
    if (c.live.empty())
        return;
    for (const auto& o : c.of)
        for (const char* lod : LOD3)
            std::filesystem::remove(c.live / (o.host.stem + lod + ".zdd"), ec);
    std::filesystem::remove(c.live, ec);  // (only when nothing else is in it)
}
void leave(const Kit& k)
{
    if (const auto c = k.copies; c && !k.given)
        if (!g_prep.give([c] { unmake(*c); }) && c->done)  // (after the copies: one job at a time, in order)
            unmake(*c);
}

void read(Files& f, const std::filesystem::path& dir, const std::filesystem::path& mine, const std::filesystem::path& core, bool picture, bool only_picture)
{
    f.stamp = stamp(dir);
    std::error_code ec;
    f.has_picture = picture && std::filesystem::exists(dir / mgs::picnote::NOTE_NAME, ec);
    if (f.has_picture)
        f.picture = garment_picture::check(dir);
    if (only_picture)
        return;
    f.plan_ok = plan_read(dir, f.plan, f.why);
    f.man = sc_read_file(dir / L"manifest.txt");
    if (f.plan.size() == 1)
        f.bad = files_bad(dir, f.plan.front(), f.man);
    f.hosts = hosts_in(mine, core);
}
void copy(Copies& c, const std::filesystem::path& dir, const std::string& name, const std::string& tag, const std::string& man, bool joaat_too)
{
    c.live = live_folder(dir, name, tag);
    if (c.live.empty())
        return;
    for (auto& o : c.of) {
        Gates g;
        o.ok = true;
        for (int i = 0; i < 3 && o.ok; ++i)
            o.ok = host_file(dir, c.live, man, o.base, o.host.stem, i, joaat_too, g, o.why);
    }
}

std::shared_ptr<Kit> find(const std::filesystem::path& dir)
{
    for (const auto& k : g_kits)
        if (k->dir == dir)
            return k;
    return nullptr;
}

// one tick's step of one kit
void step(Kit& k)
{
    if (k.through)
        return;
    if (++k.ticks > MOST_TICKS) {
        logf("additem: %s was not made ready in %.1f s - it goes on in one step", mgs::u8(k.dir.filename()).c_str(), g_now - k.since);
        k.through = true;
        return;
    }
    if (!k.only_picture && g_names.at >= 0 && g_now - g_names.at > FORGET && !k.copies)
        g_names = {};
    const bool names = k.only_picture || g_names.walk(WdSlice{wd_ms, wd_ms() + tick_room(SLICE, tick_spent(), g_cfg.one_budget)});
    if (!k.files->done)
        return;
    const Files& f = *k.files;
    // what is wrong with it add() finds and says as before
    if (k.only_picture || !f.plan_ok || f.plan.size() != 1 || !f.bad.empty() || (f.has_picture && !f.picture.ok)) {
        k.through = true;
        return;
    }
    if (!names)
        return;
    if (!k.copies) {
        std::vector<std::string> bases;
        std::string why;
        auto c = std::make_shared<Copies>();
        std::unordered_set<std::string> taken;  // hosts the garments before this one were made ready for
        for (const auto& o : g_kits)
            if (o.get() != &k && o->copies)
                for (const auto& x : o->copies->of)
                    taken.insert(x.host.stem);
        if (files_bases(f.plan.front(), bases, why))
            for (const auto& b : bases)
                for (const auto& h : f.hosts)
                    if (!taken.count(h.stem) && !host_gate(h, f.plan.front().sex, g_names.in_use)) {
                        taken.insert(h.stem);
                        c->of.push_back({b, h, false, {}});
                        break;
                    }
        const auto files = k.files;
        const auto dir = k.dir;
        std::string name;
        try {
            name = kit_name_of(dir);
        } catch (const std::exception&) {  // (a name this Windows cannot spell: add() says it)
            c->of.clear();
        }
        const bool joaat_too = g_cfg.additem_host_joaat;
        if (c->of.empty() || !g_prep.give([c, files, dir, name, joaat_too] {
                const Done d{c->done};
                copy(*c, dir, name, files->plan.front().tag, files->man, joaat_too);
            })) {
            k.through = true;
            return;
        }
        k.copies = c;
        return;
    }
    if (!k.copies->done)
        return;
    k.through = true;
    std::string hosts;
    for (const auto& o : k.copies->of)
        hosts += (hosts.empty() ? "" : ", ") + o.base + " as " + o.host.stem + (o.ok ? "" : " (NOT: " + o.why + ")");
    logf("additem: %s was made ready beside the game in %.2f s: %zu names in use (%d slices of %.0f ms), %s%s", mgs::u8(k.dir.filename()).c_str(),
         g_now - k.since, g_names.in_use.size(), g_names.slices, SLICE, hosts.c_str(), f.has_picture ? ", its picture" : "");
}

// A garment is to be put on: may add() go on now? The first question starts the work. Always yes with import_steps=0 and
// where there is no thread for it.
bool want(const std::filesystem::path& dir, uint32_t item)
{
    if (!g_cfg.import_steps || !g_cfg.additem)
        return true;
    auto k = find(dir);
    if (!k) {
        k = std::make_shared<Kit>();
        const Added* a = added(item);
        k->dir = dir, k->since = g_now, k->files = std::make_shared<Files>(), k->only_picture = a && a->in_cat;
        const auto f = k->files;
        const auto mine = imp::kit_dir(), core = g_dir / L"modmee_core";
        const bool picture = g_cfg.garment_picture, only = k->only_picture;
        if (!g_prep.give([f, dir, mine, core, picture, only] {
                const Done d{f->done};
                read(*f, dir, mine, core, picture, only);
            }))
            return true;
        g_kits.push_back(k);
    }
    k->asked = g_now;
    return k->through;
}
// every tick (ai_tick)
void tick()
{
    for (size_t i = 0; i < g_kits.size();) {
        step(*g_kits[i]);
        if (g_now - g_kits[i]->asked > FORGET) {
            leave(*g_kits[i]);
            g_kits.erase(g_kits.begin() + static_cast<ptrdiff_t>(i));
        } else
            ++i;
    }
    if (g_kits.empty() && !g_names.seen.empty() && (g_names.at < 0 || g_now - g_names.at > FORGET))
        g_names = {};
}
// What was made of a kit, for the one put-on that uses it (nullptr: nothing, or its folder was changed since).
std::shared_ptr<Kit> take(const std::filesystem::path& dir)
{
    auto k = find(dir);
    if (!k)
        return nullptr;
    g_kits.erase(std::find(g_kits.begin(), g_kits.end(), k));
    if (k->through && !k->only_picture && k->files->done && (!k->copies || k->copies->done) && k->files->stamp == stamp(dir))
        return k;
    leave(*k);
    return nullptr;
}
// The picture of a garment that is in the game's list already (listed() asks for it again).
const garment_picture::Checked* picture(const std::filesystem::path& dir)
{
    const auto k = find(dir);
    return k && k->files->done && k->files->has_picture && k->files->stamp == stamp(dir) ? &k->files->picture : nullptr;
}
// core_shutdown, after g_prep's thread has ended
void stop()
{
    for (const auto& k : g_kits)
        if (k->copies && !k->given)
            unmake(*k->copies);
    g_kits.clear();
    g_names = {};
}

}  // namespace ahead

// lookapi.inc - LinkoArts' fork of Modmee (GPL-3.0-or-later, like Modmee itself): a way in for another mod to put a
// saved character on, and to have the one on now written out, in the very text of a saved character's file.
//
// Why: LinkoArts' online keeps each player's paid looks on its server as Modmee's own text and lets them be worn again
// from its menu. Modmee had no way in from outside: Enter on 'Saved characters' was the only road to cc_slot_load.
//
// How another mod finds it: the core is loaded from a copy (live_<ticks>.dll) and swapped while the game runs, so not
// by its name. core_init puts the table's address in the process's environment variable MODMEE_LOOK_API ("%p" hex),
// core_shutdown takes it away. Read the variable before every call; check `magic`, `version` and `size`.
//
// Every request is queued and carried out on the mod's own tick (lookapi::tick, inside on_tick's lock), by the same
// path as Enter on a saved character (cc_wear_path). A request gives a ticket; `poll` says how it went:
//   0 not yet, 1 done; for current_text the text is copied into `out` (at most `cap` bytes, `*len` the whole length);
//  -1 bad arguments, -2 the text too long, -3 not carried out in time (no character in play, a loading screen),
//  -4 another story character is played now (put on only the played one's), -5 its body preset or head is not there,
//  -6 a file could not be written or read, -7 no such ticket (or it was already taken).
// A finished ticket's result is kept until polled with a non-null `len` (or for 120 s).

namespace lookapi {

constexpr uint64_t MAGIC = 0x314950414B4F4F4Cull;  // "LOOKAPI1"
constexpr uint32_t VERSION = 1;
constexpr size_t MOST_TEXT = 256 * 1024;
constexpr double WAIT = 30.0;   // how long a request waits for a character in play
constexpr double KEEP = 120.0;  // how long a result waits to be taken

struct Table {
    uint64_t magic;
    uint32_t version;
    uint32_t size;
    // `who`: the story character the look is for (joaat "player_lucia" 0xD058819F, "player_jason" 0x072B3FF4).
    int32_t(__cdecl* wear_text)(uint32_t who, const char* text, uint32_t len);
    int32_t(__cdecl* current_text)(uint32_t who);
    int32_t(__cdecl* poll)(int32_t ticket, char* out, uint32_t cap, uint32_t* len);
};

struct Request {
    int32_t ticket = 0;
    bool wear = false;
    uint32_t who = 0;
    std::string text;
    double asked = -1;  // g_now when first seen by the tick
};

struct Result {
    int32_t state = 0;
    std::string text;
    double at = 0;
};

std::mutex g_mx;
std::deque<Request> g_queue;
std::map<int32_t, Result> g_done;
int32_t g_next = 1;

int32_t enqueue(Request r)
{
    std::lock_guard<std::mutex> lock(g_mx);
    if (g_next <= 0) g_next = 1;
    r.ticket = g_next++;
    const int32_t t = r.ticket;
    g_queue.push_back(std::move(r));
    return t;
}

bool story_who(uint32_t who) { return who == PERSCHAR_LUCIA || who == PERSCHAR_JASON; }

int32_t __cdecl wear_text(uint32_t who, const char* text, uint32_t len)
{
    if (!text || !len || !story_who(who)) return -1;
    if (len > MOST_TEXT) return -2;
    if (memchr(text, 0, len)) return -1;
    Request r;
    r.wear = true;
    r.who = who;
    r.text.assign(text, len);
    return enqueue(std::move(r));
}

int32_t __cdecl current_text(uint32_t who)
{
    if (!story_who(who)) return -1;
    Request r;
    r.who = who;
    return enqueue(std::move(r));
}

int32_t __cdecl poll(int32_t ticket, char* out, uint32_t cap, uint32_t* len)
{
    std::lock_guard<std::mutex> lock(g_mx);
    auto it = g_done.find(ticket);
    if (it == g_done.end()) {
        for (const auto& q : g_queue)
            if (q.ticket == ticket) return 0;
        return -7;
    }
    const int32_t state = it->second.state;
    if (out && cap) {
        const size_t n = std::min<size_t>(cap, it->second.text.size());
        memcpy(out, it->second.text.data(), n);
    }
    if (len) {
        *len = static_cast<uint32_t>(it->second.text.size());
        g_done.erase(it);  // taken
    }
    return state;
}

const Table g_table{MAGIC, VERSION, sizeof(Table), &wear_text, &current_text, &poll};

void finish(int32_t ticket, int32_t state, std::string text = {})
{
    std::lock_guard<std::mutex> lock(g_mx);
    g_done[ticket] = Result{state, std::move(text), g_now};
}

std::filesystem::path scratch(const wchar_t* name)
{
    std::error_code ec;
    std::filesystem::create_directories(g_dir / L"modmee_saved", ec);
    return g_dir / L"modmee_saved" / name;
}

bool write_all(const std::filesystem::path& file, const std::string& text)
{
    FILE* f = _wfopen(file.c_str(), L"wb");
    if (!f) return false;
    const bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    fclose(f);
    return ok;
}

bool read_all(const std::filesystem::path& file, std::string& text)
{
    FILE* f = _wfopen(file.c_str(), L"rb");
    if (!f) return false;
    char buf[8192];
    size_t n;
    text.clear();
    while ((n = fread(buf, 1, sizeof buf, f)) > 0 && text.size() <= MOST_TEXT) text.append(buf, n);
    fclose(f);
    return text.size() <= MOST_TEXT;
}

// A look's text holds everything that is on. A saved character of Modmee's only holds what was picked in the editor:
// the shirt the game itself had put on, or no hat, is not in it, and on another PC (or after the game changed the clothes)
// something else would be there. So what is worn and not picked is written as picked, and an empty place as taken off;
// not what comes with the person the look sits on: that person brings it. A piece of theirs that is not on (another top
// is worn in place of their shirt) is taken off, and said so: else it is missed for ever after.
WearSet pinned(WearSet set, const std::vector<Item>& worn, const std::vector<Item>& source)
{
    if (worn.empty()) return set;
    for (int k = 0; k < WD_N; ++k) {
        if (set.has(k)) continue;
        auto on = wd_worn_in(worn, k);
        const bool bare = on.empty();
        std::erase_if(on, [&](const Item& i) { return wd_item_in(source, i.h); });
        if (!on.empty()) set.kinds[k] = std::move(on);
        else if (bare && wd_can_none(k) && k != 38 && k != 30 && k != 42) set.kinds[k] = {};
    }
    return set;
}
// A person's own pieces that should be on and are not. What a picked piece is worn in place of is not missed, also when
// the text does not say it is off (one written before texts said so).
std::vector<Item> theirs_missing(const std::vector<Item>& source, const std::vector<Item>& worn, const WearSet& set)
{
    std::vector<Item> out;
    const auto keeps = wd_merge(source, set);
    for (const Item& i : source)
        if (wd_item_in(keeps, i.h) && !wd_item_in(worn, i.h)) out.push_back(i);
    return out;
}
// Of what kind a person's own piece is, is known by its place on the body, and the places are read again when the person
// has come into memory: before that their shirt is no shirt, and the text would say that none is worn.
bool places_unread()
{
    if (g_wd_unavailable) return false;
    wd_refresh_equipped(exists(g_subj.h) ? capture(g_subj.h) : capture(real_player_ped()));
    if (cc_look_now() != -1) wd_refresh_equipped(g_cc_who == PERSCHAR_JASON ? g_ol.items : g_src_items);
    return g_wd_refresh;
}
bool whole_text(const wchar_t* name, std::string& text)
{
    const auto worn = exists(g_subj.h) ? capture(g_subj.h) : capture(real_player_ped());
    const WearSet all = pinned(su_wear_for_file(), worn, cc_look_now() == -1 ? std::vector<Item>{} : g_cc_who == PERSCHAR_JASON ? g_ol.items : g_src_items);
    const auto file = scratch(name);
    g_file_set = &all;
    const bool ok = cc_save_to(file, true);  // (a piece only being tried on is not part of it: su_wear_for_file)
    g_file_set = nullptr;
    const bool got = ok && read_all(file, text);
    std::error_code ec;
    std::filesystem::remove(file, ec);
    return got;
}

// Carries out what is queued, one request a tick, on the mod's thread inside on_tick's lock.
void tick()
{
    Request r;
    {
        std::lock_guard<std::mutex> lock(g_mx);
        for (auto it = g_done.begin(); it != g_done.end();)  // results nobody took
            it = g_now - it->second.at > KEEP || g_now < it->second.at ? g_done.erase(it) : std::next(it);
        if (g_queue.empty()) return;
        if (g_queue.front().asked < 0) g_queue.front().asked = g_now;
        r = g_queue.front();
    }
    const bool ready = !g_load_screen && real_player_ptr() && story_who(g_cc_who) && !g_cc.open;
    if (!ready) {
        if (g_now - r.asked <= WAIT && g_now >= r.asked) return;  // not now: the next tick tries again
        {
            std::lock_guard<std::mutex> lock(g_mx);
            g_queue.pop_front();
        }
        logf("look api: ticket %d not carried out in %.0f s (no character in play, a loading screen or the editor open)", r.ticket, WAIT);
        finish(r.ticket, -3);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_mx);
        g_queue.pop_front();
    }
    if (r.who != g_cc_who) {
        logf("look api: ticket %d is for %08x, %08x is played", r.ticket, r.who, g_cc_who);
        finish(r.ticket, -4);
        return;
    }
    if (r.wear) {
        const auto file = scratch(L"linkoarts_wear.txt");
        if (!write_all(file, r.text)) {
            finish(r.ticket, -6);
            return;
        }
        const bool on = cc_wear_path(file, "Your saved look");
        if (on) gt_handed_over(r.who), cc_touch();
        std::error_code ec;
        std::filesystem::remove(file, ec);
        logf("look api: ticket %d, a look of %zu bytes %s", r.ticket, r.text.size(), on ? "put on" : "refused (body preset or head)");
        finish(r.ticket, on ? 1 : -5);
        return;
    }
    // The one on now, as a saved character's file is written (with the person it sits on).
    std::string text;
    const bool ok = whole_text(L"linkoarts_current.txt", text);
    logf("look api: ticket %d, the look on now written out (%zu bytes)%s", r.ticket, text.size(), ok ? "" : " - could not be read");
    finish(r.ticket, ok ? 1 : -6, ok ? std::move(text) : std::string());
}

// core_init: the table's address in MODMEE_LOOK_API; core_shutdown: taken away, what waits refused.
void publish()
{
    char v[32];
    snprintf(v, sizeof v, "%p", static_cast<const void*>(&g_table));
    SetEnvironmentVariableA("MODMEE_LOOK_API", v);
    logf("look api: version %u at %s (MODMEE_LOOK_API)", VERSION, v);
}

void withdraw()
{
    SetEnvironmentVariableA("MODMEE_LOOK_API", nullptr);
    std::lock_guard<std::mutex> lock(g_mx);
    g_queue.clear();
    g_done.clear();
}

}  // namespace lookapi

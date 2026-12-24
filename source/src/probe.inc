// LinkoArts (fork): the outside entry tried without a window (tests only: built with LINKOARTS_PROBE, never shipped).
// plugins\linkoarts_probe.txt: a command a line, "<tag> <json>"; its answers go to linkoarts_probe_out.txt, "<tag> <json>".
// Not JSON: "<tag> state", "<tag> clock <hour>", "<tag> fps" (frames since the last one asked: their number, mean and worst ms).
namespace probe {
size_t g_at = 0;
double g_next = 0, g_alive = 0;
int g_frames = 0;
double g_ms = 0, g_worst = 0;
std::map<int32_t, std::string> g_out;
void say(const std::string& tag, const std::string& text)
{
    if (FILE* f = _wfopen((g_dir / L"linkoarts_probe_out.txt").c_str(), L"ab")) {
        fprintf(f, "%s %s\n", tag.c_str(), text.c_str());
        fclose(f);
    }
}
// What the look has to live through: into the nearest free car and off, out of it, dead. "where": where the played one is.
std::string life(const std::string& what)
{
    const auto me = real_player_ped();
    if (!me.valid() || !exists(me)) return "{\"ok\":false,\"err\":\"nobody\"}";
    const vise::Vec3 at = coords_of(me);
    if (what == "where") {
        char b[160];
        snprintf(b, sizeof b, "{\"ok\":true,\"x\":%.1f,\"y\":%.1f,\"z\":%.1f,\"car\":%s}", at.x, at.y, at.z,
                 cc_q(0xE2DA35F466854298ULL, me) == 1 ? "true" : "false");  // IS_PED_IN_ANY_VEHICLE
        return b;
    }
    vise::NativeCall nc{};
    nc.push_handle(me);
    if (what == "leave") {
        nc.push_u32(0), nc.push_u32(0);
        return call(0xC090DDB8AFB2AB20ULL, nc) ? "{\"ok\":true}" : "{\"ok\":false}";  // TASK_LEAVE_ANY_VEHICLE
    }
    if (what == "die") {
        nc.push_u32(0), nc.push_u32(0), nc.push_u32(0), nc.push_u32(0);
        return call(0x742054EA53D89812ULL, nc) ? "{\"ok\":true}" : "{\"ok\":false}";  // SET_ENTITY_HEALTH
    }
    vise::NativeHandle car{};
    float best = 120.f * 120.f;
    pool_each(0x0ABBE8C8u, [&](uintptr_t p) {
        uint8_t t = 0;
        if (!rd(p + 0x30, t) || t != 2) return;
        const auto g = entity_guid(p);
        if (!g.valid() || !exists(g)) return;
        const auto c = coords_of(g);
        const float dx = c.x - at.x, dy = c.y - at.y, dz = c.z - at.z, d = dx * dx + dy * dy + dz * dz;
        if (d >= best || std::fabs(dz) > 6.f) return;
        vise::NativeCall seat{};
        seat.push_handle(g), seat.push_u32(static_cast<uint32_t>(-1)), seat.push_u32(0);
        if (!call(0x355B131B1FAD3E4EULL, seat) || !seat.return_bool()) return;  // IS_VEHICLE_SEAT_FREE
        best = d, car = g;
    });
    if (!car.valid()) return "{\"ok\":false,\"err\":\"no car\"}";
    nc.push_handle(car), nc.push_u32(static_cast<uint32_t>(-1));
    if (!call(0x61E3F9C208A4F29DULL, nc)) return "{\"ok\":false,\"err\":\"seat\"}";  // SET_PED_INTO_VEHICLE
    vise::NativeCall go{};
    const float speed = 14.f;
    uint32_t bits = 0;
    memcpy(&bits, &speed, sizeof bits);
    go.push_handle(me), go.push_handle(car), go.push_u32(bits), go.push_u32(786603), go.push_u32(0);
    call(0x62CC82FFB7FEBD6AULL, go);  // TASK_VEHICLE_DRIVE_WANDER
    char b[80];
    snprintf(b, sizeof b, "{\"ok\":true,\"away\":%.0f}", std::sqrt(best));
    return b;
}
// Modmee's own window, worked as its clicks and its key do: "own f5", "own state", "own page <page>", "own rows",
// "own slide <row> <0..1>", "own press <row>".
std::string own(const std::string& what)
{
    char cmd[16]{};
    int a = 0;
    float f = -1.f;
    sscanf(what.c_str(), "%15s %d %f", cmd, &a, &f);
    const std::string op = cmd;
    if (op == "f5") g_ccfake.vk = g_cfg.editor_vk, g_ccfake.key_until = g_now + 0.25;
    else if (op == "state") return std::string("{\"ok\":true,\"open\":") + (g_cc.open ? "true" : "false") + ",\"native\":" + (editapi::own_open() ? "true" : "false") + ",\"allowed\":" + (g_cfg.own_panel ? "true" : "false") + ",\"page\":" + std::to_string(g_cc.page) + "}";
    else if (!editapi::own_open()) return "{\"ok\":false,\"err\":\"closed\"}";
    else if (op == "page") g_cc.page = a, g_cc.sel = 0, g_cc.top = 0;
    else {
        std::lock_guard<std::mutex> lock(g_ccui.mx);
        const CcView& v = g_ccui.view;
        if (op == "rows") {
            std::vector<std::string> all;
            for (size_t i = 0; i < v.rows.size() && i < 400; ++i) {
                const auto& r = v.rows[i];
                all.push_back(modmee::link::Object().num("i", static_cast<long long>(i)).num("kind", r.kind).num("act", r.act).num("arg", r.arg)
                    .str("text", r.text).str("value", r.value).real("frac", r.frac).yes("on", r.on).yes("rest", r.rest).yes("piece", r.garment_pick).done());
            }
            std::string s = "{\"ok\":true,\"rows\":[";
            for (size_t i = 0; i < all.size(); ++i) s += (i ? "," : "") + all[i];
            return s + "]}";
        }
        CcEv e;
        e.type = op == "slide" ? editor_input::Slider : op == "press" ? editor_input::Press : 0;
        e.a = a, e.f = f;
        if (!e.type || !e.bind(v)) return "{\"ok\":false,\"err\":\"row\"}";
        g_ccui.ev.push_back(e);
    }
    return "{\"ok\":true}";
}
void line(const std::string& l)
{
    const size_t sp = l.find(' ');
    if (sp == std::string::npos) return;
    const std::string tag = l.substr(0, sp), what = l.substr(sp + 1);
    if (what == "state") {
        std::lock_guard<std::mutex> lock(editapi::g_state_mx);
        say(tag, editapi::g_state);
    } else if (what.rfind("clock ", 0) == 0) {
        vise::NativeCall nc;
        nc.push_u32(static_cast<uint32_t>(atoi(what.c_str() + 6))), nc.push_u32(0), nc.push_u32(0), nc.push_u32(0);
        say(tag, call(0x04D21127C5AD3A60ull, nc) ? "{\"ok\":true}" : "{\"ok\":false}");
    } else if (what == "car" || what == "leave" || what == "die" || what == "where") {
        say(tag, life(what));
    } else if (what.rfind("own ", 0) == 0) {
        say(tag, own(what.substr(4)));
    } else if (what.rfind("pitch ", 0) == 0) {
        editapi::g_head_pitch = static_cast<float>(atof(what.c_str() + 6)), editapi::g_hold = {};
        editor_pose::stop();
        say(tag, "{\"ok\":true}");
    } else if (what == "fps") {
        char b[120];
        snprintf(b, sizeof b, "{\"frames\":%d,\"mean_ms\":%.2f,\"worst_ms\":%.1f}", g_frames, g_frames ? g_ms / g_frames : 0., g_worst);
        g_frames = 0, g_ms = g_worst = 0;
        say(tag, b);
    } else if (const int32_t t = editapi::g_table.call(what.data(), static_cast<uint32_t>(what.size())); t > 0)
        g_out[t] = tag;
    else
        say(tag, "{\"ok\":false,\"err\":\"refused\",\"code\":" + std::to_string(t) + "}");
}
void tick(double dt)
{
    ++g_frames, g_ms += dt * 1000., g_worst = std::max(g_worst, dt * 1000.);
    if (g_now < g_alive) editapi::g_table.revision();  // the window that is not there still reads it
    if (g_now < g_next) return;
    g_next = g_now + 0.05;
    for (auto it = g_out.begin(); it != g_out.end();) {
        uint32_t len = 0;
        std::string text(1u << 20, '\0');
        const int32_t s = editapi::g_table.poll(it->first, text.data(), static_cast<uint32_t>(text.size()), &len);
        if (s == 0) { ++it; continue; }
        text.resize(s == 1 ? len : 0);
        say(it->second, s == 1 ? text : "{\"ok\":false,\"err\":\"poll\",\"code\":" + std::to_string(s) + "}");
        it = g_out.erase(it);
    }
    FILE* f = _wfopen((g_dir / L"linkoarts_probe.txt").c_str(), L"rb");
    if (!f) return;
    std::string all;
    fseek(f, static_cast<long>(g_at), SEEK_SET);
    char buf[4096];
    for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) all.append(buf, n);
    fclose(f);
    for (size_t end; (end = all.find('\n')) != std::string::npos; all.erase(0, end + 1)) {
        g_at += end + 1;
        g_alive = g_now + 600.;
        std::string l = all.substr(0, end);
        while (!l.empty() && l.back() == '\r') l.pop_back();
        line(l);
    }
}
}  // namespace probe

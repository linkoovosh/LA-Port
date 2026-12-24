// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee's Sketchfab window (src/models/websession.cpp) against a local test site.
// Everything runs hidden with a temporary profile; no real account, no window on screen,
// no request leaves this PC.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "models/catalog.hpp"
#include "models/websession.hpp"
#include "models/delivery.hpp"
#pragma comment(lib, "ws2_32.lib")

namespace web = mgs::models::web;
namespace fs = std::filesystem;

static int failures = 0, passes = 0;
static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    std::fflush(stdout);
    ok ? ++passes : ++failures;
}

// ---- a tiny local Sketchfab stand-in ----
struct Site {
    SOCKET ls = INVALID_SOCKET;
    int port = 0;
    std::atomic<int> mode{0};  // 0 v3 download, 1 site download only, 2 refused (403), 3 signed in but downloads 401,
                               // 4 the real site (12-19): v3 401, /i/ answers its own shape, archive page answers the file
    std::atomic<bool> stop{false};
    bool keep = false;  // a login that outlives the browser, as the real site's does
    std::mutex mu;
    std::vector<std::string> log;  // "GET /path cookie|-"
    std::thread th;
    const std::string glb = "{\"glb\":{\"url\":\"https://sketchfab-prod-media.s3.amazonaws.com/archives/test.glb?X-Amz-Signature=abc\",\"size\":1234,\"expires\":300}}";
    // The shape the real site answered on 12-19 (addresses and sizes made up).
    static std::string siteChoices(const std::string& uid)
    {
        const std::string a = "/i/archives/latest?archiveType=";
        return "{\"status\":\"Authorized\",\"latest\":{\"glb\":[{\"url\":\"" + a + "glb&model=" + uid +
               "&textureMaxResolution=2048\",\"size\":1234,\"textureMaxResolution\":2048},{\"url\":\"" + a + "glb&model=" + uid +
               "&textureMaxResolution=1024\",\"size\":600,\"textureMaxResolution\":1024}],\"gltf\":[{\"url\":\"" + a + "gltf&model=" + uid +
               "\",\"size\":1100}],\"usdz\":[{\"url\":\"/i/archives/latest?archiveType=usdz&model=" + uid + "\",\"size\":700}]}}";
    }

    static std::string reply(int code, const char* reason, const char* type, const std::string& body, const std::string& extra = {})
    {
        return "HTTP/1.1 " + std::to_string(code) + " " + reason + "\r\nConnection: close\r\nCache-Control: no-store\r\nContent-Type: " +
               type + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n" + extra + "\r\n" + body;
    }
    std::string route(const std::string& full, bool auth)
    {
        const std::string path = full.substr(0, full.find('?'));
        const std::string no = "{\"detail\":\"Authentication credentials were not provided.\"}";
        auto json = [&](int code, const char* reason, const std::string& b) { return reply(code, reason, "application/json", b); };
        auto isDownload = [&](const char* prefix) {
            const std::string p = prefix;
            return path.size() == p.size() + 32 + 9 && path.compare(0, p.size(), p) == 0 && path.compare(path.size() - 9, 9, "/download") == 0;
        };
        const int m = mode;
        if (path == "/robots.txt")
            return reply(200, "OK", "text/plain", "User-agent: *\nDisallow:\n");
        if (path == "/login")
            return reply(302, "Found", "text/plain", "", std::string("Location: /\r\nSet-Cookie: sid=T0K3N; Path=/; HttpOnly; SameSite=Lax") + (keep ? "; Max-Age=2592000" : "") + "\r\n");
        if (path == "/stay")
            return reply(200, "OK", "text/html", "<!doctype html><title>Sign in</title><p>Waiting");
        if (path == "/")
            return reply(200, "OK", "text/html", "<!doctype html><title>Home</title><p>Home");
        if (path == "/logout")
            return reply(302, "Found", "text/plain", "", "Location: /\r\nSet-Cookie: sid=; Path=/; Max-Age=0\r\n");
        if (path == "/v3/me")
            return auth && m != 1 && m != 3 ? json(200, "OK", "{\"username\":\"modmee-tester\"}") : json(401, "Unauthorized", no);
        if (path == "/i/users/me")
            return auth ? json(200, "OK", "{\"username\":\"modmee-tester\"}") : json(401, "Unauthorized", no);
        if (isDownload("/v3/models/")) {
            if (auth && m == 0) return json(200, "OK", glb);
            if (auth && m == 2) return json(403, "Forbidden", "{\"detail\":\"Not downloadable\"}");
            return json(401, "Unauthorized", no);
        }
        if (isDownload("/i/models/")) {
            if (auth && m == 4) return json(200, "OK", siteChoices(path.substr(10, 32)));
            if (auth && (m == 0 || m == 1)) return json(200, "OK", glb);
            if (auth && m == 2) return json(403, "Forbidden", "{\"detail\":\"Not downloadable\"}");
            return json(401, "Unauthorized", no);
        }
        if (path == "/i/archives/latest") {
            if (!auth) return json(401, "Unauthorized", no);
            if (m != 4 || !mgs::models::delivery::archivePath(full)) return json(404, "Not Found", "{}");
            return json(200, "OK", "{\"url\":\"https://sketchfab-prod-media.s3.amazonaws.com/archives/test.glb?X-Amz-Signature=abc\",\"size\":1234}");
        }
        return reply(404, "Not Found", "text/plain", "not found");
    }
    void handle(SOCKET s)
    {
        DWORD ms = 5000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, sizeof ms);
        std::string req;
        char buf[4096];
        while (req.size() < 65536 && req.find("\r\n\r\n") == std::string::npos) {
            const int n = recv(s, buf, sizeof buf, 0);
            if (n <= 0) break;
            req.append(buf, n);
        }
        const auto end = req.find("\r\n\r\n");
        if (end != std::string::npos) {
            const auto line = req.substr(0, req.find("\r\n"));
            const auto a = line.find(' '), b = line.find(' ', a + 1);
            const std::string full = a == std::string::npos || b == std::string::npos ? "" : line.substr(a + 1, b - a - 1);
            const std::string path = full.substr(0, full.find('?'));  // the log never keeps a query
            std::string lower = req.substr(0, end);
            for (auto& c : lower) c = char(tolower((unsigned char)c));
            const auto ck = lower.find("\r\ncookie:");
            const bool cookie = ck != std::string::npos;
            const bool auth = cookie && req.substr(ck, req.find("\r\n", ck + 2) - ck).find("sid=T0K3N") != std::string::npos;
            {
                std::lock_guard<std::mutex> g(mu);
                log.push_back(line.substr(0, a) + " " + path + (cookie ? " cookie" : " -"));
            }
            const auto out = route(full, auth);
            send(s, out.data(), int(out.size()), 0);
        }
        shutdown(s, SD_SEND);
        closesocket(s);
    }
    void start()
    {
        WSADATA w{};
        WSAStartup(MAKEWORD(2, 2), &w);
        ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        if (ls == INVALID_SOCKET || bind(ls, (sockaddr*)&addr, sizeof addr) || listen(ls, 32)) {
            std::printf("FAIL local test site did not start\n");
            std::exit(2);
        }
        int len = sizeof addr;
        getsockname(ls, (sockaddr*)&addr, &len);
        port = ntohs(addr.sin_port);
        th = std::thread([this] {
            while (!stop) {
                fd_set f;
                FD_ZERO(&f);
                FD_SET(ls, &f);
                timeval tv{0, 200000};
                if (select(0, &f, nullptr, nullptr, &tv) <= 0) continue;
                SOCKET s = accept(ls, nullptr, nullptr);
                if (s != INVALID_SOCKET) std::thread([this, s] { handle(s); }).detach();
            }
        });
    }
    ~Site()
    {
        stop = true;
        if (th.joinable()) th.join();
        if (ls != INVALID_SOCKET) closesocket(ls);
    }
    std::vector<std::string> requests()
    {
        std::lock_guard<std::mutex> g(mu);
        return log;
    }
};

static int me(const std::vector<web::Reply>& rs)
{
    for (const auto& r : rs)
        if (r.path == "me") return r.status;
    return -1;
}

static const std::string uid = "0123456789abcdef0123456789abcdef";
static const std::vector<std::string> paths{"/v3/models/" + uid + "/download", "/i/models/" + uid + "/download"};

// ---- a sign-in made before the program got its name (0.40.0 to 0.42.3: modmee_garment.exe, now modmee_online.exe) ----
// This test program under either name, one process each, with one profile folder:
//   --sign-in <profile>   signs in on its own stand-in site       --still-in <profile>   signs in nowhere, asks for a download
[[noreturn]] static void asProgram(const std::wstring& what, const fs::path& profile)
{
    Site site;
    site.keep = true;
    site.start();
    web::Options o;
    o.origin = L"http://127.0.0.1:" + std::to_wstring(site.port);
    o.profile = profile;
    o.visible = false;
    o.timeoutMs = 60000;
    int code = 3;
    try {
        if (what == L"--sign-in") {
            o.loginPath = L"/login";
            code = web::signIn(o) == "modmee-tester" ? 0 : 1;
        } else {
            const auto r = web::fetchAll(o, paths, 1 << 20, true);
            // the account is only asked for when every path said 401 (fetchAll), so a download address is the proof of the login
            code = web::pick(r).status == 200 ? 0 : web::pick(r).status == 401 && me(r) == 401 ? 1 : 2;
        }
    } catch (const std::exception& e) {
        std::printf("  %s\n", e.what());
    }
    std::fflush(stdout);
    ExitProcess(UINT(code));
}
static int runAs(const fs::path& exe, const wchar_t* what, const fs::path& profile)
{
    std::error_code ec;
    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    fs::create_directories(exe.parent_path(), ec);
    fs::copy_file(self, exe, fs::copy_options::overwrite_existing, ec);
    std::wstring line = L"\"" + exe.wstring() + L"\" " + what + L" \"" + profile.wstring() + L"\"";
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (ec || !CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return -1;
    DWORD code = DWORD(-2);
    if (WaitForSingleObject(pi.hProcess, 120000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 9);
    WaitForSingleObject(pi.hProcess, 5000);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return int(code);
}
// Every browser process of the profile has ended: the next one has to read the login from the disk.
static bool closed(const fs::path& profile)
{
    const fs::path aside = profile.wstring() + L"-aside";
    std::error_code ec;
    for (int i = 0; i < 60; ++i) {
        fs::rename(profile, aside, ec);
        if (!ec) {
            fs::rename(aside, profile, ec);
            return !ec;
        }
        Sleep(500);
    }
    return false;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc == 3) asProgram(argv[1], argv[2]);
    // ---- pure helpers ----
    check(web::evalValue(R"({"result":{"type":"string","value":"Umodmee-tester"}})") == "Umodmee-tester", "devtools answer: string value");
    check(web::evalValue(R"({"result":{"type":"object","value":{}}})").empty(), "devtools answer: other types ignored");
    check(web::evalValue(R"({"exceptionDetails":{"text":"x"},"result":{"type":"string","value":"x"}})").empty(), "devtools answer: script errors ignored");
    check(web::evalValue("not json").empty(), "devtools answer: garbage ignored");
    auto rs = web::parseReplies(R"([{"p":"/v3/a","s":401,"t":""},{"p":"/i/a","s":200,"t":"{\"glb\":1}"}])", 1 << 20);
    check(rs.size() == 2 && rs[0].status == 401 && rs[1].status == 200 && rs[1].body == "{\"glb\":1}", "replies parsed");
    check(web::pick(rs).path == "/i/a", "first 200 wins");
    check(web::parseReplies(R"([{"p":"/x","s":200,"t":"0123456789"}])", 5).empty(), "oversized answer refused");
    check(web::parseReplies(R"([{"p":"/x","s":"200","t":""}])", 100).empty(), "malformed answer refused");
    check(web::pick({{401, "", "/v3/a"}, {401, "", "/i/a"}, {200, "", "me"}}).status == 401, "sign-in probe is never the answer");
    check(web::pick({{401, "", "/a"}, {403, "", "/b"}}).status == 403, "403 reported over 401");
    check(web::pick({{404, "", "/a"}, {429, "", "/b"}}).status == 429, "rate limit reported");
    check(web::navigationAllowed(L"https://accounts.google.com/o/x", L"https://sketchfab.com"), "window: https sign-in providers allowed");
    check(web::navigationAllowed(L"https://sketchfab.com/login", L"https://sketchfab.com"), "window: the site allowed");
    check(!web::navigationAllowed(L"http://sketchfab.com/login", L"https://sketchfab.com"), "window: plain http refused");
    check(!web::navigationAllowed(L"file:///C:/Windows/win.ini", L"https://sketchfab.com"), "window: local files refused");
    check(!web::navigationAllowed(L"javascript:alert(1)", L"https://sketchfab.com"), "window: script addresses refused");
    check(!web::navigationAllowed(L"ms-settings:privacy", L"https://sketchfab.com"), "window: app protocols refused");
    check(!web::navigationAllowed(L"http://127.0.0.1:9/x", L"https://sketchfab.com"), "window: loopback refused in the real build");
    check(web::navigationAllowed(L"http://127.0.0.1:5555/login", L"http://127.0.0.1:5555"), "window: the test site allowed in tests");
    check(!web::navigationAllowed(L"http://127.0.0.1:5556/login", L"http://127.0.0.1:5555"), "window: another local port refused");
    check(web::jsonQuote("a\"b\\c\n\x01") == "\"a\\\"b\\\\c\\n\\u0001\"", "json quoting");

    // ---- the real WebView2 window, hidden, against the local site ----
    Site site;
    site.start();
    const std::wstring origin = L"http://127.0.0.1:" + std::to_wstring(site.port);
    wchar_t tmp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmp);
    const fs::path profile = fs::path(tmp) / (L"modmee-web-test-" + std::to_wstring(GetCurrentProcessId()));
    web::Options o;
    o.origin = origin;
    o.profile = profile;
    o.visible = false;
    o.timeoutMs = 60000;
    auto attempt = [&](const char* what, auto f) {
        try {
            f();
        } catch (const std::exception& e) {
            check(false, std::string(what) + ": " + e.what());
        }
    };
    attempt("signed out", [&] {
        auto r = web::fetchAll(o, paths, 1 << 20, true);
        check(web::pick(r).status == 401 && me(r) == 401, "signed out: download refused and the site knows no account");
    });
    attempt("sign in", [&] {
        o.loginPath = L"/login";
        const auto t0 = GetTickCount64();
        const auto user = web::signIn(o);
        check(user == "modmee-tester", "sign-in window reports the account (" + std::to_string((GetTickCount64() - t0) / 1000) + " s)");
    });
    std::error_code ec;
    check(fs::is_directory(profile / L"EBWebView", ec), "login kept in Modmee's own profile folder");
    attempt("download v3", [&] {
        site.mode = 0;
        auto r = web::pick(web::fetchAll(o, paths, 1 << 20, true));
        check(r.status == 200 && r.path == paths[0] && r.body.find("sketchfab-prod-media") != std::string::npos, "download address through the documented v3 path");
    });
    attempt("download site", [&] {
        site.mode = 1;
        auto r = web::pick(web::fetchAll(o, paths, 1 << 20, true));
        check(r.status == 200 && r.path == paths[1], "download address through the site's own path when v3 refuses the login");
    });
    attempt("site shape", [&] {
        namespace d = mgs::models::delivery;
        site.mode = 4;
        auto r = web::pick(web::fetchAll(o, paths, 1 << 20, true));
        check(r.status == 200 && r.path == paths[1] && r.body.find("\"latest\"") != std::string::npos,
              "site shape: download choices through the site's own path when v3 refuses the login");
        const auto plan = d::plan(mgs::json::parse(r.body), uid);
        check(plan.kind == d::Plan::Archive && !plan.gltf &&
                  plan.url == "/i/archives/latest?archiveType=glb&model=" + uid + "&textureMaxResolution=2048",
              "site shape: the 2048 GLB archive is chosen and its address rebuilt");
        auto f = web::pick(web::fetchAll(o, {plan.url}, 64 << 10, true));
        check(f.status == 200 && f.path == plan.url, "site shape: the archive page answers inside the signed-in window");
        const auto file = d::address(mgs::json::parse(f.body));
        check(file.url.rfind("https://sketchfab-prod-media.s3.amazonaws.com/", 0) == 0 && file.size == 1234,
              "site shape: signed file address and size read from the archive answer");
    });
    attempt("download refused", [&] {
        site.mode = 2;
        check(web::pick(web::fetchAll(o, paths, 1 << 20, true)).status == 403, "a refused model reports 403");
    });
    attempt("download auth", [&] {
        site.mode = 3;
        auto r = web::fetchAll(o, paths, 1 << 20, true);
        check(web::pick(r).status == 401 && me(r) == 200, "downloads refused while signed in is told apart from an expired login");
    });
    attempt("detect via site", [&] {
        site.mode = 1;  // /v3/me refuses, /i/users/me answers
        o.loginPath = L"/";
        check(web::signIn(o) == "modmee-tester", "an existing login is recognised through the site's own path");
    });
    attempt("sign out", [&] {
        site.mode = 0;
        check(web::signOut(o), "sign out deletes every cookie in the profile");
        auto r = web::fetchAll(o, paths, 1 << 20, true);
        check(web::pick(r).status == 401 && me(r) == 401, "after sign out downloads are refused again");
    });
    attempt("expiry", [&] {
        web::Options slow = o;
        slow.loginPath = L"/stay";
        slow.timeoutMs = 12000;
        try {
            web::signIn(slow);
            check(false, "sign-in window gives up when nobody signs in");
        } catch (const mgs::Error& e) {
            check(std::string(e.what()) == "Sign-in expired. Try again.", "sign-in window gives up when nobody signs in");
        }
    });
    attempt("bad paths", [&] {
        const std::string a = "/i/archives/latest?archiveType=glb&model=" + uid;
        for (const std::string p : {std::string("https://evil.example/v3/x"), std::string("//evil.example/x"), std::string("/v3/../x"),
                                    std::string("/v3/x?y=1"), std::string("/v3/\"x"), a + "&x=1", a + "&textureMaxResolution=2048&next=/x",
                                    std::string("/i/archives/latest?archiveType=usdz&model=") + uid, a.substr(0, a.size() - 1),
                                    a + "&textureMaxResolution=0", std::string("https://api.sketchfab.com") + a}) {
            try {
                web::fetchAll(o, {p}, 1024, false);
                check(false, "refused path " + p);
            } catch (const mgs::Error&) {
                check(true, "refused path " + p);
            }
        }
    });
    attempt("missing runtime", [&] {
        web::Options bad = o;
        bad.browserFolder = L"C:\\Modmee-no-such-webview2-runtime";
        bad.profile = profile / L"missing";
        try {
            web::signIn(bad);
            check(false, "missing WebView2 runtime is reported");
        } catch (const mgs::Error& e) {
            check(std::string(e.what()).find("WebView2 Runtime is missing") != std::string::npos ||
                      std::string(e.what()).find("Could not start the Sketchfab window") != std::string::npos,
                  std::string("missing WebView2 runtime is reported: ") + e.what());
        }
    });
    attempt("the program's new name", [&] {
        const fs::path all = fs::path(tmp) / (L"modmee-name-test-" + std::to_wstring(GetCurrentProcessId()));
        const fs::path before = all / L"0.42.3" / L"modmee_garment.exe", now = all / L"0.42.4" / L"modmee_online.exe";
        const int first = runAs(before, L"--sign-in", all / L"profile");
        check(first == 0, "signed in with the program under its old name, modmee_garment.exe (" + std::to_string(first) + ")");
        check(closed(all / L"profile"), "its browser has ended and let go of the profile folder");
        const int second = runAs(now, L"--still-in", all / L"profile");
        check(second == 0, "modmee_online.exe finds that sign-in and gets a download address without a new one (" + std::to_string(second) + ")");
        const int none = runAs(now, L"--still-in", all / L"empty");
        check(none == 1, "with an empty profile folder the same question says signed out (" + std::to_string(none) + ")");
        for (int i = 0; i < 20; ++i) {
            fs::remove_all(all, ec);
            if (!fs::exists(all, ec)) break;
            Sleep(500);
        }
    });
    // The cookie only ever went to the site that set it, and only after sign-in.
    const auto reqs = site.requests();
    bool cookieBefore = false;
    for (const auto& r : reqs) {
        if (r.find(" /login") != std::string::npos) break;
        if (r.find(" cookie") != std::string::npos) cookieBefore = true;
    }
    check(!reqs.empty() && !cookieBefore, "no cookie before the player signs in (" + std::to_string(reqs.size()) + " requests)");
    std::printf("%d passed, %d failed\n", passes, failures);
    std::fflush(stdout);
    // The profile folder is released once the browser processes exit.
    for (int i = 0; i < 20; ++i) {
        fs::remove_all(profile, ec);
        if (!fs::exists(profile, ec)) break;
        Sleep(500);
    }
    // Skip destructors: the local site's connection threads may still be closing.
    ExitProcess(failures ? 1 : 0);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee's own Sketchfab sign-in window. See websession.hpp for what it may and may not do.
#include "websession.hpp"
#include "catalog.hpp"
#include "delivery.hpp"
#include <algorithm>
#include <cstdio>
#include <cwctype>

namespace mgs::models::web {

std::string jsonQuote(const std::string& s)
{
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char b[8];
                std::snprintf(b, sizeof b, "\\u%04x", c);
                out += b;
            } else
                out += char(c);
        }
    }
    return out + "\"";
}

std::string evalValue(const std::string& cdpJson)
{
    if (cdpJson.empty() || cdpJson.size() > (8u << 20))
        return {};
    try {
        auto v = json::parse(cdpJson);
        if (v.has("exceptionDetails"))
            return {};
        const auto& r = v["result"];
        if (r["type"].str() != "string")
            return {};
        return r["value"].str();
    } catch (...) {
        return {};
    }
}

std::vector<Reply> parseReplies(const std::string& value, size_t limit)
{
    std::vector<Reply> out;
    if (value.empty() || value.size() > limit + 4096)
        return out;
    V v;
    try {
        v = json::parse(value);
    } catch (...) {
        return {};
    }
    if (!v.is_arr() || v.size() > 8)
        return {};
    for (const auto& x : v.items()) {
        const double s = x["s"].num(-1);
        if (!(s >= 0 && s < 1000) || !x["p"].is_str() || !x["t"].is_str())
            return {};
        Reply r;
        r.status = int(s);
        r.path = clean(x["p"].str(), 300);
        if (x["t"].str().size() > limit)
            return {};
        if (r.status == 200)
            r.body = x["t"].str();
        out.push_back(std::move(r));
    }
    return out;
}

Reply pick(const std::vector<Reply>& replies)
{
    // "me" is the sign-in probe, never an answer for the requested resource.
    auto real = [](const Reply& r) { return r.path != "me"; };
    for (const auto& r : replies)
        if (real(r) && r.status == 200)
            return r;
    for (int want : {429, 403, 401})
        for (const auto& r : replies)
            if (real(r) && r.status == want)
                return r;
    for (const auto& r : replies)
        if (real(r) && r.status != 0 && r.status != 404)
            return r;
    for (const auto& r : replies)
        if (real(r))
            return r;
    return {};
}

bool navigationAllowed(const std::wstring& uri, const std::wstring& origin)
{
    auto starts = [&](const std::wstring& p) {
        return uri.size() >= p.size() &&
               std::equal(p.begin(), p.end(), uri.begin(), [](wchar_t a, wchar_t b) { return std::towlower(a) == std::towlower(b); });
    };
    if (uri.empty() || uri.size() > 8192 || uri.find_first_of(L" \t\r\n\\") != std::wstring::npos)
        return false;
    if (uri == L"about:blank")
        return true;
    if (starts(L"https://"))
        return uri.size() > 8;
    // A loopback http origin only ever comes from the tests.
    if (origin.rfind(L"http://127.0.0.1:", 0) == 0)
        return uri == origin || starts(origin + L"/");
    return false;
}

}  // namespace mgs::models::web

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "uuid.lib")

namespace mgs::models::web {
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
namespace {

std::string narrow(const wchar_t* w)
{
    if (!w || !*w)
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1)
        return {};
    std::string s(size_t(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring widen(const std::string& s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(std::max(n, 0)), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}
struct CoStr {
    LPWSTR p = nullptr;
    ~CoStr() { if (p) CoTaskMemFree(p); }
};

// Runs this thread's messages (WebView2 delivers every callback through them) until done.
bool pump(const std::function<bool()>& done, ULONGLONG deadline)
{
    for (;;) {
        if (done())
            return true;
        const ULONGLONG now = GetTickCount64();
        if (now >= deadline)
            return false;
        MsgWaitForMultipleObjectsEx(0, nullptr, DWORD(std::min<ULONGLONG>(deadline - now, 50)), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
}

[[noreturn]] void startFailed(HRESULT hr)
{
    if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) || hr == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND))
        fail("Microsoft Edge WebView2 Runtime is missing. Install it from Microsoft, then sign in again.");
    if (hr == HRESULT_FROM_WIN32(ERROR_INVALID_STATE) || hr == HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION) ||
        hr == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED))
        fail("The Sketchfab window is busy. Close other Modmee sign-in windows and try again.");
    char b[96];
    std::snprintf(b, sizeof b, "Could not start the Sketchfab window (0x%08lX).", (unsigned long)hr);
    fail(b);
}

// One WebView2 window on the calling STA thread, with Modmee's own profile folder.
struct Browser {
    const Options& o;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
    HWND hwnd = nullptr;
    ComPtr<ICoreWebView2Environment> env;
    ComPtr<ICoreWebView2Controller> ctl;
    ComPtr<ICoreWebView2> wv;
    HRESULT failed = S_OK;
    bool ready = false, closed = false, navOk = false;
    int navs = 0, changes = 0;

    explicit Browser(const Options& opt) : o(opt) {}
    Browser(const Browser&) = delete;
    Browser& operator=(const Browser&) = delete;
    ~Browser()
    {
        *alive = false;
        if (ctl)
            ctl->Close();
        wv.Reset();
        ctl.Reset();
        env.Reset();
        if (hwnd) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            DestroyWindow(hwnd);
        }
    }
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
    {
        if (m == WM_NCCREATE)
            SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto* self = reinterpret_cast<Browser*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m == WM_SIZE && self && self->ctl) {
            RECT r;
            GetClientRect(h, &r);
            self->ctl->put_Bounds(r);
            return 0;
        }
        if (m == WM_CLOSE) {
            // The owner sees a closed window as a cancelled sign-in and destroys it.
            if (self)
                self->closed = true;
            ShowWindow(h, SW_HIDE);
            return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }
    void open()
    {
        const HINSTANCE inst = GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{sizeof wc};
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.lpszClassName = L"ModmeeSketchfabWindow";
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW, also in non-UNICODE builds
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));             // modmee_online.exe's own icon (res/version.rc.in)
        wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_WINDOW + 1));
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            fail("Could not open the Sketchfab window.");
        RECT work{0, 0, 1280, 800};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const int w = std::min<int>(1040, work.right - work.left), h = std::min<int>(860, work.bottom - work.top);
        hwnd = CreateWindowExW(0, wc.lpszClassName, L"Sign in to Sketchfab - Modmee", WS_OVERLAPPEDWINDOW,
                               work.left + (work.right - work.left - w) / 2, work.top + (work.bottom - work.top - h) / 2, w, h,
                               nullptr, nullptr, inst, this);
        if (!hwnd)
            fail("Could not open the Sketchfab window.");
        if (o.visible) {
            // F5 starts this helper with SW_HIDE, which Windows applies to the first ShowWindow call.
            ShowWindow(hwnd, SW_HIDE);
            ShowWindow(hwnd, SW_SHOWNORMAL);
            SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            SetForegroundWindow(hwnd);
        }
        std::error_code ec;
        if (o.profile.empty() || !o.profile.is_absolute())
            fail("Could not create the Sketchfab window profile.");
        fs::create_directories(o.profile, ec);
        if (ec || is_link(o.profile))
            fail("Could not create the Sketchfab window profile.");
        // A window that closed a moment ago may still hold the profile while its browser
        // process exits: wait for it briefly instead of failing.
        for (int tries = 0;; ++tries) {
            failed = S_OK;
            const HRESULT hr = startBrowser();
            const bool started = SUCCEEDED(hr) && pump([&] { return ready || FAILED(failed) || closed; }, GetTickCount64() + 45000);
            const HRESULT why = FAILED(hr) ? hr : failed;
            if (ready || closed)
                break;
            if (why == HRESULT_FROM_WIN32(ERROR_INVALID_STATE) && tries < 8) {
                ctl.Reset();
                wv.Reset();
                env.Reset();
                pump([] { return false; }, GetTickCount64() + 750);
                continue;
            }
            if (FAILED(why))
                startFailed(why);
            if (!started)
                fail("The Sketchfab window did not start. Try again.");
        }
        if (closed)
            fail("Sign-in window closed.");
    }
    HRESULT startBrowser()
    {
        auto live = alive;
        return CreateCoreWebView2EnvironmentWithOptions(
            o.browserFolder.empty() ? nullptr : o.browserFolder.c_str(), o.profile.c_str(), nullptr,
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                [this, live](HRESULT r, ICoreWebView2Environment* e) -> HRESULT {
                    if (!*live)
                        return S_OK;
                    if (FAILED(r) || !e) {
                        failed = FAILED(r) ? r : E_FAIL;
                        return S_OK;
                    }
                    env = e;
                    const HRESULT c = env->CreateCoreWebView2Controller(
                        hwnd, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                                  [this, live](HRESULT r2, ICoreWebView2Controller* c2) -> HRESULT {
                                      if (!*live)
                                          return S_OK;
                                      if (FAILED(r2) || !c2) {
                                          failed = FAILED(r2) ? r2 : E_FAIL;
                                          return S_OK;
                                      }
                                      ctl = c2;
                                      if (FAILED(ctl->get_CoreWebView2(&wv)) || !wv) {
                                          failed = E_FAIL;
                                          return S_OK;
                                      }
                                      setup();
                                      ready = true;
                                      return S_OK;
                                  })
                                  .Get());
                    if (FAILED(c))
                        failed = c;
                    return S_OK;
                })
                .Get());
    }
    void setup()
    {
        RECT r;
        GetClientRect(hwnd, &r);
        ctl->put_Bounds(r);
        ctl->put_IsVisible(o.visible ? TRUE : FALSE);
        if (o.visible)
            ctl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        ComPtr<ICoreWebView2Settings> s;
        if (SUCCEEDED(wv->get_Settings(&s)) && s) {
            s->put_AreDevToolsEnabled(FALSE);
            s->put_AreHostObjectsAllowed(FALSE);
            s->put_IsWebMessageEnabled(FALSE);
            s->put_IsStatusBarEnabled(FALSE);
        }
        auto live = alive;
        EventRegistrationToken t{};
        wv->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                                       [this, live](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT {
                                           CoStr u;
                                           if (*live && SUCCEEDED(a->get_Uri(&u.p)) && u.p && navigationAllowed(u.p, o.origin))
                                               return S_OK;
                                           a->put_Cancel(TRUE);
                                           return S_OK;
                                       })
                                       .Get(),
                                   &t);
        wv->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                        [this, live](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* a) -> HRESULT {
                                            if (!*live)
                                                return S_OK;
                                            BOOL ok = FALSE;
                                            a->get_IsSuccess(&ok);
                                            navOk = ok != FALSE;
                                            ++navs;
                                            return S_OK;
                                        })
                                        .Get(),
                                    &t);
        wv->add_SourceChanged(Callback<ICoreWebView2SourceChangedEventHandler>(
                                  [this, live](ICoreWebView2*, ICoreWebView2SourceChangedEventArgs*) -> HRESULT {
                                      if (*live)
                                          ++changes;
                                      return S_OK;
                                  })
                                  .Get(),
                              &t);
        // The window is only for signing in. Models are fetched by F5 after the review there.
        ComPtr<ICoreWebView2_4> w4;
        if (SUCCEEDED(wv.As(&w4)) && w4)
            w4->add_DownloadStarting(Callback<ICoreWebView2DownloadStartingEventHandler>(
                                         [](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* a) -> HRESULT {
                                             a->put_Cancel(TRUE);
                                             return S_OK;
                                         })
                                         .Get(),
                                     &t);
    }
    bool go(const std::wstring& url, ULONGLONG deadline)
    {
        const int before = navs;
        if (FAILED(wv->Navigate(url.c_str())))
            return false;
        return pump([&] { return navs > before || closed; }, deadline) && !closed && navOk;
    }
    std::wstring source()
    {
        CoStr s;
        if (wv && SUCCEEDED(wv->get_Source(&s.p)) && s.p)
            return s.p;
        return {};
    }
    bool onOrigin()
    {
        const auto s = source(), base = o.origin + L"/";
        return s.size() >= base.size() && s.compare(0, base.size(), base) == 0;
    }
    // Runs a script in the page and waits for its promise. The answer comes back over the
    // DevTools protocol to this process only; page scripts cannot post into it.
    std::string evaluate(const std::string& expr, ULONGLONG deadline)
    {
        struct Box {
            bool done = false;
            HRESULT hr = E_FAIL;
            std::string json;
        };
        auto box = std::make_shared<Box>();
        const std::string params = "{\"expression\":" + jsonQuote(expr) + ",\"awaitPromise\":true,\"returnByValue\":true}";
        if (FAILED(wv->CallDevToolsProtocolMethod(
                L"Runtime.evaluate", widen(params).c_str(),
                Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>([box](HRESULT r, LPCWSTR j) -> HRESULT {
                    box->hr = r;
                    if (SUCCEEDED(r) && j)
                        box->json = narrow(j);
                    box->done = true;
                    return S_OK;
                }).Get())))
            return {};
        if (!pump([&] { return box->done || closed; }, deadline) || !box->done || FAILED(box->hr))
            return {};
        return box->json;
    }
    ComPtr<ICoreWebView2CookieManager> cookies()
    {
        ComPtr<ICoreWebView2_2> w2;
        ComPtr<ICoreWebView2CookieManager> cm;
        if (FAILED(wv.As(&w2)) || !w2 || FAILED(w2->get_CookieManager(&cm)))
            return nullptr;
        return cm;
    }
    // Sites may keep a login in a cookie that ends with the browser session. A browser that
    // restores its last session keeps such cookies; this window does the same for the site's
    // own cookies (30 days, in Modmee's profile only). Sign out deletes them. Values are not read.
    void keepLogin(ULONGLONG deadline)
    {
        auto cm = cookies();
        if (!cm)
            return;
        struct Box {
            bool done = false;
            std::vector<ComPtr<ICoreWebView2Cookie>> list;
        };
        auto box = std::make_shared<Box>();
        if (FAILED(cm->GetCookies((o.origin + L"/").c_str(), Callback<ICoreWebView2GetCookiesCompletedHandler>(
                                                               [box](HRESULT r, ICoreWebView2CookieList* l) -> HRESULT {
                                                                   UINT n = 0;
                                                                   if (SUCCEEDED(r) && l && SUCCEEDED(l->get_Count(&n)))
                                                                       for (UINT i = 0; i < n && i < 256; ++i) {
                                                                           ComPtr<ICoreWebView2Cookie> c;
                                                                           if (SUCCEEDED(l->GetValueAtIndex(i, &c)) && c)
                                                                               box->list.push_back(c);
                                                                       }
                                                                   box->done = true;
                                                                   return S_OK;
                                                               })
                                                               .Get())))
            return;
        pump([&] { return box->done; }, deadline);
        const double until = double(std::time(nullptr)) + 30.0 * 86400;
        for (auto& c : box->list) {
            BOOL session = FALSE;
            if (SUCCEEDED(c->get_IsSession(&session)) && session && SUCCEEDED(c->put_Expires(until)))
                cm->AddOrUpdateCookie(c.Get());
        }
        // Give the browser a moment to store the change before the window closes.
        pump([] { return false; }, std::min(deadline, GetTickCount64() + 400));
    }
    int countCookies(ICoreWebView2CookieManager* cm, const std::wstring& uri, ULONGLONG deadline)
    {
        struct Box {
            bool done = false;
            int n = -1;
        };
        auto box = std::make_shared<Box>();
        if (FAILED(cm->GetCookies(uri.c_str(), Callback<ICoreWebView2GetCookiesCompletedHandler>(
                                                     [box](HRESULT r, ICoreWebView2CookieList* l) -> HRESULT {
                                                         UINT n = 0;
                                                         if (SUCCEEDED(r) && l && SUCCEEDED(l->get_Count(&n)))
                                                             box->n = int(n);
                                                         box->done = true;
                                                         return S_OK;
                                                     })
                                                     .Get())))
            return -1;
        pump([&] { return box->done; }, deadline);
        return box->done ? box->n : -1;
    }
};

// WebView2 needs a single-threaded apartment with a message loop; the helper's main
// thread is multithreaded, so every browser runs on its own short-lived thread.
template <class R, class F>
R onThread(F&& f)
{
    std::optional<R> out;
    std::exception_ptr err;
    std::thread t([&] {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        try {
            if (FAILED(co))
                fail("Could not start the Sketchfab window.");
            out.emplace(f());
        } catch (...) {
            err = std::current_exception();
        }
        if (SUCCEEDED(co))
            CoUninitialize();
    });
    t.join();
    if (err)
        std::rethrow_exception(err);
    return std::move(*out);
}

bool pathAllowed(const std::string& p)
{
    // The one same-site address with a query: a model's archive (exact pattern, delivery.hpp).
    if (delivery::archivePath(p))
        return true;
    std::string rest = p;
    if (p.rfind("https://api.sketchfab.com/", 0) == 0)
        rest = p.substr(25);
    return rest.size() > 1 && rest.size() < 200 && rest[0] == '/' && rest[1] != '/' &&
           rest.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/_.-") == std::string::npos &&
           rest.find("..") == std::string::npos;
}

const char* kWhoAmI =
    "(async()=>{for(const p of [\"/v3/me\",\"/i/users/me\"]){try{"
    "const r=await fetch(p,{credentials:\"include\",cache:\"no-store\",headers:{Accept:\"application/json\"}});"
    "if(r.status===200){const j=await r.json();const u=j&&(j.username||(j.user&&j.user.username)||j.displayName);"
    "if(typeof u===\"string\"&&u)return \"U\"+u;}}catch(e){}}return \"N\";})()";

}  // namespace

std::filesystem::path defaultProfile()
{
    fs::path base;
    if (const wchar_t* e = _wgetenv(L"LOCALAPPDATA"); e && *e)
        base = e;
    else {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p)) && p)
            base = p;
        if (p)
            CoTaskMemFree(p);
    }
    if (base.empty() || !base.is_absolute())
        fail("Local app data folder unavailable.");
    return base / L"Modmee" / L"SketchfabBrowser";
}

std::string signIn(const Options& o)
{
    return onThread<std::string>([&]() -> std::string {
        Browser b(o);
        b.open();
        const ULONGLONG deadline = GetTickCount64() + o.timeoutMs;
        if (FAILED(b.wv->Navigate((o.origin + o.loginPath).c_str())))
            fail("Could not open the Sketchfab sign-in page.");
        int seen = 0;
        ULONGLONG next = GetTickCount64() + 8000;
        for (;;) {
            pump([&] { return b.closed || b.navs + b.changes != seen || GetTickCount64() >= next; }, deadline);
            if (b.closed)
                fail("Sign-in window closed.");
            if (GetTickCount64() >= deadline)
                fail("Sign-in expired. Try again.");
            seen = b.navs + b.changes;
            next = GetTickCount64() + 8000;
            // Only ask while the window shows the site itself (not a Google, Apple or Epic page).
            if (!b.onOrigin())
                continue;
            const auto v = evalValue(b.evaluate(kWhoAmI, std::min(deadline, GetTickCount64() + 20000)));
            if (v.size() > 1 && v[0] == 'U') {
                auto user = clean(v.substr(1), 64);
                if (!user.empty()) {
                    b.keepLogin(GetTickCount64() + 8000);
                    return user;
                }
            }
        }
    });
}

std::vector<Reply> fetchAll(const Options& o, const std::vector<std::string>& paths, size_t limit, bool probeMe)
{
    if (paths.empty() || paths.size() > 4)
        fail("Invalid provider URL.");
    for (const auto& p : paths)
        if (!pathAllowed(p))
            fail("Invalid provider URL.");
    return onThread<std::vector<Reply>>([&]() -> std::vector<Reply> {
        Options hidden = o;
        hidden.visible = false;
        Browser b(hidden);
        b.open();
        const ULONGLONG deadline = GetTickCount64() + 90000;
        // A tiny page of the site, so the requests below are the site's own (same origin).
        if (!b.go(o.origin + L"/robots.txt", deadline))
            fail("Provider connection failed. Check your network and retry.");
        std::string list = "[";
        for (const auto& p : paths)
            list += (list.size() > 1 ? "," : "") + jsonQuote(p);
        list += "]";
        std::string js = "(async()=>{const L=" + std::to_string(limit) + ",out=[];let auth=true;for(const p of " + list +
                         "){try{const r=await fetch(p,{credentials:\"include\",cache:\"no-store\",headers:{Accept:\"application/json\"}});"
                         "const t=r.status===200?await r.text():\"\";if(t.length>L)return \"[]\";out.push({p:p,s:r.status,t:t});"
                         "if(r.status!==401)auth=false;if(r.status===200||r.status===429)break;}catch(e){out.push({p:p,s:0,t:\"\"});auth=false;}}";
        if (probeMe)
            js += "if(auth){try{const r=await fetch(\"/i/users/me\",{credentials:\"include\",cache:\"no-store\"});"
                  "out.push({p:\"me\",s:r.status,t:\"\"});}catch(e){}}";
        js += "return JSON.stringify(out);})()";
        auto replies = parseReplies(evalValue(b.evaluate(js, deadline)), limit);
        if (replies.empty())
            fail("Provider connection failed. Check your network and retry.");
        return replies;
    });
}

Reply fetchFirst(const Options& o, const std::vector<std::string>& paths, size_t limit)
{
    return pick(fetchAll(o, paths, limit, false));
}

bool signOut(const Options& o)
{
    std::error_code ec;
    if (o.profile.empty() || !fs::exists(o.profile / L"EBWebView", ec))
        return true;  // this PC never opened the window: nothing to clear
    return onThread<bool>([&]() -> bool {
        Options hidden = o;
        hidden.visible = false;
        Browser b(hidden);
        b.open();
        const ULONGLONG deadline = GetTickCount64() + 30000;
        b.go(o.origin + L"/logout", deadline);  // best effort: ends the session on the site as well
        auto cm = b.cookies();
        if (!cm || FAILED(cm->DeleteAllCookies()))
            return false;
        return b.countCookies(cm.Get(), o.origin + L"/", deadline) == 0;
    });
}

}  // namespace mgs::models::web
#endif

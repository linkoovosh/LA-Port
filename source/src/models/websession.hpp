// SPDX-License-Identifier: GPL-3.0-or-later
// Modmee's own Sketchfab sign-in window (Microsoft Edge WebView2).
//
// The player signs in on sketchfab.com in a browser window that belongs to Modmee,
// with its own profile folder (%LOCALAPPDATA%\Modmee\SketchfabBrowser). The site keeps
// its login cookie in that profile. Requests that need the login run inside that page
// with fetch(), so the cookie is used by the browser itself and never copied, printed,
// logged or sent anywhere but Sketchfab. Modmee never opens Chrome, Edge, Firefox or any
// other browser's profile or cookie store. Sign out deletes every cookie in the profile.
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace mgs::models::web {

struct Options {
    std::wstring origin = L"https://sketchfab.com";  // the only site the session is used with
    std::wstring loginPath = L"/login";
    std::filesystem::path profile;                   // Modmee's WebView2 user data folder
    bool visible = true;                             // the sign-in window; tests keep it hidden
    unsigned timeoutMs = 600000;                     // sign-in: ten minutes
    std::wstring browserFolder;                      // tests only: a fixed runtime folder
};

struct Reply {
    int status = 0;     // HTTP status; 0 = no answer
    std::string body;   // only for status 200
    std::string path;   // which path answered
};

// %LOCALAPPDATA%\Modmee\SketchfabBrowser
std::filesystem::path defaultProfile();

// Opens the sign-in window on <origin><loginPath> and waits until the site reports a
// signed-in account. Returns the account's username. Throws mgs::Error when the window
// is closed, the time runs out or the WebView2 runtime is missing.
std::string signIn(const Options& o);

// Runs GET requests for each path in turn inside the signed-in profile (hidden window, no
// cookie leaves the browser) and returns the first 200, else the most telling status.
// A path is same-origin ("/v3/...") or an https://*.sketchfab.com address that allows the
// site's origin with credentials.
Reply fetchFirst(const Options& o, const std::vector<std::string>& paths, size_t limit);
// The same, returning every answer. With probeMe, a final {"me", status} entry tells
// whether the site still knows the account when every path answered 401.
std::vector<Reply> fetchAll(const Options& o, const std::vector<std::string>& paths, size_t limit, bool probeMe);

// Best-effort site logout, then deletes every cookie in the profile and checks that none
// is left. Returns true when the profile holds no cookie for the origin.
bool signOut(const Options& o);

// ---- small pure helpers (unit-tested on every platform) ----
// Value of a DevTools Runtime.evaluate result that returned a string; "" otherwise.
std::string evalValue(const std::string& cdpJson);
// The JSON array the fetch script returns: [{"p":path,"s":status,"t":text}, ...].
std::vector<Reply> parseReplies(const std::string& value, size_t limit);
// The navigation guard: https pages anywhere (sign-in providers), about:blank, and the
// exact test origin when it is a loopback http origin. Everything else is refused.
bool navigationAllowed(const std::wstring& uri, const std::wstring& origin);
// JSON string literal for a UTF-8 string.
std::string jsonQuote(const std::string& s);
// Which reply to report when several paths were tried.
Reply pick(const std::vector<Reply>& replies);

}  // namespace mgs::models::web

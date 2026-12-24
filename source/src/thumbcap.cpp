// thumbcap.cpp - LinkoArts' fork of Modmee (GPL-3.0-or-later, like Modmee itself). Pictures of pieces for the editor's
// cards.
//
// Modmee's own file took them from the screen or from the game's window (Windows.Graphics.Capture, BitBlt), and any other
// program's window over the game could get into them. The fork never reads the screen: it asks LinkoArts for a part of the
// next frame before any menu is drawn (the table LARP_FRAME_API, its address as hex in the environment of this process).
// No table: no pictures. The names below are what thumbs.inc already calls. The still covers over the game are gone too.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "user32.lib")

namespace {
struct Frame {
    uint64_t magic;
    uint32_t version, size;
    int32_t (*grab)(const float rect[4], uint32_t side, uint8_t* rgba, uint32_t cap);
};
constexpr char FRAME_MAGIC[9] = "LARPFRM1";

const Frame* frame_api()
{
    char v[40] = {};
    if (!GetEnvironmentVariableA("LARP_FRAME_API", v, sizeof v)) return nullptr;
    const auto* f = reinterpret_cast<const Frame*>(static_cast<uintptr_t>(std::strtoull(v, nullptr, 16)));
    if (!f || memcmp(&f->magic, FRAME_MAGIC, 8) || f->version < 1 || f->size < sizeof(Frame) || !f->grab) return nullptr;
    return f;
}

struct Crop {
    float cx, cy, half;
    std::wstring path, path2;
};
struct Ask {
    uint32_t id = 0;
    int out = 0;
    float aspect = 1;
    ULONGLONG t0 = 0;
    std::vector<Crop> crops;
};
struct Answer {
    int st = 0;
    bool grabbed = false;
    uint32_t mask = 0;
    float ms = 0;
    std::string why;
};
std::mutex g_mx;
std::condition_variable g_cv;
std::deque<Ask> g_q;
std::map<uint32_t, Answer> g_ans;
std::thread g_th;
bool g_quit = false;
uint32_t g_next = 0;
constexpr int MOST = 32;

// A square the copy was not drawn in: taken again by the caller.
bool black(const std::vector<uint8_t>& px)
{
    uint64_t sum = 0;
    for (size_t i = 0; i + 3 < px.size(); i += 4) sum += static_cast<uint64_t>(px[i]) + px[i + 1] + px[i + 2];
    return sum / std::max<size_t>(1, px.size() / 4) < 12;
}
bool png(IWICImagingFactory* wic, const std::wstring& path, std::vector<uint8_t>& rgba, UINT side)
{
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    const std::wstring tmp = path + L".tmp";
    IWICStream* s = nullptr;
    IWICBitmapEncoder* e = nullptr;
    IWICBitmapFrameEncode* f = nullptr;
    IWICBitmap* b = nullptr;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat24bppBGR;
    bool ok = SUCCEEDED(wic->CreateStream(&s)) && SUCCEEDED(s->InitializeFromFilename(tmp.c_str(), GENERIC_WRITE)) &&
              SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e)) && SUCCEEDED(e->Initialize(s, WICBitmapEncoderNoCache)) &&
              SUCCEEDED(e->CreateNewFrame(&f, nullptr)) && SUCCEEDED(f->Initialize(nullptr)) && SUCCEEDED(f->SetSize(side, side)) &&
              SUCCEEDED(f->SetPixelFormat(&fmt)) &&
              SUCCEEDED(wic->CreateBitmapFromMemory(side, side, GUID_WICPixelFormat32bppRGBA, side * 4, static_cast<UINT>(rgba.size()), rgba.data(), &b)) &&
              SUCCEEDED(f->WriteSource(b, nullptr)) && SUCCEEDED(f->Commit()) && SUCCEEDED(e->Commit());
    if (b) b->Release();
    if (f) f->Release();
    if (e) e->Release();
    if (s) s->Release();
    if (ok) ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}
uint32_t g_at_id = 0;  // the ask in work, for the answer after an error
void work_loop()
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* wic = nullptr;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    for (;;) {
        Ask a;
        {
            std::unique_lock<std::mutex> lk(g_mx);
            g_cv.wait(lk, [] { return g_quit || !g_q.empty(); });
            if (g_quit) break;
            a = std::move(g_q.front());
            g_at_id = a.id;
            g_q.pop_front();
        }
        const auto say = [&](int st, uint32_t mask, const char* why) {
            std::lock_guard<std::mutex> lk(g_mx);
            Answer& r = g_ans[a.id];
            r.st = st, r.grabbed = true, r.mask = mask, r.why = why;
            r.ms = static_cast<float>(GetTickCount64() - a.t0);
        };
        std::vector<std::vector<uint8_t>> px(a.crops.size());
        int last = 0;
        bool any = false;
        for (size_t i = 0; i < a.crops.size(); ++i) {
            const Frame* f = wic ? frame_api() : nullptr;  // (asked anew each time: the table can go with its owner)
            if (!f) { last = -100; break; }
            const Crop& c = a.crops[i];
            const float hw = c.half / a.aspect;  // half: of the picture's height; the rectangle is in shares of each side
            const float rect[4] = {std::clamp(c.cx - hw, 0.f, 1.f), std::clamp(c.cy - c.half, 0.f, 1.f), std::clamp(c.cx + hw, 0.f, 1.f), std::clamp(c.cy + c.half, 0.f, 1.f)};
            px[i].resize(static_cast<size_t>(a.out) * a.out * 4);
            last = f->grab(rect, static_cast<uint32_t>(a.out), px[i].data(), static_cast<uint32_t>(px[i].size()));
            if (last) px[i].clear();
            any = any || !last;
            std::lock_guard<std::mutex> lk(g_mx);
            if (g_quit) break;
        }
        if (!any) {
            char why[80];
            snprintf(why, sizeof why, last == -100 ? "LinkoArts gives no frames" : "no frame (%d)", last);
            say(-1, 0, why);
            continue;
        }
        {
            std::lock_guard<std::mutex> lk(g_mx);
            g_ans[a.id].grabbed = true;
        }
        uint32_t mask = 0;
        for (size_t i = 0; i < px.size(); ++i) {
            if (px[i].empty() || black(px[i])) continue;
            bool ok = png(wic, a.crops[i].path, px[i], static_cast<UINT>(a.out));
            if (ok && !a.crops[i].path2.empty()) ok = png(wic, a.crops[i].path2, px[i], static_cast<UINT>(a.out));
            if (ok) mask |= 1u << i;
        }
        say(1, mask, "from LinkoArts' frame");
    }
    if (wic) wic->Release();
    if (SUCCEEDED(com)) CoUninitialize();
}
// An error nobody catches in a thread ends the game (as Modmee 0.42.3): it costs the picture in work, the fifth all of them.
void work()
{
    for (int errors = 0; errors < 5; ++errors) {
        try {
            return work_loop();
        } catch (...) {
        }
        std::lock_guard<std::mutex> lk(g_mx);
        if (const auto it = g_ans.find(g_at_id); it != g_ans.end()) it->second.st = -1, it->second.mask = 0, it->second.why = "an error while the picture was taken";
        g_at_id = 0;
        if (g_quit) return;
    }
    std::lock_guard<std::mutex> lk(g_mx);
    g_quit = true;
    for (const Ask& a : g_q) g_ans.erase(a.id);
    g_q.clear();
}
}  // namespace

extern "C" bool mm_tc_frames() { return frame_api() != nullptr; }

// The game thread: n squares of the picture as PNG files (0: not asked). cx, cy: shares of the picture; half: of its height.
extern "C" uint32_t mm_tc_ask_n(HWND hwnd, int n, const float* cx, const float* cy, const float* half, int out, const wchar_t* const* paths,
                                const wchar_t* const* paths2, bool)
{
    RECT r{};
    if (!hwnd || n < 1 || n > MOST || !GetClientRect(hwnd, &r) || r.right <= 0 || r.bottom <= 0 || !frame_api()) return 0;
    std::lock_guard<std::mutex> lk(g_mx);
    if (g_quit || g_q.size() >= 8) return 0;
    if (!g_th.joinable()) g_th = std::thread(work);
    Ask a;
    a.id = ++g_next ? g_next : ++g_next;
    a.out = std::clamp(out, 32, 512);
    a.aspect = static_cast<float>(r.right) / static_cast<float>(r.bottom);
    a.t0 = GetTickCount64();
    for (int i = 0; i < n; ++i) a.crops.push_back({cx[i], cy[i], half[i], paths[i] ? paths[i] : L"", paths2 && paths2[i] ? paths2[i] : L""});
    g_ans[a.id] = Answer{};
    g_q.push_back(std::move(a));
    g_cv.notify_one();
    return g_next;
}
// 0 still being taken, 2 the frames are in hand and being written, 1 written (mask: which), -1 none; forgotten once read
extern "C" int mm_tc_poll_n(uint32_t id, char* why, int n, uint32_t* mask, float* wait_ms, float* total_ms)
{
    std::lock_guard<std::mutex> lk(g_mx);
    const auto it = g_ans.find(id);
    if (it == g_ans.end()) return -1;
    const Answer& r = it->second;
    if (!r.st) return r.grabbed ? 2 : 0;
    const int st = r.st;
    if (why && n > 0) snprintf(why, static_cast<size_t>(n), "%s", r.why.c_str());
    if (mask) *mask = r.mask;
    if (wait_ms) *wait_ms = r.ms;
    if (total_ms) *total_ms = r.ms;
    g_ans.erase(it);
    return st;
}
extern "C" uint32_t mm_tc_cover_begin(HWND, HWND, const wchar_t*, int) { return 0; }
extern "C" void mm_tc_cover_tail(int) {}
extern "C" int mm_tc_cover_tail_get() { return 0; }
extern "C" void mm_tc_cover_end() {}
extern "C" int mm_tc_cover_state(char* why, int n, float*, int*, int*)
{
    if (why && n > 0) snprintf(why, static_cast<size_t>(n), "no covers in this build");
    return -1;
}
extern "C" void mm_tc_block(bool) {}
extern "C" void mm_tc_stop()
{
    {
        std::lock_guard<std::mutex> lk(g_mx);
        g_quit = true;
        g_q.clear();
    }
    g_cv.notify_all();
    if (g_th.joinable()) g_th.join();  // at most the 2 s one frame may take
    std::lock_guard<std::mutex> lk(g_mx);
    g_quit = false;
    g_ans.clear();
}

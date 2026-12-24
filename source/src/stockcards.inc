// Immutable after publication, except for individual decoder failures.
// Little endian "MSC1", count, then (body, item, offset, bytes, FNV32) and shared blobs.
struct StockCards {
    struct Image {
        uint32_t offset, bytes;
        std::atomic<bool> failed{false};
        Image(uint32_t off, uint32_t n) : offset(off), bytes(n) {}
    };
    std::vector<BYTE> data;
    std::unordered_map<uint64_t, Image> images;
    static uint64_t id(int body, uint32_t key) { return (uint64_t(body) << 32) | key; }
    Image* find(int body, uint32_t key) {
        auto i = images.find(id(body, key));
        return i == images.end() || i->second.failed.load() ? nullptr : &i->second;
    }
    bool read(const std::wstring& path) {
        FILE* f = _wfopen(path.c_str(), L"rb");
        if (!f) return false;
        _fseeki64(f, 0, SEEK_END);
        const auto size = _ftelli64(f);
        rewind(f);
        if (size >= 8 && size <= 512 * 1024 * 1024) {
            try { data.resize(size_t(size)); } catch (...) { fclose(f); return false; }
        }
        const bool ok = !data.empty() && fread(data.data(), 1, data.size(), f) == data.size();
        fclose(f);
        if (!ok || memcmp(data.data(), "MSC1", 4)) return false;
        auto word = [&](size_t i) { uint32_t x; memcpy(&x, &data[i], 4); return x; };
        const uint32_t count = word(4);
        if (!count || count > 100000 || 8 + 20 * count > data.size()) return false;
        std::unordered_map<uint64_t,uint32_t> sums;
        size_t next = 8 + 20 * count;
        for (uint32_t i = 0; i < count; ++i) {
            const size_t p = 8 + i * 20;
            const auto b = word(p), key = word(p+4), off = word(p+8), n = word(p+12);
            if (b > 2 || !key || off < 8 + count * 20 || n < 24 || n > 262144 || size_t(off)+n > data.size())
                return false;
            auto [s, fresh] = sums.try_emplace(id(off,n), 2166136261u);
            if (fresh) {
                // New blobs occur in index order. Reject overlaps and unbounded rehashing.
                if (off != next) return false;
                next += n;
                for (size_t j = off; j < size_t(off)+n; ++j)
                    s->second = (s->second ^ data[j]) * 16777619u;
            }
            if (s->second == word(p+16) && !images.try_emplace(id(b,key),off,n).second) return false;
        }
        return next == data.size() && !images.empty();
    }
};
std::atomic<std::shared_ptr<StockCards>> g_stock;
std::atomic<int> g_stock_mode{0};
// The game thread requests the pack once. Only the reader touches the file.
// Publish a complete immutable index, then invalidate the panel on the game thread.
std::thread stock_reader;
std::atomic<bool> stock_finished{false};
void su_stock_stop() {
    if (stock_reader.joinable()) stock_reader.join();
}
bool su_stock_poll() {
    if (!stock_finished.exchange(false)) return false;
    auto pack=g_stock.load();
    if (g_su_log) {
        char s[128];
        snprintf(s,sizeof s,"stock_cards=%d loaded %zu pictures",g_stock_mode.load(),pack ? pack->images.size() : size_t(0));
        g_su_log(s);
    }
    return true;
}
void su_stock_init(int mode)
{
    static bool started=false;
    g_stock_mode.store(mode);
    if (!mode || started || g_su_thumb_dir.empty()) return;
    started=true;
    try {
        stock_reader=std::thread([path=g_su_thumb_dir + L"stock.msc"] {
#ifdef _WIN32
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
            try {
                auto pack=std::make_shared<StockCards>();
                if (pack->read(path)) g_stock.store(pack);
                else {
                    auto partial=std::make_shared<StockCards>();
                    if (partial->read(path.substr(0,path.size()-9)+L"progress.msc")) g_stock.store(partial);
                }
            } catch (...) {}
            stock_finished.store(true);
        });
    } catch (...) { stock_finished.store(true); }
}
bool su_stock_has(int body, uint32_t key) {
    auto pack = g_stock.load();
    return pack && pack->find(body,key);
}

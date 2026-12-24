// Native collection adapter for build 1.0.2.1. The version-checked
// primitives are supplied by the plugin (or the offline game fixture).
// The caller owns the script context and must drop before leaving it.
struct WardrobeBackend1021 {
    std::vector<Item> expected;
    int st = 0;  // 1 asked of the game
    uint32_t coll = 0xFFFFFFFF;
    std::pair<uint64_t, uint64_t> req{};
    double at = 0;
    void drop()
    {
        if (coll_valid(coll))
            coll_release(coll);
        expected.clear();
        req={};
        coll = 0xFFFFFFFF, st = 0;
    }
    // the pieces asked of the game; false: refused (nothing is put on: never half of it)
    bool ask(const std::vector<Item>& want, std::string* refused)
    {
        drop();
        if (want.empty()) return false;
        const uint32_t c = coll_new();
        if (!coll_valid(c))
            return false;
        // The queue owns the collection only after the request is accepted.
        struct Pending {
            uint32_t id;
            ~Pending() { if (coll_valid(id)) coll_release(id); }
        } pending{c};
        int bad = 0;
        std::string ref;
        std::vector<uint32_t> bad_h;
#ifdef MODMEE_LOCAL_GARMENTS
        const auto physical=inkpair::request(want,this);
        insert_items(c,physical,&bad,&ref,&bad_h);
#else
        insert_items(c, want, &bad, &ref, &bad_h);
#endif
        for (uint32_t h : bad_h)
            if (wd_extra(h) || bad_h.size() * 4 <= want.size())  // (nearly all refused: nothing is said of one piece)
                wd_extra_refused(h);  // a person's own piece of a set: left out of the sets for a while, the rest goes on
        if (bad > 0 || !stream_start(c,req)) {
            if (refused)
                *refused = std::to_string(bad) + " of " + std::to_string(want.size()) + " refused: " + ref;
            return false;
        }
        expected=want;
        coll = c, pending.id = 0xFFFFFFFF, at = g_now, st = 1;
        return true;
    }
    bool expired() const { return g_now - at > 10.0; }
    // 1 on, -1 failed or timed out, 0 still waiting
    int poll(vise::NativeHandle h, const std::vector<Item>* preview = nullptr)
    {
        if (st != 1)
            return -1;
        if (expired() || g_now<at || !stream_current(coll,req)) { drop(); return -1; }
        if (tw_wait(h))  // (edit_twin=1: 1 s at most, so this change is covered too)
            return 0;
        if (request_loaded(req)) {
            bool complete=false;
            auto built=coll_items(coll,&complete);
#ifdef MODMEE_LOCAL_GARMENTS
            if(complete)inkpair::expand(built,false);
#endif
            if (!complete || built.empty() || !wd_preview_complete(expected,built) ||
                (preview && *preview!=expected && !wd_preview_complete(*preview,built))) {
                logf("wardrobe: skipped incomplete outfit after %.0f ms", (g_now-at)*1000);
                drop();
                return -1;
            }
            const bool ok = story_collection_ok(h, coll) && stream_apply(h,coll,req);
            if (preview)
                logf("wardrobe: preview request %s after %.0f ms", ok ? "applied" : "refused", (g_now-at)*1000);
            drop();
            return ok ? 1 : -1;
        }
        return 0;
    }
};
using WdPut = WardrobeBackend1021;

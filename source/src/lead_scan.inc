// Script thread only. Discover both leads and the alternate story model in
// one sweep. Consumers see the last complete pass, never a partial list.
struct LeadScan {
    static constexpr uint64_t lucia = 0x6B13B6B43F959856ull;
    static constexpr uint32_t liveLimit = 48, slotLimit = 2048;
    struct Match { uint32_t index, state; uint64_t model; };
    std::vector<Match> pending, published;
    RawPool pool{};
    uintptr_t address = 0;
    uint32_t cursor = 0, load = 0;
    uint64_t alternate = 0;
    double next = 0;
    bool ready = false;

    static bool readPool(uintptr_t& ptr, RawPool& raw) {
        return rd(g_base + RVA_PED_POOL, ptr) && ptr >= 0x10000 && rd(ptr, raw) &&
            raw.storage >= 0x10000 && raw.slots >= 0x10000 && raw.stride >= 0x40 &&
            raw.stride <= 0x4000 && raw.capacity && raw.capacity <= 16384 && raw.mask;
    }
    bool same(uintptr_t ptr, const RawPool& raw) const {
        return address == ptr && load == g_load_over_gen && alternate == g_lucia_model &&
            pool.storage == raw.storage && pool.slots == raw.slots && pool.stride == raw.stride &&
            pool.capacity == raw.capacity && pool.mask == raw.mask;
    }
    void clear() {
        published.clear();
        pending.clear();
        ready = false;
        address = cursor = 0;
        next = 0;
    }
    static uint64_t modelAt(uintptr_t p) {
        uintptr_t arch = 0;
        uint64_t m = 0;
        return rd(p + 0x20, arch) && arch >= 0x10000 && rd(arch + 0x60, m) ? m : 0;
    }
    void tick() {
        if (g_load_screen || g_load_now) return clear();
        if (!cursor && g_now < next && load == g_load_over_gen && alternate == g_lucia_model) return;
        const double deadline = wd_ms() + 0.25;
        uintptr_t ptr = 0;
        RawPool raw{};
        if (!readPool(ptr, raw)) return clear();
        if (!same(ptr, raw)) {
            clear();
            pool = raw;
            address = ptr;
            load = g_load_over_gen;
            alternate = g_lucia_model;
        }
        if (!cursor) next = g_now + 0.25;
        uint32_t states[slotLimit];
        const auto first = cursor;
        const auto count = std::min(slotLimit, pool.capacity - first);
        const double start = wd_ms();
        const bool ok = read_pool_states(pool, first, states, count);
        g_tkp.lead.sample(wd_ms() - start, ok);
        if (!ok) return clear();
        uint32_t live = 0;
        while (cursor < first + count) {
            const auto i = cursor++;
            const auto state = states[i - first];
            if ((state & pool.mask) != pool.mask) continue;
            const auto m = modelAt(pool.storage + i * pool.stride);
            if (m == lucia || m == CC_DOLL_JASON || (alternate && m == alternate))
                pending.push_back({i, state, m});
            if (++live >= liveLimit || wd_ms() >= deadline) break;
        }
        if (cursor == pool.capacity) {
            ++g_tkp.lead.passes;
            published.swap(pending);
            pending.clear();
            cursor = 0;
            ready = true;
        }
    }
    ModelPeds find(uint64_t model, vise::NativeHandle skip) const {
        ModelPeds result;
        uintptr_t ptr = 0;
        RawPool raw{};
        if (!ready || !readPool(ptr, raw) || !same(ptr, raw)) return result;
        // Never cache game handles. A slot may have been recycled or the
        // actor may have changed model since this slice was read.
        for (const auto& entry : published) {
            if (entry.model != model) continue;
            uint32_t state = 0;
            const auto p = raw.storage + entry.index * raw.stride;
            if (rd(raw.slots + entry.index * sizeof(state), state) &&
                state == entry.state && modelAt(p) == model)
                add_model_ped(result, p, skip);
        }
        return result;
    }
} g_lead_scan;

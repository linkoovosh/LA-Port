// Game 1.0.2.1 outfit request API. No UI or preview decisions here.
std::pair<uint64_t, uint64_t> coll_request_id(uint32_t c)
{
    vise::NativeCall nc{};
    nc.push_u32(c);
    if (!call(nat::GET_APPEARANCE_OF_OUTFIT_COLLECTION, nc))
        return {0, 0};
    return {nc.return_u64(0), nc.return_u64(1) & 0xFFFFFFFFull};
}
bool request_loaded(std::pair<uint64_t, uint64_t> id)
{
    if (!modmee::identified(id)) return false;
    vise::NativeCall nc{};
    nc.push_u64(id.first);
    nc.push_u64(id.second);
    return call(nat::HAS_OUTFIT_REQUEST_LOADED, nc) && nc.return_bool();
}
// SMOOTH (owner 12-11 13:55; the close hold in creator.inc): every put-on the mod asks of the game, by body and time
// (the last 16). The hold at the editor's close reads it: was anything put on the played one since, when, how often.
struct ApplyNote {
    vise::NativeHandle h{};
    double at = -1e9;
};
ApplyNote g_apply_notes[16];
unsigned g_apply_note_n = 0;
bool apply_request(vise::NativeHandle ped, std::pair<uint64_t, uint64_t> id)
{
    if (!modmee::identified(id)) return false;
    g_wc.outfit.fetch_add(1, std::memory_order_relaxed);
    g_apply_notes[g_apply_note_n++ & 15] = ApplyNote{ped, g_now};
    tw_before_apply(ped);
    GtOwn own(ped);
    vise::NativeCall nc{};
    nc.push_handle(ped);
    nc.push_u64(id.first);
    nc.push_u64(id.second);
    nc.push_bool(false);
    return call(nat::APPLY_INVENTORY_ITEM_TO_PED, nc) && nc.return_bool();
}

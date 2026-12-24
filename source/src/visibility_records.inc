// Script-thread observation only. No appearance writes and no inkpair::observed
// (the ordinary capture helper updates wardrobe bookkeeping).
namespace visibility_records {
using Handle=vise::NativeHandle;
struct Row {
    bool copied=false, complete=false;
    std::vector<Item> items;
};
Row read(Handle h,bool appearance)
{
    Row row;
    const auto id=coll_new();
    if (!coll_valid(id)) return row;
    struct Release {
        uint32_t id;
        ~Release(){coll_release(id);}
    } hold{id};
    row.copied=appearance ? coll_capture_appearance(id,h) : coll_capture(id,h);
    if (row.copied) row.items=coll_items(id,&row.complete);
    return row;
}
bool outfit(Handle h,uint32_t& id)
{
    vise::NativeCall n{};
    n.push_handle(h);
    if (!call(nat::GET_EQUIPPED_OUTFIT_FOR_PED,n)) return false;
    id=static_cast<uint32_t>(n.return_u64());
    return true;
}
// The existing empty-record fallback must distinguish a successful empty
// read from an unavailable collection. Never treat an API failure as zero.
bool verified_empty(Handle h)
{
    uint32_t id=0;
    if (!outfit(h,id) || id || bs_q(bsn::IS_PED_IN_ANY_VEHICLE,h)!=0 ||
        story_alpha(h)!=255 || g_game_cut || g_load_now || g_load_screen) return false;
    const auto row=read(h,false);
    return row.complete && row.items.empty();
}
}

// The native request ID belongs to a particular collection. Inspect both
// halves again at the write boundary, even after a successful loaded poll.
// Game-owned dress events have no collection and use their own event proof.
using StreamId=std::pair<uint64_t,uint64_t>;
bool stream_current(uint32_t c, StreamId id)
{
    return coll_valid(c) && (id.first || id.second) && coll_request_id(c)==id;
}
bool stream_start(uint32_t c, StreamId& id)
{
    id={};
    if (!coll_valid(c) || !internal_request(c)) return false;
    id=coll_request_id(c);
    return id.first || id.second;
}
template<class Handle>
bool stream_apply(Handle actor,uint32_t c,StreamId id)
{
    return stream_current(c,id) && apply_request(actor,id);
}

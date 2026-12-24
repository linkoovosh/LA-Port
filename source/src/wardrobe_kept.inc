// SPDX-License-Identifier: GPL-3.0-or-later
// A star names an item and its state, no more. Two sorts of rows are in none of Modmee's tables: a piece that only has
// a number for a name ("Hairstyle 85CF0F27") is listed while the game has it loaded, and a copied person's piece from
// the copy on (dv2_extra_add). At the next start of the game such a row was gone and its star showed nothing. So the
// row itself is kept with the star, and put back when the list is made without it.
// A row that was put back is only a row in the list (WdExtra::back): the rest of Modmee sees no more of it than before,
// until it is clicked (wd_kept_wake).
// Script thread only, like the favorites.
using WdKeptRow=modmee::wardrobe::KeptRow;
using WdKeptRows=modmee::wardrobe::KeptRows;
WdKeptRows g_wd_kept;
std::filesystem::path wd_kept_path() { return g_dir / L"modmee_favorite_rows.txt"; }
bool wd_read_kept(const std::filesystem::path& path,WdKeptRows& dest)
{
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if (!f || f.tellg()<0 || f.tellg()>1024*1024) return false;
    std::string data(static_cast<size_t>(f.tellg()),'\0');
    f.seekg(0);
    return f.read(data.data(),data.size()) && dest.read(data);
}
// False: the favorites or the rows could not be read. Then neither file is touched and nothing is put back.
// Also false with favorite_rows=0 (modmee.ini): everything here asks this first, so the rows are neither read nor kept.
bool wd_load_kept()
{
    if (!g_cfg.favorite_rows) return false;
    static bool initialized=false, valid=false;
    if (!initialized) {
        initialized=true;
        std::error_code ec;
        const auto path=wd_kept_path();
        const bool exists=std::filesystem::exists(path,ec);
        valid=!ec && (!exists || wd_read_kept(path,g_wd_kept));
        if (!valid) logf("wardrobe: unreadable rows of favorites left untouched");
    }
    return valid && wd_load_favorites();
}
bool wd_save_kept()
{
    const auto data=g_wd_kept.encode();
    const bool ok=publish_file(wd_kept_path(),true,[&](FILE* f){
        return fwrite(data.data(),1,data.size(),f)==data.size();
    },[&](const auto& file){
        WdKeptRows check;
        return wd_read_kept(file,check) && check.encode()==data;
    });
    if (!ok) logf("wardrobe: the rows of the favorites could not be saved");
    return ok;
}
bool wd_library_has(uint32_t h)
{
    return std::any_of(g_wd_library.accepted.begin(),g_wd_library.accepted.end(),[&](const auto& e){ return e.h==h; });
}
bool wd_people_has(uint32_t h)
{
    return std::any_of(std::begin(pp::PIECES),std::end(pp::PIECES),[&](const auto& p){ return p.h==h; });
}
// Keep the data of one row. Not for rows every start has (the tables), and not for an imported garment: that one has a
// file of its own, and is listed only while it is loaded.
bool wd_keep_data(const WdExtra& x)
{
    const auto* held=g_wd_kept.find(x.h,x.v);
    if (x.stock || x.featured || x.back || x.h==WD_LUCIA_HAIR || (held && (held->owner || !x.model)) || wd_people_has(x.h) ||
        (!x.model && !wd_library_has(x.h))) return false;
    WdKeptRow r;
    r.h=x.h, r.v=x.v, r.place=wd_slot(x.h), r.owner=x.model, r.kind=x.kind, r.sex=x.sex, r.label=x.label;
    if (!held) return g_wd_kept.put(std::move(r));
    if (!r.place) r.place=held->place;
    return g_wd_kept.replace(std::move(r));  // now it is known whose it is
}
// The row at `at` (g_wd_extra) has a star: a new one, or one from before the rows were kept.
void wd_keep_starred(size_t at)
{
    if (at>=g_wd_extra.size() || !wd_load_kept()) return;
    const auto& x=g_wd_extra[at];
    if (g_wd_favorites.has(WdFavorites::key(x.h,x.v)) && wd_keep_data(x)) wd_save_kept();
}
// One piece can be in the list twice, in two states: loaded and copied, or copied from two people. Its states are known
// then like those of the alternate cards (stock_states.inc): a click on the other row changes the state on the body
// (without this it would do nothing), and only the row in the worn state says "on now".
void wd_kept_states()
{
    std::unordered_map<uint32_t,std::vector<uint32_t>> found;
    for (const auto& x : g_wd_extra) if (x.back) found[x.h];
    if (found.empty()) return;
    for (const auto& list : g_wd_extra_kind)
        for (const auto i : list) {
            const auto it=found.find(g_wd_extra[i].h);
            if (it!=found.end() && std::find(it->second.begin(),it->second.end(),g_wd_extra[i].v)==it->second.end())
                it->second.push_back(g_wd_extra[i].v);
        }
    for (auto& [h,states] : found) if (states.size()>1) g_wd_states[h]=std::move(states);
}
// The row at `at` was made by a copy just now. The same piece in the same state, put back from an earlier session, is
// this very row: only the new one stays in the list, and it has the star.
void wd_kept_copied(size_t at)
{
    if (at>=g_wd_extra.size()) return;
    const auto& x=g_wd_extra[at];
    for (auto& list : g_wd_extra_kind)
        std::erase_if(list,[&](uint32_t i){
            const auto& o=g_wd_extra[i];
            return i!=at && o.back && o.h==x.h && o.v==x.v;
        });
    wd_kept_states();
    wd_keep_starred(at);
}
// One kept row into the list that is being made. The file is not trusted: a row passes the checks of a piece the game
// has loaded (wardrobe_more.inc), and a person's piece needs its owner to pass the adults-only check again. What a
// table of Modmee's leaves out stays out.
bool wd_put_back(auto& build,const WdKeptRow& r)
{
    if (!g_wd_favorites.has(WdFavorites::key(r.h,r.v)) || build.byId.count(r.h)) return false;
    if (wd_library_has(r.h) && (!r.owner || r.v==WD_BASE)) return false;  // it is loaded: its own row has the star
    const auto live=g_wd_slot.find(r.h);
    if (live!=g_wd_slot.end() && r.place && live->second!=r.place) return false;
    const uint32_t place=live!=g_wd_slot.end() ? live->second : r.place;
    if (g_wd_library.protectedSlots.count(place) || wd_find(r.h) || g_wd_item_piece.count(r.h) || in(zt::CHILD_ITEMS,r.h) ||
        in(zt::HEADS,r.h) || is_body_mesh(r.h) || in(zt::BARE_LAYERS,r.h) || in(zt::PUBIC,r.h) || r.h==0x764295ABu ||
        wd_people_has(r.h)) return false;
    if (r.owner) {
        PersonRead person;
        if (model_child(r.owner) || (!model_adult(r.owner) && !person_load(r.owner,person))) return false;
    }
    const int group=wd_library_group(place);
    int kind=group==3 ? 32 : group>=0 ? 19 : r.kind;
    if (group<0 && !r.owner) {
        const auto mapped=g_wd_slot_kind.find(place);
        if (mapped==g_wd_slot_kind.end()) return false;
        // Makeup, nails and tattoos share places: there the kind it had decides.
        if (!(mapped->second>=36 && mapped->second<=38 && kind>=36 && kind<=38)) kind=mapped->second;
        if ((kind==30 && place!=0xCB9390D3u) || kind==42) return false;
    }
    if (kind<0 || kind>=WD_N) return false;
    WdExtra x;
    x.h=r.h, x.v=r.v, x.kind=kind, x.sex=r.sex, x.model=r.owner, x.label=r.label, x.back=true;
    x.low=wd_lower(x.label);
    build.rows.push_back(std::move(x));
    return true;
}
// A row is clicked. One that was put back becomes an ordinary row now. Without an owner it first has to pass the
// question the list asks of every loaded piece (wd_library_tick): does the game take it? If not (false), nothing
// changes on the body. With an owner it is as on the day it was copied: the set brings the owner into memory.
bool wd_kept_wake(size_t at)
{
    if (at>=g_wd_extra.size()) return true;
    auto& x=g_wd_extra[at];
    if (!x.back) {
        // one piece of two people: the model of the row that was clicked is the one that is held
        if (x.model && !x.stock && g_wd_states.count(x.h)) g_wd_extra_of[x.h]=static_cast<uint32_t>(at);
        return true;
    }
    const auto* r=g_wd_kept.find(x.h,x.v);
    if (!r) return false;
    if (!x.model) {
        const uint32_t c=coll_new();
        if (!coll_valid(c)) return false;
        bool complete=false, taken=coll_insert(c,x.h,x.v);
        if (taken) {
            const auto a=coll_items(c,&complete);
            taken=complete && a.size()==1 && a.front().h==x.h;
        }
        coll_release(c);
        if (!taken) {
            logf("wardrobe: %s (%08x), a favorite, is not loaded in the game now",x.label.c_str(),x.h);
            return false;
        }
    }
    if (r->place) g_wd_slot.try_emplace(x.h,r->place);
    if (x.kind==19) g_wd_mask_ids.insert(x.h);
    if (x.model) g_wd_extra_of[x.h]=static_cast<uint32_t>(at);
    else g_wd_extra_of.try_emplace(x.h,static_cast<uint32_t>(at));
    x.back=false;
    logf("wardrobe: %s (%08x), a favorite of an earlier session, is asked for",x.label.c_str(),x.h);
    return true;
}
// After the list is published: stars from before the rows were kept get theirs as soon as the game has the piece, and
// rows whose star was taken off are let go.
void wd_kept_settle()
{
    if (!wd_load_kept()) return;
    wd_kept_states();
    bool changed=std::erase_if(g_wd_kept.rows,[](const auto& r){ return !g_wd_favorites.has(WdFavorites::key(r.h,r.v)); })!=0;
    size_t lost=0;
    for (const auto key : g_wd_favorites.items) {
        const auto h=uint32_t(key>>32), v=uint32_t(key);
        if (const auto* x=wd_extra(h)) {
            if (x->v==v) changed=wd_keep_data(*x) || changed;
        } else if (!wd_find(h) && !g_wd_kept.find(h,v)) ++lost;
    }
    if (changed) wd_save_kept();
    if (!g_wd_kept.rows.empty() || lost)
        logf("wardrobe: rows of %zu favorites kept, %zu favorites have no row in this session",g_wd_kept.rows.size(),lost);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Only the script thread touches the store. The panel sees a row snapshot.
using WdFavorites=modmee::wardrobe::Favorites;
WdFavorites g_wd_favorites;
bool g_wd_favorites_only=false;
bool g_wd_recent_only=false;
saved_part::Recent g_wd_recent;
std::filesystem::path wd_favorites_path() { return g_dir / L"modmee_favorites.txt"; }
bool wd_read_favorites(const std::filesystem::path& path,WdFavorites& dest)
{
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if (!f || f.tellg()<0 || f.tellg()>4*1024*1024) return false;
    std::string data(static_cast<size_t>(f.tellg()),'\0');
    f.seekg(0);
    return f.read(data.data(),data.size()) && dest.read(data);
}
bool wd_load_favorites()
{
    static bool initialized=false, valid=false;
    if (!initialized) {
        initialized=true;
        std::error_code ec;
        const auto path=wd_favorites_path();
        const bool exists=std::filesystem::exists(path,ec);
        valid=!ec && (!exists || wd_read_favorites(path,g_wd_favorites));
        if (!valid) logf("wardrobe: unreadable favorites left untouched");
    }
    return valid;
}
uint64_t wd_favorite_key(int arg)
{
    if (!wd_arg_ok(arg)) return 0;
    const auto item=wd_arg_item(arg);
    return WdFavorites::key(item.h,item.v);
}
void wd_keep_starred(size_t at);  // wardrobe_kept.inc: the row itself, for the next start of the game
void wd_toggle_favorite(const CcRow& row)
{
    if (!cc_is_wd(g_cc.page) || g_cc.cmp || row.act!=A_WD_PIECE ||
        !row.favorite_key || row.favorite_key!=wd_favorite_key(row.arg)) return;
    if (!wd_load_favorites() || !g_wd_favorites.toggle(row.favorite_key,[](const std::string& data){
        return publish_file(wd_favorites_path(),true,[&](FILE* f){
            return fwrite(data.data(),1,data.size(),f)==data.size();
        },[&](const auto& file){
            WdFavorites check;
            return wd_read_favorites(file,check) && check.encode()==data;
        });
    })) {
        g_cc_note="Could not save favorites. Your list is unchanged.";
        return;
    }
    const bool added=g_wd_favorites.has(row.favorite_key);
    if (added && wd_arg_extra(row.arg)) wd_keep_starred(static_cast<size_t>(row.arg-WD_XARG));
    g_cc_note=(added ? "Added to favorites - " : "Removed from favorites - ")+wd_arg_label(row.arg);
    if (g_wd_favorites_only && !added) su_prev_back("removed favorite");
}

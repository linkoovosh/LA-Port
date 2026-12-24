// SPDX-License-Identifier: GPL-3.0-or-later
// No filesystem access while playing or scrolling. Refresh explicitly on demand.
namespace shape_library {
using modmee::shapes::Shape;
struct Library {
    std::vector<Shape> entries;
    int strength=3;
    bool shown=false;
    uint32_t revision=0;
};
Library& active() {
    static Library library[2];
    return library[g_cc_who==PERSCHAR_JASON];
}
bool regular() {
    return (g_cc_who==PERSCHAR_LUCIA || g_cc_who==PERSCHAR_JASON) &&
        !g_pe.on && !g_subj.cross && !g_wear_cross && !g_bs_on;
}
void reload() {
    auto& lib=active();
    const bool male=g_cc_who==PERSCHAR_JASON;
    const auto folder=g_dir/L"modmee_shapes"/(male ? L"male" : L"female");
    std::error_code ec;
    std::vector<Shape> staged;
    int skipped=0,seen=0;
    std::filesystem::directory_iterator it(folder,ec),end;
    if (ec && ec!=std::errc::no_such_file_or_directory) {
        g_cc_note="Cannot read shape folder. Previous list kept.";
        return;
    }
    for (;it!=end;it.increment(ec)) {
        if (ec || seen>=256) break;
        if (it->path().extension()!=L".shape") continue;
        ++seen;
        if (!std::filesystem::is_regular_file(it->symlink_status(ec))) { ++skipped; continue; }
        std::ifstream input(it->path(),std::ios::binary|std::ios::ate);
        if (!input || input.tellg()<=0 || input.tellg()>8192) { ++skipped; continue; }
        std::string data(static_cast<size_t>(input.tellg()),'\0');
        input.seekg(0);
        Shape shape;
        if (input.read(data.data(),data.size()) && shape.read(data,male))
            staged.push_back(std::move(shape));
        else ++skipped;
    }
    if (ec && ec!=std::errc::no_such_file_or_directory) { g_cc_note="Shape refresh interrupted. Previous list kept."; return; }
    std::stable_sort(staged.begin(),staged.end(),[](auto& a,auto& b){return a.name<b.name;});
    lib.entries.swap(staged);
    lib.shown=true;
    ++lib.revision;
    g_cc_note=std::to_string(lib.entries.size())+" shapes loaded, "+std::to_string(skipped)+" skipped."+
        (it!=end ? " Showing the first 256 files." : "");
}
uint64_t stamp() {
    return (uint64_t(g_cc_who)<<32) | active().revision;
}
void rows(CcView& v) {
    if (!regular()) return;
    const auto& lib=active();
    cc_row(v,0,lib.shown ? "Refresh shape library" : "Load shape library",A_SHAPES_REFRESH,0,"Imported presets");
    if (!lib.shown) return;
    cc_row(v,0,"Hide shape library",A_SHAPES_HIDE);
    if (lib.entries.empty()) {
        cc_row(v,4,"Import a VICBBE JSON preset in Install Modmee, then refresh here.");
        return;
    }
    cc_row(v,7,"Blend from current shape\x1f" "25%|50%|75%|100%",A_SHAPES_BLEND,0,cc_flags(4,lib.strength));
    for (int i=0;i<int(lib.entries.size());++i) {
        const auto& entry=lib.entries[i];
        cc_row(v,0,entry.name,A_SHAPES_APPLY,i,std::to_string(entry.size())+" controls");
        v.rows.back().transaction=stamp();
    }
}
void press(const CcRow& row,int chip) {
    if (g_cc.page!=P_BODY || !regular() || g_cc.cmp) return;
    auto& lib=active();
    if (row.act==A_SHAPES_REFRESH) { reload(); return; }
    if (row.act==A_SHAPES_HIDE) { lib.shown=false; return; }
    if (row.act==A_SHAPES_BLEND) { lib.strength=chip<0 ? (lib.strength+1)%4 : std::min(chip,3); return; }
    if (!lib.shown || row.transaction!=stamp() || row.arg<0 || row.arg>=int(lib.entries.size())) return;
    if (g_load_now || g_load_screen || g_su_surp.on || su_look_busy(false) || lc_unconfirmed() ||
        !g_subj.on || g_subj.who!=g_cc_who || g_doll.st!=CcDoll::On || g_doll.model || g_doll.veiled ||
        (g_doll.want && g_doll.want_who && g_doll.want_who!=g_cc_who) || fc_pending()) {
        g_cc_note="Wait for the character preview to settle.";
        return;
    }
    const auto& preset=lib.entries[row.arg];
    int changed=0,skipped=0;
    const auto nextFinish=preset.mix(g_finish,lib.strength+1);
    if (nextFinish!=g_finish) {
        g_cc_undo_key=0;
        cc_mark(-83);
        g_cc_undo.back().what="shape "+preset.name;
        for (int i=0;i<finish::Count;++i) changed+=nextFinish.v[i]!=g_finish.v[i];
        g_finish=nextFinish;
        g_cf_dirty=true;
        cc_touch();
    }
    for (auto [channel,target]:preset.values) {
        auto m=channel->more,l=channel->less;
        if (!cg_has(m) || (l && !cg_has(l))) { ++skipped; continue; }
        const float now=cg_pair(m,l);
        float lo=0,hi=0;
        cg_pair_range(m,l,lo,hi);
        const float next=modmee::shapes::blend(now,target,lib.strength+1,lo,hi);
        if (!std::isfinite(next) || std::fabs(next-now)<.0001f) continue;
        if (!changed) {
            g_cc_undo_key=0;
            cc_mark(-83);
            g_cc_undo.back().what="shape "+preset.name;
        }
        cg_pair_add(m,l,next-now,false);
        ++changed;
    }
    g_cc_note=std::to_string(changed)+" controls changed, "+std::to_string(skipped)+" unavailable."+
        (changed ? " Undo goes back." : "");
}
}

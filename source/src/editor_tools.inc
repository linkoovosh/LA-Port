// SPDX-License-Identifier: GPL-3.0-or-later
// Also saved on startup refusal. Never sample the stand-in for a recovery point.
// Compare only. An optional VISE match never authorizes an outfit call.
const char* cc_image_match()
{
    const uintptr_t named = vise_image_base();
    return !named ? "unknown" : named == g_base ? "same" : "different";
}
void cc_local_report()
{
    std::ostringstream out;
    out<<"Modmee "<<CORE_VERSION<<" / target 1.0.2.1\n";
    if (!g_pool_ok) out<<"Outfit layout mismatch or unreadable. Editor stopped before input. Include launcher and VISE versions.\n";
    out<<"Pool validation: "<<pool_note()<<" (image selection "<<g_image_how<<")\n";
    if (!g_pool_ok) {
        out<<"VISE target base compared with candidate: "<<cc_image_match()<<"\n";
        if (!g_pool_found.empty()) out<<g_pool_found<<"\n";
        if (*pool_hint()) out<<pool_hint()<<"\n";
    }
    const bool ready = g_pool_ok && g_wd_extra_done && !wd_index_partial();
    if (g_pool_ok) {
        const auto& r = g_wd_library;
        out<<"Wardrobe "<<(g_wd_unavailable ? "unavailable" : !g_wd_extra_done ? "loading" :
                           ready ? "indexed" : "partial")
           <<", slot refresh "<<(g_wd_refresh ? "pending" : g_wd_refresh_failed ? "failed, kept previous slots" : "idle")
           <<", retries (catalog/library) "<<g_wd_kit_retried<<"/"<<r.retried<<"\n";
        out<<"Initial slots "<<g_wd_initial_slots<<", done "<<g_wd_slots_done
           <<", unreadable groups "<<g_wd_group_fail<<", unreadable slots "<<g_wd_slot_fail<<"\n"
           <<"Catalog attempted "<<g_wd_read<<", unique pieces "<<g_wd_item_piece.size()
           <<", refused "<<g_wd_kit_refused<<", empty "<<g_wd_kit_empty<<", incomplete "<<g_wd_kit_incomplete<<"\n"
           <<"Library unmapped "<<r.unmapped<<", candidates "<<r.pending.size()<<", tried "<<r.next
           <<", refused "<<r.refused<<", empty "<<r.empty<<", incomplete "<<r.incomplete
           <<", wrong identity or count "<<r.identity<<", accepted "<<r.accepted.size()
           <<", extra rows before filters "<<g_wd_extra.size()<<"\n";
    }
    out<<"outfit pool "<<g_pool_ok<<", request "<<g_req_ok<<", body controls "<<g_shape_ok
       <<", model "<<g_wear_ok<<", spawn "<<g_spawn_ok<<", wardrobe ready "<<ready
       <<", profile unreadable "<<cc_file_blocked<<"\n"
       <<(tk_game_summary.empty() ? "No gameplay timing sample yet." : tk_game_summary)<<"\n";
    g_layer_trace.report(out);
    const auto text=out.str();
    const bool ok=publish_file(g_dir / L"modmee_diagnostics.txt",true,[&](FILE* fp) {
        return fwrite(text.data(),1,text.size(),fp)==text.size();
    },[&](const auto& file) {
        std::ifstream in(file,std::ios::binary);
        return in && std::string(std::istreambuf_iterator<char>(in),{})==text;
    });
    g_cc_note=ok ? "Saved plugins/modmee_diagnostics.txt locally." : "Could not save diagnostics.";
    logf("%s",g_cc_note.c_str());
}
struct EditorEntry {
    CcSnap state;
    uint32_t generation=0;
    bool ready() const {
        return state.entire && state.wowner==g_cc_who && generation==g_load_over_gen;
    }
};
EditorEntry& cc_entry()
{
    static EditorEntry saved[2];
    return saved[g_cc_who==PERSCHAR_JASON ? 1 : 0];
}
void cc_remember_entry()
{
    if (g_cc.open || !g_cc.loaded || g_cc.cmp || g_pe.on || g_subj.on || g_bs_on || g_game_cut ||
        g_cc_who!=g_who_played || (g_cc_who!=PERSCHAR_LUCIA && g_cc_who!=PERSCHAR_JASON) || g_load_screen || g_load_now || ch_hold() ||
        !who_fresh() || su_look_busy(false) || lc_unconfirmed() || fc_pending() ||
        cc_file_blocked || cc_look_now() < -1 || g_su_surp.on || !g_pool_ok) return;
    const auto me=real_player_ped();
    if (!me.valid() || !exists(me) || cc_q(0x805BFB3500369134ULL,me)!=1 ||
        !story_ok(g_cc_who,capture(me))) return;
    auto entry=cc_snap_take();
    if (!entry.wd || entry.wowner!=g_cc_who) return;
    full_snapshot(entry);
    cc_entry()={std::move(entry),g_load_over_gen};
}
void cc_start_step(const char* what)
{
    su_prev_back("saved character");
    su_surprise_cancel();
    lc_cancel();
    g_cc_undo_key=0;
    cc_mark(-82);
    auto& step=g_cc_undo.back();
    full_snapshot(step);
    step.what=what;
}
bool cc_saved_ready()
{
    if (g_pe.on || g_cc.cmp || g_cc.page!=P_SAVED || (g_cc_who!=PERSCHAR_LUCIA && g_cc_who!=PERSCHAR_JASON) || g_load_screen ||
        g_load_now || su_look_busy(false) || g_su_surp.on || lc_unconfirmed() || fc_pending() ||
        (g_doll.want && (g_doll.model || (g_doll.want_who && g_doll.want_who!=g_cc_who)))) {
        g_cc_note="Wait for the current character change to finish.";
        return false;
    }
    return true;
}
void cc_restore_entry()
{
    if (!cc_saved_ready()) return;
    const auto& e=cc_entry();
    if (!e.ready() || g_cc_who!=g_who_played || g_bs_on || g_game_cut) {
        g_cc_note="No checked appearance for this character in this load.";
        return;
    }
    cc_start_step("restore previous appearance");
    cc_snap_put(e.state,true);
    g_wd_changed_in_subj=true;
    g_cc_note="Restored the last checked F5 entry. Undo goes back.";
}
namespace body_preset { Choice current(uint64_t body); }

// Validate the whole input before making an undo step. Read only this
// character's native set. Never import the previous wearer's game history.
bool cc_prepare_items(const modmee::Document& doc,int part,WearSet& selected)
{
    WearSet decoded;
    for (const auto& line:doc.lines) wd_read_line(line.c_str(),decoded);
    if (part==saved_part::Cosmetics) selected.tattoo_off=decoded.tattoo_off;
    const int body=part==saved_part::Clothes ? wd_clothing_body() : 0;
    for (const auto& [k,row]:decoded.kinds) {
        if (saved_part::kindPart(k)!=part) continue;
        auto& out=selected.kinds[k];
        for (auto item:row) {
            if (const auto* known=wd_find(item.h); known && known->cat!=k &&
                !(k==38 && (item.h==0xa5cb7a04u || item.h==0xeae86823u))) return false;
            if (wd_garment(k)) {
                const auto* p=wd_find(item.h);
                const auto* extra=p ? nullptr : wd_extra(item.h);
                const int arg=p ? int(p-wd::PIECES) : extra ? WD_XARG+int(extra-g_wd_extra.data()) : -1;
                const int fit=wd_garment_arg(arg,body);
                if (fit<0 || wd_arg_kind(fit)!=k) return false;
                if (fit!=arg) item=wd_arg_item(fit);
                else item=wd_catalog_item(item.h,item.v);
                for (const auto& [other,picks]:selected.kinds)
                    if (other!=k && wd_garment(other))
                        for (const auto& picked:picks)
                            if ((wd_alternatives(k)&wd_bit(other)) ||
                                (!wd_layers(k,other) && wd_share_place(wd_places(item.h),wd_places(picked.h)))) return false;
            }
            out.push_back(item);
        }
    }
    return true;
}
void cc_load_part(int n)
{
    if (!cc_saved_ready()) return;
    const int part=cc_options().part;
    if (part==saved_part::All) { cc_slot_load(n); return; }
    if (part<1 || part>=saved_part::Count || g_wear_cross || g_bs_on || g_subj.cross) {
        g_cc_note="Load a section on the character's regular body.";
        return;
    }
    modmee::Document doc;
    if (!doc.read(_wfopen(cc_slot_file(n).c_str(),L"rb"),WD_N)) {
        g_cc_note="Could not read the complete character. Nothing changed.";
        return;
    }
    if (part==saved_part::Body) {
        if (!body_preset::slot_ok(doc)) { g_cc_note="Body preset unavailable."; return; }
        for (const auto& row:doc.lines) if (row.starts_with("bodypreset ")) {
            const auto id=body_preset::parse(row.c_str());
            if (!(id==body_preset::current(id.body))) {
                g_cc_note="That body needs its saved base look. Select All to switch looks.";
                return;
            }
        }
    }
    WearSet selected;
    if (part>=saved_part::Hair && !cc_prepare_items(doc,part,selected)) {
        g_cc_note="Conflicting or unavailable garments. Current clothes kept.";
        return;
    }
    cc_start_step(saved_part::labels[part]);
    const int marks=g_cc_marks;
    std::string ignored;
    cc_apply_profile(doc,&ignored,part);
    if (part==saved_part::Body) {
        if (auto* controls=f5_controls(sk_model_of(player_ptr()))) controls->manual.clear();
        if (marks!=g_cc_marks) ol_marks_again(marks^g_cc_marks);
        g_cc_retry_all=true;
    }
    if (part>=saved_part::Hair) {
        for (int k=0;k<WD_N;++k) if (saved_part::kindPart(k)==part) {
            if (!selected.has(k)) { g_wear.forget(k); continue; }
            wd_note_was(g_wear,k);
            gt_note_pick(g_wear,k,g_cc_who);
            g_wear.kinds[k]=std::move(selected.kinds.at(k));
        }
        if (part==saved_part::Cosmetics) g_wear.tattoo_off=std::move(selected.tattoo_off);
    }
    const auto note=std::string(saved_part::labels[part])+" from character "+std::to_string(n)+". Undo goes back.";
    if (part==saved_part::Body) { cc_touch(); g_cc_note=note; }
    else {
        wd_changed(note);
        // Like a full character, a section can reselect the file's own picks
        // while the game shows another outfit. Only the kinds are read here.
        if (part>=saved_part::Hair) su_mark_outfit(selected);
    }
}

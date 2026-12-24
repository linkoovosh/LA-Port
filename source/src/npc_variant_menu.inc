namespace variants {
enum Action { Open=1810, Model, Kit, Nearby, Library, Record, Save, Export, Keep, Back, Refresh, Find, SelectAdult, ConfirmAdult };
std::string label(uint64_t model)
{
    const auto& hashes=cc_people_hashes();
    for (size_t i=0;i<hashes.size();++i) if (hashes[i]==model) return g_people[i].second;
    return "Model "+hex(model);
}
bool start(Look x)
{
    if (!available() || !allowed(x.model) || model_id_of(x.model)==INVALID_MODEL_ID ||
        (!x.outfit.empty() && !acceptable(x))) {
        g_cc_note="Variant unavailable. Check the model, adult eligibility and outfit APIs.";
        return false;
    }
    if (g_pe.on || ol_busy() || (g_doll.st!=CcDoll::Off && g_doll.st!=CcDoll::On)) {
        g_cc_note="Wait for the current preview to close.";
        return false;
    }
    auto kits=catalogue(x.model);
    const auto kit=listed(kits,x.kit)?x.kit:0;
    if (x.outfit.empty() && !kit) {
        g_cc_note="That outfit is no longer listed. No default substituted.";
        return false;
    }
    su_prev_back("NPC variant preview");
    ui.parent=ui.page;
    ui.load=g_load_over_gen;
    ui.target=std::move(x);
    ui.equipped=ui.matched=ui.checked=false;
    ui.session=0;
    ui.next=0;
    ui.find={};
    ui.differ=0;
    ui.why.clear();
    ui.show(Browser::Preview);
    g_npc=CcNpc{};
    g_npc.variant=true;
    g_npc.model=ui.target.model;
    g_npc.who=npc_who(g_npc.model);
    g_npc.label=label(g_npc.model);
    g_npc.worn_kit=kit;
    g_ccam_show=0;
    g_doll.model=g_npc.model;
    g_doll.up=g_ccam_doll_up;
    g_doll.want_who=g_npc.who;
    g_doll.want=true;
    g_cc_note="Loading one private copy. Waiting for outfit readback.";
    return true;
}
// The final camera can see through a wall. Angle is a hint only.
void freeze()
{
    ui.crowd.clear();
    ui.selected=ui.suggested=-1;
    if(ui.page==Browser::Models)ui.search=g_cc.search;
    ui.load=g_load_over_gen;
    ui.observer=real_player_ptr();
    ui.show(Browser::Crowd);
    auto me=real_player_ped();
    ui.observerId=me;
    if (!available() || !me.valid() || !ui.observer) return;
    vise::NativeCall pos{},rot{};
    rot.push_i32(2);
    bool camera=call(0x13D4BE90ACAD1FDAULL,pos) && call(0x7A22D9359FD97A42ULL,rot);
    vise::Vec3 origin{},angle{};
    if (camera) origin=pos.return_vec3(),angle=rot.return_vec3();
    float k=g_cg_rad?1.f:0.0174532925f, pitch=angle.x*k,yaw=angle.z*k;
    float best=.94f;
    auto skip=g_near_skip;
    auto model=g_near_skip_model;
    g_near_skip={cc_doll_ptr()};
    g_near_skip_model=CC_DOLL_JASON;
    for (int n=0;n<12 && ui.crowd.size()<8;++n) {
        Candidate c;
        uint64_t m=0;
        if (!nearest_person(me,c.ptr,c.id,m,c.distance,4.f)) break;
        g_near_skip.push_back(c.ptr);
        if (c.ptr==ui.observer || g_editor_peds.count(c.ptr) || !read(c.id,c.ptr,m,c.snapshot)) continue;
        if (camera) {
            auto v=coords_of(c.id);
            float x=v.x-origin.x,y=v.y-origin.y,z=v.z-origin.z;
            float distance=std::sqrt(x*x+y*y+z*z);
            if (distance>.05f)
                c.alignment=((y*std::cos(yaw)-x*std::sin(yaw))*std::cos(pitch)+z*std::sin(pitch))/distance;
            if (c.alignment>best) best=c.alignment,ui.suggested=int(ui.crowd.size());
        }
        ui.crowd.push_back(std::move(c));
    }
    g_near_skip=std::move(skip);
    g_near_skip_model=model;
}
void confirm(int i)
{
    if (i<0 || i!=ui.selected || i>=int(ui.crowd.size())) return;
    const auto& c=ui.crowd[i];
    auto me=real_player_ped();
    Look x;
    if (available() && ui.load==g_load_over_gen && ui.observer==real_player_ptr() &&
        me.valid() && me.lo==ui.observerId.lo && me.hi==ui.observerId.hi &&
        !g_editor_peds.count(c.ptr) && c.ptr!=cc_doll_ptr() &&
        ped_ptr_by_handle(c.id)==c.ptr && read(c.id,c.ptr,c.snapshot.model,x) && x==c.snapshot) {
        auto a=coords_of(me),b=coords_of(c.id);
        float dx=a.x-b.x,dy=a.y-b.y,dz=a.z-b.z;
        if ((b.x || b.y || b.z) && dx*dx+dy*dy+dz*dz<16.f &&
            ui.load==g_load_over_gen && start(x)) {
            ui.captured=x;
            return;
        }
    }
    ui.crowd.clear();
    ui.selected=ui.suggested=-1;
    ui.show(Browser::Crowd);
    g_cc_note="Person changed or left. Scan again. Nobody captured.";
}
void nearby()
{
    auto me=real_player_ped();
    vise::NativeHandle h{};
    uintptr_t p=0;
    uint64_t m=0;
    float distance=0;
    const auto skip=g_near_skip;
    const auto skipModel=g_near_skip_model;
    g_near_skip={cc_doll_ptr()};
    g_near_skip_model=CC_DOLL_JASON;
    bool found=me.valid() && nearest_person(me,p,h,m,distance,4.f);
    g_near_skip=skip;
    g_near_skip_model=skipModel;
    Look x;
    if (!found || p==real_player_ptr() || g_editor_peds.count(p) || !read(h,p,m,x)) {
        g_cc_note="No stable, eligible adult within 4 m. No other person substituted.";
        return;
    }
    // The source never becomes an edit target. Keep even if preview fails.
    ui.captured=x;
    start(x);
}
void back()
{
    if (ui.page==Browser::Preview) {
        if (ui.session && g_pe.session==ui.session) g_pe.leave();
        g_doll.want=false;
        ui.returning=true;
        ui.show(ui.parent);
        ui.session=0;
        g_cc_note="Preview cancelled. World edits unchanged.";
    } else if (ui.page==Browser::Crowd || ui.page==Browser::Library || ui.page==Browser::Outfits) {
        ui.show(Browser::Models);
        g_cc.search=ui.search;
    } else ui.show(Browser::Closed);
}
void tick()
{
    if (!g_cc.open) {
        if (ui.page!=Browser::Closed || ui.returning || ui.lead) ui=Browser{};
        return;
    }
    if (ui.page==Browser::Crowd && (g_load_now || g_load_screen || ui.load!=g_load_over_gen)) back();
    if (ui.returning && g_doll.st==CcDoll::Off) {
        ui.returning=false;
        g_npc=CcNpc{};
        g_doll.model=0;
        g_doll.want_who=ui.lead;
        g_doll.want=g_ccam_doll_auto || ui.lead!=g_who_played;
    }
    if (ui.page==Browser::Preview && (g_load_screen || ui.load!=g_load_over_gen ||
        (g_doll.st==CcDoll::Off && !g_doll.want) || (ui.session && g_pe.session!=ui.session))) {
        back();
        g_cc_note=ui.why.empty()?"This person could not be loaded. Nothing changed.":ui.why;
    }
    if (ui.page==Browser::Preview) check();
    if (ui.page!=Browser::Closed && g_cc.page!=P_PEOPLE && !ui.returning) {
        if (ui.page==Browser::Preview) back();
        ui.show(Browser::Closed);
    }
}
void row(CcView& v,int action,int arg,const std::string& name,const std::string& hint={})
{
    cc_row(v,6,name,action,arg,hint);
    v.rows.back().transaction=ui.revision;
}
void rows(CcView& v)
{
    v.keys="Enter: select    Esc: back    F5: close";
    cc_row(v,2,"NPC VARIANTS");
    row(v,Back,0,ui.page==Browser::Preview?"Cancel preview":"Back");
    if (ui.returning) { cc_row(v,4,"Leaving preview ..."); return; }
    if (ui.page==Browser::Models) {
        row(v,Find,0,"Choose nearby adult","Camera hint / 4 m");
        row(v,Nearby,0,"Capture nearest adult","Within 4 m");
        if (ui.captured.model) {
            row(v,Record,-1,"Last capture",label(ui.captured.model));
            row(v,Save,-1,"Save last capture","Includes readable fields only");
        }
        row(v,Library,0,"Saved variants and imports","Open or refresh");
        cc_row(v,3,g_cc.search,A_SEARCH,0,"Search model, name or group");
        cc_row(v,4,"Choose a model to list every outfit. Faces may vary within one outfit.");
        const auto models=cc_face_people();
        for (int i:models) row(v,Model,i,g_people[i].second,g_people[i].first);
        if (models.empty()) cc_row(v,4,"No matching models. Check the search and people list.");
    } else if (ui.page==Browser::Crowd) {
        row(v,Find,0,"Scan again","Up to 8 adults");
        cc_row(v,4,"Camera hint only. Walls and people may block the view.");
        if (ui.crowd.empty()) cc_row(v,4,"No readable adults within 4 m.");
        for (int i=0;i<int(ui.crowd.size());++i) {
            const auto& c=ui.crowd[i];
            int d=int(c.distance*10+.5f);
            row(v,SelectAdult,i,std::string(i==ui.suggested?"Camera  ":"")+std::to_string(i+1)+"  "+label(c.snapshot.model),
                std::to_string(d/10)+"."+std::to_string(d%10)+" m / "+hex(c.snapshot.kit));
            if (ui.selected==i) row(v,ConfirmAdult,i,"Confirm #"+std::to_string(i+1),"Private preview");
        }
    } else if (ui.page==Browser::Outfits) {
        cc_row(v,2,label(ui.model));
        row(v,Refresh,0,"Refresh outfit IDs",std::to_string(ui.kits.size())+" outfits");
        if (ui.kits.empty()) cc_row(v,4,"No readable outfit list. Capture an encountered adult instead.");
        for (int i=0;i<int(ui.kits.size());++i) {
            auto [kit,pick]=ui.kits[i];
            row(v,Kit,i,"Outfit "+hex(kit),ui.frozen.count({ui.model,kit})?"Frozen preview":pick?"Stock ID":"No pick hint");
        }
        for (int i=0;i<int(ui.entries.size());++i)
            if (ui.entries[i].look.model==ui.model) row(v,Record,i,"Saved "+ui.entries[i].id,"Preview");
    } else if (ui.page==Browser::Library) {
        row(v,Refresh,0,"Refresh from disk",std::to_string(ui.invalid)+" rejected or unreadable");
        cc_row(v,4,"Use Saved characters for Ctrl+V import and Ctrl+C sharing.");
        for (int i=0;i<int(ui.entries.size());++i) {
            const auto& e=ui.entries[i];
            row(v,Record,i,label(e.look.model)+" "+e.id,e.incoming?"Import preview":"Saved");
        }
    } else {
        if (ui.loading()) {
            cc_row(v,4,!ui.find.on?"Waiting for the chosen outfit ...":
                "Looking for the outfit of the saved clothes ("+std::to_string(ui.find.tried)+" of "+std::to_string(ui.find.all)+") ...");
            return;
        }
        const auto& x=ui.target;
        cc_row(v,2,label(x.model)+" / "+hex(digest(x.encode())));
        cc_row(v,4,std::to_string(x.outfit.size())+" equipped, "+std::to_string(x.appearance.size())+
            " appearance, "+std::to_string(x.controls.size())+" controls");
        cc_row(v,4,!ui.checked?"Checking appearance ...":ui.matched?
            "Readable fields match. Hidden details unverified.":ui.differ>1?
            "The game left "+std::to_string(ui.differ-1)+" of the saved pieces off.":std::string("Partial only. Some fields unavailable or different."));
        cc_row(v,4,"Stock hair colour IDs checked only. Independent palette overrides unavailable.");
        if (g_pe.base_ok && ui.equipped) row(v,Keep,ui.session,"Use in NPC editor","No world change");
        row(v,Save,ui.session,"Save variant","Original snapshot");
        row(v,Export,ui.session,"Export original only","For edits use Saved characters");
    }
}
bool press(const CcRow& r)
{
    if (r.act<Open || r.act>ConfirmAdult) return false;
    if (g_cc.page!=P_PEOPLE || !g_npc_browse || ui.returning || g_cc.cmp) return true;
    if (r.act==Open && !g_pe.on && ui.page==Browser::Closed) {
        ui.lead=g_subj.on?g_subj.who:g_who_played;
        ui.show(Browser::Models);
        g_cc.f_age=g_cc.f_skin=g_cc.f_sex=0;
        g_cc_note="Outfit IDs select clothes. Save a preview to freeze readable appearance.";
        return true;
    }
    if (r.transaction!=ui.revision || ui.page==Browser::Closed) return true;
    if (r.act==Back) back();
    else if (r.act==Find && (ui.page==Browser::Models || ui.page==Browser::Crowd)) freeze();
    else if (ui.page==Browser::Crowd && r.act==SelectAdult && r.arg>=0 && r.arg<int(ui.crowd.size())) {
        ui.selected=r.arg;
        ui.refreshBinding();
    } else if (ui.page==Browser::Crowd && r.act==ConfirmAdult) confirm(r.arg);
    else if (r.act==Nearby && ui.page==Browser::Models) nearby();
    else if (r.act==Record && r.arg==-1 && ui.captured.model) start(ui.captured);
    else if (r.act==Record && r.arg>=0 && r.arg<int(ui.entries.size())) start(ui.entries[r.arg].look);
    else if (r.act==Library || (r.act==Refresh && ui.page==Browser::Library)) {
        if (r.act==Library) ui.search=g_cc.search;
        scan();
        ui.show(Browser::Library);
    } else if (r.act==Model || (r.act==Refresh && ui.page==Browser::Outfits)) {
        if (r.act==Model) ui.modelIndex=r.arg,ui.search=g_cc.search;
        const auto& hs=cc_people_hashes();
        if (ui.modelIndex<0 || ui.modelIndex>=int(hs.size())) return true;
        ui.model=hs[ui.modelIndex];
        ui.kits=catalogue(ui.model);
        scan();
        ui.show(Browser::Outfits);
    } else if (r.act==Kit && r.arg>=0 && r.arg<int(ui.kits.size())) {
        Look x;
        x.model=ui.model;
        x.kit=ui.kits[r.arg].first;
        auto it=ui.frozen.find({x.model,x.kit});
        start(it==ui.frozen.end()?x:it->second);
    } else if (r.act==Save || r.act==Export) {
        const auto& x=r.arg==-1?ui.captured:ui.target;
        auto folderName=r.act==Save?"saved":"export";
        if (store(x,folderName)) {
            g_cc_note=std::string("Snapshot in modmee_variants/")+folderName+"/"+hex(x.model)+"-"+hex(digest(x.encode()))+".mmnpc";
            if (r.act==Save) scan();
        } else g_cc_note="Snapshot invalid or could not be written. Existing presets kept.";
    } else if (r.act==Keep && ui.equipped && g_pe.base_ok && ui.session>0 && r.arg==g_pe.session && r.arg==ui.session) {
        g_pe.changed();
        ui.show(Browser::Closed);
        g_cc.page=P_BODY;
        g_cc_note="Private draft. Save edits in Saved characters. Apply to all twice changes the world.";
    }
    return true;
}
} // namespace variants

// Script thread only. Index stable addresses, never simulate actions or build
// offscreen pages to obtain their labels.
namespace finder_ui {
using namespace ::finder;
int stride=1;
struct Dialog {
    bool active=false,numeric=false;
    int page=0,selected=0,slot=0;
    uint32_t load=0,lead=0;
    uint64_t view=0,lo=0,hi=0;
    uintptr_t actor=0;
    CcRow row;
    Range range;
    std::string query,error,language;
    std::vector<Destination> index;
    std::vector<int> hits;
    void refresh(){
        selected=0;
        hits=rank(index,query);
    }
} box;
int quietPage=0,quietRow=-1;
Range bounds(const CcRow& r){
    if(r.kind!=1||r.rest||g_pe.on)return {};
    int i=r.arg;
    switch(r.act){
    case A_FS:{
        if(i<0||i>=FS_N||FS_CTLS[i].toggle)return {};
        float scale=cc_fs_scale(i)?100.f:1000.f;
        return {FS_CTLS[i].lo*scale,FS_CTLS[i].hi*scale,scale==100?"%":"mm"};
    }
    case A_CF:if(i>=0&&i<CF_N)return {CF_CTLS[i].lo,FIT_HI,"cm"};break;
    // ui3 (12-19): the Motion, worn-piece shape and anatomy sliders take a typed number too (cc_set_row maps them linearly)
    case A_JG:if(i>=0&&i<JG_N){
        if(i==JG_HEIGHT)return {JG_CTLS[i].lo,JG_CTLS[i].hi,"mm"};
        return {JG_CTLS[i].lo*100,JG_CTLS[i].hi*100,"%"};
    }break;
    case A_CM:{
        const float high=cm_hi();
        if(i>=0&&i<CM_N&&high>CM_LO)return {CM_LO*1000,high*1000,"mm"};
    }break;
    case A_SIZE:return {cc_size_floor(),CC_MAX_SIZE,"scale"};
    case A_FAT:case A_MUSCLE:return {CC_MACRO_LO[r.act-A_FAT],CC_MACRO_HI[r.act-A_FAT],"offset"};
    case A_FINISH:if(i>=0&&i<finish::Count&&i!=finish::Tier)return {float(finish::low(i)),float(finish::high(i,g_cc_who==PERSCHAR_JASON)),"%"};break;
    case A_SKIN:case A_WARMTH:return {-100,100,"%"};
    case A_WET:return {0,100,"%"};
    case regional_ui::adjust:return {-1,1,"offset"};
    case A_PAIR:if(i>=0&&i<int(std::size(CC_PAIRS))){
        auto p=CC_PAIRS[i];float low,high;
        cg_pair_range(p.m,p.l,low,high);
        return {low,high,"offset"};
    }break;
    case A_CTL:if(i>=0&&i<int(g_cc_ctls.size())){
        auto c=g_cc_ctls[i];
        float base=cc_base_of(c.id);
        if(c.rev)return {base-CC_MAX_CTL,base-CC_MIN_CTL,"offset"};
        return {CC_MIN_CTL-base,CC_MAX_CTL-base,"offset"};
    }break;
    }
    return {};
}
int increment(const CcRow& r){
    auto limits=bounds(r);
    return limits.high>limits.low?stride:1;
}
std::vector<Destination> destinations(const CcView& now){
    std::vector<Destination> result;
    const auto pages=cc_pages();
    auto add=[&](int p,int action,int arg,std::string name,std::string group,std::string key="",int kind=-1){
        if(std::find(pages.begin(),pages.end(),p)==pages.end())return;
        const auto& lang=g_ui_language;
        std::string terms=normalize(name+" "+lang.display(name)+" "+group+" "+lang.display(group)+" "+key);
        result.push_back({p,action,arg,kind,name,group,key,std::move(terms)});
    };
    for(size_t j=0;j<pages.size() && j<now.tabs.size();++j){
        auto name=now.tabs[j];
        size_t start=name.find_first_not_of(" 0123456789");
        if(start!=std::string::npos)add(pages[j],0,0,name.substr(start),"Page");
    }
    auto settings=su_settings();
    for(int i=0;i<int(settings.size());++i)add(P_SETTINGS,A_SETTING,i,settings[i].label,"Settings",settings[i].head);
    for(int i=0;i<FS_N;++i)add(P_FACE,A_FS,i,FS_CTLS[i].label,"Face",FS_CTLS[i].sect);
    for(int i=0;i<CF_N;++i)add(P_EXTRA,A_CF,i,CF_CTLS[i].label,"Clothes fit");
    if(!g_pe.on){
        for(int j=0;j<int(g_cc_ctls.size());++j){
            auto& c=g_cc_ctls[j];
            if(cc_hidden(c))continue;
            auto group=std::find(g_cc_groups.begin(),g_cc_groups.end(),c.group);
            if(group==g_cc_groups.end())continue;
            int pg=int(group-g_cc_groups.begin());
            auto pair=cc_pair_of(c.id);
            if(pair&&pair->l==c.id&&cg_has(pair->m))continue;
            if(pair&&pair->m==c.id)add(pg,A_PAIR,int(pair-CC_PAIRS),pair->label,c.group);
            else add(pg,A_CTL,j,cc_slider_name(c),c.group,variants::hex(c.id));
        }
        add(P_BODY,A_SIZE,0,"Height and build","Body");
        add(P_BODY,A_SKIN,0,"Skin tone","Body");
        add(P_BODY,A_WARMTH,0,"Skin warmth","Body");
        add(P_BODY,A_WET,0,"Wet skin","Body");
        if(shape_library::regular())add(P_BODY,A_FINISH_OPEN,0,"Proportions and skin","Body");
        for(int g:{0,1}){
            if(cc_macro_n(A_FAT+g))add(P_BODY,A_FAT+g,0,g?"Muscle (all parts together)":"Body fat (all parts together)","Body");
            bool available=false;
            regional_ui::members(g,[&](int,uint32_t,uint32_t){available=true;});
            if(available&&!g_subj.cross)add(P_BODY,regional_ui::adjust,g,g?"Regional muscle":"Regional fat","Body");
        }
        add(P_SAVED,A_LOCAL_REPORT,0,"Save local diagnostic report","Saved characters");
        add(P_SAVED,A_SLOT_NEW,0,"Save current character","Saved characters");
        for(auto& s:g_cc_slots)add(P_SAVED,A_SLOT,s.n,s.custom.empty()?"Character "+std::to_string(s.n)+" - "+s.label:s.custom,
                                    "Saved characters","#"+std::to_string(s.n));
    }
    for(int j=0;j<WD_NPAGES;++j)
        for(int kind:wd_page_kinds(j,wd_ui_sex()))
            add(P_WD-j,0,0,WD_SHORT[kind],WD_PAGES[j].tab,WD_ONE[kind],kind);
    const auto& hashes=cc_people_hashes();
    for(int i=0;i<int(g_people.size())&&i<int(hashes.size());++i)
        if(!not_offered(hashes[i])&&!model_child(hashes[i]))
            add(P_PEOPLE,cc_people_edit()?A_NPC:A_PERSON,i,g_people[i].second,"People",g_people[i].first);
    return result;
}
void draw(CcView& v){
    if(!box.active)return;
    v.rows.clear();v.kinds.clear();v.kind_changed.clear();v.kind_count.clear();v.worn.clear();
    v.kind=-1;v.enter.clear();v.desc.clear();v.hidden.clear();
    v.can_save=v.can_reset=v.can_cmp=v.can_surprise=v.can_undo=v.can_redo=false;
    v.note=box.error;
    v.keys="Ctrl+V paste   Enter / A confirm   Esc / B cancel";
    cc_row(v,2,box.numeric?box.row.text:"FIND IN F5");
    cc_row(v,3,box.query,A_NONE,0,box.numeric?"Type a number":"Type words or paste Unicode");
    v.sel=1;
    if(box.numeric){
        char range[96];
        snprintf(range,sizeof range,"%.4g to %.4g %s   /   values clamp to range",box.range.low,box.range.high,box.range.unit.c_str());
        cc_row(v,4,range);
        cc_row(v,4,"Current: "+box.row.value);
    }else{
        if(box.hits.empty())cc_row(v,4,"No destinations found");
        int start=std::max(0,box.selected-3);
        for(int i=start;i<std::min(start+8,int(box.hits.size()));++i){
            auto& d=box.index[box.hits[i]];
            if(i==box.selected)v.sel=int(v.rows.size());
            cc_row(v,6,g_ui_language.display(d.label),0,i,d.context+" "+d.key);
        }
        v.desc="Up/Down choose. Enter highlights without activating.";
    }
}
void jump(const CcView& now){
    if(box.hits.empty())return;
    auto d=box.index[box.hits[box.selected]];
    if(d.action==A_SLOT)cc_slots_scan();
    auto current=destinations(now);
    if(std::find(current.begin(),current.end(),d)==current.end()){
        box.error="Destination changed. Choose again.";
        box.index=std::move(current);box.refresh();return;
    }
    if(g_sup.active())su_prev_back("search navigation");
    g_cc.page=d.page;g_cc.search.clear();g_cc.sel=0;++g_cc.top;
    if(d.page==P_PEOPLE)g_cc.f_who=g_who_played,g_cc.f_sex=g_cc.f_age=g_cc.f_skin=0;
    if(d.kind>=0)g_wd_sel[cc_wd_index(d.page)]=d.kind;
    CcView target;cc_build(target);
    box={};
    if(d.action){
        auto it=std::find_if(target.rows.begin(),target.rows.end(),[&](const CcRow& r){
            return r.act==d.action&&r.arg==d.arg&&!r.rest&&
                   (d.action==A_CTL||r.text.substr(0,r.text.find('\x1f'))==d.label);
        });
        if(it==target.rows.end()){g_cc_note="Destination unavailable. Nothing activated.";return;}
        g_cc.sel=int(it-target.rows.begin());
    }
    quietPage=g_cc.page;quietRow=g_cc.sel;
    g_cc_note="Highlighted only. Press again to use.";
}
std::string clipboard(){
    std::string s;
    if(OpenClipboard(nullptr)){
        HANDLE data=GetClipboardData(CF_UNICODETEXT);
        size_t cap=data?GlobalSize(data)/sizeof(wchar_t):0;
        if(cap && cap<=2048)if(auto p=static_cast<const wchar_t*>(GlobalLock(data))){
            size_t n=wcsnlen_s(p,cap);
            if(n && n<cap && n<=96 && !wmemchr(p,L'\r',n) && !wmemchr(p,L'\n',n))
                s=ix_u8(std::wstring(p,n));
            GlobalUnlock(data);
        }
        CloseClipboard();
    }
    return s;
}
void cc_set_bridge(const CcRow&,float);
struct Keys {
    bool find=false,number=false,step=false,paste=false,ok=false,cancel=false,prev=false,next=false;
};
bool route(const CcView& now,const std::vector<CcEv>& events,bool front,Keys keys){
    const auto [find,number,step,paste,ok,cancel,prev,next]=keys;
    bool ready=front&&!g_load_screen&&!g_load_now&&!g_cc.cmp&&!g_ccm.st&&!g_slot_edit.n&&
               !fc_pending()&&!g_su_surp.on&&!body_preset::browsing&&variants::ui.page==variants::Browser::Closed;
    auto row=g_cc.sel>=0&&g_cc.sel<int(now.rows.size())?&now.rows[g_cc.sel]:nullptr;
    if(!box.active){
        if(!ready || (!find&&!number&&!step))return false;
        if(step){
            stride=stride==1?2:stride==2?5:stride==5?10:1;
            g_cc_note="Slider step x"+std::to_string(stride);
            return true;
        }
        auto limit=row?bounds(*row):Range{};
        if(!find&&(!row||!(limit.high>limit.low)||g_doll.veiled||g_doll.st!=CcDoll::On||
                   g_bs_on||g_subj.cross||!g_subj.on||g_subj.who!=g_cc_who)){
            g_cc_note="Choose a ready face, fit or body slider.";return true;
        }
        box.active=true;box.numeric=!find;
        box.page=g_cc.page;box.load=g_load_over_gen;box.lead=g_cc_who;box.view=now.view_session;
        box.actor=g_doll.ptr;box.lo=g_doll.h.lo;box.hi=g_doll.h.hi;
        box.language=g_ui_language.code;
        if(find){
            if(g_people.empty())people_load();
            if(!g_pe.on&&!g_npc_browse)cc_slots_scan();
            box.index=destinations(now);box.refresh();
        }else{
            box.row=*row;box.range=limit;box.slot=g_cc.sel;
        }
        return true;
    }
    if(!ready||cancel||box.page!=g_cc.page||box.load!=g_load_over_gen||box.lead!=g_cc_who||
       box.view!=now.view_session||box.language!=g_ui_language.code||box.actor!=g_doll.ptr||
       box.lo!=g_doll.h.lo||box.hi!=g_doll.h.hi||
       (box.numeric&&(g_bs_on||g_subj.cross||!g_subj.on||g_subj.who!=g_cc_who||!row||box.slot!=g_cc.sel||!(box.row==*row)||!(box.range==bounds(*row))||
                     g_doll.st!=CcDoll::On||g_doll.veiled||g_doll.model||(g_doll.want_who!=g_cc_who&&g_doll.want_who)))){
        box={};g_cc_note=cancel?"Cancelled.":"Selection changed. Entry cancelled.";return true;
    }
    auto old=box.query;
    for(const auto& e:events)if(e.type==editor_input::Text&&e.matches_row(now)){
        if(e.a==8)ix::erase_last(box.query);
        else if(e.a==27)box.query.clear();
        else if(e.a>=32&&e.a<127&&box.query.size()<96)box.query+=char(e.a);
    }
    if(paste){
        auto text=clipboard();
        if(!text.empty()&&text.size()+box.query.size()<=96)box.query+=text;
        else box.error="Paste one short line.";
    }
    if(old!=box.query){box.error.clear();if(!box.numeric)box.refresh();}
    if(!box.numeric){
        int n=int(box.hits.size());
        if(n&&(prev||next))box.selected=(box.selected+n+(next?1:-1))%n;
        if(ok)jump(now);
    }else if(ok){
        float fraction=0;
        if(!box.range.fraction(box.query,fraction))box.error="Enter a finite decimal number.";
        else{
            g_cc_undo_key=0;
            cc_set_bridge(*row,fraction);
            g_cc_undo_key=0;
            box={};
        }
    }
    return true;
}
bool input(const CcView& now,const std::vector<CcEv>& events,bool front,const CcPadHit& pad,
           CcKey& enter,CcKey& escape,CcKey& up,CcKey& down){
    static CcKey findKey,numberKey,stepKey,pasteKey;
    Keys keys;
    keys.find=cc_key('K',findKey,false)&&GetAsyncKeyState(VK_CONTROL)<0;
    keys.number=cc_key(VK_F3,numberKey,false);
    keys.step=cc_key(VK_F6,stepKey,false);
    keys.paste=cc_key('V',pasteKey,false)&&GetAsyncKeyState(VK_CONTROL)<0;
    if(box.active){
        keys.ok=cc_key(VK_RETURN,enter,false)||pad.a;
        keys.cancel=cc_key(VK_ESCAPE,escape,false)||pad.b;
        keys.prev=cc_key(VK_UP,up,true)||pad.up;
        keys.next=cc_key(VK_DOWN,down,true)||pad.dn;
        for(auto& event:events)if(event.type==editor_input::Close)keys.cancel=true;
    }
    return route(now,events,front,keys);
}
}

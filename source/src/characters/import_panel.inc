// Publish by value, just like the rest of F5. Requests outlive the editor
// doll. Only accept Close from the displayed import, never another visit.
namespace panel {
std::string name;
uint64_t id=0, started=0, next=0, until=0;
CcView original;
CcCam framing;
bool hosted=false,tracking=false,carry=false;
void begin(const std::filesystem::path& path,uint64_t sequence,bool useViewer=false){
    hosted=useViewer;tracking=carry=false;
    framing=g_ccam;
    {
        std::lock_guard<std::mutex> lock(g_ccui.mx);
        original=g_ccui.view;
    }
    char buf[64]{};
    std::ifstream(path).getline(buf,sizeof buf);
    name=*buf?buf:"Imported character";
    for(auto& c:name) if(c<32||c>126||c=='|') c=' ';
    id=sequence;
    started=GetTickCount64();
    next=until=0;
}
void track(bool front){
    if(!hosted||!id||g_cc.open)return;
    if(!front||in_load()||!real_player_ptr()){
        if(tracking)cc_cam_close();
        tracking=false;return;
    }
    if(!tracking){
        g_ccam=framing;g_ccam.held=false;tracking=true;
    }
    cc_cam_tick(real_player_ptr());
}
void show(const std::string& message,bool busy=true){
    const auto now=GetTickCount64();
    if(!id||(busy&&now<next))return;
    next=now+120;
    CcView v=original;
    v.import_id=v.view_session=id;
    v.open=v.inline_load=true;g_import_panel=true;
    v.load=0;v.can_save=v.can_reset=v.can_undo=v.can_redo=v.can_cmp=v.can_surprise=false;
    if(v.tabs.empty())v.tabs={"Character","Face","Body"};
    v.tab_changed.resize(v.tabs.size());
    v.who=g_who_played==PERSCHAR_JASON?2:1;
    v.rows.clear();v.kinds.clear();
    cc_row(v,2,busy?"PREPARING CHARACTER":"PREVIEW PAUSED");
    cc_row(v,4,message);
    cc_row(v,0,busy?"Cancel":"Back to characters",983,0,busy?"Esc":"");
    v.rows.back().pic=83;
    v.sel=2;
    v.base=name;
    v.note.clear();
    v.busy=busy?1+int((now/120)%8):0;
    v.desc.clear();
    v.keys=busy?"Esc to cancel   /   "+std::to_string((now-started)/1000)+" s":"Returning to Character";
    std::lock_guard<std::mutex> lk(g_ccui.mx);
    if(g_ccui.view.import_id!=id)g_ccui.ev.clear();
    const bool opening=v.open && !g_ccui.view.open;
    publish_panel(g_ccui.view,std::move(v));
    if (opening) if (HWND wnd=g_cc_wnd.load()) PostMessageW(wnd,WM_NULL,0,0);
}
void handedOff(){until=0;carry=hosted&&tracking;tracking=hosted=false;original={};}
bool resumeView(){
    if(!carry)return false;
    carry=false;
    return true;
}
void hide(){
    if((tracking||carry)&&!g_cc.open)cc_cam_close();
    tracking=carry=hosted=false;original={};
    std::lock_guard<std::mutex> lk(g_ccui.mx);
    if(id && g_ccui.view.import_id==id){
        g_ccui.ev.clear();
        publish_panel(g_ccui.view,CcView{});
    }
    id=until=0;g_import_panel=false;
}
bool cancelled(){
    if(!id)return false;
    if(gameFront() && (cc_key(g_cfg.editor_vk,g_story_key,false) || (GetAsyncKeyState(VK_ESCAPE)&0x8000)))return true;
    std::lock_guard<std::mutex> lk(g_ccui.mx);
    if(g_ccui.view.import_id!=id)return false;
    bool cancel=false;
    for(const auto& e:g_ccui.ev)
        if((e.type==editor_input::Close || (e.type==editor_input::Press&&e.act==983)) && e.view_session==id)cancel=true;
    g_ccui.ev.clear();
    return cancel;
}
void report(const std::string& message){
    until=GetTickCount64()+900;
    show(message,false);
}
bool dismissing(uint64_t now){
    if(!until)return false;
    track(gameFront());
    if(now>=until || in_load() || g_cc.open || cancelled()){
        hide();
        if(!in_load()&&!g_cc.open&&gameFront())g_story_open={g_now+2.,g_load_over_gen,g_who_played,g_cfg.editor_vk};
    }
    return until!=0;
}
}

// The same F5 presentation and camera follow the verified copy.
// Only its mesh, fit file and frame size receive edits.
namespace studio {
using Shape=modmee::motion::Body;
int page=0;
bool deferred=false;
namespace fit=modmee::motion;
Shape shape{};
regional::State regions{};
struct Change {Shape shape;regional::State regions;};
std::vector<Change> undo,redo;
CcKey prior,nextTab,del;
int lastDrag=-1;double lastChange=0;
std::string hint;
uint64_t session=0,identity=0;
uintptr_t owner=0;
int index=-1,selected=0;
CcKey esc,up,down,left,right,enter;
std::filesystem::path file(){
    return folder()/std::to_wstring(index)/(visual::view.lead==PERSCHAR_JASON?L"body-jason-v2.txt":L"body-lucia-v2.txt");
}
uint64_t fingerprint(){
    std::ifstream in(folder()/std::to_wstring(index)/L"kits/additem-arm3-f/manifest.txt",std::ios::binary);
    uint64_t h=14695981039346656037ULL;
    unsigned n=0;char ch;
    while(in.get(ch)){
        if(++n>16384)return 0;
        h=(h^static_cast<unsigned char>(ch))*1099511628211ULL;
    }
    if(!n||!in.eof())return 0;
    return h^model_mesh::regions.hash;
}
bool read(Shape& value){
    if(!identity)return false;
    std::ifstream in(file());
    Shape next{};
    uint64_t key=0;
    if(!(in>>key)||key!=identity)return false;
    for(int j=0;j<int(next.size());j++){
        if(j==fit::Iris&&(in>>std::ws).eof())break; // earlier 90-value fit
        if(!(in>>next[j])||next[j]<fit::bottom(j)||next[j]>fit::top(j)||
           (next[j]&&!fit::supported(j,model_mesh::regions.mask)))return false;
    }
    if(!(in>>std::ws).eof())return false;
    value=next;return true;
}
bool save(){
    if(!identity || identity!=fingerprint())return false;
    const auto dest=file();
    const auto tmp=dest.wstring()+L"."+std::to_wstring(session)+L".tmp";
    std::string row=std::to_string(identity);
    for(int x:shape)row+=' '+std::to_string(x);
    row+='\n';
    auto h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD wrote=0;
    bool ok=WriteFile(h,row.data(),DWORD(row.size()),&wrote,nullptr)&&wrote==row.size()&&FlushFileBuffers(h);
    CloseHandle(h);
    if(!ok || !MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        DeleteFileW(tmp.c_str());return false;
    }
    Shape check{};
    return read(check)&&check==shape;
}
// F5's regular page renderer and event queue, with private values. Only
// controls with an imported-mesh target enter this dispatch table.
enum { Character,FacePage,BodyPage,ChestPage,BellyPage,HipsPage,ArmsPage,
       LegsPage,BackPage,NeckPage,Proportions,RigPage,ClothingPage,PageCount };
enum { Adjust=2100,UseLead,Return,SaveFit,ResetFit,UndoFit,RedoFit,Regional };
void rows(CcView& v,const std::string& name,bool jason,unsigned mask){
    v.open=v.model_edit=true;v.import_id=v.view_session=session;
    v.who=jason?2:1;v.base=name+(jason?": Jason's fit":": Lucia's fit");
    v.tabs={"Character","Face","Body"," Chest"," Belly and waist"," Hips and butt",
            " Arms and shoulders"," Legs"," Back"," Neck and head"," Proportions","Fit","Clothes"};
    v.tab_changed.resize(v.tabs.size());v.tab=page;v.note=hint;
    v.sel=selected;v.can_undo=!undo.empty();v.can_redo=!redo.empty();
    v.can_save=v.can_reset=true;v.can_cmp=false;v.cam=g_ccam.view;
    v.keys="Drag to adjust   Right-click to reset   PgUp/PgDn tabs   F5 play";
    auto slider=[&](const char* label,int k){
        const int n=shape[k],lo=fit::bottom(k),hi=fit::top(k);
        char shown[32]{};
        if(k==fit::Height)snprintf(shown,sizeof shown,"%.3f",1+n*.001);
        else if(k>=fit::Layer)snprintf(shown,sizeof shown,"%+d mm",n);
        else if(k==fit::Follow)snprintf(shown,sizeof shown,"%d %%",n+100);
        else if(k>=fit::ShoulderWidth)snprintf(shown,sizeof shown,"%+.1f cm",n*.1);
        else if(k>=fit::Face){
            const auto& c=FS_CTLS[fit::faceControl(k-fit::Face)];
            double value=n*.01*(n>0?c.hi:-c.lo);
            if(std::max(-c.lo,c.hi)>.05)snprintf(shown,sizeof shown,"%+.1f %%",100*value);
            else snprintf(shown,sizeof shown,"%+.1f mm",1000*value);
        }else if(k==1||k==2||(k>=10&&k<30)||k>=40)snprintf(shown,sizeof shown,"%+.2f",n*.05);
        else snprintf(shown,sizeof shown,"%d %%",100+n);
        cc_row_slider(v,label,shown,float(n),float(lo),float(hi),0,n!=0,Adjust,k);
        auto& r=v.rows.back();r.key=uint32_t(k+1);
        if(k>=fit::Torso&&k<10&&!(mask&(1u<<k))){r.rest=true;r.value="Bone missing";}
    };
    const unsigned mapped=model_mesh::regions.mask;
    if(page==Character){
        cc_row(v,2,"CUSTOM CHARACTER");
        cc_row(v,0,jason?"Use Jason body":"Use Lucia body",UseLead);
        cc_row(v,0,"Save fit",SaveFit);
        cc_row(v,0,"Reset fit",ResetFit);
        cc_row(v,0,"Undo",UndoFit);cc_row(v,0,"Redo",RedoFit);
        cc_row(v,0,jason?"Return to Jason":"Return to Lucia",Return);
        cc_row(v,4,"Press F5 to play. Open it again to keep editing.");
    }else if(page==BodyPage){
        cc_row(v,2,"The whole body");
        slider("Height and build",fit::Height);
        slider("Body weight",0);slider("Body fat (all parts together)",1);slider("Muscle (all parts together)",2);
        for(int g:{0,1}){
            regional::Spread spread;
            if(g)for(int k:fit::muscleSlots)spread.add(float(shape[k]));
            else for(int k:fit::fatSlots)spread.add(float(shape[k]));
            float amount=regions[g].amount;
            char value[40];
            snprintf(value,sizeof value,"%+.2f%s",amount*.05,spread.mixed?" mixed":"");
            cc_row_slider(v,g?"Regional muscle":"Regional fat",value,amount,-20,20,0,amount!=0,Regional,g);
        }
        cc_row(v,0,jason?"Use Jason body":"Use Lucia body",UseLead);
        cc_row(v,4,"Use Clothes to adjust mapped layers. Skin effects need separate materials.");
    }else if(page==FacePage){
        const char* section="";
        for(int i=0;i<fit::ShoulderWidth-fit::Face;i++){
            if(!fit::supported(i+fit::Face,mapped))continue;
            const auto& c=FS_CTLS[fit::faceControl(i)];
            if(strcmp(section,c.sect)){section=c.sect;cc_row(v,2,section);}
            slider(c.label,fit::Face+i);
        }
        if((mapped&0xe00u)!=0xe00u)cc_row(v,4,"Separate iris, pupil and teeth surfaces unlock more sliders on import.");
    }else if(page==RigPage){
        for(int k=3;k<10;k++)slider(fit::labels[k],k);
        slider("Torso depth",39);
        slider(CF_CTLS[6].label,fit::ShoulderWidth);
        slider(CF_CTLS[7].label,fit::ArmLength);
    }else if(page==ClothingPage){
        outfits::rows(v);
        if(!(mapped&0x1feu))cc_row(v,4,"Import a garment as a layer to adjust its fit separately.");
        else{
            cc_row(v,2,"Fit across layers");
            slider(modmee::finish::labels[modmee::finish::Fit],fit::Follow);
            for(int i=0;i<6;i++)slider(CF_CTLS[i].label,fit::Clothes+i);
            for(int i=0;i<fit::MaxLayers;i++)if(mapped&(2u<<i)){
                cc_row(v,2,"Layer "+std::to_string(i+1));
                for(int j=0;j<6;j++)slider(CM_CTLS[j].label,fit::Layer+i*6+j);
            }
        }
    }else if(page==Proportions){
        for(int k=0;k<modmee::finish::Fit;k++)slider(modmee::finish::labels[k],30+k);
    }else{
        auto named=[&](uint32_t id,int slot,const char* label=nullptr){
            for(auto& n:CC_NAMES)if(n.id==id&&v.tabs[page].compare(1,std::string::npos,n.group)==0){
                slider(label?label:n.label,slot);return;
            }
        };
        int j=0;
        for(auto& p:CC_PAIRS){
            if(j<19)named(p.m,j<12?fit::fatSlots[j]:40+j-12,p.label);
            ++j;
        }
        j=0;
        for(auto id:CC_MUSCLE)if(j<14)named(id,fit::muscleSlots[j++]);
        for(int k=0;k<3;k++)named(fit::singles[k],47+k);
    }
    v.sel=std::clamp(v.sel,0,std::max(0,int(v.rows.size())-1));
}
void hide(){
    if(!session)return;
    cc_cam_close();g_import_panel=false;
    std::lock_guard<std::mutex> lock(g_ccui.mx);
    if(g_ccui.view.import_id==session){
        g_ccui.ev.clear();publish_panel(g_ccui.view,CcView{});
    }
    session=0;
}
void end(){
    hide();reset_model_mesh();deferred=false;owner=0;index=-1;identity=0;
    undo.clear();redo.clear();regions={};shape={};lastDrag=-1;
    fit::adjustment.store(0);fit::available.store(0);
}
void tab(int to){
    if(to<0||to>=PageCount)return;
    page=to;selected=(page==Character||page==BodyPage||page==FacePage)?1:0;
    lastDrag=-1;
    if(page==ClothingPage&&outfits::state.category>=0)cc_cam_view(outfits::framing(outfits::state.category));
    else cc_cam_view(page==FacePage?0:page==LegsPage?3:page==ChestPage||page==NeckPage?1:2);
}
void show(){
    session=appearance::next_sequence();g_import_panel=true;
    esc={};up={};down={};left={};right={};enter={};prior={};nextTab={};del={};
    if(panel::resumeView()){page=BodyPage;selected=1;lastDrag=-1;}
    else tab(BodyPage);
    hint="Edits apply to this imported model";
    std::lock_guard<std::mutex> lock(g_ccui.mx);
    g_ccui.ev.clear();
    if(HWND wnd=g_cc_wnd.load())PostMessageW(wnd,WM_NULL,0,0);
}
bool apply(const Shape& next){
    model_mesh::failure="Model is changing. Try again.";
    if(!visual::live()||!visual::ours(visual::view)||!visual::original(visual::view)||
       owner!=visual::view.model||index!=bank||!model_mesh::preview(next,index))return false;
    if(next[fit::Height]!=shape[fit::Height] && !frame_set(owner,next[fit::Height]*.001f)){
        model_mesh::preview(shape,index);model_mesh::failure="Height unavailable.";return false;
    }
    shape=next;fit::adjustment.store(fit::rig(shape));return true;
}
void update(){
    if(!visual::live()){end();if(g_import_panel)panel::hide();return;}
    if(in_load()||g_load_black||g_load_screen){hide();if(g_import_panel)panel::hide();return;}
    if(owner!=visual::view.model || index!=bank){
        end();
        if(bank<0||bank>=8)return;
        index=bank;owner=visual::view.model;model_mesh::prepare(index);identity=fingerprint();
        if(!read(shape))shape=leadBody;
        deferred=model_mesh::hasBody(shape)||shape[fit::Height];
        fit::adjustment.store(fit::rig(shape));
        if(editAfterLoad)show();
        editAfterLoad=false;
    }
    if(!outfits::state.message.empty()){
        hint=outfits::state.message;outfits::state.message.clear();
    }
    if(outfits::state.refit&&!outfits::busy()&&!g_bs_sv&&!g_bs_sq){
        outfits::state.refit=false;
        if(!model_mesh::preview(shape,index))hint="Outfit changed. Recheck the body fit.";
    }
    if(deferred && visual::view.hidden && !g_bs_sv && !g_bs_sq){
        deferred=false;auto next=shape;shape={};
        if(!apply(next)){
            std::fill(next.begin()+fit::Face,next.begin()+fit::ShoulderWidth,0);
            if(!apply(next)){
                fit::adjustment.store(0);
                hint="Mesh not verified. Retry from Character.";
            }else hint="Face landmarks unavailable. Body fit applied.";
        }
    }
    bool front=gameFront();
    if(front && cc_key(g_cfg.editor_vk,g_story_key,false)){
        if(session){hide();return;}
        show();
    }
    if(!session)return;
    auto pad=cc_pad_tick(front,true);
    if(front&&(pad.b||pad.toggle||cc_key(VK_ESCAPE,esc,false))){hide();return;}
    std::vector<CcEv> events;
    {
        std::lock_guard<std::mutex> lock(g_ccui.mx);
        if(g_ccui.view.import_id==session)events.swap(g_ccui.ev);
    }
    auto build=[](){
        CcView v;rows(v,library[index].name,visual::view.lead==PERSCHAR_JASON,fit::available.load());
        return v;
    };
    auto act=[&](int action,int k=0,float frac=0.f,int step=0,bool reset=false){
        if(action==Return){
            if(g_bs_sv||g_bs_sq||!front){hint="Wait until the save finishes.";return;}
            auto lead=visual::view.lead;
            hide();visual::leave("Return to player");end();
            g_story_open={g_now+2.,g_load_over_gen,lead,g_cfg.editor_vk};return;
        }
        if(deferred||g_bs_sv||g_bs_sq||outfits::busy()){hint="Waiting for the model or save.";return;}
        if(page==ClothingPage&&outfits::act(action,k,hint,selected))return;
        if(action==SaveFit){hint=save()?"Fit saved for this model.":"Could not verify fit file.";return;}
        auto proposed=regions;
        Shape next=shape;
        if(action==UndoFit){if(undo.empty())return;next=undo.back().shape;proposed=undo.back().regions;}
        else if(action==RedoFit){if(redo.empty())return;next=redo.back().shape;proposed=redo.back().regions;}
        else if(action==ResetFit){next={};proposed={};}
        else if(action==UseLead){
            proposed={};next=leadBody;
            for(int i=3;i<10;i++)next[i]=shape[i];
            std::copy(shape.begin()+fit::Face,shape.end(),next.begin()+fit::Face);
            next[0]=shape[0];next[39]=shape[39];
        }else if(action==Regional){
            if(page!=BodyPage || k<0 || k>1 || !std::isfinite(frac) || frac<0 || frac>1)return;
            auto& state=proposed[k];
            float amount=reset?0.f:std::clamp(step?state.amount+step:std::round(frac*40-20),-20.f,20.f);
            int i=0;
            auto change=[&](int slot){
                fit::set(next,slot,int(state.target(k!=0,i++,float(shape[slot]),amount,
                                                  float(fit::bottom(slot)),float(fit::top(slot)),true)));
            };
            if(k)for(int slot:fit::muscleSlots)change(slot);
            else for(int slot:fit::fatSlots)change(slot);
        }else if(action==Adjust){
            if(k==1||k==2)proposed[k-1]={};
            if(k<0||k>=int(next.size())||!std::isfinite(frac)||frac<0||frac>1)return;
            int lo=fit::bottom(k),hi=fit::top(k);
            fit::set(next,k,reset?0:step?shape[k]+step*(k>=fit::Height&&k<fit::ShoulderWidth?5:1):lo+int(std::lround(frac*(hi-lo))));
        }else return;
        if(next==shape&&proposed[0].amount==regions[0].amount&&proposed[1].amount==regions[1].amount)return;
        Change before{shape,regions};
        if(!apply(next)){
            const char* reason=model_mesh::failure;
            if(!reason||!*reason)reason="Model is changing. Try again.";
            if(hint!=reason)logf("MODEL fit skipped slot=%d control=%d reason=%s",index,k,reason);
            hint=reason;return;
        }
        regions=proposed;
        if(action==UndoFit){undo.pop_back();redo.push_back(before);}
        else{
            if(action==RedoFit)redo.pop_back();else redo.clear();
            if((action!=Adjust&&action!=Regional)||step||reset||lastDrag!=(action==Regional?200+k:k)||g_now-lastChange>.35){
                if(undo.size()>=128)undo.erase(undo.begin());
                undo.push_back(before);
            }
        }
        lastDrag=(action==Adjust||action==Regional)&&!reset&&!step?(action==Regional?200+k:k):-1;lastChange=g_now;
        hint="Live preview   /   Save fit to keep";
    };
    CcView v=build();
    for(const auto& e:events){
        if(!session||e.view_session!=session||!e.matches_row(v)||e.page!=page)continue;
        using namespace editor_input;
        if(e.type==Close){hide();return;}
        if(e.type==Tab)tab(e.a);
        else if(e.type==Save)act(SaveFit);
        else if(e.type==ResetAll)act(ResetFit);
        else if(e.type==Undo)act(UndoFit);
        else if(e.type==Redo)act(RedoFit);
        else if(e.type==Camera){
            if(page==ClothingPage)outfits::remember(e.a);
            cc_cam_view(e.a);
        }
        else if(e.type==Rotate)cc_cam_turn(-180.f*e.f,0);
        else if(e.type==Tilt)cc_cam_turn(0,90.f*e.f);
        else if(e.type==Zoom)cc_cam_zoom(e.f);
        else if(e.type==editor_input::Character){
            if(e.a==v.who)act(Return);
            else if(e.a==3)tab(BodyPage);
            else hint="Return to the active lead before switching.";
        }else if(e.a>=0&&e.a<int(v.rows.size())&&editor_input::row_event(e.type)){
            const auto& r=v.rows[e.a];selected=e.a;
            if(!r.rest && r.kind==1&&(e.type==Slider||e.type==Reset))act(r.act,r.arg,e.f,0,e.type==Reset);
            if(r.kind==0&&e.type==Press)act(r.act,r.arg);
        }
        if(!session)return;
        v=build();
    }
    if(front){
        if(pad.lb||cc_key(VK_PRIOR,prior,false))tab((page+PageCount-1)%PageCount);
        if(pad.rb||cc_key(VK_NEXT,nextTab,false))tab((page+1)%PageCount);
        if(pad.turn)cc_cam_turn(-140.f*pad.turn,0);
        if(pad.zoom)cc_cam_zoom(5.f*pad.zoom);
        v=build();
        int dir=(pad.dn||cc_key(VK_DOWN,down,true))-(pad.up||cc_key(VK_UP,up,true));
        int n=int(v.rows.size());
        if(dir)for(int i=0;i<n;i++){
            selected=(selected+n+dir)%n;
            if(v.rows[selected].kind<=1)break;
        }
        if(selected>=0&&selected<n){
            auto& r=v.rows[selected];
            int step=(pad.rt||cc_key(VK_RIGHT,right,true))-(pad.lf||cc_key(VK_LEFT,left,true));
            const bool reset=cc_key(VK_DELETE,del,false);
            if(!r.rest&&r.kind==1&&(step||reset))act(r.act,r.arg,0,step,reset);
            if(r.kind==0&&(pad.a||cc_key(VK_RETURN,enter,false)))act(r.act,r.arg);
        }
    }
    if(!session)return;
    if(front&&visual::view.hidden)cc_cam_tick(owner);
    else if(front&&g_ccam.held)cc_cam_tick(real_player_ptr());
    else if(!front&&g_ccam.held)cc_cam_close();
    v=build();
    std::lock_guard<std::mutex> lock(g_ccui.mx);
    publish_panel(g_ccui.view,std::move(v));
}
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Included inside gstudio. One job at a time, the same containment as Inspect.
// A page owns only pixels, credit fields, opaque cursors and a reviewed model ID.
namespace browser {
using std::string;
enum Action { Source=18400, Sort, Preset, Search, Next, Prev, Review, Load, Login, Logout,
              Local, ConfirmLocal, Character, LocalCharacter, Category, Stop, Retry, Account, Back, Exit,
              Slot, Remove, Replace, Keep, PreviewOnly };
namespace ms=mgs::models::slots;
struct State {
    bool direct=false,account=false,configured=false,people=false,asCharacter=false,open=false,hub=false,busy=false,searched=false,local=false,cancelling=false;
    bool checked=false;
    long long expiry=0;
    int sort=0,selected=-1,pct=0,returnRow=0;
    uint64_t actor=0;
    string query,cursor,mode,message,step;
    std::vector<string> history;
    mgs::models::Page page;
    gtafits::Picture preview;
    // Imported characters (models/slots.hpp): the list, one open slot, the import chooser at 8/8, a two-press removal.
    ms::Scan slots;
    int slot=-1,armed=-1,armedAct=0;
    bool choose=false,fromLocal=false,slotLoaded=false,swept=false;
    bool listNote=false;  // message is a Remove's answer: shown under "Your imported characters", beside the tile it is about
    long long armedUntil=0,scanned=0;
};
State b;
uint64_t rev=1;
ms::Pictures pictures;
void shutdown(){pictures.stop();}
void jump(int i=0){++rev;++g_cc.top;g_cc.sel=i;}
long long nowMs(){
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void refreshSlots(bool force=false){
    const auto t=nowMs();
    if(!force&&b.scanned&&t<b.scanned+1000)return;
    b.scanned=t;
    try{
        const auto plugins=g_host.plugins();
        if(!b.swept){
            b.swept=true;
            if(const int moved=ms::sweep(plugins))
                logf("MODEL %d removed slot folder(s) moved to modmee_characters\\removed at game start (F5 Models)",moved);
        }
        b.slots=ms::scan(plugins);
    }catch(...){b.slots={};}
}
// 8/8 from this PC's folders, as the converter counts them (the search reply's count can be older).
bool full(){return b.slots.valid?b.slots.used>=8:b.page.slotsUsed==8;}
string fullLine(){
    return std::to_string(b.slots.valid?b.slots.used:8)+"/8 imported character slots used"+
        (b.slots.valid&&!b.slots.summary().empty()?": "+b.slots.summary():"")+".";
}
// Removals that wait for a game restart (owner 12-19 04:59: four Removes, the page kept saying 8/8 and "Remove one").
int pendingCount(){return b.slots.valid?b.slots.pending:0;}
string listHeading(){
    return "Your imported characters   "+std::to_string(b.slots.used)+"/8"+
        (pendingCount()>0?"  \xC2\xB7  "+std::to_string(b.slots.freeAfterRestart())+" free after restart":"");
}
string pendingLine(bool importing){
    const int n=pendingCount();
    return std::to_string(n)+" removed. Restart the game to free "+(n==1?"its slot":"their slots")+(importing?", then import.":".");
}
// Under Import as character at 8/8: a waiting removal is the way in (no push for another Remove).
string fullHelp(){return pendingCount()>0?pendingLine(true):fullLine()+" Import as character lets you choose one to replace.";}
string characterHint(const char* room){return !full()?room:pendingCount()>0?"Slots free after a restart":"Choose a slot to free";}
// One modmee.log line per Remove / Keep from this page (12-19: these left no trace, only "panel: click").
void logSlot(int n,const string& what,const ms::Result& done){
    const string how=done.outcome==ms::Outcome::Refused?"not "+what:
        what+(done.outcome==ms::Outcome::Pending?" (moves at next start)":what=="kept"?"":done.retired?" (module retired, moved now)":" (moved now)");
    logf("MODEL slot %d %s, F5 Models: %s",n,how.c_str(),done.message.c_str());
}
string importName(){
    if(b.fromLocal)return "your file";
    return b.selected>=0&&size_t(b.selected)<b.page.cards.size()?b.page.cards[b.selected].title:"the model";
}
void reset(){
    b={};g_cc.search.clear();jump();
}
void begin(string mode){
    if(b.busy)return;
    if(!b.configured && !(mode=="search"&&!b.hub))return;
    if(!b.expiry&&(mode=="load"||(b.hub&&mode=="search"))){
        b.mode.clear();b.message="Sign in first.";jump();return;
    }
    std::vector<string> args{"models","--provider",b.hub?"hub":"sf","--mode",mode};
    if(mode=="search"){
        if(b.query.empty()){b.message="Type a search or pick a quick search.";return;}
        args.insert(args.end(),{"--query",b.query,"--sort",std::to_string(b.sort)});
        if(!b.cursor.empty())args.insert(args.end(),{"--cursor",b.cursor});
        if(!b.hub)args.insert(args.end(),{"--plugins",mgs::u8(g_host.plugins())});
    }
    if(mode=="load"){
        if(b.selected<0||size_t(b.selected)>=b.page.cards.size())return;
        const auto& c=b.page.cards[b.selected];
        if(!c.block.empty()||(!b.hub&&b.asCharacter&&full()))return;
        args.insert(args.end(),{"--id",c.id,"--check",c.fingerprint(),"--plugins",mgs::u8(g_host.plugins())});
    }
    b.mode=mode;b.message.clear();b.step="Starting";b.pct=0;
    b.busy=start(args,b.message);if(!b.busy)b.mode.clear();jump();
}
bool finishing(){return b.mode=="logout"||(b.mode=="login"&&b.pct==95);}
// The imported characters as tiles. Enter opens one (its picture, credit, status and Remove).
void slotTiles(CcView& v){
    int k=0;
    for(int n=0;n<8;++n){
        const auto& s=b.slots.slot[n];
        if(!s.folder)continue;
        cc_row(v,6,b.slots.title(n),Slot,n,b.slots.status(n));
        auto& r=v.rows.back();
        r.modelTile=true;r.gx=k++%3;r.pic=r.gx?52:50;r.sub="IMPORTED";
        const auto status=b.slots.status(n);
        r.modelGone=s.pending;  // dimmed picture, REMOVED on it (open it to Keep)
        r.var=s.pending?"Frees after restart":
            status=="Ready"?(s.copyOf>=0?"Copy of #"+std::to_string(s.copyOf):s.credit.empty()?"Ready":s.credit):status;
        r.outfitPhoto=pictures.get(s.picture,s.pictureStamp);
    }
}
void slotView(CcView& v,auto& button,auto& help){
    const int n=b.slot;
    const auto& s=b.slots.slot[n];
    const auto title=b.slots.title(n);
    cc_row(v,2,"Imported character   /   slot "+std::to_string(n));
    cc_row(v,4,title);v.rows.back().pic=98;v.rows.back().outfitPhoto=pictures.get(s.picture,s.pictureStamp);v.rows.back().modelGone=s.pending;
    if(!b.message.empty())help(b.message);
    help(s.name+"   /   "+b.slots.status(n));
    if(!s.credit.empty())help(s.credit);
    if(s.copyOf>=0)help("A newer copy of slot "+std::to_string(s.copyOf)+".");
    const bool armed=b.armed==n&&nowMs()<=b.armedUntil;
    if(s.pending){
        help("Removed. Restart the game to free this slot. Its files move to modmee_characters\\removed then.");
        button("Keep it",Keep,"Undo the removal",n);
    }else if(ms::busy(n)){
        help("In use right now. Switch back to your own body to remove it.");
    }else if(s.installing){
        help("The converter is writing this slot. It can be changed when it finishes.");
    }else if(b.choose&&!b.slotLoaded){
        button(armed&&b.armedAct==Replace?"Press again to replace "+title:"Replace with "+importName(),Replace,"Frees this slot, then imports",n);
    }else{
        if(b.slotLoaded)help("The game has this character loaded: its slot frees when you restart the game."+
            string(b.choose?" Then import "+importName()+" again.":""));
        button(armed&&b.armedAct==Remove?"Press again to remove "+title:"Remove from game",Remove,
            b.slotLoaded?"Frees at next game start":"Moves it to a backup folder",n);
    }
    button("Back",Back);
}
// Loaded and kept until a restart. GUESS (remove_now=1): a loaded copy that can retire now counts as free to move.
bool slotHeld(int n){return ms::loaded(n)&&!ms::retireReady(n);}
void stopJob(){
    if(!b.busy||b.cancelling||finishing())return;
    if(g_run)g_run->cancelled=true;
    if(g_run && g_run->job)TerminateJobObject(g_run->job,2);
    b.cancelling=true;
    ++rev;
}
void rows(CcView& v);
void clearSession(){
    b.expiry=0;
    if(b.hub){
        b.page={};b.preview.reset();b.selected=-1;b.searched=false;b.history.clear();b.cursor.clear();
    }
}
void tick(){
    if(!b.open)return;
    bool left=!g_cc.open||g_cc.page!=(b.direct?P_MODELS:P_WD-3)||(!g_open&&!b.direct)||g_cc.cmp||g_pe.on||g_wear_cross||
        !g_host.lead()||g_host.identity()!=b.actor;
    if(left)stopJob();
    if(!b.busy){
        if(!left)refreshSlots();
        if(left)reset();
        else if(b.configured&&!b.checked){
            b.checked=true;
            begin("session"); // local only, never opens a browser
        }else if(b.expiry&&b.expiry<=std::time(nullptr)){
            clearSession();b.mode.clear();b.message="Session expired. Sign in again.";jump();
        }
        return;
    }
    mgs::models::Page page;
    string answer;
    int status=poll(b.pct,b.step,answer,&page);
    if(!status)return;
    b.busy=false;jump();
    if(left){reset();return;}
    if(b.cancelling){b.cancelling=false;b.mode.clear();b.message="Cancelled.";return;}
    if(status!=1){
        b.message=answer.empty()?"The browser worker stopped.":answer;
        if(answer=="Session expired. Sign in again.")clearSession();
        if(b.mode=="login"||b.mode=="logout"||b.mode=="session"){b.mode.clear();return;}
        // Offer a repeat only for an explicitly transient network failure.
        if(!(answer.starts_with("Provider connection failed")||answer.starts_with("Incomplete response")||
           answer.starts_with("Network unavailable")||answer.starts_with("Could not connect")||
           answer.starts_with("Rate limit reached")||answer.starts_with("Provider returned HTTP 5")))b.mode.clear();
        return;
    }
    if(b.mode=="search"){
        b.page=std::move(page);b.searched=true;
        CcView next;rows(next);
        for(size_t i=0;i<next.rows.size();++i)if(next.rows[i].act==Review){g_cc.sel=int(i);break;}
    }
    else if(b.mode=="load"){
        if(page.cards.size()!=1||b.selected<0||size_t(b.selected)>=b.page.cards.size()||
           b.page.cards[b.selected].fingerprint()!=page.cards[0].fingerprint()){
            b.mode.clear();b.message="The selection changed. Search again.";return;
        }
        auto& c=page.cards[0];
        if(b.hub){
            b.preview=c.photo;
            if(!b.preview)b.message="Avatar preview unavailable.";
        }else if(mgs::lib::hex64s(page.sha)){
            bool character=b.asCharacter;
            reset();
            g_open=true;
            g_studio.from_download(mgs::lib::root(g_host.plugins())/"sketchfab"/page.sha/"model.glb",page.sha,
                "Sketchfab / "+c.credit()+" / "+c.conditions,c.title,character);
            return;
        }else {b.mode.clear();b.message="No checked GLB was returned.";return;}
    }else{
        if(b.mode=="logout"){
            clearSession();b.message="Signed out on this PC.";
        }else{
            // The worker returns only a public status and an expiry time.
            long long until=answer.starts_with("models until ")?std::strtoll(answer.c_str()+13,nullptr,10):0;
            if(until>std::time(nullptr)){
                b.expiry=until;
                if(b.mode=="login")b.message=b.hub?"Signed in for this Windows session.":"Signed in to Sketchfab on this PC.";
            }else if(b.mode=="login")b.message="Sign-in failed. Try again.";
        }
    }
    b.mode.clear();
}
constexpr const char* quick[3][4]={{"Jacket","Hat","Bag","Shoes"},{"Casual","Fantasy","Sport","Formal"},{"Rigged character","Humanoid","Avatar","Low poly character"}};
void rows(CcView& v){
    v.keys="Up/Down select   Left/Right switch   Enter accept   Type a search or choose a preset";
    v.fitsList=(b.selected>=0?-1:1)*(1000+int(b.history.size())+(b.hub?200:0));
    auto first=v.rows.size();
    auto button=[&](string name,int act,string hint={},int arg=0){cc_row(v,0,name,act,arg,hint);};
    auto help=[&](const string& s){cc_row(v,4,s);};
    auto card=[&](const mgs::models::Card& c,int i){
        button(c.title,Review,c.author+"   /   "+c.license,i);
        auto& r=v.rows.back();r.pic=96;r.sub=b.hub?"VROID HUB":"SKETCHFAB";r.outfitPhoto=c.photo;
        if(b.selected<0){
            r.kind=6;r.modelTile=true;r.gx=i%3;r.pic=r.gx?52:50;
            r.var=c.author;
            r.value=c.license=="CC Attribution"?"CC BY":c.license=="CC0 Public Domain"?"CC0":c.license;
            r.rest=!c.block.empty();
        }
    };
    v.modelShelf=true;
    v.modelBack=-1;
    if(!b.scanned)refreshSlots();
    if(b.slot>=0&&(b.slot>7||!b.slots.slot[b.slot].folder))b.slot=-1;
    const int used=b.slots.valid?b.slots.used:b.page.slotsUsed;
    const bool waiting=pendingCount()>0;
    const string counts=used<0?"PUBLIC CATALOG":waiting?std::to_string(used)+"/8 USED  \xC2\xB7  "+
        std::to_string(b.slots.freeAfterRestart())+" FREE AFTER RESTART":std::to_string(used)+"/8 SLOTS USED";
    v.modelStatus=b.slot>=0||(b.choose&&!waiting)?"IMPORTED CHARACTERS":b.choose?counts:b.local?"LOCAL IMPORT":b.hub?"PREVIEW ONLY":counts;
    v.modelWaiting=waiting&&v.modelStatus==counts;
    v.card_style=0;
    auto accountAction=[&]{
        if(!b.configured)button("Sign-in unavailable",Account,"Why?");
        else if(b.expiry)button("Sign out on this PC",Logout,b.hub?"VRoid Hub":"Sketchfab");
        else button(b.hub?"Sign in with VRoid Hub":"Sign in with Sketchfab",Login,b.hub?"Opens browser":"Opens a sign-in window");
    };
    if(b.busy){
        if(finishing())help(b.mode=="logout"?"Signing out...":"Finishing sign-in...");
        else if(b.mode=="login"&&!b.cancelling){
            cc_row(v,2,b.hub?"VRoid Hub":"Sketchfab");
            if(b.hub)help("Approve in your browser, then return to Models. You have two minutes.");
            else{
                help("Sign in to Sketchfab in the window that opened. It closes by itself when you are signed in.");
                help("Your login stays in that Modmee window on this PC. Modmee never sees your password.");
            }
        }else help(b.cancelling?"Cancelling...":std::to_string(b.pct)+"%   "+b.step);
        if(!b.cancelling&&!finishing())button(b.mode=="login"?"Cancel sign-in":"Cancel",Stop);
    }else if(b.slot>=0){
        slotView(v,button,help);
    }else if(b.choose&&waiting){
        // Removals wait for a restart: that comes first, with no push for another Remove (the tiles stay for Keep).
        const int f=b.slots.freeAfterRestart();
        cc_row(v,2,"Import after a restart");
        help(std::to_string(f)+(f==1?" slot frees":" slots free")+" after a restart. Restart the game, then import "+importName()+".");
        if(!b.message.empty())help(b.message);
        if(b.fromLocal)button("Preview only",PreviewOnly,"No slot needed");
        button("Back",Back);
        cc_row(v,2,listHeading());
        slotTiles(v);
    }else if(b.choose){
        cc_row(v,2,"Choose a character to replace");
        if(!b.message.empty())help(b.message);
        help(fullLine());
        help("Pick one to free its slot for "+importName()+". Its files move to modmee_characters\\removed; nothing is deleted.");
        slotTiles(v);
        if(b.fromLocal)button("Preview only",PreviewOnly,"No slot needed");
        button("Back",Back);
    }else if(b.local){
        if(!b.message.empty())help(b.message);
        help("Only use a separately acquired file you own or have permission to modify and use here. Keep the creator's credits and terms.");
        if(b.hub)help("Never use a Hub app cache. Hub previews cannot be imported.");
        help("By continuing you confirm you have permission to adapt this model for personal use.");
        if(full())help(fullHelp());
        button("Import as character",LocalCharacter,characterHint("Full VRM, GLB or glTF"));
        button("Import as clothing",ConfirmLocal,"Choose meshes");
        button("Back",Back);
    }else{
        const bool noteAtList=b.listNote&&b.slots.listed+b.slots.pending>0;
        if(!b.message.empty()&&!noteAtList){
            help(b.message);
            if(!b.mode.empty()&&(b.mode!="search"||b.query==mgs::trim(g_cc.search)))button("Retry",Retry);
        }
        if(b.account){
            cc_row(v,2,b.hub?"VRoid Hub account":"Sketchfab downloads");
            help("This build has no verified sign-in registration. There is nothing to set up.");
            help(b.hub?"Hub search requires sign-in. Avatars are preview only.":"You can search and review listings. Downloads require sign-in.");
            button(b.selected>=0?"Back to model":b.hub?"Back":"Back to search",Back);
        }else if(b.selected>=0){
            auto& c=b.page.cards[b.selected];
            cc_row(v,2,b.hub?"VRoid Hub   /   Full avatar":"Provided by Sketchfab");
            if(b.preview){
                cc_row(v,4,"Private avatar preview");v.rows.back().pic=98;v.rows.back().outfitPhoto=b.preview;
                help("Static mesh preview in memory. Materials are approximate. No save, export, fitting or player replacement.");
            }else card(c,b.selected);
            help(c.title+" by "+c.author);
            help(c.source);
            if(!b.hub&&full())
                help(fullHelp());
            cc_row(v,2,b.hub?"Model Data Conditions of Use":c.license);
            for(auto& line:mgs::split(c.conditions,';'))if(!line.empty())help(mgs::trim(line));
            if(!c.block.empty())help(c.block);
            else if(!b.preview){
                if(!b.configured)help("Direct downloads need sign-in. This build has no verified registration.");
                else if(!b.hub&&!b.expiry)help("Sign in to Sketchfab to download this model straight into Modmee.");
                else if(b.hub&&b.expiry){
                    help("This VRM stays in memory for preview only. No garment or player export.");
                    button("Accept terms and preview avatar",Load,"Preview only");
                }else if(b.expiry){
                    help("Choose a route to accept these terms. Keep credit with the adaptation. Standalone GLB only.");
                    button("Import as character",Character,characterHint("Preview full model"));
                    button("Import as clothing",Load,"Choose meshes");
                }
            }
            if(b.configured&&(b.expiry||c.block.empty()))accountAction();
            button("Back to results",Back);
        }else{
            button("Import local file",Local,"Character or clothing");
            v.rows.back().pic=99;
            // Every imported character, under the search so the catalog keeps its place (8 tiles are three rows).
            auto imported=[&]{
                if(b.slots.listed+b.slots.pending<=0)return;
                cc_row(v,2,listHeading());
                if(noteAtList&&!b.message.empty())help(b.message);
                if(waiting)help(pendingLine(full()));
                else if(full())help(fullLine()+" Remove one to import another character.");
                slotTiles(v);
            };
            cc_row(v,5,"Sketchfab|VRoid Hub",Source,0,b.hub?"01":"10");
            if(b.hub&&!b.expiry){
                help(b.configured?"Sign in to search. Private previews only.":"Hub search needs sign-in. This build has no verified registration.");
                accountAction();
                imported();
                button(b.direct?"Clothing collection":"Back to Custom clothing",Exit);
            }else{
            if(b.hub)help("Signed in. Full avatars for private preview only.");
            if(!b.hub)cc_row(v,5,"Clothing|Characters",Category,0,b.people?"01":"10");
            int tab=b.hub?1:b.people?2:0;
            cc_row(v,3,g_cc.search,A_SEARCH,0,tab?"Find a full character":"Find garments and accessories");
            button("Search",Search,b.hub?"Private previews":"Public catalog");
            if(!b.searched||g_cc.search!=b.query){
            string selected="0000";
            for(int i=0;i<4;++i)if(g_cc.search==quick[tab][i])selected[i]='1';
            cc_row(v,5,b.hub?"Casual|Fantasy|Sport|Formal":b.people?"Rigged|Humanoid|Avatar|Low poly":"Jacket|Hat|Bag|Shoes",Preset,0,selected);
            }
            cc_row(v,7,b.hub?"Filter\x1f" "Relevant|Newest|Editable":"Filter\x1f" "Relevant|Newest|CC0",Sort,0,
                b.sort==0?"100":b.sort==1?"010":"001");
            if(b.searched&&b.query==mgs::trim(g_cc.search)){
                cc_row(v,2,string(b.hub?"VRoid Hub":"Provided by Sketchfab")+"   /   Page "+std::to_string(1+b.history.size())+"   /   "+b.query);
                if(b.page.cards.empty())help("No matching models on this page.");
                for(size_t i=0;i<b.page.cards.size();++i)card(b.page.cards[i],int(i));
                if(!b.page.next.empty()&&b.history.size()<99)button("Next page",Next);
                if(!b.history.empty())button("Previous page",Prev);
            }
            if(!b.searched&&!b.hub)help("Models provided by Sketchfab. Choose a preset or type a search. No account needed to browse.");
            accountAction();
            imported();
            button(b.direct?"Clothing collection":"Back to Custom clothing",Exit);
            }
        }
    }
    for(size_t i=first;i<v.rows.size();++i){
        auto& row=v.rows[i];row.transaction=rev;
        if(row.act==Back||row.act==Stop)v.modelBack=int(i);
    }
}
// After the page changes shape (a message on top, a removed slot gone), select by meaning, not by an old row number.
void focusAct(int act){
    CcView view;rows(view);
    for(size_t i=0;i<view.rows.size();++i)if(view.rows[i].act==act){jump(int(i));return;}
    jump();
}
// Slot n's tile, else the next imported character, else the last one, else the row of act.
void focusSlot(int n,int act){
    CcView view;rows(view);
    int pick=-1,last=-1,alt=-1;
    for(size_t i=0;i<view.rows.size();++i){
        const auto& x=view.rows[i];
        if(x.act==Slot){if(x.arg>=n&&pick<0)pick=int(i);last=int(i);}
        else if(x.act==act&&alt<0)alt=int(i);
    }
    jump(pick>=0?pick:last>=0?last:alt>=0?alt:0);
}
bool press(const CcRow& r,int chip){
    if(r.act==mgs::ui::Models){
        if(!b.open&&g_open&&g_host.lead()&&g_studio.page==mgs::ui::Page::Home&&g_studio.run==mgs::ui::Run::None){
            reset();b.open=true;b.configured=g_host.app_configured(false);b.actor=g_host.identity();
        }
        return true;
    }
    if(!b.open)return r.act>=Source&&r.act<=PreviewOnly;
    if(r.act==A_SEARCH)return false;
    if(r.transaction!=rev||g_host.identity()!=b.actor||!g_host.lead())return true;
    if(b.busy){if(r.act==Stop)stopJob();return true;}
    if(r.act==Retry&&!b.mode.empty()){begin(b.mode);return true;}
    b.message.clear();b.mode.clear();b.listNote=false;
    auto fresh=[](){b.history.clear();b.cursor.clear();b.searched=false;b.page={};};
    auto focus=[](int action){
        CcView view;rows(view);
        for(size_t i=0;i<view.rows.size();++i)if(view.rows[i].act==action){jump(int(i));break;}
    };
    switch(r.act){
    case Source:{
        bool hub=chip<0?!b.hub:chip==1;
        if(hub!=b.hub){bool direct=b.direct;reset();b.open=true;b.direct=direct;b.hub=hub;b.configured=g_host.app_configured(hub);b.actor=g_host.identity();}
        break;
    }
    case Category:
        b.people=chip<0?!b.people:chip==1;
        g_cc.search=quick[b.people?2:0][0];fresh();focus(Search);break;
    case Sort:b.sort=chip>=0&&chip<3?chip:(b.sort+1)%3;fresh();focus(Search);break;
    case Preset:
        if(chip<0||chip>3)chip=0;
        g_cc.search=quick[b.hub?1:b.people?2:0][chip];fresh();focus(Search);break;
    case Search:fresh();b.query=mgs::trim(g_cc.search);begin("search");break;
    case Next:
        if(!b.page.next.empty()&&b.history.size()<99){
            b.history.push_back(b.cursor);b.cursor=b.page.next;b.page={};b.searched=false;begin("search");
        }break;
    case Prev:
        if(!b.history.empty()){
            b.cursor=b.history.back();b.history.pop_back();b.page={};b.searched=false;begin("search");
        }break;
    case Review:
        if(b.selected<0&&r.arg>=0&&size_t(r.arg)<b.page.cards.size()){
            b.selected=r.arg;b.returnRow=g_cc.sel;jump();
            if(!b.hub&&b.configured&&!b.expiry&&b.page.cards[b.selected].block.empty())focus(Login);
        }break;
    case Character:case Load:
        b.asCharacter=r.act==Character;
        if(b.asCharacter&&!b.hub&&b.selected>=0){
            refreshSlots(true);
            if(full()){b.choose=true;b.fromLocal=false;b.slot=-1;jump();break;}
        }
        begin("load");break;
    case Account:if(!b.configured){b.account=true;jump();}break;
    case Login:if(b.configured&&!b.expiry){b.checked=true;begin("login");}break;
    case Logout:if(b.expiry)begin("logout");break;
    case Local:
        if(b.selected<0&&!b.account){b.local=true;jump();}
        break;
    case LocalCharacter:case ConfirmLocal:{
        if(!b.local||b.selected>=0)break;
        if(r.act==LocalCharacter){
            refreshSlots(true);
            if(full()){b.choose=true;b.fromLocal=true;b.slot=-1;jump();break;}
        }
        reset();g_open=true;
        g_studio.from_local("Local file / independently acquired",r.act==LocalCharacter);
        break;
    }
    case PreviewOnly:
        // The 8/8 local route of T2: the studio previews the full model and keeps every slot as it is.
        if(b.choose&&b.fromLocal&&b.local){reset();g_open=true;g_studio.from_local("Local file / independently acquired",true);}
        break;
    case Slot:
        refreshSlots(true);
        if(r.arg>=0&&r.arg<8&&b.slots.slot[r.arg].folder&&b.slot<0){
            b.slot=r.arg;b.armed=-1;b.slotLoaded=slotHeld(r.arg);jump();
        }break;
    case Remove:case Replace:{
        const int n=r.arg;
        if(n!=b.slot||n<0||n>7||(r.act==Replace&&(!b.choose||b.slotLoaded)))break;
        const auto t=nowMs();
        if(b.armed!=n||b.armedAct!=r.act||t>b.armedUntil){b.armed=n;b.armedAct=r.act;b.armedUntil=t+4000;break;}
        b.armed=-1;
        const auto done=ms::remove(g_host.plugins(),n,ms::stampNow());
        logSlot(n,r.act==Replace?"replaced":"removed",done);
        refreshSlots(true);
        if(done.outcome==ms::Outcome::Refused){b.message=done.message;b.slotLoaded=slotHeld(n);++rev;break;}
        b.slot=-1;
        if(r.act==Replace&&done.outcome==ms::Outcome::Freed&&!full()){
            b.choose=false;
            if(b.fromLocal){reset();g_open=true;g_studio.from_local("Local file / independently acquired",true);}
            else{b.asCharacter=true;begin("load");}
            break;
        }
        if(b.choose){
            const auto what=importName();
            b.choose=false;
            b.message=done.message+(done.outcome==ms::Outcome::Pending?" Restart the game, then import "+what+" again.":"");
            focusAct(b.fromLocal?LocalCharacter:Character);
        }else{b.message=done.message;b.listNote=true;focusSlot(n,Local);}
        break;
    }
    case Keep:{
        if(r.arg!=b.slot||r.arg<0||r.arg>7)break;
        const auto done=ms::keep(g_host.plugins(),r.arg);
        logSlot(r.arg,"kept",done);
        refreshSlots(true);
        b.message=done.message;b.slotLoaded=slotHeld(r.arg);focusAct(Back);
        break;
    }
    case Back:
        if(b.slot>=0){const int n=b.slot;b.slot=-1;b.armed=-1;focusSlot(n,b.choose?Back:Local);}
        else if(b.choose){b.choose=false;focusAct(b.fromLocal?LocalCharacter:Character);}
        else if(b.local){b.local=false;jump();}
        else if(b.account){b.account=false;jump();}
        else{b.preview.reset();b.selected=-1;jump(b.returnRow);}
        break;
    case Exit:if(b.direct){g_cc.page=P_WD-3;g_open=true;}reset();break;
    }
    return true;
}
} // namespace browser

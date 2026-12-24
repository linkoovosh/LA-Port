// Overhaul 12-19 (ui3): every F5 page through the real cc_build and painter, at 1280x720 and 1920x1080, with the 0.40 chrome
// (ui3=0: <dir>/before) and the overhaul (ui3=1: <dir>/after). The options each screen shows are counted from what the painter
// drew (the tabs, the header's buttons, who, views, close, the prompts) into <dir>/counts.csv. Synthetic state only: no game,
// no external actions. A page that throws is written as FAIL and the run goes on (exit 1 at the end).
static int pages_one(const std::filesystem::path& file,int W,int H,unsigned& ver,FILE* csv,const char* layout,int k){
    auto& w=g_ccw;w=CcWin{};w.W=W;w.H=H;w.s=std::clamp(H/1080.f,0.75f,2.5f);g_su_still=true;
    auto& v=w.v;v={};
    cc_build(v);v.ver=++ver;
    if(v.ui3)cc_ui3_numbers(v);  // (as cc_publish: the numbers on the sliders, the help line on a chosen one)
    cc_try_marks(v);  // (as cc_publish: a try-on's marks - "trying on" on its card, what is worn)
    cc_slider_keys(v);
    cc_ui3_esc(v);  // (as cc_publish: what the Esc / B prompt says)
    if(v.tab<0||v.tab>=int(v.tabs.size()))return 3;
    if(!su_render(v,w,W,H)||!su_save_png(file.c_str()))return 4;
    int tops=0;for(auto& t:v.tabs)tops+=!su_is_sub(t);
    int t0=v.tab;while(t0>0&&su_is_sub(v.tabs[t0]))--t0;
    int subs=0;for(int j=t0+1;j<int(v.tabs.size())&&su_is_sub(v.tabs[j]);++j)++subs;
    int n[12]={};for(auto& b:g_suh.boxes)if(b.kind>=0&&b.kind<12)++n[b.kind];
    int subchips=0;for(auto& b:g_suh.boxes)subchips+=b.kind==1&&b.x0>0;  // drawn: the group's strip (the rail stands at x 0)
    if(v.ui3&&subs&&subchips!=subs+1){  // ui3: every page of the group one click away on its strip
        printf("FAIL %s page %s: %d of %d group pages drawn on its strip\n",layout,su_tab_name(v.tabs[v.tab],false).c_str(),subchips,subs+1);
        return 5;
    }
    const int chrome=tops+subchips+n[3]+n[2]+n[4]+n[5]+n[6];
    fprintf(csv,"%s,%dx%d,%02d,\"%s\",%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",layout,W,H,k,su_tab_name(v.tabs[v.tab],false).c_str(),
            tops,subchips,n[3],n[2],n[4],n[5],n[6],n[7],int(v.rows.size()),chrome);
    printf("%s %dx%d %02d %-28s rail %2d sub %2d bar %d who %d view %d close %d prompts %d rows %3d -> chrome %d\n",layout,W,H,k,
           su_tab_name(v.tabs[v.tab],false).c_str(),tops,subchips,n[3],n[2],n[4],n[5],n[6],int(v.rows.size()),chrome);
    return 0;
}
static int pages_test(const char* dirArg){
    SetUnhandledExceptionFilter(cl_crash);
    _set_se_translator(cl_seh);
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    const std::filesystem::path root(dirArg);
    std::filesystem::create_directories(root);
    g_dir=std::filesystem::temp_directory_path()/L"pages-panel";
    std::filesystem::create_directories(g_dir);
    g_cc.open=true;g_cc_who=g_who_played=PERSCHAR_LUCIA;
    g_cfg.enabled=false;g_cfg.f5_session_yield=false;g_not_offered_read=true;
    g_wd_slots_done=true;g_wd_read=std::size(wd::PIECES);g_wd_kits.resize(g_wd_read);
    for(size_t i=0;i<g_wd_read;++i){auto& p=wd::PIECES[i];g_wd_kits[i].items={p.h};g_wd_slot[p.h]=p.cat+1;}
    // three saved characters (places 1, 2 and 5; 2 named), so the Character page's strip and the Saved characters page show used and empty places
    auto fake_slots=[]{
        g_cc_slots.clear();
        for(int n:{1,2,5}){CcSlot s;s.n=n;s.label="Full look";s.custom=n==2?"Beach day":"";g_cc_slots.push_back(s);}
        g_cc_slots_at=g_now;
    };
    fake_slots();
    {  // three saved outfits for Lucia's body (1, 2 and 61: 61 shows its MORE's Copy to 1-60), so the Outfits page has tiles
        const auto saved=g_dir/L"modmee_saved";
        std::filesystem::create_directories(saved);
        const char* body[]={"modmee outfit\nsex 1\nname Beach\nwear 8 1A2B3C4D\nwear 4 0BADF00D\n",
                            "modmee outfit\nsex 1\nname Night out\nwear 8 11112222\n",
                            "modmee outfit\nsex 1\nname Gym\nwear 8 33334444\nwear 4 55556666\nwear 6 77778888\n"};
        const int num[]={1,2,61};
        for(int i=0;i<3;++i){
            FILE* f=_wfopen((saved/olib::fileName(static_cast<uint32_t>(num[i]))).c_str(),L"wb");
            if(f){fputs(body[i],f);fclose(f);}
        }
        su_outfits_scan(true);
    }
    // three hair colours and one beard colour used before (ui3: the Hair page's recent row)
    su_hc_recent_push(0,30,60,40);su_hc_recent_push(0,200,30,70);su_hc_recent_push(0,340,50,86);su_hc_recent_push(1,20,40,30);
    FILE* csv=_wfopen((root/L"counts.csv").c_str(),L"w");
    if(!csv)return 2;
    fprintf(csv,"layout,size,k,page,rail,subtabs,toolbar,who,view,close,prompts,kinds,rows,chrome\n");
    unsigned ver=1;int fails=0,shots=0;
    for(int ui3:{0,1}){
        g_cfg.ui3=ui3!=0;
        const char* layout=ui3?"after":"before";
        const auto sub=root/layout;
        std::filesystem::create_directories(sub);
        for(int H:{720,1080}){
            const int W=H*16/9;
            const auto pages=cc_pages();
            for(size_t k=0;k<pages.size();++k){
                g_cc.page=pages[k];g_cc.sel=0;g_cc.search.clear();g_ui3_more=false;fake_slots();
                CcView probe;cc_build(probe);cc_ui3_esc(probe);
                std::string slug=probe.tab>=0&&probe.tab<int(probe.tabs.size())?su_tab_name(probe.tabs[probe.tab],false):"page";
                for(char& c:slug)c=std::isalnum(static_cast<unsigned char>(c))?static_cast<char>(std::tolower(static_cast<unsigned char>(c))):'-';
                char fn[160];snprintf(fn,sizeof fn,"%02d-%s-%d.png",int(k),slug.c_str(),W);
                int r=0;
                if(ui3&&probe.esc!=(probe.tab>0?"Back":"Close")){printf("FAIL %s %s: Esc says '%s' on tab %d\n",layout,fn,probe.esc.c_str(),probe.tab);r=12;}
                if(!r)try{r=pages_one(sub/fn,W,H,ver,csv,layout,int(k));}
                catch(const ClCrash& e){printf("FAIL %s %s crashed 0x%08x\n",layout,fn,e.code);r=5;}
                catch(...){printf("FAIL %s %s threw\n",layout,fn);r=6;}
                if(r){printf("FAIL %s %s (%d)\n",layout,fn,r);++fails;}else ++shots;
                fflush(stdout);
            }
            {  // a chosen slider (the Body page's first one that takes a number): the number, and in ui3 its F3 / DEL key caps
                g_cc.page=P_BODY;g_cc.sel=0;g_cc.search.clear();fake_slots();
                CcView probe;cc_build(probe);
                int at=-1;
                for(int i=0;i<int(probe.rows.size())&&at<0;++i){
                    const auto b=finder_ui::bounds(probe.rows[i]);
                    if(probe.rows[i].kind==1&&b.high>b.low)at=i;
                }
                char fn[64];snprintf(fn,sizeof fn,"zz-slider-%d.png",W);
                int r=at<0?8:0;
                if(!r){
                    g_cc.sel=at;
                    try{r=pages_one(sub/fn,W,H,ver,csv,ui3?"after-slider":"before-slider",98);}catch(...){r=7;}
                    if(!r&&ui3&&g_ccw.v.keys.rfind("F3",0)!=0){printf("FAIL slider %d: the help line does not start with F3: %s\n",W,g_ccw.v.keys.c_str());r=9;}
                }
                if(r){printf("FAIL slider %d (%d)\n",W,r);++fails;}else ++shots;
            }
            if(ui3){  // the Character page: a saved character tried on (place 2) with its MORE open
                g_cc.page=P_WHO;g_cc.search.clear();fake_slots();
                CcSnap step;step.what="Beach day";g_cc_undo.push_back(step);
                g_ui3_try={2,g_cc_who,g_cc_undo.size(),"Beach day",P_WHO};
                g_ui3_slot_more=2;
                CcView probe;cc_build(probe);
                int at=-1,tiles=0,fold=0;
                for(int i=0;i<int(probe.rows.size());++i){
                    if(su_is_tile(probe.rows[i])){++tiles;if(probe.rows[i].arg==2&&probe.rows[i].act==A_SLOT)at=i;}
                    fold+=probe.rows[i].act==A_UI3_SLOT;
                }
                char fn[64];snprintf(fn,sizeof fn,"zz-strip-try-%d.png",W);
                int r=0;
                if(tiles!=8||at<0||fold!=4||probe.rows[at].value!="trying on"){
                    printf("FAIL strip %d: %d places, place 2 at %d, %d fold rows\n",W,tiles,at,fold);r=10;
                }else{
                    g_cc.sel=at;
                    try{r=pages_one(sub/fn,W,H,ver,csv,"after-strip",97);}catch(...){r=7;}
                }
                g_ui3_try={};g_ui3_slot_more=0;g_cc_undo.clear();
                if(r){printf("FAIL strip %d (%d)\n",W,r);++fails;}else ++shots;
            }
            if(ui3){  // the Outfits page: outfit 2 tried on, outfit 61's MORE open (Replace, Copy to 1-60, Remove)
                g_cc.page=P_OUTFITS;g_cc.search.clear();su_outfits_scan(true);
                CcSnap step;step.what="Outfit 2";g_cc_undo.push_back(step);
                g_ui3_try={2,g_cc_who,g_cc_undo.size(),"Outfit 2",P_OUTFITS};
                g_ui3_outfit_more=61;
                CcView probe;cc_build(probe);
                int at=-1,tiles=0,fold=0,save=0;
                for(int i=0;i<int(probe.rows.size());++i){
                    if(su_is_tile(probe.rows[i])){++tiles;save+=probe.rows[i].act==A_OUTFIT_NEW;if(probe.rows[i].arg==2&&probe.rows[i].act==A_OUTFIT)at=i;}
                    fold+=probe.rows[i].act==A_UI3_OUTFIT;
                }
                char fn[64];snprintf(fn,sizeof fn,"zz-outfit-try-%d.png",W);
                int r=0;
                if(tiles!=4||save!=1||at<0||fold!=3||probe.rows[at].value!="trying on"){
                    printf("FAIL outfits %d: %d tiles, %d save, outfit 2 at %d, %d fold rows\n",W,tiles,save,at,fold);r=11;
                }else{
                    g_cc.sel=at;
                    try{r=pages_one(sub/fn,W,H,ver,csv,"after-outfits",96);}catch(...){r=7;}
                }
                g_ui3_try={};g_ui3_outfit_more=0;g_cc_undo.clear();
                if(r){printf("FAIL outfits %d (%d)\n",W,r);++fails;}else ++shots;
            }
            if(ui3){  // page 4: the Hair page on its Hair colour kind - the presets row first, the colours used last, then the wheel
                g_cc.page=P_WD;g_cc.sel=0;g_cc.search.clear();
                const int was=g_wd_sel[0];g_wd_sel[0]=32;
                CcView probe;cc_build(probe);
                int presets=-1,recent=-1,wheel=-1;
                for(int i=0;i<int(probe.rows.size());++i){
                    const auto& q=probe.rows[i];
                    if(q.act==A_HC_PRESET&&presets<0)presets=i;
                    if(q.act==A_HC_RECENT&&recent<0)recent=i;
                    if(q.kind==4&&q.pic==30&&wheel<0)wheel=i;
                }
                char fn[64];snprintf(fn,sizeof fn,"zz-hair-colour-%d.png",W);
                int r=0;
                if(presets<0||recent<0||wheel<0||!(presets<recent&&recent<wheel)){
                    printf("FAIL hair colour %d: presets %d, recent %d, wheel %d\n",W,presets,recent,wheel);r=13;
                }else{
                    g_cc.sel=presets;
                    try{r=pages_one(sub/fn,W,H,ver,csv,"after-hair-colour",95);}catch(...){r=7;}
                }
                g_wd_sel[0]=was;
                if(r){printf("FAIL hair colour %d (%d)\n",W,r);++fails;}else ++shots;
            }
            if(ui3){  // page 5: a wardrobe piece tried on (Clothes) - its card says TRYING ON, KEEP in the top bar, Esc / B says Back
                g_cc.page=P_WD-3;g_cc.sel=0;g_cc.search.clear();
                CcView probe;cc_build(probe);
                int at=-1;
                for(int i=0;i<int(probe.rows.size())&&at<0;++i)
                    if(probe.rows[i].act==A_WD_PIECE&&wd_arg_ok(probe.rows[i].arg)&&!probe.rows[i].on)at=i;
                char fn[64];snprintf(fn,sizeof fn,"zz-wardrobe-try-%d.png",W);
                int r=at<0?14:0;
                if(!r){
                    g_cc.sel=at;
                    g_sup.transition({SuPrev::Command::Focus,su_owner(),g_cc.page,probe.rows[at].arg,at,g_now,true,false,false,true});
                    g_sup.preview(wd_cur(),g_wd_seen,false,false);
                    const int piece=probe.rows[at].arg;
                    CcView look;cc_build(look);cc_try_marks(look);cc_ui3_esc(look);
                    at=-1;  // (its card, found again: a try-on can put a line above the cards)
                    for(int i=0;i<int(look.rows.size())&&at<0;++i)
                        if(look.rows[i].act==A_WD_PIECE&&look.rows[i].arg==piece)at=i;
                    if(at<0||look.rows[at].value!="trying on"||look.esc!="Back"||!g_sup.active()){
                        printf("FAIL wardrobe try %d: piece %d at row %d '%s', Esc '%s', active %d\n",W,piece,at,at>=0?look.rows[at].value.c_str():"-",look.esc.c_str(),int(g_sup.active()));r=15;
                    }else{
                        g_cc.sel=at;
                        try{r=pages_one(sub/fn,W,H,ver,csv,"after-wardrobe-try",94);}catch(...){r=7;}
                        int keep=0;for(auto& b:g_suh.boxes)keep+=b.kind==3&&b.i==6;
                        if(!r&&keep!=1){printf("FAIL wardrobe try %d: KEEP drawn %d times\n",W,keep);r=16;}
                    }
                    g_sup.finish();
                }
                if(r){printf("FAIL wardrobe try %d (%d)\n",W,r);++fails;}else ++shots;
            }
            if(ui3){  // the More fold open, on the Character page
                g_cc.page=P_WHO;g_cc.sel=0;g_ui3_more=true;
                char fn[64];snprintf(fn,sizeof fn,"zz-more-fold-%d.png",W);
                int r=0;
                try{r=pages_one(sub/fn,W,H,ver,csv,"after-more",99);}catch(...){r=7;}
                g_ui3_more=false;
                if(r){printf("FAIL more fold %d (%d)\n",W,r);++fails;}else ++shots;
            }
#ifdef MODMEE_LOCAL_GARMENTS
            if(ui3){  // Models: 8 imported characters (synthetic, this test's temp plugins folder) under the search, one opened
                      // (Remove; Esc / B says Back and closes it), and the 8/8 chooser of a local file (Replace or Preview only)
                namespace mb=gstudio::browser;
                const auto lib=g_dir/L"modmee_characters";
                const char* owned[]={"Miku-Modmee","Trevor","Miku-Modmee","Trevor","Miku-Modmee","Firefighter","Trevor","Firefighter"};
                for(int n=0;n<8;++n){
                    const auto d=lib/std::to_wstring(n);
                    std::filesystem::create_directories(d/L"pack");
                    std::ofstream(d/L"custom.txt",std::ios::binary)<<owned[n];
                    std::ofstream(d/L"modmee_people.txt",std::ios::binary)<<"fixture\n";
                    std::ofstream(d/L"pack"/L"verified.txt",std::ios::binary)<<"fixture\n";
                    std::ofstream(d/L"modmee.log",std::ios::binary)<<"fixture\n";
                    std::ofstream(g_dir/(L"modmee_character_"+std::to_wstring(n)+L".asi"),std::ios::binary)<<"MZ fixture";
                }
                auto at=[](const CcView& view,int act,int arg){
                    for(int i=0;i<int(view.rows.size());++i)if(view.rows[i].act==act&&(arg<0||view.rows[i].arg==arg))return i;
                    return -1;
                };
                g_cc.page=P_MODELS;g_cc.search.clear();mb::reset();
                CcView probe;cc_build(probe);
                int tiles=0;bool head=false;
                for(auto& q:probe.rows){tiles+=q.act==mb::Slot;head|=q.kind==2&&q.text=="Your imported characters   8/8";}
                char fn[64];snprintf(fn,sizeof fn,"zz-models-imported-%d.png",W);
                int r=tiles==8&&head&&at(probe,mb::Slot,0)>at(probe,mb::Search,-1)?0:17;
                if(r)printf("FAIL models imported %d: %d tiles, heading %d\n",W,tiles,int(head));
                else{g_cc.sel=at(probe,mb::Slot,0);try{r=pages_one(sub/fn,W,H,ver,csv,"after-models-imported",93);}catch(...){r=7;}}
                if(!r){
                    CcView home;cc_build(home);
                    if(const int i=at(home,mb::Slot,5);i>=0)mb::press(home.rows[i],-1);
                    CcView one;cc_build(one);cc_ui3_esc(one);
                    if(mb::b.slot!=5||at(one,mb::Remove,5)<0||one.esc!="Back"){
                        printf("FAIL models slot %d: slot %d, Remove %d, Esc '%s'\n",W,mb::b.slot,at(one,mb::Remove,5),one.esc.c_str());r=18;
                    }else{
                        g_cc.sel=at(one,mb::Remove,5);snprintf(fn,sizeof fn,"zz-models-slot-%d.png",W);
                        try{r=pages_one(sub/fn,W,H,ver,csv,"after-models-slot",92);}catch(...){r=7;}
                        if(!r&&!(gs_models_back()&&mb::b.slot<0&&!gs_models_back())){printf("FAIL models slot %d: Esc / B\n",W);r=19;}
                    }
                }
                if(!r){
                    CcView home;cc_build(home);
                    if(const int i=at(home,mb::Local,-1);i>=0)mb::press(home.rows[i],-1);
                    CcView local;cc_build(local);
                    if(const int i=at(local,mb::LocalCharacter,-1);i>=0)mb::press(local.rows[i],-1);
                    CcView pick;cc_build(pick);
                    if(!mb::b.choose||at(pick,mb::PreviewOnly,-1)<0||at(pick,mb::Slot,7)<0){printf("FAIL models chooser %d\n",W);r=20;}
                    else{
                        g_cc.sel=at(pick,mb::Slot,0);snprintf(fn,sizeof fn,"zz-models-choose-%d.png",W);
                        try{r=pages_one(sub/fn,W,H,ver,csv,"after-models-choose",91);}catch(...){r=7;}
                    }
                }
                if(!r){  // 12-19: the owner's 04:59 state - all eight held by the game, Remove on 7, 4, 2 and 1: the counts with
                         // "4 FREE AFTER RESTART", four dimmed REMOVED tiles, one opened (Keep, no second Remove), the chooser asking for a restart
                    mgs::models::slots::loadedHook=[](int){return true;};
                    mb::reset();g_cc.page=P_MODELS;g_cc.search.clear();
                    for(int n:{7,4,2,1}){
                        CcView home;cc_build(home);
                        if(const int i=at(home,mb::Slot,n);i>=0)mb::press(home.rows[i],-1);
                        for(int k=0;k<2;++k){CcView one;cc_build(one);if(const int i=at(one,mb::Remove,n);i>=0)mb::press(one.rows[i],-1);}
                    }
                    CcView home;cc_build(home);
                    int gone=0;bool head=false;
                    for(auto& q:home.rows){gone+=q.act==mb::Slot&&q.modelGone;head|=q.kind==2&&q.text=="Your imported characters   8/8  \xC2\xB7  4 free after restart";}
                    if(gone!=4||!head||home.modelStatus!="8/8 USED  \xC2\xB7  4 FREE AFTER RESTART"||!home.modelWaiting||mb::b.slot>=0){
                        printf("FAIL models pending %d: %d removed tiles, heading %d, badge '%s'\n",W,gone,int(head),home.modelStatus.c_str());r=21;
                    }else{
                        g_cc.sel=at(home,mb::Slot,1);snprintf(fn,sizeof fn,"zz-models-pending-%d.png",W);
                        try{r=pages_one(sub/fn,W,H,ver,csv,"after-models-pending",90);}catch(...){r=7;}
                    }
                    if(!r){
                        CcView list;cc_build(list);
                        if(const int i=at(list,mb::Slot,4);i>=0)mb::press(list.rows[i],-1);
                        CcView one;cc_build(one);
                        if(mb::b.slot!=4||at(one,mb::Keep,4)<0||at(one,mb::Remove,4)>=0){
                            printf("FAIL models pending slot %d: slot %d, Keep %d, Remove %d\n",W,mb::b.slot,at(one,mb::Keep,4),at(one,mb::Remove,4));r=22;
                        }else{
                            g_cc.sel=at(one,mb::Keep,4);snprintf(fn,sizeof fn,"zz-models-pending-slot-%d.png",W);
                            try{r=pages_one(sub/fn,W,H,ver,csv,"after-models-pending-slot",89);}catch(...){r=7;}
                            if(!r&&!(gs_models_back()&&mb::b.slot<0)){printf("FAIL models pending slot %d: Esc / B\n",W);r=22;}
                        }
                    }
                    if(!r){
                        CcView list;cc_build(list);
                        if(const int i=at(list,mb::Local,-1);i>=0)mb::press(list.rows[i],-1);
                        CcView local;cc_build(local);
                        if(const int i=at(local,mb::LocalCharacter,-1);i>=0)mb::press(local.rows[i],-1);
                        CcView pick;cc_build(pick);
                        if(!mb::b.choose||pick.rows.empty()||pick.rows[0].text!="Import after a restart"||at(pick,mb::Slot,7)<0||at(pick,mb::Back,-1)<0){
                            printf("FAIL models pending chooser %d: '%s'\n",W,pick.rows.empty()?"":pick.rows[0].text.c_str());r=23;
                        }else{
                            g_cc.sel=at(pick,mb::Back,-1);snprintf(fn,sizeof fn,"zz-models-pending-choose-%d.png",W);
                            try{r=pages_one(sub/fn,W,H,ver,csv,"after-models-pending-choose",88);}catch(...){r=7;}
                        }
                    }
                    mgs::models::slots::loadedHook=nullptr;
                }
                if(r){printf("FAIL models imported characters %d (%d)\n",W,r);++fails;}else ++shots;
                std::error_code ec;
                for(int n=0;n<8;++n)std::filesystem::remove(g_dir/(L"modmee_character_"+std::to_wstring(n)+L".asi"),ec);
                std::filesystem::remove_all(lib,ec);
                mb::reset();g_cc.page=P_WHO;g_cc.sel=0;
            }
#endif
        }
    }
    fclose(csv);
    printf("%s pages: %d pictures, %d failed\n",fails?"FAIL":"PASS",shots,fails);
    su_free();CoUninitialize();
    return fails?1:0;
}

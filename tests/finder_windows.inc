// Standalone mode. All editor state, language and input here are synthetic.
static int finder_test(){
    using namespace finder_ui;
    namespace fs=std::filesystem;
    g_dir=fs::temp_directory_path() / L"finder";
    fs::create_directories(g_dir);
    g_cc.open=true;g_cc.page=P_SETTINGS;
    g_cc_who=g_who_played=PERSCHAR_LUCIA;
    g_cfg.enabled=false;
    g_wd_slots_done=true;
    g_not_offered_read=true;
    g_people={{"a_fixture_1","Alex"},{"a_fixture_2","Alex"}};
    g_ui_language.packs={{"","English"},{"zh-CN","中文"}};
    g_ui_language.code="zh-CN";
    g_ui_language.add("Nose bridge\t鼻梁");
    g_ui_language.add("Clothing filter\t服装筛选");
    g_subj.on=true;g_subj.who=g_cc_who;g_doll.st=CcDoll::On;
    CcView v;
    auto build=[&]{v={};cc_build(v);};
    auto send=[&](Keys k,std::string text=""){
        std::vector<CcEv> events;
        for(char c:text){
            CcEv event{editor_input::Text,int(c)};
            if(!event.bind(v))return false;
            events.push_back(event);
        }
        return route(v,events,true,k);
    };
    Keys find{},enter{},number{},cancel{},step{};
    find.find=enter.ok=number.number=cancel.cancel=step.step=true;
    auto search=[&](std::string q){
        build();
        if(!send(find))return false;
        box.query=q;box.refresh();
        return !box.hits.empty();
    };
#define EXPECT_FIND(x) do{if(!(x)){printf("FAIL %d %s\n",__LINE__,#x);return 105;}}while(0)
    build();
    EXPECT_FIND(v.rows.size()>4 && v.rows[0].text=="Credits" &&
                v.rows[1].text=="worldsmith by worldsmithh" && v.rows[1].kind==4 &&
                v.rows[3].text=="Research by KLVS and Z-ROX");
    EXPECT_FIND(search("Alex")&&box.hits.size()==2);
    EXPECT_FIND(box.index[box.hits[0]].key!=box.index[box.hits[1]].key);
    g_people[0].first="a_replacement";
    EXPECT_FIND(send(enter)&&box.active&&!box.error.empty()&&g_cc.page==P_SETTINGS);
    EXPECT_FIND(send(cancel)&&!box.active);
    EXPECT_FIND(search("服装筛选")&&send(enter));
    build();EXPECT_FIND(v.rows.at(v.sel).act==A_SETTING && !g_cc_dirty && g_cc_undo.empty());
    EXPECT_FIND(search("bridge nose")&&send(enter));
    build();EXPECT_FIND(g_cc.page==P_FACE&&v.rows.at(v.sel).text=="Nose bridge");
    EXPECT_FIND(search("鼻梁"));
    g_ui_language.code="en";
    EXPECT_FIND(send(enter)&&!box.active&&g_cc_undo.empty());
    g_ui_language.code="zh-CN";
    EXPECT_FIND(search("鼻梁")&&send(enter));
    build();
    const int c=v.rows.at(v.sel).arg;
    EXPECT_FIND(send(number)&&send(enter,"nan")&&box.active&&g_cc_undo.empty());
    EXPECT_FIND(send(cancel)&&!box.active);
    EXPECT_FIND(send(number)&&send(enter,"1,26")&&!box.active);
    EXPECT_FIND(g_cc_undo.size()==1&&std::abs(g_fs_v[c]-.0015f)<1e-6f);
    build();
    EXPECT_FIND(send(number)&&send(enter,"999")&&g_cc_undo.size()==2&&g_fs_v[c]==FS_CTLS[c].hi);
    build();EXPECT_FIND(send(number));++g_doll.h.hi;
    EXPECT_FIND(send(enter,"0")&&!box.active&&g_cc_undo.size()==2);
    EXPECT_FIND(send(number));++g_load_over_gen;
    EXPECT_FIND(send(enter,"0")&&!box.active&&g_cc_undo.size()==2);
    EXPECT_FIND(send(number)&&route(v,{},false,enter)&&!box.active);
    EXPECT_FIND(send(step)&&increment(v.rows[v.sel])==2);
    EXPECT_FIND(send(step)&&increment(v.rows[v.sel])==5);
    EXPECT_FIND(send(step)&&increment(v.rows[v.sel])==10);
    EXPECT_FIND(send(step)&&increment(v.rows[v.sel])==1);
    EXPECT_FIND(!send({}));
    puts("PASS F5 search duplicate identity, stale, Chinese, language change, settings and reversed words without activation");
    puts("PASS real F5 numeric routing, 0.5 mm, comma, clamp, undo count, invalid number, focus, actor, load, cancel and step cycle");
    g_cc.page=P_BODY;g_cc_undo.clear();g_cc_over.clear();
    g_cc_ctls={{CC_PAIRS[0].m,1.f},{CC_PAIRS[0].l,1.f},{CC_PAIRS[1].m,1.f},{CC_PAIRS[1].l,1.f},{CC_PAIRS[2].m,1.f}};
    cg_pair_add(CC_PAIRS[0].m,CC_PAIRS[0].l,.3f,false);
    cg_pair_add(CC_PAIRS[1].m,CC_PAIRS[1].l,-.2f,false);
    CcView rowsView;
    regional_ui::rows(rowsView);
    EXPECT_FIND(rowsView.rows.size()==1&&rowsView.rows[0].value.find("mixed (2/12)")!=std::string::npos);
    auto r=rowsView.rows[0];auto initial=g_cc_over;
    cc_set_row(r,true,.75f,0,false);
    EXPECT_FIND(g_cc_undo.size()==1&&!g_cc_over.count(CC_PAIRS[2].m)&&g_regions[0].amount==.5f);
    cc_undo(false);EXPECT_FIND(g_regions[0].amount==0&&initial==g_cc_over);
    cc_undo(true);EXPECT_FIND(g_regions[0].amount==.5f);
    cg_pair_add(CC_PAIRS[1].m,CC_PAIRS[1].l,.1f,false);
    cc_set_row(r,false,0,0,true);
    EXPECT_FIND(std::abs(cg_pair(CC_PAIRS[0].m,CC_PAIRS[0].l)-.3f)<1e-4f);
    EXPECT_FIND(std::abs(cg_pair(CC_PAIRS[1].m,CC_PAIRS[1].l)+.1f)<1e-4f);
    g_cc_over[CC_PAIRS[0].m]=.47f;g_cc_over[CC_PAIRS[0].l]=.21f;
    cc_set_row(r,true,.9f,0,false);
    cc_set_row(r,false,0,0,true);
    EXPECT_FIND(g_cc_over.at(CC_PAIRS[0].m)==.47f && g_cc_over.at(CC_PAIRS[0].l)==.21f);
    puts("PASS native regional rows, missing control, mixed, grouped Undo/Redo, fine edit and zero");
    return 0;
#undef EXPECT_FIND
}

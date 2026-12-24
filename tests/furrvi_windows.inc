// FurrVI Studio's saved looks in the real F5 panel (panel_test --gtafits, after the GTAFits part, whose wardrobe it uses):
// the Clothes page's row, the list, the review, a try-on and its Undo, and that nothing shows without the looks file.
static int furrvi_test(){
#define CHECK_STUDIO(x) do{if(!(x)){printf("FAIL furrvi line %d %s note=%s\n",__LINE__,#x,g_cc_note.c_str());for(auto& r:v.rows)printf("  %d %s | %s\n",r.kind,r.text.c_str(),r.value.c_str());return 211;}}while(0)
    auto& w=g_ccw;auto& v=w.v;
    unsigned ver=100000;
    auto build=[&]{v={};cc_build(v);v.ver=++ver;};
    auto draw=[&](const wchar_t* path){build();return su_render(v,w,w.W,w.H)&&su_save_png(path);};
    auto find=[&](int act,int arg=-1){
        for(int i=0;i<int(v.rows.size());++i)if(v.rows[i].act==act&&(arg<0||v.rows[i].arg==arg))return i;
        return -1;
    };
    auto says=[&](const char* s){for(auto& r:v.rows)if((r.text+"\n"+r.value).find(s)!=std::string::npos)return true;return false;};
    auto click=[&](int act,int arg=-1,int chip=-1){
        build();int i=find(act,arg);if(i<0)return false;
        CcEv e{editor_input::Press,i};if(!e.bind(v)||!e.matches_row(v))return false;
        auto row=v.rows[i];g_cc.sel=i;cc_press(row,chip);build();return true;
    };
    // No launcher in this profile, no line in modmee.ini: the Clothes page is as it always was.
    const auto profile=g_dir/L"profile",ini=g_dir/L"modmee.ini",looks=g_dir/L"studio-looks.txt";
    std::filesystem::create_directories(profile);std::filesystem::remove(ini);std::filesystem::remove(looks);
    SetEnvironmentVariableW(L"APPDATA",profile.c_str());
    furrvi::files(g_dir,true);
    build();CHECK_STUDIO(find(gf::Open,0)>=0&&find(gf::Open,1)<0&&!says("FurrVI"));
    const auto plain=v.rows.size();
    // The looks file named in modmee.ini, with pieces of the game's own wardrobe (hashes only).
    const auto name=looks.u8string();
    std::ofstream(ini,std::ios::binary)<<"furrvi_looks_file="<<std::string(name.begin(),name.end())<<"\r\n";
    std::ofstream(looks,std::ios::binary)<<
        "furrvi-looks\t1\r\n"
        "look\ta\r\nname\tHarbour night\r\nwho\te472b687\tLucia\r\non\t1ac4682c:0,0767b679:0,b4ced8ed:0,154503dc:0,45d40b48:0\r\nend\r\n"
        "look\tb\r\nname\tWorkshop jacket\r\nwho\te472b687\tLucia\r\non\t45d40b48:0,0badf00d:0\r\ncalled\t0badf00d\tVarsity jacket\r\nneeds\tx\tVarsity jacket\r\nend\r\n"
        "look\tc\r\nname\tHis shorts\r\nwho\tae2449ef\tJason\r\non\t8243f047:0\r\nend\r\n";
    furrvi::files(g_dir,true);
    build();CHECK_STUDIO(find(gf::Open,1)>=0&&says("Saved looks and projects")&&v.rows.size()==plain+1);
    const auto original=g_wear.kinds;const auto undo=g_cc_undo.size();
    CHECK_STUDIO(click(gf::Open,1)&&gf::ui.studio&&says("2 looks")&&says("Harbour night")&&!says("His shorts")&&draw(L"furrvi-looks.png"));
    CHECK_STUDIO(click(gf::Filter,0,1)&&says("3 looks")&&says("His shorts"));
    g_cc.search="harbour";build();CHECK_STUDIO(says("1 look")&&!says("Workshop jacket"));
    g_cc.search.clear();build();
    CHECK_STUDIO(click(gf::Select,0)&&gf::ui.detail=="studio"&&says("Try on selected")&&draw(L"furrvi-review.png"));
    CHECK_STUDIO(click(gf::Try)&&g_cc_undo.size()==undo+1&&g_cc_undo.back().what=="FurrVI Studio look"&&g_cc_note.find("Trying ")==0);
    const auto merged=wd_merge({},g_wear,false);
    for(uint32_t h:{0x1ac4682cu,0x0767b679u,0xb4ced8edu})CHECK_STUDIO(contains(merged,h));
    cc_undo(false);CHECK_STUDIO(g_wear.kinds==original);
    CHECK_STUDIO(click(gf::Back)&&gf::ui.detail.empty());
    CHECK_STUDIO(click(gf::Select,1)&&says("Varsity jacket  /  Cannot go on: ")&&says("Needs the Workshop garment Varsity jacket")&&draw(L"furrvi-missing.png"));
    CHECK_STUDIO(click(gf::Back)&&click(gf::Select,2)&&says("Switch to Jason")&&find(gf::Try)<0);
    CHECK_STUDIO(click(gf::Back)&&click(gf::Close)&&!gf::ui.open&&!gf::ui.studio&&g_wear.kinds==original);
    // The page's other half: a Workshop folder with a built body, a fitted garment and an unbuilt body (made up here).
    const auto shop=g_dir/L"Workshop";
    auto put=[&](const wchar_t* at,const std::string& text){const auto f=shop/at;std::filesystem::create_directories(f.parent_path());std::ofstream(f,std::ios::binary)<<text;};
    auto word=[](uint32_t x){return std::string(reinterpret_cast<const char*>(&x),4);};
    const std::string json="{\"asset\":{\"version\":\"2.0\"}} ",glb="glTF"+word(2)+word(uint32_t(20+json.size()))+word(uint32_t(json.size()))+"JSON"+json;
    CHECK_STUDIO(json.size()%4==0);
    std::filesystem::remove_all(shop);
    put(L"Ada\\project.json","{\"workflow\":\"body\",\"version\":1,\"name\":\"Neon Ada\",\"character\":\"lucia\"}");
    put(L"Ada\\build\\character.glb",glb);
    put(L"Ada\\build\\character.tex","FTEX"+word(2)+word(4)+word(4)+word(1)+std::string(24+4*4*4,'x'));
    put(L"Ada\\build\\runtime.txt","format=1\r\ncharacter=lucia\r\nglb=build\\character.glb\r\ntex=build\\character.tex\r\n");
    put(L"Shirt\\project.json","{\"workflow\":\"garment\",\"name\":\"Red Stage Shirt\"}");
    put(L"Shirt\\fitted.glb",glb);
    put(L"Shirt\\fit.json","{\"host\":{\"id\":\"tshirtcrop_fr1_003_slim_cc_un_short_full\"},\"body\":\"lucia\",\"name\":\"Red Stage Shirt\"}");
    put(L"Later\\project.json","{\"workflow\":\"body\",\"version\":1,\"name\":\"Later\",\"character\":\"jason\"}");
    const auto folder=shop.u8string();
    std::ofstream(ini,std::ios::binary|std::ios::app)<<"furrvi_workshop="<<std::string(folder.begin(),folder.end())<<"\r\n";
    furrvi::files(g_dir,true);
    CHECK_STUDIO(furrvi::files(g_dir).workshop==shop&&click(gf::Open,1)&&click(gf::Filter,1,1)&&says("3 projects"));
    for(int i=0;i<3;++i)build();
    CHECK_STUDIO(says("Neon Ada")&&says("Body for Lucia   /   Open in the importer")&&says("Garment for Lucia   /   Open in the importer")&&says("Body for Jason  /  Not built yet")&&draw(L"furrvi-projects.png"));
    // A project opens in the importer (here without its hidden program, so it says so).
    int ada=-1;for(auto& r:v.rows)if(r.text=="Neon Ada")ada=r.arg;
    CHECK_STUDIO(ada>=0&&gstudio::g_host.lead()==2&&click(gf::Select,ada)&&!gf::ui.open&&gstudio::g_open&&gstudio::g_studio.plan.label=="Neon Ada");
    CHECK_STUDIO(gstudio::g_studio.run==mgs::ui::Run::Inspect||gstudio::g_studio.note.find("modmee_garment.exe is missing")!=std::string::npos);
    if(gstudio::g_studio.run!=mgs::ui::Run::None)gstudio::g_studio.press(mgs::ui::Cancel,0);
    gstudio::g_studio.press(mgs::ui::Back,0);gstudio::g_open=false;
    // The page's third part: an imported character as a file. This one is made up and has no model, so nothing can be written.
    const auto slot=g_dir/L"modmee_characters"/L"7";
    std::filesystem::create_directories(slot/L"kits");
    std::ofstream(slot/L"custom.txt",std::ios::binary)<<"Harbour Ada\r\n";
    CHECK_STUDIO(click(gf::Open,1)&&click(gf::Filter,1,2)&&says("FurrVI Studio   /   Export")&&says("Harbour Ada")&&says("Character   /   Save as a file")&&draw(L"furrvi-export.png"));
    ada=-1;for(auto& r:v.rows)if(r.text=="Harbour Ada")ada=r.arg;
    if(gf::studio::st.places.empty())CHECK_STUDIO(says("there is no place to save to"));
    else{
        CHECK_STUDIO(says("Save to")&&click(gf::Select,ada));
        CHECK_STUDIO(g_cc_note.find("Saving Harbour Ada...")==0||g_cc_note.find("Could not save it: modmee_garment.exe is missing")==0);
        if(find(gf::Paste,3)>=0)CHECK_STUDIO(click(gf::Paste,3)&&g_cc_note=="Stopped. Harbour Ada was not saved.");
    }
    CHECK_STUDIO(click(gf::Close)&&!gf::ui.open);
    std::filesystem::remove_all(slot);
    // A path in the PC's own code page, or in none: Windows' library throws at it, the page must not.
    for(const char* bad:{"C:\\caf\xE9\\looks.txt","C:\\\x81\x8D\xFF\\looks.txt","C:\\\xC3","C:\\\xED\xA0\x80\\x"}){
        std::ofstream(ini,std::ios::binary)<<"furrvi_looks_file="<<bad<<"\r\nfurrvi_workshop="<<bad<<"\r\n";
        furrvi::files(g_dir,true);build();
        CHECK_STUDIO(!furrvi::files(g_dir).saved&&furrvi::files(g_dir).workshop.empty()&&v.rows.size()==plain);
    }
    std::filesystem::remove_all(shop);
    // The switch, and a looks file that is gone.
    std::ofstream(ini,std::ios::binary|std::ios::app)<<"furrvi_studio=0\r\n";furrvi::files(g_dir,true);
    build();CHECK_STUDIO(find(gf::Open,1)<0&&v.rows.size()==plain);
    std::filesystem::remove(ini);std::filesystem::remove(looks);furrvi::files(g_dir,true);
    build();CHECK_STUDIO(find(gf::Open,1)<0&&v.rows.size()==plain);
    puts("PASS FurrVI Studio looks and projects: row, list, search, review, try on, undo, missing piece named, other character, projects, a project opened in the importer, the export page, odd paths, off switch, nothing without the files");
    return 0;
#undef CHECK_STUDIO
}

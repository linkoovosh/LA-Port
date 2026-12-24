// Offline Direct2D check. Use the real editor types, layout and painter.
// No core initialization, plugin registration, game calls or window.
#define MODMEE_SHARING_TEST
#include "plugin.cpp"
#include "sharing_windows.inc"
#include "finder_windows.inc"
#include <eh.h>  // (_set_se_translator: --clothing names a crash's exception and step)

static bool pool_read_test() {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const auto page=info.dwPageSize;
    auto* mem=static_cast<unsigned char*>(VirtualAlloc(nullptr,2*page,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    if(!mem)return false;
    RawPool pool{};
    pool.slots=uintptr_t(mem+page)-sizeof(uint32_t);
    pool.capacity=2;
    uint32_t data[2]={17,28}, copy[2]{};
    memcpy(reinterpret_cast<void*>(pool.slots),data,sizeof data);
    DWORD old=0;
    MEMORY_BASIC_INFORMATION mbi{};
    const bool ok=read_pool_states(pool,0,copy,2) && copy[0]==17 && copy[1]==28 &&
        VirtualProtect(mem+page,page,PAGE_NOACCESS,&old) &&
        !read_pool_states(pool,0,copy,2) && read_pool_states(pool,0,copy,1) &&
        VirtualProtect(mem+page,page,PAGE_READWRITE|PAGE_GUARD,&old) &&
        !read_pool_states(pool,0,copy,2) && VirtualQuery(mem+page,&mbi,sizeof mbi) &&
        (mbi.Protect&PAGE_GUARD);
    VirtualFree(mem,0,MEM_RELEASE);
    if(ok) puts("PASS exact pool reads, partial access refused and guard intact");
    return ok;
}

// Exercise a real card, event binding and atomic file save in an isolated
// directory. No game, active profile, thumbnail pack or player is required.
static bool favorite_test() {
    g_dir=std::filesystem::temp_directory_path() /
        (L"modmee-stars-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    if (!std::filesystem::create_directory(g_dir)) return false;
    const auto before=g_wear;
    g_cc.page=P_WD-3;
    CcView v;
    v.who=1; v.sel=1;
    for (const auto hash:{0x9406a31eu,0x0300020bu}) {
        CcRow row;
        row.kind=6; row.act=A_WD_PIECE; row.key=hash;
        row.arg=int(wd_find(hash)-wd::PIECES);
        row.favorite_key=wd_favorite_key(row.arg);
        v.rows.push_back(row);
    }
    CcEv click{editor_input::Favorite,su_card_shown(v,0,1)};
    if (click.a!=1 || !click.bind(v) || !click.matches_row(v)) return false;
    auto changed=v;
    std::swap(changed.rows[0],changed.rows[1]);
    if (click.matches_row(changed)) return false;
    auto& selected=v.rows[click.a];
    wd_toggle_favorite(selected);
    WdFavorites from_disk;
    if (!wd_read_favorites(wd_favorites_path(),from_disk) || from_disk.items.size()!=1 ||
        !from_disk.has(selected.favorite_key) || !wd_set_same(before,g_wear)) return false;
    wd_toggle_favorite(selected);
    if (!wd_read_favorites(wd_favorites_path(),from_disk) || !from_disk.items.empty() ||
        !wd_set_same(before,g_wear)) return false;
    std::filesystem::remove(wd_favorites_path());
    std::filesystem::remove(g_dir);
    g_dir.clear();
    puts("PASS star selects the visible style, refuses a reordered card and persists without changing clothes");
    return true;
}

static bool editor_tools_test() {
    using namespace modmee::editor;
    const Part groups[]={Hair,Cosmetics,Cosmetics,Clothes,Accessories};
    for (int page=0;page<WD_NPAGES;++page)
        for (int k:WD_PAGES[page].kinds)
            if (kindPart(k)!=groups[page]) return false;
    g_cc_who=PERSCHAR_LUCIA;
    cc_options().toggle(0);
    cc_entry().state.wowner=g_cc_who;
    cc_entry().state.entire=true;
    cc_entry().generation=g_load_over_gen;
    if (!cc_entry().ready()) return false;
    g_cc_who=PERSCHAR_JASON;
    if (cc_options().keepLook() || cc_entry().ready()) return false;
    g_cc_who=PERSCHAR_LUCIA;
    if (!cc_options().locked(0)) return false;
    ++g_load_over_gen;
    if (cc_entry().ready()) return false;
    --g_load_over_gen;
    cc_entry()={};
    cc_options()={};
    modmee::Document doc;
    if (!doc.parse("size 1.0\nwear 23 12121212\nwear 31 13131313\nwear 38 14141414\nxwear 23 15151515\nwearwas 23 16161616\n",WD_N)) return false;
    for (auto pair:{std::pair{Accessories,23},std::pair{Hair,31},std::pair{Cosmetics,38}}) {
        WearSet out;
        if (!cc_prepare_items(doc,pair.first,out) || out.kinds.size()!=1 || !out.was.empty() ||
            !out.has(pair.second) || out.kinds.at(pair.second).size()!=1) return false;
    }
    tk_reset();
    g_tkp.part[0]={"editor camera",300,300};
    g_tkp.n=1;
    g_tkp.ticks=1;
    tk_reset();
    g_tkp.part[0]={"wardrobe reads",4,3};
    g_tkp.n=1;
    g_tkp.ticks=2;
    g_tkp.tick_sum=4;
    tk_game_sample();
    g_dir=std::filesystem::temp_directory_path() / L"diagnostics-test";
    if (!std::filesystem::create_directory(g_dir)) return false;
    cc_local_report();
    const auto path=g_dir / L"modmee_diagnostics.txt";
    std::ifstream stream(path);
    std::string data((std::istreambuf_iterator<char>(stream)),{});
    stream.close();
    if (data.find(CORE_VERSION)==data.npos || data.find("lead table")==data.npos ||
        data.find("Windows device searches")==data.npos ||
        data.find("Outfit layout mismatch")==data.npos || data.find("editor camera")!=data.npos ||
        data.find("wardrobe reads")==data.npos || data.find("diagnostics-test")!=data.npos) return false;
    std::filesystem::remove(path);
    std::filesystem::remove(g_dir);
    g_dir.clear();
    tk_reset();
    g_cc_who=0;
    puts("PASS partial wardrobes, category map, locks, recovery ownership, load invalidation, local diagnostics and gameplay isolation");
    return true;
}

static bool shape_library_test() {
    using namespace shape_library;
    g_dir=std::filesystem::temp_directory_path() /
        (L"modmee-shapes-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    if (!std::filesystem::create_directory(g_dir)) return false;
    const auto folder=g_dir/L"modmee_shapes"/L"female";
    if (!std::filesystem::create_directories(folder)) return false;
    std::ofstream(folder/L"one.shape",std::ios::binary)<<"Modmee shape 1 female\nRunner\ngcweightbelly -0.6\ngcmuscleback 0.4\nend\n";
    std::ofstream(folder/L"bad.shape",std::ios::binary)<<"Modmee shape 1 male\nOther\ngcmuscleback 0.5\nend\n";
    g_cc_who=PERSCHAR_LUCIA;
    g_cc.page=P_BODY;
    reload();
    if (active().entries.size()!=1 || active().entries.front().name!="Runner") return false;
    CcView v;
    rows(v);
    if (v.rows.size()!=4 || v.rows.back().act!=A_SHAPES_APPLY) return false;
    press(v.rows[2],1);
    if (active().strength!=1) return false;
    g_cc_who=PERSCHAR_JASON;
    if (active().shown || active().strength!=3 || !active().entries.empty()) return false;
    g_cc_who=PERSCHAR_LUCIA;
    g_cc_ctls={{0xefc858c0u,1.f},{0x74a5940eu,1.f},{0x083e8443u,1.f}};
    g_subj.on=true;
    g_subj.who=g_cc_who;
    g_doll.st=CcDoll::On;
    reload();
    press(v.rows.back(),-1);
    if (!g_cc_undo.empty() || !g_cc_over.empty()) return false;
    v.rows.clear();
    rows(v);
    press(v.rows.back(),-1);
    if (g_cc_undo.size()!=1 || g_cc_over.size()!=2 ||
        std::fabs(cg_pair(0xefc858c0u,0x74a5940eu)+.3f)>.0001f ||
        std::fabs(cg_pair(0x083e8443u,0)-.2f)>.0001f) return false;
    g_cc_undo.clear(); g_cc_over.clear(); g_cc_ctls.clear();
    g_cc_undo_key=0; g_cc_dirty=false;
    g_subj.on=false; g_subj.who=0;
    g_doll.st=CcDoll::Off;
    active()=Library{};
    g_cc_who=0;
    std::filesystem::remove_all(g_dir);
    g_dir.clear();
    puts("PASS imported shapes, partial blending, actor isolation, stale clicks and grouped undo");
    return true;
}

// ---- Custom clothing (--clothing). A failing check prints what it saw - the studio's state, the picker's folder
// against the test's mock Documents, the rows and the preview picture - on stdout (one line on stderr) and returns its
// code; a crash prints its exception and the step; every step is named on stdout as it starts.
static const char* g_cl_step="start";
static void cl_step(const char* what){g_cl_step=what;printf("clothing: %s\n",what);fflush(stdout);}
static const char* cl_page(mgs::ui::Page p){
    switch(p){
    case mgs::ui::Page::Home:return "Home";
    case mgs::ui::Page::Browse:return "Browse";
    case mgs::ui::Page::Meshes:return "Meshes";
    case mgs::ui::Page::Adjust:return "Adjust";
    case mgs::ui::Page::Reference:return "Reference";
    case mgs::ui::Page::Working:return "Working";
    }
    return "?";
}
static std::string cl_text(const std::string& t,size_t n=90){
    std::string o;
    for(unsigned char c:t){
        if(o.size()>=n){o+="...";break;}
        o+=c<32?'/':char(c);
    }
    return o;
}
static int cl_fail(int code,const char* what,const CcView& v){
    auto& s=gstudio::g_studio;
    printf("FAIL --clothing %d at '%s': %s\n",code,g_cl_step,what);
    printf("  studio open %d, page %s, run %d (%d%%), lead %d, F5 open %d, editing %08x, played %08x\n",int(gstudio::g_open),cl_page(s.page),
           int(s.run),s.pct,gstudio::g_host.lead(),int(g_cc.open),unsigned(g_cc_who),unsigned(g_who_played));
    printf("  fitted %d, exact %d, region %d, preview version %u, game files ready %d, undo steps %zu\n",int(s.fitted),int(s.exact),s.region,
           unsigned(s.preview_version),int(s.refs_ready),s.undo_stack().size());
    printf("  studio note%s: %s\n  editor note: %s\n",s.note_bad?" (bad)":"",cl_text(s.note,300).c_str(),cl_text(g_cc_note,300).c_str());
    printf("  picker folder:  %s\n  mock Documents: %s\n  plugins folder: %s\n",mgs::u8(s.folder).c_str(),mgs::u8(mockDocs).c_str(),mgs::u8(g_dir).c_str());
    printf("  picker items %zu:",s.items.size());
    for(size_t i=0;i<s.items.size()&&i<16;++i)printf(" [%s%s]",s.items[i].folder?"folder ":"",cl_text(s.items[i].name,40).c_str());
    printf("\n  plan: lead body %d, kind %d, parts",s.plan.sex,int(s.plan.kind));
    for(int p:s.plan.parts)printf(" %d",p);
    printf(", label '%s', size %.3f\n",cl_text(s.plan.label,40).c_str(),s.plan.adjust.size);
    {
        std::lock_guard<std::mutex> lk(g_su_studio.mu);
        printf("  preview picture %dx%d (%zu pixels), version %u, shown %u, bitmap %d\n",g_su_studio.w,g_su_studio.h,g_su_studio.bgra.size(),
               unsigned(g_su_studio.version),unsigned(g_su_studio.shown),int(g_su_studio.bm!=nullptr));
    }
    printf("  panel %dx%d, surface %d, %zu rows, selected %d:\n",g_ccw.W,g_ccw.H,int(g_su.bits!=nullptr),v.rows.size(),v.sel);
    for(size_t i=0;i<v.rows.size()&&i<80;++i){
        const auto& r=v.rows[i];
        printf("  [%2zu] kind %d act %d arg %d pic %d on %d: %s | %s\n",i,r.kind,r.act,r.arg,r.pic,int(r.on),cl_text(r.text).c_str(),cl_text(r.value,40).c_str());
    }
    fflush(stdout);
    fprintf(stderr,"FAIL --clothing %d at '%s': %s (details on stdout)\n",code,g_cl_step,what);
    fflush(stderr);
    return code;
}
static LONG WINAPI cl_crash(EXCEPTION_POINTERS* e){
    char b[400];
    const int n=snprintf(b,sizeof b,"FAIL --clothing crashed (exception 0x%08lx) at '%s'\n",
                         e&&e->ExceptionRecord?static_cast<unsigned long>(e->ExceptionRecord->ExceptionCode):0ul,g_cl_step);
    DWORD wrote=0;
    for(DWORD h:{STD_OUTPUT_HANDLE,STD_ERROR_HANDLE})
        if(n>0)WriteFile(GetStdHandle(h),b,DWORD(std::min<size_t>(size_t(n),sizeof b-1)),&wrote,nullptr);
    return EXCEPTION_EXECUTE_HANDLER;
}
#define CL_CHECK(cond,code,what) do{if(!(cond))return cl_fail(code,what,v);}while(0)
static constexpr int kAnyArg=-1000000;  // (a row of any arg)

// Custom clothing (garment_studio.inc): the real rows, press routing, the game's frame (gs_tick), the in-F5 file picker,
// the Meshes page, sliders, region wheel and preview painter on Lucia's Clothes page, with a synthetic fit. No game, no
// converter, no files outside a temporary folder: the picker sees impex.inc's mock Documents, never the tester's own.
static int clothing_steps() {
    const HRESULT co=CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    auto& w=g_ccw;
    w=CcWin{};w.W=1920;w.H=1080;w.s=1.f;
    auto& v=w.v;
    auto& s=gstudio::g_studio;
    auto find=[&](int act,int arg=kAnyArg,const char* text=nullptr){
        for(int i=0;i<int(v.rows.size());++i){
            const auto& r=v.rows[i];
            if(r.act==act&&(arg==kAnyArg||r.arg==arg)&&(!text||r.text.find(text)!=std::string::npos))return i;
        }
        return -1;
    };
    cl_step("temporary plugins and Documents folders");
    g_dir=std::filesystem::temp_directory_path()/(L"modmee-studio-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    CL_CHECK(std::filesystem::create_directories(g_dir/L"Documents"),130,"the temporary folders could not be made");
    mockDocs=g_dir/L"Documents";
    g_cc.open=true;g_cc.page=P_WD-3;g_cc_who=g_who_played=PERSCHAR_LUCIA;
    v.open=true;v.who=1;v.base="Lucia";v.tabs={"Character","Face","Body","Clothes","Hair","Settings"};v.tab_changed.resize(v.tabs.size());v.tab=3;
    unsigned ver=100;
    auto build=[&]{v.rows.clear();v.modelShelf=false;v.fitsList=0;gs_rows(v,3);v.ver=++ver;return su_render(v,w,w.W,w.H);};
    cl_step("the closed Clothes page and its Custom clothing button");
    CL_CHECK(build()&&v.rows.size()==1&&v.rows[0].act==mgs::ui::Open,131,"closed: one Custom clothing button");
    CcEv open{editor_input::Press,0};
    CL_CHECK(open.bind(v)&&open.matches_row(v)&&gs_press(v.rows[0],-1)&&gstudio::g_open,132,"the button opens Custom clothing");
    cl_step("Home for Lucia after a game frame");
    gs_tick();  // (the game's frame: the studio's first tick - the lead, the game files check, old jobs)
    CL_CHECK(build()&&gstudio::g_host.lead()==2&&s.page==mgs::ui::Page::Home,133,"Home for Lucia");
    const int browse=find(mgs::ui::Browse,0),refs=find(mgs::ui::Reference);
    CL_CHECK(browse>=0&&refs>=0,134,"Home has Import a garment file and Game files");
    CL_CHECK(su_save_png(L"studio-home.png"),134,"studio-home.png not written");
    // Render a complete provider card and both tabs. Never start the network child in this replay.
    {
        namespace mb=gstudio::browser;
        const int openModels=find(mgs::ui::Models);
        CL_CHECK(openModels>=0&&gs_press(v.rows[openModels],-1)&&build(),134,"open Browse Models");
        CL_CHECK(find(mb::Search)>=0&&find(mb::Source)>=0,134,"search and tabs");
        auto photo=std::make_shared<gtafits::Photo>();
        photo->w=photo->h=100;
        photo->pixels.assign(10000,0);
        for(int y=10;y<94;++y)for(int x=0;x<100;++x)
            if((abs(x-50)<24||y<39&&abs(x-50)<39)&&!(y<24&&abs(x-50)<24-y))
                photo->pixels[y*100+x]=y>52&&y<59?0xff15419c:0xff51e1ce;
        mgs::models::Card card;
        card.id="0123456789abcdef0123456789abcdef";card.title="Coastal shirt";card.author="Test creator";card.license="CC Attribution";
        card.photo=photo;card.conditions="Credit the author";card.source="https://sketchfab.com/models/"+card.id;
        mb::b.page.cards={card};mb::b.query=g_cc.search="Shirt";mb::b.searched=true;
        CL_CHECK(build()&&find(mb::Review)>=0,134,"model card");
        v.sel=find(mb::Review);
        CL_CHECK(build()&&su_save_png(L"models.png"),134,"models capture");
        auto stale=v.rows[find(mb::Review)];
        gs_press(stale,-1);
        mb::b.configured=false;
        CL_CHECK(build()&&find(mb::Login)<0&&find(mb::Character)<0&&find(mb::Local)<0&&find(mb::Load)<0,134,"no external or local handoff");
        mb::b.configured=true;mb::b.expiry=std::time(nullptr)+3600;
        CL_CHECK(build()&&find(mb::Character)>=0&&find(mb::Load)>=0,134,"both Sketchfab import routes");
        CL_CHECK(su_save_png(L"model-actions.png"),134,"model actions capture");
        gs_press(v.rows[find(mb::Back)],-1);
        CL_CHECK(build()&&find(mb::Source)>=0,134,"back to model tabs");
        stale=v.rows[find(mb::Review)];
        gs_press(v.rows[find(mb::Source)],1);
        gs_press(stale,-1);
        CL_CHECK(build()&&mb::b.hub&&mb::b.selected<0&&find(mb::Review)<0,134,"Hub resets stale cards");
        gs_press(v.rows[find(mb::Exit)],-1);
        v.sel=0;
        CL_CHECK(build()&&find(mgs::ui::Browse)==browse,134,"return from models");
        puts("PASS model browser panel tabs, synthetic card, stale click, back");
        // Model rail page, offscreen only. No network or live game objects.
        const auto oldTabs=v.tabs;
        const auto pages=cc_pages();
        CL_CHECK(cc_tab_of(P_MODELS)>0&&cc_page_of(cc_tab_of(P_MODELS))==P_MODELS,134,"independent Models rail");
        v.tabs={"Character","Look","Face","Body","Hair","Makeup","Tattoos","Clothes","Models","Accessories","Outfits","Fit & motion","Saved","Settings"};
        v.tab_changed.assign(v.tabs.size(),0);v.tab=8;
        g_cc.page=P_MODELS;gstudio::g_open=false;
        auto models=[&]{
            v.rows.clear();v.modelShelf=false;v.fitsList=0;
            gs_models_page(v);v.sel=g_cc.sel;v.top=g_cc.top;v.ver=++ver;
            return su_render(v,w,w.W,w.H);
        };
        CL_CHECK(models()&&mb::b.open&&mb::b.direct&&!gstudio::g_open&&find(mb::Search)>=0&&find(mb::Local)>=0,134,"direct without opening Clothes");
        // Sketchfab sign-in runs in Modmee's own window: offered at once, nothing to set up.
        CL_CHECK(mb::b.configured&&find(mb::Login,kAnyArg,"Sign in with Sketchfab")>=0&&find(mb::Account)<0&&find(mb::Retry)<0,134,"Sketchfab sign-in offered without setup");
        CL_CHECK(su_save_png(L"account-offer.png"),134,"sign-in offer capture");
        // A build without the window keeps the old explanation and stays searchable.
        mb::b.configured=false;
        CL_CHECK(models()&&find(mb::Login)<0&&find(mb::Account)>=0&&find(mb::Retry)<0,134,"unconfigured Sketchfab still searchable");
        gs_press(v.rows[find(mb::Account)],-1);
        CL_CHECK(models()&&find(mb::Back)>=0&&find(mb::Login)<0&&su_save_png(L"account-off.png"),134,"registration unavailable");
        CL_CHECK(gs_models_back()&&models(),134,"back to search");
        mb::b.configured=true;
        gs_press(v.rows[find(mb::Category)],1);
        CL_CHECK(models()&&g_cc.search=="Rigged character"&&g_cc.sel==find(mb::Search)&&su_save_png(L"tab-character.png"),134,"controller quick search");
        gs_press(v.rows[find(mb::Category)],0);
        CL_CHECK(models()&&g_cc.search=="Jacket",134,"clothing category");
        mgs::models::Reader reader;
        std::ifstream input("../local.txt");
        for(std::string line;std::getline(input,line);)if(line.starts_with("M "))reader.line(line);
        const auto preview=reader.complete()&&!reader.page.cards.empty()?reader.page.cards[0].photo:gtafits::Picture{};
        CL_CHECK(!input.is_open()||preview,134,"helper preview packet");
        const char* names[]={"Zip jacket","Jersey","Canvas vest","Rain shell","Pullover","Windbreaker"};
        // Eight imported characters as on the owner's PC (8/8: Miku-Modmee x3, Trevor x3, Firefighter x2), in this test's
        // temporary plugins folder only. Each has the converter's files, a picture made from the card fixture (slot 6 none).
        const auto lib=g_dir/L"modmee_characters";
        const char* owned[]={"Miku-Modmee","Trevor","Miku-Modmee","Trevor","Miku-Modmee","Firefighter","Trevor","Firefighter"};
        const uint32_t tints[]={0xff48d2bf,0xffc0779c,0xff899fd9,0xffe79949,0xff71af96,0xffac84cb,0xffd9c25a,0xff5a8fd9};
        auto asiOf=[&](int n){return g_dir/(L"modmee_character_"+std::to_wstring(n)+L".asi");};
        auto makeSlot=[&](int n){
            const auto dir=lib/std::to_wstring(n);
            std::filesystem::create_directories(dir/L"pack");
            std::ofstream(dir/L"custom.txt",std::ios::binary)<<owned[n];
            std::ofstream(dir/L"modmee_people.txt",std::ios::binary)<<"fixture\n";
            std::ofstream(dir/L"pack"/L"verified.txt",std::ios::binary)<<"fixture\n";
            std::ofstream(dir/L"modmee.log",std::ios::binary)<<"fixture\n";
            if(n==5)std::ofstream(dir/L"CREDIT.txt",std::ios::binary)<<"Fixture creator / CC Attribution";
            if(n==2||n==3)std::ofstream(dir/L"retry-for.txt",std::ios::binary)<<(n-2)<<" 1\n";
            if(n!=6){
                std::vector<uint8_t> rgba(size_t(photo->w)*photo->h*4);
                for(size_t i=0;i<photo->pixels.size();++i){
                    const uint32_t p=photo->pixels[i]==0xff51e1ce?tints[n]:photo->pixels[i];  // opaque or empty: no premultiply
                    rgba[i*4]=uint8_t(p>>16);rgba[i*4+1]=uint8_t(p>>8);rgba[i*4+2]=uint8_t(p);rgba[i*4+3]=uint8_t(p>>24);
                }
                const auto png=mgs::image::png_write(photo->w,photo->h,rgba.data());
                std::ofstream(dir/L"diffuse.png",std::ios::binary).write(reinterpret_cast<const char*>(png.data()),std::streamsize(png.size()));
            }
            std::ofstream(asiOf(n),std::ios::binary)<<"MZ fixture";
        };
        auto clearSlots=[&]{
            std::error_code ec;
            for(int n=0;n<8;++n){std::filesystem::remove_all(lib/std::to_wstring(n),ec);std::filesystem::remove(asiOf(n),ec);}
            mb::refreshSlots(true);
        };
        auto slotRows=[&]{return int(std::count_if(v.rows.begin(),v.rows.end(),[](const CcRow& r){return r.act==mb::Slot;}));};
        auto heading=[&](const char* text){
            return std::any_of(v.rows.begin(),v.rows.end(),[&](const CcRow& r){return r.kind==2&&r.text==text;});
        };
        auto helpWith=[&](const char* text){
            return std::any_of(v.rows.begin(),v.rows.end(),[&](const CcRow& r){return r.kind==4&&r.text.find(text)!=std::string::npos;});
        };
        // The slot pictures are decoded off the UI thread: render until every tile that has one shows it (bounded).
        auto withPictures=[&]{
            for(int k=0;k<200;++k){
                if(!models())return false;
                bool all=true;
                for(auto& r:v.rows)if(r.act==mb::Slot&&r.arg!=6&&!r.outfitPhoto)all=false;
                if(all)return models();
                Sleep(25);
            }
            return false;
        };
        for(int n=0;n<8;++n)makeSlot(n);
        mb::refreshSlots(true);
        CL_CHECK(mb::full()&&mb::b.slots.listed==8&&mb::b.slots.summary()=="Miku-Modmee x3, Trevor x3, Firefighter x2",134,"eight imported characters");
        mb::b.query=g_cc.search;mb::b.searched=true;mb::b.page.next="6";mb::b.page.slotsUsed=8;
        for(int k=0;k<6;++k){
            auto item=card;
            item.title=names[k];item.author="Fixture "+std::to_string(k+1);
            auto pic=std::make_shared<gtafits::Photo>(*photo);
            const uint32_t colors[]={0xff48d2bf,0xffc0779c,0xff899fd9,0xffe79949,0xff71af96,0xffac84cb};
            for(int y=0;y<100;++y)for(int x=0;x<100;++x){
                auto& pixel=pic->pixels[y*100+x];
                if(pixel==0xff51e1ce)pixel=colors[k];
                if(pixel&&(k%2==0)&&x>48&&x<52)pixel=0xff182832;
            }
            item.photo=k==5?gtafits::Picture{}:k==1&&preview?preview:pic;
            if(k==4)item.block="Licence does not allow editing.";
            mb::b.page.cards.push_back(item);
        }
        CL_CHECK(models(),134,"model list");
        int first=find(mb::Review);g_cc.sel=first;
        CL_CHECK(first>0&&model_grid_move(v.rows,first,1,0)==first+1&&model_grid_move(v.rows,first+2,0,1)==first+5,134,"dpad card geometry");
        for(int height:{720,1080}){
            w.W=height*16/9;w.H=height;w.s=std::clamp(height/1080.f,.75f,2.5f);
            g_sua={};++g_cc.top;
            CL_CHECK(models()&&models(),134,"render provider shelf");
            int tiles=0,rail=0;
            for(auto& box:g_suh.boxes){
                if(box.kind==1&&box.i==8)++rail;
                if(box.kind!=10||box.i<first||box.i>=first+6)continue;
                int ix=-1;
                CL_CHECK(su_hit_box(int((box.x0+box.x1)/2),int((box.y0+box.y1)/2),&ix)==10&&ix==box.i,134,"pointer card targeting");
                ++tiles;
            }
            CL_CHECK(tiles==6&&rail,134,"six visible cards and Models rail");
            CL_CHECK(su_save_png(height==720?L"tab-720.png":L"tab-1080.png"),134,"tab screenshot");
        }
        // Your imported characters, under the search (the catalog keeps its place): names with #slot for duplicates,
        // credit or copy, pictures, what fills 8/8, and the D-pad stays inside the slot tiles.
        const int slot0=find(mb::Slot,0);
        CL_CHECK(heading("Your imported characters   8/8")&&helpWith("Miku-Modmee x3, Trevor x3, Firefighter x2")&&slotRows()==8&&
            slot0>first+5&&find(mb::Slot,7)<find(mb::Exit)&&v.modelStatus=="8/8 SLOTS USED"&&v.rows[slot0].text=="Miku-Modmee  #0"&&
            v.rows[find(mb::Slot,5)].var=="Fixture creator / CC Attribution"&&v.rows[find(mb::Slot,2)].var=="Copy of #0"&&
            model_grid_move(v.rows,slot0,0,1)==slot0+3,134,"imported characters listed under the search");
        g_sua={};++g_cc.top;g_cc.sel=slot0;
        CL_CHECK(withPictures()&&!v.rows[find(mb::Slot,6)].outfitPhoto&&su_save_png(L"tab-imported.png"),134,"imported characters with pictures");
        gs_press(v.rows[find(mb::Slot,5)],-1);
        CL_CHECK(models()&&mb::b.slot==5&&v.modelStatus=="IMPORTED CHARACTERS"&&find(mb::Remove,5,"Remove from game")>=0&&find(mb::Replace)<0&&
            find(mb::Keep)<0&&v.modelBack==find(mb::Back)&&helpWith("Fixture creator / CC Attribution"),134,"imported character view");
        g_cc.sel=find(mb::Remove,5);
        CL_CHECK(models()&&models()&&su_save_png(L"tab-slot.png"),134,"imported character capture");
        // Esc / B closes the view (the same Back), on its tile.
        CL_CHECK(gs_models_back()&&models()&&mb::b.slot<0&&g_cc.sel==find(mb::Slot,5)&&!gs_models_back(),134,"Back from an imported character");
        // Remove: twice; folder 7 and its module move to modmee_characters\removed\<stamp>-slot7 on this NTFS volume.
        gs_press(v.rows[find(mb::Slot,7)],-1);
        CL_CHECK(models()&&mb::b.slot==7,134,"open slot 7");
        gs_press(v.rows[find(mb::Remove,7)],-1);
        CL_CHECK(models()&&find(mb::Remove,7,"Press again to remove Firefighter  #7")>=0&&std::filesystem::is_directory(lib/L"7"),134,"Remove asks twice");
        gs_press(v.rows[find(mb::Remove,7)],-1);
        CL_CHECK(models()&&mb::b.slot<0&&helpWith("Firefighter removed. Slot 7 is free.")&&heading("Your imported characters   7/8")&&slotRows()==7&&
            !std::filesystem::exists(lib/L"7")&&!std::filesystem::exists(asiOf(7))&&g_cc.sel==find(mb::Slot,6),134,"Remove moved slot 7");
        {
            int backups=0;
            for(auto& e:std::filesystem::directory_iterator(lib/L"removed")){
                const auto d=e.path();
                backups+=std::filesystem::is_regular_file(d/L"7"/L"custom.txt")&&std::filesystem::is_regular_file(d/L"modmee_character_7.asi")&&
                    std::filesystem::is_regular_file(d/L"REMOVED.txt")&&d.filename().wstring().ends_with(L"-slot7");
            }
            CL_CHECK(backups==1&&!std::filesystem::exists(lib/L".install-7")&&std::filesystem::is_directory(lib/L"5"),134,"slot 7 backup, no lock left, others kept");
        }
        // Back to the owner's 8/8 for the account captures.
        mb::b.message.clear();makeSlot(7);mb::refreshSlots(true);
        g_cc.sel=first;
        CL_CHECK(models()&&find(mb::Review)==first&&heading("Your imported characters   8/8"),134,"eight again");
        gs_press(v.rows[first],-1);
        CL_CHECK(models()&&find(mb::Local)<0&&find(mb::Load)<0&&find(mb::Login,kAnyArg,"Sign in with Sketchfab")>=0&&mb::b.page.slotsUsed==8&&su_save_png(L"tab-details.png"),134,"8/8 credit, sign-in offered, no file fallback");
        // Offline visual fixtures only. No auth action is dispatched here.
        auto captureAccount=[&](const wchar_t* name,int action){
            g_sua={};mb::jump();
            if(!models()||find(action)<0)return false;
            g_cc.sel=find(action);
            return models()&&models()&&su_save_png(name);
        };
        const auto baseName=v.base;
        v.base="OFFLINE MOCK";
        mb::b.configured=mb::b.checked=true;
        CL_CHECK(captureAccount(L"account-start.png",mb::Login)&&find(mb::Load)<0,134,"sign in on selected result");
        mb::b.busy=true;mb::b.mode="login";
        CL_CHECK(captureAccount(L"account-wait.png",mb::Stop)&&find(mb::Login)<0,134,"cancel sign in");
        mb::b.busy=false;mb::b.mode.clear();
        mb::b.message="Cancelled.";
        CL_CHECK(captureAccount(L"account-cancel.png",mb::Login),134,"cancelled");
        mb::b.message="Sign-in declined. Try again.";
        CL_CHECK(captureAccount(L"account-error.png",mb::Login),134,"declined");
        mb::b.message="Signed in to Sketchfab on this PC.";mb::b.expiry=std::time(nullptr)+3600;
        CL_CHECK(captureAccount(L"account-success.png",mb::Logout)&&find(mb::Load)>=0&&find(mb::Character)>=0&&
            v.rows[find(mb::Character)].value=="Choose a slot to free"&&mb::full(),134,"signed in at full slots: both routes, the character one via a slot");
        // 8/8: Import as character opens the chooser. Nothing moves and no download starts until a slot is freed.
        gs_press(v.rows[find(mb::Character)],-1);
        CL_CHECK(models()&&mb::b.choose&&!mb::b.busy&&heading("Choose a character to replace")&&slotRows()==8&&find(mb::PreviewOnly)<0&&
            helpWith("for Zip jacket")&&helpWith("Miku-Modmee x3, Trevor x3, Firefighter x2")&&v.modelStatus=="IMPORTED CHARACTERS"&&
            v.modelBack==find(mb::Back),134,"slot chooser");
        g_sua={};++g_cc.top;g_cc.sel=find(mb::Slot,0);
        CL_CHECK(withPictures()&&su_save_png(L"tab-choose.png"),134,"slot chooser capture");
        gs_press(v.rows[find(mb::Slot,7)],-1);
        CL_CHECK(models()&&mb::b.slot==7&&find(mb::Replace,7,"Replace with Zip jacket")>=0&&find(mb::Remove)<0,134,"slot to replace");
        g_cc.sel=find(mb::Replace,7);
        gs_press(v.rows[g_cc.sel],-1);
        CL_CHECK(models()&&find(mb::Replace,7,"Press again to replace Firefighter  #7")>=0&&models()&&su_save_png(L"tab-replace.png")&&
            std::filesystem::is_directory(lib/L"7")&&!mb::b.busy,134,"Replace asks twice");
        // Esc / B: the view, then the chooser, then the same card's buttons again. Nothing moved.
        CL_CHECK(gs_models_back()&&models()&&mb::b.choose&&mb::b.slot<0&&g_cc.sel==find(mb::Slot,7),134,"Back to the chooser");
        CL_CHECK(gs_models_back()&&models()&&!mb::b.choose&&!mb::b.busy&&g_cc.sel==find(mb::Character)&&slotRows()==0&&
            mb::b.slots.used==8&&std::filesystem::is_directory(lib/L"7"),134,"Back to the card");
        std::filesystem::remove_all(lib/L"7");std::filesystem::remove(asiOf(7));mb::refreshSlots(true);
        CL_CHECK(captureAccount(L"account-free.png",mb::Character)&&find(mb::Load)>=0&&v.rows[find(mb::Character)].value=="Preview full model",134,"free slot and clothing");
        makeSlot(7);mb::refreshSlots(true);
        CL_CHECK(mb::full(),134,"8/8 again");
        mb::b.busy=true;mb::b.mode="load";mb::b.step="Downloading a self-contained GLB";mb::b.pct=35;
        CL_CHECK(captureAccount(L"account-load.png",mb::Stop),134,"direct download mock");
        mb::b.busy=false;mb::b.mode.clear();mb::b.pct=0;
        mb::b.expiry=0;mb::b.message="Signed out on this PC.";
        CL_CHECK(captureAccount(L"account-out.png",mb::Login)&&find(mb::Load)<0,134,"signed out");
        mb::b.message="Sign-in expired. Try again.";
        CL_CHECK(captureAccount(L"account-expired.png",mb::Login)&&mb::b.selected==0&&g_cc.search=="Jacket",134,"expired on same result");
        mb::b.configured=false;mb::b.message.clear();mb::jump();
        v.base=baseName;
        CL_CHECK(gs_models_back()&&models()&&g_cc.sel==first,134,"Back returns focus");
        gs_press(v.rows[find(mb::Local)],-1);
        CL_CHECK(models()&&find(mb::LocalCharacter,kAnyArg,"Import as character")>=0&&v.rows[find(mb::LocalCharacter)].value=="Choose a slot to free"&&
                 find(mb::ConfirmLocal)>=0&&helpWith("Miku-Modmee x3")&&su_save_png(L"tab-local.png"),134,"independent local character and clothing");
        // A local file at 8/8: the same chooser, plus Preview only (no slot needed).
        gs_press(v.rows[find(mb::LocalCharacter)],-1);
        CL_CHECK(models()&&mb::b.choose&&mb::b.fromLocal&&find(mb::PreviewOnly,kAnyArg,"Preview only")>=0&&slotRows()==8&&helpWith("for your file"),134,"local slot chooser");
        CL_CHECK(gs_models_back()&&models()&&!mb::b.choose&&mb::b.local&&g_cc.sel==find(mb::LocalCharacter),134,"Back to the local choices");
        CL_CHECK(gs_models_back()&&models(),134,"Back from independent local files");
        gs_press(v.rows[find(mb::Source)],1);
        CL_CHECK(models()&&find(mb::Login)<0&&find(mb::Retry)<0&&find(mb::Search)<0&&find(mb::Local)>=0&&su_save_png(L"tab-hub.png"),134,"Hub unavailable and local fallback");
        mb::b.configured=mb::b.checked=true;
        v.base="OFFLINE MOCK";
        CL_CHECK(captureAccount(L"account-hub.png",mb::Login)&&find(mb::Search)<0,134,"Hub sign-in");
        mb::b.busy=true;mb::b.mode="login";
        CL_CHECK(captureAccount(L"account-hub-wait.png",mb::Stop),134,"Hub wait");
        mb::b.busy=false;mb::b.mode.clear();mb::b.expiry=std::time(nullptr)+3600;
        auto demo=card;
        demo.title="Demo avatar";demo.source="Synthetic fixture";demo.license="Preview only";
        demo.conditions="Preview permitted;Credit required;No alterations";
        mb::b.page.cards={demo};mb::b.searched=true;mb::b.query=g_cc.search="Casual";
        CL_CHECK(captureAccount(L"account-hub-search.png",mb::Review),134,"Hub results");
        mb::b.selected=0;
        CL_CHECK(captureAccount(L"account-hub-terms.png",mb::Load)&&find(mb::Local)<0,134,"Hub terms");
        mb::b.preview=preview?preview:photo;
        CL_CHECK(captureAccount(L"account-hub-preview.png",mb::Logout)&&find(mb::Load)<0&&
            find(mb::Character)<0&&find(mb::Local)<0,134,"Hub preview only");
        mb::clearSession();v.base=baseName;
        CL_CHECK(models()&&find(mb::Login)>=0&&find(mb::Review)<0,134,"Hub clear");
        puts("PASS offline Sketchfab + Hub account captures, guarded, signed out, waiting, cancelled, declined, success and expiry");
        gs_press(v.rows[find(mb::Exit)],-1);
        CL_CHECK(g_cc.page==P_WD-3&&gstudio::g_open,134,"return to collection");
        if(preview){
            g_cc.page=P_MODELS;gstudio::g_local_avatar=preview;
            s.page=mgs::ui::Page::Avatar;s.plan.label="Preview fixture";s.plan.credit="Original test model";
            s.inspected=mgs::pipe::parse_inspect(mgs::read_text("../local-preview/inspect.txt",1<<20));
            CL_CHECK(!s.inspected.parts.empty(),134,"real helper mesh counts");
            s.plan.source="avatar.vrm";s.plan.sex=2;s.plan.parts={0};
            s.inspected.notes.push_back("Character slots 8/8 in use or reserved.");
            CL_CHECK(models()&&find(mgs::ui::AvatarNew)<0&&su_save_png(L"tab-slots.png"),134,"local preview and capacity");
            CL_CHECK(gs_models_back()&&models()&&s.page==mgs::ui::Page::Meshes&&v.modelBack>=0&&
                std::any_of(v.rows.begin(),v.rows.end(),[](const auto& row){return row.pic==98&&row.outfitPhoto;})&&
                su_save_png(L"tab-meshes.png"),134,"mesh preview and pad Back");
            CL_CHECK(gs_models_back()&&models()&&mb::b.direct&&find(mb::Local)>=0,134,"back to direct Models");
            // 8/8: Preview only opens the same file picker and leaves every slot as it is.
            gs_press(v.rows[find(mb::Local)],-1);
            CL_CHECK(models()&&find(mb::LocalCharacter)>=0,134,"local import at 8/8");
            gs_press(v.rows[find(mb::LocalCharacter)],-1);
            CL_CHECK(models()&&mb::b.choose&&find(mb::PreviewOnly)>=0,134,"local chooser at 8/8");
            gs_press(v.rows[find(mb::PreviewOnly)],-1);
            CL_CHECK(models()&&s.page==mgs::ui::Page::Browse&&std::filesystem::is_directory(lib/L"7")&&std::filesystem::exists(asiOf(0))&&
                gs_models_back()&&models()&&find(mb::Search)>=0,134,"Preview only picker and Back");
            // With a free slot the file goes straight to the picker.
            clearSlots();
            gs_press(v.rows[find(mb::Local)],-1);
            CL_CHECK(models()&&find(mb::LocalCharacter,kAnyArg,"Import as character")>=0&&
                v.rows[find(mb::LocalCharacter)].value=="Full VRM, GLB or glTF",134,"local import");
            gs_press(v.rows[find(mb::LocalCharacter)],-1);
            CL_CHECK(models()&&s.page==mgs::ui::Page::Browse&&gs_models_back()&&models()&&find(mb::Search)>=0&&slotRows()==0,134,"picker and Back");
            gs_press(v.rows[find(mb::Exit)],-1);
            s.inspected={};s.plan={};s.page=mgs::ui::Page::Home;gstudio::g_local_avatar.reset();
        }
        clearSlots();
        mb::shutdown();  // (joins the slot-picture worker, as gs_shutdown does before unload)
        v.tabs=oldTabs;v.tab_changed.assign(oldTabs.size(),0);v.tab=3;g_cc.page=P_WD-3;g_cc.sel=v.sel=0;
        CL_CHECK(build()&&find(mgs::ui::Browse)==browse,134,"original clothing route");
        puts("PASS independent Models rail, two grid sizes, six mouse targets, D-pad, local choices, same-card back, Hub guard and full slots");
        puts("PASS imported characters on Windows: listed with pictures under the search, 8/8 summary, slot view, Esc/B, Remove twice moved on NTFS, chooser, Replace twice, local chooser with Preview only");
    }
    // the in-F5 file picker lists the (mock) Documents folder: model files and folders only; a press from an older list
    // is refused; into a folder and up again
    cl_step("the file picker on the mock Documents");
    std::ofstream(mockDocs/L"tee.glb",std::ios::binary)<<"glTF";
    std::ofstream(mockDocs/L"readme.txt",std::ios::binary)<<"x";
    CL_CHECK(std::filesystem::create_directory(mockDocs/L"More"),130,"the temporary sub folder could not be made");
    std::ofstream(mockDocs/L"More"/L"jacket.obj",std::ios::binary)<<"v 0 0 0\n";
    CcEv stale{editor_input::Press,refs};
    CL_CHECK(stale.bind(v),135,"a press bound to a Home row");
    gs_press(v.rows[browse],-1);
    gs_tick();
    CL_CHECK(build()&&s.page==mgs::ui::Page::Browse&&!stale.matches_row(v),136,"the picker shown, the Home press refused");
    CL_CHECK(s.folder==mockDocs,150,"the picker opened another folder than the test's mock Documents (it must never list the tester's own)");
    bool tee=false,txt=false;
    for(auto& r:v.rows){tee|=r.act==mgs::ui::Item&&r.text=="tee.glb";txt|=r.text.find("readme.txt")!=std::string::npos;}
    CL_CHECK(tee&&!txt,137,"tee.glb listed as a model file, readme.txt left out");
    const int more=find(mgs::ui::Item,kAnyArg,"[ ] More");
    CL_CHECK(more>=0&&find(mgs::ui::Place)>=0,151,"the sub folder and the places listed");
    CL_CHECK(su_save_png(L"studio-browse.png"),152,"studio-browse.png not written");
    gs_press(v.rows[more],-1);
    CL_CHECK(build()&&s.folder==mockDocs/L"More"&&find(mgs::ui::Item,kAnyArg,"jacket.obj")>=0&&find(mgs::ui::Up)>=0,153,"into the sub folder: jacket.obj and Up one folder");
    gs_press(v.rows[find(mgs::ui::Up)],-1);
    CL_CHECK(build()&&s.folder==mockDocs&&find(mgs::ui::Item,kAnyArg,"tee.glb")>=0,154,"Up one folder: the mock Documents again");
    // the Meshes page of a picked file, as the converter's inspect fills it: two meshes (the mannequin left out), the
    // type and lead chips with the chip index F5's arrows and clicks send
    cl_step("the Meshes page: mesh toggles, type and lead chips");
    {
        mgs::pipe::Inspected in;
        in.format="glb";in.posable=true;
        mgs::pipe::Inspected::Part shirt,body;
        shirt.index=0;shirt.triangles=1200;shirt.rgb=0xC81E1E;shirt.picture=shirt.skinned=true;shirt.name="Shirt";
        body.index=1;body.triangles=3000;body.rgb=0xD2A08C;body.skinned=body.mannequin=true;body.name="Mannequin body";
        in.parts={shirt,body};
        s.inspected=in;
        s.plan=mgs::Plan{};
        s.plan.source=mockDocs/L"tee.glb";s.plan.sex=2;s.plan.kind=mgs::Kind::Top;s.plan.parts={0};s.plan.label="tee";
        s.page=mgs::ui::Page::Meshes;
    }
    gs_tick();
    CL_CHECK(build(),155,"the Meshes page painted");
    {
        const int leadChip=find(mgs::ui::LeadChip),typeChip=find(mgs::ui::KindChip,0),moreChip=find(mgs::ui::KindChip,1);
        const int shirtRow=find(mgs::ui::PartToggle,0),bodyRow=find(mgs::ui::PartToggle,1),fitRow=find(mgs::ui::Fit);
        CL_CHECK(leadChip>=0&&typeChip>=0&&moreChip>=0&&shirtRow>=0&&bodyRow>=0&&fitRow>=0,155,"Meshes rows: lead and type chips, two mesh toggles, Fit");
        CL_CHECK(v.rows[leadChip].kind==7&&v.rows[leadChip].value=="10"&&v.rows[typeChip].value=="1000"&&v.rows[moreChip].value=="0000"&&
                 v.rows[shirtRow].text=="[x] Shirt"&&v.rows[bodyRow].text=="[ ] Mannequin body",155,"Lucia, Top, the shirt in and the mannequin left out");
        CL_CHECK(su_save_png(L"studio-meshes.png"),156,"studio-meshes.png not written");
        gs_press(v.rows[bodyRow],-1);
        CL_CHECK(s.plan.parts==std::vector<int>({0,1})&&build(),157,"the mannequin toggled in");
        const int toggled=find(mgs::ui::PartToggle,1);
        CL_CHECK(toggled>=0&&v.rows[toggled].text=="[x] Mannequin body"&&v.rows[toggled].on,157,"its row shows it in");
        gs_press(v.rows[toggled],-1);
        CL_CHECK(s.plan.parts==std::vector<int>({0})&&build(),157,"the mannequin toggled out again");
        gs_press(v.rows[find(mgs::ui::KindChip,0)],2);
        CL_CHECK(s.plan.kind==mgs::Kind::Bottom,158,"Type chip 3: Bottoms");
        gs_press(v.rows[find(mgs::ui::KindChip,1)],0);
        CL_CHECK(s.plan.kind==mgs::Kind::Hat&&build()&&v.rows[find(mgs::ui::KindChip,1)].value=="1000"&&v.rows[find(mgs::ui::KindChip,0)].value=="0000",
                 158,"second type row, chip 1: Hat");
        gs_press(v.rows[find(mgs::ui::KindChip,0)],0);
        CL_CHECK(s.plan.kind==mgs::Kind::Top,158,"back to Top");
        CL_CHECK(build(),159,"the Meshes page painted again");
        gs_press(v.rows[find(mgs::ui::LeadChip)],1);
        CL_CHECK(s.plan.sex==1,159,"Fit to chip 2: Jason's body");
        CL_CHECK(build()&&find(0,kAnyArg,"Fitted to Jason")>=0&&find(mgs::ui::Fit,kAnyArg,"Fit to Jason")>=0,159,"a fit for Jason on Lucia's page says it is Jason's only");
        gs_press(v.rows[find(mgs::ui::LeadChip)],0);
        CL_CHECK(s.plan.sex==2&&build(),159,"back to Lucia's body");
    }
    // a synthetic fit: a tube shirt on Modmee's body of Lucia, three regions
    cl_step("the Adjust page: a synthetic fit and its private preview");
    {
        const auto b=mgs::body::mannequin(2);
        mgs::Fitted f;
        f.sex=2;f.kind=mgs::Kind::Top;
        const int ring=24,levels=12;
        for(int i=0;i<levels;++i)for(int k=0;k<ring;++k){
            const float a=6.2831853f*k/ring,z=-0.08f+0.5f*i/(levels-1);
            f.pos.push_back({0.19f*std::cos(a),0.14f*std::sin(a),z});
            f.nrm.push_back({std::cos(a),std::sin(a),0});
            f.uv.push_back({float(k)/ring,float(i)/levels});
            f.region.push_back(uint8_t(i<4?0:i<8?1:2));
            f.weld.push_back(uint32_t(f.weld.size()));
            f.joint.push_back({mgs::joaat("BM_Spine0"),0,0,0});f.weight.push_back({1,0,0,0});
        }
        for(int i=0;i+1<levels;++i)for(int k=0;k<ring;++k){
            const uint32_t a=i*ring+k,c=i*ring+(k+1)%ring;
            f.idx.insert(f.idx.end(),{a,c,a+ring,c,c+ring,a+ring});
        }
        f.colours=f.auto_colours={{200,30,30},{235,235,235},{20,30,120}};
        f.region_area={0.2f,0.1f,0.2f};
        f.body_pos=b.pos;
        for(auto& t:b.tris)f.body_idx.insert(f.body_idx.end(),{t[0],t[1],t[2]});
        s.fit=f;s.shown=f.pos;s.fitted=s.exact=true;s.page=mgs::ui::Page::Adjust;s.plan.label="Tube shirt";++s.preview_version;
    }
    gs_tick();  // (the game's frame draws the preview picture: draw_preview)
    CL_CHECK(build(),138,"the Adjust page painted");
    int preview=-1,size=-1,region=-1;
    for(int i=0;i<int(v.rows.size());++i){
        const auto& r=v.rows[i];
        if(r.kind==4&&r.pic==mgs::ui::PREVIEW_PIC)preview=i;
        if(r.act==mgs::ui::Slider&&r.arg==0)size=i;
        if(r.act==mgs::ui::Region&&r.arg==0)region=i;
    }
    CL_CHECK(preview>=0&&size>=0&&region>=0,139,"Adjust rows: the preview, the Size slider and region 1");
    CL_CHECK(cc_row_h(v.rows[preview])==cc_px(340),139,"the preview row is 340 px high");
    {
        bool shown=false;
        {
            std::lock_guard<std::mutex> lk(g_su_studio.mu);
            shown=g_su_studio.bm&&g_su_studio.shown==g_su_studio.version&&g_su_studio.w==300&&g_su_studio.h==360;
        }
        CL_CHECK(shown,140,"the panel made the 300x360 preview bitmap of the latest picture");
    }
    CL_CHECK(su_save_png(L"studio-adjust.png"),141,"studio-adjust.png not written");
    // a slider: the real cc_set_row path
    cl_step("a fit slider, a region's wheel and its RGB sliders");
    cc_set_row(v.rows[size],true,0.75f,0,false);
    CL_CHECK(std::fabs(s.plan.adjust.size-(0.7f+0.75f*0.7f))<=0.011f&&s.undo_stack().size()==1&&!s.exact,142,"Size slider: 122%, one undo step, the exact fit pending");
    gs_tick();
    // a region's wheel and its RGB sliders
    gs_press(v.rows[region],-1);
    CL_CHECK(build()&&s.region==0,143,"region 1 opened");
    int wheel=-1,red=-1;
    for(int i=0;i<int(v.rows.size());++i){
        if(v.rows[i].kind==4&&v.rows[i].pic==30&&v.rows[i].arg==material_rgb::studioFirst)wheel=i;
        if(v.rows[i].act==material_rgb::slider&&v.rows[i].arg==material_rgb::studioFirst*3)red=i;
    }
    CL_CHECK(wheel>=0&&red>=0,144,"region 1's wheel (track 8) and its Red slider");
    material_rgb::wheel(material_rgb::studioFirst,120,80,90);
    gs_tick();  // (the game's frame takes the wheel's colour: wheels)
    const uint32_t green=s.colour_of(0);
    CL_CHECK(((green>>8)&255)>((green>>16)&255)&&s.plan.region_rgb[0]==int(green),145,"the wheel made region 1 green, kept as the player's colour");
    cc_set_row(v.rows[red],true,1.f,0,false);
    gs_tick();
    CL_CHECK(((s.colour_of(0)>>16)&255)==255,146,"the Red slider at 255");
    CL_CHECK(build()&&su_save_png(L"studio-colours.png"),147,"studio-colours.png not written");
    // F5 closed while the converter works: the studio is left alone (with F5 closed the host has no lead: that is not
    // another lead, the job must not be cancelled for it)
    cl_step("F5 closed while the converter works");
    {
        const auto page=s.page;
        g_cc.open=false;
        s.run=mgs::ui::Run::Fit;
        gs_tick();
        const bool alone=s.run==mgs::ui::Run::Fit&&s.page==page&&s.note.find("changed lead")==std::string::npos;
        s.run=mgs::ui::Run::None;
        g_cc.open=true;
        CL_CHECK(alone,160,"a job running while F5 is closed is left alone");
    }
    // another lead in the editor: a press made on Lucia's page is dropped, her unsaved fit closes, nothing of hers is
    // shown to Jason
    cl_step("another lead in the editor");
    const int save=find(mgs::ui::Save);
    CL_CHECK(save>=0,148,"Lucia's Save row");
    const CcRow lucias=v.rows[save];
    g_cc_who=g_who_played=PERSCHAR_JASON;
    gs_press(lucias,-1);  // (before any frame of Jason's)
    CL_CHECK(s.run==mgs::ui::Run::None&&s.page==mgs::ui::Page::Home&&s.region==-1&&s.note.find("changed lead")!=std::string::npos,148,
             "Lucia's press after the change is dropped and her unsaved fit closed");
    gs_tick();
    CL_CHECK(s.page==mgs::ui::Page::Home&&gstudio::g_host.lead()==1,148,"Home for Jason");
    CL_CHECK(build()&&find(0,kAnyArg,"CUSTOM CLOTHING - JASON")>=0&&find(0,kAnyArg,"Saved for Jason")>=0&&find(mgs::ui::Region)<0&&find(mgs::ui::Slider)<0&&
             std::none_of(v.rows.begin(),v.rows.end(),[](const CcRow& r){return r.pic==mgs::ui::PREVIEW_PIC;}),161,"Jason's Home shows nothing of Lucia's fit");
    cl_step("Back to the wardrobe");
    gs_press([]{CcRow r;r.act=mgs::ui::Close;return r;}(),-1);
    v.rows.clear();gs_rows(v,3);
    CL_CHECK(!gstudio::g_open&&v.rows.size()==1,149,"closed: the one button again");
    su_free();
    g_cc={};g_cc_who=g_who_played=0;
    std::error_code ec;
    std::filesystem::remove_all(g_dir,ec);
    g_dir.clear();
    mockDocs.clear();
    if(SUCCEEDED(co))CoUninitialize();
    puts("PASS Custom clothing on the real panel: open, file picker on the mock Documents (models and folders only, stale click refused, "
         "into a folder and up), meshes page (mesh toggles, type and lead chips), preview, slider, region wheel and RGB, F5 closed while "
         "working, lead change (stale press dropped), close");
    return 0;
}
// (panel_test is built with /EHa: a crash on this thread arrives as an exception - its code is kept)
struct ClCrash{unsigned code;};
static void __cdecl cl_seh(unsigned code,EXCEPTION_POINTERS*){throw ClCrash{code};}
static int clothing_test() {
    SetUnhandledExceptionFilter(cl_crash);  // (another thread's crash)
    _set_se_translator(cl_seh);
    try {
        return clothing_steps();
    } catch(const ClCrash& e) {
        printf("FAIL --clothing crashed (exception 0x%08x) at '%s'\n",e.code,g_cl_step);
        fflush(stdout);
        fprintf(stderr,"FAIL --clothing crashed (exception 0x%08x) at '%s'\n",e.code,g_cl_step);
        fflush(stderr);
        return 128;
    } catch(const std::exception& e) {
        printf("FAIL --clothing threw at '%s': %s\n",g_cl_step,e.what());
        fflush(stdout);
        fprintf(stderr,"FAIL --clothing threw at '%s': %s\n",g_cl_step,e.what());
    } catch(...) {
        printf("FAIL --clothing threw at '%s'\n",g_cl_step);
        fflush(stdout);
        fprintf(stderr,"FAIL --clothing threw at '%s'\n",g_cl_step);
    }
    fflush(stderr);
    return 129;
}

// #111: another mod's window procedure in front of the editor's hides the pointer. A real window, never shown.
static WNDPROC pointer_own=nullptr;
static int pointer_keys=0;
static LRESULT CALLBACK pointer_mod(HWND h,UINT m,WPARAM w,LPARAM l) {
    if(m==WM_SETCURSOR && LOWORD(l)==HTCLIENT){SetCursor(nullptr);return 1;}
    if(m==WM_KEYDOWN)++pointer_keys;
    return CallWindowProcW(pointer_own,h,m,w,l);
}
static bool pointer_test() {
    WNDCLASSW wc{};
    wc.lpfnWndProc=&cc_wndproc;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"ModmeePointerTest";
    if(!RegisterClassW(&wc))return false;
    g_cc_behind=nullptr;
    HWND h=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,L"",WS_POPUP,0,0,10,10,nullptr,nullptr,wc.hInstance,nullptr);
    if(!h)return false;
    const HCURSOR arrow=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    const auto ask=[&]{SendMessageW(h,WM_SETCURSOR,reinterpret_cast<WPARAM>(h),MAKELPARAM(HTCLIENT,WM_MOUSEMOVE));return GetCursor();};
    const auto move=[&]{ask();SendMessageW(h,WM_MOUSEMOVE,0,0);return GetCursor();};
    const auto front=[&]{return reinterpret_cast<WNDPROC>(GetWindowLongPtrW(h,GWLP_WNDPROC));};
    bool ok=move()==arrow && front()==&cc_wndproc;
    pointer_own=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(h,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(&pointer_mod)));
    ok=ok && pointer_own && !ask() && move()==arrow && front()==&cc_pointer_proc && ask()==arrow;
    SendMessageW(h,WM_KEYDOWN,VK_SHIFT,0);
    ok=ok && pointer_keys==1;
    g_cfg.panel_pointer=false;
    ok=ok && !move();
    g_cfg.panel_pointer=true;
    DestroyWindow(h);
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    g_cc_behind=nullptr;
    puts(ok?"PASS the mouse pointer stays over the editor beside a mod that hides it":"FAIL mouse pointer beside a mod that hides it");
    return ok;
}

#include "gtafits_windows.inc"
#include "pages_windows.inc"
int main(int argc,char** argv) {
    if(argc==3 && !strcmp(argv[1],"--pages"))return pages_test(argv[2]);
    if(argc==2 && !strcmp(argv[1],"--gtafits"))return fits_test();
    if(argc==2 && !strcmp(argv[1],"--finder"))return finder_test();
    if(argc==2 && !strcmp(argv[1],"--clothing"))return clothing_test();
    if(argc==3 && !strcmp(argv[1],"--sharing")) return sharing_test(argv[2]);
    if(!pool_read_test())return 70;
    if (!shape_library_test()) return 25;
    if (!editor_tools_test()) return 24;
    if(!favorite_test())return 23;
    if(!pointer_test())return 71;
    const HRESULT co=CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    g_su_still=true;
    unsigned ver=0;
    for (int height:{720,1080,1440,1080}) {
        const int width=height*16/9;
        auto& w=g_ccw;
        w=CcWin{};
        w.W=width;
        w.H=height;
        w.s=std::clamp(height/1080.f,0.75f,2.5f);
        auto& v=w.v;
        v.open=true;
        v.who=1;
        v.base="Lucia";
        v.tabs={"Character","Face","Body","Clothes","Hair","Settings"};
        v.tab_changed.resize(v.tabs.size());
        v.keys="Keyboard";
        {
            auto previous=v;
            v.tab=5;
            su_settings_rows(v);
            v.ver=++ver;
            for(int j=0;j<int(v.rows.size());++j)
                if(v.rows[j].act==A_SETTING){v.sel=j;break;}
            if(v.rows.size()<4 || v.rows[1].text!="worldsmith by worldsmithh" ||
               v.rows[3].text!="Research by KLVS and Z-ROX" || !su_render(v,w,width,height))return 119;
            const auto creditArea=su_lay();
            if(!g_su.fmt[SF_HELPW] || w.scroll!=0 || su_row_hh(v,1)<=0 ||
               su_row_top(v,3)+su_row_hh(v,3)>creditArea.bot-creditArea.top)return 120;
            printf("PASS Settings credits visible at %d pixels: %s, %s\n",height,v.rows[1].text.c_str(),v.rows[3].text.c_str());
            v=previous;
            auto& b=finder_ui::box;
            b.active=true;
            b.index.push_back({P_FACE,A_FS,1,-1,"Nose bridge","Face","Nose","nose bridge 鼻梁"});
            b.query="鼻梁";b.refresh();finder_ui::draw(v);v.ver=++ver;
            if(v.sel!=2||!su_render(v,w,width,height))return 116;
            v=previous;b.numeric=true;b.row.text="Nose bridge";b.range={-5,5,"mm"};b.query="-1,5";
            finder_ui::draw(v);v.ver=++ver;
            if(v.rows.size()!=4||!su_render(v,w,width,height))return 117;
            b={};v=previous;
            variants::ui.page=variants::Browser::Crowd;
            variants::ui.crowd.resize(2);
            variants::ui.selected=1;variants::ui.suggested=0;
            g_people={{"fixture","Alex"}};
            variants::rows(v);v.ver=++ver;
            if(v.rows.back().act!=variants::ConfirmAdult||!su_render(v,w,width,height))return 118;
            variants::ui={};g_people.clear();v=previous;
            printf("PASS search, decimal and nearby confirmation panels at %d pixels\n",height);
        }
        {
            const auto previous=v;
            v.who=3;
            v.tab=1;
            v.tabs={"Character","Choose who to edit"};
            v.tab_changed.resize(2);
            v.base="NPC variants";
            auto& state=variants::ui;
            state.page=variants::Browser::Outfits;
            state.model=21;
            state.kits={{5,true},{99,false},{101,true}};
            v.ver=++ver;
            variants::rows(v);
            if (v.rows.size()!=7 || v.rows[5].act!=variants::Kit || v.rows[5].arg!=1) return 81;
            v.sel=5;
            CcEv queued;
            queued.type=editor_input::Press;
            queued.a=v.sel;
            if (!queued.bind(v) || !queued.matches_row(v) || !su_render(v,w,width,height)) return 82;
            ++state.revision;
            v.rows.clear();
            variants::rows(v);
            if (queued.matches_row(v)) return 83;
            state.page=variants::Browser::Preview;
            state.session=27;
            state.checked=state.equipped=true;
            state.target.model=21;
            state.target.kit=99;
            state.target.frame=state.target.size=1;
            state.target.outfit={{1,3},{2,4},{3,5}};
            g_pe.base_ok=true;
            v.rows.clear();
            v.ver=++ver;
            v.npc="Test NPC";
            v.npc_session=state.session;
            variants::rows(v);
            if (v.rows.back().act!=variants::Export || !su_render(v,w,width,height)) return 84;
            g_pe.base_ok=false;
            state=variants::Browser{};
            v=previous;
            printf("PASS NPC outfit rows, stale click rejection and partial preview at %d pixels\n",height);
        }
        {
            const auto previous=v;
            const auto savedDir=g_dir;
            g_dir=std::filesystem::temp_directory_path()/L"sharing-paint";
            mockDocs=g_dir/L"Documents";
            g_pe.on=g_pe.base_ok=true;
            g_pe.session=21;
            v.tab=1;v.tabs={"Character","Saved characters"};v.tab_changed.resize(2);
            v.who=3;v.npc="NPC";v.npc_session=21;
            v.ver=++ver;
            sharing::rows(v);
            if (v.rows.size()<4 || v.rows[0].act!=sharing::SaveNPC || v.rows[1].act!=A_IX_PASTE) return 97;
            cc_row(v,6,"NPC / Élodie 東京  [ab42ce]",sharing::Person,0);
            v.rows.back().shareable=true;
            v.rows.back().transaction=122;
            v.sel=int(v.rows.size())-1;
            CcEv click{editor_input::Press,v.sel};
            if (!click.bind(v) || !click.matches_row(v) || !su_render(v,w,width,height)) return 98;
            ++v.rows.back().transaction;
            if (click.matches_row(v)) return 99;
            v.rows.back().naming=true;
            v.ver=++ver;
            if(!su_render(v,w,width,height))return 100;
            g_pe={};g_dir=savedDir;v=previous;
            printf("PASS private Save, Import, Share, naming and stale draft click at %d pixels\n",height);
        }
        for (int grid:{0,1}) {
            v.tab=grid ? 3 : 2;
            v.ver=++ver;
            v.rows.clear();
            for (int i=0;i<(grid ? 1101 : 12);++i) {
                CcRow r;
                r.kind=grid ? 6 : 1;
                r.pic=grid ? (i%3 ? 52 : 50) : -1;
                r.gx=i%3;
                r.text=grid ? (i%3==1 ? "Long sleeve patterned overshirt" : "Shirt "+std::to_string(i+1))
                            : "Adjustment "+std::to_string(i+1);
                r.value=grid ? "" : "50";
                r.frac=.5f;
                r.wk=0;
                if(grid) {
                    r.favorite_key=uint64_t(i+1)<<32;
                    r.favorite=(i%2)==0;
                }
                v.rows.push_back(r);
            }
            v.sel=grid ? 550 : 2;
            if (!su_render(v,w,width,height)) return 1;
            if(grid) {
                unsigned stars=0;
                for(const auto& box:g_suh.boxes) if(box.kind==19) {
                    int hit=-1;
                    if(su_hit_box(int((box.x0+box.x1)/2),int((box.y0+box.y1)/2),&hit)!=19 || hit!=box.i) return 21;
                    ++stars;
                }
                if(!stars) return 22;
            }
            const auto area=su_lay();
            if (area.bot<=area.top || cc_row_y(int(v.rows.size()))<=0) return 2;
            if (!grid && su_row_at(area,area.list_x0+4,area.top+1)!=0) return 3;
            if (grid && (su_row_top(v,550)!=su_row_top(v,549) || su_row_hh(v,550)<=0)) return 4;
            auto start=std::chrono::steady_clock::now();
            for (int i=0;i<30;++i) {
                if (!su_render(v,w,width,height)) return 5;
            }
            const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            printf("height %d grid %d mean ms %.4f\n",height,grid,ms/30);
            if (height==1080 && !std::filesystem::exists(grid ? L"grid.png" : L"panel.png") && !su_save_png(grid ? L"grid.png" : L"panel.png")) return 6;
        }
        // Render both states without calling the game or opening any wardrobe.
        {
            auto prior=v;
            auto state=g_cc;
            const auto who=g_cc_who, player=g_who_played;
            g_cc.open=true;
            g_cc.page=P_OUTFITS;
            for(int lead:{1,2}){
                g_cc_who=g_who_played=lead==1?PERSCHAR_LUCIA:PERSCHAR_JASON;
                v.who=lead;v.base=lead==1?"Lucia":"Jason";v.tab=3;v.tabs[3]="Outfits";
                CcEv check{editor_input::Press,3};
                for(bool confirm:{false,true}){
                    if(confirm){
                        gtaward::Book b;
                        b.who=g_cc_who;b.load=g_load_over_gen;b.copy=g_doll.ptr;b.gen=g_wd_gen;
                        b.clothes.resize(6);
                        gtaward::pending={g_now,8,b};
                    }
                    v.rows.clear();v.sel=3;v.ver=++ver;w.scroll=0;
                    cc_row(v,2,lead==1?"OUTFITS - LUCIA":"OUTFITS - JASON");
                    wd_clothes_filter_row(v);
                    gtaward::row(v);
                    cc_row(v,2,"MODMEE PRESETS");
                    cc_row(v,0,"Save what "+v.base+" wears now as a Modmee preset",A_OUTFIT_NEW);
                    if(v.rows.size()!=7 || v.rows[3].act!=(confirm?gtaward::Confirm:gtaward::Check))return 86;
                    if(!confirm && (!check.bind(v)||!check.matches_row(v)))return 87;
                    if(confirm && (check.matches_row(v)||v.rows[3].arg!=8))return 88;
                    if(!su_render(v,w,width,height))return 89;
                    if(lead==1 && height==1080 && !su_save_png(confirm?L"confirm.png":L"wardrobe.png"))return 90;
                }
                gtaward::cancel();
            }
            g_cc=state;g_cc_who=who;g_who_played=player;v=prior;
            puts("PASS GTA wardrobe and confirmation on both leads, stale click blocked");
        }
        // Retain a frequently used card across 2,554 synthetic local loads.
        // Use real Direct2D references and the live cache hit and eviction paths.
        {
            su_thumbs_free();
            auto old=g_su_thumb_dir;
            g_su_thumb_dir=L"unpopulated/";
            for(unsigned n=1;n<=2554;++n) {
                ID2D1Bitmap* bm=nullptr;
                const auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
                if(FAILED(g_su.rt->CreateBitmap(D2D1::SizeU(1,1),nullptr,0,&props,&bm)))return 61;
                g_su_thumbs.emplace(n,SuThumb{bm,++g_su_visit});++g_su_thumbs_have;
                su_trim_local();
                if(!su_thumb(g_su.rt,1,0)||g_su_thumbs_have>96)return 62;
            }
            if(g_su_thumbs.count(2)||!g_su_thumbs.count(2554)||g_su_thumbs.size()!=96)return 63;
            for(unsigned i=0;i<4200;i++)if(su_thumb(g_su.rt,i+3000,1))return 64;
            if(g_su_missing.size()!=4096||g_su_thumbs.size()!=96)return 65;
            su_thumbs_gen(g_su_tgen_seen+1);
            if(!g_su_missing.empty() || g_su_thumbs_have!=96)return 66;
            su_thumbs_free();g_su_thumb_dir=old;
            if(g_su_thumbs_have||!g_su_thumbs.empty())return 67;
            puts("PASS local card cache 2554 loads, 96 retained, hot card kept, 4200 misses, 0 after release");
        }
        // Give real catalogue items synthetic, deliberately shared placements.
        // Verify the clothing-style strip, search terms and routing at every scale.
        {
            auto prior=v;
            v.rows.clear();v.tab=3;v.tabs[3]="Tattoos";v.sel=0;v.ver=++ver;w.scroll=0;
            g_wd_read=std::size(wd::PIECES);g_wd_kits.resize(g_wd_read);
            g_wd_slots_done=true;g_wd_kind_slots.resize(WD_N);
            std::vector<uint16_t> ink;
            constexpr uint32_t slots[]={0x13090c0c,0x13090c0c,0xcdd20c03,0x40520ccd,0x1509eaff,0x17c09418,0x12926679,0x256a3a62};
            for(uint16_t i=0;i<g_wd_read && ink.size()<std::size(slots);++i)if(wd::PIECES[i].cat==38){
                const auto h=wd::PIECES[i].h;
                g_wd_slot[h]=slots[ink.size()];g_wd_kits[i].items={h};ink.push_back(i);
            }
            if(ink.size()!=8)return 51;
            const auto priorPage=g_cc.page;
            g_cc.page=P_WD-2;g_ink_groups={};g_cc.search.clear();
            auto draw=[&]{
                v.rows.clear();
                cc_row(v,3,"",A_SEARCH,0,"Search by design, body area or item ID");
                su_wd_cards(v,38,ink,{},0,nullptr);
                arrange_cards(v.rows,0,1);
            };
            draw();
            if(v.kinds.size()!=8 || v.kind_count.size()!=8 || v.kind!=0 || v.kind_count[0]!=8)return 52;
            auto back=std::find(v.kinds.begin(),v.kinds.end(),"Back");
            if(back==v.kinds.end())return 53;
            const int ix=int(back-v.kinds.begin());
            su_kind_pick(ix);
            draw();
            if(v.kind!=ix || v.kind_count[ix]!=2)return 53;
            for(int j=0;j<int(v.rows.size());++j)if(v.rows[j].act==A_WD_PIECE){v.sel=j;break;}
            if(std::count_if(v.rows.begin(),v.rows.end(),[](auto& r){return r.act==A_WD_PIECE;})!=2)return 54;
            for(auto q:{"upper back","torso front","knee right","left hand","arm right","neck","ankle left"}){
                unsigned found=0;
                for(auto i:ink){
                    const auto h=wd::PIECES[i].h;
                    found+=WdSearch(q).matches(h,su_ink_location(h,i).terms);
                }
                if(found!=(!strcmp(q,"upper back")?2u:1u))return 55;
            }
            if(!su_render(v,w,width,height))return 56;
            if(height==1080 && !su_save_png(L"tattoos.png"))return 57;
            for(int i=0;i<8;++i){
                su_kind_pick(i);draw();
                if(v.kind!=i || std::count_if(v.rows.begin(),v.rows.end(),[](auto& r){return r.act==A_WD_PIECE;})!=v.kind_count[i])return 58;
            }
            g_cc.page=priorPage;g_ink_groups={};
            printf("PASS tattoo browser height %d, 7 areas, placement search and wardrobe strip routing\n",height);
            v=prior;g_wd_slots_done=false;g_wd_read=0;g_wd_kits.clear();g_wd_slot.clear();g_wd_kind_slots.clear();
        }
        // Exercise the same hit routing as the real mouse path, at every DPI.
        v.rows.clear();v.tab=1;v.sel=0;v.ver=++ver;w.scroll=0;
        cc_row(v,7,"Pose\x1f" "Live|Hold|Left|Sway|Right|Nod|Shake|Tilt",A_STUDIO_POSE,0,"00000100");
        v.rows.back().pic=60;
        if(!su_render(v,w,width,height))return 30;
        int mask=0;
        for(auto& b:g_suh.boxes)if(b.kind==21){
            int hit=-1;
            if(su_hit_box(int((b.x0+b.x1)/2),int((b.y0+b.y1)/2),&hit)!=21 || hit!=b.i)return 31;
            mask|=1<<b.i;
        }
        if(mask!=255)return 32;
        if(height==1080 && !su_save_png(L"studio.png"))return 33;
        for(int style:{1,2}){
            v.ver=++ver;v.rows.clear();v.tab=3;v.card_style=style;
            for(int j=0;j<12;++j){
                cc_row(v,6,"Cotton jacket",A_WD_PIECE,j);
                auto& r=v.rows.back();r.pic=j?51:50;r.var="Style "+std::to_string(j+1);r.wk=0;
            }
            arrange_cards(v.rows,0,style);
            if(!su_render(v,w,width,height))return 34;
            bool more=false;
            for(auto& b:g_suh.boxes)if(b.kind==20){
                int hit=-1;
                if(su_hit_box(int((b.x0+b.x1)/2),int((b.y0+b.y1)/2),&hit)!=20 || hit!=b.i)return 35;
                more=true;
            }
            if(more!=(style==1))return 36;
            if(style==2 && (v.rows[1].gx!=1||v.rows[2].pic!=50||su_row_top(v,2)<=su_row_top(v,1)))return 37;
        }
        v.card_style=0;
        puts("PASS preview pose wheel, larger cards and expanded variants");
        if(height==1080){
            v.ver=++ver;v.rows.clear();v.tab=0;v.sel=2;
            cc_row(v,0,"Imported characters",985,0,"Hide list",true);v.rows.back().pic=80;
            cc_row(v,8,"Miku",986,4,"Ready");v.rows.back().pic=81;
            cc_row(v,8,"Trevor",986,6,"Selected",true);v.rows.back().pic=81;
            cc_row(v,8,"Firefighter",986,5,"Played");v.rows.back().pic=81;
            cc_row(v,0,"Play as Trevor",981,6,"Keep inventory");v.rows.back().pic=82;
            cc_row(v,0,"Switch bodies",984,6,"No story inventory");
            if(!su_render(v,w,width,height)||!su_save_png(L"models.png"))return 38;
            auto previous=v;
            g_ccui.view=v;
            imported::panel::begin(L"fixture/none",7,true);
            imported::panel::name="Trevor";
            imported::panel::show("Checking textures...");
            v=g_ccui.view;v.ver=++ver;
            if(!v.inline_load||v.rows.size()!=3||v.rows[2].act!=983||v.tabs!=previous.tabs||
               !su_render(v,w,width,height)||!g_suh.boxes.empty()||!su_save_png(L"viewer-load.png"))return 41;
            imported::panel::report("Nearby outfits changed. Retry this model.");
            v=g_ccui.view;v.ver=++ver;
            if(v.busy||v.rows.size()!=3||v.rows[2].text!="Back to characters"||
               !su_render(v,w,width,height)||!g_suh.boxes.empty()||!su_save_png(L"viewer-retry.png"))return 42;
            imported::panel::hide();
            v=previous;v.ver=++ver;
            namespace studio=imported::studio;
            studio::session=8;imported::model_mesh::regions.mask=0xe06u;
            studio::shape[1]=10;studio::shape[2]=6;studio::shape[4]=-8;
            studio::hint="Live preview   /   Save fit to keep";
            for(int pg=0;pg<studio::PageCount;pg++){
                studio::page=pg;v=CcView{};
                studio::rows(v,"Astronaut + jacket",pg!=studio::BodyPage,1023);
                v.ver=++ver;
                if(v.rows.empty()||!su_render(v,w,width,height))return 39;
                const wchar_t* image=pg==studio::FacePage?L"regional.png":pg==studio::ArmsPage?L"muscle.png":
                    pg==studio::Proportions?L"sides.png":pg==studio::BodyPage?L"model-edit.png":pg==studio::ClothingPage?L"layer-fit.png":nullptr;
                if(image&&!su_save_png(image))return 40;
            }
            namespace closet=imported::outfits;
            size_t candidates=0,listed=0,kinds=0,groups=0;
            for(int page:{3,4})for(int k:WD_PAGES[page].kinds){
                ++kinds;closet::browse(k);groups+=closet::state.catalog.size();
                for(int arg:wd_kind_list(k)){
                    const auto item=wd_arg_item(arg);
                    if(!closet::available({arg,k,item}))continue;
                    ++candidates;
                    const auto& group=closet::state.variants.at(closet::family(item.h));
                    listed+=std::count_if(group.begin(),group.end(),[&](auto x){return x.arg==arg&&x.item==item;});
                }
                for(int offset=0;offset<int(closet::state.catalog.size());offset+=closet::limit){
                    closet::state.offset=offset;
                    CcView check{};closet::rows(check);
                    size_t count=0;
                    for(auto& r:check.rows)if(r.act==closet::Try||r.act==closet::Variants){
                        if(!wd_arg_ok(r.arg)||wd_arg_kind(r.arg)!=k)return 42;
                        count++;
                    }
                    if(count!=std::min(size_t(closet::limit),closet::state.catalog.size()-offset))return 43;
                }
            }
            if(candidates!=listed||listed<1000||kinds!=34||groups>=listed)return 44;
            printf("PASS %zu grouped styles with all color choices preserved\n",groups);
            printf("PASS imported wardrobe %zu catalog choices across %zu categories and all pages\n",listed,kinds);
            closet::browse(4);studio::page=studio::ClothingPage;v=CcView{};
            studio::rows(v,"Astronaut + jacket",true,1023);v.ver=++ver;
            if(!su_render(v,w,width,height)||!su_save_png(L"game-clothes.png"))return 45;
            closet::clear();studio::session=0;studio::shape={};imported::model_mesh::regions={};v=previous;v.ver=++ver;
            puts("PASS F5 imported model normal rows on all pages");
        }
        for(int busy:{1,0}) {
            CcView progress;
            progress.open=true;
            progress.import_id=12;
            progress.base="Imported character";
            progress.busy=busy;
            progress.note=busy?"Loading model and textures...":"Model unavailable this session.";
            progress.keys=busy?"Keep the game in focus  /  3 s":"Open the editor to try again.";
            if(!su_render(progress,w,width,height)||!g_suh.boxes.empty())return 10;
            auto button=modmee::panel::import_button(w.s);
            if(!button.contains(36*w.s,200*w.s)||button.contains(36*w.s,185*w.s))return 11;
            if(busy && height==1080 && !su_save_png(L"import.png"))return 12;
        }
        if (height==1440) su_free();
    }
    if (argc>1 && !strcmp(argv[1],"--soak")) {
        auto& w=g_ccw;
        auto& v=w.v;
        const auto self=GetCurrentProcess();
        const auto handles=GetGuiResources(self,GR_GDIOBJECTS);
        DWORD peak=handles;
        for (int i=0;i<3000;++i) {
            v.sel=(i*37)%int(v.rows.size());
            if (i%100==0) {
                su_free();
                w.H=(i/100)%2 ? 1080 : 720;
                w.W=w.H*16/9;
                w.s=std::clamp(w.H/1080.f,.75f,2.5f);
                v.ver=++ver;
            }
            if (!su_render(v,w,w.W,w.H)) return 7;
            const auto l=su_lay();
            const auto y=l.top+su_row_top(v,v.sel)-su_scroll_now();
            if (y<l.top || y>=l.bot) return 8;
            peak=std::max(peak,GetGuiResources(self,GR_GDIOBJECTS));
        }
        const auto finalCount=GetGuiResources(self,GR_GDIOBJECTS);
        printf("GDI objects start %lu peak %lu final %lu\n",handles,peak,finalCount);
        if (finalCount>handles+2 || peak>handles+4) return 9;
        puts("PASS 3000 scrolled frames with 30 renderer resets");
    }
    su_free();
    if (SUCCEEDED(co)) CoUninitialize();
    puts("PASS 8 import panels and button bounds");
    puts("PASS 248 offscreen paints, resize and recreate");
}

#include "furrvi_windows.inc"
// Same script events, view, renderer, WIC and worker, but the panel executable
// reads synthetic pages only. No external actions, clipboard or game.
static int fits_test(){
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    struct Stop { ~Stop(){gf::close();gtafits::shutdown();su_free();CoUninitialize();} } stop;
    g_dir=std::filesystem::temp_directory_path()/L"fits-panel";
    std::filesystem::create_directories(g_dir);
    g_cc.open=true;g_cc.page=P_WD-3;g_cc_who=g_who_played=PERSCHAR_JASON;
    g_cfg.enabled=false;g_cfg.f5_session_yield=false;g_not_offered_read=true;
    g_wd_slots_done=true;g_wd_read=std::size(wd::PIECES);g_wd_kits.resize(g_wd_read);
    for(size_t i=0;i<g_wd_read;++i){
        auto& p=wd::PIECES[i];
        g_wd_kits[i].items={p.h};g_wd_slot[p.h]=p.cat+1;
    }
    auto& w=g_ccw;w=CcWin{};w.W=1920;w.H=1080;w.s=1;g_su_still=true;
    auto& v=w.v;
    unsigned ver=1;
    auto build=[&]{v={};cc_build(v);v.ver=++ver;};
    auto draw=[&](const wchar_t* path){
        build();return su_render(v,w,w.W,w.H)&&su_save_png(path);
    };
    auto find=[&](int act,int arg=-1){
        for(int i=0;i<int(v.rows.size());++i)if(v.rows[i].act==act&&(arg<0||v.rows[i].arg==arg))return i;
        return -1;
    };
    auto click=[&](int act,int arg=-1,int chip=-1){
        build();int i=find(act,arg);if(i<0)return false;
        CcEv e{editor_input::Press,i};if(!e.bind(v)||!e.matches_row(v))return false;
        auto row=v.rows[i];g_cc.sel=i;cc_press(row,chip);return true;
    };
    auto wait=[&](){
        for(int i=0;i<500;++i){build();if(!gf::ui.loading)return gf::ui.error.empty();Sleep(4);}
        return false;
    };
#define CHECK_FITS(x) do{if(!(x)){printf("FAIL line %d %s note=%s error=%s lead=%d count=%d\n",__LINE__,#x,g_cc_note.c_str(),gf::ui.error.c_str(),gf::lead(),gf::count());return 201;}}while(0)
    puts("F5 build");
    build();CHECK_FITS(find(mgs::ui::Open)>=0&&find(gf::Open)>=0);
    CHECK_FITS(click(gf::Open)&&wait()&&gf::ui.cards.size()==36);
    CHECK_FITS(cc_has_search(v));
    auto beforeSearch=v.rows[find(gf::Select,0)];
    g_cc.search="blue";build();
    CHECK_FITS(gf::ui.hits.size()==7&&find(gf::Select,7)>=0&&find(gf::Select,0)<0);
    cc_press(beforeSearch,-1);CHECK_FITS(gf::ui.detail.empty());
    for(int i=0;i<500&&!gf::ui.cards[8].photo;++i){Sleep(5);build();}
    g_cc.sel=find(gf::Select,7);
    CHECK_FITS(gf::ui.cards[8].photo&&draw(L"search.png"));
    CHECK_FITS(click(gf::Page,1)&&click(gf::Select,15)&&wait()&&!cc_has_search(v));
    CHECK_FITS(click(gf::Back));build();
    CHECK_FITS(gf::ui.page==1&&g_cc.search=="blue"&&find(gf::Select,15)>=0);
    g_cc.search="nothing";build();
    CHECK_FITS(gf::ui.page==0&&gf::ui.hits.empty()&&find(gf::Page)<0&&find(gf::Select)<0);
    g_cc.search.clear();build();CHECK_FITS(gf::ui.hits.size()==36);
    g_cc.search="street";build();
    CHECK_FITS(click(gf::Refresh)&&wait()&&g_cc.search.empty());
    g_cc.search="blues";build();
    CHECK_FITS(click(gf::Filter,0,1)&&wait()&&gf::ui.cards.size()==48);
    CHECK_FITS(g_cc.search.empty());
    g_cc.search="WeAr 47";build();CHECK_FITS(find(gf::Select,47)>=0);
    puts("PASS cross-page search, clear, no matches, stale press, review focus, Back, refresh and filter reset");
    CHECK_FITS(click(gf::Filter,0,2)&&wait()&&gf::ui.cards.size()==48);
    CHECK_FITS(click(gf::Filter,0,0)&&wait()&&gf::ui.cards.size()==36);
    CHECK_FITS(click(gf::Page,1)&&click(gf::Page,2));
    for(int i=0;i<500;++i){build();if(gf::ui.cards[15].photo&&gf::ui.cards[14].photo&&gf::ui.cards[12].photo)break;Sleep(5);}
    CHECK_FITS(gf::ui.cards[12].photo&&gf::ui.cards[14].photo&&gf::ui.cards[15].photo);
    g_cc.sel=find(gf::Select,15);
    CHECK_FITS(draw(L"gallery.png")&&w.scroll>0);
    auto original=g_wear.kinds;int scroll=w.scroll,sel=v.sel;
    CHECK_FITS(click(gf::Select,15)&&wait()&&gf::ui.outfit.id=="3015"&&gf::count()==7);
    CHECK_FITS(gf::ui.picks.at(4).adapted && wd_arg_item(gf::ui.picks.at(4).arg).h==0x1cd3f55fu);
    CHECK_FITS(gf::resolve({"Unknown",0},1,1).arg<0);
    CHECK_FITS(gf::resolve({"Wrong label",0x8bf724a7u},1,1).arg<0);
    CHECK_FITS(draw(L"jason.png")&&g_wear.kinds==original&&g_cc_undo.empty());
    auto stale=v.rows[find(gf::Try)];
    CHECK_FITS(click(gf::Toggle,1));cc_press(stale,-1);CHECK_FITS(g_wear.kinds==original&&gf::count()==6);
    CHECK_FITS(click(gf::Toggle,1));
    auto old=g_wd_slot[0x8bf724a7u];g_wd_slot[0x8bf724a7u]=12;
    CHECK_FITS(click(gf::Try)&&g_wear.kinds==original&&g_cc_undo.empty());
    g_wd_slot[0x8bf724a7u]=old;gf::match();
    CHECK_FITS(click(gf::Try)&&g_cc_undo.size()==1&&g_wear.kinds.size()==7);
    auto jason=g_wear.kinds;
    cc_undo(false);CHECK_FITS(g_wear.kinds==original);
    cc_undo(true);CHECK_FITS(g_wear.kinds==jason);
    cc_undo(false);CHECK_FITS(g_wear.kinds==original);
    CHECK_FITS(click(gf::Back)&&draw(L"returned.png")&&gf::ui.page==2&&w.scroll==scroll&&v.sel==sel);
    printf("PASS gallery, filters, JPEG/PNG/WebP, Jason 7, stale events, same-slot rejection, undo redo, scroll %d\n",scroll);
    CHECK_FITS(click(gf::Page,3)&&click(gf::Select,19)&&wait());
    CHECK_FITS(!gf::compatible()&&find(gf::Try)<0&&draw(L"wrong-lead.png"));
    g_cc_who=g_who_played=PERSCHAR_LUCIA;
    CHECK_FITS(draw(L"lucia.png")&&gf::ui.outfit.id=="3019"&&gf::count()==4);
    CHECK_FITS(gf::ui.picks[6].chosen && gf::ui.picks[1].conflict && gf::ui.picks[3].conflict);
    CHECK_FITS(click(gf::Toggle,1)&&click(gf::Toggle,2)&&!gf::ui.picks[1].chosen&&click(gf::Toggle,3)&&gf::count()==6);
    CHECK_FITS(g_wear.kinds==original && g_cc_undo.empty());
    build();g_cc.sel=find(gf::Try);
    CHECK_FITS(draw(L"selection.png")&&click(gf::Try)&&g_wear.kinds.size()==6&&g_cc_undo.size()==1);
    CHECK_FITS(g_wear.kinds.at(31).front().h==0x990817b3);
    CHECK_FITS(g_wear.kinds.at(12).front().h==0x3421f55b&&g_wear.kinds.at(15).front().h==0x536c21f7);
    cc_undo(false);CHECK_FITS(g_wear.kinds==original);
    // Captured single-piece slots for the women's cuts. A couple outfit
    // starts unchecked, so exercise both manual selection orders too.
    constexpr uint32_t bra=0x154503dcu, jersey=0x45d40b48u;
    g_wd_slot[bra]=0xa997270cu;
    g_wd_slot[jersey]=0xb7174333u;
    auto& outfit=gf::ui.outfit;
    outfit.title="Jersey and sports bra";
    outfit.tags={{"Square Scoop Sports Bra (Ivory)",bra},{"Velasco 2 Jersey (White & Navy)",jersey}};
    for(bool layered:{false,true})for(bool reverse:{false,true}){
        g_stack_clothes=layered;
        if(reverse)std::swap(outfit.tags[0],outfit.tags[1]);
        outfit.lead=2;
        gf::match();
        CHECK_FITS(gf::count()==2&&!gf::ui.picks[0].conflict&&!gf::ui.picks[1].conflict);
        outfit.lead=3;
        gf::match();
        CHECK_FITS(gf::count()==2&&click(gf::Toggle,0)&&click(gf::Toggle,1)&&!gf::count());
        CHECK_FITS(click(gf::Toggle,0)&&click(gf::Toggle,1)&&gf::count()==2);
        CHECK_FITS(click(gf::Toggle,0)&&gf::count()==1&&gf::ui.picks[1].chosen&&click(gf::Toggle,0));
        build();g_cc.sel=find(gf::Try);
        CHECK_FITS(draw(L"stack.png")&&click(gf::Try)&&g_cc_undo.size()==1);
        CHECK_FITS(g_wear.kinds.at(6).front().h==bra&&g_wear.kinds.at(1).front().h==jersey);
        auto merged=wd_merge({},g_wear,false);
        CHECK_FITS(contains(merged,bra)&&contains(merged,jersey));
        cc_undo(false);CHECK_FITS(g_wear.kinds==original);
        if(reverse)std::swap(outfit.tags[0],outfit.tags[1]);
    }
    g_stack_clothes=false;
    g_wd_slot[jersey]=g_wd_slot[bra];
    gf::match();
    CHECK_FITS(gf::ui.picks[0].conflict&&gf::ui.picks[1].conflict);
    CHECK_FITS(click(gf::Toggle,0)&&click(gf::Toggle,1)&&gf::count()==1);
    puts("PASS bra and jersey in both orders, Classic and Layered, couples, merge, undo and shared slot rejection");
    {   // GTAFits 2051631856, the owner's look: a couple page that lists both
        // characters' pieces alphabetically. Real single-piece slots from the
        // game catalog. Lucia gets her five pieces, Jason his four, and
        // everything selected is worn together. Beachy Waves is cut for
        // Lucia's head rig (hairfit), so Lucia chooses between the two
        // hairstyles and Jason has the faux hawk only. It fits either head,
        // so on a couple page without item data it waits to be picked.
        // With the page's real Character tags (1 Jason, 2 Lucia, 3 both)
        // each character's hairstyle is selected too: both looks complete
        // without a click, and Lucia can still pick the faux hawk.
        struct Row {const char* label;uint32_t h,slot;};
        static const Row look[]={
            {"Beachy Waves",0x935c3e48u,0},
            {"Cushioned High Tops (White Mono)",0x1ac4682cu,0xd7c6baddu},
            {"Eris Rise Low (Navy, White & Gray)",0xb2ad6316u,0xd7c6baddu},
            {"Front Swept Textured Faux Hawk",0xdbf7cd16u,0},
            {"Heavy Cuban Link Bracelet (Silver)",0x2e3412ddu,0xe42fa6f7u},
            {"Paperclip Chain Necklace (Gold)",0x0767b679u,0x284f1925u},
            {"Pleated Mini Skirt (Midnight Blue Pinstripe)",0xb4ced8edu,0xa0e3ab7fu},
            {"Rimless Metal Shades (Gold & Clear)",0xcee6f64du,0xaa762282u},
            {"Slim Fit Chino Shorts (Navy Linen)",0x8243f047u,0x917311a8u},
            {"Square Scoop Sports Bra (Ivory)",0x154503dcu,0xa997270cu},
            {"Velasco 2 Jersey (White & Navy)",0x45d40b48u,0xb7174333u}};
        outfit.title="Owner look 2051631856";outfit.lead=3;outfit.tags.clear();
        for(auto& r:look){outfit.tags.push_back({r.label,r.h});if(r.slot)g_wd_slot[r.h]=r.slot;}
        static const int characters[]={2,2,1,1,3,2,2,1,1,2,3};
        static_assert(std::size(characters)==std::size(look));
        struct Who {uint32_t who;std::vector<int> own;int hair;bool both;};
        for(bool tagged:{false,true})
        for(const auto& [who,own,hair,both]:{Who{PERSCHAR_LUCIA,{1,5,6,9,10},0,true},Who{PERSCHAR_JASON,{2,4,7,8},3,false}})
        for(bool layered:{false,true}){
            for(size_t i=0;i<std::size(look);++i)outfit.tags[i].who=tagged?characters[i]:0;
            g_cc_who=g_who_played=who;g_stack_clothes=layered;
            gf::match();
            CHECK_FITS(gf::count()==int(own.size())+tagged);
            for(int i:own)CHECK_FITS(gf::ui.picks[i].chosen);
            CHECK_FITS(gf::ui.picks[hair].chosen==tagged);
            if(both)CHECK_FITS(gf::ui.picks[0].conflict&&gf::ui.picks[3].conflict&&!gf::ui.picks[3].chosen);
            else CHECK_FITS(gf::ui.picks[0].arg<0&&gf::ui.picks[0].reason=="Other character"&&
                            gf::ui.picks[3].arg>=0&&!gf::ui.picks[3].conflict);
            if(tagged&&both){   // the partner's hairstyle is labelled and still one click away
                build();const int row=find(gf::Toggle,3);
                CHECK_FITS(row>=0&&v.rows[row].value.find("tagged for Jason")!=std::string::npos);
                CHECK_FITS(click(gf::Toggle,3)&&gf::ui.picks[3].chosen&&!gf::ui.picks[0].chosen&&gf::count()==int(own.size())+1);
                CHECK_FITS(click(gf::Toggle,0)&&gf::ui.picks[0].chosen&&!gf::ui.picks[3].chosen);
            }
            if(!tagged)CHECK_FITS(click(gf::Toggle,hair));
            CHECK_FITS(gf::count()==int(own.size())+1);
            build();g_cc.sel=find(gf::Try);
            CHECK_FITS(click(gf::Try)&&g_cc_undo.size()==1);
            const auto merged=wd_merge({},g_wear,false);
            for(int i:own)CHECK_FITS(contains(merged,look[i].h));
            CHECK_FITS(g_wear.kinds.at(31).front().h==look[hair].h);
            cc_undo(false);CHECK_FITS(g_wear.kinds==original);
        }
        g_cc_who=g_who_played=PERSCHAR_LUCIA;g_stack_clothes=false;
        for(auto& t:outfit.tags)t.who=0;
        puts("PASS GTAFits 2051631856: Lucia 5 + one of two hairstyles, Jason 4 + his hairstyle, Classic and Layered, worn together, undo");
        puts("PASS GTAFits 2051631856 with the page's Character tags: both looks complete without a click, the partner's hairstyle labelled and choosable");
    }
    gf::request("1");gtafits::cancel();CHECK_FITS(draw(L"loading.png"));
    gf::request("1");CHECK_FITS(!wait()&&!gf::ui.loading&&draw(L"offline.png")&&find(gf::Try)<0);
    CHECK_FITS(click(gf::Back)&&click(gf::Close)&&!gf::ui.open&&g_wear.kinds==original);
    puts("PASS wrong lead, Lucia 4+2, independent alternatives, hair, undo, loading, network error, Back");
    return furrvi_test();
#undef CHECK_FITS
}

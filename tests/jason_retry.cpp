// The selected adult has a shared non-anatomy slot. A stranger using the same
// model has a different head, torso, legs, garment variant and body controls.
const List A{donor[0],donor[1],donor[2],{0x9a20772d,base}};
const List B{{0xc98dae8b,base},{0x8c352341,base},{0x6326fdcb,base}};
const Shape sliders{{1,.25f}};
List original;
int passed,total;
void check(const char* name,bool ok){
    ++total; passed+=ok;
    if(!ok) printf("  st=%d applies=%d writes=%d reads=%d scans=%d owner=%d pinned=%d wear=%d msg=%s\n",g_ol.st,applies,writes,reads,scans,int(g_ol.own==original),int(g_ol.items==A),int(selected(inspect(worn),worn,A,true,J)),g_cc_note.c_str());
    printf("%s %s\n",ok?"PASS":"FAIL",name);
}
void run(int count=16,bool repair=false){
    while(count--){g_now+=.25;ol_tick();orig_tick_one(orig_due_of(J));if(repair)story_repair_tick();}
}
bool pinned(){
    return g_ol.items==A && g_ol.dofs==sliders && person_cloth(123)==clothes;
}
bool wearing(const List& l){return selected(inspect(worn),worn,l,true,J);}
void init(){
    orig_cancel(J);g_now+=100; ++g_load_over_gen;
    g_who_played=g_cc_who=g_ol.who=J;model=CC_DOLL_JASON;
    g_cc.open=g_subj.on=false;g_subj.real_who=g_subj.who=J;
    g_ol_back_real=g_ol_backing_real=g_ol_kick=g_ol_kick_real=g_ol_kick_force=false;
    g_ol_real_model=0;g_ol_real_own.clear();g_ol_picked_in_subj=g_ol_own_asked=false;
    g_story_fix={};g_gt_game.clear();g_story_loop={};g_story_manual=0;
    g_wd_kind_slots={1};reject=decline=waiting=refused=corrupt=lost=false;
    g_people={{"catalog","selected"}};
    ol_reset(J);g_ol_base_own=orig_appearance(J);
    original=g_ol_base_own;
    for(auto& i:original)if(i.h==0x90355d25)i.v=0x6fa34840;
    worn=original;worn.push_back(clothes[1]);
    record={123,1,1,A,sliders,true};
    record.items.insert(record.items.end(),clothes.begin(),clothes.end());
    cc_pick_person(0);run();
    if(!everything) assert(ol_on() && wearing(A) && g_ol.items==A);
    (void)person_cloth(123);
    nearby=B;nearby.push_back({clothes[1].h,99});
    record={123,1,1,nearby,{{1,.8f}},true};
    scans=reads=applies=writes=asks=0;
}
void native(){
    worn=original;worn.push_back(clothes[1]);++g_story_dresses;
}
void retry_pending(){
    native();run(1);waiting=true;run(2);
}
int main(){
    // A contains one exact shared accessory. The donor's meshes must survive
    // in the source for future settings changes, never on the actor when off.
    for(bool meshes:{true,false}) for(bool game:{false,true}){
        everything=staging=true; layers=game; g_cfg.body_meshes=meshes;
        init();
        auto confirmed=[&]{
            return ol_on() && pinned() && selected(inspect(worn),worn,A,meshes,J) &&
                body_preset::complete(worn) && story_ok(J,worn) && contains(worn,clothes[1].h) &&
                (contains(worn,clothes[0].h)==!game);
        };
        printf("Everything meshes=%d layers=%d head=%x torso=%x legs=%x\n",
            meshes,game,inspect(worn).h.h,inspect(worn).u.h,inspect(worn).l.h);
        check("full pick selected, exact pair and clothes",confirmed());
        staging=false;
        if(!confirmed()) continue;
        const auto saved=bytes(ol_file(J));
        native();run(48,true);
        check("redress retry keeps exact parts and controls",confirmed() && !scans);
        ++g_load_over_gen;ol_load(J);native();run(52,true);
        check("saved choice reloads without borrowing a stranger",confirmed() && !scans);
        const auto before=worn;
        g_who_played=g_cc_who=L;model=g_lucia_model;worn.clear();
        for(auto p:lucia)worn.push_back({p.h,p.variant});
        const auto other=worn;run(20);
        check("switch leaves Lucia untouched",worn==other && g_ol.who==L);
        g_who_played=g_cc_who=J;model=CC_DOLL_JASON;worn=before;run(36);
        check("switch back keeps selection",confirmed() && bytes(ol_file(J))==saved);
        List mixed=before; mixed.insert(mixed.begin(),{0x492eee75,base});
        check("hidden foreign torso rejected",!story_ok(J,mixed));
        auto wrong=before;
        for(auto& i:wrong)if(place(i.h)==lower)i.v++;
        check("wrong leg variant rejected",!story_ok(J,wrong));
        auto differentHead=before;
        for(auto& i:differentHead)if(place(i.h)==head)i=B.front();
        check("second catalog head is not proof of the saved look",
              in(zt::HEADS,B.front().h) && !in(zt::CHILD_ITEMS,B.front().h) &&
              body_preset::complete(differentHead) && !story_ok(J,differentHead));
        if (!meshes) {
            check("foreign torso never repaired into a request",ol_want(mixed).empty());
            g_who_played=L;
            check("no Jason composition after handoff",ol_want(before).empty());
            g_who_played=J;
            g_ol.own.clear();
            check("missing native proof refuses composition",ol_want(before).empty());
            g_ol.own=original;
            g_ol.items={A.front(),A.back()}; // old saved source with no donor pair
            auto legacy=ol_want(before);
            check("old filtered source uses verified return kit",
                  body_preset::complete(legacy) && selected(inspect(legacy),legacy,A,false,J));
            g_ol.items=A;
            g_cfg.body_meshes=true;
            ol_load(J);native();run(52,true);
            check("reenabling meshes after reload uses original donor",pinned() && wearing(A) && !scans);
        }
    }
    everything=staging=false;layers=g_cfg.body_meshes=true;
    init();
    {
        const auto file=ol_file(J);
        const auto committed=bytes(file);
        const auto revision=g_ol_file_generation;
        deny_replace=true;
        g_ol.label="unsaved";
        ol_save();
        deny_replace=false;
        check("failed replacement preserves both saved source and revision",
              bytes(file)==committed && revision==g_ol_file_generation);
        const auto end=committed.rfind("own ");
        assert(end!=std::string::npos);
        std::ofstream(file,std::ios::binary)<<committed.substr(0,end);
        ol_load(J);
        check("interrupted restore must not publish a partial look",!ol_on());
        init();
    }
    g_now+=42;native();run(50,true);
    check("delayed native redress preserves exact source",ol_on() && pinned() && wearing(A) && !reads && !scans);
    init();
    record.sure=false;native();run(50,true);
    check("stream-out with another instance present",ol_on() && wearing(A) && pinned() && !scans);
    init();
    nearby.clear();record.sure=false;native();run(50,true);
    check("stream-out with no replacement available",ol_on() && wearing(A) && pinned() && !scans);
    init();
    assert(ol_marks_again(1));run(24);
    check("mark refresh cannot reread stranger",pinned() && wearing(A) && !scans);
    init();worn=original;std::erase_if(worn,[](Item i){return essential(place(i.h));});
    worn.push_back(clothes[1]);gt_note_game(J,worn,true);++g_story_dresses;
    for(int i=0;i<25;++i){g_now+=.25;story_repair_tick();}bool repaired=own(J,inspect(worn)) && writes==1;
    run(44,true);
    check("real damage repaired and selected body reapplied",repaired && wearing(A) && pinned());
    init();retry_pending();editor_open();
    check("F5 during a retry reports selection",cc_look_now()==0);
    g_subj.on=true;waiting=false;cc_pick_person(0);run();
    bool preview=wearing(A) && pinned() && ol_on();
    editor_close();native();run(32,true);
    check("F5 reselect and close",preview && wearing(A) && pinned() && ol_on());
    init();retry_pending();editor_open();g_subj.on=true;waiting=false;
    clear_original();run();editor_close();worn=A;worn.push_back(clothes[1]);run(80,true);
    const auto expected=inspect(original);
    check("F5 clear during retry restores original face and current clothing",
          g_ol.st==OlState::Off && own(J,inspect(worn)) && inspect(worn).f==expected.f &&
          gt_same_clothes(worn,{clothes[1]}) && !std::filesystem::exists(ol_file(J)));
    int before=writes;run(240,true);
    check("clear cannot trigger stale replay",g_ol.st==OlState::Off && before==writes && !g_ol_kick_force);
    init();reject=true;native();run(1000);
    check("rejected replay stops and preserves choice",applies>0 && applies<=6 && ol_on() && pinned() && !wearing(A));
    reject=false;cc_pick_person(0);run();
    check("explicit retry after failures",wearing(A) && pinned());
    init();decline=true;cc_pick_person(0);run();decline=false;
    check("request refusal cannot reach apply",!applies && ol_on() && pinned());
    init();ol_ask(2,123,"other choice");run();
    check("intentional second selection",ol_on() && wearing(B) && g_ol.items==B && g_ol.own==original);
    init();reject=true;ol_ask(2,123,"other choice");run();reject=false;
    check("failed new selection rolls back",ol_on() && wearing(A) && pinned() && g_ol.own==original);
    init();reject=true;cc_pick_person(-1);run();
    check("failed direct restore keeps selection",ol_on() && pinned() && wearing(A) && std::filesystem::exists(ol_file(J)));
    reject=false;cc_pick_person(-1);run();
    check("restore retry uses original",!ol_on() && own(J,inspect(worn)) && inspect(worn).f==expected.f);
    init();editor_open();g_subj.on=true;cc_pick_person(-1);run();editor_close();
    worn=A;worn.push_back(clothes[1]);reject=true;run();
    check("failed player restore after preview stays recoverable",ol_on() && pinned() && wearing(A) && std::filesystem::exists(ol_file(J)));
    reject=false;cc_pick_person(-1);run();
    check("retry failed player restore",g_ol.st==OlState::Off && own(J,inspect(worn)) && inspect(worn).f==expected.f);
    init();g_wd_kind_slots.clear();cc_pick_person(-1);run(200);
    check("unbuildable restore releases menu",ol_on() && pinned() && !writes);
    init();lost=true;cc_pick_person(-1);run(24);
    check("accepted but ineffective restore keeps recovery",ol_on() && pinned() && wearing(A) && std::filesystem::exists(ol_file(J)));
    lost=false;cc_pick_person(-1);run();
    check("readback failure can be retried",g_ol.st==OlState::Off && inspect(worn).f==expected.f);
    init();cc_pick_person(0);
    for(int i=0;i<10 && g_ol.st!=OlState::Apply;++i) run(1);
    requested=original;run(1);
    check("loaded native replacement declined",ol_on() && pinned() && wearing(A) && !applies);
    init();cc_pick_person(0);
    for(int i=0;i<10 && g_ol.st!=OlState::Apply;++i) run(1);
    ++g_load_over_gen;run(1);
    check("old collection discarded on load",!applies && g_ol.st!=OlState::Apply);
    init();native();lost=true;run(1000);
    check("accepted but ineffective apply stays bounded",applies>0 && applies<=6 && pinned() && !wearing(A));
    lost=false;cc_pick_person(0);run();
    check("ineffective apply can be retried",wearing(A) && pinned());
    init();waiting=true;cc_pick_person(-1);run(150);waiting=false;
    check("restore timeout releases menu",ol_on() && wearing(A) && pinned());
    init();refused=true;cc_pick_person(-1);run();refused=false;
    check("refused restore never applies partial body",ol_on() && !writes && wearing(A) && pinned());
    init();g_wear_ok=false;ol_ask(2,123,"another");run();g_wear_ok=true;
    check("known selection does not scan on unavailable model request",ol_on() && wearing(B) && !scans);
    init();lost=true;ol_ask(2,123,"new look");run(16);lost=false;run(80);
    check("stale readback of previous NPC is not learned",wearing(B) && g_ol.items==B && applies>=2 && applies<=7);
    init();g_ol.own.insert(g_ol.own.begin(),donor.front());cc_pick_person(-1);run();
    check("hidden donor in old return list uses native fallback",own(J,inspect(worn)) && !contains(worn,donor.front().h));
    init();retry_pending();g_ol_kick_force=g_ol_kick_real=true;
    g_who_played=g_cc_who=L;model=g_lucia_model;waiting=false;
    g_cfg.enabled=true;g_src_items=donor;worn=donor;++g_story_dresses;run(32,true);
    check("switch cancels Jason work, Lucia remains selected",!writes && worn==donor && cc_look_now()!=-1 &&
          !g_ol_kick_force && !g_ol_kick_real && g_ol.who==L);
    g_cfg.enabled=false;g_who_played=g_cc_who=J;model=CC_DOLL_JASON;worn=A;worn.push_back(clothes[1]);run(40,true);
    check("switch back loads pinned selection without queued work",ol_on() && pinned() && !writes);
    // The old editor could leave a verified NPC head and shared accessory
    // over Jason's exact native torso and legs. Replace only that known mix.
    auto partial=[] {
        worn=A;
        worn[1]=Item{0xb9bab173,base}; worn[2]=Item{0x25789079,base};
        worn.push_back(clothes[1]);
    };
    init(); editor_open(); g_subj.on=true; partial();
    ol_ask(2,123,"next look");run();
    check("Basketball Casual partial body can switch to Sport",wearing(B) && ol_on() && g_ol.items==B);
    init(); partial(); run(64);
    check("startup repairs stale native pair under selected head",wearing(A) && pinned());
    init(); partial(); worn.front()=B.front(); ol_ask(2,123,"unrelated head");run();
    check("wrong head cannot authorize replacement",!applies && pinned());
    init(); partial(); worn.push_back({0x144e6ee3,base}); ol_ask(2,123,"foreign body");run();
    check("foreign anatomy still blocked",!applies && pinned());
    init(); partial(); worn[3].v++; ol_ask(2,123,"wrong variant");run();
    check("shared variant must still match",!applies && pinned());
    init(); const auto prior=bytes(ol_file(J));
    editor_open();g_subj.on=true;ol_ask(2,123,"preview");run();
    check("preview does not overwrite played file",wearing(B) && bytes(ol_file(J))==prior);
    editor_close();worn=A;reject=true;run(12);
    check("failed close preserves last confirmed save",bytes(ol_file(J))==prior);
    ol_load(J);check("reload restores last confirmed source",pinned());
    init();lost=true;ol_ask(2,123,"ignored");run(48);
    check("accepted without readback cannot replace saved look",bytes(ol_file(J))==prior && pinned() && !ol_busy());
    init();lost=true;ol_ask(2,123,"slow");
    for(int i=0;i<12 && !applies;++i) run(1);
    check("native acceptance alone leaves file intact",applies==1 && bytes(ol_file(J))==prior);
    worn=requested;lost=false;run(8);
    check("confirmed second look persists",wearing(B) && ol_on() && bytes(ol_file(J))!=prior);
    init();editor_open();g_subj.on=true;
    check("ready to select Basketball Casual",!ol_pick_blocked());
    ol_ask(2,123,"Casual");run(1);
    check("double click cannot replace loading target",ol_pick_blocked());
    run(12);
    check("Sport available after Casual settles",!ol_pick_blocked() && wearing(B));
    init();retry_pending();
    check("automatic repair yields to editor",!ol_pick_blocked());
    init();lost=true;ol_ask(2,123,"late");
    for(int i=0;i<12 && !applies;++i) run(1);
    ++g_load_over_gen;lost=false;run(24);
    check("old acceptance cannot be committed after a load",applies==1 && pinned() && bytes(ol_file(J))==prior);
    init();ol_ask(2,123,"edited while loading");
    for(int i=0;i<12 && g_ol.st!=OlState::Apply;++i) run(1);
    ++g_wd_gen;
    run(1);
    check("wardrobe edit invalidates the old collection",!applies && g_ol.st==OlState::Hold);
    run(12);
    check("rebuilt collection confirms once after an edit",applies==1 && ol_on());
    init();ol_ask(2,123,"short read");
    for(int i=0;i<12 && g_ol.st!=OlState::Apply;++i) run(1);
    truncated=true;run(1);truncated=false;
    check("partial API read cannot authorize application",!applies && pinned());
    // A matching head and torso are insufficient proof of a whole look.
    // These pieces use known 1.0.2.1 places, with synthetic variants.
    for (const auto part : List{{0x90355d25,base},{0x6324c736,base},
                               {0xca00e972,base},{0x8595c4c1,base}}) {
        init(); record.items.push_back(part); ol_ask(2,123,"variant");
        for(int i=0;i<12 && g_ol.st!=OlState::Apply;++i) run(1);
        auto it=std::find(requested.begin(),requested.end(),part);
        assert(it!=requested.end()); ++it->v; run(1);
        check("wrong detail in built collection cannot apply",!applies && pinned());
        init(); lost=true; record.items.push_back(part); ol_ask(2,123,"late");
        for(int i=0;i<12 && !applies;++i) run(1);
        const auto complete=requested;
        worn=complete; assert(std::erase(worn,part)==1); run(2);
        check("missing detail cannot confirm or save",ol_busy() && bytes(ol_file(J))==prior);
        worn=complete; std::reverse(worn.begin(),worn.end()); run(3);
        check("complete reordered readback commits once",ol_on() && applies==1 && bytes(ol_file(J))!=prior);
    }
    printf("%d/%d passed\n",passed,total);
    return passed!=total;
}

// Each mode runs in a fresh process with a separate temporary profile.
// No clipboard API is called. The shell still decodes the actual DROPFILES.
static int sharing_test(const std::string& mode)
{
    namespace fs=std::filesystem;
    using namespace sharing;
    const auto root=fs::temp_directory_path()/L"sharing";
    const auto docs=root/L"OneDrive - 测试"/L"Документы";
    g_dir=root/(mode=="restart"?"write":mode);
    fs::create_directories(g_dir);
    g_cc.open=true;
    g_cc.page=P_SAVED;
    g_cc_who=g_who_played=PERSCHAR_LUCIA;
    g_cfg.enabled=false;
    g_wd_slots_done=true;
    g_people.emplace_back("fixture","Fixture");
    g_not_offered_read=true;
    mockDocs=docs;
    const std::string name="Élodie 東京";
#define VERIFY_SHARE(x) do { if (!(x)) {printf("FAIL %d %s [%s]\n",__LINE__,#x,g_cc_note.c_str());return 78;} } while(0)
    if (mode=="write") {
        PWSTR resolved=nullptr;
        HRESULT hr=SHGetKnownFolderPath(FOLDERID_Documents,KF_FLAG_DONT_VERIFY,nullptr,&resolved);
        bool ok=SUCCEEDED(hr) && resolved && fs::path(resolved).is_absolute();
        CoTaskMemFree(resolved);
        printf("Windows Documents path resolved (no I/O there): %d, HRESULT %08lx\n",ok,hr);
        VERIFY_SHARE(ix_dir()==docs/L"Modmee"/L"Characters");
        for (auto lead:{PERSCHAR_LUCIA,PERSCHAR_JASON}) {
            g_cc_who=g_who_played=lead;
            g_cc_skin=lead==PERSCHAR_JASON?23:17;
            g_cc_size=1.08f;
            g_cc_over[42]=.35f;
            g_cc_zone[0]=8;g_cc_zone[1]=-2;g_cc_zone[2]=5;
            g_finish.v[0]=105;
            g_cpy_from.part[1].name="Adult";g_cpy_from.part[1].model=21;
            cc_slot_new();
            VERIFY_SHARE(g_slot_edit.n==1 && ix_rename(1,name));
            g_slot_edit={};
            ix_share(1);
            VERIFY_SHARE(mockClip && fs::exists(g_ix_last) && g_ix_last.parent_path()==ix_dir());
            VERIFY_SHARE(DragQueryFileW((HDROP)mockClip,0xffffffff,nullptr,0)==1);
            VERIFY_SHARE(writeNew(root/(target(lead)+".path"),ix_u8(g_ix_last.wstring())));
        }
        VERIFY_SHARE(fs::exists(ix_dir()/ix_w(name+".txt")) && fs::exists(ix_dir()/ix_w(name+" (2).txt")));
        mockBusy=true;
        ix_share(1);
        VERIFY_SHARE(g_cc_note.find("Clipboard busy")!=std::string::npos && fs::exists(g_ix_last));
        mockBusy=false;
        WearSet outfit;
        outfit.kinds[8]={{0x12345678u,2}};
        VERIFY_SHARE(su_outfit_write_new(outfit,1,"Clothes only")==1);
        VERIFY_SHARE(ix_copy_file(su_outfit_file(1)));
        ix_paste();
        VERIFY_SHARE(g_cc_note.find("Outfit preset")!=std::string::npos);
        auto generation=g_wd_gen;
        su_outfit_load(1);
        VERIFY_SHARE(g_wd_gen==generation && g_cc_note.find("body")!=std::string::npos);
        puts("PASS outfit rejected by character Import and wrong body rejected on Outfits");
        for (int v:{3,7}) {
            variants::Look look;
            look.model=21;look.kit=99;look.frame=look.size=1.f;
            look.outfit={{zt::HEADS[0],unsigned(v)},{zt::HEADS[1],2},{zt::HEADS[2],3}};
            g_pe={};
            g_pe.on=g_pe.base_ok=true;g_pe.model=21;g_pe.session=7;g_pe.label="World";
            g_pe.variant=look.encode();g_pe.skin=v==3?25:29;g_pe.size=1.10f;g_pe.over[12]=.25f;
            g_pe.changed();
            CcRow r;r.act=SaveNPC;r.arg=7;
            VERIFY_SHARE(ix_press(r,-1) && g_slot_edit.n==-1 && ix_rename(-1,"Test "+std::to_string(v)));
            g_slot_edit={};
            CcView view;
            sharing::rows(view);
            VERIFY_SHARE(g_cc.sel>=0 && g_cc.sel<int(view.rows.size()));
            auto chosen=view.rows[g_cc.sel];
            VERIFY_SHARE(chosen.shareable && chosen.text.find("Test ")!=std::string::npos && ix_press(chosen,102));
            VERIFY_SHARE(mockClip && g_ix_last.extension()==L".mmchar");
            VERIFY_SHARE(writeNew(root/("npc"+std::to_string(v)+".path"),ix_u8(g_ix_last.wstring())));
        }
        puts("PASS new redirected Unicode Documents, duplicate names, busy clipboard, two story and two NPC file shares");
    } else if (mode=="restart" || mode=="import") {
        if (mode=="restart") {
            su_outfits_scan(true);
            g_cc.page=P_OUTFITS;
            g_cc_skin=9;
            su_outfit_load(1);
            VERIFY_SHARE(g_wear.has(8) && g_wear.kinds.at(8).at(0).h==0x12345678u && g_cc_skin==9);
            auto generation=g_wd_gen;
            su_outfit_load(404);
            VERIFY_SHARE(g_wd_gen==generation && g_cc_note.find("missing")!=std::string::npos);
            puts("PASS restart, compatible outfit loaded clothing only, missing preset refused");
            g_cc.page=P_SAVED;
        }
        if (mode=="import") {
            VERIFY_SHARE(!fs::exists(home()));
            for (auto stem:{"Jason","Lucia","npc3","npc7"}) {
                std::string path;
                VERIFY_SHARE(read(root/(std::string(stem)+".path"),path));
                VERIFY_SHARE(ix_copy_file(ix_w(path)));
                g_cc_skin=44;
                ix_paste();
                VERIFY_SHARE(g_cc_note.find("Imported")!=std::string::npos && g_cc_skin==44 && !g_pe.on);
            }
            VERIFY_SHARE(ix_copy_file(root/L"missing.txt"));
            ix_paste();
            VERIFY_SHARE(g_cc_note.find("Cannot read")!=std::string::npos);
            puts("PASS CF_HDROP imports from empty profile, wrong active lead routed, missing file refused, no auto-load");
        }
        for (auto lead:{PERSCHAR_LUCIA,PERSCHAR_JASON}) {
            g_cc_who=g_who_played=lead;
            cc_slots_scan();
            VERIFY_SHARE(g_cc_slots.size()==1 && g_cc_slots[0].custom==name);
            g_cc_skin=44;
            CcRow row;row.act=A_SLOT;row.arg=1;row.shareable=true;
            row.transaction=lead==PERSCHAR_JASON?PERSCHAR_LUCIA:PERSCHAR_JASON;
            cc_press(row,-1);
            VERIFY_SHARE(g_cc_skin==44 && g_cc_note.find("Target changed")!=std::string::npos);
            row.transaction=lead;
            cc_press(row,-1);
            VERIFY_SHARE(g_cc_skin==(lead==PERSCHAR_JASON?23:17) && g_cc_over.at(42)==.35f && g_cc_size==1.08f);
            VERIFY_SHARE(g_cc_zone[0]==8 && g_cc_zone[1]==-2 && g_finish.v[0]==105 && g_cpy_from.part[1].model==21);
            history=true;sharing::scan();
            bool restored=false;
            for (auto c:cards) if (c.who==lead) {
                std::string bytes;
                VERIFY_SHARE(dataFor(c,bytes));
                if (bytes.find("skin 44")==bytes.npos) continue;
                restore(c,bytes);
                VERIFY_SHARE(g_cc_slots.size()==2 && identical(slot(lead,2),bytes) && g_cc_skin!=44);
                restored=true;break;
            }
            VERIFY_SHARE(restored);
        }
        history=false;sharing::scan();
        int count=0;
        for (auto& c:cards) if (!c.external && c.label.find("Test ")!=c.label.npos) {
            std::string bytes;
            Draft d;
            VERIFY_SHARE(dataFor(c,bytes) && Draft::decode(bytes,d));
            VERIFY_SHARE(d.skin==(d.base.outfit.front().v==3?25:29) && d.controls.at(12)==.25f && d.size==1.10f);
            ++count;
        }
        VERIFY_SHARE(count==2);
        puts("PASS fresh process explicit Load both leads, two edited NPC records, additive recovery both leads");
    } else {
        // Existing file where a directory is needed simulates inaccessible storage without ACL changes.
        mockDocs=g_dir/L"blocked";
        VERIFY_SHARE(writeNew(mockDocs,"occupied"));
        if(mode=="both") VERIFY_SHARE(writeNew(alternate(),"occupied"));
        if(mode=="unresolved") mockDocs.clear();
        g_cc_skin=31;cc_slot_new();g_slot_edit={};
        HANDLE lock=CreateFileW(cc_slot_file(1).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        VERIFY_SHARE(lock!=INVALID_HANDLE_VALUE);
        cc_start_name(1);
        VERIFY_SHARE(!ix_rename(1,"Locked") && g_slot_edit.n==1);
        CloseHandle(lock);g_slot_edit={};
        std::string before;
        VERIFY_SHARE(read(cc_slot_file(1),before));
        ix_share(1);
        if (mode=="both") {
            VERIFY_SHARE(g_ix_last.empty() && !mockClip && g_cc_note.find("Share failed")!=g_cc_note.npos);
        } else {
            VERIFY_SHARE(g_ix_last.parent_path()==alternate() && mockClip && g_cc_note.find("Local export")!=g_cc_note.npos);
        }
        VERIFY_SHARE(identical(cc_slot_file(1),before));
        if(mode=="both") {
            sharing::Draft d;d.name="Local only";d.base.model=21;d.base.frame=d.base.size=1;
            d.base.outfit={{zt::HEADS[0],3},{zt::HEADS[1],2},{zt::HEADS[2],3}};
            d.skin=25;d.size=1.10f;
            VERIFY_SHARE(sharing::save(d,false));
            CcView v;sharing::rows(v);
            auto card=v.rows.at(g_cc.sel);
            VERIFY_SHARE(card.shareable && ix_press(card,102) && !mockClip && g_ix_last.empty());
            std::string bytes;
            VERIFY_SHARE(dataFor(cards.at(card.arg),bytes) && bytes==d.encode());
            puts("PASS NPC local save preserved with both export destinations unavailable");
        }
        g_cc_skin=1;
        VERIFY_SHARE(beforeLoad());
        cc_load_part(1);
        VERIFY_SHARE(g_cc_skin==31);
        puts("PASS export destination fault, original intact, local Save and Load available");
    }
    if(mockClip)GlobalFree(mockClip);
    return 0;
#undef VERIFY_SHARE
}

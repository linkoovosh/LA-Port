// save_worker: the character's own file is written beside the game (0.42.3). The lines are taken on the script thread, as
// the character is at that moment. The disk's part (a stage is written, read back and renamed once the disk has confirmed
// it) took 6 to 30 ms of a picture and runs on the file lane now (core/file_lane.hpp). One save is on its way at a time.
// Whoever reads or writes that file itself waits for it (cc_save_settle): another character, the last save of a session.
struct CcSaving {
    std::filesystem::path file;
    uint32_t who=0;
    std::string text;
    modmee::Document whole;  // the same lines: kept for the retry when the disk refuses them
    CcPlaced placed=CcPlaced::Unwritten;
    std::atomic<bool> done{false};  // set last
};
std::shared_ptr<CcSaving> g_cc_saving;
bool cc_saving_of(uint32_t who)
{
    return g_cc_saving && (g_cc_saving->who==PERSCHAR_JASON)==(who==PERSCHAR_JASON);
}
// The lines cc_save_to writes, as text. All the parts of a character print into a FILE*, and the C library here has none
// that writes to memory: they print into the null device through a buffer of ours that is larger than any character, so
// the text stays in it. Whether all of it is there is checked (first and last line). False: it goes the old way.
bool cc_save_lines(std::string& text)
{
    static std::vector<char> room(1024*1024);
    FILE* f=_wfopen(std::filesystem::path(L"NUL").c_str(),L"wb");
    if (!f) return false;
    std::fill(room.begin(),room.end(),'\0');
    bool ok=setvbuf(f,room.data(),_IOFBF,room.size())==0;
    if (ok) {
        cc_save_text=f;
        ok=cc_save_to(cc_char_file(),false);
        cc_save_text=nullptr;
    }
    if (ok && !ferror(f)) text.assign(room.data(),strnlen(room.data(),room.size()));
    fclose(f);
    return text.size()<room.size()/2 && text.starts_with(modmee::Document::header) &&
        text.ends_with(std::string("\n")+modmee::Document::trailer+"\n");
}
bool cc_save_beside()
{
    if (!g_cfg.save_worker) return false;
    auto s=std::make_shared<CcSaving>();
    if (!cc_save_lines(s->text)) return false;
    s->file=cc_char_file();
    s->who=g_cc_who;
    if (!g_disk.give([s] {
            struct Done {
                CcSaving& s;
                ~Done() { s.done.store(true,std::memory_order_release); }
            } over{*s};
            if (!s->whole.parse(s->text,WD_N)) return;
            auto tmp=s->file;
            tmp+=".pending";
            if (FILE* f=_wfopen(tmp.c_str(),L"wb")) {
                fwrite(s->text.data(),1,s->text.size(),f);
                modmee::Document staged;
                s->placed=cc_save_place(f,tmp,s->file,MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH,staged,6);
            }
        })) return false;
    g_cc_saving=std::move(s);
    return true;
}
// A save that is over: the file is new for everybody who reads it, or the lines wait and are tried again.
void cc_save_take()
{
    if (!g_cc_saving || !g_cc_saving->done.load(std::memory_order_acquire)) return;
    const auto s=std::exchange(g_cc_saving,nullptr);
    if (s->placed==CcPlaced::Yes) {
        cc_pending_files.erase(s->file);
        ++g_character_revision[s->who==PERSCHAR_JASON ? 1 : 0];
        return;
    }
    if (!s->whole.lines.empty()) cc_pending_files[s->file]=std::move(s->whole);
    if (s->who!=g_cc_who) return;  // another character came meanwhile: cc_load finds the lines when this one is back
    g_cc_dirty=true;
    g_cc_save_at=g_now+5.0;
    g_cc_note="Character save failed. Retrying in five seconds.";
    logf("creator: %s",g_cc_note.c_str());
}
void cc_save_settle(const std::filesystem::path* file=nullptr)
{
    if (!g_cc_saving || (file && g_cc_saving->file!=*file)) return;
    g_disk.wait();
    cc_save_take();
}

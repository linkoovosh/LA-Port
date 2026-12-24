// Script thread. Content keys deduplicate exact recovery copies only. An occupied
// name with different bytes never authorizes replacement.
namespace sharing {
using Path=std::filesystem::path;
using modmee::npc::hex;
using modmee::npc::digest;
Path home() { return g_dir/L"modmee_saved"; }
Path recovery() { return home()/L"recovery"; }
Path library() { return home()/L"people"; }
Path alternate() { return g_dir/L"modmee_characters"; }
bool read(const Path& file,std::string& data,size_t limit=ix::MAX_BYTES)
{
    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(file,ec)) || ec) return false;
    FILE* f=_wfopen(file.c_str(),L"rb");
    if (!f) return false;
    data.clear();
    char buf[8192];
    while (data.size()<=limit) {
        const auto n=fread(buf,1,sizeof buf,f);
        data.append(buf,n);
        if (n<sizeof buf) break;
    }
    bool ok=feof(f) && !ferror(f) && !data.empty() && data.size()<=limit;
    return fclose(f)==0 && ok;
}
bool identical(const Path& file,const std::string& data)
{
    std::string got;
    return read(file,got,data.size()) && got==data;
}
bool writeNew(const Path& file,const std::string& data)
{
    if (data.empty() || data.size()>modmee::Document::max_bytes) return false;
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(),ec);
    if (ec || std::filesystem::exists(file,ec) || ec) return false;
    // Exclusive creation also protects another instance and abandoned stages.
    for (int i=0;i<16;++i) {
        auto tmp=file;
        tmp+="."+std::to_string(i)+".pending";
        FILE* f=_wfopen(tmp.c_str(),L"wbx");
        if (!f) {
            if (errno==EEXIST) continue;
            return false;
        }
        const bool ok=fwrite(data.data(),1,data.size(),f)==data.size() && !fflush(f) && !ferror(f);
        if (!fclose(f) && ok && identical(tmp,data) &&
            MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH)) return identical(file,data);
        DeleteFileW(tmp.c_str());
        return false;
    }
    return false;
}
double scanned=-1e9;
bool keep(const Path& dir,const std::string& prefix,const std::string& bytes,const std::string& ext,Path* saved=nullptr)
{
    auto path=dir/(prefix+hex(digest(bytes))+ext);
    if (!identical(path,bytes) && !writeNew(path,bytes)) return false;
    scanned=-1e9;
    if (saved) *saved=path;
    return true;
}
bool exportFile(const Path& primary,const std::wstring& stem,const std::wstring& ext,const std::string& bytes,Path& out)
{
    out.clear();
    auto attempt=[&](const Path& dir) {
        for (int i=1;i<=999;++i) {
            const auto dest=dir/(stem+(i==1?L"":L" ("+std::to_wstring(i)+L")")+ext);
            std::error_code ec;
            if (std::filesystem::exists(dest,ec)) continue;
            if (ec || !writeNew(dest,bytes)) return false;
            out=dest;
            return true;
        }
        return false;
    };
    return attempt(primary) || (primary!=alternate() && attempt(alternate()));
}
std::string target(uint32_t who) { return who==PERSCHAR_JASON?"Jason":"Lucia"; }
Path slot(uint32_t who,int n)
{
    wchar_t name[64];
    swprintf(name,64,L"character_%08x_%d.txt",who,n);
    return home()/name;
}
bool backup(const Path& file,uint32_t who)
{
    std::string bytes;
    modmee::Document doc;
    if ((who!=PERSCHAR_JASON && who!=PERSCHAR_LUCIA) ||
        !read(file,bytes,modmee::Document::max_bytes) || !doc.parse(bytes,WD_N) ||
        !keep(recovery(),target(who)+"-",bytes,".slot")) {
        g_cc_note="Cannot make recovery copy. Check free space and modmee_saved permissions. Nothing replaced.";
        return false;
    }
    return true;
}
} // sharing

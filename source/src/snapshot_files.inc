// Windows publication boundary. All callers run on the script thread.
using SavedSnapshot=modmee::Snapshot<Item>;
using SnapshotKind=SavedSnapshot::Kind;

bool publish_file(const std::filesystem::path& file,bool replace,auto write,auto verify)
{
    auto tmp=file;
    tmp+=".pending";
    FILE* f=_wfopen(tmp.c_str(),L"wb");
    if (!f) return false;
    const bool ok=write(f) && fflush(f)==0 && !ferror(f);
    if (fclose(f)==0 && ok && verify(tmp) &&
        MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)))
        return true;
    DeleteFileW(tmp.c_str());
    return false;
}
bool save_snapshot(const std::filesystem::path& file,SnapshotKind kind,uint32_t who,const std::string& body)
{
    const auto data=SavedSnapshot::seal(kind,who,body);
    return publish_file(file,true,[&](FILE* f){ return fwrite(data.data(),1,data.size(),f)==data.size(); },
        [&](const auto& path){
            SavedSnapshot readback;
            return SavedSnapshot::read(_wfopen(path.c_str(),L"rb"),kind,who,readback);
        });
}

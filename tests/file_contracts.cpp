// Runs in a disposable test folder. Synthetic inputs only.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include "core/snapshot.hpp"
#include "core/mesh_manifest.hpp"
#include "core/document.hpp"
struct Item { uint32_t h,v; bool operator==(const Item&) const = default; };
#ifdef _WIN32
#include "characters/mesh_check.hpp"
#include "snapshot_files.inc"
#endif

#include <algorithm>
#include <chrono>
#include <unordered_map>
#ifndef _WIN32
FILE* _wfopen(const char* path,const wchar_t*){return fopen(path,"rb");}
#endif
constexpr uint32_t PERSCHAR_LUCIA=11,PERSCHAR_JASON=12;
constexpr int WD_N=43;
constexpr float CC_MIN_CTL=-0.5f,CC_MAX_CTL=1.5f;
uint32_t g_character_revision[2]{},g_load_over_gen=1;
double g_now=2;
std::filesystem::path cc_char_file_of(uint32_t who) {
    return std::filesystem::path("mirrors")/std::to_string(who);
}
bool cc_saving_of(uint32_t) { return false; }  // (tests/save_beside.py has the file written beside the game)
void cc_save_settle(const std::filesystem::path* = nullptr) {}
#include "profile_mirror.inc"
#include "core/settle.hpp"
void settled_controls(){
    modmee::SettledControls c;
    using V=modmee::SettledControls::Values;
    V wanted{{1,.4f},{2,.6f},{3,.7f}}, live{{1,.1f},{2,.6f},{3,.1f},{4,.1f}};
    int writes=0;
    auto put=[&](uint32_t id,float value,float){assert(id==1 && value==.4f);++writes;};
    assert(!c.inspect(10,2,0) && c.inspect(10,2,1));
    c.update(wanted,live,1,put);
    live[3]=.2f;
    assert(c.inspect(10,2,1.3) && c.update(wanted,live,1.3,put)==1);
    assert(c.inspect(10,2,1.6) && c.update(wanted,live,1.6,put)==1);
    assert(!c.inspect(10,2,100) && writes==1);
    assert(!c.inspect(11,2,101) && c.inspect(11,2,102));
    c.update(wanted,live,102,put);
    assert(!c.inspect(11,3,102.4) && c.inspect(11,3,103));
    live=wanted;
    c.update(wanted,live,103,put);
    assert(!c.inspect(11,3,200) && writes==1);
    puts("PASS settled saved controls, animation yield, dress and profile invalidation, single readback");
}
void mirror_tests(){
    settled_controls();
    assert(std::filesystem::create_directory("mirrors"));
    auto path=cc_char_file_of(PERSCHAR_LUCIA);
    auto write=[&](int v,bool complete){
        std::ofstream f(path,std::ios::binary);
        f<<"# Modmee profile 2\nsize 1.0\nc 2 "<<v<<"\nc 0b8484e2 1\nwear 38 12:34\n";
        if(complete) f<<"# End Modmee profile 2\n";
        assert(f.good());
    };
    write(1,true);
    assert(lucia_over().at(2)==1 && lucia_over().size()==1);
    const auto first=cc_mirror(PERSCHAR_LUCIA).serial;
    std::ofstream(cc_char_file_of(PERSCHAR_JASON))<<"c 2 0.8\n";
    assert(cc_mirror(PERSCHAR_JASON).document.lines.size()==1);
    assert(cc_mirror(PERSCHAR_JASON).values.at(2)==.8f && lucia_over().at(2)==1);
    write(0,false);
    std::filesystem::last_write_time(path,std::filesystem::last_write_time(path)+std::chrono::seconds(5));
    g_now+=3;
    assert(lucia_over().at(2)==1 && cc_mirror(PERSCHAR_LUCIA).retry);
    assert(cc_mirror(PERSCHAR_LUCIA).serial==first);
    write(0,true);g_now+=3;
    assert(lucia_over().at(2)==0 && !cc_mirror(PERSCHAR_LUCIA).retry);
    write(1,true);++g_character_revision[0];
    assert(lucia_over().at(2)==1);
    write(0,false);++g_load_over_gen;
    assert(lucia_over().empty());
    write(1,true);g_now+=3;
    assert(lucia_over().at(2)==1);
    std::filesystem::remove(path);g_now+=3;
    assert(lucia_over().empty());
    assert(cc_mirror(PERSCHAR_JASON).document.lines.at(0)=="c 2 0.8");
    const auto& mirror=cc_mirror(PERSCHAR_LUCIA);
    assert(!mirror.proportions.scaled() && mirror.validFinish);
    std::ofstream(path)<<"c 2 1\nfinish1 115 125 79 122 87 93 101 107 105 80 7 0 0 0 0\n";
    ++g_character_revision[0];
    assert(cc_mirror(PERSCHAR_LUCIA).proportions.v[modmee::finish::HipL]==125);
    assert(mirror.proportions.v[modmee::finish::Tier]==modmee::finish::Builder);
    assert(!cc_mirror(PERSCHAR_JASON).proportions.scaled());
    write(0,false);++g_character_revision[0];
    assert(cc_mirror(PERSCHAR_LUCIA).retry && !mirror.validFinish && !mirror.proportions.scaled());
    write(0,true);++g_character_revision[0];
    assert(cc_mirror(PERSCHAR_LUCIA).validFinish && !mirror.proportions.scaled());
    puts("PASS asymmetric finish, independent definition, interrupted profile and legacy reset");
    puts("PASS actor isolation, suppressed head control, partial edit, retry, immediate revision, load and removal");
}
int main() {
    mirror_tests();
    using S=modmee::Snapshot<Item>;
    using K=S::Kind;
    const std::string look="model 1234\nlabel Test\nitem ab 1\nown 12 0\ngarment 23 3\nclothmodel a\nowncloth 9 1\ndof 43 0.75\n";
    const std::string world="size 1.02\nitem ff 3\nctl b 0.5\n";
    S out;
    int prefixes=0, mutations=0;
    for (auto kind:{K::Look,K::World}) {
        const std::string body=kind==K::Look?look:world;
        assert(S::parse(body,kind,42,out)); // legacy form
        auto sealed=S::seal(kind,42,body);
        assert(S::parse(sealed,kind,42,out));
        if (kind==K::Look) assert(out.model==0x1234 && out.label=="Test" && out.own.size()==1 &&
            out.exact_clothes.at(0).v==3 && out.own_cloth.size()==1 && out.controls.at(0).second==0.75f);
        else assert(out.model==0 && out.size==1.02f && out.controls.at(0).first==11);
        const auto before=out.items;
        assert(!S::parse(sealed,kind,43,out));
        assert(!S::parse(sealed,kind==K::Look?K::World:K::Look,42,out));
        for(size_t i=0;i<sealed.size();++i) {
            assert(!S::parse(sealed.substr(0,i),kind,42,out));
            ++prefixes;
            auto damaged=sealed;
            damaged[i]^=1;
            assert(!S::parse(damaged,kind,42,out));
            ++mutations;
            assert(out.items==before);
        }
    }
    for(auto defect:{"dof 1 nan","item 0 1","model 2","dof 12 1.1x","item 1 100000000","unknown x","own 3"})
        assert(!S::parse(look+defect,K::Look,42,out));
    assert(!S::parse(world+"size 1",K::World,42,out));
    assert(!S::parse(world+"ctl a inf",K::World,42,out));
    printf("PASS %d interrupted prefixes, %d byte changes, owner, record type, malformed and legacy saves\n",prefixes,mutations);
    using M=modmee::MeshManifest;
    const std::string digest="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"; // SHA256 abc
    const std::string fields="\"bytes\":3,\"sha256\":\""+digest+"\"";
    auto json=[&](const std::string& first) {
        return "{\"rig+hi\":{"+first+"}, \"rig\":{"+fields+"},\r\n\"rig+lo\":{"+fields+"}}";
    };
    M manifest;
    const auto valid=json(fields);
    assert(M::parse(valid,"rig",manifest));
    assert(M::parse(json("\"joaat_at\":0,\"bytes\":4,\"sha256\":\""+digest+"\""),"rig",manifest));
    for (auto bad:{"\"bytes\":4","\"joaat_at\":0","\"extra\":1","\"sha256\":\"x\""})
        assert(!M::parse(json(fields+","+bad),"rig",manifest));
    assert(!M::parse(valid+"{}","rig",manifest));
    assert(!M::parse(valid,"other",manifest));
    auto duplicate=valid;
    duplicate.replace(duplicate.find("rig+lo"),6,"rig+hi");
    assert(!M::parse(duplicate,"rig",manifest));
    for(size_t n=0;n<valid.size();++n) assert(!M::parse(valid.substr(0,n),"rig",manifest));
    printf("PASS %zu incomplete manifests, duplicates, offsets, unexpected keys and wrong slot\n",valid.size());
#ifdef _WIN32
    namespace fs=std::filesystem;
    assert(fs::create_directory("synthetic"));
    fs::path dir="synthetic";
    std::ofstream(dir/"manifest.txt")<<valid;
    for(auto ext:M::suffix) std::ofstream(dir/("rig"+std::string(ext)+".zdd"))<<"abc";
    auto verify=[&]{return M::verify(dir,"rig",modmee::mesh_matches);};
    assert(verify());
    for(auto ext:M::suffix) {
        auto path=dir/("rig"+std::string(ext)+".zdd");
        std::ofstream(path)<<"abd";
        assert(!verify());
        std::ofstream(path)<<"abc";
        assert(verify());
    }
    auto target=dir/"look.txt";
    assert(save_snapshot(target,K::Look,42,look));
    HANDLE held=CreateFileW(target.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    assert(held!=INVALID_HANDLE_VALUE);
    assert(!save_snapshot(target,K::Look,42,look+"item 9 9\n"));
    assert(CloseHandle(held));
    assert(S::read(_wfopen(target.c_str(),L"rb"),K::Look,42,out) && out.items.size()==1);
    assert(!save_snapshot(target,K::Look,42,look+"bad item\n"));
    assert(!publish_file(target,false,[](FILE* f){return fputs("bad",f)>=0;},[](const auto&){return true;}));
    assert(!fs::exists(dir/"look.txt.pending"));
    assert(S::read(_wfopen(target.c_str(),L"rb"),K::Look,42,out) && out.items.size()==1);
    assert(save_snapshot(target,K::Look,42,look+"item 9 9\n"));
    assert(S::read(_wfopen(target.c_str(),L"rb"),K::Look,42,out) && out.items.size()==2);
    puts("PASS Windows SHA256 for all three same-size edits, locked save, invalid staging, collision and retry");
#endif
}

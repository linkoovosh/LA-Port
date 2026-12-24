// Standalone, synthetic inputs only. Exercises the production provider and F5 paths.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <source_location>
#ifdef _WIN32
// Exercise the actual Winsock listener with an in-process synthetic browser.
// No ShellExecute, WinHTTP, or Windows Credential Manager calls.
#include "models/windows.cpp"
#endif
#include "models/service.hpp"
#include "models/wire.hpp"
#include "models/slots.hpp"
#include "models/oauth.hpp"
#include "garment_studio/gs_ui.hpp"
#define MODMEE_LOCAL_GARMENTS
#include "core/view.hpp"
using namespace mgs;
namespace mb=mgs::models;
using std::string;
static const string sf=R"({"uid":"0123456789abcdef0123456789abcdef","name":"Blue shirt","user":{"username":"demo"},"license":{"uid":"322a749bcfa841b29dff1e8a1bb74b0b","label":"CC Attribution"},"thumbnails":{"images":[{"width":320,"url":"https://media.sketchfab.com/test.png"}]},"isDownloadable":true,"isAgeRestricted":false})";
static const string hub=R"({"id":"987","name":"Demo","character":{"id":"451","user":{"name":"Test Creator"}},"age_limit":{"is_adult":false,"is_r15":false,"is_r18":false},"portrait_image":{"sq300":{"url":"https://hub.vroid.com/test.jpg"}},"is_downloadable":true,"is_other_users_available":true,"is_other_users_allow_viewer_preview":true,"latest_character_model_version":{"id":"42","spec_version":"1.0","is_vendor_forbidden_use_by_others":false,"is_vendor_forbidden_other_users_preview":false,"is_vendor_protected_download":false,"vrm_meta":{"avatarPermission":"everyone","allowExcessivelyViolentUsage":true,"modification":"prohibited","creditNotation":"required"}}})";
string replaceOne(string s,string a,string b){s.replace(s.find(a),a.size(),b);return s;}
template<class T> void refused(T f){bool caught=false;try{f();}catch(const Error&){caught=true;}assert(caught);}
struct Fake:mb::Transport{
    fs::path dir;
    bool auth=false,badImage=false,blocked=false,wrong=false,revoked=false;
    int loads=0;
    string captured,requestPath;
    void authorize(bool)override{if(!auth)fail("Sign in");}
    string api(bool h,string path,string method,string form)override{
        if(!captured.empty()){assert(!h&&!auth&&method=="GET"&&form.empty());requestPath=path;return captured;}
        if(path.starts_with("/v3/search?"))return "{\"results\":["+sf+"],\"cursors\":{\"next\":\"6\"}}";
        if(path.starts_with("/api/search/character_models?"))return "{\"data\":["+hub+"],\"_links\":{\"next\":{\"href\":\"/api/search/character_models?search_after%5B%5D=abc&search_after[]=123\"}}}";
        if(!h&&path.ends_with("/download"))return R"({"glb":{"url":"https://media.sketchfab.com/model.glb"}})";
        if(!h)return blocked?replaceOne(sf,"CC Attribution","CC Attribution-NoDerivs"):sf;
        if(path=="/api/character_models/987")return "{\"data\":{\"character_model\":"+hub+"}}";
        if(method=="POST"){
            assert(path=="/api/download_licenses"&&form=="character_model_id=987");
            return "{\"data\":{\"id\":\"165\",\"character_model_id\":\"987\",\"character_model_version_id\":\""+string(wrong?"43":"42")+"\"}}";
        }
        if(method=="DELETE"){assert(path=="/api/download_licenses/165");revoked=true;return "{}";}
        assert(path=="/api/download_licenses/165/download");
        return "https://example.s3.ap-northeast-1.amazonaws.com/m?X-Amz-Signature=fixture";
    }
    string bytes(string url,size_t limit)override{
        if(limit==gtafits::maxImage){if(badImage)fail("thumbnail");return "fixture";}
        assert(limit==mb::MaxModel);++loads;
        return read_text(dir/(url.ends_with(".glb")?"shirt.glb":"avatar.vrm"),limit);
    }
    gtafits::Picture thumbnail(string)override{return std::make_shared<gtafits::Photo>(gtafits::Photo{1,1,{0xff112233}});}
};
struct Host:ui::Host{
    fs::path root,fixtures;
    bool configured=false;
    bool app_configured(bool)const{return configured;}
    int actor=1,leadId=2;bool working=false,avatarJob=false,ready=true;
    bool characters_ready()override{return ready;}
    double now()override{return 1;}
    int lead()override{return leadId;}
    uint64_t identity()override{return actor;}
    bool free_to_wear(string&)override{return false;}
    fs::path plugins()override{return root;}
    fs::path game()override{return {};}
    std::vector<std::pair<string,fs::path>> places()override{return {{"Local",fixtures}};}
    bool start(const std::vector<string>& args,string&)override{
        if(args[0]=="avatar"){
            assert(args.size()==9&&args[5]=="--sha"&&lib::hex64s(args[6]));
            working=avatarJob=true;return true;
        }
        assert(args[0]=="inspect");
        auto job=from_u8(args[2]);
        auto file=from_u8(trim(read_text(job/"source.txt",4096)));
        write_text_atomic(job/"inspect.txt",pipe::inspect(file,{}));working=true;return true;
    }
    void cancel()override{working=false;}
    int poll(int&,string&,string&)override{assert(working);working=false;return 1;}
    bool worn(const lib::Entry&)override{return false;}
    bool equip(const lib::Entry&,string&)override{return false;}
    bool take_off(const lib::Entry&,string&)override{return false;}
    void changed()override{}
};
// Imported characters as the converter leaves them (models/slots.hpp reads them). Synthetic files, no game.
bool g_held[8]{};int g_playing=-1;
void makeSlot(const fs::path& plugins,int n,const string& name,int copyOf=-1,const string& credit={}){
    const auto dir=plugins/"modmee_characters"/std::to_string(n);
    fs::create_directories(dir/"pack");
    write_text_atomic(dir/"custom.txt",name+"\n");
    write_text_atomic(dir/"modmee_people.txt","synthetic\n");
    write_text_atomic(dir/"pack"/"verified.txt","ok\n");
    write_text_atomic(dir/"modmee.log","started\n");
    if(!credit.empty())write_text_atomic(dir/"CREDIT.txt",credit+"\n");
    if(copyOf>=0)write_text_atomic(dir/"retry-for.txt",std::to_string(copyOf)+" 1\n");
    write_text_atomic(plugins/("modmee_character_"+std::to_string(n)+".asi"),"dummy");
}
// The owner's 12-19 layout: Miku-Modmee 0/2/4, Trevor 1/3/6, Firefighter 5/7, retry copies, slot 4 loaded by the game.
void ownerSlots(const fs::path& plugins){
    const char* names[8]={"Miku-Modmee","Trevor","Miku-Modmee","Trevor","Miku-Modmee","Firefighter","Trevor","Firefighter"};
    const int copies[8]={4,6,0,1,-1,-1,-1,5};
    for(int n=0;n<8;++n)makeSlot(plugins,n,names[n],copies[n],n==5?"Test credit":"");
    g_held[4]=true;
}
void clearSlots(const fs::path& plugins){
    fs::remove_all(plugins/"modmee_characters");
    for(int n=0;n<8;++n)fs::remove(plugins/("modmee_character_"+std::to_string(n)+".asi"));
    for(auto& h:g_held)h=false;
    g_playing=-1;
}
int backups(const fs::path& plugins,int n){
    int k=0;std::error_code ec;
    for(auto& e:fs::directory_iterator(plugins/"modmee_characters"/"removed",ec)){
        if(!mgs::models::slots::backupName(u8(e.path().filename()),n))continue;
        const auto asi="modmee_character_"+std::to_string(n)+".asi";
        assert(fs::is_regular_file(e.path()/"REMOVED.txt")&&fs::is_regular_file(e.path()/asi));
        ++k;
    }
    return k;
}
namespace panel {
struct {int top=0,sel=0,page=3;bool open=true,cmp=false;string search;}g_cc;
constexpr int P_WD=6,P_MODELS=-22,A_SEARCH=789;
bool g_open=true,g_wear_cross=false,cancelled=false;
struct {bool on=false;}g_pe;
struct Running{int job=1;bool cancelled=false;}runner,*g_run=&runner;
void TerminateJobObject(int,int){cancelled=true;}
Host g_host;
ui::Studio g_studio(g_host);
mb::Page reply;
int status=1;
string failure="Provider connection failed. Check your network and retry.";
string lastMode;
bool start(const std::vector<string>& args,string&){
    assert(args[0]=="models");lastMode=args.at(4);
    if(lastMode=="login"||lastMode=="session"||lastMode=="logout")
        assert(args.size()==5&&args[1]=="--provider"&&args[3]=="--mode");
    runner.cancelled=false;return true;
}
int poll(int&,string&,string& answer,mb::Page* p){*p=reply;answer=failure;return status;}
void cc_row(CcView& v,int k,string t,int a=0,int i=0,string val={}){
    CcRow r;r.kind=k;r.text=t;r.value=val;r.act=a;r.arg=i;v.rows.push_back(r);
}
std::vector<string> g_log;  // modmee.log as the core writes it (logf): F5 Models logs every Remove and Keep (12-19)
void logf(const char* f,...){
    char line[1024];
    va_list a;va_start(a,f);vsnprintf(line,sizeof line,f,a);va_end(a);
    g_log.push_back(line);
}
#include "models/browser.inc"
int position(int action){
    CcView v;browser::rows(v);
    for(size_t i=0;i<v.rows.size();++i)if(v.rows[i].act==action)return int(i);
    return -1;
}
CcRow find(int action,std::source_location at=std::source_location::current()){
    CcView v;browser::rows(v);
    for(auto& r:v.rows)if(r.act==action)return r;
    fprintf(stderr,"no row with action %d (line %u)\n",action,unsigned(at.line()));
    assert(false);return {};
}
void click(int action,int chip=-1,std::source_location at=std::source_location::current()){assert(browser::press(find(action,at),chip));}
CcRow findArg(int action,int arg,std::source_location at=std::source_location::current()){
    CcView v;browser::rows(v);
    for(auto& r:v.rows)if(r.act==action&&r.arg==arg)return r;
    fprintf(stderr,"no row with action %d arg %d (line %u)\n",action,arg,unsigned(at.line()));
    assert(false);return {};
}
int positionArg(int action,int arg){
    CcView v;browser::rows(v);
    for(size_t i=0;i<v.rows.size();++i)if(v.rows[i].act==action&&v.rows[i].arg==arg)return int(i);
    return -1;
}
int rowsWith(int action){
    CcView v;browser::rows(v);
    return int(std::count_if(v.rows.begin(),v.rows.end(),[&](const CcRow& r){return r.act==action;}));
}
bool shows(const string& text){
    CcView v;browser::rows(v);
    return std::any_of(v.rows.begin(),v.rows.end(),[&](const CcRow& r){return r.text==text;});
}
int positionText(const string& text){
    CcView v;browser::rows(v);
    for(size_t i=0;i<v.rows.size();++i)if(v.rows[i].text==text)return int(i);
    return -1;
}
bool showsPart(const string& part){
    CcView v;browser::rows(v);
    return std::any_of(v.rows.begin(),v.rows.end(),[&](const CcRow& r){return r.text.find(part)!=string::npos;});
}
void clickArg(int action,int arg,std::source_location at=std::source_location::current()){assert(browser::press(findArg(action,arg,at),-1));}
void openBrowser(){
    CcRow r;r.act=ui::Models;browser::press(r,0);assert(browser::b.open);
}
}
int main(int argc,char** argv){
    assert(argc>=2);
    using namespace mb;
    Fake net;net.dir=fs::absolute(argv[1]);
    const auto root=fs::current_path()/"test-plugins";
    assert(fs::create_directory(root));
    const auto snap=root/"snapshot",slots=snap/"modmee_characters";
    assert(fs::create_directories(slots));
    assert(occupiedSlots(snap)==0&&occupiedSlots("relative")==-1);
    assert(fs::create_directory(slots/"0")&&fs::create_directory(slots/".install-1"));
    write_text_atomic(snap/"modmee_character_0.asi","dummy");
    write_text_atomic(snap/"modmee_character_2.asi","dummy");
    assert(occupiedSlots(snap)==3);
    for(int i=3;i<8;++i)assert(fs::create_directory(slots/std::to_string(i)));
    Page full;full.slotsUsed=occupiedSlots(snap);
    Reader snapshot;sendPage(full,[&](auto line){snapshot.line(line);});
    assert(snapshot.complete()&&snapshot.page.slotsUsed==8);
    Reader bogus;bogus.line("M page\t\t\t9");assert(!bogus.complete());
    puts("PASS new, reserved and occupied slots counted once, bounded snapshot packet");
    if(argc==3){
        net.captured=read_text(argv[2],2<<20);
        auto live=browse(net,false,"rigged character",0,"",{});
        assert(net.requestPath=="/v3/search?type=models&downloadable=true&q=rigged%20character&count=6");
        net.captured.clear();
        Reader wire;sendPage(live,[&](auto line){wire.line(line);});
        assert(wire.complete()&&wire.page.cards.size()==live.cards.size());
        for(size_t i=0;i<live.cards.size();++i)assert(live.cards[i].fingerprint()==wire.page.cards[i].fingerprint());
        assert(!live.cards.empty()&&!live.cards[0].image.empty());
        size_t eligible=0;
        for(const auto& c:live.cards)if(c.block.empty()&&!c.author.empty()&&!c.source.empty()&&!c.conditions.empty())++eligible;
        assert(eligible>0);
        printf("PASS captured public Sketchfab search: %zu cards, %zu locally eligible\n",live.cards.size(),eligible);
    }
    assert(challenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk")=="E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");
    assert(!registration(false).enabled()&&!registration(true).enabled());
    assert(redirect(false)!=redirect(true));
    assert(tokenEndpoint(false)=="https://sketchfab.com/oauth2/token/");
    assert(tokenEndpoint(true)=="https://hub.vroid.com/oauth/token");
    const string state(64,'a'),verifier(64,'b');
    for(bool h:{false,true}){
        Registration config{true,"fixture",h?"default":"read"};
        for(auto bad:{registration(h),Registration{false,"fixture","read"},Registration{true,"","read"},
                      Registration{true,"bad&param","read"},Registration{true,"fixture",""}})
            refused([&]{SignIn tx(h,bad,state,verifier);});
        refused([&]{SignIn tx(h,config,state,state);});
        SignIn tx(h,config,state,verifier);
        const auto url=tx.url();
        assert(url.starts_with(h?"https://hub.vroid.com/oauth/authorize?":"https://sketchfab.com/oauth2/authorize/?"));
        assert(url.find("response_type=code&client_id=fixture&redirect_uri="+encode(redirect(h)))!=string::npos);
        assert(url.ends_with("&scope="+string(config.scope)+"&state="+state+"&code_challenge_method=S256&code_challenge="+challenge(verifier)));
        assert(url.find(verifier)==string::npos);
        auto query="state="+state+"&code=demo%2Bcode";
        auto req="GET "+callbackPath(h)+"?"+query+" HTTP/1.1\r\nHost: 127.0.0.1:49637\r\n\r\n";
        for(auto bad:{req+"body",replaceOne(req,"49637","49638"),replaceOne(req,"?","/wrong?"),
             replaceOne(req,"?","?#"),replaceOne(req,"HTTP/1.1","HTTP/1.0"),replaceOne(req,"GET","POST"),replaceOne(req,"127.0.0.1","localhost"),
             replaceOne(req,"Host:","Host: 127.0.0.1:49637\r\nHost:"),replaceOne(req,"Host:","Transfer-Encoding: chunked\r\nHost:"),
             replaceOne(req,"Host:","Content-Length: 2\r\nHost:"),replaceOne(req,"Host:","X-Host:"),req.substr(0,req.size()-1)})
            refused([&]{callbackQuery(h,bad);});
        refused([&]{callbackQuery(!h,req);});
        for(auto bad:{string("code=demo"),"state="+verifier+"&code=bad",query+"&state="+state,
                      query+"&%63ode=other",query+"&access_token=bad","state="+state+"&access_token=bad",
                      "state="+state+"&code=%00","state="+state+"&code=%xx","state="+state+"&error=denied",
                      "state="+state+"&code="}){
            refused([&]{SignIn other(h,config,state,verifier);other.exchangeForm(bad);});
        }
        const auto form=tx.exchangeForm(callbackQuery(h,req));
        assert(form=="grant_type=authorization_code&redirect_uri="+encode(redirect(h))+
               "&client_id=fixture&code=demo%2Bcode&code_verifier="+verifier);
        refused([&]{tx.exchangeForm(query);});
#ifdef _WIN32
        {
            Sockets init;
            Socket browser{socket(AF_INET,SOCK_STREAM,IPPROTO_TCP)};
            SignIn win(h,config,state,verifier);
            auto got=receiveForm(h,win,[&](const string& link){
                assert(link==url);
                sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(49637);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
                assert(!connect(browser.s,(sockaddr*)&a,sizeof a));
                assert(send(browser.s,req.data(),int(req.size()),0)==int(req.size()));
            },GetTickCount64()+5000);
            assert(got==form);
            char buf[1024];int size=recv(browser.s,buf,sizeof buf,0);
            assert(size>0&&string(buf,size).find(state)==string::npos&&string(buf,size).find("demo")==string::npos);
            refused([&]{receiveForm(h,win,[](const string&){},GetTickCount64());});
            puts("PASS Windows synthetic loopback callback, sanitized response and timeout");
        }
#endif
        struct Vault{
            string data;
            string read(){return data;}
            void write(string value){data=value;}
            void erase(){data.clear();}
        } vault;
        string body=R"({"access_token":"synthetic","token_type":"Bearer","expires_in":3600,"refresh_token":"discard"})";
        auto exchange=[&]{return body;};
        refused([&]{finishGrant(config,vault,exchange,[]{return false;});});
        assert(vault.data.empty());
        for(auto bad:{string("invalid"),replaceOne(body,"Bearer","wrong"),replaceOne(body,"3600","0"),
             replaceOne(body,"synthetic","invalid value"),replaceOne(body,"{","{\"scope\":\"write\","),
             replaceOne(body,"{","{\"access_token\":\"duplicate\","),replaceOne(body,"{","{\"error\":\"denied\",")})
            refused([&]{finishGrant(config,vault,[&]{return bad;},[]{return true;});});
        assert(vault.data.empty());
        auto expiry=finishGrant(config,vault,exchange,[]{return true;});
        assert(currentGrant(vault,expiry-1).bearer=="synthetic"&&vault.data.find("discard")==string::npos);
        refused([&]{currentGrant(vault,expiry);});
        assert(vault.data.empty());
        finishGrant(config,vault,exchange,[]{return true;});vault.erase();
        assert(currentGrant(vault,std::time(nullptr)).bearer.empty());
    }
    puts("PASS both public-client mock transactions, state, redirect, POST, replay, errors, cancellation, expiry, local sign-out");
    assert(searchUrl(false,"boots & bag",2,"").ends_with("boots%20%26%20bag&count=6&licenses=cc0"));
    for(auto u:{"https://media.sketchfab.com@example.org/test","https://media.sketchfab.com:443/file","http://media.sketchfab.com/a","https://media.sketchfab.com/a#b","https://media.sketchfab.com/a\\b"})assert(!cdn(u,false,false));
    refused([]{hubCursor("https://other.invalid/?search_after[]=b");});
    refused([]{searchPage(json::parse("{}"),true);});
    refused([]{checkContainer({'P','K',3,4},false);});
    refused([&]{checkContainer(read_file(net.dir/"external.glb",MaxModel),false);});
    refused([&]{checkContainer(read_file(net.dir/"shirt.glb",MaxModel),true);});
    refused([&]{checkContainer(read_file(net.dir/"avatar.vrm",MaxModel),false);});
    puts("PASS OAuth state, PKCE, URL, cursor, archive and type checks");
    auto list=browse(net,false,"shirt",0,"",{});
    auto c=list.cards.at(0);
    assert(c.block.empty()&&list.next=="6"&&c.photo&&c.credit().find("demo")!=string::npos);
    refused([&]{acquire(net,false,c.id,c.fingerprint(),root,{});});
    refused([&]{browse(net,true,"demo",0,"",{});});
    net.auth=true;net.blocked=true;
    refused([&]{acquire(net,false,c.id,c.fingerprint(),root,{});});
    net.blocked=false;
    refused([&]{acquire(net,false,c.id,"changed",root,{});});
    assert(!net.loads);
    auto cache=lib::root(root)/"sketchfab";
    fs::create_directories(cache/"incoming-interrupted");
    write_text_atomic(cache/"desktop.ini","unrelated");
    assert(searchPage(json::parse(R"({"results":[{"isAgeRestricted":false},)"+sf+"]}"),false).cards.size()==1);
    auto imported=acquire(net,false,c.id,c.fingerprint(),root,{});
    auto glb=cacheFile(root,imported.sha);
    assert(fs::exists(glb)&&read_text(glb.parent_path()/"CREDIT.txt",4096).find(c.source)!=string::npos);
    assert(acquire(net,false,c.id,c.fingerprint(),root,{}).sha==imported.sha);
    auto updated=c;updated.title="New title";
    auto originalNotice=read_text(glb.parent_path()/"CREDIT.txt",4096);
    assert(saveSketchfab(root,updated,read_file(glb,MaxModel),{})==imported.sha);
    assert(read_text(glb.parent_path()/"CREDIT.txt",4096)==originalNotice);
    assert(read_text(glb.parent_path()/("CREDIT-"+updated.fingerprint()+".txt"),4096).find(updated.title)!=string::npos);
    auto corrupt=root/"bad-data";
    auto tampered=cacheFile(corrupt,imported.sha);
    fs::create_directories(tampered.parent_path());
    write_text_atomic(tampered,"truncated");
    refused([&]{saveSketchfab(corrupt,c,read_file(glb,MaxModel),{});});
    puts("PASS interrupted cache save, malformed neighbour, versioned credit and changed bytes");
    net.badImage=true;
    assert(!browse(net,false,"hat",0,"",{}).cards[0].photo);net.badImage=false;
    puts("PASS Sketchfab permission, changed credit, cache, download and image fallback");
    auto avatars=browse(net,true,"demo",0,"",{});
    assert(searchUrl(true,"demo",2,avatars.next).ends_with("&search_after%5B%5D=abc&search_after%5B%5D=123"));
    auto a=avatars.cards.at(0);
    assert(a.block.empty()&&a.conditions.find("Alterations: Do not allow")!=string::npos);
    assert(!parseCard(json::parse(replaceOne(hub,"everyone","onlyAuthor")),true).block.empty());
    assert(!parseCard(json::parse(replaceOne(hub,"protected_download\":false","protected_download\":true")),true).block.empty());
    assert(conditions(json::parse(R"({"license":{"credit":"necessary","personal_commercial_use":"nonprofit"}})"),false).find("Attribution: Required")!=string::npos);
    net.wrong=true;
    refused([&]{acquire(net,true,a.id,a.fingerprint(),root,{});});
    assert(net.revoked);net.wrong=false;net.revoked=false;
    auto avatar=acquire(net,true,a.id,a.fingerprint(),root/"unused",{});
    assert(!fs::exists(root/"unused")&&net.revoked&&avatar.sha.empty());
    Reader reader;sendPage(avatar,[&](auto l){reader.line(l);});
    auto pixels=reader.page.cards.at(0).photo;
    assert(reader.complete()&&pixels&&std::any_of(pixels->pixels.begin(),pixels->pixels.end(),[](auto p){return p!=0;}));
    Reader bad;bad.line("M px 0101");assert(!bad.complete());
    puts("PASS Hub search, conditions, blocked use, version mismatch, revoke and memory-only preview");
    using namespace panel;
    using namespace panel::browser;
    g_host.root=root;g_host.fixtures=net.dir;
    mgs::models::slots::loadedHook=[](int n){return n>=0&&n<8&&g_held[n];};
    mgs::models::slots::inUse=[](int n){return n==g_playing;};
    const auto lib=root/"modmee_characters";
    g_studio.tick();openBrowser();
    b.direct=true;g_cc.page=P_MODELS;g_open=false;
    reply=list;reply.cards.assign(5,c);g_cc.search="shirt";
    click(Search);tick();assert(b.open&&b.direct&&!b.busy);
    CcView grid;rows(grid);
    int first=position(Review);
    assert(grid.modelShelf&&first==g_cc.sel&&grid.rows[first].modelTile);
    assert(grid.rows[first+1].pic==52&&grid.rows[first+3].pic==50&&grid.rows[first+4].gx==1);
    assert(model_grid_move(grid.rows,first+2,0,1)==first+4);
    assert(model_grid_move(grid.rows,first+3,0,-1)==first);
    assert(model_grid_move(grid.rows,first,-1,0)==first);
    assert(model_grid_move(grid.rows,first+1,1,0)==first+2);
    assert(model_grid_move(grid.rows,first+4,0,1)==position(Next));
    g_cc.search="different";
    assert(position(Review)<0&&position(Next)<0);
    g_cc.search="shirt";
    b.configured=b.checked=true;b.expiry=std::time(nullptr)+3600;b.page.slotsUsed=8;
    // This PC's own folders decide 8/8, not the search reply's count: with none, the character route stays open.
    click(Review);assert(b.selected==0&&find(Character).value=="Preview full model"&&position(Load)>=0);
    // The owner's eight imported characters (12-19 "why can I only import as clothing"): 8/8 opens a chooser.
    ownerSlots(root);refreshSlots(true);
    assert(find(Character).text=="Import as character"&&find(Character).value=="Choose a slot to free");
    assert(shows("8/8 imported character slots used: Miku-Modmee x3, Trevor x3, Firefighter x2. Import as character lets you choose one to replace."));
    {
        const auto mode=lastMode;
        click(Character);assert(b.choose&&!b.fromLocal&&!b.busy&&lastMode==mode);
        CcView chooser;rows(chooser);
        assert(chooser.modelStatus=="IMPORTED CHARACTERS"&&chooser.modelBack>=0&&chooser.rows[chooser.modelBack].act==Back);
        assert(rowsWith(Slot)==8&&position(PreviewOnly)<0&&shows("Choose a character to replace"));
        assert(shows("8/8 imported character slots used: Miku-Modmee x3, Trevor x3, Firefighter x2."));
        assert(findArg(Slot,0).text=="Miku-Modmee  #0"&&findArg(Slot,0).var=="Copy of #4"&&findArg(Slot,4).modelTile);
        assert(findArg(Slot,5).var=="Test credit"&&findArg(Slot,5).value=="Ready");
        b.asCharacter=true;begin("load");assert(!b.busy&&lastMode==mode);  // 8/8 never starts a character download
        // A loaded character cannot make room now: Remove (frees at the next start) instead of Replace.
        clickArg(Slot,4);assert(b.slot==4&&b.slotLoaded&&position(Replace)<0&&find(Remove).value=="Frees at next game start");
        click(Back);assert(b.choose&&b.slot<0&&g_cc.sel==positionArg(Slot,4));
        clickArg(Slot,7);assert(position(Remove)<0&&find(Replace).text=="Replace with Blue shirt");
        click(Replace);assert(find(Replace).text=="Press again to replace Firefighter  #7"&&fs::is_directory(lib/"7"));
        click(Replace);
        assert(!fs::exists(lib/"7")&&!fs::exists(root/"modmee_character_7.asi")&&backups(root,7)==1);
        assert(g_log.back()=="MODEL slot 7 replaced (moved now), F5 Models: Firefighter removed. Slot 7 is free.");
        assert(b.busy&&lastMode=="load"&&!b.choose&&b.slot<0);  // the freed slot goes straight to the download
        click(Stop);tick();assert(!b.busy&&b.message=="Cancelled.");
    }
    clearSlots(root);refreshSlots(true);
    click(Back);assert(g_cc.sel==first);
    click(Source,1);assert(b.direct&&position(Search)<0&&position(Local)>=0);
    click(Exit);assert(!b.open&&g_open&&g_cc.page==P_WD-3);
    puts("PASS first-class grid, incomplete last row, pointer review, focus and collection return");
    openBrowser();
    assert(position(Login)<0&&position(Logout)<0&&position(Local)>=0);
    click(Account);assert(position(Login)<0&&position(Retry)<0);click(Back);
    g_cc.search="hat";reply=list;click(Search);tick();
    assert(position(Review)==g_cc.sel&&position(Account)>position(Review));
    click(Review);
    assert(position(Character)<0&&position(Load)<0&&position(Local)<0&&position(Login)<0);
    CcRow forged;forged.act=Local;forged.transaction=rev;press(forged,-1);assert(!b.local);
    click(Back);ownerSlots(root);refreshSlots(true);click(Local);
    // A local file at 8/8: the same chooser, plus a preview that keeps every slot.
    assert(find(LocalCharacter).text=="Import as character"&&find(LocalCharacter).value=="Choose a slot to free"&&position(ConfirmLocal)>=0);
    click(LocalCharacter);assert(b.choose&&b.fromLocal&&b.local&&rowsWith(Slot)==8&&find(PreviewOnly).value=="No slot needed");
    clickArg(Slot,5);assert(find(Replace).text=="Replace with your file");click(Back);assert(g_cc.sel==positionArg(Slot,5));
    click(Back);assert(!b.choose&&b.local&&g_cc.sel==position(LocalCharacter));
    click(Back);
    {
        // The Models home lists every imported character, 8/8 too (owner 12-19 02:58: "I cant see them nor delete them").
        CcView home;rows(home);
        assert(shows("Your imported characters   8/8")&&rowsWith(Slot)==8&&home.modelStatus=="8/8 SLOTS USED");
        assert(shows("8/8 imported character slots used: Miku-Modmee x3, Trevor x3, Firefighter x2. Remove one to import another character."));
        assert(positionArg(Slot,0)>position(Review)&&positionArg(Slot,7)<position(Exit));  // under the results, above the way out
        // Not loaded: two presses within 4 s move it to removed\<stamp>-slot5. Nothing is deleted.
        clickArg(Slot,5);
        assert(b.slot==5&&!b.slotLoaded&&position(Replace)<0&&find(Remove).text=="Remove from game"&&find(Remove).value=="Moves it to a backup folder");
        click(Remove);assert(find(Remove).text=="Press again to remove Firefighter  #5"&&fs::is_directory(lib/"5"));
        b.armedUntil=nowMs()-1;click(Remove);  // a late second press only arms again
        assert(find(Remove).text=="Press again to remove Firefighter  #5"&&fs::is_directory(lib/"5"));
        click(Remove);
        assert(!fs::exists(lib/"5")&&!fs::exists(root/"modmee_character_5.asi")&&backups(root,5)==1);
        assert(b.slot<0&&b.message=="Firefighter removed. Slot 5 is free."&&shows(b.message));
        assert(g_log.back()=="MODEL slot 5 removed (moved now), F5 Models: Firefighter removed. Slot 5 is free.");
        // The answer stands under the list's heading, beside the tiles (the top of the page may be scrolled away).
        assert(positionText("Your imported characters   7/8")<positionText(b.message)&&positionText(b.message)<positionArg(Slot,0));
        assert(shows("Your imported characters   7/8")&&rowsWith(Slot)==7&&g_cc.sel==positionArg(Slot,6));
        assert(findArg(Slot,7).text=="Firefighter");  // no longer a duplicate
        // Loaded by the game: the module moves now, the folder at the next game start. Keep undoes it.
        clickArg(Slot,4);assert(b.slotLoaded&&find(Remove).value=="Frees at next game start");
        click(Remove);const auto stale=find(Remove);click(Remove);
        assert(fs::is_regular_file(lib/"4"/"remove-pending.txt")&&!fs::exists(root/"modmee_character_4.asi")&&backups(root,4)==1);
        assert(b.message=="Miku-Modmee removed. Restart the game to free slot 4.");
        assert(g_log.back()=="MODEL slot 4 removed (moves at next start), F5 Models: Miku-Modmee removed. Restart the game to free slot 4.");
        assert(shows("Your imported characters   7/8  \xC2\xB7  2 free after restart")&&shows("1 removed. Restart the game to free its slot."));
        {CcView home;rows(home);assert(home.modelStatus=="7/8 USED  \xC2\xB7  2 FREE AFTER RESTART"&&home.modelWaiting);}
        assert(findArg(Slot,4).value=="Removed \xC2\xB7 frees after restart"&&findArg(Slot,4).modelGone&&findArg(Slot,4).var=="Frees after restart");
        assert(!findArg(Slot,3).modelGone&&g_cc.sel==positionArg(Slot,4));
        press(stale,-1);assert(b.slot<0&&b.message.starts_with("Miku-Modmee"));  // a stale press of the closed view does nothing
        clickArg(Slot,4);assert(position(Remove)<0&&find(Keep).text=="Keep it");
        click(Keep);
        assert(fs::is_regular_file(root/"modmee_character_4.asi")&&!fs::exists(lib/"4"/"remove-pending.txt")&&backups(root,4)==0);
        assert(b.slot==4&&b.message=="Kept Miku-Modmee."&&g_cc.sel==position(Back)&&find(Remove).text=="Remove from game");
        assert(g_log.back()=="MODEL slot 4 kept, F5 Models: Kept Miku-Modmee.");
        click(Back);assert(b.slot<0&&g_cc.sel==positionArg(Slot,4)&&!findArg(Slot,4).modelGone);
        // Never the character being played, never while the converter writes the slot.
        g_playing=6;clickArg(Slot,6);
        assert(position(Remove)<0&&position(Replace)<0&&shows("In use right now. Switch back to your own body to remove it."));
        click(Back);g_playing=-1;
        clickArg(Slot,3);click(Remove);fs::create_directory(lib/".install-3");click(Remove);
        assert(fs::is_directory(lib/"3")&&fs::is_regular_file(root/"modmee_character_3.asi")&&b.slot==3);
        assert(b.message=="The converter is writing slot 3. Try again when it finishes."&&position(Remove)<0);
        assert(g_log.back()=="MODEL slot 3 not removed, F5 Models: The converter is writing slot 3. Try again when it finishes.");
        assert(shows("The converter is writing this slot. It can be changed when it finishes."));
        fs::remove(lib/".install-3");click(Back);
        for(int n:{0,1,2,3,4,6,7})assert(fs::is_directory(lib/std::to_string(n)));  // the others untouched
        // The owner's 12-19 04:59 state: all eight loaded by the game, then Remove on 7, 4, 2 and 1. The page kept "8/8" and
        // "Remove one to import another character" ("I dont think remove worked"); now it says what waits for a restart.
        clearSlots(root);ownerSlots(root);for(auto& h:g_held)h=true;refreshSlots(true);
        const auto logged=g_log.size();
        for(int n:{7,4,2,1}){
            clickArg(Slot,n);assert(b.slot==n&&b.slotLoaded&&find(Remove).value=="Frees at next game start");
            click(Remove);click(Remove);
            assert(b.slot<0&&fs::is_regular_file(lib/std::to_string(n)/"remove-pending.txt")&&g_cc.sel==positionArg(Slot,n));
        }
        assert(g_log.size()==logged+4);
        assert(g_log[logged]=="MODEL slot 7 removed (moves at next start), F5 Models: Firefighter removed. Restart the game to free slot 7.");
        assert(g_log.back()=="MODEL slot 1 removed (moves at next start), F5 Models: Trevor removed. Restart the game to free slot 1.");
        const string waiting="Your imported characters   8/8  \xC2\xB7  4 free after restart";
        {
            CcView home;rows(home);
            assert(home.modelStatus=="8/8 USED  \xC2\xB7  4 FREE AFTER RESTART"&&home.modelWaiting&&rowsWith(Slot)==8);
            assert(shows("4 removed. Restart the game to free their slots, then import.")&&!showsPart("Remove one to import"));
            assert(b.message=="Trevor removed. Restart the game to free slot 1.");
            assert(positionText(waiting)<positionText(b.message)&&positionText(b.message)<positionArg(Slot,0));
            for(int n=0;n<8;++n){
                const auto t=findArg(Slot,n);
                const bool gone=n==1||n==2||n==4||n==7;
                assert(t.modelGone==gone&&(t.var=="Frees after restart")==gone);
            }
        }
        // An open removed character: dimmed, the restart named, Keep (undo) and no second Remove.
        clickArg(Slot,4);
        {
            CcView open;rows(open);
            assert(b.slot==4&&position(Remove)<0&&position(Replace)<0&&find(Keep).text=="Keep it"&&find(Keep).value=="Undo the removal");
            assert(shows("Removed. Restart the game to free this slot. Its files move to modmee_characters\\removed then."));
            assert(shows("Miku-Modmee   /   Removed \xC2\xB7 frees after restart")&&open.modelStatus=="IMPORTED CHARACTERS");
            assert(std::any_of(open.rows.begin(),open.rows.end(),[](const CcRow& r){return r.pic==98&&r.modelGone;}));
        }
        // A forged second Remove is refused and logged; nothing moves.
        CcRow again;again.act=Remove;again.arg=4;again.transaction=rev;
        press(again,-1);again.transaction=rev;press(again,-1);
        assert(b.message=="Slot 4 is already removed. Restart the game to free it."&&b.slot==4);
        assert(g_log.back()=="MODEL slot 4 not removed, F5 Models: Slot 4 is already removed. Restart the game to free it.");
        assert(fs::is_regular_file(lib/"4"/"remove-pending.txt")&&backups(root,4)==1);
        click(Back);assert(b.slot<0&&g_cc.sel==positionArg(Slot,4));
        // Import as character at 8/8 while removals wait: the restart comes first, no push for another Remove.
        click(Local);
        assert(find(LocalCharacter).value=="Slots free after a restart"&&shows("4 removed. Restart the game to free their slots, then import."));
        assert(!showsPart("lets you choose one to replace"));
        click(LocalCharacter);
        {
            CcView pick;rows(pick);
            assert(b.choose&&b.fromLocal&&pick.modelStatus=="8/8 USED  \xC2\xB7  4 FREE AFTER RESTART"&&pick.modelWaiting);
            assert(pick.rows[0].text=="Import after a restart"&&pick.rows[1].text=="4 slots free after a restart. Restart the game, then import your file.");
            assert(!shows("Choose a character to replace")&&!showsPart("Pick one to free")&&!showsPart("Remove one"));
            assert(rowsWith(Slot)==8&&position(PreviewOnly)>=0&&position(Back)<positionArg(Slot,0)&&shows(waiting)&&pick.modelBack==position(Back));
        }
        clickArg(Slot,0);assert(b.slot==0&&b.slotLoaded&&find(Remove).text=="Remove from game");  // still there, not pushed
        click(Back);assert(b.choose&&b.slot<0);
        click(Back);assert(!b.choose&&b.local);
        click(Back);assert(!b.local);
        // Keep one: three wait.
        clickArg(Slot,2);click(Keep);
        assert(b.message=="Kept Miku-Modmee."&&g_log.back()=="MODEL slot 2 kept, F5 Models: Kept Miku-Modmee.");
        click(Back);
        assert(shows("Your imported characters   8/8  \xC2\xB7  3 free after restart")&&shows("3 removed. Restart the game to free their slots, then import."));
        assert(!findArg(Slot,2).modelGone&&fs::is_regular_file(root/"modmee_character_2.asi"));
        // The next game start: nothing has them loaded. The page's first scan moves the three folders and logs it once.
        for(auto& h:g_held)h=false;
        b.swept=false;refreshSlots(true);
        assert(g_log.back()=="MODEL 3 removed slot folder(s) moved to modmee_characters\\removed at game start (F5 Models)");
        for(int n:{1,4,7})assert(!fs::exists(lib/std::to_string(n))&&backups(root,n)==1);
        {
            CcView after;rows(after);
            assert(after.modelStatus=="5/8 SLOTS USED"&&!after.modelWaiting&&shows("Your imported characters   5/8")&&rowsWith(Slot)==5);
            assert(!showsPart("free after restart")&&!showsPart("removed. Restart"));
        }
        puts("PASS 8/8 with four removed (the owner's 12-19 04:59 state): counts, tiles, open slot, chooser, Keep, log lines, sweep");
        // Part 2 GUESS (modmee.ini remove_now=1): the core's retire hook (imported.inc retireSlot) lets a loaded slot go now.
        {
            namespace sl=mgs::models::slots;
            static int asks=0,retires=0;static bool letGo=true;
            sl::retire=[](int n,bool now){(now?retires:asks)++;return n>=0&&n<8&&g_held[n]&&letGo;};
            clearSlots(root);ownerSlots(root);for(auto& h:g_held)h=true;refreshSlots(true);
            clickArg(Slot,5);
            assert(b.slot==5&&!b.slotLoaded&&find(Remove).value=="Moves it to a backup folder"&&asks>0&&retires==0);
            click(Remove);click(Remove);
            assert(b.slot<0&&!fs::exists(lib/"5")&&!fs::exists(root/"modmee_character_5.asi")&&backups(root,5)==1&&retires==1);
            assert(b.message=="Firefighter removed. Slot 5 is free.");
            assert(g_log.back()=="MODEL slot 5 removed (module retired, moved now), F5 Models: Firefighter removed. Slot 5 is free.");
            assert(shows("Your imported characters   7/8")&&!showsPart("free after restart"));
            {CcView home;rows(home);assert(home.modelStatus=="7/8 SLOTS USED"&&!home.modelWaiting&&rowsWith(Slot)==7);}
            // The module says no (in use, old build): the old next-start path, nothing claimed.
            letGo=false;
            clickArg(Slot,7);assert(b.slot==7&&b.slotLoaded&&find(Remove).value=="Frees at next game start");
            click(Remove);click(Remove);
            assert(fs::is_regular_file(lib/"7"/"remove-pending.txt")&&!fs::exists(root/"modmee_character_7.asi")&&backups(root,7)==1);
            assert(b.message=="Firefighter removed. Restart the game to free slot 7.");
            assert(g_log.back()=="MODEL slot 7 removed (moves at next start), F5 Models: Firefighter removed. Restart the game to free slot 7.");
            // Never asks a slot in use: refused first, files untouched.
            letGo=true;g_playing=3;
            const int before=retires;
            const auto busy=sl::remove(root,3,sl::stampNow());
            assert(busy.outcome==sl::Outcome::Refused&&!busy.retired&&retires==before);
            assert(fs::is_directory(lib/"3")&&fs::is_regular_file(root/"modmee_character_3.asi"));
            g_playing=-1;
            const auto direct=sl::remove(root,6,sl::stampNow());
            assert(direct.outcome==sl::Outcome::Freed&&direct.retired&&retires==before+1&&!fs::exists(lib/"6"));
            // Not loaded: moved like before, the module is never asked.
            g_held[0]=false;
            const auto plain=sl::remove(root,0,sl::stampNow());
            assert(plain.outcome==sl::Outcome::Freed&&!plain.retired&&retires==before+1&&!fs::exists(lib/"0"));
            sl::retire=nullptr;
            refreshSlots(true);
            puts("PASS remove_now GUESS (retire stub): loaded slot freed now + logged retired, stub false -> pending, busy refused untouched, unloaded never asks");
        }
    }
    clearSlots(root);refreshSlots(true);
    click(Source,1);
    assert(position(Local)>=0&&position(Search)<0&&position(Login)<0);
    click(Account);assert(position(Login)<0&&position(Retry)<0);click(Back);
    click(Exit);g_host.configured=true;openBrowser();
    tick();assert(lastMode=="session");failure="models";tick();
    assert(!b.expiry&&position(Login)>=0&&position(Logout)<0);
    g_cc.search="bag";reply=list;click(Search);tick();click(Review);
    assert(position(Login)>=0&&position(Load)<0);
    auto loginButton=find(Login);
    click(Login);assert(lastMode=="login"&&b.busy&&position(Stop)>=0);
    click(Stop);assert(runner.cancelled);tick();assert(!b.expiry&&!b.busy&&b.message=="Cancelled.");
    press(loginButton,-1);assert(!b.busy);
    for(string error:{"Sign-in expired. Try again.","Sign-in declined. Try again.","Network unavailable."}){
        click(Login);status=2;failure=error;tick();
        assert(position(Retry)<0&&!b.expiry&&b.message==error&&position(Login)>=0);
    }
    auto success="models until "+std::to_string(std::time(nullptr)+3600);
    click(Login);status=1;failure=success;tick();
    assert(position(Login)<0&&position(Logout)>=0&&position(Load)>=0);
    assert(b.selected==0&&b.page.cards[0].id==c.id&&g_cc.search=="bag");
    click(Logout);assert(lastMode=="logout");tick();
    assert(!b.expiry&&b.selected==0&&position(Login)>=0&&position(Load)<0&&g_cc.search=="bag");
    click(Login);tick();b.expiry=std::time(nullptr)-1;tick();
    assert(!b.expiry&&position(Login)>=0&&b.selected==0);
    click(Login);tick();click(Load);status=2;failure="Session expired. Sign in again.";tick();
    assert(!b.expiry&&position(Login)>=0&&b.selected==0);
    click(Back);click(Source,1);status=1;failure=success;tick();tick();
    assert(b.expiry&&position(Search)>=0&&position(Logout)>=0);
    b.page=avatars;b.preview=avatar.cards[0].photo;click(Logout);tick();
    assert(!b.preview&&b.page.cards.empty()&&position(Search)<0);
    click(Login);tick();assert(position(Search)>=0&&position(Login)<0);
    click(Preset,0);failure="Network unavailable.";
    status=1;click(Search);
    puts("PASS explicit login, cancel, retry guards, restored session, expiry, sign-out, unchanged selection and Hub purge");
    puts("PASS anonymous search focus and local routes, hidden missing setup, no retry on sign-in or configuration");
    assert(b.busy&&b.hub);click(Stop);assert(cancelled);tick();assert(!b.busy);
    assert(position(Retry)<0);click(Search);status=2;tick();assert(!b.message.empty());
    status=1;reply=avatars;click(Retry);tick();
    auto old=find(Review);
    click(Next);tick();press(old,-1);assert(b.selected<0);click(Prev);tick();
    click(Review);reply=avatar;click(Load);tick();assert(b.preview&&!g_studio.fitted);
    click(Back);click(Source,0);failure=success;tick();tick();reply=list;click(Preset,1);click(Search);tick();
    click(Review);reply=imported;click(Load);tick();assert(!b.open&&g_studio.run==ui::Run::Inspect);
    g_studio.tick();assert(g_studio.page==ui::Page::Meshes);
    auto plan=parse_plan(g_studio.plan.text());
    assert(plan.source==glb&&plan.credit.find(c.source)!=string::npos);
    auto fitResult=pipe::fit(plan,root,{});
    pipe::write_fit(fitResult,g_studio.job());
    auto e=lib::save(root,plan,g_studio.job(),std::nullopt);
    auto saved=lib::list(root,2);
    assert(saved.size()==1&&saved[0].ok&&saved[0].credit==plan.credit);
    assert(read_text(saved[0].dir/"CREDIT.txt",4096).find("CC Attribution")!=string::npos);
    g_studio.press(ui::Back,0);
    g_studio.saved=saved;g_studio.press(ui::Edit,0);
    assert(g_studio.plan.credit==plan.credit&&g_studio.page==ui::Page::Adjust);
    g_studio.press(ui::Back,0);
    openBrowser();click(Source,1);click(Local);click(ConfirmLocal);
    bool picked=false;
    for(size_t i=0;i<g_studio.items.size();++i)if(g_studio.items[i].name=="avatar.vrm"){
        g_studio.press(ui::Item,int(i));picked=true;break;
    }
    assert(picked);g_studio.tick();
    assert(g_studio.page==ui::Page::Meshes&&g_studio.plan.credit.starts_with("Local file")&&g_studio.plan.parts.empty()&&g_studio.plan.credit.find("Test Creator")!=string::npos);
    g_studio.press(ui::PartToggle,0);assert(g_studio.plan.parts.size()==1);
    g_studio.press(ui::AvatarReview,0);
    assert(g_studio.page==ui::Page::Avatar);
    g_studio.press(ui::AvatarNew,0);assert(g_host.avatarJob);
    g_host.leadId=1;
    g_studio.tick();assert(g_studio.page==ui::Page::Home&&g_studio.note.find("New slot saved")!=string::npos);
    g_host.leadId=2;g_studio.tick();
    puts("PASS lead change during conversion completes and preserves the new slot");
    puts("PASS local-only VRM handoff to new character job");
    g_host.avatarJob=false;
    openBrowser();failure=success;tick();tick();click(Category,1);assert(g_cc.search=="Rigged character"&&g_cc.sel==position(Search));
    click(Preset,1);assert(g_cc.search=="Humanoid"&&g_cc.sel==position(Search));
    click(Sort,1);assert(b.sort==1&&g_cc.sel==position(Search));
    reply=list;click(Search);tick();click(Review);reply=imported;click(Character);tick();g_studio.tick();
    assert(g_studio.page==ui::Page::Avatar&&g_studio.plan.credit.find(c.source)!=string::npos);
    auto count=g_studio.inspected.parts[0].triangles;
    // Above 65,535 triangles the converter brings a model down, so only its memory limit stops one here.
    g_studio.inspected.parts[0].triangles=int(mgs::src::CHARACTER_TRIANGLES)+1;
    g_studio.press(ui::AvatarNew,0);assert(!g_host.avatarJob);
    g_studio.inspected.parts[0].triangles=count;
    g_studio.inspected.notes.push_back("Character slots 8/8 in use or reserved.");
    g_studio.press(ui::AvatarNew,0);assert(!g_host.avatarJob);
    g_studio.inspected.notes.pop_back();
    g_host.ready=false;g_studio.press(ui::AvatarNew,0);assert(!g_host.avatarJob);
    g_host.ready=true;g_studio.press(ui::AvatarNew,0);assert(g_host.avatarJob);
    g_studio.press(ui::Cancel,0);assert(!g_host.working&&g_studio.page==ui::Page::Avatar);
    g_studio.press(ui::AvatarNew,0);g_studio.tick();assert(g_studio.page==ui::Page::Home);
    // 8/8 with a local file: Preview only opens the same full-model preview and keeps every slot.
    ownerSlots(root);
    openBrowser();click(Local);click(LocalCharacter);assert(b.choose&&b.fromLocal);
    click(PreviewOnly);assert(!b.open&&g_open&&g_studio.page==ui::Page::Browse);
    for(int n=0;n<8;++n)assert(fs::is_directory(lib/std::to_string(n))&&fs::is_regular_file(root/("modmee_character_"+std::to_string(n)+".asi")));
    g_studio.press(ui::Back,0);assert(g_studio.page==ui::Page::Home);
    clearSlots(root);
    openBrowser();click(Local);click(LocalCharacter);assert(!b.open);
    for(size_t i=0;i<g_studio.items.size();++i)if(g_studio.items[i].name=="shirt.glb"){
        g_studio.press(ui::Item,int(i));break;
    }
    g_studio.tick();assert(g_studio.page==ui::Page::Avatar);
    puts("PASS independent local import only, no listing file handoff or setup");
    puts("PASS Sketchfab and local full character routes, host gate, cancel and retry");
    puts("PASS F5 presets, stale clicks, cancel, retry, paging, inspect, fitting, saved credit, edit and local VRM mesh choice");
    puts("PASS 8/8 imported characters: chooser for Sketchfab and local files, Replace frees an unloaded slot and imports, Preview only");
    puts("PASS Models home lists every imported character with names, copies and credit; Remove twice, pending at next start, Keep, refusals");
    panel::browser::shutdown();
}

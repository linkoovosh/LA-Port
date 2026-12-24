// SPDX-License-Identifier: GPL-3.0-or-later
// Built only into modmee_online.exe (online_main.cpp), never into the converter. No browser profile,
// passwords, provider response bodies or access tokens are exposed to the editor or its logs.
// Sketchfab sign-in uses Modmee's own browser window (websession.hpp): the player's
// login cookie stays inside that window's profile and is only used by the page itself.
#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#include <wincred.h>
#include <shellapi.h>
#include <bcrypt.h>
#include <wincodec.h>
#include <wrl/client.h>
#include "service.hpp"
#include "oauth.hpp"
#include "wire.hpp"
#include "websession.hpp"
#pragma comment(lib,"ws2_32.lib")
#pragma comment(lib,"winhttp.lib")
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"bcrypt.lib")

namespace mgs::models {
namespace {
// Signing in through the player's own browser needs a verified app registration (registration.hpp). While there is
// none, the parts only that way uses - the loopback listener, the Credential Manager entry, opening the browser - are
// not built into the program at all. tests/model_browser.cpp still compiles and runs the listener.
constexpr bool AppSignIn=registration(false).enabled()||registration(true).enabled();
std::wstring wide(const string& s){return {s.begin(),s.end()};}
string nonce(){
    unsigned char data[32];
    if(BCryptGenRandom(nullptr,data,sizeof data,BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)fail("Cannot start sign-in.");
    return sha256_hex(data,sizeof data);
}
struct Socket{
    SOCKET s;
    ~Socket(){if(s!=INVALID_SOCKET)closesocket(s);}
};
struct Sockets {
    Sockets(){WSADATA w{};if(WSAStartup(MAKEWORD(2,2),&w))fail("Local sign-in unavailable.");}
    ~Sockets(){WSACleanup();}
};
void respond(SOCKET s){
    string body="<!doctype html><title>Modmee</title><body>Return to Modmee to check sign-in."
        "<script>history.replaceState(null,'','/')</script>";
    string r="HTTP/1.1 200 OK\r\nConnection: close\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\n"
        "Content-Type: text/html; charset=utf-8\r\nContent-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; frame-ancestors 'none'\r\n"
        "Content-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;
    send(s,r.data(),int(r.size()),0);
}
template<class Launch>
string receiveForm(bool hub,SignIn& tx,Launch launch,ULONGLONG end){
    Sockets init;
    Socket server{socket(AF_INET,SOCK_STREAM,IPPROTO_TCP)};
    sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(49637);addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    BOOL on=TRUE;
    if(server.s==INVALID_SOCKET||setsockopt(server.s,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char*)&on,sizeof on)||
        bind(server.s,(sockaddr*)&addr,sizeof addr)||listen(server.s,4))fail("Sign-in port 49637 unavailable.");
    launch(tx.url());
    while(GetTickCount64()<end){
        fd_set f;FD_ZERO(&f);FD_SET(server.s,&f);timeval tv{1,0};
        const int ready=select(0,&f,nullptr,nullptr,&tv);
        if(ready==SOCKET_ERROR)fail("Local sign-in unavailable.");
        if(!ready)continue;
        sockaddr_in source{};int len=sizeof source;
        Socket peer{accept(server.s,(sockaddr*)&source,&len)};
        if(peer.s==INVALID_SOCKET||source.sin_family!=AF_INET||source.sin_addr.s_addr!=htonl(INADDR_LOOPBACK))continue;
        DWORD ms=1000;
        if(setsockopt(peer.s,SOL_SOCKET,SO_RCVTIMEO,(char*)&ms,sizeof ms)||
           setsockopt(peer.s,SOL_SOCKET,SO_SNDTIMEO,(char*)&ms,sizeof ms))continue;
        string req;
        const auto until=std::min(end,GetTickCount64()+3000);
        while(req.size()<12288&&GetTickCount64()<until){
            char buf[2048];int n=recv(peer.s,buf,sizeof buf,0);
            if(n<=0)break;
            req.append(buf,n);
            if(req.find("\r\n\r\n")==string::npos)continue;
            string query;
            try{query=callbackQuery(hub,req);}catch(const Error&){break;}
            respond(peer.s);
            if(GetTickCount64()>=end)break;
            return tx.exchangeForm(query);
        }
    }
    fail("Sign-in expired. Try again.");
}
struct Http{
    HINTERNET h;
    ~Http(){if(h)WinHttpCloseHandle(h);}
};
string request(const string& url,size_t limit,const string& method,const string& form,
               bool api,bool hub,const string& bearer,bool location=false){
    auto name=host(url);
    const bool exchange=api&&method=="POST"&&!form.empty()&&bearer.empty()&&!location&&url==tokenEndpoint(hub);
    if(name.empty()||(api && !exchange && name!=(hub?"hub.vroid.com":"api.sketchfab.com"))||
       (!api&&(!bearer.empty()||!form.empty()||method!="GET"||!cdn(url,hub,limit==gtafits::maxImage))))
        fail("Invalid provider URL.");
    Http session{WinHttpOpen(L"Modmee/0.40 Browser",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0)};
    if(!session.h||!WinHttpSetTimeouts(session.h,5000,5000,8000,10000))fail("Network unavailable.");
    Http server{WinHttpConnect(session.h,wide(name).c_str(),443,0)};
    if(!server.h)fail("Could not connect to provider.");
    Http call{WinHttpOpenRequest(server.h,wide(method).c_str(),wide(url.substr(name.size()+8)).c_str(),nullptr,nullptr,nullptr,
                               WINHTTP_FLAG_SECURE|WINHTTP_FLAG_ESCAPE_DISABLE|WINHTTP_FLAG_REFRESH)};
    DWORD disable=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    if(!call.h||!WinHttpSetOption(call.h,WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof disable))fail("Secure request unavailable.");
    string headers="Cache-Control: no-store\r\n";
    if(api&&hub)headers+="X-Api-Version: 11\r\n";
    if(!bearer.empty()){
        if(bearer.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~+/=")!=string::npos)
            fail("Sign in again.");
        headers+="Authorization: Bearer "+bearer+"\r\n";
    }
    if(!form.empty())headers+="Content-Type: application/x-www-form-urlencoded\r\n";
    if(!WinHttpSendRequest(call.h,wide(headers).c_str(),DWORD(-1),form.empty()?nullptr:(void*)form.data(),
                           DWORD(form.size()),DWORD(form.size()),0)||!WinHttpReceiveResponse(call.h,nullptr))
        fail("Provider connection failed. Check your network and retry.");
    DWORD code=0,n=sizeof code;
    if(!WinHttpQueryHeaders(call.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&n,nullptr))fail("No HTTP status.");
    if(code==429)fail("Rate limit reached. Wait a few minutes before retrying.");
    if(exchange&&code!=200)fail("Sign-in failed. Try again.");
    if(code==401&&!bearer.empty())fail("Session expired. Sign in again.");
    if(code==401||code==403)fail("Access denied. Check permissions.");
    if(location&&code==302){
        wchar_t to[8193];n=sizeof to;
        if(!WinHttpQueryHeaders(call.h,WINHTTP_QUERY_LOCATION,nullptr,to,&n,nullptr))fail("Missing signed delivery address.");
        std::wstring w(to,n/sizeof(wchar_t));
        string address;
        for(auto c:w){
            if(c>126)fail("Invalid signed address.");
            address+=char(c);
        }
        return address;
    }
    if(location||code<200||code>=300)fail("Provider returned HTTP "+std::to_string(code)+".");
    string result;
    auto end=GetTickCount64()+(limit==MaxModel?600000:15000);
    for(;;){
        char buf[32768];DWORD got=0;
        if(GetTickCount64()>end||!WinHttpReadData(call.h,buf,sizeof buf,&got))fail("Incomplete response. Retry.");
        if(!got)break;
        if(result.size()+got>limit)fail("Provider response exceeds the size limit.");
        result.append(buf,got);
    }
    return result;
}
struct WindowsSession{
    std::wstring target;
    explicit WindowsSession(bool hub,Registration app){
        // Deliberately distinct from T2 implicit and confidential-client sessions.
        target=L"Modmee.PKCE."+wide(sha256_hex(redirect(hub)+"\n"+string(app.client)+"\n"+string(app.scope)));
    }
    void erase(){
        if(!CredDeleteW(target.c_str(),CRED_TYPE_GENERIC,0)&&GetLastError()!=ERROR_NOT_FOUND)
            fail("Could not sign out on this PC.");
    }
    string read(){
        PCREDENTIALW c=nullptr;
        if(!CredReadW(target.c_str(),CRED_TYPE_GENERIC,0,&c)){
            if(GetLastError()==ERROR_NOT_FOUND)return {};
            fail("Windows Credential Manager unavailable.");
        }
        string blob;
        if(c->CredentialBlobSize){
            if(c->Persist==CRED_PERSIST_SESSION)
                blob.assign((const char*)c->CredentialBlob,c->CredentialBlobSize);
            SecureZeroMemory(c->CredentialBlob,c->CredentialBlobSize);
        }
        CredFree(c);
        return blob;
    }
    void write(string blob){
        if(blob.empty()||blob.size()>CRED_MAX_CREDENTIAL_BLOB_SIZE)fail("Invalid sign-in response.");
        CREDENTIALW c{};c.Type=CRED_TYPE_GENERIC;c.Persist=CRED_PERSIST_SESSION;
        c.TargetName=target.data();
        c.CredentialBlob=(BYTE*)blob.data();c.CredentialBlobSize=DWORD(blob.size());
        auto ok=CredWriteW(&c,0);
        SecureZeroMemory(blob.data(),blob.size());
        if(!ok)fail("Windows Credential Manager unavailable.");
    }
};
// Sketchfab in Modmee's own window. F5 only needs to know that a sign-in happened; this
// file holds no cookie, token or password. A download that the site refuses clears it.
constexpr long long WebDays=30;
web::Options webOptions(){
    web::Options o;
    o.profile=web::defaultProfile();
    return o;
}
struct WebMarker{
    fs::path file=web::defaultProfile()/L"modmee-signed-in.txt";
    long long until()const{
        std::error_code ec;
        if(is_link(file)||!fs::is_regular_file(file,ec))return 0;
        try{
            auto t=read_text(file,256);
            if(!t.starts_with("until "))return 0;
            const long long v=std::strtoll(t.c_str()+6,nullptr,10);
            return v>std::time(nullptr)?v:0;
        }catch(const Error&){return 0;}
    }
    long long write()const{
        const long long v=std::time(nullptr)+WebDays*86400;
        std::error_code ec;
        fs::create_directories(file.parent_path(),ec);
        if(ec||is_link(file.parent_path())||is_link(file))fail("Could not save the sign-in on this PC.");
        write_text_atomic(file,"until "+std::to_string(v)+"\n");
        return v;
    }
    void erase()const{std::error_code ec;fs::remove(file,ec);}
};
struct Client:Transport{
    bool isHub,inWindow;
    Registration app;
    string token;
    explicit Client(bool hub):isHub(hub),inWindow(!hub),app(registration(hub)){}
    void configured(){
        if(inWindow)return; // the player's own login in Modmee's window: no app registration needed
        if(!app.enabled())fail("Sign-in unavailable in this build.");
    }
    void authorize(bool hub)override{
        if(hub!=isHub)fail("Invalid provider.");
        if(inWindow){
            if(!WebMarker().until())fail("Session expired. Sign in again.");
            return;
        }
        configured();
        if constexpr(AppSignIn){
            WindowsSession session(isHub,app);
            token=currentGrant(session,std::time(nullptr)).bearer;
        }
        if(token.empty())fail("Session expired. Sign in again.");
    }
    long long login(const Job& job){
        configured();
        // Only the interactive editor has the private acknowledgement pipe.
        HANDLE input=GetStdHandle(STD_INPUT_HANDLE);
        if(GetFileType(input)!=FILE_TYPE_PIPE||GetFileType(GetStdHandle(STD_OUTPUT_HANDLE))!=FILE_TYPE_PIPE)fail("Start sign-in from Models.");
        for(auto h:{input,GetStdHandle(STD_OUTPUT_HANDLE),GetStdHandle(STD_ERROR_HANDLE)})
            if(!SetHandleInformation(h,HANDLE_FLAG_INHERIT,0))fail("Cannot start sign-in.");
        if(inWindow){
            const auto o=webOptions();
            (void)web::signIn(o); // the player signs in on sketchfab.com in Modmee's window
            job.step(95,"Finishing sign-in");
            char ack=0;DWORD got=0;
            if(!(ReadFile(input,&ack,1,&got,nullptr)&&got==1&&ack=='1')){
                // Cancelled in F5 after the site accepted the login: do not keep it.
                try{(void)web::signOut(o);}catch(...){}
                WebMarker().erase();
                fail("Sign-in cancelled.");
            }
            return WebMarker().write();
        }
        if constexpr(AppSignIn){
            WindowsSession session(isHub,app);
            SignIn tx(isHub,app,nonce(),nonce());
            auto form=receiveForm(isHub,tx,[](const string& url){
                if((INT_PTR)ShellExecuteW(nullptr,L"open",wide(url).c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
                    fail("Could not open your browser.");
            },GetTickCount64()+120000);
            job.step(70,"Checking sign-in");
            return finishGrant(app,session,[&]{
                return request(tokenEndpoint(isHub),65536,"POST",form,true,isHub,{});
            },[&]{
                // Cancel or loss of the parent before acknowledgement cannot write a session.
                job.step(95,"Finishing sign-in");
                char ack=0;DWORD got=0;
                return ReadFile(input,&ack,1,&got,nullptr)&&got==1&&ack=='1';
            });
        }else fail("Sign-in unavailable in this build.");
    }
    // Until when the player is signed in on this PC; 0 = not signed in.
    long long signedIn()const{
        if(inWindow)return WebMarker().until();
        if constexpr(AppSignIn){
            WindowsSession session(isHub,app);
            return currentGrant(session,std::time(nullptr)).until;
        }else return 0;
    }
    void signOut()const{
        if(inWindow){
            const bool cleared=web::signOut(webOptions());
            WebMarker().erase();
            if(!cleared)fail("Could not sign out on this PC.");
        }
        else if constexpr(AppSignIn)WindowsSession(isHub,app).erase();
    }
    // Requests that need the player's login run inside Modmee's signed-in window. The answers hold
    // the site's download choices or a short-lived signed file address, never a cookie.
    string webFetch(const std::vector<string>& paths,size_t limit){
        WebMarker mark;
        if(!mark.until())fail("Session expired. Sign in again.");
        const auto replies=web::fetchAll(webOptions(),paths,limit,true);
        const auto r=web::pick(replies);
        if(r.status==200){(void)mark.write();return r.body;}
        if(r.status==429)fail("Rate limit reached. Wait a few minutes before retrying.");
        if(r.status==401){
            for(const auto& x:replies)
                if(x.path=="me"&&x.status==200)fail("Sketchfab did not accept this login for downloads. Sign out, sign in again and retry.");
            mark.erase();
            fail("Session expired. Sign in again.");
        }
        if(r.status==403)fail("Sketchfab refused this download. The model may no longer be downloadable.");
        if(r.status==404)fail("Model not found. Search again.");
        if(r.status==0)fail("Provider connection failed. Check your network and retry.");
        fail("Provider returned HTTP "+std::to_string(r.status)+".");
    }
    string webDownload(const string& path){
        const string id=path.substr(11,path.size()-11-9);
        if(!ident(id,false))fail("Invalid model selection.");
        return webFetch({"/v3/models/"+id+"/download","/i/models/"+id+"/download",
            "https://api.sketchfab.com/v3/models/"+id+"/download"},2<<20);
    }
    string api(bool hub,string path,string method,string form)override{
        if(hub!=isHub)fail("Invalid provider.");
        // The site's same-site archive address (delivery.hpp: exactly one model, one archive type).
        if(inWindow&&method=="GET"&&form.empty()&&delivery::archivePath(path))
            return webFetch({path},64<<10);
        if(!path.starts_with(hub?"/api/":"/v3/"))fail("Invalid provider.");
        if(inWindow&&method=="GET"&&form.empty()&&path.starts_with("/v3/models/")&&path.ends_with("/download"))
            return webDownload(path);
        const string url=(hub?"https://hub.vroid.com":"https://api.sketchfab.com")+path;
        const bool location=hub&&path.ends_with("/download");
        if constexpr(AppSignIn){
            try{return request(url,2<<20,method,form,true,hub,token,location);}
            catch(const Error& e){
                if(string(e.what())=="Session expired. Sign in again.")WindowsSession(hub,app).erase();
                throw;
            }
        }else return request(url,2<<20,method,form,true,hub,token,location);
    }
    string bytes(string url,size_t limit)override{return request(url,limit,"GET",{},false,isHub,{});}
    gtafits::Picture thumbnail(string data)override;
};
using Microsoft::WRL::ComPtr;
using gtafits::Photo;
using gtafits::maxImage;
gtafits::Picture Client::thumbnail(string data){
#include "thumbnail.inc"
}
} // namespace
int runWindows(const std::map<string,string>& opts){
    try{
        CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        auto get=[&](string key){auto i=opts.find(key);return i==opts.end()?string{}:i->second;};
        if(get("--provider")!="sf"&&get("--provider")!="hub")fail("Invalid provider.");
        bool hub=get("--provider")=="hub";
        Client net(hub);
        auto mode=get("--mode");
        Job job;
        job.progress=[](int n,const string& s){printf("PROGRESS %d %s\n",n,s.c_str());fflush(stdout);};
        Page p;
        long long until=0;
        if(mode=="login"){
            net.configured();
            job.step(10,net.inWindow?"Sign in to Sketchfab in the Modmee window":"Complete sign-in in your browser");
            until=net.login(job);
        }
        else if(mode=="session"){
            net.configured();
            until=net.signedIn();
        }
        else if(mode=="logout"){
            net.configured();
            net.signOut();
        }
        else if(mode=="search"){
            p=browse(net,hub,get("--query"),atoi(get("--sort").c_str()),get("--cursor"),job);
            if(!hub)p.slotsUsed=occupiedSlots(from_u8(get("--plugins")));
        }
        else if(mode=="load")p=acquire(net,hub,get("--id"),get("--check"),from_u8(get("--plugins")),job);
        else fail("Unknown model browser action.");
        sendPage(p,[](const string& line){puts(line.c_str());});
        if(until)printf("OK models until %lld\n",until);
        else puts("OK models");
        return 0;
    }catch(const Error& e){
        string message=clean(e.what(),200);
        printf("FAIL %s\n",message.c_str());
    }catch(...){puts("FAIL Could not complete the request.");}
    return 1;
}
} // namespace mgs::models

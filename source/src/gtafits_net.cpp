#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <thread>
#ifdef GTAFITS_OFFLINE
#include <fstream>
#endif
#include "gtafits.hpp"
#pragma comment(lib,"winhttp.lib")
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")

namespace gtafits {
namespace {
using Microsoft::WRL::ComPtr;
// One background worker, only the latest request can publish. All handles
// belong to it. The plugin joins it before the loader unloads this DLL.
std::atomic<uint64_t> generation{};
std::thread worker;
std::mutex lock;
std::condition_variable wake;
Job pending;
bool queued=false,quit=false;
std::vector<Result> ready;
struct Internet {
    HINTERNET h;
    ~Internet(){if(h)WinHttpCloseHandle(h);}
};
std::string fetch(uint64_t stamp,const Job& j,const std::string& file={}) {
    const bool photo=!file.empty();
    const size_t limit=photo?maxImage:maxHtml;
    std::string url;
    if(photo && imageName(file))url="/gta6/comps/"+file;
    else if(photo)return {};
    else if(digits(j.id))url="/outfit/"+j.id;
    else if(j.id.empty() && j.filter>=0 && j.filter<=2)
        url=j.filter==0?"/":j.filter==1?"/outfits/jason":"/outfits/lucia";
    else return {};
#ifdef GTAFITS_OFFLINE
    std::string filename=photo?file:!j.id.empty()?j.id+".public":j.filter==0?"list.public":j.filter==1?"listoutfits-jason.public":"listoutfits-lucia.public";
    std::ifstream fixture(filename,std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(fixture),{});
    return bytes.size()<=limit?bytes:std::string{};
#else
    auto deadline=GetTickCount64()+(photo?6500:9000);
    auto stopped=[&]{return generation!=stamp||GetTickCount64()>=deadline;};
    if(stopped())return {};
    Internet session{WinHttpOpen(L"Modmee/0.42.4 GTAFits outfit reader",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,0)};
    if(!session.h||!WinHttpSetTimeouts(session.h,2000,2500,2000,3000))return {};
    Internet server{WinHttpConnect(session.h,photo?L"cdn.gtafits.com":L"gtafits.com",INTERNET_DEFAULT_HTTPS_PORT,0)};
    if(!server.h)return {};
    std::wstring path(url.begin(),url.end());
    Internet req{WinHttpOpenRequest(server.h,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
    DWORD off=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if(!req.h || !WinHttpSetOption(req.h,WINHTTP_OPTION_DISABLE_FEATURE,&off,sizeof off) ||
       !WinHttpSetOption(req.h,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof policy) || stopped() ||
       !WinHttpSendRequest(req.h,photo?L"Accept: image/jpeg,image/png,image/webp":L"Accept: text/html",-1L,nullptr,0,0,0) ||
       stopped()||!WinHttpReceiveResponse(req.h,nullptr))return {};
    DWORD code=0,n=sizeof code;
    if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&n,nullptr)||code!=200)return {};
    wchar_t type[96]{}; n=sizeof type;
    if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_CONTENT_TYPE,nullptr,type,&n,nullptr))return {};
    std::wstring_view mime(type);mime=mime.substr(0,mime.find(L';'));
    if(photo?(mime!=L"image/jpeg"&&mime!=L"image/png"&&mime!=L"image/webp"):mime!=L"text/html")return {};
    DWORD length=0;n=sizeof length;
    bool known=WinHttpQueryHeaders(req.h,WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&length,&n,nullptr)!=0;
    if(known && length>limit)return {};
    std::string body;
    while(!stopped()) {
        char chunk[16384];
        DWORD got=0;
        if(!WinHttpReadData(req.h,chunk,sizeof chunk,&got)||body.size()+got>limit)return {};
        if(!got)return known&&body.size()!=length?std::string{}:body;
        body.append(chunk,got);
    }
    return {};
#endif
}
Picture decode(std::string data) {
#include "models/thumbnail.inc"
}
void run(){
    HRESULT co=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    for(;;) {
        Job j; uint64_t stamp;
        {
            std::unique_lock guard(lock);
            wake.wait(guard,[]{return quit||queued;});
            if(quit)break;
            j=std::move(pending);queued=false;stamp=generation.load();
        }
        auto send=[&](Result r){std::lock_guard guard(lock);if(stamp==generation)ready.push_back(std::move(r));};
        try {
            if(!j.photos.empty()){
                auto until=GetTickCount64()+24000;
                for(auto& c:j.photos) {
                    if(generation!=stamp||GetTickCount64()>=until||FAILED(co))break;
                    if(c.file.empty()||c.photo)continue;
                    auto bytes=fetch(stamp,j,c.file);
                    if(generation!=stamp)break;
                    Result r;r.photoId=c.id;r.photo=decode(std::move(bytes));if(r.photo)send(std::move(r));
                }
            } else {
                auto s=fetch(stamp,j);
                Result r;
                if(s.empty())r.error="GTAFits unavailable. Check the connection or retry.";
                else if(!j.id.empty()){
                    r.outfit=parse(s,j.id);
                    if(!r.outfit.lead)r.error="No complete item list and lead found. Nothing applied.";
                } else {
                    r.cards=listing(s,j.filter);
                    if(r.cards.empty())r.error="No public outfits found. Try a different list.";
                }
                send(std::move(r));
            }
        }catch(...){if(j.photos.empty()){Result r;r.error="Could not read GTAFits.";send(std::move(r));}}
    }
    if(SUCCEEDED(co))CoUninitialize();
}
}
void cancel(){std::lock_guard guard(lock);++generation;queued=false;ready.clear();pending={};}
bool start(Job j){
    cancel();
    if(j.photos.size()>pageSize)return false;
    std::lock_guard guard(lock);
    try{if(!worker.joinable()){quit=false;worker=std::thread(run);}}
    catch(...){return false;}
    pending=std::move(j);queued=true;wake.notify_one();return true;
}
bool poll(Result& r){
    std::lock_guard guard(lock);
    if(ready.empty())return false;
    r=std::move(ready.back());ready.pop_back();return true;
}
void shutdown(){
    cancel();
    {std::lock_guard guard(lock);quit=true;wake.notify_one();}
    if(worker.joinable())worker.join();
}
}

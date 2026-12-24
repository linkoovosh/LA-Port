// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "catalog.hpp"
#include "registration.hpp"
namespace mgs::models {
inline string challenge(const string& verifier){
    constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    string hex=sha256_hex(verifier),out;
    unsigned bits=0,acc=0;
    for(char c:hex){
        acc=(acc<<4)|(c>'9'?c-'a'+10:c-'0');bits+=4;
        if(bits>=6){bits-=6;out+=alphabet[(acc>>bits)&63];}
    }
    if(bits)out+=alphabet[(acc<<(6-bits))&63];
    return out;
}
inline string callbackPath(bool hub){return hub?"/modmee/vroid":"/modmee/sketchfab";}
inline string redirect(bool hub){return "http://127.0.0.1:49637"+callbackPath(hub);}
inline string tokenEndpoint(bool hub){
    return hub?"https://hub.vroid.com/oauth/token":"https://sketchfab.com/oauth2/token/";
}
inline bool tokenChars(const string& value){
    return !value.empty()&&value.size()<=2000&&
        value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~+/=")==string::npos;
}
// Accept only a complete bodyless origin-form request on the registered route.
// Other browser traffic cannot finish the transaction. Never reflect input.
inline string callbackQuery(bool hub,const string& request){
    constexpr auto invalid="Invalid sign-in callback.";
    const string prefix="GET "+callbackPath(hub)+"?";
    auto end=request.find("\r\n");
    if(request.size()>12288||!request.starts_with(prefix)||end==string::npos||
       request.find("\r\n\r\n")!=request.size()-4||end<=prefix.size()+9||
       request.substr(end-9,9)!=" HTTP/1.1")fail(invalid);
    string query=request.substr(prefix.size(),end-9-prefix.size());
    if(query.size()>4096||query.find('#')!=string::npos)fail(invalid);
    for(unsigned char c:query)if(c<=32||c>126)fail(invalid);
    bool seen=false;
    for(size_t pos=end+2;pos<request.size()-2;pos=end+2){
        end=request.find("\r\n",pos);
        auto line=request.substr(pos,end-pos);
        auto sep=line.find(':');
        if(!sep||sep==string::npos)fail(invalid);
        string key=lower(line.substr(0,sep));
        if(key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=string::npos||
           key=="content-length"||key=="transfer-encoding"||key=="upgrade")fail(invalid);
        for(unsigned char c:line)if(c<32||c==127)fail(invalid);
        if(key=="host"){
            if(seen||trim(line.substr(sep+1))!="127.0.0.1:49637")fail(invalid);
            seen=true;
        }
    }
    if(!seen)fail(invalid);
    return query;
}

struct Grant{
    string bearer;
    long long until=0;
};
inline Grant parseGrant(const string& body,Registration app,long long now){
    constexpr auto invalid="Invalid sign-in response. Try again.";
    V v;
    try{v=json::parse(body);}catch(...){fail(invalid);}
    const auto seconds=v["expires_in"].index();
    if(!app.enabled()||!v.is_obj()||v.has("error")||
       std::set<string>(v.keys.begin(),v.keys.end()).size()!=v.keys.size()||
       lower(v["token_type"].str())!="bearer"||!tokenChars(v["access_token"].str())||
       seconds<1||seconds>31536000||(v.has("scope")&&v["scope"].str()!=app.scope))fail(invalid);
    return {v["access_token"].str(),now+seconds};
}
inline string serializeGrant(const Grant& grant){
    return std::to_string(grant.until)+"\n"+grant.bearer;
}
inline Grant readGrant(const string& blob,long long now){
    auto n=blob.find('\n');
    if(n==string::npos||!n||n>12||blob.find_first_not_of("0123456789")!=n)return {};
    long long until=std::strtoll(blob.c_str(),nullptr,10);
    auto bearer=blob.substr(n+1);
    if(until<=now||!tokenChars(bearer))return {};
    return {bearer,until};
}

class SignIn {
    bool hub,used=false;
    Registration app;
    string state,verifier;
public:
    SignIn(bool provider,Registration config,string randomState,string randomVerifier):
        hub(provider),app(config),state(std::move(randomState)),verifier(std::move(randomVerifier)){
        if(!app.enabled())fail("Sign-in unavailable in this build.");
        if(state.size()!=64||verifier.size()!=64||state.find_first_not_of("0123456789abcdef")!=string::npos||
           verifier.find_first_not_of("0123456789abcdef")!=string::npos||state==verifier)fail("Cannot start sign-in.");
    }
    SignIn(const SignIn&)=delete;
    SignIn& operator=(const SignIn&)=delete;
    string url()const{
        return string(hub?"https://hub.vroid.com/oauth/authorize":"https://sketchfab.com/oauth2/authorize/")+
            "?response_type=code&client_id="+encode(string(app.client))+"&redirect_uri="+encode(redirect(hub))+
            "&scope="+encode(string(app.scope))+"&state="+state+
            "&code_challenge_method=S256&code_challenge="+challenge(verifier);
    }
    // Validate before making the single token POST. Declines consume a matching state.
    string exchangeForm(const string& query){
        if(used)fail("Sign-in expired. Try again.");
        std::map<string,string> fields;
        for(auto& item:split(query,'&')){
            auto sp=item.find('=');
            if(!sp||sp==string::npos||!fields.emplace(unquote(item.substr(0,sp)),unquote(item.substr(sp+1))).second)
                fail("Malformed authorization response.");
        }
        if(fields["state"]!=state)fail("Sign-in did not match. Try again.");
        used=true;
        if(fields.count("error"))fail("Sign-in declined. Try again.");
        if(fields.size()!=2||!fields.count("code")||!tokenChars(fields.at("code")))
            fail("Invalid sign-in code. Try again.");
        return "grant_type=authorization_code&redirect_uri="+encode(redirect(hub))+
            "&client_id="+encode(string(app.client))+"&code="+encode(fields.at("code"))+
            "&code_verifier="+verifier;
    }
};
template<class Store>
Grant currentGrant(Store& store,long long now){
    auto blob=store.read();
    auto grant=readGrant(blob,now);
    if(!blob.empty()&&grant.bearer.empty()){
        store.erase();
        fail("Session expired. Sign in again.");
    }
    return grant;
}
template<class Store,class Exchange,class Commit>
long long finishGrant(Registration app,Store& store,Exchange exchange,Commit commit){
    if(!app.enabled())fail("Sign-in unavailable in this build.");
    auto now=std::time(nullptr);
    auto grant=parseGrant(exchange(),app,now);
    if(!commit())fail("Cancelled.");
    if(grant.until<=std::time(nullptr))fail("Sign-in expired. Try again.");
    store.write(serializeGrant(grant));
    return grant.until;
}
} // namespace mgs::models

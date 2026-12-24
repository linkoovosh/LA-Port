// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../garment_studio/gs_json.hpp"
#include "../gtafits.hpp"

namespace mgs::models {
using std::string;
using V=json::Value;
constexpr size_t MaxModel=96u<<20;
inline bool yes(const V& v){return v.kind==V::Bool && v.b;}
inline bool no(const V& v){return v.kind==V::Bool && !v.b;}
inline bool ident(const string& s,bool hub){
    return hub ? !s.empty() && s.size()<=24 && s.find_first_not_of("0123456789")==string::npos :
        s.size()==32 && s.find_first_not_of("0123456789abcdef")==string::npos;
}
inline string clean(string s,size_t limit=160){
    if(s.size()>limit){
        while(limit && (s[limit]&0xc0)==0x80)--limit;
        s.resize(limit);
    }
    for(char& c:s)if((unsigned char)c<32 || c==127 || c=='|')c=' ';
    return trim(s);
}
inline string encode(const string& s){
    string out;
    constexpr char hex[]="0123456789ABCDEF";
    for(unsigned char c:s){
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')out+=char(c);
        else {out+='%';out+=hex[c>>4];out+=hex[c&15];}
    }
    return out;
}
inline string unquote(const string& s){
    string r;
    for(size_t i=0;i<s.size();++i){
        unsigned char c=s[i];
        if(c=='%'){
            uint64_t x=0;
            if(i+2>=s.size()||!parse_hex(s.substr(i+1,2),x))fail("Bad URL encoding.");
            c=(unsigned char)x;i+=2;
        }else if(c=='+')c=' ';
        if(c<32 || c==127)fail("Unexpected URL control character.");
        r+=char(c);
    }
    return r;
}
inline string host(const string& url){
    if(!url.starts_with("https://")||url.size()>8192||url.find_first_of("\\#")!=string::npos)return {};
    for(unsigned char c:url)if(c<=32||c>126)return {};
    const auto pos=url.find('/',8);
    if(pos==string::npos||pos==8)return {};
    string name=url.substr(8,pos-8);
    if(name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-")!=string::npos||
       name.front()=='.'||name.find("..")!=string::npos)return {};
    return name;
}
inline bool cdn(const string& url,bool hub,bool image){
    const string h=host(url);
    if(!hub)return image ? h=="media.sketchfab.com" : h=="media.sketchfab.com"||h=="sketchfab-prod-media.s3.amazonaws.com"||h=="sketchfab-prod-media.s3.us-east-1.amazonaws.com";
    if(image)return h=="hub.vroid.com" || h.ends_with(".vroid.com") || h.ends_with(".pximg.net");
    // S3 presigned location from the authenticated license endpoint only.
    return (h.ends_with(".s3.amazonaws.com")||h.ends_with(".s3.ap-northeast-1.amazonaws.com")||
        h=="s3.ap-northeast-1.amazonaws.com"||h.ends_with(".s3-ap-northeast-1.amazonaws.com")) &&
        url.find("X-Amz-Signature=")!=string::npos;
}
struct Card{
    string id,title,author,license,source,conditions,block,image,version;
    gtafits::Picture photo;
    string credit() const {return title+" by "+author+" / "+license+" / "+source;}
    string fingerprint()const{return sha256_hex(credit()+"\n"+conditions+"\n"+version);}
};
struct Page{std::vector<Card> cards;string next,sha;int slotsUsed=-1;};
inline string condition(const V& v){
    if(yes(v)||v.str()=="allow")return "Allow";
    if(no(v)||v.str()=="disallow")return "Do not allow";
    return "Not set";
}
inline string conditions(const V& a,bool modern){
    const auto& l=modern?a["latest_character_model_version"]["vrm_meta"]:a["license"];
    string r;
    auto add=[&](string name,string value){r+=(r.empty()?"":"; ")+name+": "+value;};
    auto policy=[](const string& v,const string& ok){
        return v.empty()||v=="default"? "Not set":v==ok?"Allow":"Do not allow";};
    add("Avatar use",policy(l[modern?"avatarPermission":"characterization_allowed_user"].str(),"everyone"));
    add("Violent acts",condition(l[modern?"allowExcessivelyViolentUsage":"violent_expression"]));
    add("Sexual acts",condition(l[modern?"allowExcessivelySexualUsage":"sexual_expression"]));
    if(modern){
        add("Political/religious acts",condition(l["allowPoliticalOrReligiousUsage"]));
        add("Antisocial/hateful acts",condition(l["allowAntisocialOrHateUsage"]));
        auto u=l["commercialUsage"].str();
        add("Corporate use",policy(u,"corporation"));
        add("Individual commercial use",u=="corporation"?"Allow":policy(u,"personalProfit"));
    }else{
        add("Corporate use",condition(l["corporate_commercial_use"]));
        auto u=l["personal_commercial_use"].str();
        add("Individual commercial use",u=="nonprofit"?"Non-profit activities only":policy(u,"profit"));
    }
    add("Redistribution",condition(l[modern?"allowRedistribution":"redistribution"]));
    auto mod=l["modification"].str();
    add("Alterations",modern?(mod=="allowModificationRedistribution"?"Allow":policy(mod,"allowModification")):condition(l["modification"]));
    if(modern)add("Redistribution of altered model",policy(mod,"allowModificationRedistribution"));
    auto credit=l[modern?"creditNotation":"credit"].str();
    add("Attribution",credit=="required"||credit=="necessary"?"Required":credit=="unnecessary"?"Not required":"Not set");
    if(!l["otherLicenseUrl"].str().empty())add("Additional terms",clean(l["otherLicenseUrl"].str(),320));
    return r;
}
inline Card parseCard(const V& a,bool hub){
    Card c;
    c.id=a[hub?"id":"uid"].str();
    if(!ident(c.id,hub))fail("Invalid model identifier.");
    c.title=clean(a["name"].str());
    if(!hub){
        c.author=clean(a["user"]["username"].str());
        c.source="https://sketchfab.com/models/"+c.id;
        const auto& l=a["license"];
        auto uid=l["uid"].str();
        if(uid.empty() && l["uri"].str().starts_with("https://api.sketchfab.com/v3/licenses/"))
            uid=l["uri"].str().substr(l["uri"].str().rfind('/')+1);
        c.license=clean(l["label"].str());
        const std::map<string,std::pair<string,string>> cc={
            {"322a749bcfa841b29dff1e8a1bb74b0b",{"CC Attribution","by"}},
            {"b9ddc40b93e34cdca1fc152f39b9f375",{"CC Attribution-ShareAlike","by-sa"}},
            {"bbfe3f7dbcdd4122b966b85b9786a989",{"CC Attribution-NonCommercial","by-nc"}},
            {"2628dbe5140a4e9592126c8df566c0b7",{"CC Attribution-NonCommercial-ShareAlike","by-nc-sa"}},
            {"7c23a1ba438d4306920229c12afcb5f9",{"CC0 Public Domain","cc0"}}};
        auto it=cc.find(uid);
        if(it==cc.end()||it->second.first!=c.license)c.block="Unknown or restricted licence. Editing disabled.";
        else {
            string slug=it->second.second;
            c.conditions=slug=="cc0"?"https://creativecommons.org/publicdomain/zero/1.0/":
                "https://creativecommons.org/licenses/"+slug+"/4.0/";
            if(slug.find("nc")!=string::npos)c.conditions+="; Non-commercial use only";
            if(slug.ends_with("sa"))c.conditions+="; Share adaptations under the same licence";
            if(slug!="cc0")c.conditions+="; Credit the creator, Sketchfab and any changes";
        }
        if(!yes(a["isDownloadable"]))c.block="Downloads are disabled by the creator.";
        if(!no(a["isAgeRestricted"]))c.block="Restricted or missing age rating.";
        if(a["archives"]["glb"]["size"].num()>MaxModel)c.block="GLB exceeds the 96 MiB limit.";
        int best=100000;
        for(auto& i:a["thumbnails"]["images"].items()){
            int d=int(std::abs(std::clamp(i["width"].num(),0.,10000.)-320));
            if(d<best&&cdn(i["url"].str(),false,true))best=d,c.image=i["url"].str();
        }
    }else{
        auto& ch=a["character"];
        auto& v=a["latest_character_model_version"];
        auto& meta=v["vrm_meta"];
        bool modern=v["spec_version"].str().starts_with("1.");
        c.version=v["id"].str();
        c.author=clean(ch["user"]["name"].str());
        if(c.title.empty())c.title=clean(ch["name"].str());
        if(!ident(ch["id"].str(),true))fail("Missing character ID.");
        c.source="https://hub.vroid.com/characters/"+ch["id"].str()+"/models/"+c.id;
        c.license=modern?"VRM 1.0":"VRM 0.x";
        c.conditions=conditions(a,modern);
        if(!ident(c.version,true)||(!modern&&!v["spec_version"].str().starts_with("0."))||
           !(modern?meta["avatarPermission"].str()=="everyone":a["license"]["characterization_allowed_user"].str()=="everyone")||
           !(modern?yes(meta["allowExcessivelyViolentUsage"]):a["license"]["violent_expression"].str()=="allow"))
            c.block="Avatar or violent use not explicitly permitted.";
        if(!yes(a["is_downloadable"])||!yes(a["is_other_users_available"])||!yes(a["is_other_users_allow_viewer_preview"])||
           !no(v["is_vendor_forbidden_use_by_others"])||!no(v["is_vendor_protected_download"])||!no(v["is_vendor_forbidden_other_users_preview"])||
           v["vendor_specified_license"].is_obj()||(modern&&!meta["otherLicenseUrl"].str().empty()))
            c.block="Creator or vendor restrictions. Preview unavailable.";
        if(v["original_file_size"].num()>MaxModel)c.block="Avatar exceeds the 96 MiB limit.";
        c.image=a["portrait_image"]["sq300"]["url"].str();
        if(!cdn(c.image,true,true))c.image.clear();
    }
    if(c.author.empty()||c.title.empty())c.block="Missing attribution.";
    if(c.license.empty())c.license="Licence unavailable";
    return c;
}
// Reconstruct all API URLs locally. Only cursor values, never links, travel to the next request.
inline string hubCursor(const string& url){
    if(url.empty())return {};
    if(!url.starts_with("/api/search/character_models?")&&!url.starts_with("https://hub.vroid.com/api/search/character_models?"))
        fail("Invalid VRoid pagination link.");
    string r;
    for(auto& item:split(url.substr(url.find('?')+1),'&')){
        auto pos=item.find('=');
        if(pos!=string::npos && unquote(item.substr(0,pos))=="search_after[]"){
            auto value=unquote(item.substr(pos+1));
            if(value.empty()||value.size()>128)fail("Invalid VRoid cursor.");
            r+="&search_after%5B%5D="+encode(value);
        }
    }
    if(r.empty()||r.size()>800)fail("Unsupported VRoid pagination.");
    return r;
}
inline string searchUrl(bool hub,string q,int filter,string cursor){
    q=clean(q,80);
    if(q.empty()||filter<0||filter>2||cursor.size()>800)fail("Choose a search or enter a keyword.");
    if(hub){
        if(!cursor.empty()&&hubCursor("/api/search/character_models?"+cursor)!=cursor)fail("Invalid cursor.");
        return "https://hub.vroid.com/api/search/character_models?keyword="+encode(q)+
            "&count=6&is_downloadable=true&characterization_allowed_user=everyone&violent_expression=allow"+
            (filter==1?"&sort=first_published_at":filter==2?"&modification=allow_modification":"")+cursor;
    }
    return "https://api.sketchfab.com/v3/search?type=models&downloadable=true&q="+encode(q)+"&count=6"+
        (filter==1?"&sort_by=-publishedAt":filter==2?"&licenses=cc0":"")+
        (cursor.empty()?"":"&cursor="+encode(cursor));
}
inline Page searchPage(const V& doc,bool hub){
    Page page;
    auto& list=doc[hub?"data":"results"];
    if(!list.is_arr()||list.size()>6)fail("Unexpected provider response. Try again later.");
    for(auto& a:list.items()){
        if(hub ? !no(a["age_limit"]["is_adult"])||!no(a["age_limit"]["is_r18"])||!no(a["age_limit"]["is_r15"]) : !no(a["isAgeRestricted"]))continue;
        try{page.cards.push_back(parseCard(a,hub));}
        catch(const Error&){continue;} // Exclude a malformed record without discarding its valid neighbours.
    }
    page.next=hub?hubCursor(doc["_links"]["next"]["href"].str()):doc["cursors"]["next"].str();
    if(page.next.size()>800||clean(page.next,800)!=page.next)fail("Invalid cursor.");
    return page;
}
} // namespace mgs::models

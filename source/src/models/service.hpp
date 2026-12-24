// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "catalog.hpp"
#include "delivery.hpp"
#include "gltfzip.hpp"
#include "../garment_studio/gs_pipeline.hpp"

namespace mgs::models {
// Advisory snapshot from the worker. The converter always rechecks and
// reserves a new slot independently before writing.
inline int occupiedSlots(const fs::path& plugins){
    if(!plugins.is_absolute())return -1;
    try{
        const auto folder=plugins/"modmee_characters";
        if(is_link(plugins)||is_link(folder)||!fs::is_directory(plugins))return -1;
        int used=0;
        for(int i=0;i<8;++i){
            const auto n=std::to_string(i);
            for(auto& file:{folder/n,folder/(".install-"+n),plugins/("modmee_character_"+n+".asi")}){
                if(is_link(file)||fs::exists(file)){++used;break;}
            }
        }
        return used;
    }catch(const fs::filesystem_error&){return -1;}
}
struct Transport {
    virtual ~Transport()=default;
    virtual void authorize(bool hub)=0;
    virtual string api(bool hub,string path,string method="GET",string form={})=0;
    virtual string bytes(string url,size_t limit)=0;
    virtual gtafits::Picture thumbnail(string data)=0;
};
inline void checkContainer(const std::vector<uint8_t>& d,bool avatar){
    if(d.size()<28||d.size()>MaxModel||memcmp(d.data(),"glTF",4))fail("A self-contained binary GLB or VRM is required. Archives are not opened.");
    src::GlbChunks c;
    try{c=src::glb_chunks(d.data(),d.size());}catch(const std::exception&){fail("Invalid GLB chunks.");}
    if(!c.json||c.json!=d.data()+20||!c.bin||c.json_size>16*1024*1024||Bytes(d).u32(8)!=d.size()||
       size_t(d.data()+d.size()-c.bin)>c.bin_size+3)fail("Invalid GLB chunks.");
    auto doc=json::parse((const char*)c.json,c.json_size);
    if(doc["asset"]["version"].str()!="2.0"||doc["buffers"].size()!=1||!doc["meshes"].is_arr())fail("Unsupported model format.");
    for(auto key:{"images","buffers"})for(auto& p:doc[key].items())if(p.has("uri"))fail("External content is disabled.");
    bool vrm=doc["extensions"]["VRM"].is_obj()||doc["extensions"]["VRMC_vrm"].is_obj();
    if(avatar!=vrm)fail("Expected a Hub VRM or standalone Sketchfab GLB.");
}
inline gtafits::Picture renderSource(const src::Source& s){
    Fitted f;
    std::vector<V3> pos;
    for(auto& p:s.parts){
        unsigned base=unsigned(pos.size());
        if(f.idx.size()+p.idx.size()>3*src::MAX_TRIANGLES)fail("Preview limit is 2,000,000 triangles.");
        for(auto v:p.pos){
            if(!std::isfinite(v[0]+v[1]+v[2])||std::max({std::abs(v[0]),std::abs(v[1]),std::abs(v[2])})>10000)
                fail("Invalid avatar coordinates.");
            pos.push_back({v[0],-v[2],v[1]});
        }
        for(auto i:p.idx){
            if(i>=p.pos.size())fail("Invalid avatar triangles.");
            f.idx.push_back(base+i);
        }
        f.region.insert(f.region.end(),p.pos.size(),uint8_t(f.colours.size()%256));
        f.colours.push_back(pipe::part_colour(s,f.colours.size()));
    }
    preview::Image im;
    preview::render(f,pos,{0,0,false},im,256,320);
    auto photo=std::make_shared<gtafits::Photo>();
    photo->w=im.w;photo->h=im.h;photo->pixels=std::move(im.bgra);
    return photo;
}
inline gtafits::Picture renderAvatar(const std::vector<uint8_t>& data,const Job& job){
    checkContainer(data,true);
    return renderSource(src::Gltf({},job).decode(data));
}
inline fs::path cacheFile(const fs::path& plugins,const string& sha){
    if(!lib::hex64s(sha))fail("Invalid download hash.");
    return lib::root(plugins)/"sketchfab"/sha/"model.glb";
}
inline string saveSketchfab(const fs::path& plugins,const Card& c,const std::vector<uint8_t>& data,const Job& job){
    if(!c.block.empty()||!ident(c.id,false)||plugins.empty())fail("Not eligible for import.");
    checkContainer(data,false);
    (void)src::Gltf({},job).decode(data);
    const auto sha=sha256_hex(data);
    auto dest=cacheFile(plugins,sha),dir=dest.parent_path(),cache=dir.parent_path();
    for(auto& p:{plugins,lib::root(plugins),cache,dir}){
        if(is_link(p))fail("A cache folder is a link.");
        if(p!=dir)fs::create_directories(p);
    }
    string notice="Provided by Sketchfab\n"+c.credit()+"\n"+c.conditions+"\nSHA-256 "+sha+"\n";
    if(fs::exists(dir)){
        if(is_link(dest)||sha256_hex(read_file(dest,MaxModel))!=sha)
            fail("Cached model changed. Check the matching Sketchfab hash folder.");
        // Preserve the first notice. Other listings or updated terms can refer to identical bytes.
        if(read_text(dir/"CREDIT.txt",4096)!=notice){
            auto extra=dir/("CREDIT-"+c.fingerprint()+".txt");
            if(is_link(extra))fail("Linked credit file refused.");
            if(fs::exists(extra)){
                if(read_text(extra,4096)!=notice)fail("Cached attribution changed. Check the matching credit file.");
            }else write_text_atomic(extra,notice);
        }
        return sha;
    }
    size_t count=0;
    uint64_t bytes=data.size();
    for(auto& x:fs::directory_iterator(cache)){
        if(is_link(x.path()))fail("Move linked entries out of the Sketchfab cache.");
        if(x.is_regular_file()||u8(x.path().filename()).starts_with("incoming-"))continue;
        if(!x.is_directory()||!lib::hex64s(u8(x.path().filename())))fail("Unexpected folder in Sketchfab cache.");
        if(++count>63)fail("Check the Sketchfab cache (64 entries max).");
        auto file=x.path()/"model.glb";
        if(is_link(file)||!fs::is_regular_file(file)||fs::file_size(file)>MaxModel)fail("Invalid cache entry.");
        bytes+=fs::file_size(file);
    }
    if(bytes>1024ull*1024*1024)fail("Sketchfab cache full (1 GiB). Move unused models first.");
    auto stage=cache.parent_path()/("incoming-sketchfab-"+lib::stamp());
    if(!fs::create_directory(stage))fail("Cannot stage the model.");
    write_text_atomic(stage/"CREDIT.txt",notice);
    write_file_atomic(stage/"model.glb",data);
    fs::rename(stage,dir);
    return sha;
}
inline Page browse(Transport& net,bool hub,const string& query,int filter,const string& cursor,const Job& job){
    if(hub)net.authorize(true);
    job.step(5,"Searching models");
    auto url=searchUrl(hub,query,filter,cursor);
    auto page=searchPage(json::parse(net.api(hub,url.substr(8+host(url).size()))),hub);
    int i=0;
    for(auto& c:page.cards){
        job.step(15+13*i++,"Loading thumbnails");
        if(!c.image.empty()){
            try{c.photo=net.thumbnail(net.bytes(c.image,gtafits::maxImage));}
            catch(const Error&){ /* one unavailable image does not hide the card */ }
        }
    }
    return page;
}
inline Page acquire(Transport& net,bool hub,const string& id,const string& fingerprint,const fs::path& plugins,const Job& job){
    if(!ident(id,hub))fail("Invalid model selection.");
    net.authorize(hub);
    job.step(5,"Rechecking author and conditions");
    const string path=hub?"/api/character_models/"+id:"/v3/models/"+id;
    auto detail=json::parse(net.api(hub,path));
    const V& model=hub?detail["data"]["character_model"]:detail;
    auto c=parseCard(model,hub);
    if(!c.block.empty())fail(c.block);
    if(c.id!=id || c.fingerprint()!=fingerprint || (hub&&(!no(model["age_limit"]["is_r18"])||
        !no(model["age_limit"]["is_adult"])||!no(model["age_limit"]["is_r15"]))))fail("Listing changed. Search again to review.");
    Page out;
    job.step(20,hub?"Getting a preview licence":"Requesting a GLB");
    if(hub){
        const auto license=json::parse(net.api(true,"/api/download_licenses","POST","character_model_id="+id));
        const auto& info=license["data"];
        auto lid=info["id"].str();
        if(lid.empty()||lid.size()>128||lid.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=string::npos)fail("No supported Hub download licence.");
        auto endpoint="/api/download_licenses/"+lid;
        auto revoke=[&](){net.api(true,endpoint,"DELETE");};
        try{
            if(info["character_model_id"].str()!=id||info["character_model_version_id"].str()!=c.version)
                fail("The Hub licence is for a different version.");
            auto url=net.api(true,endpoint+"/download");
            if(!cdn(url,true,false))fail("Unknown Hub delivery host.");
            job.step(35,"Loading into memory for a private preview");
            auto data=net.bytes(url,MaxModel);
            c.photo=renderAvatar({data.begin(),data.end()},job);
        }catch(...){try{revoke();}catch(...){}throw;}
        revoke();
    }else{
        // Both answer shapes (delivery.hpp): the API's {"glb":{url}} and the signed-in site's
        // {"latest":{"glb":[{url:/i/archives/...}]}}, whose same-site address names the signed file.
        const auto offer=delivery::plan(json::parse(net.api(false,path+"/download")),id);
        if(offer.kind==delivery::Plan::None)fail(offer.reason);
        string url=offer.url;
        long long size=offer.size;
        if(offer.kind==delivery::Plan::Archive){
            job.step(28,"Requesting the file address");
            const auto signedFile=delivery::address(json::parse(net.api(false,offer.url)));
            url=signedFile.url;
            if(signedFile.size>=0)size=signedFile.size;
        }
        job.step(35,offer.gltf?"Downloading a glTF archive":"Downloading a self-contained GLB");
        auto data=net.bytes(url,MaxModel);
        if(size>=0&&size!=(long long)data.size())fail(offer.gltf?"Incomplete glTF archive.":"Incomplete GLB.");
        std::vector<uint8_t> file(data.begin(),data.end());
        string().swap(data);
        if(offer.gltf){
            job.step(45,"Packing the glTF files into one GLB");
            file=gltfzip::pack(std::move(file));
        }
        out.sha=saveSketchfab(plugins,c,file,job);
    }
    out.cards.push_back(std::move(c));
    return out;
}
} // namespace mgs::models

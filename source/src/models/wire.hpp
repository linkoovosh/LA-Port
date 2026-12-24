// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "catalog.hpp"
#include "registration.hpp"
namespace mgs::models {
// The child process returns display strings and bounded pixels, never API JSON, credentials or avatar bytes.
inline void sendPage(const Page& page,const std::function<void(string)>& send){
    send("M page\t"+page.next+"\t"+page.sha+"\t"+(page.slotsUsed<0?".":std::to_string(page.slotsUsed)));
    for(auto& c:page.cards){
        send("M card\t"+c.id+"\t"+c.title+"\t"+c.author+"\t"+c.license+"\t"+c.source+"\t"+c.conditions+"\t"+c.block+"\t"+c.version+"\t.");
        if(!c.photo)continue;
        auto& p=*c.photo;
        send("M image\t"+std::to_string(p.w)+"\t"+std::to_string(p.h));
        string line="M px ";
        for(uint32_t pixel:p.pixels){
            for(int i=28;i>=0;i-=4)line+="0123456789abcdef"[(pixel>>i)&15];
            if(line.size()>=16384){send(line);line="M px ";}
        }
        if(line.size()>5)send(line);
    }
}
struct Reader{
    Page page;
    bool began=false,bad=false;
    std::shared_ptr<gtafits::Photo> image;
    void line(const string& l){
        if(bad)return;
        if(l.starts_with("M px ")){
            if(!image||(l.size()-5)%8){bad=true;return;}
            for(size_t i=5;i<l.size();i+=8){
                uint32_t pixel=0;
                for(size_t j=i;j<i+8;++j){
                    auto c=l[j];
                    if(!((c>='0'&&c<='9')||(c>='a'&&c<='f'))){bad=true;return;}
                    pixel=(pixel<<4)|(c<='9'?c-'0':c-'a'+10);
                }
                if(image->pixels.size()>=image->w*image->h){bad=true;return;}
                image->pixels.push_back(pixel);
            }
            if(image->pixels.size()==image->w*image->h)page.cards.back().photo=std::move(image);
            return;
        }
        auto t=split(l,'\t');
        if(!began&&t[0]=="M page"&&t.size()==4&&t[1].size()<=800&&t[2].size()<=64)
        {
            began=true,page.next=t[1],page.sha=t[2];
            if(t[3].size()==1&&t[3][0]>='0'&&t[3][0]<='8')page.slotsUsed=t[3][0]-'0';
            else if(t[3]!=".")bad=true;
        }
        else if(began&&!image&&t[0]=="M card"&&t.size()==10&&l.size()<4096&&page.cards.size()<6)
            page.cards.push_back({t[1],t[2],t[3],t[4],t[5],t[6],t[7],{},t[8],{}});
        else if(began&&!image&&t[0]=="M image"&&t.size()==3&&!page.cards.empty()&&!page.cards.back().photo){
            image=std::make_shared<gtafits::Photo>();
            image->w=unsigned(strtoul(t[1].c_str(),nullptr,10));
            image->h=unsigned(strtoul(t[2].c_str(),nullptr,10));
            if(!image->w||!image->h||image->w>320||image->h>320)bad=true;
        }else bad=true;
    }
    bool complete()const{return began&&!bad&&!image;}
};
} // namespace mgs::models

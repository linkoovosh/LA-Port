#pragma once
#include "furrvi_files.hpp"  // FurrVI Studio's saved looks and projects: the other source of this page (furrvi_studio.inc)
#include "garment_studio/gs_furrvi.hpp"
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The public English SSR pages are the only data source. No scripts, arbitrary
// hrefs, image URLs, usernames or local paths are passed to the HTTP client.
namespace gtafits {
using View=std::string_view;
constexpr size_t pageSize=6, maxHtml=512*1024, maxImage=2*1024*1024;
// Pieces read from one look. Some community looks list more than 32.
constexpr size_t maxTags=64;
constexpr View prefix="https://gtafits.com/outfit/";
struct Photo { unsigned w=0,h=0; std::vector<uint32_t> pixels; };
using Picture=std::shared_ptr<const Photo>;
struct Card { std::string id,title,file; Picture photo; };
// Only filter public titles in memory. The F5 text control supplies ASCII.
// Keep source indices stable so late photos and review clicks map to the same ID.
inline std::vector<size_t> matches(const std::vector<Card>& cards,View query) {
    auto fold=[](unsigned char c){return c>='A'&&c<='Z'?c+32:int(c);};
    std::vector<size_t> hits;
    for(size_t i=0;i<cards.size();++i){
        auto& s=cards[i].title;
        if(query.empty() || std::search(s.begin(),s.end(),query.begin(),query.end(),
            [&](char a,char b){return fold(a)==fold(b);})!=s.end())hits.push_back(i);
    }
    return hits;
}
struct Tag { std::string label; uint32_t hash=0; int who=0; }; // who: the page tags the item for 1 Jason, 2 Lucia, 3 both, 0 not said
struct Outfit { std::string id,title; int lead=0; std::vector<Tag> tags; };
struct Result {
    std::string error;
    std::vector<Card> cards;
    Outfit outfit;
    std::string photoId;
    Picture photo;
};
inline bool digits(View s) {
    return !s.empty() && s.size()<=10 && s.front()!='0' && s.find_first_not_of("0123456789")==View::npos;
}
inline std::string link(View s) {
    if (!s.starts_with(prefix)) return {};
    s.remove_prefix(prefix.size());
    return digits(s)?std::string(s):std::string{};
}
inline View between(View s,View a,View b) {
    auto i=s.find(a);
    if(i==View::npos)return {};
    s.remove_prefix(i+a.size());
    auto j=s.find(b);
    return j==View::npos?View{}:s.substr(0,j);
}
inline std::string label(View s) {
    if (s.empty()||s.size()>256||s.find_first_of("<>")!=View::npos) return {};
    std::string out;
    while(!s.empty()) {
        unsigned char c=s[0];
        if(c<32||c==127) return {};
        if(c=='&') {
            bool found=false;
            for(auto [entity,ch]:{std::pair<View,char>{"&amp;",'&'},{"&quot;",'"'},{"&#39;",39},{"&#x27;",39},{"&apos;",39}}) {
                if (s.starts_with(entity)) {
                    out+=ch;s.remove_prefix(entity.size());found=true;break;
                }
            }
            if(!found) return {};
        } else {
            // Discard bidi overrides and isolate controls in untrusted text.
            if(s.size()>=3 && c==226 && ((uint8_t(s[1])==128 && uint8_t(s[2])>=170 && uint8_t(s[2])<=174) ||
                (uint8_t(s[1])==129 && uint8_t(s[2])>=166 && uint8_t(s[2])<=169)))return {};
            out+=s.front();s.remove_prefix(1);
        }
    }
    return out;
}
inline bool imageName(View s) {
    if(s.size()<40 || !(s.substr(36)==".jpg" || s.substr(36)==".webp" || s.substr(36)==".png"))return false;
    for(size_t i=0;i<36;++i) {
        if(i==8||i==13||i==18||i==23){if(s[i]!='-')return false;}
        else if(View("0123456789abcdef").find(s[i])==View::npos)return false;
    }
    return true;
}
inline std::vector<Card> listing(View html,int filter) {
    if(html.size()>maxHtml||filter<0||filter>2)return {};
    auto section=between(html,filter==0?"<h2>Latest Community Outfits</h2>":
        filter==1?"<h2>Top Player-Created Jason Outfits (":"<h2>Top Player-Created Lucia Outfits (","</section>");
    auto s=between(section,"<ul>","</ul>");
    std::vector<Card> cards;
    while(!s.empty() && cards.size()<60) {
        auto n=s.find("</li>"); if(n==View::npos)break;
        auto row=s.substr(0,n);s.remove_prefix(n+5);
        auto id=between(row,"<li><a href=\"/outfit/","\"");
        if(!digits(id)||std::any_of(cards.begin(),cards.end(),[&](auto& c){return c.id==id;}))continue;
        auto title=label(between(row,"<span>","</span>"));
        auto file=between(row,"<img src=\"https://cdn.gtafits.com/gta6/comps/","\"");
        cards.push_back({std::string(id),title.empty()?"Outfit "+std::string(id):title,
                         imageName(file)?std::string(file):std::string{},{}});
    }
    return cards;
}
// The page's item data (JSON) tags every piece with the characters it is
// made for. On a couple look that says whose piece a cut both bodies can
// wear is. Read only the tags array of the one item whose internal_id is
// this hash, and only each tag's own fields (a tag can carry a nested note).
// The rest of the item up to its internal_id must stay balanced, so a tags
// array nested deeper is never taken for the item's own.
// Returns 1 Jason, 2 Lucia, 3 both, 0 when the data does not say.
inline int characters(View data,uint32_t hash) {
    std::string key="\"internal_id\":\"";
    for(int s=28;s>=0;s-=4)key+="0123456789abcdef"[(hash>>s)&15];
    key+='"';
    const auto end=data.find(key);
    if(end==View::npos || data.find(key,end+1)!=View::npos)return 0;
    const auto start=data.rfind("\"tags\":[",end);
    if(start==View::npos || data.substr(start,end-start).find("\"internal_id\":")!=View::npos)return 0;
    int who=0,depth=0;
    bool str=false,done=false;
    std::string tag;
    for(auto i=start+7;i<end;++i){
        const char c=data[i];
        if(str){
            if(!done&&depth==2)tag+=c;
            if(c=='\\'){
                if(++i>=end)return 0;
                if(!done&&depth==2)tag+=data[i];
            }else if(c=='"')str=false;
            continue;
        }
        if(c=='{'||c=='['){++depth;continue;}
        if(c=='}'||c==']'){
            if(--depth<0)return 0;
            if(!done && depth==1){
                auto has=[&](View f){return tag.find(f)!=std::string::npos;};
                if(has("\"category\":\"Character\"")){
                    if(has("\"tag\":\"Jason\"")&&has("\"slug\":\"jason\""))who|=1;
                    if(has("\"tag\":\"Lucia\"")&&has("\"slug\":\"lucia\""))who|=2;
                }
                tag.clear();
            }
            if(depth==0)done=true;
            continue;
        }
        if(c=='"')str=true;
        if(!done&&depth==2)tag+=c;
    }
    return done && depth==0 && !str ? who : 0;
}
inline Outfit parse(View html,const std::string& id) {
    if(!digits(id)||html.size()>maxHtml||
        html.find("rel=\"canonical\" href=\"https://gtafits.com/outfit/"+id+"\"")==View::npos)return {};
    auto styles=between(html,"<h2>Related Styles &amp; Tags</h2>","</section>");
    bool j=styles.find("href=\"/outfits/jason\"")!=View::npos;
    bool l=styles.find("href=\"/outfits/lucia\"")!=View::npos;
    if(!j&&!l)return {};
    auto count=html.find(" tagged pieces");
    if(count==View::npos)count=html.find(" tagged piece ");
    if(count==View::npos || count==0)return {};
    auto start=html.find_last_not_of("0123456789",count-1)+1;
    auto expected=html.substr(start,count-start);
    auto section=between(html,"<section><h2>Shop the Look","</section>");
    auto rows=between(section,"<tbody>","</tbody>");
    Outfit out{id,label(between(html,"<h1>","</h1>")),j&&l?3:j?1:2,{}};
    if(out.title.empty())out.title="Outfit "+id;
    while(!rows.empty()) {
        auto end=rows.find("</tr>");
        if(!rows.starts_with("<tr><td>")||end==View::npos||out.tags.size()>=maxTags)return {};
        auto cell=between(rows.substr(0,end),"<td>","</td>");
        rows.remove_prefix(end+5);
        auto a=between(cell,"<a href=\"/items/","</a>");
        auto split=a.find("\">");
        if(split==View::npos)return {};
        auto name=label(a.substr(split+2));
        if(name.empty())return {};
        auto path=between(cell,"<img src=\"https://cdn.gtafits.com/gta6/items/",".webp\"");
        uint32_t hash=0;
        if(path.starts_with("renders-v2/256/")||path.starts_with("icons-v1/")) {
            path.remove_prefix(path.starts_with("icons-v1/")?9:15);
            if(path.size()==8 && path.find_first_not_of("0123456789abcdefABCDEF")==View::npos)
                std::from_chars(path.data(),path.data()+8,hash,16);
        }
        out.tags.push_back({name,hash});
    }
    if(out.tags.empty() || std::to_string(out.tags.size())!=expected)return {};
    const auto data=between(html,"<script id=\"__GTAFITS_DATA__\" type=\"application/json\">","</script>");
    for(auto& t:out.tags)if(t.hash)t.who=characters(data,t.hash);
    return out;
}
struct Job { int filter=-1; std::string id; std::vector<Card> photos; };
bool start(Job);
void cancel();
bool poll(Result&);
void shutdown();
}

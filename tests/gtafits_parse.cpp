#include "gtafits.hpp"
#include <fstream>
#include <cassert>
#include <cstdio>
using namespace gtafits;
std::string read(std::string name) {
    std::ifstream f(name+".public",std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f),{});
}
int main(){
    for(auto s:{"http://gtafits.com/outfit/1","https://gtafits.com@evil.com/outfit/1","https://gtafits.com/outfit/01","https://gtafits.com/outfit/1?x","https://gtafits.com/outfit/2/","https://gtafits.com/outfit/-1","https://gtafits.com/outfit/12345678901","file:///a","https://gtafits.com/outfit/%31"})assert(link(s).empty());
    assert(link("https://gtafits.com/outfit/3015")=="3015");
    assert(!imageName("../a.png")&&!imageName("12345678-aaaa-aaaa-bbbb-123456789012.jpg?x"));
    assert(!parse(std::string(maxHtml+1,' '),"1").lead);
    assert(listing("offline",0).empty());
    {   // Item data: whose piece each one is (1 Jason, 2 Lucia, 3 both, 0 not said).
        const auto s=read("3020");const auto o=parse(s,"3020");
        assert(o.lead==3 && o.tags.size()==7);
        const int expected[]={1,3,2,0,0,0,0};
        for(size_t i=0;i<o.tags.size();++i)assert(o.tags[i].who==expected[i]);
        // Missing data, or an item whose tags never close, says nothing; the look still reads.
        auto none=s;none.erase(none.find("<script id=\"__GTAFITS_DATA__\""));
        const auto bare=parse(none,"3020");
        assert(bare.tags.size()==7 && std::none_of(bare.tags.begin(),bare.tags.end(),[](auto& t){return t.who;}));
        auto broken=s;broken.erase(broken.find("],\"type\":\"items\""),1);
        const auto partial=parse(broken,"3020");
        assert(partial.tags.size()==7 && !partial.tags[0].who && partial.tags[1].who==3 && partial.tags[2].who==2);
        puts("item data: Jason, both, Lucia behind a note; nested, repeated, other-category and absent tags ignored");
    }
    auto bad=read("list");
    bad.replace(bad.find("<img src=\"https://cdn.gtafits.com/gta6/comps/")+18,3,"bad");
    assert(listing(bad,0).front().file.empty());
    int i=0;
    for(auto file:{"list","listoutfits-jason","listoutfits-lucia"}) {
        auto cards=listing(read(file),i);
        assert(cards.size()==(i?48:36));
        assert(matches(cards,"").size()==cards.size());
        auto hits=matches(cards,"bLuE");
        assert(hits.size()==7 && hits[6]==15 && hits[0]==7);
        assert(matches(cards,"blue & go")==std::vector<size_t>{11});
        assert(matches(cards,"not listed").empty());
        if(i)assert(matches(cards,"wear 47")==std::vector<size_t>{47});
        for(auto& c:cards)assert(imageName(c.file));
        printf("list %d: %zu cards\n",i++,cards.size());
    }
    for(std::string id:{"3015","3019"}) {
        auto s=read(id);auto o=parse(s,id);
        assert(o.lead==(id=="3015"?1:2) && o.tags.size()==size_t(o.lead+6));
        for(auto& t:o.tags){assert(t.hash);printf("%08x %s\n",t.hash,t.label.c_str());}
        assert(!parse(s,"1").lead && !parse(s.substr(0,s.find("</tbody>")),id).lead);
        auto swapped=s;swapped.replace(swapped.find("href=\"/outfits/"),15,"blocked");
        assert(!parse(swapped,id).lead);
        auto pos=s.find(" tagged pieces");s[pos-1]='9';assert(!parse(s,id).lead);
    }
    {   // A long community look (33 pieces and more) still reads, within a bound.
        const auto s=read("3015");
        const auto a=s.find("<tr><td>"),b=s.find("</tr>",a)+5;
        for(size_t n:{size_t(33),maxTags,maxTags+1}){
            auto big=s;std::string rows;
            for(size_t k=0;k<n;++k)rows+=s.substr(a,b-a);
            const auto open=big.find("<tbody>")+7;
            big.replace(open,big.find("</tbody>")-open,rows);
            const auto pos=big.find(" tagged pieces"),start=big.find_last_not_of("0123456789",pos-1)+1;
            big.replace(start,pos-start,std::to_string(n));
            assert((parse(big,"3015").tags.size()==n)==(n<=maxTags));
        }
        puts("long looks: 33 and 64 pieces read, 65 refused");
    }
}

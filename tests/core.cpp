// Build without the game, Windows SDK, platform adapter or generated data.
#include <cassert>
#include <cstdio>
#include <vector>
#include "core/appearance.hpp"
#include "core/tattoo.hpp"
#include "core/delivery.hpp"
#include "core/profile.hpp"
#include "core/preview.hpp"
#include "core/wardrobe.hpp"
#include "core/favorites.hpp"
#include "core/gtafits_stars.hpp"

struct Part {
    unsigned h,v;
    bool operator==(const Part&) const = default;
};
using Row=std::vector<Part>;
using namespace modmee;
int main() {
    assert(ink::area("upper back, left")==ink::Back);
    assert(ink::area("back of the neck")==ink::Head);
    assert(ink::area("torso, front")==ink::Front);
    assert(ink::area("forearm, right back")==ink::Arms);
    assert(ink::area("ankle, left back")==ink::Feet);
    assert(ink::area("knee, right back")==ink::Legs);
    assert(ink::area("hand, left")==ink::Hands);
    assert(ink::area("")==ink::Other);
    ink::Browser browser;
    for(unsigned mask=0;mask<(1u<<ink::Count);++mask){
        browser={};
        assert(browser.rebuild("",mask)==0);
        assert(!browser.pick(-1)&&!browser.pick(browser.size));
        for(int i=1;i<browser.size;++i){
            assert(browser.pick(i) && (mask & (1u<<browser.area())));
            assert(browser.rebuild("",mask)==i);
            assert(browser.rebuild("upper back",1u<<ink::Back)==0);
            assert(browser.pick(1)&&browser.area()==ink::Back);
            assert(browser.rebuild("torso",1u<<ink::Front)==0);
            assert(browser.rebuild("",mask)==i);
        }
    }
    {
        wardrobe::Favorites fav;
        const auto a=fav.key(0x0300020b,0x312b3086), b=fav.key(0x0300020b,0x3e73c25e);
        std::string disk;
        auto save=[&](const std::string& s){disk=s;return true;};
        assert(!fav.toggle(0,save) && fav.toggle(a,save) && !fav.has(b));
        assert(fav.toggle(b,save) && fav.has(a) && fav.has(b));
        wardrobe::Favorites restored;
        assert(restored.read(disk) && restored.items==fav.items);
        for (size_t n=0;n<disk.size();++n)
            assert(!restored.read(disk.substr(0,n)) && restored.items==fav.items);
        assert(!restored.read("Modmee favorites 1\n0300zzzz:00000001\nend\n"));
        assert(!restored.toggle(a,[](const auto&){return false;}) && restored.has(a));
        assert(restored.toggle(a,save) && fav.read(disk) && !fav.has(a) && fav.has(b));
        assert(restored.toggle(b,save) && fav.read(disk) && fav.items.empty());
        puts("PASS favorite style identity, reload, failed save, truncation and removal");
    }
    {
        using Stars=modmee::gtafits::Stars;
        Stars s;
        assert(!s.toggle(0,"x","y"));
        assert(s.toggle(3000,"Ocean Blue","a.jpg"));
        assert(s.toggle(3015,"Boardwalk Blues","b.png"));
        assert(s.entries.size()==2 && s.entries[0].id==3015 && s.entries[1].id==3000);
        const std::string disk=s.encode();
        Stars restored;
        assert(restored.read(disk) && restored.entries.size()==2 &&
               restored.entries[0].id==3015 && restored.entries[0].title=="Boardwalk Blues" &&
               restored.entries[0].file=="b.png" && restored.entries[1].id==3000);
        for(size_t n=0;n<disk.size();++n)
            assert(!restored.read(disk.substr(0,n)) && restored.entries.size()==2);
        assert(!restored.read("Modmee GTAFits stars 1\n0\tx\ty\nend\n"));
        assert(!restored.read("Modmee GTAFits stars 1\n03000\tx\ty\nend\n"));
        assert(!restored.read("Modmee GTAFits stars 1\n3000\tx\nend\n"));
        assert(!restored.read("Modmee GTAFits stars 1\n3000\tx\ty\tz\nend\n"));
        assert(!restored.read("Modmee GTAFits stars 1\n3000\tx\ty\n3000\tx\ty\nend\n"));
        assert(!restored.read("Modmee GTAFits stars 2\n3000\tx\ty\nend\n"));
        // Toggle removes and re-adding moves an entry to the front.
        assert(s.toggle(3000,"Ocean Blue","a.jpg") && !s.has(3000) && s.entries.size()==1);
        assert(s.toggle(3000,"Ocean Blue","a.jpg") && s.entries[0].id==3000 && s.entries[1].id==3015);
        // Control characters are stripped and caps enforced.
        assert(s.toggle(4000,std::string(100,'A')+"\t\n",std::string(300,'f')));
        assert(s.find(4000) && s.find(4000)->title.size()==Stars::maxTitle &&
               s.find(4000)->file.size()==Stars::maxFile);
        // Entry cap refuses new ids but still removes existing ones.
        Stars full;
        for(uint32_t i=1;i<=Stars::maxEntries;++i)assert(full.toggle(i,"t","f"));
        assert(!full.toggle(Stars::maxEntries+1,"t","f"));
        assert(full.toggle(1,"t","f") && full.entries.size()==Stars::maxEntries-1);
        // The encoded file never exceeds the byte cap.
        Stars big;
        for(uint32_t i=1;i<=500;++i)big.toggle(i,std::string(Stars::maxTitle,'t'),std::string(Stars::maxFile,'f'));
        const std::string capped=big.encode();
        assert(capped.size()<=Stars::maxBytes);
        Stars reread;
        assert(reread.read(capped) && !reread.entries.empty());
        // A title keeps its accents, also as the last letter, and one that is too long is not cut inside a letter.
        Stars accents;
        assert(accents.toggle(1,"Caf\xc3\xa9","a.jpg") && accents.entries[0].title=="Caf\xc3\xa9");
        assert(accents.toggle(2,std::string(79,'a')+"\xc3\xa9","b.jpg") && accents.entries[0].title==std::string(79,'a'));
        assert(accents.toggle(3,std::string(78,'a')+"\xc3\xa9","c.jpg") && accents.entries[0].title==std::string(78,'a')+"\xc3\xa9");
        assert(reread.read(accents.encode()) && reread.entries.size()==3 && reread.entries[2].title=="Caf\xc3\xa9");
        // A full list comes back whole, also with everything in it at its longest.
        Stars longest;
        for(uint32_t i=0;i<Stars::maxEntries;++i)
            longest.entries.push_back({4294967295u-i,std::string(Stars::maxTitle,'t'),std::string(Stars::maxFile,'f')});
        const std::string whole=longest.encode();
        assert(whole.size()<=Stars::maxBytes && reread.read(whole) && reread.entries.size()==Stars::maxEntries &&
               reread.entries.back().id==4294967295u-uint32_t(Stars::maxEntries-1));
        puts("PASS GTAFits stars: toggle order, reload, malformed/truncated rejection, sanitize and caps");
    }
    using Editor=Preview<Row,Part>;
    Editor session;
    Row changes{{10,2}};
    Editor::Input focus{Editor::Command::Focus,{1,false,false},0,17,2,1.0,true};
    assert(session.transition(focus)==Editor::Effect::None);
    focus.now+=0.4;
    assert(session.transition(focus)==Editor::Effect::Begin);
    session.preview(changes,{},false,false);
    changes.front().v=3;
    assert(session.committed(focus.target)->front().v==2);
    assert(!session.committed({2,false,false}));
    focus.command=Editor::Command::Cancel;
    assert(session.transition(focus)==Editor::Effect::Restore);
    assert(!session.active());
    // Independent state oracle, including reentry, stale callbacks and late
    // observations. Apply an accepted result at most once per selection.
    constexpr unsigned traces=117649;
    for (unsigned seq=0;seq<traces;++seq) {
        Delivery<unsigned,Row> tx;
        unsigned events=seq,id=0;
        bool waiting=false,accepted=false;
        for (int step=0;step<6;++step,events/=7) {
            switch (events%7) {
            case 0: {
                Row row={{++id,10}};
                tx.begin(id,row); row[0].v=11;
                assert(tx.expected().front().v==10);
                waiting=true;accepted=false;break;
            }
            case 1:
                assert(tx.accept(id,true)==waiting);
                if (waiting) {waiting=false;accepted=true;}
                break;
            case 2:
                assert(tx.observe(id,Evidence::Match)==accepted);
                accepted=false;break;
            case 3:
                assert(!tx.accept(id+1,true) && !tx.observe(id+1,Evidence::Match));break;
            case 4:
                assert(!tx.observe(id,Evidence::Mismatch));accepted=false;break;
            case 5:
                tx.reset();waiting=accepted=false;break;
            case 6:
                assert(!tx.observe(id,Evidence::Pending));break;
            }
            assert(waiting==tx.loading() && accepted==tx.awaiting());
        }
    }
    for(int a=0;a<43;++a) for(int b=0;b<43;++b) {
        const bool left=wardrobe::blocked(a)&wardrobe::bit(b);
        const bool right=wardrobe::blocked(b)&wardrobe::bit(a);
        assert(left==right && (a!=b || !left));
    }
    assert(wardrobe::stack(38) && !wardrobe::stack(31));
    assert(wardrobe::blocked(7)&wardrobe::bit(12));
    assert(!(wardrobe::blocked(4)&wardrobe::bit(0)));
    assert(wardrobe::separateLayers(8,13) && wardrobe::separateLayers(13,8));
    assert(wardrobe::separateLayers(8,14) && wardrobe::separateLayers(14,8));
    assert(!wardrobe::separateLayers(8,12) && !wardrobe::separateLayers(8,10));
    const auto inspect=[](Row row) {
        return Appearance<Part>::resolve(row,[](Part p){return static_cast<Layer>(p.h);});
    };
    const auto first=inspect({{1,1},{2,5},{1,2}});
    assert(first.difference(inspect({{2,5},{1,2},{7,9}}))==Layer::Other);
    assert(first.difference(inspect({{1,2},{2,5},{1,1}}))==Layer::Head);
    Row result{{42,17}};
    int kind=21;
    for (auto s:{"","-1","43","1bad","2 aba:","2 ab:3 zz","2 0","4 123456789",
                 "2 12:123456789","2 dead:1 dead:2","2 1 2 3","2 0000ef42\n38"}) {
        assert(!ProfileRow(s).decode(43,2,7,kind,result));
        assert(kind==21 && result==Row({{42,17}}));
    }
    assert(ProfileRow("38 aB 0xcd:0\r\n").decode(43,2,7,kind,result));
    assert(kind==38 && result==Row({{171,7},{205,0}}));
    assert(ProfileRow("38\n").decode(43,2,7,kind,result) && result.empty());
    puts("PASS standalone core: 117649 event traces, 1849 category pairs, layer order and atomic profile rows");
}

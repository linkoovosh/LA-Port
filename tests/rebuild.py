"""Exercise the production look adapter and profile reader against independent faults."""
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
src=root/'source/src'
fixture=(root/'tests/story_visibility.cpp').read_text().split('struct NativeCall')[0]+'}\n'
code=fixture+r'''
#include "core/document.hpp"
#include "core/whole.hpp"
#include "core/equipment.hpp"
#include "appearance_session.hpp"
List built;
int writes=0;
bool requestOK=true,all=true,allowed=true,applied=true;
bool coll_valid(uint32_t c){return c==1;}
std::pair<uint64_t,uint64_t> liveId{10,11};
auto coll_request_id(uint32_t){return liveId;}
bool internal_request(uint32_t){return requestOK;}
bool story_collection_ok(vise::NativeHandle,uint32_t){return allowed;}
bool wd_preview_complete(const List& wanted,const List& have){
    return !story_body::LookProof::from(wanted).mismatch(have);
}
List coll_items(uint32_t,bool* complete){*complete=all;return built;}
bool apply_request(vise::NativeHandle,std::pair<uint64_t,uint64_t>){++writes;return applied;}
#include "stream_backend_1021.inc"
#include "look_backend_1021.inc"
LookBackend1021::Key live;
LookBackend1021::Key LookBackend1021::current() const {return live;}

int main() {
    using D=LookBackend1021::Decision;
    auto& api=g_look_backend;
    const List saved={{0x144e6ee3,1},{0x9b098d4e,2},{0x492eee75,3},{0x07d27af3,4},{0xc3705dc9,5}};
    const LookBackend1021::Key owner{1,2,3,4,5,6,7,8,true,false,true};
    live=owner;
    requestOK=false;
    assert(!api.begin(1,saved));
    requestOK=true;
    liveId={};assert(!api.begin(1,saved));
    liveId={10,11};built=saved;
    assert(api.begin(1,built));
    assert(!api.apply({1,1},2,liveId) && !api.apply({1,1},1,{10,12}));
    ++liveId.second;
    assert(api.poll(true,2,true)==D::Discard && !api.apply({1,1},1,{10,11}));
    liveId={10,11};
    assert(!writes);
    for(int i=0;i<11;++i) {
        live=owner;built=saved;
        assert(api.begin(1,built));
        assert(api.poll(true,2,false)==D::Wait);
        assert(api.poll(true,2,true)==D::Apply);
        assert(api.poll(false,2,true)==D::Discard && api.poll(true,31,true)==D::Discard);
        switch(i) {
        case 0:++live.actor;break;
        case 1:++live.who;break;
        case 2:++live.load;break;
        case 3:++live.wardrobe;break;
        case 4:++live.model;break;
        case 5:++live.head;break;
        case 6:++live.visit;break;
        case 7:++live.selection;break;
        case 8:live.copy=false;break;
        case 9:live.cross=true;break;
        case 10:live.enabled=false;break;
        }
        assert(api.poll(true,2,true)==D::Discard && !api.apply({1,1},1,{10,11}));
    }
    live=owner;
    for (size_t i=0;i<saved.size();++i) {
        assert(api.begin(1,saved));
        built=saved;
        ++built[i].v;
        assert(!api.apply({1,1},1,{10,11}));
        assert(api.begin(1,saved));
        built=saved;
        built.erase(built.begin()+i);
        assert(!api.apply({1,1},1,{10,11}));
    }
    built=saved;
    all=false;assert(api.begin(1,saved) && !api.apply({1,1},1,{10,11}));
    all=true;allowed=false;assert(api.begin(1,saved) && !api.apply({1,1},1,{10,11}));
    allowed=true;assert(!writes);
    applied=false;assert(api.begin(1,saved) && !api.apply({1,1},1,{10,11}));
    assert(!api.confirmed(saved,saved));
    applied=true;assert(api.begin(1,saved));
    std::reverse(built.begin(),built.end());
    assert(api.apply({1,1},1,{10,11}) && !api.apply({1,1},1,{10,11}) && writes==2);
    ++live.load;assert(!api.confirmed(saved,built));
    live=owner;
    ++built[1].v;assert(!api.confirmed(saved,built));
    --built[1].v;assert(api.confirmed(saved,built));
    ++built[1].v;
    assert(!api.confirmed(built,built)); // new observation agrees with itself but lost the chosen variant
    --built[1].v;
    assert(api.confirmed(saved,built));
    ++live.visit;assert(!api.confirmed(saved,built));
    puts("PASS Lucia look adapter: 11 stale contexts, timeout, handle, 10 missing or changed layers, rejection and readback");

    modmee::Equipment<List> body;
    body.start(saved);
    assert(!body.verify(saved));
    assert(body.accepted() && !body.accepted());
    assert(!body.verify({}) && body.reading());
    body.start(built,true);
    assert(body.restoring() && !body.verify(saved));
    assert(body.accepted() && !body.verify(saved) && body.verify(built) && !body.verify(built));
    appearance::Owner me{123,456,7,8,true};
    appearance::Presentation frame;
    assert(!frame.due(me));
    frame.record(me,false);assert(frame.due(me));
    frame.record(me,true);assert(!frame.due(me));
    auto other=me;other.copy=false;assert(frame.due(other));
    other=me;other.who++;assert(frame.due(other));
    puts("PASS body request snapshots and rollback, render retry and actor reuse");

    struct Snapshot {
        struct {uint64_t body=13;} preset;
        int zone[3]={11,12,13};
        std::string walk="old";
    } original;
    for (unsigned mask=0;mask<32;++mask) {
        int tone[3]={};
        std::string walk="new";
        modmee::WholeDraft draft;
        draft.stage(original,true,tone,walk);
        uint64_t preset=(mask&1)?57:0;
        for (int i=0;i<3;++i) if (mask&(2<<i)) tone[i]=90;
        if (mask&16) walk="manual";
        draft.cancel(original,!preset,tone,walk,[&](auto p){preset=p.body;});
        assert(preset==((mask&1)?57:13));
        assert(walk==((mask&16)?"manual":"old"));
        for (int i=0;i<3;++i) assert(tone[i]==((mask&(2<<i))?90:original.zone[i]));
    }
    auto garment=[](Item){return true;};
    const List shorts{{0x6be89cce,0xdaff4881}};
    const List otherShorts{{0x6be89cce,0x44e21c90}};
    assert(!modmee::variations_present(shorts,otherShorts,garment,0x44e21c90));
    assert(modmee::variations_present(shorts,shorts,garment,0x44e21c90));
    puts("PASS 32 combinations of manual edits after Copy Everything and same-ID Basketball Casual variants");
    modmee::Document doc;
    assert(doc.parse("skin 3\r\nwear 1 ff:0\r\n",43));
    const auto previous=doc.lines;
    const std::string head="# Modmee profile 2\nsize 1.0\n";
    const std::string end="# End Modmee profile 2";
    const auto valid=head+"wear 38 11223344:00000000\nwearoff 38 11223345:00000000\nxwear 1 aa:1\n"+end;
    for (size_t n=0;n<valid.size();++n) {
        assert(!doc.parse(valid.substr(0,n),43));
        assert(doc.lines==previous);
    }
    for(auto bad:{"size nan","wear 1 z","wear 1 ee:","wear 43 aa","xwear 1 ee:1 ee:2",
                  "wearoff 38 11223344:0","wear 1 0","# Modmee profile 7","size 0.0"})
        assert(!doc.parse(head+bad+"\n"+end,43));
    assert(!doc.parse(valid+"\nmore",43));
    assert(!doc.parse(head+std::string(2500,'x')+"\n"+end,43));
    assert(!doc.parse(head+char(0)+end,43));
    assert(doc.lines==previous);
    assert(doc.parse("# name Test\n"+valid+"\n",43) && doc.lines.size()==4);
    printf("PASS %zu interrupted profile prefixes, legacy text, renamed slots and malformed rows\n",valid.size());
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'rebuild'
    subprocess.run(['clang++','-std=c++20','-O1','-I',str(src),'-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all','-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)

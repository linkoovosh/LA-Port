"""Replay the imported mesh edits using local memory and real packed positions."""
import os
from pathlib import Path
import subprocess
import tempfile

src=Path(__file__).resolve().parents[1]/'source/src'
def part(name,start,end):
    s=(src/name).read_text()
    i=s.index(start)
    return s[i:s.index(end,i)]

code=r'''
#include <cassert>
#include <filesystem>
#include <fstream>
#include <map>
#include <unordered_set>
#include <vector>
#include <cstdio>
#include "core/model_body.hpp"
#include "characters/slot_kits.inc"
using namespace modmee::motion;
using namespace std::filesystem;
std::vector<unsigned char> storage[3];
int bank=4,writes=0;
unsigned importedKit=kit32[4],WD_BASE=1;
bool g_bs_sv=false,g_bs_sq=false,g_load_screen=false,g_load_black=false;
bool in_load(){return false;}
path folder(){return current_path();}
void logf(const char*,...){}
// Construct the actual FR1 graph with the three streams reached via
// separate roots and the logical size distinct from its capacity.
struct Node {uintptr_t ptr[48]{};};
Node ped,handler,app,list,links[3][7];
void layout(){
    ped.ptr[5]=uintptr_t(&handler);handler.ptr[42]=uintptr_t(&app);
    app.ptr[5]=(1ULL<<32)|2;app.ptr[6]=uintptr_t(&list);
    int offsets[]={10,0,0,1,0,1,3};
    for(int k=0;k<3;k++){
        list.ptr[k*3]=uintptr_t(&links[k][0]);
        for(int j=0;j<7;j++)links[k][j].ptr[offsets[j]]=j==6?uintptr_t(storage[k].data()):uintptr_t(&links[k][j+1]);
    }
}
namespace visual {
struct View{uintptr_t model=uintptr_t(&ped);int copy=5;}view;
bool live(){return true;}bool ours(View){return true;}bool original(View){return true;}
}
struct Item{unsigned h,v;};
bool layered=false;
std::vector<Item> capture(int id){assert(id==5);std::vector<Item> r={{kit32[4],WD_BASE}};if(layered)r.push_back({5,6});return r;}
namespace outfits{
bool busy(){return false;}
bool matches(const std::vector<Item>& items){return items.size()==(layered?2:1)&&items.front().h==importedKit;}
}
bool fm_copy(void* dst,uintptr_t at,size_t n){memcpy(dst,(void*)at,n);return true;}
bool fm_write(uintptr_t at,const uint8_t* src,size_t n){
 for(auto& b:storage)if(at==(uintptr_t)b.data()+128 && n+128==b.size()){
    ++writes;memcpy((void*)at,src,n);return true;
 }
 assert(false);return false;
}
''' +part('facemesh.inc','void fm_dec(', 'void fm_decode_all(')+part('clothmesh.inc','enum { CM_ALL','bool cm_block(')+part('clothmesh.inc','struct CmCand','bool cm_walk(')+part('clothmesh.inc','bool cm_put(','const CmVals* cm_want(')+part('creator.inc','struct CcPair {','const CcPair* cc_pair_of(')+r'''
struct FmHead {uint32_t n=0;std::vector<double> P;};
'''+part('sculpt.inc','enum { FS_SW','constexpr int FS_N')+part('sculpt.inc','float fs_ss(','bool fs_mesh_any()')+r'''
#include "characters/model_mesh.inc"
int main(int argc,char** argv){
    auto body=capture_body(CC_PAIRS,CC_MUSCLE,[](uint32_t id,uint32_t){
        return id==0xefc858c0u?.5f:id==0x9e37dc2eu?-.25f:0.f;});
    assert(body[11]==10&&body[28]==-5);
    auto dir=folder()/"4/kits/additem-arm3-f";create_directories(dir);
    std::ofstream(dir/"additem.txt")<<"item f\nkit "<<std::hex<<importedKit<<" sample\n";
    auto path=dir/"sample_whole+hi.zdd";
    auto& bytes=storage[0];
    if(argc>1){
        copy_file(argv[1],path);std::ifstream f(path,std::ios::binary);
        uint32_t h[4];f.read((char*)h,16);int pos=16+(h[2]&0x7ffffff0);
        f.seekg(pos+8);uint32_t slot;f.read((char*)&slot,4);bytes.resize((slot>>8)*2);
        f.seekg(pos);assert(f.read((char*)bytes.data(),bytes.size()));
    }else{
        bytes.resize(128+8*4096);
        uint32_t fields[3]={0x4042,0,uint32_t((bytes.size()/2)<<8)|33u},mode=1;
        memcpy(bytes.data(),fields,12);
        float bounds[]={-1,-1,-1,0,1.2e-7f,1.2e-7f,3.1e-5f};memcpy(bytes.data()+96,bounds,28);memcpy(bytes.data()+108,&mode,4);
        uint32_t clips=0;
        for(int i=0;i<4096;i++){
            double p[]={.012*(i%64-32),i%3?.082:-.083,.023*(i/64-40)};
            auto q=cm_enc(bytes.data(),p,clips);memcpy(bytes.data()+128+i*8,&q,8);
        }
        std::ofstream f(path,std::ios::binary);
        uint32_t h[8]={0x38435352,0,16};f.write((char*)h,32);f.write((char*)bytes.data(),bytes.size());
    }
    storage[1]=storage[2]=bytes;const auto original=bytes;
    layout();
    app.ptr[5]=2;assert(!model_mesh::preview(body,4)&&!writes);layout();
    {
        std::vector<CmCand> c;
        Node pieces{},second{};
        app.ptr[3]=app.ptr[5]=(2ULL<<32)|2;app.ptr[4]=uintptr_t(&pieces);app.ptr[6]=uintptr_t(&second);
        pieces.ptr[2]=1234;pieces.ptr[36]=importedKit;
        for(int k=0;k<3;k++)second.ptr[10+k*3]=list.ptr[k*3];
        assert(model_mesh::whole(uintptr_t(&ped),c,2)&&c.size()==3&&c.front().at==uintptr_t(bytes.data()));
        pieces.ptr[2]=importedKit;assert(!model_mesh::whole(uintptr_t(&ped),c,2));
        pieces.ptr[36]=1234;assert(!model_mesh::whole(uintptr_t(&ped),c,2));
        pieces.ptr[2]=1234;assert(!model_mesh::whole(uintptr_t(&ped),c,2));
        pieces.ptr[36]=importedKit;layered=true;
        Node groups[3]{},shaders[3]{},params[3]{},storageTable[3]{};
        for(int k=0;k<3;k++){
            second.ptr[11+3*k]=uintptr_t(&groups[k]);groups[k].ptr[3]=1;
            groups[k].ptr[2]=uintptr_t(&storageTable[k]);storageTable[k].ptr[0]=uintptr_t(&shaders[k]);
            shaders[k].ptr[2]=uintptr_t(&params[k]);params[k].ptr[4]=uintptr_t(&list);
        }
        model_mesh::Textures views{};
        assert(model_mesh::read_textures(uintptr_t(&ped),2,views)&&views[0]==uintptr_t(&list));
        params[2].ptr[4]=uintptr_t(&pieces);
        assert(!model_mesh::read_textures(uintptr_t(&ped),2,views));
        assert(model_mesh::preview(body,4)&&bytes!=original);
        reset_model_mesh();assert(bytes==original);writes=0;layered=false;
        app={};layout();
    }
    list.ptr[3]=list.ptr[0];assert(!model_mesh::preview(body,4)&&!writes);layout();
    for(auto& level:links)for(auto& node:level){
        node={};assert(!model_mesh::preview(body,4)&&!writes);layout();
    }
    for(int i:{0,9,96,108,112}){
        storage[1][i]^=1;assert(!model_mesh::preview(body,4)&&writes==0);storage[1][i]^=1;
    }
    storage[1].back()^=1;assert(!model_mesh::preview(body,4)&&writes==0);storage[1]=bytes;
    g_bs_sq=true;assert(!model_mesh::preview(body,4)&&!writes);g_bs_sq=false;
    assert(!model_mesh::preview(body,1)&&!writes);
    for(int j=0;j<56;j++){
        if(j>=3&&j<10)continue;
        Body next{};set(next,j,top(j));
        assert(model_mesh::preview(next,4));assert(bytes!=original&&storage[2]==bytes&&storage[1]==bytes);
        int at=writes;
        for(int k=0;k<100;k++)assert(model_mesh::preview(next,4));
        assert(at==writes);auto positive=bytes;
        set(next,j,bottom(j));assert(model_mesh::preview(next,4));assert(bytes!=positive);
        set(next,j,top(j));assert(model_mesh::preview(next,4)&&positive==bytes);
        assert(model_mesh::preview({},4)&&bytes==original&&storage[1]==bytes&&storage[2]==bytes);
    }
    if(argc>1){
        int supported=0;
        for(int j=57;j<90;j++){
            Body head{};set(head,j,top(j)?100:-100);
            if(model_mesh::preview(head,4)){assert(bytes!=original);supported++;}else printf("Missing %s\n",FS_CTLS[faceControl(j-57)].label);
            reset_model_mesh();assert(bytes==original);
        }
        printf("Face stream changes %d/33\n",supported);
    }

    for(int k:{ShoulderWidth,ArmLength}){
        Body next{};set(next,k,30);
        assert(model_mesh::preview(next,4)&&bytes!=original);
        reset_model_mesh();assert(bytes==original);
    }
    // Feed both an actual converter map, when supplied, and labelled synthetic
    // surfaces. Validate every position word, including those not targeted.
    if(argc>2)copy_file(argv[2],dir/"regions.bin");
    else{
        const size_t n=(original.size()-128)/8;
        uint64_t h=14695981039346656037ULL;
        for(size_t i=128;i<original.size();i++)h=(h^original[i])*1099511628211ULL;
        std::vector<uint8_t> codes(n);
        for(size_t i=0;i<n;i++){
            codes[i]=uint8_t(i%12);h=(h^codes[i])*1099511628211ULL;
        }
        std::ofstream f(dir/"regions.bin",std::ios::binary);
        uint32_t hdr[2]={0x31524d4d,uint32_t(n)};
        f.write((char*)hdr,8);f.write((char*)&h,8);f.write((char*)codes.data(),n);
    }
    model_mesh::prepare(4);
    auto& map=model_mesh::regions;
    assert(map.mask==(argc>2?6:4094));
    auto changed=[&](size_t i){return memcmp(original.data()+128+8*i,bytes.data()+128+8*i,8)!=0;};
    auto isolation=[&](int slot,int tag){
        Body test{};set(test,slot,top(slot));
        assert(model_mesh::preview(test,4));
        int count=0;
        for(size_t i=0;i<map.tags.size();++i)if(changed(i)){
            assert(tag?map.tags[i]==tag:map.tags[i]>0&&map.tags[i]<=8);++count;
        }
        assert(count&&storage[1]==bytes&&storage[2]==bytes);
        assert(model_mesh::preview({},4)&&bytes==original);
    };
    if(argc>2){isolation(Layer,1);isolation(Layer+6,2);}
    else{
        for(int j=0;j<MaxLayers;j++)for(int k=0;k<6;k++)isolation(Layer+6*j+k,j+1);
        for(int j=0;j<6;j++)isolation(Clothes+j,0);
        for(int k=Iris;k<=TeethSize;k++)isolation(k,k==Iris?9:k==Pupil?10:11);
    }
    Body fit{};set(fit,Fat,20);set(fit,Follow,-100);
    assert(model_mesh::preview(fit,4));
    for(size_t i=0;i<map.tags.size();++i)if(map.tags[i]&&map.tags[i]<=8)assert(!changed(i));
    reset_model_mesh();assert(bytes==original);
    {std::fstream f(dir/"regions.bin",std::ios::in|std::ios::out|std::ios::binary);
     f.seekg(8);int value=f.get();f.seekp(8);f.put(char(value^1));}
    model_mesh::prepare(4);assert(!map.mask);
    Body unavailable{};set(unavailable,Layer,5);
    assert(!model_mesh::preview(unavailable,4)&&bytes==original);
    puts(argc>2?"PASS converted layers 1 and 2 isolated, follow off, invalid map rejected":
        "PASS 48 layer fits, 6 garment regions, 5 labelled face sliders, follow off, mismatched map rejected");
    assert(model_mesh::preview(body,4));storage[1].back()^=1;auto foreign=storage[1];
    auto next=body;set(next,1,20);assert(!model_mesh::preview(next,4));
    reset_model_mesh();assert(storage[1]==foreign&&bytes==original&&storage[2]==bytes);
    printf("PASS %zu vertices, 49 mesh controls, three detail blocks, 4900 idle checks, reset, mismatch, save and stale data guards\n",(bytes.size()-128)/8);
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'body'
    subprocess.run(['clang++','-std=c++20','-O1','-I',src,'-x','c++','-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all','-','-o',exe],input=code.encode(),check=True)
    subprocess.run([exe],cwd=d,check=True)
    for mesh in filter(None,os.getenv('MODMEE_TEST_MESH','').split(os.pathsep)):
        with tempfile.TemporaryDirectory() as local:
            subprocess.run([exe,Path(mesh).resolve()],cwd=local,check=True)

    if 'MODMEE_TEST_LAYER' in os.environ:
        with tempfile.TemporaryDirectory() as local:
            folder=Path(os.environ['MODMEE_TEST_LAYER']).resolve()
            subprocess.run([exe,next(folder.glob('*+hi.zdd')),folder/'regions.bin'],cwd=local,check=True)

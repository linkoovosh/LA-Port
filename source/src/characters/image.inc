namespace mage {

template<class T> T val(uintptr_t base, size_t off){
    T v{}; if(base>0x10000 && base<0x7ffffffe0000ULL && off<0x10000 && rd(base+off,v))return v;
    return {};
}
uintptr_t ptr(uintptr_t b, size_t off){return val<uintptr_t>(b,off);}

struct ImageRequest {
    uint64_t key;
    alignas(8) unsigned char name[16];
    const void* data;
    uint32_t bytes, scale;
    unsigned char decode, rest[23];
};
static_assert(sizeof(ImageRequest)==64 && offsetof(ImageRequest,data)==24);
struct Image {
    int id=-1;
    uint32_t kit=0,side=0;
    uint64_t key=0;
    void *file=nullptr;
    uintptr_t manager=0;
    bool bound=false;
    double last=0;
};
Image img;
bool abi(){
    auto check=[](uintptr_t off,std::initializer_list<uint8_t> sig){
        unsigned char b[32]{};
        return sig.size()<=sizeof b && safe_read(g_base+off,b,sig.size()) && !memcmp(b,sig.begin(),sig.size());
    };
    return check(0x04f66840,{0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x45,0x84,0xc0,0x0f,0x85,0x86,0x00})&&
        check(0x02899805,{0x48,0x8b,0x0d,0x44,0xbc,0x03,0x05})&&
        check(0x2af0cd,{0x48,0x8b,0x05,0x34,0x3e,0x89,0x0a})&&
        check(0x4f66800,{0x89,0xc8,0x48,0x8b,0x0d,0x27,0x85,0xa9,0x04})&&
        check(0x1bd1f0,{0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,0x48})&&
        check(0x3c9020,{0x56,0x48,0x83,0xec,0x20,0x80,0x79,0x0f})&&
        check(0x274dd60,{0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x48})&&
        check(0x274d7f0,{0x56,0x57,0x53,0x48,0x83,0xec,0x30,0x48,0x8d,0xb1,0x78});
}
constexpr uint32_t invalid=0xffffffffu;
bool lookup(uint64_t key,uint32_t& slot){
    const auto store=g_base+0xab42e88;
    const auto count=val<uint32_t>(store,0x98);
    auto nodes=ptr(store,0x80),heads=ptr(store,0x90);
    if(!nodes||!heads||!count||count>0x1000000)return false;
    uint32_t ix=invalid;
    if(!rd(heads+4*(key%count),ix))return false;
    for(unsigned hop=0;hop<256;++hop){
        if(ix==invalid){slot=invalid;return true;}
        if(ix>=0x400000)return false;
        auto entry=nodes+16ull*ix;
        uint64_t k;uint32_t s;
        if(!rd(entry,k)||!rd(entry+8,s)||!rd(entry+12,ix))return false;
        if(k==key){slot=s&0x3fffff;return true;}
    }
    return false;
}
uintptr_t resource(bool verbose){
    const auto manager=ptr(g_base+0x78d5450,0);
    if(!manager||img.manager!=manager||img.id<0||unsigned(img.id)>=val<uint32_t>(manager,15260))return 0;
    auto records=ptr(manager,15264);
    if(!records)return 0;
    auto record=records+264ull*img.id;
    auto state=val<uint32_t>(record,0),slot=val<uint32_t>(record,144)&0x3fffffu;
    auto store=g_base+0xab42e88;
    uint32_t found=invalid;
    bool indexed=lookup(img.key,found);
    if(verbose)logf("INK: state %u slot %u indexed %d at %u",state,slot,indexed,found);
    auto stride=val<uint32_t>(store,64);
    auto pool=ptr(store,56);
    if(state!=9||!indexed||found!=slot||!pool||stride<8||stride>1024||slot>=val<uint32_t>(store,68))return 0;
    auto dict=ptr(pool+size_t(slot)*stride,0);
    if(!dict||val<uint16_t>(dict,40)!=1||val<uint16_t>(dict,56)!=1)return 0;
    auto t=ptr(ptr(dict,48),0);
    auto w=val<uint16_t>(t,56),h=val<uint16_t>(t,58);
    if(verbose)logf("INK: private %ux%u fmt %u texture %llx",w,h,(unsigned)val<uint8_t>(t,63),t);
    return (t>0x10000 && t<0x7fffffffffffULL && !(t&7) && w==img.side && h==w)?t:0;
}
}
namespace mage {
uintptr_t scratchAddress=0;
bool retiring=false;
uint64_t lastKey=0;
Proof proof(){
    if(!selected||retiring)return {};
    if(selected->stock)return {selected->kit,selected->stock,0,img.id<0&&!img.file};
    if(img.kit!=selected->kit||img.id<0||!img.file||img.side!=4096||img.key==lastKey)return {};
    const auto t=resource(false);
    if(!t||val<uint8_t>(t,63)!=28||ptr(t,40)!=t+80||ptr(t,88)!=t)return {};
    if(texture&&(t!=texture||img.key!=color))return {};
    return {img.kit,img.key,t,true};
}
bool checksum(const uint32_t* src,size_t size,uint32_t expected){
    if(!src||size!=67108992)return false;
    uint32_t table[256];
    for(uint32_t i=0;i<256;++i){
        uint32_t x=i;
        for(int j=0;j<8;j++)x=(x>>1)^((x&1)?0xedb88320u:0);
        table[i]=x;
    }
    uint32_t crc=~0u;
    auto bytes=reinterpret_cast<const unsigned char*>(src);
    for(size_t i=0;i<size;++i)crc=table[(crc^bytes[i])&255]^(crc>>8);
    return ~crc==expected;
}
}
namespace mage {
void issue(const std::filesystem::path& root,uint32_t kit){
    if(img.id>=0||img.file || (!selected||selected->kit!=kit||selected->stock) || !abi()){logf("INK: already active or unsupported build");return;}
    auto mgr=ptr(g_base+0x78d5450,0);
    if(!mgr||!ptr(mgr,15264)){logf("INK: no manager");return;}
    auto path=root/selected->file;
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f)return;
    auto bytes=f.tellg();
    if(bytes!=67108992)return;
    auto buf=static_cast<uint32_t*>(HeapAlloc(GetProcessHeap(),0,size_t(bytes)));
    if(!buf)return;
    f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(buf),bytes)||!checksum(buf,size_t(bytes),selected->crc)||buf[0]!=0x20534444||buf[1]!=124||
       buf[3]!=buf[4]||(buf[3]!=2048&&buf[3]!=4096)||buf[4]*buf[3]*4+128!=bytes||
       buf[5]!=4*buf[3]||buf[7]!=1||buf[19]!=32||buf[20]!=65||buf[22]!=32||
       buf[23]!=255||buf[24]!=0xff00||buf[25]!=0xff0000||buf[26]!=0xff000000){
        HeapFree(GetProcessHeap(),0,buf);return;
    }
    char name[48]{};
    snprintf(name,sizeof name,"mm_%08x_%llx",kit,GetTickCount64());
    auto key=reinterpret_cast<uint64_t(*)(unsigned,const char*)>(g_base+0x4f66800)(2,name);
    uint32_t slot;
    if(!key||key==lastKey||!lookup(key,slot)||slot!=invalid){logf("INK: name unavailable");HeapFree(GetProcessHeap(),0,buf);return;}
    alignas(16) ImageRequest req{};
    req.key=key;req.data=buf;req.bytes=uint32_t(bytes);req.scale=1;req.decode=1;
    reinterpret_cast<void(*)(void*,const char*,size_t)>(g_base+0x1bd1f0)(req.name,name,strlen(name));
    int id=-1;
    unsigned result=reinterpret_cast<unsigned(*)(uintptr_t,int*,ImageRequest*)>(g_base+0x274dd60)(mgr,&id,&req);
    reinterpret_cast<void(*)(void*)>(g_base+0x3c9020)(req.name);
    logf("INK: request %s %ux%u status %u id %d",name,buf[3],buf[4],result,id);
    if(result==4 && id>=0) img=Image{id,kit,buf[3],key,buf,mgr};
    else if(id<0) HeapFree(GetProcessHeap(),0,buf);
}
void drop(){
    if(img.id<0||!abi()||g_now-img.last<3)return;
    const auto current=resource(true);
    if(!current||(texture && current!=texture))return;
    reinterpret_cast<void(*)(uintptr_t,int)>(g_base+0x274d7f0)(img.manager,img.id);
    logf("INK: dictionary release requested %d",img.id);
    // The game's background decoder owns a borrowed buffer. Retain it until the record is retired.
}
void collect(){
    if(!retiring||img.id<0 || img.manager!=ptr(g_base+0x78d5450,0))return;
    auto records=ptr(img.manager,15264);
    if(!records||unsigned(img.id)>=val<uint32_t>(img.manager,15260))return;
    auto state=val<uint32_t>(records+264ull*img.id,0);
    uint32_t slot;
    logf("INK: retirement state %u",state);
    if(state==10&&lookup(img.key,slot)&&slot==invalid){
        if(img.file) HeapFree(GetProcessHeap(),0,img.file);
        img={};logf("INK: released image buffer");
    }
}
}

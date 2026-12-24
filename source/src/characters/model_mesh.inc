// Only the disposable visual copy, and only streams whose base, step and
// complete position data agree with this slot's verified local mesh.
namespace model_mesh {
using modmee::motion::Body;
CmPiece piece;
Body applied{};
bool hasBody(const Body& v){
    for(int k=10;k<int(v.size());k++)if(k!=modmee::motion::Height&&k!=modmee::motion::Follow&&v[k])return true;
    return v[0]!=0;
}
bool sameBody(const Body& a,const Body& b){
    for(int k=10;k<int(a.size());k++)if(k!=modmee::motion::Height&&a[k]!=b[k])return false;
    return a[0]==b[0];
}
bool matches(const CmLod& l,const std::vector<uint8_t>& original){
    if(original.size()!=128+l.orig.size()*8 || l.orig.empty())return false;
    return !memcmp(l.hdr+96,original.data()+96,28) &&
           !memcmp(l.orig.data(),original.data()+128,l.orig.size()*8);
}
// An optional edit map is bound to the exact sequence of packed positions.
// Old slots work without a map. Never guess at face parts or garment borders.
struct Regions {
    std::vector<uint8_t> tags;
    unsigned mask=0;
    uint64_t hash=0;
    double center[5][3]{};
    static int group(unsigned code,double x){return code==11?4:2*(int(code)-9)+(x>0);}
    bool matches(const std::vector<uint64_t>& words)const{
        if(tags.size()!=words.size())return false;
        auto p=reinterpret_cast<const uint8_t*>(words.data());
        uint64_t h=14695981039346656037ULL;
        for(size_t i=0;i<8*words.size();++i)h=(h^p[i])*1099511628211ULL;
        for(auto t:tags)h=(h^t)*1099511628211ULL;
        return h==hash;
    }
    void locate(const CmLod& base){
        int n[5]{};
        memset(center,0,sizeof center);
        for(size_t i=0;i<tags.size();i++)if(tags[i]>=9){
            double point[3];cm_dec(base,base.orig[i],point);
            int k=group(tags[i],point[0]);
            ++n[k];
            for(int j=0;j<3;j++)center[k][j]+=point[j];
        }
        for(int k=0;k<5;k++)if(n[k])for(double& x:center[k])x/=n[k];
    }
    void detail(const Body& v,unsigned code,const double* base,double* p)const{
        if(code<9)return;
        using namespace modmee::motion;
        auto origin=center[group(code,base[0])];
        auto delta=[&](int i){
            auto& ctl=FS_CTLS[faceControl(i-Face)];
            return v[i]*.01*(v[i]>0?ctl.hi:-ctl.lo);
        };
        double scale=delta(code==9?Iris:code==10?Pupil:TeethSize);
        for(int j=0;j<3;j++)if(j!=1||code==11)p[j]+=std::clamp((base[j]-origin[j])*scale,-.025,.025);
        if(code==11){p[2]+=delta(TeethUp);p[1]-=delta(TeethForward);}
    }
} regions;
bool kit_name(const std::filesystem::path& root,std::string& stem){
    std::ifstream list(root/"additem.txt");
    std::string word;
    uint32_t kit=0;
    while(list>>word)if(word=="kit"){list>>std::hex>>kit>>stem;break;}
    if(!kit||kit!=importedKit||stem.empty()||stem.size()>100||
        stem.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")!=stem.npos)return false;
    return true;
}
void prepare(int index){
    regions={};
    if(index<0||index>=8||kit32[index]!=importedKit)return;
    auto root=folder()/std::to_wstring(index)/"kits/additem-arm3-f";
    std::ifstream input(root/"regions.bin",std::ios::binary);
    uint32_t h[2]{};
    Regions next;
    if(!input.read(reinterpret_cast<char*>(h),8)||h[0]!=0x31524d4du||!h[1]||h[1]>65535||
       !input.read(reinterpret_cast<char*>(&next.hash),8))return;
    next.tags.resize(h[1]);
    if(!input.read(reinterpret_cast<char*>(next.tags.data()),h[1])||input.peek()!=EOF)return;
    for(unsigned tag:next.tags){
        if(tag>11)return;
        if(tag)next.mask|=1u<<tag;
    }
    std::string stem;
    if(!kit_name(root,stem))return;
    std::ifstream model(root/(stem+"_whole+hi.zdd"),std::ios::binary);
    uint32_t file[4]{};
    if(!model.read(reinterpret_cast<char*>(file),16)||file[0]!=0x38435352)return;
    const auto offset=file[2]&0x7ffffff0u;
    if(!offset||offset>16777216)return;
    model.seekg(16+offset+128);
    std::vector<uint64_t> words(h[1]);
    if(!model.read(reinterpret_cast<char*>(words.data()),8*h[1])||!next.matches(words))return;
    regions=std::move(next);
}
// A converted FR1 whole has one primary piece, with three drawable roots.
// Follow its own geometry links rather than scanning nearby clothing pointers.
// The final vertex block must independently match the local import.
using Textures=std::array<uintptr_t,3>;
bool whole(uintptr_t actor,std::vector<CmCand>& out,size_t expected,Textures* textures=nullptr){
    auto link=[](uintptr_t ptr,size_t offset){
        uintptr_t v=0;
        if(ptr<65536 || ptr>=0x7ffffffff000ULL || (ptr&7) ||
           !fm_copy(&v,ptr+offset,sizeof v) || v<65536 || v>=0x7ffffffff000ULL || (v&7))return uintptr_t(0);
        return v;
    };
    auto handler=link(actor,40),app=link(handler,0x150);
    uint32_t counts[2]{};
    if(!app||!expected||!fm_copy(counts,app+40,sizeof counts)||counts[1]!=expected||
       counts[1]>counts[0]||counts[0]>128)return false;
    // Outfit order can change on apply. Locate the one imported kit in the
    // component table, then recheck that mapping after reading all LODs.
    const auto list=link(app,48),components=link(app,32);
    auto locate=[&](){
        if(expected==1&&!textures)return 0;
        uint32_t info[2]{};
        if(!components||!fm_copy(info,app+24,sizeof info)||info[1]!=expected||
           info[0]<expected||info[0]>224||link(app,32)!=components)return -1;
        int index=-1;
        for(unsigned i=0;i<expected;i++){
            uint32_t key=0;
            if(!fm_copy(&key,components+272ull*i+16,sizeof key))return -1;
            if(key==importedKit){
                if(index!=-1)return -1;
                index=int(i);
            }
        }
        return index;
    };
    const int index=locate();
    if(!list||index<0)return false;
    const auto base=list+80ull*index;
    std::array<uintptr_t,3> roots{},groups{};
    Textures views{};
    auto colour=[&](uintptr_t group){
        // All three instances were checked for a single shader with the
        // private diffuse view in slot four at handoff. Read only.
        uint16_t n=0;
        if(!group||!fm_copy(&n,group+24,sizeof n)||n!=1)return uintptr_t(0);
        return link(link(link(link(group,16),0),16),32);
    };
    std::vector<CmCand> result;
    for(unsigned i=0;i<3;i++){
        auto x=roots[i]=link(base,i*24);
        if(textures){
            groups[i]=link(base,i*24+8);
            views[i]=colour(groups[i]);
            if(!views[i]||views[i]!=views.front())return false;
        }
        for(auto offset:{80,0,0,8,0,8,24})x=link(x,offset);
        if(!x||std::any_of(result.begin(),result.end(),[&](auto& c){return c.at==x;}))return false;
        result.push_back({0,i,x});
    }
    if(link(actor,40)!=handler||link(handler,0x150)!=app||link(app,48)!=list)return false;
    uint32_t after[2]{};
    if(!fm_copy(after,app+40,sizeof after)||memcmp(counts,after,sizeof after)||locate()!=index)return false;
    for(unsigned i=0;i<3;i++){
        if(link(base,i*24)!=roots[i])return false;
        if(textures&&(link(base,i*24+8)!=groups[i]||colour(groups[i])!=views[i]))return false;
    }
    if(textures)*textures=views;
    out.swap(result);
    return true;
}
bool read_textures(uintptr_t actor,size_t count,Textures& out){
    std::vector<CmCand> found;
    return whole(actor,found,count,&out);
}
// The typed path identifies a stream, not a guessed 64K page. Validate
// FR1 position packing and the exact first stream boundary on disk and in use.
bool layout(const uint8_t* h,uint32_t& count){
    auto word=[&](int at){uint32_t x;memcpy(&x,h+at,4);return x;};
    if(word(0)!=0x4042||word(108)!=1)return false;
    const auto end=(word(8)>>8)*2;
    if(end<128+64*8||(end-128)%8||end>128+65535*8)return false;
    for(int i=4;i<92;i+=4){
        const auto pos=(word(i)>>8)*2;
        if(pos>128&&pos<end)return false;
    }
    for(int j=0;j<3;j++){
        float a,b;memcpy(&a,h+96+j*4,4);memcpy(&b,h+112+j*4,4);
        if(!std::isfinite(a)||std::abs(a)>5||!(b>0&&b<=.001f))return false;
    }
    count=(end-128)/8;return true;
}
bool bind_verified(const std::filesystem::path& root,const std::vector<CmCand>& found){
    if(found.size()!=3)return false;
    std::string stem;
    if(!kit_name(root,stem))return false;
    std::ifstream file(root/(stem+"_whole+hi.zdd"),std::ios::binary);
    uint32_t h[4]{};
    if(!file.read(reinterpret_cast<char*>(h),16)||h[0]!=0x38435352)return false;
    const auto offset=h[2]&0x7ffffff0u;
    if(!offset||offset>16777216)return false;
    file.seekg(16+offset);
    std::vector<uint8_t> original(128);
    uint32_t count=0;
    if(!file.read(reinterpret_cast<char*>(original.data()),128)||!layout(original.data(),count))return false;
    original.resize(128+8*count);
    if(!file.read(reinterpret_cast<char*>(original.data()+128),8*count))return false;
    CmPiece next{};
    for(const auto& c:found){
        CmLod l;l.at=c.at;l.el=c.el;l.slot=c.slot;
        if(g_cm_ours.count(c.at)||!fm_copy(l.hdr,l.at,128)||!layout(l.hdr,l.n)||l.n!=count)return false;
        l.orig.resize(count);
        if(!fm_copy(l.orig.data(),l.at+128,8*count)||!matches(l,original))return false;
        next.lods.push_back(std::move(l));
    }
    if(regions.mask){
        if(!regions.matches(next.lods.front().orig))return false;
        regions.locate(next.lods.front());
    }
    logf("MODEL fit verified vertices=%u levels=%zu",next.lods.front().n,next.lods.size());
    piece=std::move(next);
    return true;
}
void reset(){
    cm_give_back(piece,"imported body closed");
    piece={};applied={};
}
// Whole-character heads can extend below the nominal neck line. Restrict
// nose candidates to the central facial profile and ignore projecting kit.
// Keep the same distance and sample checks as a regular head.
bool face_points(const CmLod& base,FsLm& marks){
    FmHead head{};
    for(auto word:base.orig){
        double p[3];cm_dec(base,word,p);
        if(std::abs(p[0])>.125||p[2]<.43||p[2]>.79||p[1]>.14||p[1]<-.15)continue;
        if((p[2]>.62||p[2]<.515||std::abs(p[0])>.025)&&p[1]<-.07)continue;
        head.P.insert(head.P.end(),p,p+3);++head.n;
    }
    if(fs_landmarks(head,marks))return true;
    if(head.n<1000)return false;
    // The chin can be below the lower edge of the first window.
    for(auto word:base.orig){
        double p[3];cm_dec(base,word,p);
        if(std::abs(p[0])<.006&&p[2]>=.43&&p[2]<marks.tipZ-.05&&
           p[2]>marks.tipZ-.129&&p[1]>=marks.tipY&&p[1]<marks.tipY+.035){
            head.P.insert(head.P.end(),p,p+3);++head.n;
        }
    }
    return fs_landmarks(head,marks);
}
// Smooth local fields for regions lacking separate native bone weights.
// The head centre and depth follow this model's own face landmarks.
void detail(int k,float amount,const float* p,const FsLm& marks,float* d){
    float side=p[0]<0?-1.f:1.f,x=std::abs(p[0]),y=p[1]-marks.tipY,z=p[2]-marks.tipZ;
    auto fall=[](float v,float radius){return 1-fs_ss(.25f*radius,radius,std::abs(v));};
    if(k>=20&&k<=23){
        float dx=x-.033f,dz=z-.028f;
        float w=fall(dx,.029f)*fall(dz,.025f)*fall(y-.025f,.05f)*amount;
        if(k==20){d[0]+=side*w*dx;d[2]+=w*dz;}
        if(k==21)d[0]+=side*w;
        if(k==22)d[2]+=w;
        if(k==23)d[1]-=w;
    }else if(k>=26&&k<=31){
        float dx=x-.081f,dz=z-.006f,dy=y-.106f;
        float w=fall(dx,.03f)*fall(dz,.055f)*fall(dy,.048f)*amount;
        if(k==26||k==29){
            if(k==29){dz+=.022f;w*=fall(dz,.023f);}
            d[0]+=w*dx*side;d[1]+=w*dy;d[2]+=w*dz;
        }else if(k==27)d[0]+=side*w;
        else if(k==28)d[2]+=w;
        else d[k==30?2:0]+=w*fs_ss(.005f,.025f,dz)*(k==30?1.f:side);
    }else if(k==36)d[1]+=amount*fs_ss(.126f,.19f,y)*fall(z-.04f,.095f);
    else if(k==37)d[1]-=amount*fall(x,.035f)*fall(z+.095f,.049f)*fall(y-.065f,.055f);
    else if(k==38)d[0]+=amount*side*fall(x-.052f,.036f)*fall(z+.097f,.053f);
}
const char* failure="";
bool preview(const Body& value,int index){
    failure="Model changed or saving. Retry when ready.";
    for(int k=modmee::motion::Iris;k<int(value.size());k++)
        if(value[k]&&!modmee::motion::supported(k,regions.mask))return false;
    if(sameBody(applied,value))return true;
    if(!hasBody(value)){reset();return true;}
    if(index<0||index>=8||index!=bank||kit32[index]!=importedKit||
       !visual::live()||!visual::ours(visual::view)||!visual::original(visual::view)||
       g_bs_sv||g_bs_sq||in_load()||g_load_screen||g_load_black)return false;
    const auto worn=capture(visual::view.copy);
    if(outfits::busy()||!outfits::matches(worn))return false;
    std::vector<CmCand> found;
    failure="Waiting for all three model details.";
    if(!whole(visual::view.model,found,worn.size()))return false;
    failure="Model vertices differ from the installed files.";
    if(piece.lods.empty()&&!bind_verified(folder()/std::to_wstring(index)/"kits/additem-arm3-f",found))return false;
    for(auto& c:found)if(std::none_of(piece.lods.begin(),piece.lods.end(),[&](const CmLod& l){return l.at==c.at;}))return false;
    for(auto& l:piece.lods){
        if(std::none_of(found.begin(),found.end(),[&](const CmCand& c){return l.at==c.at;})||
            !cm_holds(l,l.mine?l.hdr_now:l.hdr,l.mine?l.cur:l.orig))return false;
    }
    // Calculate once for identical detail levels. Preserve the packed box,
    // keep the original depth order and always derive from the unedited data.
    const auto& base=piece.lods.front();
    constexpr int face=modmee::motion::Face;
    const bool sculpt=std::any_of(value.begin()+face+3,value.begin()+modmee::motion::Iris,[](int x){return x!=0;});
    FsLm marks{};
    failure="Face landmarks missing on this model.";
    if(sculpt&&!face_points(base,marks))return false;
    auto words=base.orig;
    uint32_t clamped=0;
    for(size_t i=0;i<words.size();i++){
        double p[3];cm_dec(base,base.orig[i],p);
        double initial[]={p[0],p[1],p[2]};
        unsigned tag=regions.mask?regions.tags[i]:0;
        if(p[2]>.43 && std::abs(p[0])<.17){
            const double w=fs_ss(.43f,.50f,float(p[2]))*(1-fs_ss(.11f,.17f,float(std::abs(p[0]))));
            const float point[]={float(p[0]),float(p[1]),float(p[2])};
            float d[3]{},size[3]{};
            for(int k=0;k<modmee::motion::Iris-face;++k){
                const int x=value[face+k];if(!x)continue;
                const auto& ctl=FS_CTLS[modmee::motion::faceControl(k)];
                const float delta=x*.01f*(x>0?ctl.hi:-ctl.lo);
                if(k<3){
                    int axis=k==0?0:k==1?2:1;
                    size[axis]+=delta*(point[axis]-(axis==2?.59f:0.f));
                }else if(ctl.mesh>=0)fs_field(ctl.mesh,delta,point,marks,d);
                else detail(modmee::motion::faceControl(k),delta,point,marks,d);
            }
            const double front=sculpt?fs_ss(marks.tipY-.03f,marks.tipY-.004f,point[1]):1.;
            for(int j=0;j<3;j++)p[j]+=w*std::clamp(size[j]+float(front)*d[j],-.025f,.025f);
        }
        regions.detail(value,tag,initial,p);
        modmee::motion::deform(value,p);
        if(tag>=1&&tag<=8&&value[modmee::motion::Follow]){
            double amount=1.+.01*value[modmee::motion::Follow];
            for(int j=0;j<3;j++)p[j]=initial[j]+(p[j]-initial[j])*amount;
        }
        modmee::motion::garment(value,tag,initial,p);
        if(!std::equal(initial,initial+3,p))words[i]=cm_enc(base.hdr,p,clamped);
    }
    failure="No vertices in this region.";
    if(words==base.orig&&piece.lods.front().cur.empty())return false;
    if(words==piece.lods.front().cur)return false;
    failure="Model changed during the edit.";
    for(auto& l:piece.lods)if(!cm_put(l,words,l.hdr,"imported body")){
        reset();return false;
    }
    if(!hasBody(applied))logf("MODEL fit readback OK vertices=%u levels=%zu clipped=%u",base.n,piece.lods.size(),clamped);
    applied=value;
    return true;
}
}
void reset_model_mesh(){model_mesh::reset();model_mesh::regions={};}

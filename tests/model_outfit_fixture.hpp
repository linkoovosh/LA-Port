using StreamId=pair<uint64_t,uint64_t>;
#include "core/layer_repair.hpp"
bool wd_repair_layers(modmee::wardrobe::LayerRepair&,H,uintptr_t,const vector<Item>&,const vector<Item>&){return false;}
bool coll_valid(unsigned c){return c==333;}
unsigned coll_new(){queued.clear();return 333;}
void coll_release(unsigned c){assert(c==333&&!stale);++freed;}
bool stream_current(unsigned c,StreamId id){return !stale&&coll_valid(c)&&id==StreamId{111,222};}
bool stream_start(unsigned c,StreamId& id){id={111,222};return coll_valid(c);}
bool request_loaded(StreamId){return ready;}
vector<Item> coll_items(unsigned,bool* complete){*complete=full;return queued;}
struct GtOwn{GtOwn()=default;template<class T> explicit GtOwn(const T&){}};  // 0.41.2: a put-on names its ped
bool wd_exact_same(const vector<Item>& a,const vector<Item>& b){return is_permutation(a.begin(),a.end(),b.begin(),b.end());}
struct Page {vector<int> kinds;} WD_PAGES[]={{},{},{},{{0,1,4}},{{17}}};
string WD_SHORT[18];
unsigned kit32[]={119,1000};
constexpr int WD_XARG=10000;
namespace wd {
int PIECES[23];
const char* STR[]={"","Jacket","Grey","Green"};
struct Piece{int cat;unsigned name,var,sex;};
}
const wd::Piece* wd_find(uint32_t h){
 static const wd::Piece grey{0,1,2,1},green{0,1,3,1},other{0,1,3,2};
 return h==105?&grey:h==106?&green:h==107?&other:nullptr;
}
struct Kit{vector<unsigned> items;};vector<Kit> g_wd_kits(23);
int camera=-1;
void cc_cam_view(int k){camera=k;}
bool wd_arg_ok(int i){return (i>=0&&i<23)||i==WD_XARG||i==WD_XARG+1;}
int wd_arg_kind(int i){return i>=WD_XARG||i<20?0:i==20?1:i==22?4:17;}
Item wd_arg_item(int i){
 if(i==WD_XARG)return {100,88};
 if(i==WD_XARG+1)return {201,7};
 return {unsigned(100+i),7};
}
bool wd_arg_extra(int i){return i>=WD_XARG;}
bool wd_usable(int){return true;}
struct Stock{bool shop=true;} stock;
struct Extra{Stock* stock;int model;};
vector<Extra> g_wd_extra={{&stock,0},{nullptr,92}};
vector<vector<unsigned>> g_wd_extra_kind={{0,1}};
bool wd_extra_usable(unsigned){return true;}
bool wd_stock_ready(Extra){return true;}
bool g_bs_sv=false,g_bs_sq=false;
bool allowed(){return true;}
namespace model_mesh{
using Textures=std::array<uintptr_t,3>;
void reset(){}
uintptr_t tex=5;
bool read_textures(uintptr_t actor,size_t n,Textures& t){
 assert(actor==20&&n==(current.empty()?1:current.size()));t.fill(tex);return tex!=0;
}
}
int wd_places(unsigned h){return h==122?120:int(h);}
bool wd_share_place(int a,int b){return a==b;}
vector<int> wd_kind_list(int k){vector<int> q;for(int i=0;i<23;i++)if(wd_arg_kind(i)==k)q.push_back(i);return q;}
struct CcView{int n=0;};
void cc_row(CcView& v,int,string,int=0,int=0,string="",bool=false){++v.n;}
string wd_arg_label(int i){return to_string(i);}

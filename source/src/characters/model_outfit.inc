// One transient outfit on the verified preview actor. No story wardrobe,
// twin dispatch, persistent selection or change to content flags.
namespace outfits {
using Items=std::vector<Item>;
struct Choice { int arg,kind; Item item; };
using Layers=std::vector<Choice>;
enum Phase { Idle,Queued,Streaming,Confirm };
struct State {
    Phase phase=Idle;
    Layers current,next;
    Items worn,planned;
    model_mesh::Textures views{};
    uint32_t collection=0xffffffffu;
    StreamId request{};
    uint64_t expires=0,poll=0;
    bool refit=false,stack=false;
    modmee::wardrobe::LayerRepair repair;
    std::string message;
    int category=-1,offset=0,source=0,expanded=-1,returnOffset=0;
    Layers catalog;
    std::map<uint64_t,Layers> variants;
    std::map<int,int> cameras;
} state;
bool busy(){return state.phase!=Idle;}
Items items(const Layers& layers){
    Items result={{importedKit,WD_BASE}};
    for(const auto& entry:layers)result.push_back(entry.item);
    return result;
}
bool matches(const Items& live){
    if(state.current.empty())return live.size()==1&&live[0].h==importedKit&&live[0].v==WD_BASE;
    return !state.worn.empty()&&wd_exact_same(live,state.worn);
}
bool permitted(int k){
    for(int page:{3,4}){
        const auto& kinds=WD_PAGES[page].kinds;
        if(std::find(kinds.begin(),kinds.end(),k)!=kinds.end())return true;
    }
    return false;
}
bool available(const Choice& x){
    if(!wd_arg_ok(x.arg)||wd_arg_kind(x.arg)!=x.kind||!permitted(x.kind)||
       !x.item.h||!(wd_arg_item(x.arg)==x.item))return false;
    for(auto k:kit32)if(x.item.h==k)return false;
    if(!wd_arg_extra(x.arg))return wd_usable(wd::PIECES[x.arg]);
    const auto& extra=g_wd_extra[size_t(x.arg-WD_XARG)];
    return wd_extra_usable(x.item.h)&&wd_stock_ready(extra);
}
void release(){
    auto& s=state;
    if(coll_valid(s.collection)&&!g_load_black&&!g_load_screen&&
       visual::view.load==g_load_over_gen&&bs_in_maker(visual::view.owner,visual::view.ownerKey)&&
       (!(s.request.first||s.request.second)||stream_current(s.collection,s.request)))
        coll_release(s.collection);
    s.collection=0xffffffffu;s.request={};
}
void clear(){release();state=State{};}
void finish(const char* reason){
    auto& s=state;
    logf("MODEL wardrobe %s phase=%d count=%zu",reason,int(s.phase),s.current.size());
    release();s.phase=Idle;s.next.clear();s.planned.clear();s.message=reason;
}
bool collectionMatches(bool initial=false){
    bool full=false;
    auto live=coll_items(state.collection,&full);
    if(!full||live.empty()||live.size()>128)return false;
    if(!initial)return wd_exact_same(live,state.planned);
    // Shop kits can expand into real game components. Account for each
    // exactly once and pin the entire result, including its native states.
    Items remaining=live;
    auto take=[&](uint32_t h,uint32_t variant,bool exact){
        auto it=std::find_if(remaining.begin(),remaining.end(),[&](const Item& x){return x.h==h;});
        if(it==remaining.end()||(exact&&it->v!=variant))return false;
        remaining.erase(it);return true;
    };
    if(!take(importedKit,WD_BASE,true))return false;
    for(const auto& part:remaining)for(auto kit:kit32)if(part.h==kit)return false;
    for(const auto& x:state.next){
        if(!available(x))return false;
        if(!wd_arg_extra(x.arg)&&size_t(x.arg)<g_wd_kits.size()&&!g_wd_kits[x.arg].items.empty()){
            for(auto h:g_wd_kits[x.arg].items)
                if(!h||!take(h,x.item.v,h==x.item.h))return false;
        }else if(!take(x.item.h,x.item.v,true))return false;
    }
    if(!remaining.empty())return false;
    state.planned=std::move(live);return true;
}
bool insertOne(Item item){
    vise::NativeCall n{};
    n.push_u32(state.collection);n.push_u64((uint64_t(item.v)<<32)|item.h);
    return call(nat::INSERT_OUTFIT_COLLECTION_ITEM,n)&&n.return_bool();
}
bool tick(uint64_t now){
    auto& s=state;auto& v=visual::view;
    if(!busy()||now<s.poll)return true;
    s.poll=now+50;
    if(!v.hidden||!visual::ours(v)||!visual::original(v)||!g_editor_peds.count(v.model)||
       !bs_in_maker(v.owner,v.ownerKey)||v.load!=g_load_over_gen)return false;
    if(s.phase==Confirm){
        const auto live=capture(v.copy);
        if(wd_exact_same(live,s.planned)){
            model_mesh::Textures after{};
            if(!model_mesh::read_textures(v.model,live.size(),after)||after!=s.views){
                if(now>=s.expires){
                    logf("MODEL wardrobe private texture or mesh was lost");
                    return false;
                }
                v.audit=s.poll;
                return true;
            }
            s.current=std::move(s.next);s.worn=std::move(s.planned);
            finish("Outfit confirmed on the model.");
        }else if(now<s.expires && !g_bs_sv && !g_bs_sq && allowed() && gameFront() &&
                 stream_current(s.collection,s.request) && collectionMatches() &&
                 wd_repair_layers(s.repair,v.copy,v.model,s.planned,live))return true;
        else if(!matches(live))return false;
        else if(now>=s.expires)finish("Game kept the previous outfit.");
        return true;
    }
    if(g_bs_sv||g_bs_sq||!allowed()||!gameFront()||now>=s.expires){
        finish("Try-on paused. Select the item again.");return true;
    }
    if(s.phase==Queued){
        if(!matches(capture(v.copy)))return false;
        s.collection=coll_new();
        bool ready=coll_valid(s.collection);
        for(const Item i:items(s.next))if(ready)ready=insertOne(i);
        if(!ready||!collectionMatches(true)||!stream_start(s.collection,s.request)){
            finish("Game declined this combination.");return true;
        }
        s.phase=Streaming;return true;
    }
    if(!stream_current(s.collection,s.request)){
        finish("Outfit request expired.");return true;
    }
    if(!request_loaded(s.request))return true;
    if(!matches(capture(v.copy)))return false;
    if(!collectionMatches()||!std::all_of(s.next.begin(),s.next.end(),available)||
       !stream_current(s.collection,s.request)||!visual::ours(v)||!visual::original(v)||
       !bs_in_maker(v.owner,v.ownerKey)||!allowed()||g_bs_sv||g_bs_sq){
        finish("Model or clothing changed. Retry.");return true;
    }
    // The old geometry can retire immediately. Return any edits first.
    if(!model_mesh::read_textures(v.model,s.current.empty()?1:s.worn.size(),s.views)){
        finish("Waiting for the model textures. Retry.");return true;
    }
    model_mesh::reset();s.refit=true;
    vise::NativeCall n{};n.push_handle(v.copy);n.push_u64(s.request.first);n.push_u64(s.request.second);n.push_bool(false);
    GtOwn owned(v.copy);  // 0.41.2: for the copy only (GUESS LMB-C)
    if(!call(nat::APPLY_INVENTORY_ITEM_TO_PED,n)||!n.return_bool()){
        finish("Game refused the item.");return matches(capture(v.copy));
    }
    s.repair={};s.phase=Confirm;s.expires=now+1800;s.poll=now+30;
    v.audit=s.poll;return true;
}
enum Action { Browse=2170,More,Try,RemoveAll,Source,Variants,Back,Stack };
int framing(int k){
    if(auto it=state.cameras.find(k);it!=state.cameras.end())return it->second;
    if(k==15||k==16)return 4;
    if((k>=10&&k<=12)||k==14)return 3;
    if((k>=17&&k<=21)||k==39||k==40)return 0;
    if((k>=0&&k<=6)||(k>=22&&k<=26)||k==28)return 1;
    return 2;
}
void remember(int camera){
    if(state.category>=0&&camera>=0&&camera<=4)state.cameras[state.category]=camera;
}
// A named shop garment can have several item IDs, one for each colour.
// Preserve cuts on different bodies and keep unnamed NPC items independent.
uint64_t family(uint32_t h){
    auto p=wd_find(h);
    if(!p||!p->name||p->name>=std::size(wd::STR)||!wd::STR[p->name][0])return h;
    return (1ull<<63)|(uint64_t(p->cat)<<32)|(uint64_t(p->sex)<<16)|p->name;
}
std::string label(const Choice& x,bool heading){
    auto p=wd_find(x.item.h);
    if(!p||family(x.item.h)==x.item.h)return wd_arg_label(x.arg);
    if(heading)return wd::STR[p->name];
    if(wd_arg_extra(x.arg)){
        const auto& e=g_wd_extra[size_t(x.arg-WD_XARG)];
        if(e.stock)return wd_arg_label(x.arg);
    }
    if(p->var&&p->var<std::size(wd::STR)&&wd::STR[p->var][0])return wd::STR[p->var];
    return wd_arg_label(x.arg);
}
constexpr int limit=16;
void browse(int k){
    auto& s=state;s.category=-1;s.offset=0;s.catalog.clear();
    s.variants.clear();s.expanded=-1;s.returnOffset=0;
    if(!permitted(k))return;
    s.category=k;
    auto add=[&](int arg){
        if(!wd_arg_ok(arg))return;
        Choice pick{arg,k,wd_arg_item(arg)};
        if(!available(pick))return;
        const bool extra=wd_arg_extra(arg);
        const auto* row=extra?&g_wd_extra[size_t(arg-WD_XARG)]:nullptr;
        const int source=!row||(row->stock&&row->stock->shop)?1:row->model?2:3;
        if(s.source&&s.source!=source)return;
        auto& group=s.variants[family(pick.item.h)];
        if(group.empty())s.catalog.push_back(pick);
        if(std::none_of(group.begin(),group.end(),[&](auto x){return x.item==pick.item;}))group.push_back(pick);
    };
    for(int i:wd_kind_list(k))add(i);
    if(size_t(k)<g_wd_extra_kind.size())
        for(auto i:g_wd_extra_kind[size_t(k)])add(WD_XARG+int(i));
}
bool selected(Item item){
    for(const auto& row:state.current)if(row.item==item)return true;
    return false;
}
bool act(int action,int k,std::string& hint,int& selection){
    if(action<Browse||action>Stack)return false;
    auto& s=state;
    if(busy()||!visual::view.hidden){hint="Waiting for the model.";return true;}
    if(action==Stack){s.stack=!s.stack;return true;}
    if(action==Browse){
        s.source=0;browse(k);selection=0;
        if(s.category>=0)cc_cam_view(framing(k));
        return true;
    }
    if(action==Source){
        if(k>=0&&k<4&&s.category>=0){s.source=k;browse(s.category);selection=0;}
        return true;
    }
    if(action==Variants){
        if(s.expanded!=-1)return true;
        auto it=std::find_if(s.catalog.begin(),s.catalog.end(),[&](auto x){return x.arg==k;});
        if(it==s.catalog.end()||!available(*it))return true;
        const auto& variants=s.variants.at(family(it->item.h));
        if(variants.size()<2)return true;
        s.returnOffset=s.offset;s.offset=0;s.expanded=k;s.catalog=variants;selection=0;
        return true;
    }
    if(action==Back){
        const int prior=s.returnOffset;
        browse(s.category);selection=0;
        if(prior<int(s.catalog.size()))s.offset=prior;
        return true;
    }
    if(action==More){
        if(k>=0&&k<int(s.catalog.size())&&k%limit==0)s.offset=k;
        selection=0;return true;
    }
    Layers next;
    if(action==Try){
        auto it=std::find_if(s.catalog.begin(),s.catalog.end(),[&](const Choice& c){return c.arg==k;});
        if(it==s.catalog.end()||!available(*it)){hint="Clothing changed. Reopen this category.";return true;}
        const bool remove=selected(it->item);
        for(auto x:s.current){
            if(x.item.h==it->item.h)continue;
            const bool additive=s.stack && modmee::wardrobe::clothing(x.kind) && modmee::wardrobe::clothing(it->kind);
            if(!remove && x.kind==it->kind)continue;
            if(!remove&&!additive&&((modmee::wardrobe::blocked(it->kind)&modmee::wardrobe::bit(x.kind))||
               (!modmee::wardrobe::layers(x.kind,it->kind)&&wd_share_place(wd_places(x.item.h),wd_places(it->item.h)))))continue;
            next.push_back(x);
        }
        if(!remove && next.size()>=127){hint="Remove a layer first.";return true;}
        if(!remove)next.push_back(*it);
    }else if(s.current.empty())return true;
    s.next=std::move(next);s.phase=Queued;s.expires=GetTickCount64()+10000;s.poll=0;
    hint="Trying on clothing...";return true;
}
void rows(CcView& v){
    const auto& s=state;
    cc_row(v,2,"GAME WARDROBE");
    cc_row(v,4,"Wear one item per category over this model. Select again to remove.");
    cc_row(v,0,"Clothing fit",Stack,0,s.stack?"Layered":"Classic");
    if(!s.current.empty())cc_row(v,0,"Remove game layers",RemoveAll,0,std::to_string(s.current.size()));
    if(s.category<0){
        for(int p:{3,4}){
            cc_row(v,2,p==3?"Clothing":"Accessories");
            for(int k:WD_PAGES[p].kinds)cc_row(v,0,WD_SHORT[k],Browse,k);
        }
        return;
    }
    if(s.expanded!=-1){
        cc_row(v,0,"Back to items",Back);
        if(!s.catalog.empty()&&wd_arg_ok(s.catalog.front().arg))cc_row(v,2,label(s.catalog.front(),true));
    }
    else{
        cc_row(v,0,"All categories",Browse,-1);
        static const char* labels[]={"All items","Shop","NPC","Other styles"};
        cc_row(v,0,"Source",Source,(s.source+1)%4,labels[s.source]);
    }
    const int n=int(s.catalog.size()),end=std::min(n,s.offset+limit);
    cc_row(v,2,std::string(WD_SHORT[s.category])+"   "+(n?std::to_string(s.offset+1)+"-"+std::to_string(end)+" / "+std::to_string(n):"No compatible items"));
    if(s.offset)cc_row(v,0,"Previous",More,s.offset-limit);
    for(int i=s.offset;i<end;i++){
        auto& x=s.catalog[i];const bool on=selected(x.item);
        if(!wd_arg_ok(x.arg)||!(wd_arg_item(x.arg)==x.item))continue;
        const auto& group=s.variants.at(family(x.item.h));
        if(s.expanded==-1&&group.size()>1){
            const bool worn=std::any_of(group.begin(),group.end(),[](auto y){return selected(y.item);});
            cc_row(v,0,label(x,true),Variants,x.arg,std::to_string(group.size())+" styles",worn);
        }else cc_row(v,0,s.expanded<0?wd_arg_label(x.arg):label(x,false),Try,x.arg,on?"Remove":"Try on",on);
    }
    if(end<n)cc_row(v,0,"Next",More,end);
}
}

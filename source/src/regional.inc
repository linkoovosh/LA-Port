namespace regional_ui {
using ::regional::Spread;
constexpr int adjust=1850;
template<class Fn> void members(int group,Fn visit){
    int i=0;
    if(group==0){
        for(const auto& p:CC_PAIRS)if(p.fat){
            if(cg_has(p.m) && cg_has(p.l)) visit(i,p.m,p.l);
            ++i;
        }
    }else for(auto id:CC_MUSCLE){
        if(cg_has(id))visit(i,id,0u);
        ++i;
    }
}
void rows(CcView& v){
    for(int g:{0,1}){
        Spread spread;
        members(g,[&](int,uint32_t m,uint32_t l){spread.add(cg_pair(m,l));});
        if(!spread.count)continue;
        float a=g_regions[g].amount;
        char value[64];
        snprintf(value,sizeof value,"%+.2f%s (%d/%d)",a,spread.mixed?" mixed":"",spread.count,g?14:12);
        cc_row_slider(v,g?"Regional muscle":"Regional fat",value,a,-1,1,0,a!=0,adjust,g);
        v.rows.back().transaction=g_cc_who;
    }
}
void set(const CcRow& r,bool drag,float frac,int step,bool reset){
    int g=r.arg;
    if(g<0 || g>1 || r.transaction!=g_cc_who || g_cc.page!=P_BODY || g_pe.on ||
       g_load_screen || g_load_now || !g_subj.on || g_subj.who!=g_cc_who ||
       g_doll.st!=CcDoll::On || g_doll.veiled || g_doll.model || g_bs_on ||
       g_subj.cross || r.rest || !std::isfinite(frac))return;
    auto& state=g_regions[g];
    float amount=reset?0.f:std::clamp(std::round((drag?2*frac-1:state.amount+.05f*step)*100)/100,-1.f,1.f);
    if(amount==state.amount)return;
    bool marked=false;
    members(g,[&](int i,uint32_t m,uint32_t l){
        if(!marked){cc_mark(adjust*4096+g);marked=true;}
        float lo,hi;
        cg_pair_range(m,l,lo,hi);
        float cur=cg_pair(m,l);
        auto& raw=state.original[i];
        if(!raw.captured && state.applied[i]==0){
            raw={true,g_cc_over.count(m)!=0,l&&g_cc_over.count(l)!=0,cg_val(m),l?cg_val(l):0.f,cur};
        }
        if(std::fabs(cur-raw.expected)>.00001f){
            // A later fine edit now owns the pair. Keep its change on reset.
            raw.hasMore=raw.hasLess=false;
            raw.captured=false;
        }
        bool restore=amount==0 && raw.captured;
        float next=state.target(g!=0,i,cur,amount,lo,hi);
        if(restore){
            auto put=[](uint32_t id,bool active,float value){
                if(!id)return;
                if(active)g_cc_over[id]=value;
                else g_cc_over.erase(id);
                cc_retry_slider(id);
            };
            put(m,raw.hasMore,raw.more);
            put(l,raw.hasLess,raw.less);
            cc_touch();
        }else if(std::fabs(next-cur)>.00001f)cg_pair_add(m,l,next-cur,false);
        raw.expected=cg_pair(m,l);
        if(amount==0)raw={};
    });
}
}

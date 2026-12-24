// The base is immutable. Replay overrides only after the original has been
// read back on the private actor. Never key these drafts by model alone.
namespace sharing {
struct Draft {
    variants::Look base;
    std::string name;
    int skin=0;
    float size=0;
    std::map<uint32_t,float> controls;
    WearSet wear;
    std::string encode() const {
        auto look=base.encode();
        if (look.empty() || name.empty() || ix::display_name(name)!=name ||
            skin < -100 || skin>100 || !std::isfinite(size) || (size && (size<.7f || size>1.3f)) ||
            controls.size()>2000) return {};
        std::string data="MMCHAR 1\n"+name+"\n"+hex(skin+100)+"\n"+hex(std::bit_cast<uint32_t>(size))+"\n";
        for (auto [id,v]:controls) {
            if (!id || !std::isfinite(v) || v<CC_MIN_CTL || v>CC_MAX_CTL) return {};
            data+="c "+hex(id)+" "+hex(std::bit_cast<uint32_t>(v))+"\n";
        }
        auto piece=[](Item x) {
            char b[24];
            snprintf(b,sizeof b," %08x:%08x",x.h,x.v);
            return std::string(b);
        };
        for (auto& [k,items]:wear.kinds) {
            data+="wear "+std::to_string(k);
            for (auto x:items) data+=piece(x);
            data+="\n";
        }
        for (auto x:wear.tattoo_off) data+="wearoff 38"+piece(x)+"\n";
        data+=look;
        data+="seal "+hex(digest(data))+"\n";
        return data.size()<=ix::MAX_BYTES?data:std::string{};
    }
    static bool decode(std::string_view bytes,Draft& result) {
        if (bytes.empty() || bytes.size()>ix::MAX_BYTES) return false;
        Draft d;
        if (bytes.starts_with("MMNPC ")) {
            if (!variants::Look::decode(bytes,d.base)) return false;
            d.name="Original "+hex(digest(bytes));
            d.skin=d.base.skin;
            d.size=d.base.size;
        } else {
            auto tail=bytes;
            auto line=[&] {
                const auto i=tail.find('\n');
                if (i==tail.npos) { tail={}; return std::string_view{}; }
                auto s=tail.substr(0,i);
                tail.remove_prefix(i+1);
                return s;
            };
            auto number=[](std::string_view s,uint32_t& n) {
                if (s.empty() || s.size()>8) return false;
                auto r=std::from_chars(s.data(),s.data()+s.size(),n,16);
                return r.ec==std::errc() && r.ptr==s.data()+s.size();
            };
            if (line()!="MMCHAR 1") return false;
            d.name=line();
            uint32_t a=0,b=0;
            if (!number(line(),a) || a>200 || !number(line(),b)) return false;
            d.skin=int(a)-100;
            d.size=std::bit_cast<float>(b);
            int rows=0;
            while (!tail.starts_with("MMNPC ")) {
                auto row=line();
                if (row.empty() || row.size()>1200 || ++rows>3000) return false;
                if (row.starts_with("c ")) {
                    auto p=row.find(' ',2);
                    if (p==row.npos || !number(row.substr(2,p-2),a) || !number(row.substr(p+1),b) ||
                        !d.controls.emplace(a,std::bit_cast<float>(b)).second) return false;
                } else if ((!row.starts_with("wear ") && !row.starts_with("wearoff ")) ||
                    !modmee::Document::wardrobe(row,WD_N) || !wd_read_line(std::string(row).c_str(),d.wear)) return false;
            }
            if (!variants::Look::decode(tail.substr(0,tail.find("seal ")),d.base) || d.encode()!=bytes) return false;
        }
        if (!variants::acceptable(d.base)) return false;
        result=std::move(d);
        return true;
    }
};
// Some older person exports embed the full snapshot as "nv " rows.
// The generic legacy reader ignores these. Recover all of them or refuse.
bool legacyDraft(std::string_view bytes,const ix::File& f,Draft& d)
{
    bool marker=false;
    std::string snapshot;
    int dropped=0;
    while (!bytes.empty()) {
        auto i=bytes.find('\n');
        auto row=bytes.substr(0,i);
        bytes.remove_prefix(i==bytes.npos?bytes.size():i+1);
        if (row.ends_with('\r')) row.remove_suffix(1);
        if (row=="label") ++dropped; // Empty legacy label was trimmed by ix::write.
        else if (row.starts_with("variant ")) {
            if (marker || row!="variant 1") return false;
            marker=true;
            ++dropped;
        } else if (row.starts_with("nv ")) {
            snapshot+=row.substr(3);
            snapshot+='\n';
            ++dropped;
        }
    }
    if (!marker || dropped!=f.dropped || !variants::Look::decode(snapshot,d.base) || d.base.model!=f.h.model) return false;
    d.name=f.h.name;
    bool sized=false,tinted=false;
    for (auto& row:f.body) {
        if (row.starts_with("wear")) {
            if (!modmee::Document::wardrobe(row,WD_N) || !wd_read_line(row.c_str(),d.wear)) return false;
        } else if (row.starts_with("size ")) {
            if (sized) return false;
            auto r=std::from_chars(row.data()+5,row.data()+row.size(),d.size);
            if (r.ec!=std::errc{} || r.ptr!=row.data()+row.size()) return false;
            sized=true;
        } else if (row.starts_with("skin ")) {
            if (tinted) return false;
            auto r=std::from_chars(row.data()+5,row.data()+row.size(),d.skin);
            if (r.ec!=std::errc{} || r.ptr!=row.data()+row.size()) return false;
            tinted=true;
        } else if (row.starts_with("ctl ")) {
            const auto pos=row.find(' ',4);
            if (pos==row.npos) return false;
            uint32_t id=0;
            float v=0;
            auto a=std::from_chars(row.data()+4,row.data()+pos,id,16);
            auto b=std::from_chars(row.data()+pos+1,row.data()+row.size(),v);
            if (a.ec!=std::errc{} || a.ptr!=row.data()+pos || b.ec!=std::errc{} ||
                b.ptr!=row.data()+row.size() || !d.controls.emplace(id,v).second) return false;
        } else if (!row.starts_with("model ") && !row.starts_with("label ")) return false;
    }
    return sized && !d.encode().empty();
}
bool current(Draft& d)
{
    const auto& s=g_pe;
    if (!s.on || !s.base_ok || !s.model) return false;
    if (!s.variant.empty()) {
        if (!variants::Look::decode(s.variant,d.base) || d.base.model!=s.model) return false;
    } else {
        d.base.model=s.model;
        d.base.frame=d.base.size=s.own;
        d.base.kit=s.look?0:npc_own_kit();
        d.base.outfit=s.look?s.look_items:npc_own();
        d.base.controls=s.look?s.look_dofs:s.base;
    }
    d.name=ix::display_name(s.label);
    if (d.name.empty()) d.name="NPC "+hex(s.model);
    d.size=s.size;
    d.skin=s.skin;
    d.controls.insert(s.over.begin(),s.over.end());
    d.wear=s.wear;
    return variants::acceptable(d.base);
}
bool preserve(const Draft& d,Path* saved=nullptr)
{
    Draft check;
    const auto bytes=d.encode();
    return Draft::decode(bytes,check) &&
        keep(recovery(),"base-",d.base.encode(),".mmnpc") &&
        keep(recovery(),"draft-",bytes,".mmchar") &&
        (!saved || keep(library(),"npc-",bytes,".mmchar",saved));
}
std::map<int,Draft> retry;
bool guard()
{
    if (!g_pe.on || !g_pe.dirty) return true;
    Draft draft;
    if (current(draft)) {
        if (preserve(draft)) { retry.erase(g_pe.session); return true; }
        retry[g_pe.session]=std::move(draft);
        g_cc_note="Backup failed. Draft kept in memory. Check modmee_saved and retry Save.";
    } else g_cc_note="Draft cannot be captured safely. Wait for a stable preview or restore the original.";
    return false;
}
bool closing()
{
    static int session=0;
    static double until=0;
    if (guard()) return true;
    // A disk error must never trap the player in the editor.
    if (session==g_pe.session && g_now<until) { session=0; return true; }
    session=g_pe.session;
    until=g_now+5;
    g_cc_note+=retry.count(session)?" Close again within 5s to leave with a memory copy only.":
        " Close again within 5s to discard this unreadable preview.";
    return false;
}
std::string apply(const Draft& draft)
{
    auto& s=g_pe;
    if (!s.on || !s.base_ok || s.model!=draft.base.model || s.variant!=draft.base.encode()) return "Preview changed. Load again.";
    int missing=0;
    for (auto [id,v]:draft.controls) {
        if (pe_offered(id) && id!=0x0b8484e2u) s.over[id]=v;
        else ++missing;
    }
    s.skin=draft.skin;
    s.size=draft.size>s.own+.002f && s.own<=CC_MAX_SIZE ?
        std::clamp(draft.size,std::max(s.own,CC_MIN_SIZE),CC_MAX_SIZE):0;
    s.variant_size=draft.size;
    s.wear=draft.wear;
    g_ix_probe_left=64;
    auto unavailable=[&](Item x){
        if (ix_known(x.h)) return false;
        logf("NPC draft: missing item %08x",x.h);
        ++missing;
        return true;
    };
    for (auto it=s.wear.kinds.begin();it!=s.wear.kinds.end();) {
        auto& row=it->second;
        const bool had=!row.empty();
        std::erase_if(row,unavailable);
        if (had && row.empty()) it=s.wear.kinds.erase(it);
        else ++it;
    }
    std::erase_if(s.wear.tattoo_off,unavailable);
    ++g_wd_gen;
    s.changed();
    return "Partial NPC preview: "+draft.name+". "+std::to_string(missing)+
        " missing items/controls. Height, colours and hidden details unverified. World unchanged.";
}
} // sharing

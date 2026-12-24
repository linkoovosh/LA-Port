// Script-thread only. No new native, hook, asset lookup or model-cache write.
bool hc_variant_ids(uintptr_t ped,std::vector<Item>& ids);
namespace variants {
using Look=modmee::npc::Look<Item>;
using modmee::npc::hex;
using modmee::npc::digest;
using modmee::npc::listed;
using modmee::npc::Kits;

bool allowed(uint64_t m)
{
    return m && !model_child(m) && !not_offered(m) && m!=CC_DOLL_JASON &&
        std::find(g_copy_models.begin(),g_copy_models.end(),m)==g_copy_models.end();
}
bool acceptable(const Look& x)
{
    std::string why;
    return x.valid() && allowed(x.model) &&
        src_adult(x.outfit,0,x.model,why,x.frame*1.435f) &&
        src_adult(x.pieces(),0,x.model,why,x.frame*1.435f);
}
auto supported_controls(const Look& x) -> std::vector<std::pair<uint32_t,float>>
{
    auto v=x.controls;
    std::erase_if(v,[](auto p){return p.first==0x0b8484e2u || p.second<CC_MIN_CTL || p.second>CC_MAX_CTL;});
    return v;
}
bool available()
{
    return !g_load_now && !g_load_screen && g_wear_ok && g_pool_ok && g_shape_ok && g_spawn_ok &&
        site_ok(S_MODEL_REQUEST_RELEASE);
}
Kits catalogue(uint64_t m)
{
    if (!available() || !allowed(m) || model_id_of(m)==INVALID_MODEL_ID) return {};
    bool complete=false;
    auto entries=model_outfits(m,&complete);
    return complete ? modmee::npc::enumerate(entries) : Kits{};
}
bool read(vise::NativeHandle h,uintptr_t p,uint64_t m,Look& out)
{
    auto current=[&]{
        if (!p || !h.valid() || !exists(h) || entity_model(h)!=m) return false;
        auto actual=entity_guid(p);
        return actual.valid() && actual.lo==h.lo && actual.hi==h.hi;
    };
    if (g_load_now || g_load_screen || !g_pool_ok || !g_shape_ok || !allowed(m) || !current()) return false;
    auto collection=[&](bool app) {
        uint32_t c=coll_new();
        std::vector<Item> items;
        if (coll_valid(c)) {
            bool complete=false;
            if (app ? coll_capture_appearance(c,h) : coll_capture(c,h)) items=coll_items(c,&complete);
            coll_release(c);
            if (!complete) items.clear();
        }
        return items;
    };
    Look x;
    x.model=m;
    x.kit=equipped_outfit(h);
    x.outfit=collection(false);
    x.appearance=collection(true);
    x.frame=frame_of(p);
    x.controls=read_body(p);
    x.hairRead=hc_variant_ids(p,x.hair);
    if (g_pe.on && p==cc_doll_ptr()) x.skin=g_pe.skin;
    else for (const auto& edit:g_npc_edits) if (edit.model==m) x.skin=edit.skin;
    float mat[16];
    if (safe_read(p+0x40,mat,sizeof mat) && std::isfinite(mat[7]) &&
        std::fabs(mat[7]-mat[11])<1e-5f && std::fabs(mat[7])<0.3f) x.size=1.f+mat[7];
    std::string why;
    if (!current() || !acceptable(x) || !src_adult(x.outfit,p,m,why) ||
        x.kit!=equipped_outfit(h) || !Look::same_items(x.outfit,collection(false)) || !current()) return false;
    out=std::move(x);
    return true;
}
struct Entry {
    Look look;
    std::string id;
    bool incoming=false;
};
struct Candidate {
    uintptr_t ptr=0;
    vise::NativeHandle id{};
    Look snapshot;
    float distance=0, alignment=-1;
};
// Outfits brought into memory one after another until the game takes every saved piece (below, search_step).
struct Search {
    struct Outfit { uint64_t model=0; uint32_t kit=0; bool ours=false; };  // ours: asked for by this search
    static constexpr double limit=60.0;
    std::vector<Outfit> left, held;  // still to try; those that brought pieces along: kept in memory
    Outfit now;
    size_t tried=0, all=0;
    int refused=0;                   // pieces the game still refuses
    double since=0, at=0;
    bool on=false;
};
struct Browser {
    std::vector<Candidate> crowd;
    int suggested=-1, selected=-1;
    uintptr_t observer=0;
    vise::NativeHandle observerId{};
    enum Page { Closed, Models, Outfits, Library, Crowd, Preview } page=Closed, parent=Models;
    int modelIndex=-1, session=0;
    uint64_t model=0;
    uint32_t load=0;
    std::string search;
    Kits kits;
    std::vector<Entry> entries;
    std::map<std::pair<uint64_t,uint32_t>,Look> frozen;
    uint32_t lead=0;
    bool returning=false;
    Look target,captured;
    bool checked=false, matched=false, equipped=false;
    double next=0;
    Search find;
    int differ=0;      // saved pieces the game left off the dressed copy
    std::string why;   // why the last person could not be loaded, for the player
    unsigned revision=1;
    int invalid=0;
    bool loading() const { return page==Preview && !session; }
    void refreshBinding() {
        static unsigned sequence=1;
        revision=++sequence;
    }
    void show(Page p) {
        page=p;
        refreshBinding();
        g_cc.sel=0;
        ++g_cc.top;
        g_cc.search.clear();
        g_su_reselect=true;
    }
} ui;

std::filesystem::path folder(const char* name)
{
    return g_dir / L"modmee_variants" / name;
}
bool store(const Look& x,const char* name)
{
    if (!acceptable(x)) return false;
    const auto bytes=x.encode();
    auto dir=folder(name);
    std::error_code ec;
    std::filesystem::create_directories(dir,ec);
    if (ec) return false;
    auto path=dir/(hex(x.model)+"-"+hex(digest(bytes))+".mmnpc");
    auto verify=[&](const auto& file) {
        Look y;
        return Look::read(_wfopen(file.c_str(),L"rb"),y) && y.encode()==bytes;
    };
    if (std::filesystem::exists(path,ec)) return verify(path);
    return !ec && publish_file(path,false,[&](FILE* f){
        return std::fwrite(bytes.data(),1,bytes.size(),f)==bytes.size();
    },verify);
}
void scan()
{
    ui.entries.clear();
    ui.invalid=0;
    std::set<std::string> seen;
    for (auto name:{"saved","import"}) {
        const auto dir=folder(name);
        std::error_code ec;
        std::filesystem::create_directories(dir,ec);
        for (auto it=std::filesystem::directory_iterator(dir,ec);!ec && it!=std::filesystem::directory_iterator();it.increment(ec)) {
            if (it->path().extension()!=L".mmnpc" || it->is_symlink(ec) || !it->is_regular_file(ec)) continue;
            Look x;
            if (!Look::read(_wfopen(it->path().c_str(),L"rb"),x) || !acceptable(x)) { ++ui.invalid; continue; }
            auto bytes=x.encode();
            if (seen.insert(bytes).second) ui.entries.push_back({std::move(x),hex(digest(bytes)),name[0]=='i'});
        }
        if (ec) ++ui.invalid;
    }
    std::sort(ui.entries.begin(),ui.entries.end(),[](auto& a,auto& b){return a.id<b.id;});
    ++ui.revision;
}
// Saved pieces that are not on the body (-1: another body, so another person). A person saved with one list for both
// reads (from the list, or with somebody's look: no appearance list) has them in either read.
int missing(const Look& x,const Look& got)
{
    const auto on=x.appearance.empty() ? got.pieces() : got.outfit;
    if (!npc_same_body(x.outfit,on)) return -1;
    int n=0;
    for (const auto& i:x.outfit) n+=!contains(on,i.h);
    return n;
}
bool wears(const Look& x,const Look& got)
{
    return Look::same_items(x.outfit,got.outfit) ||
        (x.appearance.empty() && Look::same_items(x.outfit,got.pieces()));
}
// The outfit the copy is made in. A saved person brings their own pieces along: if the game does not get that outfit
// into memory within hold_outfit's 8 s, the copy is made all the same and the pieces are seen to on it.
bool outfit_ready(uint64_t model,uint32_t kit)
{
    const int in=kit?hold_outfit(model,kit):2;
    return in==2 || (in==1 && !ui.target.outfit.empty());
}
// #113. The game takes a person's pieces only while the outfit they come from is in memory. A saved person can name
// another one: up to 0.41.2 a person picked from the list was saved with the pieces of their record beside the outfit
// of the editor's fresh copy, and one in somebody's look without any. The game then refused pieces and the load ended
// without a word. So the outfits the refused pieces can come from are brought into memory one after another, each
// piece's own person first, and those that bring pieces along stay. False: nothing is left to try.
bool search_step(const Look& x,const std::vector<uint32_t>& refused)
{
    auto& s=ui.find;
    const int n=int(refused.size());
    if (!s.on) {
        s.on=true;
        s.since=g_now;
        s.refused=n;
        std::vector<uint64_t> people;
        for (auto h:refused)
            if (const auto m=outfit_owner(h); m && std::find(people.begin(),people.end(),m)==people.end()) people.push_back(m);
        if (std::find(people.begin(),people.end(),x.model)==people.end()) people.push_back(x.model);
        std::vector<Search::Outfit> rest;
        for (auto m:people) {
            bool first=true;
            for (auto [kit,pick]:modmee::npc::enumerate(model_outfits(m))) {
                if (m!=x.model || kit!=g_npc.worn_kit) (first ? s.left : rest).push_back({m,kit});
                first=false;
            }
        }
        s.left.insert(s.left.end(),rest.begin(),rest.end());
        s.all=s.left.size();
        logf("person edit: %d of the %zu saved pieces of model %016llx are refused while outfit %08x is in memory - trying the %zu outfits they can come from",
             n,x.pieces().size(),static_cast<unsigned long long>(x.model),g_npc.worn_kit,s.all);
    } else if (s.now.model) {
        if (n<s.refused) {
            logf("person edit: outfit %08x of model %016llx brings %d of the refused pieces, %d left",s.now.kit,
                 static_cast<unsigned long long>(s.now.model),s.refused-n,n);
            s.refused=n;
            s.held.push_back(s.now);
        } else if (s.now.ours) hold_drop(s.now.model,s.now.kit);
        s.now={};
    }
    if (s.left.empty() || g_now-s.since>Search::limit) return false;
    s.now=s.left.front();
    s.left.erase(s.left.begin());
    s.now.ours=!hold_known(s.now.model,s.now.kit);
    s.at=g_now;
    ++s.tried;
    return true;
}
// Every outfit in use stays asked for. False: the one being tried is still on its way.
bool search_loaded(uint64_t model)
{
    auto& s=ui.find;
    if (!s.on) return true;
    if (g_npc.worn_kit) hold_outfit(model,g_npc.worn_kit);
    for (const auto& o:s.held) hold_outfit(o.model,o.kit);
    return !s.now.model || hold_outfit(s.now.model,s.now.kit)!=0 || g_now-s.at>4.0;
}
// All pieces are in: the outfit of their own that brought them is the person's from now on (their file, and the world).
void search_done(Look& x)
{
    auto& s=ui.find;
    if (!s.on) return;
    if (s.now.model) s.held.push_back(s.now), s.now={};
    for (const auto& o:s.held)
        if (o.model==x.model) x.kit=g_npc.worn_kit=o.kit;
    logf("person edit: every saved piece of model %016llx is taken after %zu of %zu outfits, %.1f s (outfit %08x)",
         static_cast<unsigned long long>(x.model),s.tried,s.all,g_now-s.since,x.kit);
}
// Prepare the still-invisible F5 stand-in. A stock kit is one addressed
// spawn, verified before reveal. A preset always sends its own pieces.
enum class Result { Waiting, Ready, Failed };
Result fail(std::string why)
{
    ui.why=std::move(why);
    return Result::Failed;
}
Result prepare(CcDoll& d)
{
    auto& x=ui.target;
    if (!g_cc.open || !d.want || d.model!=x.model) return fail("");  // the player's own doing
    if (ui.load!=g_load_over_gen || !available()) return fail("A loading screen came in between. Load this person again.");
    if (g_now-d.at>(ui.find.on?Search::limit+15.0:15.0))
        return fail(d.mir==3 ? "The game put other clothes on this person than the saved ones. Nothing changed." :
            x.outfit.empty() ? "The game gave this person another outfit than the chosen one. Nothing changed." :
            "The game did not finish loading this person. Wait a moment, then load them again.");
    if (g_now-d.at<0.6) return Result::Waiting;
    if (!d.ptr) d.ptr=ped_ptr_by_handle(d.h);
    const auto p=d.ptr;
    if (!p) return Result::Waiting;
    const auto current=entity_guid(p);
    if (p==real_player_ptr() || entity_model(d.h)!=x.model || !current.valid() ||
        current.lo!=d.h.lo || current.hi!=d.h.hi) return fail("The game took this person's copy away. Load them again.");
    if (d.mir==2) {
        if (!request_loaded(d.req)) return Result::Waiting;
        bool complete=false;
        const auto built=coll_items(d.coll,&complete);
        bool ok=complete && Look::same_items(d.mirror,built) && stream_apply(d.h,d.coll,d.req);
        coll_release(d.coll);
        d.coll=0xFFFFFFFF;
        d.mir=3;
        d.mir_at=g_now;
        return ok ? Result::Waiting : fail("The game did not put the saved clothes on this person. Load them again.");
    }
    if (d.mir==3 && g_now-d.mir_at<0.35) return Result::Waiting;
    if (g_now<ui.next) return Result::Waiting;
    ui.next=g_now+0.15;
    if (!search_loaded(x.model)) return Result::Waiting;
    Look got;
    if (!read(d.h,p,d.model,got)) return Result::Waiting;
    if (x.outfit.empty()) {
        if (!x.kit || got.kit!=x.kit) return Result::Waiting;
        if (got.controls.size()<20 && g_now-d.at<4.0) return Result::Waiting;
        x=got;
        ui.frozen[{x.model,x.kit}]=x;
    } else if (!d.mir) {
        g_npc.fresh=got.outfit;
        g_npc.fresh_kit=got.kit;
        d.mirror=x.pieces();
        d.coll=coll_new();
        if (!coll_valid(d.coll)) return fail("The game did not answer. Load this person again.");
        int bad=0;
        std::vector<uint32_t> refused;
        insert_items(d.coll,d.mirror,&bad,nullptr,&refused);
        if (bad) {
            coll_release(d.coll);
            d.coll=0xFFFFFFFF;
            if (search_step(x,refused)) return Result::Waiting;
            return fail("The game refuses "+std::to_string(bad)+" of the "+std::to_string(d.mirror.size())+
                " saved clothes and body parts. Nothing changed.");
        }
        search_done(x);
        if (!stream_start(d.coll,d.req)) return fail("The game did not load the saved clothes. Load this person again.");
        d.mir=2;
        return Result::Waiting;
    } else if (!wears(x,got)) {
        // The game may leave a piece off a dressed body (hair under a hat). 4 s after the put-on that is how they look:
        // the person is loaded, and the player is told how many pieces differ.
        const int n=missing(x,got);
        if (d.mir!=3 || g_now-d.mir_at<4.0 || n<0 || size_t(n)*10>x.outfit.size()) return Result::Waiting;
        ui.differ=n+1;
        logf("person edit: %d of the %zu saved pieces of model %016llx are not on the copy 4 s after they went on - shown as they are",
             n,x.outfit.size(),static_cast<unsigned long long>(x.model));
    }
    d.mir=0;
    d.mirror.clear();
    g_npc.checked=true;
    if (g_npc.fresh.empty()) g_npc.fresh=got.outfit, g_npc.fresh_kit=got.kit;
    g_npc.worn=g_npc.fresh;
    return Result::Ready;
}
void attach()
{
    const auto& x=ui.target;
    auto& s=g_pe;
    // Discard inherited model-wide overrides only on this private copy.
    s.saved=s.dirty=false;
    s.wear={};
    s.over.clear();
    s.skin=x.skin;
    s.size=0;
    s.look=x.model;
    s.look_label="NPC variant";
    s.look_apply=0;
    s.look_items=x.pieces();
    s.look_dofs=supported_controls(x);
    s.look_of.clear();
    for (auto [id,v]:s.look_dofs) s.look_of[id]=v;
    s.variant=x.encode();
    s.variant_outfit=x.outfit;
    s.kit=g_npc.worn_kit;
    s.variant_size=x.size;
    ui.session=s.session;
    ui.next=g_now+1;
    g_cc.page=P_PEOPLE;
    g_cc_note="Preview only. Checking equipped pieces and body controls.";
}
void check()
{
    if (ui.page!=Browser::Preview || !ui.session || ui.session!=g_pe.session ||
        !g_pe.base_ok || g_now<ui.next || !in_owner_script(g_doll.owner)) return;
    ui.next=g_now+1;
    Look result;
    ui.checked=true;
    ui.equipped=read(g_doll.h,g_doll.ptr,ui.target.model,result) &&
        (wears(ui.target,result) || (ui.differ && unsigned(missing(ui.target,result))<unsigned(ui.differ)));
    ui.matched=ui.equipped && ui.target.matches(result);
}
} // namespace variants

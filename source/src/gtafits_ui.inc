// Clothes page. Network results cannot issue actions. Only Try reaches
// the regular wardrobe edit transaction, after all selected rows revalidate.
bool wd_outer_eligible(Item);
namespace gf {
using namespace gtafits;
struct Pick {
    int arg=-1;
    std::string reason;
    bool adapted=false,conflict=false,chosen=false,named=false,idOnly=false,failed=false;
};
struct Screen {
    bool open=false,loading=false,studio=false;   // studio: FurrVI Studio's saved looks (furrvi_studio.inc)
    int filter=0,page=0,saved=1,lead=0;
    std::string detail,error,query;
    std::vector<size_t> hits;
    uint64_t photoDue=0;
    std::vector<Card> cards;
    Outfit outfit;
    std::vector<Pick> picks;
} ui;
uint64_t revision=1;
int lead(){
    return g_cc_who==PERSCHAR_JASON && wd_clothing_body()==2?1:
           g_cc_who==PERSCHAR_LUCIA && wd_clothing_body()==1?2:0;
}
bool indexed(){return wd_kits_ready() && g_wd_slots_done && !g_wd_unavailable;}
std::string fullName(const wd::Piece& p) {
    std::string s=wd::STR[p.name];
    if(p.var)s+=" ("+std::string(wd::STR[p.var])+")";
    return s;
}
// GTAFits labels keep Latin accents (an acute e in Ombre). Wardrobe names are ASCII.
std::string plain(const std::string& s) {
    static constexpr char latin[]="AAAAAA\0CEEEEIIII\0NOOOOO\0OUUUUY\0\0aaaaaa\0ceeeeiiii\0nooooo\0ouuuuy\0y";
    static_assert(sizeof latin==65);
    std::string o;
    for(size_t i=0;i<s.size();++i){
        const auto c=static_cast<unsigned char>(s[i]);
        const auto d=i+1<s.size()?static_cast<unsigned char>(s[i+1]):0u;
        if(c==0xC3 && d>=0x80 && d<=0xBF && latin[d-0x80]){o+=latin[d-0x80];++i;}
        else o+=s[i];
    }
    return o;
}
// A clothing or accessory ID this wardrobe does not list: accept the one
// garment with exactly the shop name, preferring this body's cut.
const wd::Piece* byName(const std::string& label,int target) {
    const wd::Piece* hit[2]{};
    int n[2]{};
    for(auto& p:wd::PIECES){
        if(!p.name || !su_outfit_kind(p.cat) || fullName(p)!=label)continue;
        const int own=!p.sex || p.sex==target ? 0:1;
        hit[own]=&p;++n[own];
    }
    return n[0]==1 ? hit[0] : !n[0] && n[1]==1 ? hit[1] : nullptr;
}
Pick resolve(const Tag& t,int owner,int target) {
    auto miss=[](const char* msg){return Pick{-1,msg};};
    if(!t.hash)return miss("No item ID");
    const auto label=plain(t.label);
    auto src=wd_find(t.hash);
    const bool named=!src && (src=byName(label,target));
    if(!src)return miss("ID unavailable");
    // A few catalog IDs carry only a colour, or nothing, as their name.
    // The ID itself is exact; still compare the colour where there is one.
    const bool idOnly=!src->name;
    if(idOnly ? src->var && !label.ends_with(fullName(*src)) : fullName(*src)!=label)
        return miss("Name or colour mismatch");
    // A look can include the barber, beauty and tattoo pages as well.
    if(!su_outfit_kind(src->cat) && !(src->cat>=31 && src->cat<=38) && src->cat!=41)
        return miss("Outside this wardrobe");
    auto exact=src;
    if(src->sex && src->sex!=target){
        // A couple page lists both characters' pieces: only one it tags for this one is taken in this body's cut (#93).
        if((owner==3 && !(t.who&target)) || !wd_garment(src->cat))return miss("Other character");
        if(idOnly)return miss("No matching cut");
        exact=nullptr;
        for(auto& p:wd::PIECES)
            if(p.cat==src->cat && p.sex==target && p.name==src->name && p.var==src->var){
                // The same name and colour twice is one choice only if both
                // cuts take the same places.
                if(exact && wd_places(exact->h)!=wd_places(p.h))return miss("Ambiguous variant");
                if(!exact)exact=&p;
            }
        if(!exact)return miss("No matching cut");
    }
    if(!target || !wd_fits(*exact,3-target))return miss("Other character");
    if(!wd_usable(*exact))return miss("Unavailable in this wardrobe");
    if(wd_places(exact->h).empty())return miss("Unknown clothing slot");
    Pick r{int(exact-wd::PIECES),{},src!=exact};
    r.named=named;r.idOnly=idOnly;
    // A piece the game dropped in an earlier fitting may have been pushed
    // off by that combination. Keep it selectable, but not selected.
    r.failed=wd_hidden_fit(exact->h);
    return r;
}
bool clash(int a,int b){
    if(a<0||b<0)return false;
    int x=wd_arg_kind(a),y=wd_arg_kind(b);
    const auto p=wd_arg_item(a),q=wd_arg_item(b);
    if(p.h==q.h || (x==y && !wd_stack(x)))return true;
    if(x==38 && y==38)return false; // projection regions can carry multiple designs
    if((x==17 && y==18)||(x==18 && y==17))return true;
    if((wd_alternatives(x)&wd_bit(y)) && !wd_separate_layers(x,p,y,q))return true;
    if(!wd_share_place(wd_places(p.h),wd_places(q.h)))return false;
    // Only the Layered renderer can supply a second garment in the same slot.
    return !(x!=y && wd_additive(x) && wd_additive(y) && wd_slot(p.h)==wd_slot(q.h) &&
             wd_outer_eligible(p) && wd_outer_eligible(q));
}
// Whose piece this is: 1 this character's, -1 the partner's, 0 either.
// On couple pages a piece is this character's when only this body can wear
// the cut, or when the page tags it for this character alone. Shared
// pieces stay available for manual assignment.
// (A lead number is the other character's body number.)
int whose(size_t i){
    const auto& p=ui.picks[i];
    if(ui.outfit.lead!=3)return 1;
    if(p.arg<0)return 0;
    if(!p.adapted && !wd_fits(wd::PIECES[p.arg],ui.lead))return 1;
    const int who=i<ui.outfit.tags.size()?ui.outfit.tags[i].who:0;
    return who==ui.lead?1:who==3-ui.lead?-1:0;
}
void match(){
    ui.lead=lead();ui.picks.clear();++revision;
    if(!indexed()||!ui.lead)return;
    for(auto& t:ui.outfit.tags)ui.picks.push_back(resolve(t,ui.outfit.lead,ui.lead));
    for(size_t i=0;i<ui.picks.size();++i)for(size_t k=0;k<i;++k)
        if(clash(ui.picks[i].arg,ui.picks[k].arg))ui.picks[i].conflict=ui.picks[k].conflict=true;
    for(size_t i=0;i<ui.picks.size();++i){
        auto& p=ui.picks[i];
        if(p.arg<0||p.failed||whose(i)!=1)continue;
        // Preselect unless it competes with a piece that may be this
        // character's too. A rival the page tags for the partner alone
        // does not count.
        bool free=true;
        for(size_t k=0;k<ui.picks.size()&&free;++k)
            if(k!=i && clash(p.arg,ui.picks[k].arg) && (ui.picks[k].chosen||whose(k)!=-1))free=false;
        p.chosen=free;
    }
}
void jump(int sel=1){++revision;++g_cc.top;g_cc.sel=sel;}
// Starred outfits (#93, Yeager28): number, title and picture name of each in modmee_gtafits_stars.txt, beside the wardrobe's
// favorites. The list opens without the site. A review, and a picture not seen yet, come from it as in the other lists.
using Stars=modmee::gtafits::Stars;
constexpr int kStarred=3;  // the list after Latest, Jason and Lucia
Stars stars;
bool starsRead=false;
std::filesystem::path starsPath(){return g_dir/L"modmee_gtafits_stars.txt";}
bool readStars(const std::filesystem::path& path,Stars& dest){
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f||f.tellg()<0||f.tellg()>std::streamoff(Stars::maxBytes))return false;
    std::string data(size_t(f.tellg()),'\0');
    f.seekg(0);
    return f.read(data.data(),std::streamsize(data.size()))&&dest.read(data);
}
// False while the file is damaged or cannot be read. It stays as it is then, and the next use looks at it again.
bool loadStars(){
    if(starsRead)return true;
    std::error_code ec;
    const auto path=starsPath();
    const bool there=std::filesystem::exists(path,ec);
    starsRead=!ec&&(!there||readStars(path,stars));
    if(!starsRead)logf("gtafits: unreadable stars left untouched");
    return starsRead;
}
// An outfit's number as the star file has it. 0: it cannot have a star.
uint32_t starId(const std::string& id){
    uint32_t n=0;
    const auto r=std::from_chars(id.data(),id.data()+id.size(),n);
    return digits(id)&&r.ec==std::errc{}&&r.ptr==id.data()+id.size()?n:0;
}
// The Starred list from the file, newest first. Pictures already here stay.
void starredCards(){
    std::vector<Card> had;had.swap(ui.cards);
    std::erase_if(had,[](const Card& c){return !c.photo;});
    for(const auto& e:stars.entries){
        Card c{std::to_string(e.id),e.title,e.file,{}};
        for(const auto& old:had)if(old.id==c.id)c.photo=old.photo;
        ui.cards.push_back(std::move(c));
    }
    ui.hits=matches(ui.cards,ui.query);
    ui.page=std::min(ui.page,ui.hits.empty()?0:int((ui.hits.size()-1)/pageSize));
    ++revision;
}
void studioClose();
// furrvi_workshop.inc: opens a FurrVI Studio project or a VicePeds character in the importer (none: the player chooses the
// file there). The answer: what to say about it.
std::string studioImport(const mgs::studio::Project*);
// The same file, the other way: a saved garment ("--garment", "lucia/<id>") or an imported character ("--character", "<slot>")
// as a .glb in one of the player's own folders. studioExporting: how far it is in percent, -1 when nothing is being saved.
std::vector<std::string> studioPlaces();
std::string studioExport(const std::string& name,const std::string& what,const std::string& id,const std::string& place);
int studioExporting(std::string& name);
void studioExportStop();
void close(){
    if(ui.studio)studioClose();
    if(ui.open){g_cc.search.clear();gtafits::cancel();ui={};++revision;}
}
void photos(){
    ui.photoDue=0;
    // The site's lists end after 60 outfits, Starred does not: a long one lets go of the pictures of its other pages.
    if(std::count_if(ui.cards.begin(),ui.cards.end(),[](const Card& c){return !!c.photo;})>60)
        for(size_t n=0;n<ui.hits.size();++n)if(n/pageSize!=size_t(ui.page))ui.cards[ui.hits[n]].photo.reset();
    Job j;
    for(size_t n=ui.page*pageSize;n<ui.hits.size()&&n<(ui.page+1)*pageSize;++n){
        auto& card=ui.cards[ui.hits[n]];
        if(!card.photo&&!card.file.empty())j.photos.push_back(card);
    }
    if(!j.photos.empty())gtafits::start(std::move(j));
}
void request(std::string id={}){
    ui.photoDue=0;
    const bool starred=loadStars();
    if(id.empty()){
        if(ui.filter!=kStarred||!starred)ui.cards.clear();
        ui.hits.clear();ui.page=0;
        g_cc.search.clear();ui.query.clear();
    }
    ui.detail=id;ui.outfit={};ui.picks.clear();ui.error.clear();
    if(id.empty()&&ui.filter==kStarred){
        gtafits::cancel();ui.loading=false;
        if(starred)starredCards();
        else ui.error="Could not read your starred outfits. modmee_gtafits_stars.txt stays as it is.";
        jump();photos();
        return;
    }
    ui.loading=gtafits::start({ui.filter,id});
    if(!ui.loading)ui.error="Could not start outfit reader.";
    jump();
}
void receive(Result r){
    if(!ui.open)return;
    if(!r.photoId.empty()){
        for(auto& c:ui.cards)if(c.id==r.photoId)c.photo=r.photo;
        return;
    }
    if(!ui.loading)return;
    ui.loading=false;ui.error=r.error;
    if(!ui.error.empty()){++revision;return;}
    if(ui.detail.empty()){
        ui.cards=std::move(r.cards);ui.hits=matches(ui.cards,ui.query);++revision;
        photos();
    }else if(r.outfit.id==ui.detail){
        ui.outfit=std::move(r.outfit);
        match();
    }else ui.error="Outfit changed. Please retry.";
}
std::string clipboard(){
    if(!OpenClipboard(nullptr))return {};
    char ascii[80]{};size_t len=0;
    if(auto h=GetClipboardData(CF_UNICODETEXT)){
        auto count=std::min<size_t>(GlobalSize(h)/sizeof(wchar_t),sizeof ascii);
        if(auto s=static_cast<const wchar_t*>(GlobalLock(h))){
            while(len<count && s[len]>0 && s[len]<128)ascii[len]=char(s[len]),++len;
            if(len==count||s[len]!=0)len=0;
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return gtafits::link(View(ascii,len));
}
#include "furrvi_studio.inc"
bool compatible(){return ui.lead && (ui.outfit.lead==ui.lead||ui.outfit.lead==3);}
int count(){return int(std::count_if(ui.picks.begin(),ui.picks.end(),[](auto& p){return p.chosen;}));}
// The chosen pieces by kind, each checked again. Empty, with a note: something changed since the review.
std::map<int,std::vector<Item>> chosen(){
    if(!compatible()||ui.lead!=lead()||!indexed()||ui.loading||ui.detail.empty()||ui.detail!=ui.outfit.id||
       ui.picks.size()!=ui.outfit.tags.size()||!count()||g_pe.on||g_wear_cross||g_cc.cmp||!g_cc.open||
       g_cc.page!=P_WD-3||su_tryon_on()||g_wd_bake_saved||!sharing::guard()){
        g_cc_note="Character or preview changed. Review again.";return {};
    }
    std::vector<int> args;
    for(size_t i=0;i<ui.picks.size();++i){
        auto& p=ui.picks[i];
        if(!p.chosen)continue;
        if(p.arg<0||resolve(ui.outfit.tags[i],ui.outfit.lead,ui.lead).arg!=p.arg||
           std::any_of(args.begin(),args.end(),[&](int a){return clash(a,p.arg);})){
            match();g_cc_note="Wardrobe changed. Review the list again.";return {};
        }
        args.push_back(p.arg);
    }
    std::map<int,std::vector<Item>> rows;
    for(auto a:args)rows[wd_arg_kind(a)].push_back(wd_arg_item(a));
    return rows;
}
void apply(){
    const auto rows=chosen();
    if(rows.empty())return;
    // Same category replacement as saved outfits, leaving other categories alone.
    // Do not toggle an already worn piece off, even in Layered mode.
    auto next=g_wear;
    for(const auto& [k,row]:rows)su_put(next,k,row);
    wd_drop_stand_in(next,g_wear,rows);
    const auto blocked=wd_blocked_layers(next);
    for(const auto& [k,row]:rows)if(!next.has(k)||next.kinds.at(k)!=row||(blocked&wd_bit(k))){
        g_cc_note="These pieces cannot be combined. Nothing applied.";return;
    }
    // Like a saved outfit, the pieces can already be in the set while the game
    // shows another outfit. Mark the chosen categories for F5 close.
    WearSet picked;
    for(const auto& [k,row]:rows)picked.kinds[k]=row;
    const bool same=next.kinds==g_wear.kinds && next.tattoo_off==g_wear.tattoo_off;
    g_wear=std::move(next);
    wd_changed(same?"Already selected.":"Trying "+std::to_string(count())+" pieces. Undo before closing F5 to revert.");
    su_mark_outfit(picked);
    ++revision;
}
bool rows(CcView& v){
    if(!ui.open)return false;
    if(ui.studio)return studio::rows(v);
    if(ui.detail.empty()&&ui.query!=g_cc.search){
        ui.query=g_cc.search;
        ui.hits=matches(ui.cards,ui.query);
        ui.page=0;
        ++revision;
        // Never cancel a pending list fetch. Delay thumbnails during rapid typing.
        if(!ui.loading){
            gtafits::cancel();
            ui.photoDue=GetTickCount64()+220;
        }
    }
    if(ui.photoDue&&GetTickCount64()>=ui.photoDue)photos();
    Result r;while(gtafits::poll(r))receive(std::move(r));
    bool detail=!ui.detail.empty();
    v.fitsList=(detail?-1:1)*(1+ui.filter*100+ui.page);
    v.keys=detail?"Choose an outfit to review   Enter select   Undo reverts a try-on":"Choose an outfit to review   Enter select   Insert star";
    size_t first=v.rows.size();
    if(!detail){
        cc_row(v,2,"GTAFits   /   Browse outfits");
        cc_row(v,7,"Show\x1f" "Latest|Jason|Lucia|Starred",Filter,0,cc_flags(4,ui.filter));
        cc_row(v,3,g_cc.search,A_SEARCH,0,"Search titles in this feed");
        if(!ui.loading)cc_row(v,0,"Paste outfit link",Paste,0,"gtafits.com");
        cc_row(v,0,"Back to Clothes",Close);
        if(!ui.cards.empty()&&ui.hits.empty())
            cc_row(v,4,"0 matches in this feed. Clear the search or choose another feed.");
        if(ui.filter==kStarred&&ui.cards.empty()&&ui.error.empty())
            cc_row(v,4,"No starred outfits yet. Open another list and click the star on a picture.");
        if(!ui.hits.empty()){
            size_t pages=(ui.hits.size()+pageSize-1)/pageSize;
            auto total=std::to_string(ui.hits.size())+(ui.query.empty()?" outfits":ui.hits.size()==1?" match":" matches");
            cc_row(v,2,total+"   /   Page "+std::to_string(ui.page+1)+" of "+std::to_string(pages));
            for(size_t n=ui.page*pageSize;n<ui.hits.size()&&n<(ui.page+1)*pageSize;++n){
                size_t i=ui.hits[n];
                auto& c=ui.cards[i];
                cc_row(v,0,c.title,Select,int(i),ui.filter==1?"Jason   /   Review":ui.filter==2?"Lucia   /   Review":"Review outfit");
                v.rows.back().pic=96;v.rows.back().outfitPhoto=c.photo;
                const auto id=starId(c.id);
                v.rows.back().favorite_key=id;v.rows.back().favorite=stars.has(id);
            }
            if(ui.page+1<int(pages))cc_row(v,0,"Next page",Page,ui.page+1);
            if(ui.page)cc_row(v,0,"Previous page",Page,ui.page-1);
        }
    }else{
        cc_row(v,2,"GTAFits   /   Review");
        cc_row(v,0,"Back to outfits",Back);
        if(ui.outfit.lead){
            if(lead()!=ui.lead || (!ui.picks.size() && indexed()&&lead()))match();
            auto& o=ui.outfit;
            cc_row(v,4,std::string(o.lead==3?"Both leads":o.lead==1?"Jason":"Lucia")+"   /   "+o.title);
            if(!compatible())cc_row(v,4,"Wrong lead or body. Switch to the matching character to try this outfit.");
            else if(!indexed())cc_row(v,4,"Waiting for the wardrobe index. Close F5 once in free roam if needed.");
            else {
                cc_row(v,4,"Review clothes, hair and body art. Undo before closing F5 to revert.");
                if(o.lead==3)cc_row(v,4,"Couple outfit. Pieces tagged for this character are selected. Choose shared pieces.");
            }
            for(size_t i=0;i<o.tags.size();++i){
                auto& t=o.tags[i];
                if(!compatible()||i>=ui.picks.size()){cc_row(v,4,t.label);continue;}
                auto& p=ui.picks[i];
                if(p.arg<0){cc_row(v,4,t.label+"  /  "+p.reason);continue;}
                std::string hint=p.chosen?"Selected":p.conflict?"Alternative - choose one":"Off";
                if(p.adapted)hint+=ui.lead==1?" / Jason cut":" / Lucia cut";
                if(p.named)hint+=" / same name, other ID";
                if(p.idOnly)hint+=" / ID match";
                if(p.failed)hint+=" / did not stay on last time";
                if(whose(i)==-1)hint+=ui.lead==1?" / tagged for Lucia":" / tagged for Jason";
                cc_row(v,0,t.label,Toggle,int(i),hint+"   /   "+WD_SHORT[wd_arg_kind(p.arg)],p.chosen);
                v.rows.back().pic=97;
            }
            if(compatible()&&count()&&indexed()){
                cc_row(v,0,"Try on selected",Try,count(),std::to_string(count())+" of "+std::to_string(o.tags.size()));
                v.rows.back().pic=82;
                cc_row(v,0,"Save as a Modmee outfit",Save,0,"Clothes page, Outfits");
            }else if(compatible()&&indexed())cc_row(v,4,"No pieces selected.");
            if(const auto id=starId(o.id)){
                const bool on=stars.has(id);
                cc_row(v,0,on?"Remove the star":"Star this outfit",Star,0,on?"In Starred":"Keeps it in Starred");
                v.rows.back().favorite_key=id;v.rows.back().favorite=on;
            }
            cc_row(v,0,"Back to outfits",Back);
        }
    }
    if(ui.loading)cc_row(v,4,detail?"Loading outfit...":"Loading GTAFits...");
    if(!ui.error.empty())cc_row(v,4,ui.error);
    if(!ui.loading&&(!ui.error.empty()||(!detail&&ui.filter!=kStarred)))
        cc_row(v,0,detail||ui.filter==kStarred?"Retry":"Refresh outfits",Refresh);
    for(size_t i=first;i<v.rows.size();++i)v.rows[i].transaction=revision;
    return true;
}
// The chosen pieces as a saved outfit, marked as one from GTAFits: loading it leaves on what it has nothing for, so nobody
// ends up undressed (su_outfit_load). Such a page names pieces, never what is missing. An empty row takes off only what
// would spoil the look: other tops and jackets where the outfit dresses the upper body, other trousers and skirts where it
// dresses the legs, and then the accessories of the outfit before. Nothing worn now changes.
void save(){
    const auto rows=chosen();
    if(rows.empty())return;
    WearSet o;
    for(const auto& [k,row]:rows)if(su_outfit_kind(k))su_put(o,k,row);
    std::erase_if(o.kinds,[&](const auto& x){return !rows.count(x.first);});  // only the look's own pieces, no half standing in
    if(o.kinds.empty()){
        g_cc_note="No clothes or accessories are selected, so there is nothing to keep as an outfit.";return;
    }
    const auto blocked=wd_blocked_layers(o);
    for(const auto& [k,row]:rows)if(su_outfit_kind(k)&&(!o.has(k)||o.kinds.at(k)!=row||(blocked&wd_bit(k)))){
        g_cc_note="These pieces cannot be combined. Nothing saved.";return;
    }
    const auto has=[&](std::initializer_list<int> kinds){
        return std::any_of(kinds.begin(),kinds.end(),[&](int k){return o.has(k);});
    };
    // A bra or underwear alone is the whole look only where no piece of it is missing here: it may have had more over it.
    const bool whole=std::none_of(ui.picks.begin(),ui.picks.end(),[](const Pick& p){
        return p.arg<0&&p.reason!="Other character"&&p.reason!="Outside this wardrobe";});
    const bool top=has({0,1,2,3,7,8,9,29})||(whole&&has({6})),over=has({4,5});
    const bool legs=has({8,9,10,11,12,14,29})||(whole&&has({13}));
    std::vector<int> off;
    if(top)off={0,1,2,3,4,5};
    else if(over)off={4,5};
    if(legs)for(int k:{10,11,12,14})off.push_back(k);
    if(top||over||legs)for(int k=17;k<=28;++k)off.push_back(k);
    for(int k:off)if(!o.has(k))o.kinds[k];
    const auto label=furrvi::shown(ui.outfit.title,40);
    const int n=su_outfit_write_new(o,wd_clothing_body(),label,olib::Origin::GtaFits);
    ++revision;  // a double click saves once
    if(!n)return;
    g_cc_note="Saved as outfit "+std::to_string(n)+": "+label+". Clothes and accessories only.";
    logf("gtafits: outfit %s saved as outfit %d (%zu kinds)",ui.outfit.id.c_str(),n,rows.size());
}
// A star set or taken back, and on disk at once: the file is replaced only by one that reads back whole.
void setStar(const std::string& id,const std::string& title,const std::string& file){
    const auto n=starId(id);
    if(!n)return;
    ++revision;  // a double click counts once
    if(!loadStars()){
        g_cc_note="Could not read your starred outfits. modmee_gtafits_stars.txt stays as it is.";return;
    }
    auto next=stars;
    if(!next.toggle(n,title,file)){
        g_cc_note="Starred is full ("+std::to_string(Stars::maxEntries)+" outfits). Remove a star first.";return;
    }
    const auto data=next.encode();
    if(!publish_file(starsPath(),true,[&](FILE* f){return fwrite(data.data(),1,data.size(),f)==data.size();},
                     [&](const auto& path){Stars check;return readStars(path,check)&&check.encode()==data;})){
        g_cc_note="Could not save your starred outfits. The list is unchanged.";return;
    }
    stars=std::move(next);
    g_cc_note=(stars.has(n)?"Added to Starred - ":"Removed from Starred - ")+title;
    if(ui.filter==kStarred&&ui.detail.empty()){starredCards();photos();}  // from a review: when it goes back
}
// The star of a picture (a click on it, or Insert on the selected one) and the star row of a review.
// True: the row belongs to this page, also when nothing is done.
bool star(const CcRow& r){
    if(!ui.open||ui.studio||g_cc.page!=P_WD-3)return false;
    if(!g_cc.open||g_cc.cmp||g_pe.on||g_wear_cross||r.transaction!=revision)return true;
    const auto card=[](const std::string& id)->const Card*{
        for(const auto& c:ui.cards)if(c.id==id)return &c;
        return nullptr;
    };
    if(!ui.detail.empty()){
        if(r.act!=Star||ui.loading||ui.detail!=ui.outfit.id)return true;
        const auto c=card(ui.outfit.id);
        setStar(ui.outfit.id,ui.outfit.title,c?c->file:std::string{});
    }else if(r.act==Select&&r.arg>=0&&size_t(r.arg)<ui.cards.size()&&r.favorite_key&&starId(ui.cards[r.arg].id)==r.favorite_key){
        const auto c=ui.cards[r.arg];
        setStar(c.id,c.title,c.file);
    }
    return true;
}
bool press(const CcRow& r,int chip){
    if(r.act<Open||r.act>Save)return false;
    if(!g_cc.open||g_cc.cmp||g_pe.on||g_wear_cross||g_cc.page!=P_WD-3)return true;
    if(r.act==Open){
        if(!ui.open){
            su_prev_back(r.arg?"FurrVI Studio":"GTAFits");g_cc.search.clear();g_cc_note.clear();
            ui.open=true;ui.studio=r.arg==1;
            if(ui.studio){studio::read();jump();}
            else request();
        }
        return true;
    }
    if(!ui.open||r.transaction!=revision)return true;
    if(ui.studio){studio::press(r,chip);return true;}
    switch(r.act){
    case Filter:
        ui.filter=chip>=0&&chip<4?chip:(ui.filter+1)%4;
        request();break;
    case Refresh:request(ui.detail);break;
    case Page:
        if(r.arg>=0&&size_t(r.arg)*pageSize<ui.hits.size()){
            gtafits::cancel();ui.page=r.arg;jump(6);photos();
        }
        break;
    case Paste:{
        auto id=clipboard();
        if(id.empty()){g_cc_note="Copy https://gtafits.com/outfit/ followed by digits only.";break;}
        ui.saved=g_cc.sel;request(id);break;
    }
    case Select:
        if(r.arg>=0&&std::find(ui.hits.begin(),ui.hits.end(),size_t(r.arg))!=ui.hits.end()){
            ui.saved=g_cc.sel;request(ui.cards[r.arg].id);
        }
        break;
    case Back:
        gtafits::cancel();ui.loading=false;ui.detail.clear();ui.outfit={};ui.picks.clear();ui.error.clear();
        if(ui.filter==kStarred&&starsRead)starredCards();
        jump(ui.saved);photos();break;
    case Toggle:
        if(compatible()&&r.arg>=0&&size_t(r.arg)<ui.picks.size()){
            auto& p=ui.picks[r.arg];
            if(p.arg>=0){
                if(!p.chosen)for(auto& q:ui.picks)if(q.chosen && clash(p.arg,q.arg))q.chosen=false;
                p.chosen=!p.chosen;++revision;
            }
        }
        break;
    case Try:apply();break;
    case Save:save();break;
    case Star:star(r);break;
    case Close:close();jump(0);break;
    }
    return true;
}
}

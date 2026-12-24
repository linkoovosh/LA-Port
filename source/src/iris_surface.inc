// 1.0.2.1. Keep the game's eye, variant, render record and shared
// source mesh intact. Only ask the material instance to change its own diffuse.
namespace surface {
constexpr uint64_t TAG = 1ULL << 63;
constexpr uint32_t LUCIA_EYE=0x9b098d4e, JASON_EYE=0x90355d25, BASE_EYE=0x44e21c90;
constexpr uint64_t LUCIA_MAP=0x429453b7a2eb9980ULL, JASON_MAP=0x242b967b64e4e425ULL;
bool supported(uint32_t who) {return who==PERSCHAR_LUCIA || who==PERSCHAR_JASON;}
struct Source {
    uint32_t who=0, item=0, variant=0;
    uint64_t map=0;
    bool operator==(const Source&) const = default;
};
// Only the ten validated diffuse maps from the supported 1.0.2.1 eye sample.
// A copied appearance must still use its own eye item and its live variant.
constexpr uint64_t stock_maps[] = {
    LUCIA_MAP, JASON_MAP, 0x047a0ccd9ec53d59ULL, 0x307eedd0f1687fbcULL,
    0x39e23c8d94a8e2a1ULL, 0x794f6d1c8c269f94ULL, 0x84a890b1c4906038ULL,
    0x8bd44f831a9c0af5ULL, 0xbee188857a5fbf11ULL, 0xf4840ef42714d070ULL
};
bool eye_slot(uint32_t h) {
    const auto live=story_body::place(h);
    return (live?live:dv2::baked_slot(h))==story_body::face;
}
constexpr uintptr_t SETTER = 0x4f66840, INDEX_SETTER = 0x4f669b0;
template<class T> T at(uintptr_t a) {
    T out{};
    if (a >= 0x10000 && a < 0x7ffffffff000ULL) rd(a,out);
    return out;
}
uintptr_t ptr(uintptr_t p) { return at<uintptr_t>(p); }
// SETTER ends in gbuf_material_set_texture_index_q (INDEX_SETTER), which updates the
// descriptor storage. Accept it stock, or detoured the way the larp-loader runners place
// it (crates/larp-loader/src/detour.rs; Vodka 0.7.7 and 0.8.1 put heap_events.rs
// material_texture_set there, which runs the function and then feeds the runner's heap):
//   function  E9 <rel32 to the relay> CC, then the stock body unchanged
//   relay     FF 25 00000000 <hook>, the hook in the runner executable's own code
//   original  41 57 41 56 41 54 FF 25 00000000 <function+6>: the displaced prologue, then back
// The relay lies in a page the runner allocates near the game on every start, so the jump's
// displacement differs between runs and machines (#66, #89, #94): follow it, never match it.
// Any other patch or detour stays unsupported.
const char* renderer_why = "";
uint8_t renderer_seen[24]{};
bool renderer_ok() {
    static constexpr uint8_t prologue[] = {0x41,0x57,0x41,0x56,0x41,0x54};
    static constexpr uint8_t body[] = {0x56,0x57,0x53,0x48,0x83,0xec,0x48,0x48,0x8b,0x41,0x30,0x48,0x85,0xc0,0x74,0x6a,0x48,0x89};
    static constexpr uint8_t jump[] = {0xff,0x25,0,0,0,0};
    auto no = [](const char* why) { renderer_why = why; return false; };
    pool::probe_site = INDEX_SETTER;
    const uintptr_t fn = IRIS_AT(INDEX_SETTER);
    uint8_t* e = renderer_seen;
    memset(e, 0, sizeof renderer_seen);
    if (!safe_read(fn, e, sizeof renderer_seen)) return no("entry unreadable");
    if (memcmp(e + sizeof prologue, body, sizeof body)) return no("function body differs");
    if (!memcmp(e, prologue, sizeof prologue)) return true;
    if (e[0] != 0xe9 || e[5] != 0xcc) return no("entry patched, not a runner detour");
    int32_t rel = 0;
    memcpy(&rel, e + 1, sizeof rel);
    const uintptr_t relay = fn + 5 + static_cast<int64_t>(rel);
    uint8_t r[34]{};
    if (!safe_read(relay, r, sizeof r) || memcmp(r, jump, sizeof jump))
        return no("no runner relay at the jump");
    if (memcmp(r + 14, prologue, sizeof prologue) || memcmp(r + 20, jump, sizeof jump))
        return no("runner relay keeps no original");
    uintptr_t hook = 0, back = 0;
    memcpy(&hook, r + 6, sizeof hook);
    memcpy(&back, r + 26, sizeof back);
    if (back != fn + sizeof prologue) return no("runner original returns elsewhere");
    if (!face_display::local(hook, 1, true)) return no("hook outside the runner's code");
    return true;
}
const char* incompatible() {
    if (!pool::abi()) return "pool loader";
    if (!tex::abi()) return "texture lookup";
    if (!tex::bind_abi()) return "texture binding";
    if (!pool::sig(SETTER,{0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x45,0x84,0xc0,0x0f,0x85,0x86,0x00,0x00,0x00,0x48,0x89,0xce})) return "material setter";
    if (!renderer_ok()) return "renderer";
    return nullptr;
}
bool abi_ok() {
    return !pool::g_fault && !incompatible();
}
struct Material {
    uintptr_t sh=0, par=0, desc=0, words=0, entry=0;
    uint32_t id=0;
    bool aliases(const Material& b) const {
        return sh==b.sh || par==b.par || desc==b.desc || words==b.words;
    }
};
bool inspect(uintptr_t row, Material& out) {
    auto mesh=ptr(row), sg=ptr(row+8);
    if (!mesh || !sg || !ptr(mesh+16) || sg==ptr(mesh+16) || at<uint16_t>(sg+24)!=1) return false;
    auto sh=ptr(ptr(sg+16)), par=ptr(sh+16), desc=ptr(sh+48), eff=ptr(ptr(sh)), defs=ptr(eff+80);
    unsigned vars=at<uint8_t>(eff+4), group=at<uint8_t>(eff);
    if (!sh || !par || !desc || !eff || !defs || vars>128 || group>16 || at<uint8_t>(eff+1)!=7) return false;
    unsigned matches=0;
    for (unsigned v=0; v<vars; ++v) {
        uintptr_t d=defs+16*v;
        if (at<uint32_t>(d)==0xc8e8c282 && at<uint16_t>(d+8)==4 && at<uint8_t>(d+12)==0) ++matches;
    }
    auto words=ptr(desc+16*group), map=ptr(eff+8), tagged=ptr(par+32);
    uint8_t index=0;
    uint32_t id=0;
    if (matches!=1 || !words || !map || !(tagged&TAG) || !rd(map+4,index) || index==0xff ||
        !rd(words+4*index,id)) return false;
    out={sh,par,desc,words,tagged & ~TAG,id};
    return true;
}
struct Eye {
    uintptr_t ped=0, dh=0;
    uintptr_t appearance=0, rows=0, groups[3]{};
    unsigned index=0;
    uint32_t tag=0,item=0;
    Material m[3]{};
    uintptr_t storage=0,slots=0;
    uint32_t stride=0,mask=0;
};
bool identity(uintptr_t p, Eye& eye) {
    RawPool raw{};
    if (!p || !rd(ptr(g_base+RVA_PED_POOL),raw) || !raw.storage || !raw.slots || raw.stride<0x40 ||
        raw.stride>0x4000 || raw.capacity>16384 || !raw.mask || p<raw.storage || (p-raw.storage)%raw.stride) return false;
    auto i=(p-raw.storage)/raw.stride;
    eye.storage=raw.storage; eye.slots=raw.slots; eye.stride=raw.stride; eye.mask=raw.mask;
    return i<raw.capacity && rd(raw.slots+4*i,eye.tag) && (eye.tag&raw.mask)==raw.mask;
}
bool scan(uintptr_t p, uint32_t item, Eye& out) {
    if (!item) return false;
    if (!identity(p,out)) return false;
    out.ped=p; out.item=item;
    out.dh=ptr(p+40);
    auto data=ptr(out.dh+0x150), list=ptr(data+32), rows=ptr(data+48);
    auto n=at<uint32_t>(data+28), nr=at<uint32_t>(data+44);
    if (!out.dh || !data || !list || !rows || n>128 || nr!=n ||
        n>at<uint32_t>(data+24) || nr>at<uint32_t>(data+40)) return false;
    unsigned found=0, i=0;
    for (unsigned j=0;j<n;++j)
        if (at<uint32_t>(list+272*j+16)==item) { ++found; i=j; }
    if (found!=1 || i>=nr) return false;
    out.appearance=data; out.rows=rows; out.index=i;
    for (unsigned k=0;k<3;++k) {
        out.groups[k]=ptr(rows+i*80+k*24+8);
        if (!inspect(rows+i*80+k*24,out.m[k])) return false;
        for (unsigned j=0;j<k;++j) if (out.m[k].aliases(out.m[j])) return false;
    }
    return true;
}
bool independent(const Eye& eye) {
    bool unique=true, seen=false;
    visit_ped_pool([&](const RawPool&,size_t,uint32_t tag,uintptr_t p,uint64_t) {
        if (!unique) return;
        if (p==eye.ped) { seen=tag==eye.tag; return; }
        auto dh=ptr(p+40);
        if (!dh) return;
        if (dh==eye.dh) {unique=false; return;}
        for (unsigned side:{0x150u,0x158u}) {
            auto data=ptr(dh+side), list=ptr(data+32);
            unsigned count=at<uint32_t>(data+28);
            if (!data || !list || !count || count>128 || count>at<uint32_t>(data+24)) continue;
            for (unsigned i=0;i<count;++i) {
                const uint32_t other=at<uint32_t>(list+272*i+16);
                if (other!=eye.item && at<uint32_t>(list+272*i+28)!=story_body::face &&
                    !eye_slot(other)) continue;
                for (unsigned off:{48u,72u}) {
                    auto rows=ptr(data+off);
                    if (!rows || at<uint32_t>(data+off-4)<=i || at<uint32_t>(data+off-8)<=i) continue;
                    for (unsigned k=0;k<3;++k) {
                        Material m;
                        if (inspect(rows+i*(off==48?80:96)+k*24,m))
                            for (const auto& a:eye.m) if (a.aliases(m)) unique=false;
                    }
                }
            }
        }
    });
    return seen && unique;
}
bool same_owner(const Eye& a,const Eye& b) {
    if (a.item!=b.item || a.ped!=b.ped || a.tag!=b.tag || a.dh!=b.dh || a.storage!=b.storage ||
        a.slots!=b.slots || a.stride!=b.stride || a.mask!=b.mask) return false;
    return true;
}
bool same(const Eye& a,const Eye& b) {
    if (!same_owner(a,b)) return false;
    for (int i=0;i<3;++i) if (a.m[i].sh!=b.m[i].sh || a.m[i].par!=b.m[i].par) return false;
    return true;
}
// Use the current handler, never chase stale shader pointers. The renderer
// can replace a preview's drawing without an outfit or mirror event.
bool new_drawing(const Eye& eye) {
    const auto dh=ptr(eye.ped+40);
    if (!dh || dh!=eye.dh || ptr(dh+0x150)!=eye.appearance) return true;
    auto rows=ptr(eye.appearance+48);
    if (!rows || rows!=eye.rows || at<uint32_t>(eye.appearance+44)<=eye.index) return true;
    for (unsigned k=0;k<3;++k)
        if (ptr(rows+eye.index*80+k*24+8)!=eye.groups[k]) return true;
    return false;
}
// What the game draws an actor from. It is built anew with every change of the look: clothes, a mask, another character,
// also those nobody tells Modmee about. Only compared, never followed.
struct Drawn {
    uintptr_t ped=0, dh=0, data=0, rows=0;
    uint32_t count=0, items=0;
    bool operator==(const Drawn&) const = default;
};
Drawn drawing(uintptr_t p) {
    Drawn d;
    d.ped=p;
    if (!p) return d;
    d.dh=ptr(p+40);
    d.data=ptr(d.dh+0x150);
    d.rows=ptr(d.data+48);
    d.count=at<uint32_t>(d.data+28);
    if (const auto list=ptr(d.data+32); list && d.count<=128)
        for (unsigned i=0;i<d.count;++i) d.items=d.items*31+at<uint32_t>(list+272*i+16);
    return d;
}
bool all(const Eye& a,uintptr_t entry) {
    return entry && a.m[0].entry==entry && a.m[1].entry==entry && a.m[2].entry==entry;
}
bool assign(const Material& m,uintptr_t from,uintptr_t to) {
    if (!from || !to || from==to || ptr(m.sh+16)!=m.par || ptr(m.par+32)!=(TAG|from)) return false;
    // The fifth argument is the stream entry. The engine owns both refcounts
    // and writes the descriptor for the shader, including its copy-on-write case.
    auto set=reinterpret_cast<void(*)(uintptr_t,uint32_t,uint32_t,uintptr_t,uintptr_t)>(IRIS_AT(SETTER));
    __try {
        set(m.sh,4,0,TAG|to,to);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        pool::g_fault=true;
        logf("IRIS: material setter fault, stopping");
        return false;
    }
    return ptr(m.par+32)==(TAG|to);
}
uint64_t key_for(const Source& src,uint32_t rgb) {
    // One copied item can be remapped to different diffuse textures.
    const uint32_t salt=(src.item==LUCIA_EYE || src.item==JASON_EYE)?0u:uint32_t(src.map^(src.map>>32));
    return iris_any::make_key(iris_any::item_hash(src.who,src.item,src.variant,rgb),rgb,iris_any::RECIPE^salt);
}
struct Lease {
    Source src{};
    Eye eye{};
    uint64_t key=0;
    uintptr_t entry=0,binding=0,stock=0;
    uint32_t gen=0;
    int rgb=-1;
    bool set=false, save_when_ready=false;
    double start=0,check=0,missing_until=0;
};
Lease copy,player;
struct PreviewEvent {
    uintptr_t ped=0;
    vise::NativeHandle handle{};
    uint32_t wardrobe=0;
    double mirror=0;
    int rgb=-1;
    Source source{};
} visit;
bool editor_ready(); // creator.inc, after the wardrobe and loading curtain definitions
std::string editor_state(); // creator.inc: the values behind a wait of the editor, for the log
std::string world_state();  // plugin.cpp: the same after F5 closed
double wardrobe_ready_at=0,world_ready_at=0;
void release(Lease& s) {
    if (s.binding) tex::unbind(s.binding);
    if (s.entry) tex::unwarm(s.entry);
    s={};
}
void reset(Lease& s) {
    if (!s.entry) return;
    if (s.set && !pool::g_fault) {
        Eye now{};
        int restored=0;
        bool owned=scan(s.eye.ped,s.src.item,now) && same(s.eye,now) && tex::read(s.src.map).entry==s.stock &&
                   tex::read(s.key).entry==s.entry && independent(now) && abi_ok();
        if (owned && !pool::g_fault) for (const auto& m:now.m)
            if (m.entry==s.entry && !pool::g_fault && assign(m,s.entry,s.stock)) ++restored;
        bool back=owned && scan(s.eye.ped,s.src.item,now) && same(s.eye,now) && all(now,s.stock);
        logf("IRIS: material %s return, owned %d restored %d stock readback %d descriptor %x",
             &s==&copy?"F5":"player",int(owned),restored,int(back),now.m[0].id);
    }
    release(s);
}
// Only wait for an initial draw. No pool mount, bind or setter is retried.
struct DrawWait {
    Eye owner{};
    Source source{};
    double until=0, next=0;
} retry;
bool eye_waits=false;    // prepare() came back only because the picture is still being made beside the game
bool visit_waits=false;  // the same for what the editor shows
// 0.42.4 (#138, core/eye_again.hpp): a colour that came off, or could not go on yet, is asked for again.
struct Again {
    modmee::EyeAgain ask;
    std::string_view why;  // the last loss or refusal, in words for the log; empty: there was none that passes
    Drawn drawn;           // the actor's drawing at that moment
    double watch=0;        // when it is compared again
} again_player, again_copy;
Ask visit_ask;             // a choice in F5 that is not on the preview yet. Its next try goes on with it: an Apply is still saved
bool eye_passing=true;     // why prepare() was refused can pass by itself
Again& again_of(const Lease& s) { return &s==&copy?again_copy:again_player; }
// The colour is off and somebody wants it: plans the next try. false: there is none (all used, or eye_again=0).
bool ask_again(const Lease& s,uintptr_t p,int rgb) {
    if (!g_cfg.eye_again) return false;
    auto& a=again_of(s);
    a.drawn=drawing(p);
    a.watch=g_now+0.25;
    if (a.ask.lost(g_now)) return true;
    logf("IRIS: %s %s: still not on after %d tries (%.*s), the next one comes when the look changes",&s==&copy?"F5":"player",
         rgb<0?"original eyes":hex6(uint32_t(rgb)).c_str(),a.ask.tries,int(a.why.size()),a.why.data());
    return false;
}
// Before a try that no event asked for. Whatever asked: the planned one is this one.
void again_now(const Lease& s,int rgb,bool alone) {
    auto& a=again_of(s);
    a.ask.begin(g_now);
    if (!alone) return;
    const char* who=&s==&copy?"F5":"player";
    const auto colour=rgb<0?std::string("original eyes"):hex6(uint32_t(rgb));
    if (a.ask.tries) logf("IRIS: %s %s: asked again, try %d (%.*s)",who,colour.c_str(),a.ask.tries,int(a.why.size()),a.why.data());
    else logf("IRIS: %s %s: asked again, the look changed",who,colour.c_str());
}
// While the colour is off: another drawing is another look, also when no event tells of it (clothes from the game's wheel, a
// shower, Modmee's own dressing). What failed before may go on that one.
void watch_look(Again& a,uintptr_t p) {
    if (!g_cfg.eye_again || a.why.empty() || g_now<a.watch) return;
    a.watch=g_now+0.25;
    const auto d=drawing(p);
    if (d==a.drawn) return;
    a.drawn=d;
    a.ask.look(g_now,true);
}
// Somebody chose a colour in F5: what the one before still waited for is over.
void chosen() { retry={}; visit_ask={}; again_copy={}; }
void close_copy() {
    // An Apply is saved once the colour is seen on the preview. F5 closed before that: it is not, and nobody said so.
    const Ask& open=g_preview.on?g_preview:visit_ask;
    const bool asked=open.on && !open.drag && open.rgb>=0;
    if (asked || (copy.save_when_ready && copy.entry && !copy.set)) {
        const auto who=asked?open.who:copy.src.who;
        const auto rgb=uint32_t(asked?open.rgb:copy.rgb);
        logf("IRIS: the preview went away before %s was on it, not saved%s%s",hex6(rgb).c_str(),
             g_held_f5.told.empty()?"":"; it waited because ",std::string(g_held_f5.told).c_str());
        leave_note(who,false,"Not saved: F5 was closed before "+hex6(rgb)+" was on the preview. Apply it again and wait until it says Saved.");
    }
    g_held_f5={};
    chosen();
    visit_waits=false;
    reset(copy);
    visit={};
    wardrobe_ready_at=0;
    g_preview.on=false;
    g_primed=0;
}
void shutdown() {
    close_copy(); reset(player);
    again_player={};
    g_events={}; g_look_at=-1; g_ask.on=false; world_ready_at=0;
    g_held_player={}; g_left={};
}
// Resolve the actual worn state, never an arbitrary first catalogue row.
// The active and preview outfits can differ. Keep the source with its lease
// so cleanup never uses the next character's stock texture.
Source story_source(uint32_t who,uint32_t item,uint32_t variant,std::string& why) {
    cat::Lock lk(IRIS_AT(cat::RVA_LOCK));
    cat::Cat c;
    if (!lk.held || !cat::read(c)) { why="catalogue not readable"; return {}; }
    const auto dp=cat::find(c,item), sp=ptr(dp+16);
    const auto n=at<uint32_t>(dp+12), capacity=at<uint32_t>(dp+8);
    char b[160];
    auto no=[&](const char* what) {
        snprintf(b,sizeof b,"%s: place %08x, %u of %u states",what,dp?at<uint32_t>(dp+24):0,unsigned(n),unsigned(capacity));
        why=b;
        return Source{};
    };
    if (!dp || !sp) return no("item not in the catalogue");
    if (at<uint32_t>(dp+24)!=story_body::face) return no("item is not an eye here");
    if (!n || n>capacity || capacity>iris_any::MAX_STATES) return no("number of states not plausible");
    if ((item==JASON_EYE && n!=3) || (item==LUCIA_EYE && n!=1)) return no(item==JASON_EYE ? "Jason's eyes should have 3 states" : "Lucia's eyes should have 1 state");
    unsigned matches=0;
    uint64_t map=0;
    for (uint32_t i=0;i<n;i++) {
        auto st=sp+i*iris_any::STATE;
        if (at<uint32_t>(st)==variant) { ++matches; map=ptr(st+16); }
    }
    if (matches!=1) return no(matches ? "the worn state is there more than once" : "the worn state is not one of them");
    const bool known=std::find(std::begin(stock_maps),std::end(stock_maps),map)!=std::end(stock_maps);
    if (!known || (item==LUCIA_EYE && map!=LUCIA_MAP) || (item==JASON_EYE && variant==BASE_EYE && map!=JASON_MAP)) {
        snprintf(b,sizeof b,"the worn state has the picture %016llx, not %s",(unsigned long long)map,known?"the stock one of this character":"one of the ten known ones");
        why=b;
        return {};
    }
    return {who,item,variant,map};
}
// NPC assets may not have a global item record. Resolve the active diffuse
// by identity, never by substituting a default or guessing from the head.
Source source_for(uint32_t who,bool preview,bool explain=false) {
    if (!supported(who) || pool::g_fault) return {};
    const auto p=preview?cc_doll_ptr():real_player_ptr();
    if (!p || (preview && (p==real_player_ptr() || g_doll.who!=who))) return {};
    Item worn{};
    unsigned count=0;
    const auto outfit=capture(preview?g_doll.h:real_player_ped());
    for (const auto& i:outfit) if (i.h && eye_slot(i.h)) {worn=i; ++count;}
    const auto item=worn.h, variant=worn.v;
    const char* actor=preview?"F5":"player";
    auto refuse=[&](const char* reason) {
        if (explain) logf("IRIS: %s %s pieces %zu eyes %u item %08x variant %08x live %08x baked %08x",
            actor,reason,outfit.size(),count,item,variant,story_body::place(item),dv2::baked_slot(item));
        return Source{};
    };
    if (count!=1 || (variant!=BASE_EYE && variant!=0x6fa34840 && variant!=0xb8ccc339))
        return refuse("missing, ambiguous or unrecognised eye state");
    if (item==LUCIA_EYE || item==JASON_EYE) {
        std::string why;
        auto src=story_source(who,item,variant,why);
        if (!src.map) return refuse(("story eye catalogue mismatch ("+why+")").c_str());
        if (albedo_of(item,variant)!=src.map) return refuse("story eye catalogue mismatch (its picture changed meanwhile)");
        return src;
    }
    Eye eye{};
    if (!scan(p,item,eye)) {
        if (explain) logf("IRIS: %s scan failed, eye tag %x descriptors %x/%x/%x",
            actor,eye.tag,eye.m[0].id,eye.m[1].id,eye.m[2].id);
        return refuse("eye draw unavailable");
    }
    auto entry=eye.m[0].entry;
    if (!all(eye,entry)) return refuse("eye textures differ across detail levels");
    const Lease& active=preview?copy:player;
    if (active.set && active.entry==entry && active.src.who==who &&
        active.src.item==item && active.src.variant==variant && active.gen==g_load_over_gen &&
        same_owner(active.eye,eye) && tex::read(active.key).entry==entry && !pool::g_fault)
        entry=active.stock;
    uint64_t match=0;
    for (const auto key:stock_maps) {
        if (pool::g_fault) return {};
        const auto t=tex::read(key);
        if (t.entry!=entry || !t.ready()) continue;
        if (match) return refuse("ambiguous stock texture");
        match=key;
    }
    if (pool::g_fault || !match) return refuse("unrecognised stock texture");
    if (explain) logf("IRIS: %s NPC %08x:%08x slots %08x/%08x catalogue %016llx rendered %016llx",
        actor,item,variant,story_body::place(item),dv2::baked_slot(item),albedo_of(item,variant),match);
    return {who,item,variant,match};
}
bool prepare(Lease& s,uintptr_t p,uint32_t who,int rgb,bool preview_only=false,bool deliberate=false) {
    const bool preview=&s==&copy;
    auto& again=again_of(s);
    eye_waits=false;
    eye_passing=true;
    auto fail=[&](const char* code,const std::string& message,bool passing=true) {
        if (!again.ask.tries || again.why!=code)  // (told once, not with every try that follows by itself)
            logf("IRIS: %s actor %08x #%06x refused: %s (%s)",preview?"F5":"player",who,rgb,code,message.c_str());
        again.why=passing?code:"";eye_passing=passing;
        say(message);retry={};return false;
    };
    constexpr bool for_good=false;  // nothing that changes in this start of the game makes it go
    auto fault=[&](){return fail("pool fault","Eye streaming stopped after an engine fault. Restart the game.",for_good);};
    if (!supported(who) || who!=g_who_played || !p ||
        (&s==&copy && (who!=g_cc_who || who!=g_doll.who || p!=cc_doll_ptr() || p==real_player_ptr())) ||
        (!preview && p!=real_player_ptr())) return fail("actor","Preview actor changed. Reopen F5.");
    if (rgb<0) { reset(s); say("Original eyes."); return true; }
    if (pool::g_fault) return fault();
    if (const auto reason=incompatible()) {
        const bool renderer=std::string_view(reason)=="renderer";
        logf("IRIS: incompatible %s at %s, requires supported 1.0.2.1 layout%s%s",reason,probe_line().c_str(),renderer?" - ":"",
            renderer?renderer_why:"");
        return fail(reason,probe_advice("Eye colours"),for_good);
    }
    note_front();
    const auto src=source_for(who,&s==&copy,again.ask.tries<2);
    if (pool::g_fault) return fault();
    if (!src.map) return fail("eye source","This look has no supported eye texture.");
    if (retry.until && (src!=retry.source || g_now>retry.until))
        return fail("draw timeout or source changed","Eye texture changed or still loading. Preview again.");
    if (s.entry && s.src==src && s.rgb==rgb && p==s.eye.ped && s.gen==g_load_over_gen) {
        Eye e{};
        if (scan(p,src.item,e) && same(s.eye,e) && all(e,s.set?s.entry:s.stock) && independent(e) &&
            tex::read(s.key).entry==s.entry && tex::read(src.map).entry==s.stock) {
            if (s.set) say(hex6(uint32_t(rgb))+(&s==&copy?" on the preview.":" on the player."));
            return true;
        }
    }
    const auto key=key_for(src,uint32_t(rgb));
    const bool mounted=pool::resolves(key);
    if (pool::g_fault) return fault();
    if (preview_only && !mounted && (g_drag_made>=DRAG_MAX || pool::g_mounts>=12)) {
        return fail("budget","Live previews used up. Apply can still test and save a colour.",for_good);
    }
    // Made beside the game, before anything of the colour that is on is taken back (eye_beside in iris_live.inc).
    std::filesystem::path file;
    std::string why;
    const auto made=eye_beside(src.map,uint32_t(rgb),key,mounted,file,why);
    if (made==EyeMade::later) {
        eye_waits=true;
        say("Loading iris colour...");
        return false;
    }
    reset(s);
    if (pool::g_fault) return fault();
    Eye eye{};
    auto stock=tex::read(src.map);
    if (pool::g_fault) return fault();
    const bool drawn=scan(p,src.item,eye);
    if (retry.until && !same_owner(retry.owner,eye))
        return fail("owner changed","Actor changed while loading. Select the colour again.");
    if (!stock.known) return fail("lookup",probe_advice("Eye colours"),for_good);
    if (drawn && !independent(eye))
        return fail("shared","Eye material shared or ownership unknown. Try another look.");
    if (!stock.ready() || !drawn || !all(eye,stock.entry)) {
        const char* reason=!stock.ready()?"stock not streamed":!drawn?"eye drawing incomplete":"detail texture mismatch";
        if (deliberate && preview && eye.ped && eye.dh) {
            if (!retry.until) {
                retry={eye,src,g_now+1.0,0};
                logf("IRIS: F5 waiting for %s",reason);
            }
            retry.next=g_now+0.08;
            say("Waiting for the eye texture...");
            return false;
        }
        return fail(reason,"Eye textures not ready or inconsistent. Preview again.");
    }
    retry={};
    logf("IRIS: %s actor %08x item %08x state %08x stock %016llx",
         &s==&copy?"F5":"player",who,src.item,src.variant,src.map);
    if (pool::g_fault || !(made==EyeMade::here ? own_pool(src.map,uint32_t(rgb),key,file,why,mounted) : made==EyeMade::yes) ||
        (!mounted && (narrow(file).empty() || pool::mount(narrow(file),key,why)!=1)) || !pool::resolves(key) || pool::g_fault) {
        if (why.empty()) why = file.empty() || !narrow(file).empty()
            ? "The renderer could not load the iris pool."
            : "The renderer cannot use this iris cache path.";
        again.why={};eye_passing=for_good;
        logf("IRIS: material pool issue %s",why.c_str());say("Could not load the iris texture. "+why);return false;
    }
    if (preview_only && !mounted) ++g_drag_made;
    s.src=src; s.eye=eye; s.stock=stock.entry; s.key=key; s.gen=g_load_over_gen; s.rgb=rgb; s.start=g_now;
    const bool warm=tex::warm(key,s.entry)==1;
    if (!warm || tex::bind(key,s.binding)!=1) {
        release(s);
        if (pool::g_fault) return fault();
        return fail(warm?"bind":"reference",warm?"Eye texture binding failed.":"Eye texture reference unavailable.");
    }
    logf("IRIS: material %s #%06x key %016llx descriptor %x, stock %llx new %llx",
         &s==&copy?"F5":"player",rgb,key,eye.m[0].id,s.stock,s.entry);
    say("Loading iris colour...");
    return true;
}
void step_lease(Lease& s,uintptr_t p) {
    if (!s.entry || (g_now<s.check && (!s.set || p!=s.eye.ped || !new_drawing(s.eye)))) return;
    s.check=g_now+(s.set?0.5:0.10);
    auto lose=[&](std::string_view why) { reset(s); again_of(s).why=why; };
    Eye live{};
    if (s.src.who!=g_who_played || p!=s.eye.ped || s.gen!=g_load_over_gen || pool::g_fault) {
        logf("IRIS: lease cancelled on actor, load or pool change");
        say("Actor or texture pool changed. Recheck the look.");
        lose("the character or its copy changed");return;
    }
    const bool preview=&s==&copy;
    if (!scan(p,s.src.item,live)) {
        // A replacement can be published in stages. No calls or writes to a
        // missing draw. A new actor, identity or load always ends the lease.
        if (s.set && live.ped && same_owner(s.eye,live)) {
            if (!s.missing_until) s.missing_until=g_now+1.0;
            if (g_now<s.missing_until) { s.check=g_now+0.05; return; }
        }
        say("Eye drawing unavailable. Preview again.");
        logf("IRIS: %s eye drawing unavailable",preview?"F5":"player");
        lose("the eyes were not drawn");return;
    }
    // The draw builder first publishes the underlying protagonist's
    // texture, then the copied look's remap a frame or two later. Keep the
    // already loaded colour while that new instance is under construction.
    // Do not tint the intermediate texture or issue a second stream request.
    if (s.set && !same(s.eye,live) && same_owner(s.eye,live) &&
        !all(live,s.stock) && !all(live,s.entry)) {
        if (!s.missing_until) s.missing_until=g_now+1.0;
        if (g_now<s.missing_until) { s.check=g_now+0.035; return; }
    }
    const bool settled=s.missing_until>0;
    s.missing_until=0;
    if (!same(s.eye,live)) {
        // One handoff to a newly constructed material instance on this actor.
        // Never request textures again, dress the actor or reassert a colour
        // the game replaced on an existing material. Not here and not at once:
        // that takes a new request with all its checks, after a pause (ask_again).
        const bool allowed=s.set && same_owner(s.eye,live) &&
            (preview ? cc_pose_target()==p && g_cc_who==s.src.who && !g_cc.cmp :
                       world_ok(s.src.who) && saved_rgb(s.src.who)==s.rgb) &&
            (all(live,s.stock) || all(live,s.entry)) && source_for(s.src.who,preview)==s.src &&
            tex::read(s.key).entry==s.entry && tex::read(s.src.map).entry==s.stock &&
            !pool::g_fault && independent(live) && abi_ok();
        if (!allowed) {
            const char* wait=preview?nullptr:world_wait(s.src.who);
            logf("IRIS: %s new eye instance rejected, actor %d stock %d colour %d%s%s",
                 preview?"F5":"player",int(same_owner(s.eye,live)),int(all(live,s.stock)),int(all(live,s.entry)),wait?": ":"",wait?wait:"");
            lose(wait?wait:"new eyes");
            if (preview) say("Eye material changed. Preview the new look to check it.");
            return;
        }
        logf("IRIS: %s new eye instance, item %08x #%06x, existing texture %d, waited for remap %d",
             preview?"F5":"player",s.src.item,s.rgb,int(all(live,s.entry)),int(settled));
        s.eye=live;
        again_of(s).ask.look(g_now,false);  // (another look: a loss on it begins with the short pause)
        if (all(live,s.entry)) return;
        s.set=false; s.start=g_now;
    }
    if (s.set) {
        s.eye=live;
        if (!all(live,s.entry)) {
            logf("IRIS: material replaced by engine (%s)",preview?"F5":"player");
            lose("the game put its own eyes back");say("The game refreshed this look.");
        }
        return;
    }
    auto t=tex::read(s.key);
    if (t.entry==s.entry && t.ready() && t.mip_c==4 && t.mip_e==4 && !t.moves_a && !t.moves_b) {
        const auto src=source_for(s.src.who,&s==&copy);
        bool ok=(preview?cc_pose_target()==p && g_cc_who==s.src.who:real_player_ptr()==p) &&
                src==s.src && all(live,s.stock) &&
                tex::read(src.map).entry==s.stock && independent(live) && !pool::g_fault && abi_ok();
        if (ok) {
            s.set=true;
            for (auto& m:live.m) if (!assign(m,s.stock,s.entry)) { ok=false; break; }
        }
        Eye now{};
        ok=ok && scan(p,s.src.item,now) && same(s.eye,now) && all(now,s.entry);
        for (int k=0;k<3 && ok;++k) ok=live.m[k].id!=now.m[k].id;
        logf("IRIS: material %s #%06x 4/4 readback %d descriptors %x/%x/%x -> %x/%x/%x, refs %u -> %u",
             &s==&copy?"F5":"player",s.rgb,int(ok),live.m[0].id,live.m[1].id,live.m[2].id,
             now.m[0].id,now.m[1].id,now.m[2].id,unsigned(t.refs),unsigned(tex::read(s.key).refs));
        if (!ok) { lose("it did not bind");say("Colour did not bind. Check the log.");return; }
        say(hex6(uint32_t(s.rgb))+(&s==&copy?(saved_rgb(s.src.who)==s.rgb?" on the preview and saved.":" on the preview. Apply to keep it."):" on the player."));
    } else if (g_now-s.start>5) {
        logf("IRIS: material timeout %s",tex::text(t).c_str());
        lose("its texture was still loading");say("Texture still loading. Original eyes kept.");
    }
}
// Only lifecycle events and deliberate colour selections start a request, and the next try of a colour that
// came off or could not go on yet (ask_again: a limited number of times).
// New draw instances can inherit an existing binding without a new request.
// A colour chosen in F5 cannot be tried now: said once it waited for WAIT_SAID seconds (Held, iris_live.inc).
void pick_waits(const char* why) {
    if (!g_preview.on) { g_held_f5={}; return; }
    if (g_held_f5.tell(why))
        logf("IRIS: F5 %s waits for %.0f s: %s (%s)",hex6(uint32_t(g_preview.rgb)).c_str(),g_now-g_held_f5.since,why,editor_state().c_str());
    if (g_held_f5.lines) say("Not on the preview yet: "+std::string(g_held_f5.told)+". The colour comes on by itself after that.");
}
void editor(uint32_t who) {
    if (g_cc_who!=who || g_pe.on || g_npc_browse || g_doll.who!=who) {
        if (visit.ped) close_copy();
        pick_waits(g_doll.who!=who?"the copy in F5 is not this character's":"F5 shows somebody else");
        return;
    }
    // An accepted outfit can refresh its shader after confirmation. Wait for
    // the editor's ready signal and a quiet wardrobe before the first bind.
    if (const char* why=g_cc.cmp?"the comparison with before is on":!editor_ready()?"F5 is still dressing the preview":
                        clothing_rgb::busy()?"clothes are being tried on or changed":coll_valid(g_pending)?"clothes are still on their way":
                        !cc_doll_ptr()?"the preview is not there":nullptr) {
        pick_waits(why);
        wardrobe_ready_at=0;
        return;
    }
    const bool created=visit.ped!=cc_doll_ptr() || !same_h(visit.handle,g_doll.h);
    const bool changed=visit.wardrobe!=g_wd_gen || visit.mirror!=g_doll.mir_at;
    if (retry.until) {
        if (created || changed || g_now>retry.until) {
            const bool look=created||changed;
            retry={};
            logf("IRIS: pending preview cancelled, context changed %d timeout %d",int(look),int(!look));
            // 0.42.4: the choice stays. A new look gets it as soon as it is quiet (below), the same one with the next try.
            if (!g_cfg.eye_again || !look) {
                const auto choice=g_preview;
                g_preview.on=false;
                again_copy.why="the eye texture did not come";
                if (!look && ask_again(copy,cc_doll_ptr(),choice.rgb)) { visit_ask=choice; return; }
                visit.rgb=saved_rgb(who);
                say(look?"Look changed. Select the colour again.":"Eye textures still inconsistent. Preview again.");
                return;
            }
        }
        if (g_now<retry.next) return;
    }
    if (created || changed) {
        if (!wardrobe_ready_at) wardrobe_ready_at=g_now+0.4;
        if (g_now<wardrobe_ready_at) return;
        wardrobe_ready_at=0;
    }
    // A colour selection during a draw change must not sample a temporary
    // base texture. Preserve the pending UI event until the remap arrives.
    if (g_preview.on && g_preview.rgb>=0 && copy.set && !created && !changed &&
        (copy.missing_until || new_drawing(copy.eye))) {
        step_lease(copy,cc_doll_ptr());
        if (copy.missing_until) return;
    }
    if (visit_waits && eye_making()) { pick_waits("its picture is still being made"); return; }
    const bool again=g_cfg.eye_again && again_copy.ask.due(g_now);
    if (created || changed || g_preview.on || visit_waits || again) {
        auto p=cc_pose_target();
        if (!p) { pick_waits("the preview is not ready yet"); return; }
        g_held_f5={};
        const bool alone=again && !created && !changed && !g_preview.on && !visit_waits;
        visit_waits=false;
        if (visit_ask.on && !g_preview.on) g_preview=visit_ask;
        visit_ask={};
        if (created || changed) again_copy.ask.look(g_now,false);
        int rgb=created?saved_rgb(who):visit.rgb;
        const bool requested=g_preview.on && g_preview.who==who;
        const bool drag=requested && g_preview.drag;
        if (requested) rgb=g_preview.rgb;
        const auto request=g_preview;
        g_preview.on=false;
        copy.save_when_ready=false;
        again_now(copy,rgb,alone);
        const auto preview_source=(created || changed)?source_for(who,true):visit.source;
        visit={p,g_doll.h,g_wd_gen,g_doll.mir_at,rgb,preview_source};
        if (rgb>=0 || copy.entry) {
            say("");
            if (prepare(copy,p,who,rgb,drag,requested)) {
                copy.save_when_ready=requested && !drag && rgb>=0;
                if (g_cfg.eye_again && requested && rgb>=0) visit_ask=request;  // (until it is seen on the preview)
            } else if (retry.until || eye_waits) {
                g_preview=request;
                visit_waits=eye_waits;
                return;
            } else if (eye_passing && ask_again(copy,p,rgb)) {
                if (requested) visit_ask=request;
            } else {
                visit.rgb=copy.entry?copy.rgb:saved_rgb(who);
            }
        } else say("Original eyes on the preview.");
    }
    if (copy.entry) {
        step_lease(copy,cc_doll_ptr());
        if (!copy.entry && visit.rgb>=0) {
            if (ask_again(copy,cc_doll_ptr(),visit.rgb)) say("Waiting for the eye texture...");
            else visit_ask={};
        }
    } else if (visit.rgb>=0) watch_look(again_copy,cc_doll_ptr());
    if (copy.set && copy.rgb==visit.rgb) again_copy.ask.is_on(g_now), visit_ask={};
    if (copy.save_when_ready && copy.set && copy.src.who==who) {
        copy.save_when_ready=false;
        const int old=saved_rgb(who);
        if (old!=copy.rgb) {
            saved_set(who,copy.rgb);
            if (!saved_store()) { saved_load(); say("Could not save modmee_iris.tsv."); return; }
        }
        g_ask={who,copy.rgb,true};
        logf("IRIS: verified apply for %08x (#%06X), player after F5 closes",who,copy.rgb);
        say("Saved "+hex6(uint32_t(copy.rgb))+". Close F5 to apply.");
    }
}
void tick() {
    if (!g_was_on) {
        g_was_on=true;
        saved_load();
        logf("IRIS: local eye materials, %zu saved",g_saved.size());
        if (const auto why=incompatible()) {
            char seen[3*sizeof renderer_seen+1]{};
            for (size_t i=0;i<sizeof renderer_seen;++i) snprintf(seen+3*i,4,"%02x ",renderer_seen[i]);
            if (std::string_view(why)=="renderer")
                logf("IRIS: layout check failed at renderer %s: %s, %s",probe_line().c_str(),renderer_why,seen);
            else
                logf("IRIS: layout check failed at %s %s",why,probe_line().c_str());
        } else {
            logf("IRIS: renderer and material layout checks passed");
            note_front();
        }
        look_due(0.65);
    }
    const uint32_t who=g_who_played;
    if (g_load_now || g_load_screen || !supported(who)) {
        if (g_events.who || player.entry || copy.entry) shutdown();
        return;
    }
    if (g_events.who!=who || g_events.load!=g_load_over_gen) {
        if (g_events.who) shutdown();
        g_events.who=who;
        g_events.load=g_load_over_gen;
        look_due(1.0);
    }
    uint32_t seen_now=g_seen.load(std::memory_order_acquire);
    if (g_events.seen!=seen_now) { g_events.seen=seen_now; look_due(0.8); again_player.ask.look(g_now,false); }
    if (g_cc.open) { g_events.cc_open=true; editor(who);return; }
    if (g_events.cc_open) {
        g_events.cc_open=false;
        close_copy();
        again_player={};
        world_ready_at=g_now+0.6;
        look_due(0.6);
    }
    if (g_now<world_ready_at) return;
    const int rgb=saved_rgb(who);
    if (player.entry) {
        const int was=player.rgb;
        step_lease(player,real_player_ptr());
        if (!player.entry) {
            leave_note(who,true,"Last time "+hex6(uint32_t(was))+" did not stay on the character after F5 closed: "+g_note);
            if (rgb>=0) ask_again(player,real_player_ptr(),rgb);
        } else if (player.set && was==rgb) {  // (an older colour that is still on is no answer)
            again_player.ask.is_on(g_now);
            if (g_left.player) g_left={};
        }
    } else if (rgb>=0) watch_look(again_player,real_player_ptr());
    const bool asked=(g_ask.on && g_ask.who==who) || (g_look_at>=0 && g_now>=g_look_at), again=g_cfg.eye_again && again_player.ask.due(g_now);
    if (!asked && !again) return;
    if (const char* why=world_wait(who)) {
        const bool missing=rgb>=0 ? !(player.set && player.rgb==rgb) : player.entry!=0;  // (nothing to say while the right eyes are on)
        if (missing && g_held_player.tell(why)) {
            logf("IRIS: player %s waits for %.0f s: %s (%s)",rgb>=0?hex6(uint32_t(rgb)).c_str():"original eyes",g_now-g_held_player.since,why,world_state().c_str());
            if (rgb>=0) leave_note(who,true,hex6(uint32_t(rgb))+" is saved but was not on the character yet when F5 opened: "+why+".");
        }
        return;
    }
    g_held_player={};
    g_look_at=-1;
    g_ask.on=false;
    again_now(player,rgb,!asked);
    if ((rgb>=0 || player.entry) && !prepare(player,real_player_ptr(),who,rgb)) {
        if (eye_waits) look_due(0.05);  // again in a moment, the eyes stay as they are until then
        else {
            if (!(eye_passing && ask_again(player,real_player_ptr(),rgb))) logf("IRIS: player material unavailable");
            if (rgb>=0) leave_note(who,true,"Last time "+hex6(uint32_t(rgb))+" did not go onto the character after F5 closed: "+g_note);
        }
    }
}
} // namespace surface

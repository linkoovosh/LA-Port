// Native outfit queue for the main Lucia look path. The handle identifies
// the game object. The key distinguishes visits and edits on that object.
struct LookBackend1021 {
    struct Key {
        uintptr_t actor;
        uint32_t who, load, wardrobe;
        uint64_t model, head;
        double visit, selection;
        bool copy, cross, enabled;
        bool operator==(const Key&) const = default;
    };
    using Row=std::vector<Item>;
    modmee::Delivery<Key,Row> delivery;
    StreamId id{};
    uint32_t source=0xFFFFFFFF;
    Key current() const;
    bool begin(uint32_t c,const Row& wanted) {
        const auto key=current();
        StreamId next{};
        if (!key.actor || wanted.empty() || !stream_start(c,next) || !(current()==key)) return false;
        id=next;
        source=c;
        delivery.begin(key,wanted);
        return true;
    }
    enum class Decision { Wait, Discard, Apply };
    Decision poll(bool sameHandle,double elapsed,bool loaded) const {
        if (!sameHandle || !delivery.loading() || !(current()==delivery.key()) ||
            !(elapsed>=0 && elapsed<=30.0) || !stream_current(source,id)) return Decision::Discard;
        return loaded ? Decision::Apply : Decision::Wait;
    }
    // No inventory evidence from a different selection can settle this one.
    bool confirmed(const Row& intended,const Row& worn) {
        if (intended.empty() || worn.empty() || story_body::LookProof::from(intended).mismatch(worn))
            return false;
        const auto key=current();
        if (delivery.state()==modmee::Phase::Idle) return true;
        if (!(key==delivery.key())) {
            // A new selection may already be worn without submitting a
            // collection. A handoff within this selection is never proof.
            return !key.selection || key.selection!=delivery.key().selection;
        }
        if (!delivery.awaiting() && delivery.state()!=modmee::Phase::Matched) return false;
        // Garments can take longer than the head. Recheck the frozen look
        // on every observation until both are ready to enter Undo.
        if (story_body::LookProof::from(delivery.expected()).mismatch(worn)) return false;
        return !delivery.awaiting() || delivery.observe(key,modmee::Evidence::Match);
    }
    bool apply(vise::NativeHandle ped, uint32_t collection, const std::pair<uint64_t,uint64_t>& request) {
        const auto key=current();
        if (!delivery.loading() || !(key==delivery.key()) || collection!=source || request!=id) return false;
        bool complete=false;
        const auto built=coll_items(collection,&complete);
        const bool valid=complete && !built.empty() && wd_preview_complete(delivery.expected(),built) &&
                         story_collection_ok(ped,collection) && key==current();
        const bool ok=valid && stream_apply(ped,collection,request);
        delivery.accept(key,ok);
        return ok;
    }
} g_look_backend;

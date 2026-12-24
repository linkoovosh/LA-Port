// Script-thread observations only. No code path reads these back into a look.
struct LayerTrace {
    std::vector<std::string> lines;
    template<class H>
    void record(const char* phase, uint32_t lead,H actor,uint32_t load,uint32_t rev,uint32_t dress,
                const WearSet& set,const std::vector<Item>& seen,bool complete,
                const std::vector<Item>& requested={}) {
        std::ostringstream out;
        const bool requestOnly=std::string_view(phase).ends_with("-request");
        out<<phase<<" lead="<<lead<<" actor="<<actor.lo<<"/"<<actor.hi<<" load="<<load
           <<" revision="<<rev<<" dress="<<dress<<(requestOnly?" pending":complete?" complete":" incomplete");
        int count=0;
        auto emit=[&](const char* what,Item item) {
            if (++count<=256) out<<" "<<what<<"="<<std::hex<<item.h<<":"<<item.v<<std::dec;
        };
        auto cleared=[&](Item i){
            return std::any_of(set.tattoo_off.begin(),set.tattoo_off.end(),[&](Item j){return i.h==j.h;});
        };
        auto compare=[&](Item i){
            if (!complete || cleared(i) || std::find(seen.begin(),seen.end(),i)!=seen.end()) return;
            bool variant=std::any_of(seen.begin(),seen.end(),[&](Item j){return j.h==i.h;});
            emit(variant?"variant":"missing",i);
        };
        for (auto i:set.tattoo_off) emit("cleared",i);
        for (const auto& [kind,row]:set.kinds) {
            if (row.empty()) {
                out<<" clear-kind="<<kind;
                auto old=set.was.find(kind);
                if (old!=set.was.end()) for (auto i:old->second) emit("cleared",i);
            }
            for (auto i:row) { emit("selected",i); compare(i); }
        }
        for (auto i:requested) { emit("requested",i); compare(i); }
        for (auto i:seen) emit("observed",i);
        if (count>256) out<<" truncated";
        auto line=out.str();
        if (!lines.empty() && lines.back()==line) return;
        if (lines.size()==32) lines.erase(lines.begin());
        lines.push_back(std::move(line));
    }
    void report(std::ostringstream& out) const {
        for (auto& line:lines) out<<line<<"\n";
    }
} g_layer_trace;

#pragma once
#include <cstdint>

namespace editor_input {
enum Action {
    Tab=1, Slider, Reset, Press, Close, Select, ToggleDrag, X, Y, ResetDot, AltX, AltY,
    Text, Undo, Redo, Compare, Release, Character, Camera, Rotate, Tilt, Zoom, Remove,
    Category, Surprise, Chip, ResetAll, Save, Colour=29, ClearColour, OpenDye, Dye, Favorite, ExpandStyles,
    MoreFold,  // ui3 (overhaul 12-19): the top bar's MORE (a 0: open / close, 1: close)
    Back  // ui3: the Esc / B prompt clicked - one step of the back chain, as Esc / B (the editor closes only at its end)
};
inline bool row_event(int action) {
    switch (action) {
    case Slider: case Reset: case Press: case Select: case Remove: case OpenDye: case Dye: case Favorite: case ExpandStyles: return true;
    default: return false;
    }
}

struct Event {
    int type=0, a=0;
    float f=0;
    int npc_session=0, tab=-1, act=0, arg=0;
    uint64_t view_session=0;
    uint32_t preset_who=0, npc_controls_who=0;
    uint64_t transaction=0;
    uint32_t outfitFp=0, hair_key=0;
    int hair_who=0;
    uint32_t garment_key=0;
    int garment_who=0;
    uint32_t dye_session=0;
    int row_kind=-1;
    bool stamped=false;
    int page=-1;
    uint32_t row_key=0;
    bool naming=false;

    template<class View>
    bool bind(const View& v) {
        stamped=true;
        page=v.tab;
        view_session=v.view_session;
        npc_session=v.npc_session;
        npc_controls_who=v.npc_controls_who;
        garment_who=v.who;
        dye_session=v.dye_session;
        if (!row_event(type)) return true;
        if (a<0 || a>=static_cast<int>(v.rows.size())) return false;
        const auto& r=v.rows[a];
        tab=v.tab; act=r.act; arg=r.arg; row_kind=r.kind;
        transaction=r.transaction;
        row_key=r.key;
        naming=r.naming;
        preset_who=v.preset_who;
        outfitFp=r.outfitFp;
        if (type==OpenDye || type==Dye) garment_key=r.dye_item;
        else if (type==Press || type==Select) {
            if (r.garment_pick) {
                if (!r.key || npc_session || (v.who!=1 && v.who!=2)) return false;
                garment_key=r.key;
                if (type==Select) type=Press, f=-1.f;
            }
            if (r.wk==31 && (v.who==1 || v.who==2) && !npc_session)
                hair_key=r.key, hair_who=v.who;
        }
        return true;
    }
    template<class View>
    bool matches_row(const View& v) const {
        // Always let go of Compare and let the owner close the menu.
        if (type==Close || type==Release) return true;
        if ((stamped || tab>=0) && (view_session!=v.view_session || garment_who!=v.who ||
            npc_session!=v.npc_session || npc_controls_who!=v.npc_controls_who)) return false;
        if ((type==Colour || type==ClearColour || type==Slider || type==Reset || type==Dye)
            && dye_session!=v.dye_session) return false;
        if (stamped && (type==Text || type==Category || type==Colour || type==ClearColour ||
                        type==ResetAll || type==Save || type==Surprise) && page!=v.tab) return false;
        if (!row_event(type)) return true;
        if (a<0 || a>=static_cast<int>(v.rows.size()) || tab!=v.tab || preset_who!=v.preset_who) return false;
        const auto& r=v.rows[a];
        if ((stamped && ((type!=Dye && type!=OpenDye && row_key!=r.key) || naming!=r.naming)) || act!=r.act || arg!=r.arg || transaction!=r.transaction ||
            (row_kind>=0 && row_kind!=r.kind)) return false;
        if (type==OpenDye || type==Dye)
            return garment_key && dye_session && !npc_session && !preset_who &&
                   garment_key==r.dye_item && (type==OpenDye || r.dye_rgb>=0);
        if (type==Press || type==Select) {
            if (garment_key || r.garment_pick)
                return garment_key && !npc_session && !preset_who && r.garment_pick && garment_key==r.key;
            if (hair_who || (r.wk==31 && !npc_session && (v.who==1 || v.who==2)))
                return hair_who==v.who && r.wk==31 && !preset_who && hair_key==r.key;
        }
        return outfitFp==r.outfitFp;
    }
    template<class View>
    bool merge(const Event& newer,const View& v) {
        if (type!=newer.type || a!=newer.a || !matches_row(v)) return false;
        switch(type) {
        case Slider: f=newer.f; return true;
        case X: case Y: case AltX: case AltY: case Rotate: case Tilt: case Zoom: f+=newer.f; return true;
        default: return false;
        }
    }
};

// Keep the release paths available even after a flood of motion or key events.
struct Queue {
    uint64_t session=0;
    uint32_t version=0;
    int selected=-1;
    template<class Events,class View>
    void push(Events& q,Event e,const View& v) {
        if (!e.bind(v)) return;
        if (!q.empty() && q.back().merge(e,v)) return;
        if (q.size()>=256) {
            if (e.type!=Close && e.type!=Release) return;
            // A second Compare can start after an earlier Release. The
            // last Release must remain after that press in queue order.
            if (q.back().type==e.type) return;
            for (auto it=q.begin();it!=q.end();++it) {
                if (it->type!=Close && it->type!=Release) {q.erase(it);break;}
            }
            if (q.size()>=256) return; // already contains only terminal events
        }
        if (e.type==Select && e.hair_key && session==v.view_session && version==v.ver && selected==e.a)
            e.type=Press,e.f=-1.f;
        session=v.view_session;
        version=v.ver;
        selected=e.type==Select && e.hair_key ? e.a : -1;
        q.push_back(e);
    }
};
}

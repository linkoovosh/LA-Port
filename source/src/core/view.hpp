#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Everything handed from the script thread to the panel is owned by value.
// Row actions remain opaque to the renderer.
struct CcRow {
    bool operator==(const CcRow&) const = default;
    std::string text, value;
    int kind = 0;  // 0 button, 1 slider, 2 heading, 3 the search box, 4 a line of help, 5 a row of choices (text "a|b|c", value "010"), 6 a line of a list
    float frac = 0, base = -1;
    bool changed = false, on = false;  // on: a list line that is what is worn now
    int act = 0, arg = 0;  // the panel echoes these back, only the game thread executes the action
    bool rest = false;     // shop-ui: a slider that does nothing on the body shown (drawn dimmed)
    int pic = -1;          // ui1: a card of the Character page (kind 8): its picture - 0 Lucia, 1 Jason, 2 anyone, 3 a saved character, 4 a person, 5 the nearest
                           // ui1 snap 2: kind 6 - 50 a piece card, 51 one more style of the card above (drawn as its swatch, no line of its own);
                           // kind 4 - 30 the any-colour wheel (arg: hair 0 / beard 1), 40 an empty list ("nothing here")
    uint32_t key = 0;      // ui1 snap 2: a piece card's picture (the piece's name: modmee_thumbs\<key>.png), 0 none
    int wk = -1;           // ui1 snap 2: a piece card's wardrobe kind (its stand-in picture when it has none yet)
    bool modelTile=false; // Provider imagery never enters the wardrobe capture queue.
    bool modelGone=false; // F5 Models (12-19): an imported character that is removed; its slot frees after a restart (drawn dimmed, tagged)
    int gx = -1;           // ui1 snap 2b: a piece card's column in the grid (0 starts a line, its height is the line's; 52 the others)
    std::string sub, var;  // ui1 snap 2: a piece card's second line ("replaces Rose"); its style or colour ("Light Pink")
    int ps = 0;   // ui2: a piece card's picture: 0 there (or on its way from the disk), 1 being taken (a bake has it), 2 none could be taken (the stand-in, logged)
    bool shareable = false, naming = false, copyClothes = false;
    bool copyFace = false;  // Copy face (12-13): the row's "Copy face" button (chip 104; face_copy_ui.inc)
    int tag = 0;  // ui2: 1 the None card of a category, 2 its Default card (kind 6, pic 50/52)
    uint64_t transaction = 0;  // stamped on actions bound to a particular draft
    uint32_t outfitFp = 0;
    bool garment_pick = false;  // a fitted, selectable clothing card on a story character
    uint64_t favorite_key = 0;
    bool favorite = false;
    uint32_t dye_item = 0; // actual item ID, independent of the thumbnail and its cache key
#ifdef MODMEE_LOCAL_GARMENTS
    gtafits::Picture outfitPhoto; // Immutable, decoded by a worker before publication
#endif
    bool localizeListLabel = false; // Built-in choices only. Saved names remain literal.
    int dye_rgb = -1, dye_h = 0, dye_s = 0, dye_v = 0;
};
// Three compact columns, two large columns or one large card per style.
inline void arrange_cards(std::vector<CcRow>& rows,size_t first,int style) {
    int col=0;
    for(size_t i=first;i<rows.size();++i) {
        auto& r=rows[i];
        if(r.kind!=6 || r.pic<50 || r.pic>52){col=0;continue;}
        if(r.pic==51 && style!=2)continue;
        r.gx=col;
        r.pic=col ? 52 : 50;
        col=(col+1)%(style==0 ? 3 : 2);
    }
}
// D-pad and keyboard use the same card geometry as pointer selection.
// Vertical movement off the grid reaches the nearest ordinary control.
inline int model_grid_move(const std::vector<CcRow>& rows,int at,int dx,int dy){
    const int n=int(rows.size());
    if(at<0||at>=n||!rows[at].modelTile)return -1;
    int first=at,last=at;
    while(first>0&&rows[first-1].modelTile)--first;
    while(last+1<n&&rows[last+1].modelTile)++last;
    if(dx)return std::clamp(at+dx,first,last);
    if(!dy)return at;
    int next=at+3*dy;
    if(next>=first&&next<=last)return next;
    if(dy>0&&at-rows[at].gx+3<=last)return last;
    for(int i=dy>0?last+1:first-1;i>=0&&i<n;i+=dy){
        auto k=rows[i].kind;
        if(k!=2&&k!=3&&k!=4)return i;
    }
    return at;
}
struct CcView {
    bool modelShelf=false;
    std::string modelStatus;
    bool modelWaiting=false;  // F5 Models (12-19): removals wait for a game restart (the badge is drawn gold)
    int modelBack=-1;
    int fitsList=0; // positive for a list page, negative for its review
    bool inline_load=false;
    bool model_edit=false;
    int card_style=0;
    uint64_t import_id = 0;  // only a close event from this preview can cancel it
    bool operator==(const CcView&) const = default;
    uint32_t dye_session = 0;
    bool open = false;
    uint32_t ver = 0;
    int sel = 0, tab = 0;
    std::string base, note;
    std::vector<std::string> tabs;
    std::vector<char> tab_changed;
    std::vector<CcRow> rows;
    int grab = -1;  // "Drag on the body": -1 not in this build, 0 off, 1 on
    int busy = 0;   // a look is being taken or put on: 1..8, the lit dot of the spinner; 0 none
    bool can_undo = false, can_redo = false, cmp = false;
    bool can_surprise = false;  // shop-ui (12-10): the SURPRISE ME tool (a whole random character)
    uint32_t top = 0;  // counts up when the list should jump back to its top
    std::string keys;  // the line of key help for this page
    std::string npc;   // the person of the world in the editor (who 3)
    int who = 0;       // the character on the screen: 1 Lucia, 2 Jason, 3 a person of the world, 0 someone else / not known
    int swap = 0;      // 0 the other one cannot be switched to now, 1 can, 2 switching
    int cam = -1;      // the view button that is lit: 0 face, 1 upper body, 2 whole body; -1 none
    std::string desc;  // shop-ui: what the chosen row does (shown at the panel's foot)
    std::vector<std::string> kinds;  // shop-ui: the page's kinds (Tops, Shirts...), a strip under the tabs; empty: none
    std::vector<char> kind_changed;  // a kind with a pick of its own has a mark
    int kind = -1;                   // the chosen kind
    std::string enter;               // shop-ui: what Enter / A does on the chosen row when it is not plain "Select" ("Add", "Take off")
    bool can_cmp = true;             // shop-ui: "Hold: before" can show something (not for a person, nor on the look's own body)
    // ui1 (12-11): a character coming into the editor - its copy is made, dressed, its look put on. The open picture is
    // covered by a curtain with these steps until the copy is calm (su_load_fill: the copy's own states, no timer)
    int load = 0;          // 0 nothing; 1 the copy is being made, 2 it is being dressed, 3 its look is going on, 4 ready (the curtain lifts)
    int load_slot = 0;     // the who button it is for: 1 Lucia, 2 Jason, 3 a person
    int load_ms = 0;       // how long it has taken so far
    std::string load_who;  // "Lucia", "Jason", a person's name
    std::string load_how;  // what the copy is made of ("a person of the world", "the look's own body"); may be empty
    // ui1: the top bar (SAVE LOOK, RESET) and a wardrobe page's extras
    bool can_save = false, can_reset = false;
    bool ui3 = false;   // overhaul 12-19 (ui3): the streamlined chrome (g_cfg.ui3)
    bool more = false;  // overhaul: the top bar's More fold is open (Reset everything, Surprise me, Body dots)
    int home = -1;      // overhaul: the tab of the Character page (the end of the Esc / B chain before F5 closes)
    std::string esc;    // ui3: what Esc / B does next, as its prompt says it ("Close" only at the end of the back chain)
    int npc_session = 0;
    uint64_t view_session = 0;
    uint32_t preset_who = 0;  // body preset list on the People page
    uint32_t npc_controls_who = 0;  // whose measured list the NPC body-part rows index
    std::vector<std::string> worn;  // the "wearing now" chips (a click on a chip's x takes it off: ev 26 a = index)
    std::vector<int> kind_count;    // the pieces of each kind of the kinds strip (-1: not counted)
    std::string hidden;             // what the filter row leaves out, in words ("142 for women hidden"); empty: nothing
    // ui2: real pictures - whose body the cards' pictures are of (modmee_thumbs\<body>\: 1 female, 2 male, 3 other), a count
    // of pictures taken (the panel looks again for the missing ones), the portraits of the one in the editor / coming in
    int tbody = 0;
    uint32_t tgen = 0, who_key = 0, load_key = 0;
    uint32_t tlook = 0;  // ui2 B2: the look whose pictures the cards show first (thumbs.inc; 0: the body's only)
    int bake_i = 0, bake_n = 0;          // the bake (pictures of a page's pieces): picture i of n; n 0: no bake
    std::string bake_kind, bake_what;    // the kind ("Hats") and the piece being photographed now
    bool bake_rack = false;              // rel31: the rack takes them (the editor's copy is not touched): no curtain, a small pill
};
// Publish under the host's lock. Presentation-only updates and invisible
// binding changes are equally significant. Never reuse version zero.
inline bool publish_panel(CcView& published,CcView&& next)
{
    next.ver=published.ver;
    if (next==published) return false;
    if (++next.ver==0) ++next.ver;
    published=std::move(next);
    return true;
}
#include "menu.hpp"
using CcEv = editor_input::Event;

// VIEWCOVER hold (iss6, owner 12-11 14:52: "surprise me still shows all the glitchy swapping and twitching").
// While held, a still of the character view (the newest frame from just before the hold) covers the game's picture, so
// the copy's re-dressing is not seen. Released by vc_release (the caller: the copy is fully dressed), after max_s
// seconds, by any input on the character view, or when the editor closes. Log line at the release:
// "view cover: held N.NN s (why), released by <done|cap|input|close>".
// Defined in thumbs.inc (the cover itself: thumbcap.cpp). view_cover=0 in modmee.ini: the calls do nothing.
// Callers: creator.inc cc_pick_person (a person's look picked); shopui.inc su_surprise_all / su_surprise_tick (iss5).
// Included inside plugin.cpp's unnamed namespace (creator.inc, before shopui.inc).
#pragma once
void vc_hold(const char* why, double max_s = 2.5);  // a new hold while held: the newest why, the cap counted from now
void vc_release(const char* why);                   // the copy is fully dressed (why: for the reader of the call)
bool vc_held();

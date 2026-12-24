// INGAME-IMPORT (12-11): the rows of "Import clothing" on the Clothes page (import_ui.inc). No game types here:
// tools/uitest draws the same rows into PNGs from this file.
#pragma once
#include <string>
#include <vector>

constexpr int A_IU_START = 931;   // "Import clothing" (the file list opens)
constexpr int A_IU_FILE = 932;    // a model file of the folder (arg: its index)
constexpr int A_IU_BODY = 933;    // who it is made for (arg: 1 Jason, 2 Lucia, 3 both)
constexpr int A_IU_BACK = 934;    // back one step (arg: 0 closes the import rows, 1 back to the files)
constexpr int A_IU_OPEN = 935;    // the folder opens in Explorer
constexpr int A_IU_CANCEL = 936;  // the converter is stopped
constexpr int A_IU_ADD = 937;     // a ready kit: added now (F5 stays open; import_add_open=1 only - GUESS)

enum IuSt { IU_IDLE = 0, IU_FILES, IU_BODY, IU_RUN, IU_READY };

struct IuFile {
    std::string name;  // UTF-8, as shown
    std::string what;  // "2.1 MB, glb"
};
struct IuView {
    int st = IU_IDLE;
    std::string folder = "Documents\\Modmee\\Import";
    std::string folder_bad;  // the folder is a link / cannot be read
    std::vector<IuFile> files;
    std::string file;   // the picked file (UTF-8)
    std::string body;   // "Jason" / "Lucia" / "Jason, then Lucia"
    int pct = 0;
    std::string step;   // the converter's last progress text
    int secs = 0;
    int job_i = 0, job_n = 0;  // "Jason, 1 of 2"
    std::string job_who;
    std::string last;   // the result of the last import (shown on the idle row's line under it)
    bool last_bad = false;
    std::string conv_missing;  // the converter's path when it is not there
    bool busy_other = false;   // a core change waits / a remove waits: no start now
    std::string busy_why;
    bool add_open = false;     // import_add_open=1: a ready kit can be added with F5 open
    std::string ready_label;
};

// row(kind, text, act, arg, value): kinds as creator.inc's CcRow (0 button, 2 heading, 4 help line, 6 list line)
template <class Row>
void iu_rows_build(const IuView& s, Row row)
{
    if (s.st == IU_IDLE) {
        row(0, "Import clothing", A_IU_START, 0, s.folder);
        if (!s.last.empty())
            row(4, s.last, 0, 0, std::string());
        return;
    }
    if (s.st == IU_FILES) {
        row(2, "Import clothing", 0, 0, std::string());
        if (!s.conv_missing.empty()) {
            row(4, "Install AutoFit first. " + s.conv_missing, 0, 0, std::string());
            row(0, "Back", A_IU_BACK, 0, std::string());
            return;
        }
        if (!s.folder_bad.empty()) {
            row(4, s.folder_bad, 0, 0, std::string());
            row(0, "Back", A_IU_BACK, 0, std::string());
            return;
        }
        row(4, "Add GLB, glTF, FBX, OBJ or VRM to " + s.folder +
                   ". Choose a file to fit it. Imports use the donor fabric.",
            0, 0, std::string());
        row(0, "Open the folder", A_IU_OPEN, 0, s.folder);
        for (size_t i = 0; i < s.files.size(); ++i)
            row(6, s.files[i].name, A_IU_FILE, static_cast<int>(i), s.files[i].what);
        if (s.files.empty())
            row(4, "No model files in the folder yet.", 0, 0, std::string());
        row(0, "Back", A_IU_BACK, 0, std::string());
        return;
    }
    if (s.st == IU_BODY) {
        row(2, "Import " + s.file, 0, 0, std::string());
        row(4, "Who is it for? It is fitted to that body. Both makes two pieces, one after the other.", 0, 0, std::string());
        if (s.busy_other)
            row(4, "Not now: " + s.busy_why, 0, 0, std::string());
        row(0, "Jason", A_IU_BODY, 1, "men");
        row(0, "Lucia", A_IU_BODY, 2, "women");
        row(0, "Both", A_IU_BODY, 3, "Jason, then Lucia");
        row(0, "Back", A_IU_BACK, 1, std::string());
        return;
    }
    if (s.st == IU_RUN) {
        row(2, "Importing " + s.file, 0, 0, std::string());
        std::string who = s.job_who;
        if (s.job_n > 1)
            who += ", " + std::to_string(s.job_i) + " of " + std::to_string(s.job_n);
        row(4, std::to_string(s.pct) + "% - " + (s.step.empty() ? std::string("starting the converter") : s.step) + " (" + who + ", " +
                   std::to_string(s.secs) + " s)",
            0, 0, std::string());
        row(4, "You can keep playing and keep this open. The first import reads some game files first (about a minute).", 0, 0, std::string());
        row(0, "Cancel", A_IU_CANCEL, 0, std::string());
        return;
    }
    if (s.st == IU_READY) {
        row(2, "Ready: " + s.ready_label, 0, 0, std::string());
        row(4, "Close F5 to add it. Its card is chosen when you open F5 again.", 0, 0, std::string());
        if (s.add_open)
            row(0, "Add it now", A_IU_ADD, 0, "F5 stays open (test)");
        row(0, "Cancel", A_IU_CANCEL, 0, "the piece is not added");
    }
}

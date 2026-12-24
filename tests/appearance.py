"""Compile production appearance paths against synthetic actors, skeletons and overlay buffers."""
from pathlib import Path
import sys, subprocess, tempfile

here = Path(__file__).resolve().parent
root = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else here.parent
src = root / 'source/src'
def part(name, start, stop=None):
    text = (src / name).read_text()
    i = text.index(start)
    return text[i:text.index(stop, i) if stop else None]

def skin(start, stop=None):
    return part('skin.inc', start, stop)

def ui(start, stop):
    return part('creator.inc', start, stop)

def cloth(start, stop):
    return part('clothmesh.inc', start, stop)

code = (here / 'appearance.cpp').read_text()
code = '#define EXPECTED 1\n' + code
parts = {
    'identity': part('plugin.cpp','struct Item {','bool g_pool_ok ='),
    'story': part('story_repair.inc','bool story_ok_plain(', 'bool story_model(') +
             'bool fc_story_ok(uint32_t,const std::vector<Item>&){return false;}  // Copy face: none here\n',
    'pose': part('sculpt.inc','bool pose_base(', 'void fs_adjust('),
    'mesh': cloth('enum { CM_ALL','std::vector<CmPiece> g_cm;') +
            part('facemesh.inc','void fm_dec(', 'void fm_decode_all(') +
            cloth('void cm_dec(', 'uint64_t cm_fnv(') +
            cloth('float cm_ss(', '// Sorts the walk') +
            cloth('struct CmShape {','// Puts words'),
    'jasonMarks': part('other_look.inc','        if (!full_pending(g_ol.who) && g_cc_marks', '        if (!ol_clothing(i.h)'),
    'luciaMarks': part('plugin.cpp','            if (!full_pending(PERSCHAR_LUCIA) && (g_cc_marks', '            if (!g_cfg.body_meshes'),
    'controls': ui('bool cg_has(', 'const CcPair* cc_pair_of(') +
                ui('void cc_marks_set(', 'std::filesystem::path cc_char_file_of(') +
                part('wear_ui.inc','struct MarkPlace {','bool look_places_known(') +
                part('plugin.cpp','float cc_frame(', 'double g_frame_check_at') +
                ui('float cc_size_base()', 'std::string cc_look_name();'),
    'heightRow': ui('void cc_row_slider(', '// the skin tone slider') +
        'CcRow heightRow(){CcView v;char b[64];\n' +
        ui('        const float base = cc_size_base(), size = cc_size_now();','        for (int a : {A_FAT, A_MUSCLE})') +
        'return v.rows.at(0); }\n',
    'sliders': ui('    case A_CF: {','    case A_HC: {') +
               ui('    case A_PAIR: {','    default:') +
               ui('    case A_MARKS: {','    case A_SETTING:'),
    'tint': skin('constexpr size_t SK_PRE', '// ---- the sorter stub') +
            skin('constexpr int SK_WHO', 'uintptr_t sk_find(') +
            skin('int sk_zone_of(', 'void sk_sort_cb(') +
            skin('SkList g_sk_notex', 'uint64_t sk_tex_of('),
    'apply': skin('struct SkLim {','uint64_t sk_model_of(') +
             skin('bool sk_story_model(', '// every ped in the game') +
             skin('struct SkTally {','// ---- script thread') +
             skin('const UnColour* sk_sample('),
}
for name, text in parts.items():
    assert code.count('// @' + name) == 1
    code = code.replace('// @' + name, text)
with tempfile.TemporaryDirectory() as d:
    exe = Path(d)/'appearance'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-fno-sanitize-recover=all',
                    '-I',src,'-x','c++','-','-o',exe],input=code,text=True,check=True)
    subprocess.run([exe],cwd=d,check=True)

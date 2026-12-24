"""Exercise the ordinary mirror request around real dispatch and delivery boundaries."""
import tempfile,sys,subprocess
from pathlib import Path
root=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else Path(__file__).resolve().parents[1]
f=root/'tests/world_copy.py'
ns={'__file__':str(f),'__name__':'authority'}
exec(f.read_text().split('\nwith tempfile.TemporaryDirectory() as tmp:')[0],ns)
code=ns['code'].split('    start();tick();tick();tick();check("complete selected mirror"')[0]
code=code.replace('uint64_t sk_model_of(uintptr_t){return story;}', '''uint64_t actualModel=0;
uint64_t sk_model_of(uintptr_t){return actualModel;}''')
code=code.replace('H entity_guid(uintptr_t){return actor;}','bool recycled=false;H entity_guid(uintptr_t){return recycled ? H{2,99} : actor;}')
code=code.replace('List coll_items(uint32_t c){assert(coll_valid(c)&&live);return built;}',
    'bool saveDuringRead=false;List coll_items(uint32_t c){assert(coll_valid(c)&&live);if(saveDuringRead)saving=true;return built;}')
code+=r'''
    int denied=0,positive=0;
    for(auto who:{PERSCHAR_LUCIA,PERSCHAR_JASON})
    for(bool strippedRow:{false,true})
    for(std::string t:{"ok","save","load","scene","swap","dead","npc","recycled","wrong","model","expired","recover","new_event","invalid","unknown_cut","late_save","standin","busy"}){
        start(who);g_cfg.enabled=false;g_cc_who=g_who_played;
        models={who==PERSCHAR_LUCIA ? story : 0xFBF1DAE41545B75Dull};
        actualModel=models.front();actor={2,1};recycled=saveDuringRead=false;g_game_cut=g_bs_on=g_hl_transition=false;
        const auto clean=stock_body(who);
        w.items=worn=clean;
        if(strippedRow)worn=lost(worn);
        else std::erase_if(worn,[](auto i){return place(i.h)==head;});
        const auto before=worn;
        assert(before!=clean && stripped(who,worn)==strippedRow);
        ready=false;tick();assert(live==1 && requests==1 && applies==0);
        if(t=="save")saving=true;
        if(t=="load")g_load_screen=true;
        if(t=="scene")g_game_cut=true;
        if(t=="swap")g_bs_on=true;
        if(t=="dead")alive=false;
        if(t=="npc")npc=true;
        if(t=="recycled")recycled=true;
        if(t=="wrong")wrong=true;
        if(t=="model")actualModel=7;
        if(t=="expired")g_now+=16;
        if(t=="recover")worn=clean;
        if(t=="new_event")++g_other_dresses.seq;
        if(t=="invalid")invalidId=true;
        if(t=="unknown_cut")unreadable=true;
        if(t=="late_save")saveDuringRead=true;
        if(t=="standin")g_cc_made.push_back({2,actor});
        if(t=="busy")g_hl_transition=true;
        ready=true;tick();
        const bool good=t=="ok";
        if(good){++positive;assert(applies==1 && worn==clean);}
        else {
            ++denied;
            if(applies || live || worn!=(t=="recover"?clean:before)){
                ++failures;printf("FAIL %s %s %s applies=%d pending=%d\n",
                    who==PERSCHAR_LUCIA?"Lucia":"Jason",strippedRow?"stripped":"missing_head",t.c_str(),applies,live);
            }
        }
        assert(w.items==clean && requests==1);
    }
    printf("mirror write boundary %d valid deliveries, %d/%d refusals\n",positive,denied-failures,denied);
    return failures ? 19:0;
}
'''
with tempfile.TemporaryDirectory() as d:
    exe=Path(d)/'test'
    subprocess.run(['clang++','-std=c++20','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I',root/'source/src','-x','c++','-','-o',exe],input=code,text=True,cwd=d,check=True)
    sys.exit(subprocess.run([exe],cwd=d).returncode)

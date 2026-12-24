"""Replay the real whole-outfit queue at the instant the mock game becomes ready."""
from pathlib import Path
import subprocess
import tempfile

fixture = Path(__file__).with_name("garment.py")
ctx = {"__file__": str(fixture)}
exec(fixture.read_text().split("with TemporaryDirectory() as d:")[0], ctx)
code = ctx["code"].split("// A hover can finish")[0] + r"""
enum class Event { Ready, Cancel, Reload, Body, Character, Actor, NPC, OtherNPC, Revision };
// Enumerate every length-six sequence over two hovers, Keep, Cancel and
// Close/Reopen. Check the draft and the save view after every command.
void editor_traces() {
    const uint32_t hats[]={0xe7cf39d5,0x938996b3};
    CcView page{0,{}};
    for(auto h:hats) page.rows.push_back({A_WD_PIECE,int(wd_find(h)-wd::PIECES)});
    auto hat=[](const WearSet& w){return w.has(17)?w.kinds.at(17).at(0).h:0u;};
    g_cc.open=true; g_cc.page=P_WD-4;
    g_subj.on=true; gate=keep=g_wear_cross=false; sex=1;
    g_cc_who=g_who_played=g_subj.real_who=PERSCHAR_LUCIA;
    for(int code=0;code<15625;++code) {
        int digits=code;
        wd_copy_reset(); g_sup={}; g_wear={}; ++g_wd_gen;
        uint32_t saved=0, draft=0;
        int pending=-1;
        for(int step=0;step<6;++step,digits/=5) {
            const int op=digits%5;
            if(op<2) {
                page.sel=op;
                page.rows[op].on=hats[op]==saved;
                su_prev_tick(page); g_now+=.31; su_prev_tick(page);
                if(pending>=0 || !page.rows[op].on) {
                    draft=hats[op]; pending=op;
                }
            } else if(op==2) {
                if(pending>=0) {
                    assert(su_prev_press(page.rows[pending]));
                    saved=draft; pending=-1;
                }
            } else {
                if(op==3) su_prev_back("trace cancel");
                else { g_cc.open=false; su_prev_tick(page); g_cc.open=true; }
                draft=saved; pending=-1;
            }
            if(hat(wd_cur())!=draft || hat(su_wear_for_file())!=saved ||
               su_tryon_on()!=(pending>=0) || hat(wd_cur())!=draft) {
                fprintf(stderr,"failed editor trace %d, step %d\n",code,step);
                abort();
            }
        }
    }
    puts("PASS 15625 editor traces, 93750 draft/save comparisons");
}

void tickets() {
    wardrobe::Delivery q;
    const wardrobe::Target actor{42,10,10,3,false,false};
    for(unsigned n=0;n<1000;++n) {
        Outfit input={{11,n}};
        const auto a=q.begin(actor,n,input);
        input.front().v++;
        assert(q.expected().front().v==n);
        q.reset();
        const auto b=q.begin(actor,n);
        assert(a.sequence<b.sequence && !q.current(a,actor,n) && !q.complete(a,true));
        assert(q.current(b,actor,n) && !q.current(b,actor,n+1));
        assert(q.complete(b,true) && q.awaiting() && !q.complete(b,false));
        q.observe(n%2==0);
        assert(q.state()==(n%2==0?wardrobe::Delivery::Phase::Matched:wardrobe::Delivery::Phase::Diverged));
        const auto c=q.begin(actor,n);
        assert(q.complete(c,false) && q.state()==wardrobe::Delivery::Phase::Failed);
        q.observe(true);
        assert(!q.awaiting() && q.state()==wardrobe::Delivery::Phase::Failed);
    }
    puts("PASS 1000 repeated revisions, stale completions and readbacks");
}

int main() {
    tickets();
    editor_traces();
    const Item cap{0xe7cf39d5,WD_BASE};
    const Outfit base={{33,7},cap,{11,9},{0xafd953d3,0x06ab1945}};
    int stale=0, good=0, total=0;
    g_cc.open=g_subj.on=true;
    gate=keep=false;
    for(auto who : {PERSCHAR_LUCIA,PERSCHAR_JASON})
    for(bool cross : {false,true})
    for(int wait : {0,1,19})
    for(auto event : {Event::Ready,Event::Cancel,Event::Reload,Event::Body,Event::Character,
                      Event::Actor,Event::NPC,Event::OtherNPC,Event::Revision}) {
        ++total;
        CcDoll d;
        d.who=g_cc_who=g_who_played=g_subj.real_who=who;
        wd_copy_reset();
        g_sup={}; g_tb={}; g_pe={}; g_wear={}; g_wear_cross=cross; ++g_wd_gen;
        g_pe.on=event==Event::OtherNPC;
        g_pe.who=123;
        worn=base; requests=0;
        auto tick=[&](double dt){ g_now+=dt; wd_copy_tick(d); };
        response=Response::OK;
        tick(1.1); tick(1.1);
        assert(!requests);
        g_sup.phase=SuPrev::Phase::Preview; g_sup.owner=su_set_owner(); g_sup.pe=g_pe.on; g_sup.cross=cross;
        g_sup.saved=wd_cur(); wd_cur().kinds[19]={mask}; ++g_wd_gen;
        response=Response::Timeout;
        tick(.01);
        for(int i=0;i<wait;i++) tick(.016);
        assert(requests==1 && wd_copy_asking() && contains(queue,mask.h));
        const int before=applies;
        switch(event) {
        case Event::Ready: break;
        case Event::Cancel: su_prev_back("trace"); break;
        case Event::Reload: ++g_load_over_gen; break;
        case Event::Body: g_wear_cross=!cross; g_wear={}; break;
        case Event::Character: ++d.who; ++g_cc_who; g_wear={}; break;
        case Event::Actor: ++d.ptr; g_wear={}; break;
        case Event::NPC: g_pe.on=true; break;
        case Event::OtherNPC: ++g_pe.who; g_pe.wear={}; break;
        case Event::Revision: ++g_wd_gen; g_wear={}; break;
        }
        response=Response::OK;
        tick(.016);
        if(event==Event::Ready) {
            assert(applies==before+1 && worn==trial);
            ++good;
        } else if(applies!=before || worn!=base) {
            ++stale;
            if(stale<=6) fprintf(stderr,"stale write after event %d\n",int(event));
        }
        // Dropping a stale request must not resubmit the same preview on the next tick.
        if(event==Event::Reload) {
            tick(.01); tick(.02); tick(1.1);
            assert(!g_sup.active() && worn==base && applies==before && !wd_cur().has(19));
        }
        wd_copy_reset();
        assert(!collections);
    }
    printf("Ready-tick traces %d, valid applies %d, stale writes %d\n",total,good,stale);
    return stale!=0;
}
"""
with tempfile.TemporaryDirectory() as directory:
    exe = Path(directory) / "trace"
    subprocess.run(["clang++", "-std=c++20", "-O0", "-I", str(ctx["src"]),
                    "-x", "c++", "-", "-o", str(exe)], input=code.encode(), check=True)
    subprocess.run([str(exe)], check=True)

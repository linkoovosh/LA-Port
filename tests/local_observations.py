"""Exercise the generator and the plugin reader with synthetic records only."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

project = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(project / "tools"))
import local_observations as obs

host = r'''
#include <algorithm>
#include <cassert>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
struct Item {uint32_t h, v;};
#include "stock_states.inc"
#include "local_observations.inc"
int main(int argc, char** argv){
    assert(argc==3);
    auto a=local_obs::load("skin.dat",UN_SKIN);
    auto b=local_obs::load("states.dat",WD_STATES);
    assert(std::string(a)==argv[1] && std::string(b)==argv[2]);
    assert(UN_SKIN.size()==(std::string(a)=="loaded"?2:0));
    assert(WD_STATES.size()==(std::string(b)=="loaded"?2:0));
    if(!UN_SKIN.empty()){
        assert(UN_SKIN[0].r==140 && UN_SKIN[1].r==120);
        assert(UN_SKIN[1].variant==2 && UN_SKIN[0].item==1);
    }
    if(!WD_STATES.empty()){
        const auto* row=&WD_STATES.front();
        assert(row->caption=="Trial fit" && row->original==1 && row->state==2);
        assert(row->family==WD_STATES.back().family);
        assert(std::string(local_obs::load("states.dat",WD_STATES))=="already loaded");
        assert(row==&WD_STATES.front());
    }
}
'''
def hx(n):
    return "%08x" % n


def state(i):
    mapping = [[hx(n), hx(n)*2] for n in (1, 2)]
    return dict(item=hx(i), orig=hx(1), state=hx(2), slot=hx(3), owner="0", kind=1, sex=1,
                source="library", title="Trial fit",
                evidence=["male", hx(i), hx(2), hx(2)*2, hx(4), "test", None, None, mapping])


with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    src = project / "source/src"
    assert obs.VERSION == "0.38.1"  # Keep existing observation files readable on upgrade.
    exe = root / "reader"
    subprocess.run(["clang++", "-std=c++20", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-I", src, "-x", "c++", "-", "-o", exe], input=host, text=True, check=True)
    env = dict(os.environ, LOCALAPPDATA=temp)
    path = root / "Modmee/observations"
    config = root / "observations.json"
    doc = dict(build=obs.BUILD, skin=[[hx(1), hx(n), 1, 160-20*n, 95, 85] for n in (2, 1)],
               states=[state(6), state(5)])
    def generate(data, ok=True):
        config.write_text(json.dumps(data))
        run = subprocess.run([sys.executable, obs.__file__, config], capture_output=True, env=env)
        assert (run.returncode == 0) == ok, run.stderr

    def check(a, b):
        subprocess.run([exe, a, b], cwd=path, check=True)

    path.mkdir(parents=True)
    check("absent", "absent")
    generate(dict(build=obs.BUILD, skin=[], states=[]))
    check("empty", "empty")
    generate(doc)
    check("loaded", "loaded")
    for change in [dict(build="old"), dict(skin=doc["skin"]*2), dict(skin=[[hx(1),hx(1),0,255,1,1]])]:
        generate(dict(doc, **change), False)
    for change in [dict(kind=31), dict(sex=2), dict(owner=hx(5)*2), dict(orig=hx(2)),
                   dict(state=hx(3)), dict(item=hx(0)), dict(title="bad\nline")]:
        generate(dict(doc, states=[dict(state(5), **change)]), False)
    check("loaded", "loaded")
    for kind in ("skin", "states"):
        p = path / (kind + ".dat")
        data = p.read_bytes()
        rows = data.decode().splitlines()[1:]
        cases = [
            (b"", "invalid size"), (b"a"*(2*1024*1024+1), "invalid size"),
            (data.replace(obs.BUILD.encode(), b"old"), "wrong version or type"),
            (data.replace(obs.VERSION.encode(), b"old"), "wrong version or type"),
            (data[:-1], "damaged"), (obs.encode(kind, rows*2), "bad record"),
            (obs.encode(kind, rows+["zz"]), "bad record"),
            (obs.encode(kind, [rows[0].replace(hx(1),hx(0))]), "bad record"),
        ]
        for content, result in cases:
            p.write_bytes(content)
            check(result, "loaded") if kind=="skin" else check("loaded", result)
        p.write_bytes(data)
    items, stats = root/"items", root/"stats"
    items.write_text(f"{hx(1)} - - {hx(1)} {hx(9)*2} -\n")
    stats.write_text(f"{hx(9)*2} 64 64 2 0 4000 150 130 120\n")
    assert len(list(obs.scan(items,stats,{hx(1):2})))==1
    items.write_text(items.read_text()+items.read_text().replace(hx(9)*2,hx(8)*2))
    assert not list(obs.scan(items,stats,{hx(1):2}))
    print("PASS absent, empty, loaded, preserved files on 10 input errors, 16 isolated failures, scan ambiguity")
    base = state(5)
    rig, item, v, guid, layer, draw, _, _, table = base.pop("evidence")
    del base["state"], base["title"]
    raw = dict(originals=[base], resources={"sample":rig})
    part = dict(item=item, state=v, guid=guid, layer=layer, drawable=draw, state_guids=table)
    scan = root / "stock.json"
    def resolve(parts):
        scan.write_text(json.dumps({"sample":[{"items":parts}]}))
        return list(obs.state_rows(obs.variations(raw,[scan])))
    assert len(resolve([part,part])) == 1
    assert not resolve([dict(part,state=hx(1),guid=hx(1)*2)])
    assert not resolve([dict(part,guid=hx(3)*2)])
    assert not resolve([part,dict(part,layer=hx(8))])
    base["allowed"] = []
    assert not resolve([part])
    print("PASS observed stock state, duplicate sightings, original, orphan, conflicts and allowlist")

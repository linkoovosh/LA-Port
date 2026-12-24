"""Read a local installation with SixNG. All work and outputs stay in cwd."""
import hashlib, json, os, re, shutil, struct, subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODELS = {'female':'player_story000_00','male':'player_story000_01'}
BODIES = {'female':'lucia','male':'jason'}
BASE = {'head','eyes','teeth','body upper','body lower'}
FLAGS = (subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS) if os.name == 'nt' else 0

def read(path):
    return json.loads(Path(path).read_bytes())

def save(path, data):
    Path(path).write_text(json.dumps(data,separators=(',',':')),encoding='utf8')

def six(*args):
    if shutil.disk_usage('.').free < 8*2**30:
        raise RuntimeError('less than 8 GiB free')
    command = [os.environ['LOCAL_SIX'],'--quiet',*map(str,args)]
    with open('sixng.log','a',encoding='utf8') as log:
        print(subprocess.list2cmdline(command),file=log)
    proc = subprocess.run(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
        creationflags=FLAGS)
    if proc.returncode:
        raise OSError(proc.stderr.decode(errors='replace')[-600:] or proc.stdout[-300:])
    return proc.stdout

def catalogue(src):
    wd=(src/'wardrobe.inc').read_text(encoding='utf8')
    names=re.findall(r'"([^"]*)"',wd.split(' STR[')[1].split('};')[0])
    fits={h.lower():int(b) for h,b in re.findall(r'\{0x(\w+)u, (\d),', (src/'hairfit.inc').read_text())}
    for h,k,n,v,s in re.findall(r'\{0x(\w+)U, (\d+), (\d+), (\d+), (\d+)(?:, 0x[0-9A-F]{8}U)?\}',wd):
        h,k,s=h.lower(),int(k),int(s)
        if k>30 and k not in (31,33,39): continue
        for i,b in enumerate(MODELS,1):
            if k==31 and h in fits:
                if i!=fits[h]: continue
            elif k!=19 and s and i!=3-s: continue
            yield b,h,k,names[int(n)]+' '+names[int(v)]

def joaat(s):
    h=0
    for c in s.lower().encode():
        h=(h+c)*1025&0xffffffff
        h^=h>>6
    h=h*9&0xffffffff
    h^=h>>11
    return '%08x'%(h*32769&0xffffffff)

def slot(k):
    return ('top' if k<7 else 'full' if k<10 else 'bottom' if k<15 else 'feet' if k<17 else
        {17:'hat',18:'helmet',19:'mask',20:'glasses',21:'ears',22:'neck',23:'watch',24:'bracelet',
         25:'ring',26:'gloves',27:'bag',28:'outer',29:'full',31:'hair',33:'beard',39:'ears'}.get(k,'other'))

def mapping(src):
    shop={x['id']:x for f in ['clothing','barbershop'] for x in read(f'shops-{f}.json')['items']}
    looks={b:read(f'ped-look-{model}.json')['look'] for b,model in MODELS.items()}
    ped=read(next(Path('.').glob('ped-variations-*.json')))
    worn={}
    alternate=set()
    layers={}
    for b,l in looks.items():
        for v in ped[l['resource']]:
            for p in v['items']:
                if p.get('state')!='44e21c90' or any(a!='44e21c90' for a,_ in p.get('state_guids',[])):
                    alternate.add((b,p['item']))
                if p.get('state')=='44e21c90' and p.get('drawable'): worn[b,p['item']]=p
        for v in l['outfits']+l.get('other_variations',[]):
            for p in v['parts']:
                if 'layer' in p: layers[p['drawable']]=p
    out={}
    for b,h,k,name in catalogue(src):
        x=shop.get(h,{})
        p=worn.get((b,h),{})
        d=x.get('drawable') or p.get('drawable')
        # GUESS: use exact wardrobe layers when the same mesh was worn, never borrow an unrelated garment's mask.
        layer=p if p.get('drawable')==d and 'layer' in p else layers.get(d,{})
        style=x.get('styling') or {key:p[key] for key in ('preset','preset_colours','tex_remap','tint','hair_preset','colour') if key in p}
        out[b+':'+h]=dict(state='44e21c90',single=(b,h) not in alternate,body=b,character=BODIES[b],model=MODELS[b],item=h,kind=k,name=name.strip(),slot=slot(k),
            drawable=d,drawable_hash=joaat(d) if d else None,guid=x.get('asset_guid') or p.get('guid'),
            layer=layer.get('layer'),hides=layer.get('hides',[]),hides_sub=layer.get('hides_sub',[]),
            layer_source='item' if p and layer is p else 'mesh' if layer else 'unknown',style=style)
    from wardrobe import refine
    refine(out,shop)
    for r in out.values():
        if r['drawable']: r['drawable_hash']=joaat(r['drawable'])
        r['asset']='+'.join(r.get('grooms',[])) or r['drawable']
    if not out or not any(x['drawable'] for x in out.values()): raise ValueError('Empty catalogue')
    save('map.json',out)
    save('base.json',{b:{p['drawable']:p for p in l['outfits'][0]['parts'] if p['slot'] in BASE} for b,l in looks.items()})
    return out

def glb(path):
    with open(path,'rb') as f:
        magic,version,size,n,typ=struct.unpack('<4s4I',f.read(20))
        if magic!=b'glTF' or version!=2 or size!=path.stat().st_size or n>=128*2**20:
            raise ValueError('Invalid GLB')
        return json.loads(f.read(n))

def export(rows, folder='glb', story_index=None):
    root=Path(folder)
    root.mkdir(exist_ok=True)
    index=read(root/'index.json') if (root/'index.json').exists() else {}
    failed={}
    def batch(model,names,hair=False):
        if hair and '+'.join(names) in index: return
        name=hashlib.sha256(json.dumps([model,names,hair]).encode()).hexdigest()[:16]
        dst=root/name/'parts.glb'
        dst.parent.mkdir(exist_ok=True)
        # Exact drawable regexes, no wildcard export. Ad-hoc model prevents cross-garment culling.
        args=['outfit',model,'--parts',','.join('^'+re.escape(d)+'$' for d in names),'-o',dst,'--lod','0']
        if hair:
            args+=['--hair','--hair-slots','hair,beard','--hair-ribbons','0.45','--hair-density','0.16','--hair-points','12']
        try:
            if not dst.exists(): six(*args)
            doc=glb(dst)
            if hair:
                files=[f for f in dst.parent.glob('*.glb') if 'hair' in f.stem]
                if not files: raise ValueError('no groom')
                dst=files[0]; doc=glb(dst)
            if not doc.get('skins') and not hair: raise ValueError('no skin')
            found={m['name'].split('/')[0] for m in doc['meshes']}
            for d in names:
                if hair: index['+'.join(names)]=dst.as_posix()
                elif d in found: index[d]=dst.as_posix()
                else: failed[d]='not in GLB'
        except (RuntimeError,ValueError,AssertionError) as err:
            if len(names)>1 and model=='stockcards':
                mid=len(names)//2
                batch(model,names[:mid]); batch(model,names[mid:])
                return
            for d in names: failed[d]=str(err)
        save(root/'index.json',index)
        save(root/'failed.json',failed)
        print(name,len(index),len(failed),flush=True)
    if story_index is None and any(r['slot'] in ('hair','beard') for r in rows.values()):
        for b,parts in read('base.json').items():
            batch(MODELS[b],list(parts))
    else:
        index.update(story_index or {})
        save(root/'index.json',index)
    meshes={x.get('asset',x['drawable']):x for x in rows.values() if x['drawable'] and x.get('asset') not in index}
    for b in (*MODELS,'other'):
        names=sorted(d for d,x in meshes.items() if x['body']==b and x['slot'] not in ('hair','beard'))
        for i in range(0,len(names),24): batch('stockcards',names[i:i+24])
    for d,x in meshes.items():
        if x['slot'] in ('hair','beard'): batch(x['model'],d.split('+'),True)

"""Only imported by the contained worker after the Windows guard succeeds."""
import contextlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess as sp
import sys
import tempfile
import time
import uuid
import zipfile

import bundle
from bundle import atomic, encode, digest, filehash, image
import decals
import export
from export import FLAGS, HERE, MODELS, six, read, save
import inputs
import npc
import npc_style
from previews import options
import tints


@contextlib.contextmanager
def cwd(path):
    old=Path.cwd()
    os.chdir(path)
    try:
        yield
    finally:
        os.chdir(old)


def space(root,gb):
    if shutil.disk_usage(root).free < gb<<30:
        raise OSError(f'Need {gb} GiB free for this stage on {root.anchor}')


def snapshot():
    # Derived maps are regenerated locally. Only reuse sealed SixNG inputs.
    ignored={'map.json','base.json','npc-multi.json','npc-map.json','npc-conflicts.json','sixng.log','checkpoint'}
    return {p.as_posix():filehash(p) for p in sorted(Path('.').rglob('*'))
            if p.is_file() and p.name not in ignored and p.suffix!='.tmp'}


def checkpoint(n):
    records=snapshot()
    if not records:
        raise ValueError('No SixNG index files')
    data=encode([n,records])
    atomic(Path('checkpoint'),digest(data).encode()+data)


def metadata(root,need_npc,src,roster_id):
    n=0
    if root.exists():
        with cwd(root):
            try:
                raw=Path('checkpoint').read_bytes()
                if raw[:64].decode()!=digest(raw[64:]):
                    raise ValueError('Damaged checkpoint')
                n,files=json.loads(raw[64:])
                if files!=snapshot() or n<1 or n>10:
                    raise ValueError('Index changed')
            except (ValueError,OSError,TypeError):
                n=0
        if not n:
            print('Incomplete or damaged index. Rebuilding in a clean folder.')
            root.rename(root.with_name('unused-'+uuid.uuid4().hex))
    root.mkdir(exist_ok=True,parents=True)
    with cwd(root):
        def variations():
            ids=[]
            for model in MODELS.values():
                ids.append(read(f'parts/{model}/parts.json')['resource'].split('@')[-1])
            Path('ped-variations-story.json').write_bytes(six('ped-variations',*ids))
        steps=[
            ('Index packs and data (cold runs can take many minutes)',lambda:six('index','packs','data')),
            ('Materials',lambda:six('materials')),
            ('Wardrobe',lambda:six('pso','packs','--id','11ccb2000','--out','master')),
            ('Texture index',lambda:six('texture-users','packs')),
            ('Story parts',lambda:six('ped-parts','^player_story000_0[01]$','--out','parts')),
        ]
        for name in ('clothing','barbershop'):
            steps.append((name,lambda name=name:Path(f'shops-{name}.json').write_bytes(
                six('shops','--kind',name,'--limit','0'))))
        for model in MODELS.values():
            steps.append((model,lambda model=model:Path(f'ped-look-{model}.json').write_bytes(
                six('ped-look',model))))
        steps.append(('Player variations',variations))
        if n:
            print('Verified index checkpoint',n)
        for i,(label,fn) in enumerate(steps,1):
            if n>=i:continue
            start=time.monotonic()
            print(f'{i}/{len(steps)} {label}')
            fn()
            checkpoint(i)
            print('Completed in %.2fs'%(time.monotonic()-start))
        if need_npc:
            if not Path('npc-id').exists() or Path('npc-id').read_text()!=roster_id:
                print('Indexing local NPC variations')
                npc.resources(src)
                Path('npc-id').write_text(roster_id)
                checkpoint(len(steps))


def card_key(row):
    key=':'.join([row['body'],row['item'],row['state']])
    if not re.fullmatch(r'(female|male|other):[0-9a-f]{8}:[0-9a-f]{8}',key):
        raise ValueError('Unexpected card key')
    return key


def mapped(a,root,scope,story=None):
    # Work from sealed metadata. Only maps produced by this invocation are consumed.
    with cwd(root):
        if scope=='story':
            rows=export.mapping(a.source/'source/src')
            return rows,read('base.json')
        rows=npc.inventory(story,a.source/'source/src')
        return rows,read('npc-multi.json')


def render_cards(a,scope,rows):
    # Never mix partial output between browsers. A retry shares only the
    # already-exported meshes and textures, and stays in the supervised job.
    choices=[(browser,mode) for browser in a.browsers for mode in ('default','software')]
    preferred=getattr(a,'working_renderer',None)
    if preferred in choices:
        choices.remove(preferred)
        choices.insert(0,preferred)
    for attempt,(browser,mode) in enumerate(choices):
        dest=Path('cards' if not attempt else f'retry-{attempt}')
        label=f'{browser.name} ({mode})'
        print('Trying' if not attempt else 'Retrying locally with',label,flush=True)
        result=sp.run([str(a.node),str(HERE/'serve.mjs'),str(browser),str(a.three),
                       str(dest),'A','0',scope,mode],creationflags=FLAGS,timeout=1800,
                      stdout=sp.PIPE,stderr=sp.PIPE)
        error=dest/'error.json'
        complete=dest/'complete.json'
        if error.is_file():
            why=str(read(error).get('error') or 'Unknown renderer error').partition('\n')[0]
        elif complete.is_file():
            report=read(complete)
            if not result.returncode and not report['failed'] and report['rendered']['A']==len(rows):
                try:
                    for r in rows.values():
                        image((dest/'A'/r['body']/r['state']/(r['item']+'.png')).read_bytes(),'png')
                except (ValueError,OSError,SyntaxError) as e:
                    why=f"Invalid picture for {r['item']}: {type(e).__name__}"
                else:
                    a.working_renderer=(browser,mode)
                    return dest
            else:
                why=f"Rendered {report['rendered']['A']}/{len(rows)}. First failures: {report['failed'][:2]}"
        else:
            lines=result.stderr.decode('utf8','replace').splitlines()
            why=next((s for s in lines if re.match(r'^\w*Error[: ]',s)), 'No completion report')
        print(f'{label} exited {result.returncode}: {why[:300]}',flush=True)
    raise RuntimeError('No renderer completed the batch. Check the errors above. Keep your cache and retry.')


def render(a,scope,rows,base):
    print('Exporting',len(rows),scope,'items')
    is_npc=scope=='npc'
    save('base.json',base)
    save('npc-map.json' if is_npc else 'map.json',rows)
    if is_npc:
        Path('glb').mkdir()
        save('glb/index.json',{})
        export.export(rows,'npc-glb',{})
        npc_style.bake(rows)
    else:
        decals.decorations(rows)
        export.export(rows)
        tints.bake(rows)
    prefix='npc-' if is_npc else ''
    index=read(prefix+'glb/index.json')
    baked=read(prefix+'tints/index.json')
    for key,r in rows.items():
        if r['asset'] not in index:
            raise ValueError('Unresolved exported mesh '+key)
        style=r['style']
        tint=style.get('tint',{}).get('spec') if is_npc else style.get('tint_rows')
        needs=(tint and not style.get('preset_colours')) or (is_npc and style.get('tex_remap'))
        if needs and r['slot'] not in ('hair','beard') and key not in baked:
            raise ValueError('Missing colour override '+key)
    print('Rendering',len(rows),'cards')
    cards=render_cards(a,scope,rows)
    return cards,read(prefix+'missing-decals.json')


def valid_card(path,fmt):
    try:
        data=path.read_bytes()
        if path.with_suffix('.sha').read_text('ascii')!=digest(data):
            return False
        image(data,fmt)
        return True
    except (ValueError,OSError,KeyError,SyntaxError):
        return False


def store_card(path,data,fmt):
    image(data,'png')
    if fmt=='webp':
        from PIL import Image
        buf=io.BytesIO()
        with Image.open(io.BytesIO(data)) as im:
            im.save(buf,format='WEBP',quality=88,method=3)
        data=buf.getvalue()
        image(data,fmt)
    atomic(path,data)
    atomic(path.with_suffix('.sha'),digest(data).encode())


def fill(a,scope,rows,base,cache,paths,scratch,ready):
    base_id=digest(encode(base))
    todo={}
    for k,r in sorted(rows.items(),key=lambda x:(x[1]['asset'],x[0])):
        token=digest(encode([scope,base_id,r]))
        p=cache/token[:2]/(token+'.'+a.format)
        if valid_card(p,a.format):paths[k]=p
        else:todo[k]=(r,p)
    print(scope,'cached',len(rows)-len(todo),'of',len(rows),'to build',len(todo))
    ready()
    keys=sorted(todo,key=lambda k:not k.endswith(':44e21c90'))
    i=0
    while i<len(keys):
        space(scratch,8)
        batch={k:todo[k][0] for k in keys[i:i+(64 if not paths else 256)]}
        with tempfile.TemporaryDirectory(dir=scratch,ignore_cleanup_errors=True) as folder, cwd(folder):
            cards,misses=render(a,scope,batch,base)
            if misses:
                print(len(misses),'unresolved decal textures. Colours and logos are approximate.')
            for k,r in batch.items():
                f=cards/'A'/r['body']/r['state']/(r['item']+'.png')
                store_card(todo[k][1],f.read_bytes(),a.format)
                paths[k]=todo[k][1]
        i+=len(batch)
        ready()
        print('Checkpoint',i,'/',len(keys),'new previews')


def select(a,r):
    return (a.body=='both' and r['body']!='other' or r['body']==a.body) and (
        a.slots==['all'] or r['slot'] in a.slots)


def report(label,path,start):
    m=read(path/'manifest.json')
    print(f"{label} in {time.monotonic()-start:.3f}s: {m['count']} exact cards, "
          f"{m['files'].get('stock.msc',{}).get('count',0)} legacy, {len(m['unresolved'])} unresolved")
    print('Bundle:',path,flush=True)


def run(a,start):
    inputs.setup(a)
    print('Checking local game files',inputs.VERSION,'and renderer')
    game=inputs.game_key(a)
    tool=inputs.tool_key(a)
    identity=digest(encode([game,tool,a.format,a.body,a.slots,a.story,a.npc,a.all]))
    dest=a.out/'packs'/identity[:20]
    meta=a.out/'index'/game[:20]
    # Catalogue edits can reuse unaffected cards. Each record includes all rendering inputs.
    catalog=a.catalog
    engine=inputs.tool_key(a,include_catalog=False)
    cache=a.out/'cards'/digest(encode([game,engine,a.format]))[:20]
    def check():
        if inputs.game_key(a)!=game or inputs.tool_key(a)!=tool or filehash(a.six_zip)!=inputs.ZIP_SHA:
            raise ValueError('Inputs changed during generation. Run again.')
    with inputs.exclusive(a.out):
        inputs.safe_path(dest)
        hit=bundle.current(dest,identity)
        if hit:
            report('Verified cache hit',hit,start)
            return hit
        inputs.writable_cache(dest,meta,cache)
        space(a.out,40 if (a.all or a.npc) else 20)
        with tempfile.TemporaryDirectory(dir=a.out,prefix='job-',ignore_cleanup_errors=True) as folder:
            scratch=Path(folder)
            import hashlib
            with a.six_zip.open('rb') as archive:
                if hashlib.file_digest(archive,'sha256').hexdigest()!=inputs.ZIP_SHA:
                    raise ValueError('SixNG changed')
                archive.seek(0)
                with zipfile.ZipFile(archive) as z:z.extractall(scratch/'six')
            exe=inputs.require(scratch/'six/sixng.exe')
            os.environ.update(LOCAL_SIX=str(exe),SIXNG_GAME=str(a.game),SIXNG_WORK=str(meta/'work'),
                              RAYON_NUM_THREADS='4',TMP=folder,TEMP=folder)
            src=a.source/'source/src'
            metadata(meta,False,src,None)
            story,base=mapped(a,meta,'story')
            all_rows={}
            paths={}
            missing=set()
            threshold=1
            def ready():
                nonlocal threshold
                if not a.plugins or (a.plugins/'modmee_thumbs/stock.msc').exists():return
                count=sum(k.endswith(':44e21c90') for k in paths)
                if count<threshold:return
                from install_cards import progress
                check()
                progress(a.plugins,paths,a.format)
                threshold=max(128,count*2)
            def add(scope,items):
                chosen={}
                for row in items:
                    k=card_key(row)
                    if k in all_rows:continue
                    if not row['drawable']:
                        missing.add(k)
                        continue
                    missing.discard(k)
                    chosen[k]=row
                if chosen:
                    fill(a,scope,chosen,base,cache,paths,scratch,ready)
                    all_rows.update(chosen)
            def finish(label,where):
                print('Validating',label,len(all_rows),'cards')
                result=bundle.current(where,identity)
                if not result:
                    result=bundle.publish(where,identity,a.format,all_rows,paths,missing,check)
                report(label,result,start)
                return result
            selected=[r for r in story.values() if select(a,r)]
            first=next((s for s in a.slots if any(r['slot']==s and r['drawable'] for r in selected)),None)
            if a.slots==['all']:first='watch'
            add('story',[r for r in selected if r['slot']==first])
            if all_rows and (a.story or a.all or a.npc or any(r['slot']!=first for r in selected)):
                finish('First category',dest/'first')
            # Honour all explicitly ordered categories before the remaining inventory.
            if a.slots!=['all']:
                for slot in a.slots:
                    if slot!=first:add('story',[r for r in selected if r['slot']==slot])
            add('story',story.values() if a.story or a.all else selected)
            if a.story or a.all:
                for b in MODELS:
                    total=sum(r['body']==b and r['kind']<=30 for r in story.values())
                    done=sum(r['body']==b and r['kind']<=30 for r in all_rows.values())
                    if not total or done<.9*total:
                        raise ValueError('Low story coverage '+b)
            if a.npc or a.all:
                if all_rows:
                    finish('Story selection',dest/'story')
                with cwd(meta):checkpoint(10)
                metadata(meta,True,src,digest(encode([filehash(p) for p in catalog[2:]])))
                extra,multi=mapped(a,meta,'npc',story)
                for k in multi:
                    if k+':44e21c90' in all_rows:
                        all_rows[k+':44e21c90']['single']=False
                if not extra:raise ValueError('Empty NPC inventory')
                add('npc',[r for r in extra.values() if a.all or select(a,r)])
            with cwd(meta):checkpoint(10)
            return finish('Ready',dest)


def main():
    try:
        a=options()
        result=run(a,time.monotonic())
        if a.plugins:
            from install_cards import install
            install(result,a.plugins,a.format)
    except Exception as e:
        sys.exit(f'Generation stopped: {type(e).__name__}: {e}')

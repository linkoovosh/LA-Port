"""Optional second phase. Inventory named human wardrobe resources before any geometry export."""
import collections
import re
from pathlib import Path
from export import joaat, read, save, six

# Learn crop categories from this installation, without bundling a layer table.
CROP={}
KIND=dict(top=0,outer=28,bottom=10,full=7,feet=15,glasses=20,hat=17,neck=22,bracelet=24,
          watch=23,ring=25,ears=21,gloves=26,mask=19,other=30,hair=31,beard=33)
def resources(src):
    names=read('work/index/ped_model_names.json')['names']
    models=read('work/index/ped_models.json')['by_model']
    ids={v:format(models[k]['resource'],'x') for k,v in names.items() if k in models
         and v.startswith(('cs_','css_','a_','g_','s_','u_'))}
    save('npc-resources.json',ids)
    Path('npc-variations.json').write_bytes(six('ped-variations',*sorted(set(ids.values()))))
    # The shipped editor includes known model names absent from SixNG's name dictionary.
    roster=(src.parents[1]/'plugins/modmee_people.txt').read_text(encoding='utf8')
    by_body=body_table(src)
    more={}
    for line in roster.splitlines():
        model=line.split('=',1)[0].strip()
        if not re.fullmatch('[a-z0-9_]+',model) or model in ids or not by_body(model):continue
        record=models.get(str(int(joaat(model),16)))
        if record:more[model]=format(record['resource'],'x')
    save('more-resources.json',more)
    extra=sorted(set(more.values())-set(ids.values()))
    for i in range(0,len(extra),350):
        Path(f'npcmore{i}.json').write_bytes(six('ped-variations',*extra[i:i+350]))

def variation_sets():
    ids=read('npc-resources.json')
    more=read('more-resources.json') if Path('more-resources.json').is_file() else {}
    known=set(ids.values())
    extra=sorted(set(more.values())-known)
    ids.update(more)
    for path in ['npc-variations.json']+[f'npcmore{i}.json' for i in range(0,len(extra),350)]:
        data=read(path)
        for model,res in sorted(ids.items()):
            key='packs.rpf@'+res
            if key in data:yield model,res,data[key]

def body_table(src):
    # Mirrors cc_sex, including its unknown bucket, even when a visual rig suggests a different body.
    text=(src/'people_tags.inc').read_text(encoding='utf8')
    tags,byname=text.split('PEOPLE_SEX_BY_NAME[]')
    def parse(s):return dict(re.findall(r'\{"([^"]+)", ([12])',s))
    tags,byname=parse(tags),parse(byname)
    children=set(re.findall(r'// (\w+)',(src/'people_adult.inc').read_text(encoding='utf8').split('CHILD_MODELS[')[1]))
    def body(m):
        if m in children or m=='cs_null':return None
        ambient=re.match(r'^[ags]_([fm])_._',m)
        event=re.search(r'_([fm])_\d\d$',m)
        n=tags.get(m) or (ambient and ambient[1]) or byname.get(m) or (event and event[1])
        return {'f':'female','1':'female','m':'male','2':'male'}.get(n,'other')
    return body

def slot(d,layer):
    if not d:return CROP.get(layer)
    if re.search(r'(^|_)(genital|tapepasties|feet_|bodyupper|bodylower|head_|hand_)',d):return None
    stem=re.split(r'_[mf][a-z]\d+_',d)[0].split('_')[-1]
    if stem.startswith(('brows','lashes','bodyupper','bodylower','bodyhair','armpit','leghair',
                        'teeth','eyecap','fingernails','toenail','scextra','scupper','legacy','hand')) or stem in ('head','feet'):
        return None
    if stem.startswith('hairacc'):return 'hat'
    if stem.startswith('hair'):return 'hair'
    if stem.startswith('beard'):return 'beard'
    if stem.startswith('fullbody'):return 'full'
    if stem.startswith(('shades','specs','goggles')):return 'glasses'
    if stem.startswith(('pant','skirt','short')):return 'bottom'
    if stem.startswith(('ear','piercing')):return 'ears'
    if stem.startswith(('eye','face','scalp','mouth','skin','nail')):return None
    return CROP.get(layer,'other')

def inventory(story,src,dest=Path('.')):
    counts=collections.defaultdict(collections.Counter)
    for r in story.values():
        if r['layer'] and r['slot'] in KIND and r['slot'] not in ('hair','beard'):
            counts[r['layer']][r['slot']]+=1
    CROP.clear()
    CROP.update({layer:c.most_common(1)[0][0] for layer,c in counts.items() if sum(c.values())>=2})
    assets=read('work/index/asset_drawables_v2.json')['by_guid']
    body=body_table(src)
    rows={};conflicts={}; variants=collections.defaultdict(set)
    for m,id,variations in variation_sets():
        b=body(m)
        if not b:continue
        group='cast' if m.startswith(('cs_','css_')) else 'ambient'
        for v in variations:
            for q in v['items']:
                h=q['item'];base=b+':'+h;d=q.get('drawable')
                state=q.get('state')
                if not state:continue
                k=base+':'+state
                variants[base].add(state)
                variants[base].update(a for a,_ in q.get('state_guids',[]))
                if not int(h,16) or (not d and not q.get('guid')):continue
                evidence=q.get('state_guids',[])
                valid_guids={g for v,g in evidence if v==state}
                if valid_guids and q.get('guid') not in valid_guids:
                    conflicts[k]='ambiguous state binding'
                    continue
                candidates=assets.get(q.get('guid'),[])
                if not d and len(candidates)==1:d=candidates[0][0]
                s=slot(d,q['layer'])
                if not s:continue
                prev=rows.get(k)
                style={t:q[t] for t in ('preset','colour','tint','tex_remap','decorations','hair_preset') if t in q}
                colours=v.get('preset_colours',{}).get(d,{}).get('sub_materials',[])
                if colours:style['preset_colours']=[list(bytes.fromhex(c)) if c and len(c)==6 else None for c in colours]
                if prev and prev['drawable'] and d and (d!=prev['drawable'] or style!=prev['style']):
                    conflicts[k]='multiple appearances'
                if prev and (prev['drawable'] or not d):continue
                rows[k]=dict(single=len(valid_guids)==1,body=b,model=m,item=h,character=group,kind=KIND[s],slot=s,asset=d,drawable=d,
                    guid=q.get('guid'),drawable_hash=joaat(d) if d else None,layer=q['layer'],hides=q.get('hides',[]),
                    hides_sub=q.get('hides_sub',[]),state=q.get('state'),style=style,source='variation' if q.get('drawable')
                    else 'unique-guid' if d else 'unknown')
    new={}
    for k,r in sorted(rows.items()):
        base,state=k.rsplit(':',1)
        if k in conflicts:continue
        if base in story and story[base]['drawable'] and state==story[base]['state']:continue
        r['single']=r['single'] and variants[base]=={'44e21c90'} and base not in story
        new[k]=r
    save(dest/'npc-map.json',new)
    save(dest/'npc-conflicts.json',conflicts)
    save(dest/'npc-multi.json',sorted(k for k,v in variants.items() if v!={'44e21c90'}))
    print('NPC items',len(new),'ambiguous',len(conflicts),flush=True)
    return new

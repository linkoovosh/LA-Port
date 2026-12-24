"""Fit a user model and generate a separate, selectable Modmee character."""
from pathlib import Path
import argparse, hashlib, json, os, re, shutil, struct, sys, tempfile, traceback, zlib
if __name__=='__main__' and '--browser-job' in sys.argv and sys.version_info<(3,11):
    raise SystemExit('Import failed - Use 64-bit Python 3.12 with NumPy, SciPy and Pillow')
ROOT=Path(__file__).resolve().parent
sys.path[:0]=[str(ROOT),str(ROOT.parent)]
from gta6imp import writer as W, wctexture as T
from gta6imp.name64 import name64
from tools import wholechar, custom_rig, simplify, verify_wholechar, model_palette
from tools.local_gltf import assembled
import pool as tx
import slot_contract
import installation
from PIL import Image
import numpy as np
sha=tx.sha
def require(ok,msg):
 if not ok:raise ValueError(msg)
def atlas(src,here,b):
 im=Image.open(src)
 require(im.format=='PNG' and im.size in [(2048,2048),(4096,4096)],'Choose a square 2048 or 4096 PNG texture atlas.')
 im=im.convert('RGB')
 if im.width!=2048:im=im.resize((2048,2048),Image.Resampling.LANCZOS)
 im.save(here/'diffuse.png')
 desc=tx.Record(0x71ffc7ff,0x200243,1,0)
 size,ixs,_=tx.surface(desc)
 raw=np.zeros(size//8,'V8')
 # The live texture is BC1 sRGB. Average light, not gamma-encoded bytes.
 level=T.linear(np.asarray(im,dtype='f')/255)
 for l,ix in enumerate(ixs):
  w=2048>>l
  if l:level=level.reshape(w,2,w,2,3).mean(axis=(1,3))
  raw[ix]=tx.encode(im if l==0 else Image.fromarray(T.srgb(level)))
 batch=raw.tobytes()
 header=bytearray(4096)
 struct.pack_into('<4sIII',header,0,b'ETPF',634,5,144)
 chunks=[];page=1
 for i,k in enumerate(sorted(b['keys'])):
  struct.pack_into('<4I',header,16+16*i,desc.a,desc.b,page,0)
  struct.pack_into('<Q',header,96+8*i,k)
  name=['original','iris','shirt','jeans','combined'][b['keys'].index(k)]
  header[160+i*32:192+i*32]=hashlib.sha256((b['seed']+'-'+name).encode()).digest()
  offset=0
  for count in tx.stream_spans(desc,size):
   chunks.append((page,zlib.compress(batch[offset:offset+count*4096],6)))
   offset+=count*4096;page+=count
  assert offset==size
 # Flat colours can compress below the runtime bank minimum. Use standard
 # stored deflate blocks until large enough, keeping every pixel unchanged.
 total=4352+sum((len(x)+255)//256*256 for _,x in chunks)
 for i,(v,stream) in enumerate(chunks):
  if total>131072:break
  saved=zlib.compress(zlib.decompress(stream),0)
  chunks[i]=(v,saved)
  total+=((len(saved)+255)//256-(len(stream)+255)//256)*256
 buf=bytearray(256)+header
 struct.pack_into('<4sIQQ',buf,0,b'RDS5',len(chunks)+2,(22<<56)|page*4096,1)
 for j,(v,packed) in enumerate(chunks,1):
  pad=(-len(packed))%256
  struct.pack_into('<Q',buf,16+j*8,len(buf)//256|(8<<26)|(v<<30)|(pad<<52))
  buf+=packed+bytes(pad)
 struct.pack_into('<Q',buf,24+j*8,len(buf)//256|(page<<30)|(pad<<52))
 p=tx.Pool(buf)
 assert sorted(b['keys'])==list(p.keys)
 for i in range(5):
  r,images,_,_=p.read(i)
  assert len(images)==10 and images[0].size==(2048,2048)
 require(131072<len(buf)<16777216,'Texture falls outside supported compressed size.')
 pack=here/'pack';pack.mkdir()
 (pack/'variants.ttpf').write_bytes(buf)
 (pack/'verified.txt').write_text(f'{len(buf)} {zlib.crc32(buf)} CUSTOM MODEL ATLAS')
def neutral_surface(s):
    """Keep dynamic lighting. The donor's normal and gloss maps use unrelated UVs."""
    sh,=[m.start()-4 for m in re.finditer(b'atem',s)]
    require(W.u32(s,sh) in (0x7574b09b,0x76c45dd8),'Unsupported character shader')
    def ptr(i):
        p=W.u64(s,i)-0x50000000
        assert 0<=p<len(s)
        return p
    pt=ptr(sh+32)
    base=ptr(ptr(sh+8))
    out=bytearray(s)
    for key,original,replacement in (
        (0x6022028b,(1.5,1.5,28.,28.),(0.,0.,28.,28.)),  # cloth detail
        (0xf6712b81,(1.,),(0.,)),   # bumpiness
        (0x22f30325,(1.,),(0.,)),   # wrinkle bump scale
        (0xa98e2243,(1.,),(.15,)),  # attenuate carrier specular highlights
    ):
        fields=[W.u32(s,pt+12+8*i) for i in range(s[pt+1],s[pt+4]) if W.u32(s,pt+8+8*i)==key]
        require(len(fields)==1,'Missing or duplicate surface parameter')
        fmt=fields[0]
        require(fmt&255==3 and fmt>>22==len(original),'Unexpected surface parameter type')
        pos=base+((fmt>>8)&0x3fff)
        pattern='<%df'%len(original)
        require(struct.unpack_from(pattern,s,pos)==original,'Unexpected carrier surface value')
        struct.pack_into(pattern,out,pos,*replacement)
    return out
def kit(src,here,b):
 info=json.loads((src/'offline.json').read_text())
 require(info['sex']=='fr1' and 'whole' in info['parts'],'Choose an FR1 whole character with up to 65,535 triangles.')
 stem=info['parts']['whole']['stem']
 require(re.fullmatch('[a-zA-Z0-9_]+',stem),'Unexpected model name.')
 man=json.loads((src/'manifest.txt').read_text())
 dst=here/'kits/additem-arm3-f'
 dst.mkdir(parents=True)
 nm=b['stem']+'_whole'
 lines=['item f','label character','kit %08x %s'%(b['kit'],b['stem']),'donor 28948af1','sex 2']
 checks={}
 for suffix in ('+hi','','+lo'):
  title=stem+suffix
  data=(src/(title+'.zdd')).read_bytes()
  r=man[title];assert sha(data)==r['sha256'] and len(data)==r['bytes']
  virt=W.u32(data,8)&0x7ffffff0
  assert data[:16]==W.rsc8_header(virt,len(data)-16-virt)
  dr=W.Drawable(data[16:],virt,title)
  buf=data[16:16+virt]
  slot,_=T.diffuse_slot(buf)
  carrier=struct.pack('<Q',0x614cf4e0a1a4fa8a)
  assert buf.count(carrier)==1
  loc=buf.index(carrier)-8
  ptr=struct.pack('<Q',0x50000000+loc)
  assert buf.count(ptr)==1 and W.u32(buf,loc-16)==6
  ref=buf.index(ptr)-48
  assert W.u64(buf,ref+24)==0 and W.u32(buf,ref+56)==0
  out=bytearray(data)
  out[16:16+virt]=neutral_surface(buf)
  print("Neutral surface",suffix or "base")
  struct.pack_into('<I',out,r['joaat_at'],b['mesh'])
  struct.pack_into('<Q',out,16+slot,0x50000000+ref)
  struct.pack_into('<Q',out,16+loc+8,b['keys'][-1])
  fields={1:'5b5b10ff',4:'63165f16',12:'101010c8',13:'7e000000',15:'a71db616'}
  for gi,g in enumerate(dr.geos):
   u=dr.geometry(gi)
   for k,off,typ in u['header']['sections']:
    if k not in fields:continue
    start=16+virt+dr.bufs[g['vb']].gfx_off+off
    payload=bytes.fromhex(fields[k])*u['nv']
    assert data[start:start+len(payload)]==u['raw'][k][1]
    out[start:start+len(payload)]=payload
  name=nm+suffix
  blob=bytes(out)
  chk=W.Drawable(blob[16:],virt,name)
  assert T.diffuse_slot(blob[16:16+virt])==(slot,ref)
  assert len(blob)==len(data) and len(chk.geos)==len(dr.geos)
  for gi in range(len(dr.geos)):
   x,y=dr.geometry(gi),chk.geometry(gi)
   for k in ['pos','normal','tris','uv0','weights0']:assert np.array_equal(x[k],y[k])
  assert name64(name)==b['names'][('','+hi','+lo').index(suffix)]
  (dst/(name+'.zdd')).write_bytes(blob)
  checks[name]=dict(sha256=sha(blob),bytes=len(blob),joaat_at=r['joaat_at'])
  lines.append('file %s.zdd %d'%(name,len(blob)))
 lines+=['map c30393e5c8e08503 %s %016x'%(nm,b['names'][0]),'end','']
 (dst/'additem.txt').write_bytes(('\n'.join(lines)).encode())
 (dst/'manifest.txt').write_text(json.dumps(checks,indent=1))

def region_map(stage,profile,tags):
    if tags is None or not np.any(tags):return
    root=stage/'kits/additem-arm3-f'
    data=(root/(profile['stem']+'_whole+hi.zdd')).read_bytes()
    off=16+(W.u32(data,8)&0x7ffffff0)
    n=len(tags)
    require(0<n<=65535 and (W.u32(data,off+8)>>8)*2==128+8*n,'Unexpected edit map size')
    payload=data[off+128:off+128+8*n]
    codes=bytes(tags)
    require(len(codes)==n and max(codes)<=11 and len(payload)==8*n,'Invalid editor regions')
    h=14695981039346656037
    for x in payload+codes:h=((h^x)*1099511628211)&0xffffffffffffffff
    (root/'regions.bin').write_bytes(struct.pack('<4sIQ',b'MMR1',n,h)+codes)
    print('F5 edit map verified for',n,'vertices, regions',sorted(set(codes)-{0}))


def slots():
    return slot_contract.load()

def select(folder,index):
    require(type(index) is int and 0<=index<8,'Invalid slot')
    installation.select(folder,slots()[index])

def joint_map(items):
    result = {}
    for item in items:
        source, sep, target = item.rpartition('=')
        require(sep and source and target in wholechar.NAMES, 'Use source joint=FR1 joint, for example root=Hips')
        require(source not in result and target not in result.values(), 'Joint mapped twice')
        result[source] = target
    return result


def convert(model,rig,stage,profile,png=None,edits=None,static=False,joints=None,clothes=(),smooth_weights=False,legacy_layout=False,finished=False):
    from material_colours import apply
    from prepare_character import read,write
    require(model.suffix.lower() in ('.glb','.gltf','.vrm'),'Choose a GLB, glTF or VRM')
    require(not (edits and png),'A replacement atlas covers all material edits')
    pending=dict(edits or {})
    output=stage/'converted'
    with assembled(model) as source:
        if pending:
            doc,buf=read(source)
            available=model_palette.catalog(doc,custom_rig.scene_graph(doc)[2])
            require(pending.keys()<=available.keys(),'Unknown material')
            changes={int(k):v for k,v in pending.items() if available[k]['texture']}
            if changes:
                apply(doc,buf,changes)
                source=stage/'edited.glb'
                write(source,doc,buf)
                for key in changes:del pending[str(key)]
        # A model that fits stays as it is. Few triangles can still need too much room, because every texture seam and
        # hard edge counts twice: then it is thinned step by step until it goes in.
        caps=(None,) if finished else (None,simplify.TRIANGLES,40000,25000)
        for cap in caps:
            obj=custom_rig.prepare(source,joints,static,False,None,None,pending or None,None,clothes=clothes,reference=rig,legacy_layout=legacy_layout,finished=finished,cap=cap)
            obj.smooth_weights=smooth_weights
            try:src=wholechar.build(source,slot_contract.RIG,rig,output,prepared=obj)
            except wholechar.MeshBudgetExceeded:
                if cap==caps[-1]:raise
                shutil.rmtree(output)
            else:break
        verify_wholechar.read_one(src,source)
        kit(src,stage,profile)
        region_map(stage,profile,getattr(obj,"edit_regions",None))
        atlas(png or src/'diffuse.png',stage,profile)
        print('Verified',len(obj.faces),'triangles, three model files and five texture mip chains.')
    (stage/'asked.txt').write_text('CUSTOM MODEL ATLAS')
    (stage/'custom.txt').write_text(model.stem,encoding='utf-8')
    installation.verify_assets(stage,profile)

def local_vrm_credit(path,digest):
    """Preserve the independently acquired file's original rights metadata on the new slot."""
    require(path.suffix.lower()=='.vrm' and path.is_file() and not path.is_symlink() and
            path.stat().st_size<=256<<20,'Choose the inspected local VRM')
    data=path.read_bytes()
    require(sha(data)==digest and data[:4]==b'glTF' and data[16:20]==b'JSON','Local VRM changed')
    length=struct.unpack_from('<I',data,12)[0]
    require(0<length<=16<<20 and length+20<=len(data),'Invalid avatar metadata')
    doc=json.loads(data[20:20+length].rstrip(b'\0 '))
    ext=doc.get('extensions',{})
    meta=ext.get('VRMC_vrm',ext.get('VRM',{})).get('meta')
    require(isinstance(meta,dict) and meta,'Missing avatar credits')
    require(not any('uri' in x for k in ('buffers','images') for x in doc.get(k,[])),'Use a self-contained VRM')
    return json.dumps(dict(source='Local file / independently acquired',file=path.name,
                     sha256=digest,adaptation='Modmee FR1 fit',meta=meta),ensure_ascii=False,indent=2)

def browser_input(path,digest,job,static,finished=False):
    from tools import local_gltf
    require(job.is_dir() and not job.is_symlink(),'Invalid review folder')
    def note(name):
        p=job/name
        require(p.is_file() and not p.is_symlink() and p.stat().st_size<=65536,'Reopen the model to review its credits and resources')
        return p.read_text(encoding='utf-8').strip()
    credit,title=note('credit.txt'),note('title.txt')
    require(credit and len(credit)<=16384 and len(title)<=256,'Check the source credit')
    ext=path.suffix.lower()
    require(ext in ('.vrm','.glb','.gltf') and not path.is_symlink() and path.is_file() and
            0<path.stat().st_size<=256<<20,'Choose a GLB, VRM or glTF up to 256 MiB')
    data=path.read_bytes()
    require(sha(data)==digest,'Model changed after preview')
    side={}
    if ext=='.gltf':
        data=local_gltf.pack(path,side,digest)
        # The preview may have listed more files than the converter needs, never fewer.
        require({k+' '+v for k,v in side.items()}<=set(note('resources.txt').splitlines()),
                'A glTF buffer or image changed. Reopen the complete model folder')
    meta={}
    if ext=='.vrm':
        meta=json.loads(local_vrm_credit(path,digest))['meta']
    require(data[:4]==b'glTF' and data[16:20]==b'JSON','Invalid binary model')
    n=struct.unpack_from('<I',data,12)[0]
    require(0<n<=16<<20 and n+20<=len(data),'Invalid model metadata')
    doc=json.loads(data[20:20+n].rstrip(b'\0 '))
    extensions=doc.get('extensions',{})
    require(not ('VRMC_vrm' in extensions and 'VRM' in extensions),'Conflicting avatar conditions')
    for key in ('VRMC_vrm','VRM'):
        if key in extensions:require(isinstance(extensions[key].get('meta'),dict),'Missing avatar conditions')
    # Keep all original author and rights declarations that apply to the source.
    for key in ('VRMC_vrm','VRM'):
        m=doc.get('extensions',{}).get(key,{}).get('meta')
        if m is None:continue
        require(isinstance(m,dict),'Invalid model conditions')
        meta=m
        if key=='VRMC_vrm':
            permitted=(m.get('avatarPermission')=='everyone' and m.get('allowExcessivelyViolentUsage') is True and
                       m.get('modification') in ('allowModification','allowModificationRedistribution'))
        else:
            permitted=(m.get('allowedUserName')=='Everyone' and m.get('violentUssageName')=='Allow' and
                       m.get('licenseName') in ('CC0','CC_BY','CC_BY_SA','CC_BY_NC','CC_BY_NC_SA'))
        require(permitted,'Avatar conditions need explicit avatar, editing and violent-use rights')
    credits=dict(source=credit,title=title,file=path.name,sha256=digest,assembled=sha(data),
                 adaptation='Modmee FR1 fit',autoRig=static,meta=meta,asset=doc['asset'])
    if finished:credits.update(adaptation='Finished model, no second fit',finished=True)
    return data,credits

def import_notes(stage):
    """What the importer changed on the way in, for CREDIT.json."""
    found=sorted((stage/'converted').glob('*/credit.json'))
    if len(found)!=1:return {}
    said=json.loads(found[0].read_text(encoding='utf-8'))
    names=('left_out','brought_along','placed_joints','turned','bones_found_by','see_through','simplified')
    return {k:said[k] for k in names if said.get(k)}

def check_duplicate(folder,credit):
    for p in slots():
        i=p['i']
        old=folder/str(i)
        path=old/'CREDIT.json'
        if old.is_symlink() or path.is_symlink() or not path.is_file() or path.stat().st_size>64<<20:continue
        # Removed in F5 while the game had it loaded (models/slots.hpp): the module has moved and the folder follows
        # at the next game start. Its number stays reserved, but it is no longer an import of this model.
        if os.path.lexists(old/'remove-pending.txt'):continue
        try:info=json.loads(path.read_bytes())
        except (ValueError,RecursionError):continue
        if not isinstance(info,dict) or info.get('assembled')!=credit['assembled'] or info.get('autoRig')!=credit['autoRig']:continue
        if info.get('finished',False)!=credit.get('finished',False):continue
        installation.verify_slot(old,p)
        module=folder.parent/f'modmee_character_{i}.asi'
        require(module.is_file() and module.stat().st_size>0,f'Slot {i} needs module repair with the game closed')
        raise ValueError(f'Already imported in slot {i}. Use Imported characters after restarting')

def preflight_rig(rig):
    from gta6imp.autofit import REFERENCES
    for name,(_,digest) in REFERENCES.items():
        ref=next((d/(name+'.zdd') for d in (rig,rig/'bodysrc-fr1') if (d/(name+'.zdd')).is_file()),None)
        require(ref is not None and not ref.is_symlink() and ref.stat().st_size<=2<<20 and
                sha(ref.read_bytes()).upper()==digest,'Missing or incompatible decoded FR1 reference '+name+'.zdd')

def main():
    if not __debug__:raise ValueError('Run without -O to enable verification')
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model',nargs='?',type=Path)
    parser.add_argument('--browser-sha',help=argparse.SUPPRESS)
    parser.add_argument('--browser-job',type=Path,help=argparse.SUPPRESS)
    parser.add_argument('--rig',type=Path,help='Folder with six decoded reference files')
    parser.add_argument('--plugins',type=Path,help='Installed Modmee plugins folder')
    parser.add_argument('--check',action='store_true',help='Validate only, without installing')
    parser.add_argument('--replace-slot',type=int,choices=range(8),
                        help='With the game closed, archive the old model and reuse its existing number.')
    parser.add_argument('--refresh-slot',type=int,choices=range(8),
                        help='With the game closed, back up and upgrade one existing slot module')
    parser.add_argument('--select',type=int,choices=range(8))
    parser.add_argument('--atlas',type=Path,help='Replace the entire baked atlas with a matching PNG')
    parser.add_argument('--legacy-layout',action='store_true',help='Use the old UV layout for an atlas painted before adaptive packing')
    parser.add_argument('--static',action='store_true',help='Fit an unskinned model in a neutral pose')
    parser.add_argument('--finished',action='store_true',
                        help='The model is already skinned to the game skeleton with its bone names: keep shape and weights')
    parser.add_argument('--limbs-on-joints',action='store_true',
                        help='Experimental: place arms and legs on the joints of the game, not where 0.41.2 did')
    parser.add_argument('--set',action='append',default=[],metavar='INDEX=RRGGBB')
    parser.add_argument('--edit',type=Path,metavar='NEW.glb',help='Edit via F5, save a new GLB and import it')
    parser.add_argument('--region',action='append',default=[],metavar='INDEX:Name=MASK.png')
    parser.add_argument('--texture',action='append',default=[],metavar='INDEX=PNG')
    parser.add_argument('--smooth-weights',action='store_true',
                        help='Soften sharp changes on short connected mesh edges. Leave off to preserve authored weights.')
    parser.add_argument('--clothing',action='append',type=Path,default=[],metavar='GARMENT.glb',
                        help='Add a garment in the model bind pose. Repeat in layer order, up to eight.')
    parser.add_argument('--fit-clothing',action='append',type=Path,default=[],metavar='GARMENT.glb',
                        help='Fit an aligned static garment or retarget a rigged garment with body clearance.')
    parser.add_argument('--fit-native',action='append',default=[],metavar='VIRTUAL,GEOMETRY=FILE.zdd',
                        help='Fit one geometry from a local decoded item. Supply the virtual size in bytes.')
    parser.add_argument('--native-texture',action='append',default=[],metavar='INDEX=FILE.png',
                        help='Optional base colour for the zero-based --fit-native entry.')
    parser.add_argument('--native-anchor',action='append',default=[],metavar='INDEX=JOINT',
                        help='Pin a decoded item to a single joint, e.g. 0=Head. Keeps its native bind offset.')
    parser.add_argument('--accessory',action='append',default=[],metavar='JOINT=PIECE.glb',
                        help='Attach a static mesh by its local origin to one bone, e.g. Head or Hand_R.')
    parser.add_argument('--overlay',action='append',default=[],metavar='INDEX=ART.png',
                        help='Composite a matching RGBA PNG onto a base material. Repeat to stack.')
    parser.add_argument('--joint', action='append', default=[], metavar='SOURCE=TARGET',
                        help='Map an exact source joint name to ' + ', '.join(wholechar.NAMES))
    args=parser.parse_args()
    if args.browser_job or args.browser_sha:
        require(args.browser_job and args.browser_sha and args.model and args.rig and args.plugins and
                all(v is None or v is False or v==[] for k,v in vars(args).items()
                    if k not in ('browser_job','browser_sha','model','rig','plugins','static','finished','limbs_on_joints')),
                'The browser can only create a new slot')
    wholechar.LIMBS_ON_JOINTS=args.limbs_on_joints
    if args.finished and (args.static or args.joint or args.clothing or args.fit_clothing or args.fit_native or args.accessory or
                          args.select is not None):
        parser.error('--finished takes a model on the game skeleton: no --static, --joint or clothing layers')
    if args.replace_slot is not None and (args.check or args.edit or args.select is not None or args.refresh_slot is not None):
        parser.error('Use --replace-slot with a model and --plugins while the game is closed')
    if args.refresh_slot is not None:
        if not args.plugins or any(v for k,v in vars(args).items() if k not in ('plugins','refresh_slot')) or args.select is not None:
            parser.error('Use --refresh-slot with --plugins only')
        root=args.plugins.resolve(strict=True)
        backup=installation.refresh_slot(root/'modmee_characters',slots()[args.refresh_slot],
                                         root/'modmee_core'/'character.bin')
        print('Updated module. Backup saved at',backup) if backup else print('Module already current.')
        return
    if args.fit_clothing or args.fit_native or args.accessory or args.native_texture or args.native_anchor:
        from tools.layers import options
        args.clothing.extend(options(args.fit_clothing,args.fit_native,args.accessory,args.native_texture,args.native_anchor))
    if args.smooth_weights and args.select is not None:parser.error('Smoothing requires a model')
    if (args.clothing or args.overlay) and (args.select is not None or args.atlas):
        parser.error('Layers require a model and a generated atlas')
    if len(args.clothing)>8 or len(args.overlay)>16:parser.error('Limit of eight meshes and sixteen overlays')
    if args.joint and (args.static or args.select is not None):
        parser.error('--joint needs a rigged model')
    joints=joint_map(args.joint)
    if args.region and not args.edit:parser.error('Use --region with --edit')
    if args.edit and (args.set or args.atlas or args.check or args.select is not None):
        parser.error('--edit needs an install and its own colour selection')
    if args.texture and (args.atlas or args.select is not None or args.set):
        parser.error('Choose texture replacement without --atlas, --select or --set')
    if args.select is None and not (args.model and args.rig):parser.error('Supply MODEL and --rig')
    def prepare_source(stage,root):
        source=args.model.resolve(strict=True)
        if args.edit or args.texture or args.overlay:
            from material_colours import choices, targets, exchange, apply
            from prepare_character import read, write
            destination=args.edit or stage/'textures.glb'
            require(destination.suffix.lower()=='.glb' and not destination.exists(),'Choose a new GLB filename')
            with assembled(source) as binary:
                doc,data=read(binary)
                regions=choices(args.region, named=True)
                require(all(isinstance(k,tuple) for k in regions),'Specify INDEX:Name=MASK.png')
                rows=targets(doc,regions)
                edits=exchange(root,rows) if args.edit else {}
                if edits or args.texture:
                    apply(doc,data,edits,regions=regions,textures=choices(args.texture))
                from material_colours import dye
                for option in args.overlay:
                    (index,image),=choices([option]).items()
                    pbr=custom_rig.pick(doc['materials'],index).get('pbrMetallicRoughness',{})
                    require('baseColorTexture' in pbr,'Overlay requires an existing base colour texture')
                    dye(doc,data,pbr,[],overlay=image)
                write(destination,doc,data)
                source=destination.resolve(strict=True)
        return source
    if args.check:
        require(args.select is None,'Choose check or select')
        with tempfile.TemporaryDirectory() as tmp:
            convert(prepare_source(Path(tmp),None),args.rig,Path(tmp),slots()[0],args.atlas,model_palette.parse(args.set),args.static,joints,args.clothing,args.smooth_weights,args.legacy_layout,args.finished)
        return
    if not args.plugins:parser.error('Supply --plugins for installation or selection')
    root=args.plugins.resolve(strict=True)
    folder=root/'modmee_characters'
    if args.select is not None:
        require(not args.model,'Choose import or select')
        return select(folder,args.select)
    credit=None
    if args.browser_job:
        preflight_rig(args.rig)
        snapshot,credit=browser_input(args.model,args.browser_sha,args.browser_job,args.static,args.finished)
    template=root/'modmee_core'/'character.bin'
    require(template.is_file() and (root/'modmee.asi').is_file(),'Install the current Modmee release first')
    installation.check_catalogue(root/'modmee_people.txt')
    folder.mkdir(exist_ok=True)
    require(not folder.is_symlink() and folder.resolve().parent==root,'Invalid character folder')
    if credit:check_duplicate(folder,credit)
    profile=next((b for b in slots() if not any(os.path.lexists(path) for path in
        (folder/str(b['i']),root/f"modmee_character_{b['i']}.asi",folder/f".install-{b['i']}"))),None)
    if args.replace_slot is not None:
        profile=slots()[args.replace_slot]
        installation.verify_slot(folder/str(profile['i']),profile)
    require(profile is not None,'All eight slots are in use. Close the game and use --replace-slot N to back up and reuse one.')
    i=profile['i']
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        stage=Path(tmp)
        if credit:
            source=stage/('reviewed.vrm' if args.model.suffix.lower()=='.vrm' else 'reviewed.glb')
            source.write_bytes(snapshot)
            del snapshot
            print('BROWSER_FIT',flush=True)
        else:source=prepare_source(stage,root)
        convert(source,args.rig,stage,profile,args.atlas,model_palette.parse(args.set),args.static,joints,args.clothing,args.smooth_weights,args.legacy_layout,args.finished)
        if args.clothing or args.overlay:
            label=args.model.stem+' + '+(', '.join(getattr(g,'path',g).stem for g in args.clothing) or 'artwork')
            (stage/'custom.txt').write_text(label.replace('\n',' ')[:60],encoding='utf-8')
        ready=stage/'ready'
        ready.mkdir()
        for n in ['asked.txt','kits','pack','diffuse.png','custom.txt']:
            (stage/n).rename(ready/n)
        shutil.copyfile(root/'modmee_people.txt',ready/'modmee_people.txt')
        if credit:
            _,current=browser_input(args.model,args.browser_sha,args.browser_job,args.static,args.finished)
            require(current==credit,'Model changed while fitting')
            notes=import_notes(stage)
            if notes:credit['changes']=notes
            (ready/'CREDIT.json').write_text(json.dumps(credit,ensure_ascii=False,indent=2),encoding='utf-8')
            (ready/'CREDIT.txt').write_text(credit['source']+'\nAdapted in Modmee for the FR1 character rig. See CREDIT.json for metadata.\n',encoding='utf-8')
            label=credit['title'] or args.model.stem
            (ready/'custom.txt').write_text(' '.join(label.replace('|',' ').split())[:60],encoding='utf-8')
            check_duplicate(folder,credit)
            print('BROWSER_READY',flush=True)
        module=stage/'character.bin'
        shutil.copyfile(template,module)
        require(sha(module.read_bytes())==sha(template.read_bytes()),'Incomplete module')
        if args.replace_slot is None:
            installation.publish(ready,module,folder,profile)
        else:
            backup=installation.replace_slot(ready,folder,profile,module)
            print('Previous slot backed up at',backup)
    print('Selected slot',i,'- after a normal restart open F5 > Character > Imported characters > Play as.')

def reason(error):
    """The words of our own checks as they are. Anything Python itself stumbled over means that the file does not add up."""
    text=' '.join(str(error).split())
    if isinstance(error,OSError):return text or 'a file could not be read or written'
    last=(traceback.extract_tb(error.__traceback__) or [None])[-1]
    if last and Path(last.filename).resolve().is_relative_to(ROOT.parent) and (
            last.name in ('require','check') or re.search(r'(^|[:;]\s*)(raise|assert)\b',last.line or '')):
        # A check without its own text (#95) still needs a reason: an exception object is always truthy.
        return text or 'model or texture validation failed'
    # No slashes: the editor shows no message that could hold a path.
    detail=re.sub(r'[\\/]+',' ',type(error).__name__+' '+text)[:60].strip()
    return 'this file is damaged or not written to the standard. Open it in Blender and export it again ('+detail+')'

if __name__=='__main__':
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):stream.reconfigure(errors="backslashreplace")
    try:
        main()
    except MemoryError:
        raise SystemExit('Import failed - Memory limit reached. Reduce model or texture size') from None
    except ImportError:
        raise                    # a missing package is about the setup, not about the model
    except Exception as error:
        raise SystemExit('Import failed - '+reason(error)) from None

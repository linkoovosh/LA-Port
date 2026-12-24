"""Synthetic end-to-end character conversion through the actual hidden-worker protocol."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import _garment_fixtures as f

ROOT=Path(__file__).resolve().parents[1]

def textured(buf,v):
    # Original dummy material record matching the existing converter's input contract.
    s=bytearray(buf[:v])+bytearray(320)
    base=0x50000000+v
    struct.pack_into('<I4sQQ8xQ',s,v,0x7574b09b,b'atem',base+176,base+40,base+192)
    struct.pack_into('<Q',s,v+40,base+64)
    struct.pack_into('<Q',s,v+112,base+144)
    struct.pack_into('<I',s,v+128,6)
    struct.pack_into('<QI',s,v+152,0x614cf4e0a1a4fa8a,6)
    struct.pack_into('<Q',s,v+176,base+256)
    struct.pack_into('<xB2xB3xI',s,v+192,1,5,0xc8e8c282)
    for i,key in enumerate((0x6022028b,0xf6712b81,0x22f30325,0xa98e2243)):
        struct.pack_into('<II',s,v+208+8*i,key,3|(i*16<<8)|((1 if i else 4)<<22))
        struct.pack_into('<4f',s,v+256+16*i,*((1.,0.,0.,0.) if i else (1.5,1.5,28.,28.)))
    return bytes(s)+buf[v:],len(s)

def exercise(helper,base):
    base.mkdir()
    rig=base/'rig'
    rig.mkdir()
    pins={}
    for name,(buf,v) in {**f.body_files(2,True),**f.carrier_files()}.items():
        if name.startswith('gilet'):buf,v=textured(buf,v)
        (rig/(name+'.zdd')).write_bytes(buf)
        pins[name]=(v,hashlib.sha256(buf).hexdigest().upper())
    # A test-only interpreter with synthetic input pins. No shipping checks are disabled.
    pack=base/'pack.py'
    actual=ROOT/'tools/characters/pack.py'
    pack.write_text("import runpy,sys\nsys.path.insert(0,"+repr(str(actual.parent))+")\n"
        "from gta6imp import autofit\nassert autofit.REFERENCES.keys()=="+repr(pins)+".keys()\n"
        "autofit.REFERENCES="+repr(pins)+"\nrunpy.run_path("+repr(str(actual))+",run_name='__main__')\n")
    root=base/'dummy'
    folder=root/'modmee_characters'
    folder.mkdir(parents=True)
    (root/'modmee_core').mkdir()
    (root/'modmee_core/character.bin').write_bytes(b'inert fixture')
    (root/'modmee.asi').write_bytes(b'inert fixture')
    (root/'modmee_people.txt').write_text('fixture=1')
    (folder/'0').mkdir()
    (folder/'0/sentinel').write_text('keep')
    (folder/'.install-1').mkdir()
    (root/'modmee_character_2.asi').write_bytes(b'old module')
    env=dict(os.environ,MODMEE_MODEL_PYTHON=sys.executable,MODMEE_CHARACTER_PACK=str(pack),
             MODMEE_FR1_RIG=str(rig),OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1')
    def run(cmd,*args,expected=0):
        p=subprocess.run([helper,cmd,*args],capture_output=True,env=env,timeout=140)
        assert p.returncode==expected,(cmd,p.returncode,p.stdout[-420:],p.stderr[-240:])
        return p.stdout
    raw=f.rigged_shirt_glb(full=True)
    n=struct.unpack_from('<I',raw,12)[0]
    blob=raw[28+n:]
    def model(name,names=None,spec=False,blocked=False,bad=False,clear=False):
        path=base/name
        doc=json.loads(raw[20:20+n])
        if names:
            assert len(names)==17
            for i,s in enumerate(names):doc['nodes'][i]['name']=s
        if spec:
            mat=doc['materials'][0]
            mat['extensions']={'KHR_materials_pbrSpecularGlossiness':dict(diffuseTexture=mat.pop('pbrMetallicRoughness')['baseColorTexture'],diffuseFactor=[1,1,1,0.6])}
            mat['pbrMetallicRoughness']={'baseColorFactor':[1,1,1,1]}
            doc['extensionsRequired']=['KHR_materials_unlit','KHR_materials_pbrSpecularGlossiness']
        if path.suffix=='.vrm':
            meta=dict(name='Demo',authors=['Test Creator'],avatarPermission='everyone',allowExcessivelyViolentUsage=True,modification='prohibited' if blocked else 'allowModification')
            doc['extensions']={'VRMC_vrm':dict(meta=meta,specVersion='1.0')}
            if name=='defaults.vrm':del meta['allowExcessivelyViolentUsage']
            if name=='noedit.vrm':del meta['modification']
            if name=='author.vrm':meta['avatarPermission']='onlyAuthor'
        if name in ('nd.vrm','ncnd.vrm'):
            doc['extensions']={'VRM':dict(meta={'allowedUserName':'Everyone','violentUssageName':'Allow','licenseName':'CC_BY_ND' if name=='nd.vrm' else 'CC_BY_NC_ND'})}
        if name=='upright.glb':
            del doc['skins']
            for node in doc['nodes']:node.pop('skin',None)
            for mesh in doc['meshes']:
                for prim in mesh['primitives']:
                    for key in ('JOINTS_0','WEIGHTS_0'):prim['attributes'].pop(key)
        if bad:doc['materials'][0]['alphaMode']='BLEND'
        if clear:
            for mat in doc['materials']:mat.setdefault('pbrMetallicRoughness',{})['baseColorFactor']=[1,1,1,0]
            for mat in doc['materials']:mat['alphaMode']='BLEND'
        if path.suffix=='.gltf':
            # The colour picture lies beside the model. The normal map was never copied along, and nobody needs it.
            doc['images'][0]={'uri':'colour.png'}
            (base/'colour.png').write_bytes(f.shirt_texture())
            doc['images'].append({'uri':'normal.png'})
            doc['textures'].append({'source':len(doc['images'])-1})
            doc['materials'][0]['normalTexture']={'index':len(doc['textures'])-1}
            doc['buffers'][0]['uri']='sibling.bin'
            (base/'sibling.bin').write_bytes(blob[:doc['buffers'][0]['byteLength']])
            path.write_text(json.dumps(doc))
        else:
            js=json.dumps(doc).encode()
            js+=b' '*(-len(js)%4)
            path.write_bytes(struct.pack('<4sIIII',b'glTF',2,len(raw)-n+len(js),len(js),0x4e4f534a)+js+raw[20+n:])
        return path
    def review(path,blocked=False):
        job=base/(path.name+' job')
        job.mkdir()
        (job/'source.txt').write_text(str(path))
        p=run('inspect','--job',job,'--avatar-preview','yes','--plugins',root,expected=int(blocked))
        if blocked:
            assert b'conditions' in p
            return
        assert b'M image' in p
        note=(job/'inspect.txt').read_text()
        assert 'Character slots ' in note
        if path.name=='player.glb':assert '3/8 in use' in note
        if path.name=='last.glb':assert '8/8 in use' in note
        (job/'credit.txt').write_text('Sketchfab / Synthetic by Test Creator / CC0' if path.suffix=='.glb' else 'Separately acquired / Test Creator')
        (job/'title.txt').write_text('Synthetic '+path.stem)
        return ['--job',job,'--plugins',root,'--sha',hashlib.sha256(path.read_bytes()).hexdigest()]
    def reject(args,text):
        selected=folder/'selected.txt'
        prior=selected.read_bytes() if selected.exists() else None
        p=run('avatar',*args,expected=1)
        assert text in p,p[-280:]
        assert (selected.read_bytes() if selected.exists() else None)==prior
    def install_dummy(args,i):
        p=run('avatar',*args)
        assert b'PROGRESS 35' in p and b'PROGRESS 90' in p and b'OK avatar' in p
        assert (folder/'selected.txt').read_text().split()[0]==str(i)
        slot=folder/str(i)
        assert (slot/'custom.txt').read_text().startswith('Synthetic')
        notice=(slot/'CREDIT.txt').read_text()
        assert 'Test Creator' in notice and 'Adapted in Modmee' in notice
        pieces=list(slot.rglob('*.zdd'))
        assert len(pieces)==3
        for piece in pieces:
            f.check_far_boxes(piece.read_bytes())
            f.check_groups(piece.read_bytes())
        assert (slot/'pack/verified.txt').exists()
        assert (root/f'modmee_character_{i}.asi').read_bytes()==b'inert fixture'
        credit=json.loads((slot/'CREDIT.json').read_bytes())
        assert credit['sha256']==args[args.index('--sha')+1]
        return credit
    unreal='pelvis spine_01 spine_03 neck_01 head upperarm_l lowerarm_l hand_l upperarm_r lowerarm_r hand_r thigh_l calf_l foot_l thigh_r calf_r foot_r'.split()
    vroid=['J_Bip_C_'+s for s in 'Hips Spine Chest Neck Head'.split()]
    vroid+=['J_Bip_'+side+'_'+part for limb in ('UpperArm LowerArm Hand','UpperLeg LowerLeg Foot') for side in 'LR' for part in limb.split()]
    args=review(model('player.glb',unreal,True))
    env['MODMEE_CHARACTER_PACK']=str(actual)
    reject(args,b'FR1 reference')
    env['MODMEE_CHARACTER_PACK']=str(pack)
    reject([*args,'--rig-mode','static'],b'already has a skeleton')
    reject([*args,'--rig-mode','finished'],b'not a finished model')
    assert 'Sketchfab' in install_dummy(args,3)['source']
    prior={p:hashlib.sha256(p.read_bytes()).digest() for p in (folder/'3').rglob('*') if p.is_file()}
    reject(args,b'Already imported in slot 3')
    print('PASS real GLB converter, Unreal names, diffuse extension, flat atlas, 3 meshes, five mip chains, duplicate and wrong rig')
    review(model('blocked.vrm',blocked=True),True)
    review(model('nd.vrm'),True)
    review(model('ncnd.vrm'),True)
    for name in ('defaults.vrm','noedit.vrm','author.vrm'):review(model(name),True)
    assert install_dummy(review(model('local.vrm',vroid)),4)['meta']['authors']==['Test Creator']
    # Names say nothing here: the shape of the skeleton does.
    args=review(model('side.gltf',['unknown']*17))
    colour=base/'colour.png'
    original=colour.read_bytes()
    colour.write_bytes(original+b'x')
    reject(args,b'changed')
    colour.write_bytes(original)
    side=base/'sibling.bin'
    orig=side.read_bytes()
    side.write_bytes(orig[:-1]+bytes([orig[-1]^1]))
    reject(args,b'changed')
    side.write_bytes(orig)
    assert install_dummy(args,5)['changes']['bones_found_by']=='shape'
    reject(review(model('blend.glb',bad=True,clear=True)),b'every part is see-through')
    static=review(model('upright.glb'))
    reject(static,b'no skeleton found')
    assert install_dummy([*static,'--rig-mode','static'],6)['autoRig']
    print('PASS automatic rig of full unskinned neutral figure and missing skeleton diagnostic')
    # Already on the game's skeleton with its bone names: --rig-mode finished keeps the bones and the shape.
    from _finished_fixture import model as finished_body
    finished_body(base/'finished.glb')
    args=review(base/'finished.glb')
    credit=install_dummy([*args,'--rig-mode','finished'],7)
    assert credit['finished'] is True and 'no second fit' in credit['adaptation']
    reject([*args,'--rig-mode','finished'],b'Already imported in slot 7')
    print('PASS a finished character through the helper, and its duplicate')
    reject(review(model('last.glb')),b'eight slots')
    assert (folder/'0/sentinel').read_text()=='keep' and (folder/'.install-1').is_dir()
    assert (root/'modmee_character_2.asi').read_bytes()==b'old module'
    assert all(hashlib.sha256(p.read_bytes()).digest()==val for p,val in prior.items())
    print('PASS VRM and glTF full conversion, VRoid names, attribution, sidecar mutation, licence, material, bad skeleton and occupied-slot safety')

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        exercise(Path(sys.argv[1]).resolve(),Path(tmp)/'end to end')


"""Import a local, self-contained humanoid GLB into the whole-character converter.
No external resources or scripts. Resolve the rig in bind space, preserving weights.
"""
import io, json, re, struct
import numpy as np
from PIL import Image
from tools import glbread

def require(ok, message):
    if not ok: raise ValueError(message)

def pick(seq,idx):
    require(type(idx) is int and 0<=idx<len(seq),'invalid index')
    return seq[idx]

def scene_graph(j):
    # Validate the hierarchy once, including detached trees. Only the chosen
    # scene supplies geometry and skin bindings to the converter.
    nodes=j['nodes']
    parent={}
    for idx,node in enumerate(nodes):
        for child in node.get('children',[]):
            pick(nodes,child)
            require(child not in parent,'multiple parents')
            parent[child]=idx
    complete=set()
    for idx in parent:
        seen=set()
        while idx in parent and idx not in complete:
            require(idx not in seen,'invalid scene root or cycle in skeleton')
            seen.add(idx)
            idx=parent[idx]
        complete.update(seen)
    if 'scenes' in j:
        roots=pick(j['scenes'],j.get('scene',0)).get('nodes',[])
    else:
        require('scene' not in j,'invalid scene index')
        roots=[i for i in range(len(nodes)) if i not in parent]
    require(roots and all(type(i) is int and i not in parent for i in roots),'invalid scene root')
    pending=[(root,0) for root in roots]
    active=set()
    while pending:
        idx,depth=pending.pop()
        node=pick(nodes,idx)
        require(idx not in active and depth<128,'duplicate root or excessively deep scene')
        active.add(idx)
        pending.extend((child,depth+1) for child in node.get('children',[]))
    return roots,parent,active


def read_glb(path,static=False,scene=None):
    from tools import intake
    require(path.is_file() and 32<=path.stat().st_size<=intake.FILE_LIMIT,'invalid GLB size')
    j,b=intake.split(path.read_bytes())
    require(j['asset']['version']=='2.0','use glTF 2.0')
    intake.extensions(j)
    # Bake base colour only. Preserve a supplied metallic-roughness fallback.
    intake.gloss(j)
    require(len(j.get('nodes',[]))<=8192 and len(j.get('skins',[]))<=64,'expected one armature with up to 64 skins')
    if callable(scene):scene=scene(j)
    if scene is not None:j['scene']=scene
    if j.get('skins'):
        _,_,active=scene_graph(j)
        skinned={i for i,n in enumerate(j['nodes']) if 'mesh' in n and 'skin' in n}
        has_skin=bool(active & skinned) or not skinned
    else:has_skin=False
    if static is None:static=not has_skin
    if not static:require(has_skin,'no skeleton found. Enable auto-rig only for an upright A or T pose')
    else:require(not has_skin,'this model already has a skeleton. Disable auto-rig')
    require(len(j['buffers'])==1 and 'uri' not in j['buffers'][0],'use embedded resources')
    j,b=intake.tidy(j,b)
    return j,b

def read_rows(j,b,stream,count,columns,dtype,*,sparse=False):
    require(isinstance(stream,dict),'expected a buffer stream')
    v=pick(j['bufferViews'],stream.get('bufferView'))
    if sparse:
        require('byteStride' not in v and 'target' not in v,'sparse streams must be tightly packed')
    off=v.get('byteOffset',0)
    length=v.get('byteLength')
    start=stream.get('byteOffset',0)
    size=dtype.itemsize*columns
    stride=v.get('byteStride',size)
    require(all(type(k) is int for k in (off,length,start,stride)) and
            0<=off<off+length<=len(b) and size<=stride<=252 and stride%dtype.itemsize==0 and
            0<=start and start+(count-1)*stride+size<=length,'accessor exceeds view')
    if sparse:
        require(start%dtype.itemsize==0 and (off+start)%dtype.itemsize==0,'misaligned sparse data')
    rows=np.ndarray((count,columns),dtype=dtype,buffer=b,offset=off+start,strides=(stride,dtype.itemsize))
    require(np.isfinite(rows).all(),'non-finite accessor')
    return rows


# Read from one model; what the game takes is made from them. The import runs beside the game and may use 2 GB.
TRIANGLES=500_000
LIMIT=3*TRIANGLES   # points


def unpack(j,b,idx,shape,limit=LIMIT):
    a=pick(j['accessors'],idx)
    require(isinstance(a,dict) and a.get('type')==shape,'unsupported accessor shape')
    component=a.get('componentType')
    require(type(component) is int and component in glbread.CT,'invalid component type')
    vals=glbread.NC[shape]
    dt=np.dtype(glbread.CT[component])
    n=a.get('count')
    require(type(n) is int and 0<n<=limit,'accessor exceeds view')
    if 'bufferView' in a:
        value=read_rows(j,b,a,n,vals,dt).copy()
    else:
        require('sparse' in a and 'byteOffset' not in a,'missing accessor storage')
        value=np.zeros((n,vals),dtype=dt)
    if 'sparse' in a:
        sparse=a['sparse']
        require(isinstance(sparse,dict),'invalid sparse accessor')
        count=sparse.get('count')
        require(type(count) is int and 0<count<=n,'invalid sparse count')
        indices=sparse.get('indices')
        require(isinstance(indices,dict),'missing sparse indices')
        kind=indices.get('componentType')
        require(type(kind) is int and kind in (5121,5123,5125),'invalid sparse index type')
        keys=read_rows(j,b,indices,count,1,np.dtype(glbread.CT[kind]),sparse=True).ravel()
        require(keys[-1]<n and np.all(keys[1:]>keys[:-1]),'unordered or out-of-range sparse indices')
        # Sparse rows replace base values before normalization. They are
        # added to the mesh only later, when applying a morph weight.
        value[keys]=read_rows(j,b,sparse.get('values'),count,vals,dt,sparse=True)
    if a.get('normalized') and dt.kind in 'ui':
        value=value.astype(np.float32)/np.iinfo(dt).max
    return value

def key(s):
    return re.sub('[^a-z0-9]','',s.split(':')[-1].lower()).removeprefix('mixamorig')

def bind_matrices(j,b,skin):
    require('inverseBindMatrices' in skin,'skeleton has no inverse bind matrices')
    require(pick(j['accessors'],skin['inverseBindMatrices'])['componentType']==5126,'expected float bind matrices')
    mats=unpack(j,b,skin['inverseBindMatrices'],'MAT4').reshape(-1,4,4).transpose(0,2,1).astype(float)
    require(len(mats)==len(skin['joints']) and np.allclose(mats[:,3,:],[0,0,0,1]),'invalid bind matrices')
    return mats


def aliases_for(names,raw):
    aliases={key(k):i for i,k in enumerate(names)}
    for side,letter in [('left','L'),('right','R')]:
        for native,src in [('UpperArm','arm'),('LowerArm','forearm'),('Hand','hand'),
                           ('UpperLeg','upleg'),('LowerLeg','leg'),('Foot','foot')]:
            k=names.index(native+'_'+letter)
            aliases[side+src]=aliases[side+native.lower()]=aliases[native.lower()+side]=k
            aliases['jbip'+letter.lower()+native.lower()]=k
            unreal={'UpperLeg':'thigh','LowerLeg':'calf'}.get(native,native.lower())
            aliases[unreal+letter.lower()]=k
    aliases.update(pelvis=0,spine0=1,spine01=1,spine03=2,upperchest=2,neck1=3,neck01=3,spine2=2)
    for i,mid in enumerate(('hips','spine','chest','neck','head')):aliases['jbipc'+mid]=i
    # On the complete five-segment Unreal chain use the highest spine as the
    # chest pivot. Intermediate weights still land on the two target groups.
    long_spine=all(('spine0'+str(i)) in {key(s) for s in raw} for i in range(1,6))
    if long_spine:aliases.update(spine04=2,spine05=2)
    if any(key(s)=='spine03' for s in raw):
        aliases['spine02']=1 # intermediate weights follow lower spine, not a second anchor
    else:aliases['spine02']=2
    if not any(key(s) in ('chest','upperchest','spine2') for s in raw): aliases['spine1']=2
    return aliases,long_spine


def declared(j,nodes,raw,names,manual,aliases):
    """What the file itself says about its joints: the humanoid table of a VRM, and the player's own choice."""
    # VRM 0.x stores a list. VRM 1.0 stores a dictionary. A source joint name
    # can be in any language because the humanoid table is keyed by node id.
    ext=j.get('extensions',{})
    human=ext.get('VRMC_vrm',{}).get('humanoid',{}).get('humanBones',{})
    legacy=ext.get('VRM',{}).get('humanoid',{}).get('humanBones',[])
    if legacy and not human:
        human={row['bone']:row for row in legacy}
        require(len(human)==len(legacy),'duplicate humanoid joint')
    specified={}
    for label,item in human.items():
        k=key(label)
        if k=='upperchest' and 'chest' in human:continue
        if k not in aliases:continue
        node=item['node']
        require(type(node) is int and node in nodes,'humanoid joint not in skeleton')
        require(nodes.index(node) not in specified,'multiple humanoid joints on one node')
        specified[nodes.index(node)]=aliases[k]
    for k,v in manual.items():
        require(raw.count(k)==1 and k and v in names,'invalid or ambiguous joint override')
        specified[raw.index(k)]=names.index(v)
    return specified


def known(nodes,raw,names,manual,parent,aliases,long_spine,specified):
    """Skeletons whose names we know by heart: one joint for each of the 17, the others follow what they hang on."""
    groups=[aliases.get(key(k)) for k in raw]
    for k,group in specified.items():groups[k]=group
    anchors=[]
    for i,name in enumerate(names):
        candidates=[u for u,g in enumerate(groups) if g==i]
        overrides=[u for u in candidates if u in specified]
        exact=[u for u in candidates if key(raw[u])==key(name)]
        manual_match=[u for u in candidates if raw[u] in manual]
        lower=[u for u in candidates if i==1 and key(raw[u])=='spine01']
        upper=[u for u in candidates if i==2 and long_spine and key(raw[u])=='spine05']
        best=manual_match or overrides or exact or lower or upper or candidates
        require(len(best)==1,'missing or ambiguous joint '+name)
        anchors.append(best[0])
    for k,node in enumerate(nodes):
        if groups[k] is not None:continue
        seen=set()
        while node in parent:
            require(node not in seen,'cycle in skeleton')
            seen.add(node);node=parent[node]
            if node in nodes and groups[nodes.index(node)] is not None:
                groups[k]=groups[nodes.index(node)];break
    return groups,anchors


def skin_load(j,b,graph,skin,count):
    """How much skin hangs on each joint, where that skin is and which joint holds it."""
    from tools import parts
    load=np.zeros(count)
    points,owner=[],[]
    for i in sorted(graph[2]):
        node=j['nodes'][i]
        if 'mesh' not in node or node.get('skin')!=skin:continue
        for m in pick(j['meshes'],node['mesh'])['primitives']:
            a=m['attributes']
            if 'JOINTS_0' not in a or 'WEIGHTS_0' not in a:continue
            pos=unpack(j,b,a['POSITION'],'VEC3').astype(float)
            idx,wt=parts.influences(j,b,a,len(pos))
            require(idx.max()<count,'invalid skin weights')
            np.add.at(load,idx,wt)
            points.append(pos)
            owner.append(idx[np.arange(len(idx)),wt.argmax(1)])
    points=np.vstack(points) if points else np.zeros((0,3))
    owner=np.concatenate(owner).astype(int) if owner else np.zeros(0,int)
    step=max(1,len(points)//40000)
    return load,points[::step],owner[::step]


def rig(j,b,names,manual,graph):
    # Extra skins may reference subsets of the same complete armature, in
    # their own vertex space and joint order. Compare every shared bind.
    _,parent,active=graph
    used={node['skin'] for i,node in enumerate(j['nodes']) if i in active and 'mesh' in node and 'skin' in node}
    require(used,'unskinned mesh: bind all objects to one armature')
    first=None
    # The largest armature is the body. Hair or clothes may have one of their own.
    for main in sorted(sorted(used),key=lambda k:-len(pick(j['skins'],k)['joints'])):
        try:return armature(j,b,names,manual,graph,used,main)
        except ValueError as error:first=first or error
    raise first


def armature(j,b,names,manual,graph,used,main):
    from tools import bones,parts
    _,parent,active=graph
    skin=j['skins'][main]
    nodes=skin['joints']
    require(len(nodes)<=1024 and len(set(nodes))==len(nodes) and
            all(type(n) is int and 0<=n<len(j['nodes']) for n in nodes),'invalid skeleton')
    raw=[str(pick(j['nodes'],k).get('name') or '') for k in nodes]
    aliases,long_spine=aliases_for(names,raw)
    mats=bind_matrices(j,b,skin)
    specified=declared(j,nodes,raw,names,manual,aliases)
    missing=[]
    note=''
    order={n:i for i,n in enumerate(nodes)}
    def above(node):
        seen=0
        while node in parent:
            node=parent[node];seen+=1
            require(seen<1024,'cycle in skeleton')
            if node in order:return order[node]
        return -1
    try:
        groups,anchors=known(nodes,raw,names,manual,parent,aliases,long_spine,specified)
        pivots=np.linalg.inv(mats[anchors])[:,:3,3]
        require(np.isfinite(pivots).all(),'invalid bind positions')
    except ValueError as reason:
        # A joint nothing hangs on may carry any matrix. Only its place counts here.
        flat=abs(np.linalg.det(mats[:,:3,:3]))<1e-18
        safe=np.where(flat[:,None,None],np.eye(4),mats)
        place=np.linalg.inv(safe)[:,:3,3]
        load,points,owner=skin_load(j,b,graph,main,len(nodes))
        line=[above(n) for n in nodes]
        # Joints without skin far away from it (controls, floor targets) say nothing about the body.
        hit=bones.find(raw,line,place,load,points,{names[g]:k for k,g in specified.items()},owner)
        if hit is None:raise reason
        _,groups,pivots,missing,note=hit
    # A joint that hangs on nothing we know follows the nearest part of the body.
    lost=[k for k,g in enumerate(groups) if g is None]
    if lost:
        safe=np.where((abs(np.linalg.det(mats[:,:3,:3]))<1e-18)[:,None,None],np.eye(4),mats)
        place=np.linalg.inv(safe)[:,:3,3]
        for k in lost:groups[k]=bones.nearest(pivots,place[k])
    mapping=np.array(groups)
    tables={main:(mapping,None)}
    for i in sorted(used-{main}):
        extra=pick(j['skins'],i)
        ids=extra['joints']
        if not (0<len(ids)<=len(nodes) and len(set(ids))==len(ids) and set(ids)<=set(nodes)):
            continue # an armature of its own: its meshes are brought over through the scene
        idx=np.array([order[t] for t in ids])
        changes=np.linalg.inv(mats[idx])@bind_matrices(j,b,extra)
        transform=changes[0]
        if np.allclose(changes,transform,atol=2e-5) and np.linalg.det(transform[:3,:3])>0:
            tables[i]=(mapping[idx],transform)
    body=parts.Body(j,b,graph,main,nodes,mats,mapping)
    body.missing=missing
    body.note=note
    return tables,pivots,body


def apply_morphs(j,b,pos,targets,defaults):
    if not defaults:return pos
    require(len(targets)==len(defaults)<=256,'invalid number of morph weights')
    require(sum(bool(w) for w in defaults)<=24,'bake dense expression stacks before importing')
    for target,weight in zip(targets,defaults):
        require(type(weight) in (int,float) and abs(weight)<=8,'invalid morph weight')
        if weight==0 or 'POSITION' not in target:continue
        accessor=pick(j['accessors'],target['POSITION'])
        require(accessor.get('count')==len(pos),'morph vertex count mismatch')
        delta=unpack(j,b,target['POSITION'],'VEC3')
        require(delta.shape==pos.shape,'morph vertex count mismatch')
        pos+=weight*delta
    return pos

def diffuse_uv(j,b,attributes,texture,count):
    # glTF KHR_texture_transform, section "Overview". The override selects
    # the original coordinates when a baked fallback is present on the mesh.
    extra=texture.get('extensions',{})
    require(isinstance(extra,dict) and set(extra)<={'KHR_texture_transform'},'unsupported texture extension')
    tr=extra.get('KHR_texture_transform',{})
    require(isinstance(tr,dict),'invalid texture transform')
    index=tr.get('texCoord',texture.get('texCoord',0))
    require(type(index) is int and 0<=index<=255,'invalid texture coordinate index')
    # A mesh without a layout shows the corner of its picture, as viewers draw it.
    key=next((k for k in ('TEXCOORD_'+str(index),'TEXCOORD_0') if k in attributes),None)
    uv=unpack(j,b,attributes[key],'VEC2') if key else np.zeros((count,2))
    require(len(uv)==count and np.max(abs(uv))<10000,'invalid UVs')
    if tr:
        uv=uv.astype(float)
        def pair(name,default):
            xy=tr.get(name,default)
            require(isinstance(xy,list) and len(xy)==2 and
                    all(type(x) in (int,float) and abs(x)<10000 for x in xy),'invalid texture '+name)
            return np.asarray(xy,dtype=float)
        angle=tr.get('rotation',0.)
        require(type(angle) in (int,float) and abs(angle)<1e6,'invalid texture rotation')
        cs,sn=np.cos(angle),np.sin(angle)
        # counter-clockwise, as in the example of the extension and as Blender and three.js do it
        uv=(uv*pair('scale',[1,1]))@np.array([[cs,-sn],[sn,cs]])+pair('offset',[0,0])
        require(np.max(abs(uv))<10000,'UVs out of bounds after texture transform')
    return uv


def outline(j,b,mat,limit):
    """How much of a see-through material shows: None for all of it, else a field that is positive where it does."""
    from tools import cutout
    mode=mat.get('alphaMode','OPAQUE')
    pbr=mat['pbrMetallicRoughness']
    factor=float(pbr.get('baseColorFactor',[1]*4)[3])
    if mode=='OPAQUE':return None,(10497,10497)
    # BLEND shows what is at least half there. A game surface is there or it is not.
    level=float(mat.get('alphaCutoff',.5)) if mode=='MASK' else .5
    require(np.isfinite(level),'invalid alpha cutoff')
    level=min(max(level,1/255),1.)
    tex=pbr.get('baseColorTexture')
    if not tex:return cutout.alpha_map(None,factor,level),(10497,10497)
    texture=pick(j['textures'],tex['index'])
    image=pick(j['images'],texture['source'])
    view=pick(j['bufferViews'],image['bufferView'])
    start=view.get('byteOffset',0)
    sampler=pick(j['samplers'],texture['sampler']) if 'sampler' in texture else {}
    with Image.open(io.BytesIO(b[start:start+view['byteLength']]),formats=['PNG','JPEG']) as im:
        require(im.width*im.height<=limit,'texture pixel budget exceeded')
        field=cutout.alpha_map(im,factor,level)
    return field,(sampler.get('wrapS',10497),sampler.get('wrapT',10497))


def adapt(path, names, overrides=None,static=False,large=False,scene=None,shapes=None,palette=None,editor=None,garment=False,normals=None,finished=False,cap=None):
    from tools import vertex_colour,cutout,parts,simplify
    j,b=read_glb(path,static,scene)
    graph=scene_graph(j)
    body=None
    if garment and static is None:
        static=not any('skin' in j['nodes'][i] and 'mesh' in j['nodes'][i] for i in graph[2])
        if static:overrides=None
    if static:
        from tools import auto_rig
        require(not overrides,'joint overrides require an existing skeleton')
        tables=auto_rig.node_transforms(j,graph)
    elif finished:
        # Skinned to the game's own skeleton already: every bone keeps its name and its weights.
        from tools import finished as native
        require(not overrides,'a finished model needs no joint overrides')
        tables,joints=native.tables(j,b,graph)
        names=joints.names
    else:tables,joints,body=rig(j,b,names,overrides or {},graph)
    from tools import model_shapes,model_palette
    if palette is not None or editor is not None:
        available=model_palette.catalog(j,graph[2])
        if editor is not None:shapes,palette=editor(model_shapes.catalog(j,graph[2]),available)
    changes={}
    adjusted=model_shapes.apply(j,graph[2],shapes)
    if adjusted:changes['shapes']=adjusted
    prim=[]
    for node_id,node in enumerate(j['nodes']):
        if node_id not in graph[2] or 'mesh' not in node:continue
        key=node_id if static else node.get('skin')
        loose=None
        if key not in tables:
            require(body is not None,'unskinned mesh: bind all objects to one armature')
            loose=node_id
        mesh=pick(j['meshes'],node['mesh'])
        defaults=node.get('weights',mesh.get('weights',[]))
        require(len(prim)+len(mesh['primitives'])<=1024,'too many primitives')
        prim.extend((m,key,defaults,loose) for m in mesh['primitives'] if m.get('mode',4)==4 or not body)
    require(0<len(prim)<=1024,'invalid primitive count')
    material=list(j.get('materials',[]))
    j['materials']=material
    fallback=len(material)
    material.append({'name':'Default','pbrMetallicRoughness':{}})
    if palette is not None:
        colours=model_palette.apply(material,available,palette)
        if colours:changes['material_colours']=colours
    # Meshes that are not on the main skeleton come over through the scene, one object at a time.
    guests={}
    for node_id in sorted({p[3] for p in prim if p[3] is not None}):
        rows=[p for p in prim if p[3]==node_id]
        meshes=[]
        for m,_,defaults,_ in rows:
            pos=unpack(j,b,m['attributes']['POSITION'],'VEC3',LIMIT).astype(float)
            meshes.append((apply_morphs(j,b,pos,m.get('targets',[]),defaults),m['attributes']))
        title=str(j['nodes'][node_id].get('name') or j['meshes'][j['nodes'][node_id]['mesh']].get('name') or node_id)[:80]
        got=body.bring(node_id,meshes,title)
        for m,value in zip((r[0] for r in rows),got or [None]*len(rows)):guests[id(m),node_id]=value
    attrs=[]
    paint=[]
    sizes=triangles=trimmed=0
    fields={}
    hidden=[]
    for m,skin,defaults,loose in prim:
        if loose is not None and guests[id(m),loose] is None:continue
        require(m.get('mode',4)==4,'triangulate first')
        remap,matrix=tables[skin] if loose is None else (body.groups,None)
        a=m['attributes']
        if loose is None:
            pos=unpack(j,b,a['POSITION'],'VEC3',LIMIT).astype(float)
            pos=apply_morphs(j,b,pos,m.get('targets',[]),defaults)
            if matrix is not None:pos=pos@matrix[:3,:3].T+matrix[:3,3]
        else:pos=guests[id(m),loose][0]
        require(np.max(abs(pos))<=1e7,'invalid coordinates')
        num=len(pos);sizes+=num
        require(sizes<=LIMIT,'vertex budget exceeded')
        indices=unpack(j,b,m['indices'],'SCALAR',LIMIT).reshape(-1) if 'indices' in m else np.arange(num)
        require(indices.dtype.kind in 'ui' and len(indices)%3==0 and indices.min()>=0 and indices.max()<num,'invalid triangle indices')
        triangles+=len(indices)//3
        require(triangles<=TRIANGLES,'too many triangles, reduce to %d or fewer'%TRIANGLES)
        mt=m.get('material',fallback);mat=pick(material,mt)
        mat.setdefault('name','Material_'+str(mt))
        pbr=mat.setdefault('pbrMetallicRoughness',{})
        tex=pbr.get('baseColorTexture',{})
        if tex:
            texture=pick(j['textures'],tex['index'])
            pick(j['images'],texture['source'])
            if 'sampler' in texture:pick(j['samplers'],texture['sampler'])
        col=np.array(pbr.get('baseColorFactor',[1]*4),float)
        require(col.shape==(4,) and np.all((col>=0)&(col<=1)),'invalid material factor')
        uv=diffuse_uv(j,b,a,tex,num)
        # Validate the complete streams and count their storage against
        # the input budget. Fit and shade only vertices reached by indices.
        colors=vertex_colour.read(j,b,a,num)
        used,local=np.unique(indices,return_inverse=True)
        local=local.reshape(-1,3)
        n=None
        if normals is not None:
            n=np.zeros((len(used),3))
            if 'NORMAL' in a and loose is None:
                authored=unpack(j,b,a['NORMAL'],'VEC3',LIMIT)
                require(len(authored)==num,'invalid normal count')
                n=authored[used].astype(float)
                if matrix is not None:n=n@np.linalg.inv(matrix[:3,:3])
            elif 'NORMAL' in a:n=facing(pos[used],local)
        colors=None if colors is None else colors[used]
        pos,uv=pos[used],uv[used]
        w=None
        if static:
            require(not any(k.startswith(('JOINTS_','WEIGHTS_')) for k in a),'remove residual skinning data first')
        else:
            idx,wt=parts.influences(j,b,a,num) if loose is None else guests[id(m),loose][1:]
            require(idx.max()<len(remap),'invalid skin weights')
            idx,wt=idx[used],wt[used]
            g=np.asarray(remap)[idx]
            require(not np.any((g<0)&(wt>0)),'unmapped weighted joint')
            w=np.zeros((len(used),len(names)))
            np.add.at(w,(np.arange(len(used))[:,None],np.maximum(g,0)),wt)
            totals=w.sum(1,keepdims=True)
            require(np.all(totals<2),'missing or invalid weights')
            bare=totals[:,0]<=1e-6
            if bare.any():
                # Points no bone holds go with the nearest one that is held.
                require(not bare.all(),'missing or invalid weights')
                from scipy.spatial import cKDTree
                _,near=cKDTree(pos[~bare]).query(pos[bare])
                w[bare]=w[~bare][near]
                totals=w.sum(1,keepdims=True)
            w=w/totals
        if mt not in fields:fields[mt]=outline(j,b,mat,1<<28)
        field,wrap=fields[mt]
        if field is not None:
            before=len(local)
            if field.shape==(1,1) and field[0,0]<0:local=local[:0]
            else:
                corners,share,local=cutout.cut(local,uv,field,wrap,max(2000,30000-trimmed))
                pos,uv,w,colors,n=(cutout.mix(x,corners,share) for x in (pos,uv,w,colors,n))
            trimmed+=max(0,len(local)-before)
            if not len(local):
                hidden.append(mat['name'])
                continue
        if normals is not None:normals.append(n)
        paint.append(colors)
        attrs.append((pos,local,uv,w,mt))
    require(attrs,'nothing of this model is visible: every part is see-through')
    for mat in material:
        if mat.get('alphaMode','OPAQUE')!='OPAQUE':
            mat['alphaMode']='OPAQUE'
            pbr=mat.setdefault('pbrMetallicRoughness',{})
            if 'baseColorFactor' in pbr:pbr['baseColorFactor']=[*pbr['baseColorFactor'][:3],1.]
    if body is not None:
        if body.dropped:changes['left_out']=sorted(body.dropped)[:40]
        if body.joined:changes['brought_along']=sorted(body.joined)[:40]
        if body.missing:changes['placed_joints']=body.missing
        if body.note:changes['bones_found_by']=body.note
    if hidden:changes['see_through']=sorted(set(hidden))[:40]
    count=sum(len(a[1]) for a in attrs)
    # Whatever fits stays as its author made it. `cap` comes from a caller whose first try did not fit.
    if cap is None or count<cap:cap=simplify.TRIANGLES if count>simplify.POINTS else count
    if finished:
        # Its author chose every triangle. We do not thin it out behind their back.
        require(count<=65535,'too many triangles, reduce to 65535 or fewer')
        require(sum(len(a[0]) for a in attrs)<=65535,'vertex budget exceeded')
    elif not garment and not large and (count>cap or sum(len(np.unique(a[1])) for a in attrs)>simplify.POINTS):
        attrs,paint,normals_=simplify.reduce(attrs,paint,normals,cap)
        if normals is not None:normals[:]=normals_
        changes['simplified']=[count,sum(len(a[1]) for a in attrs)]
    if static and garment:joints=None
    elif static:joints,attrs=auto_rig.estimate(attrs)
    return j,b,joints,attrs,paint,changes


def facing(pos,tri):
    """Point normals from the triangles, for parts that came through another space."""
    e=pos[tri[:,1:]]-pos[tri[:,:1]]
    f=np.cross(e[:,0],e[:,1])
    n=np.zeros_like(pos)
    for k in range(3):np.add.at(n,tri[:,k],f)
    return n/np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-12)


def coordinates(pivots):
    # Use the dominant vertical axis and shoulder line, so slouch does not
    # rotate the floor. Set the pelvis above the origin before retargeting.
    up=pivots[4]-pivots[0]
    k=np.argmax(abs(up))
    require(1e-6<abs(up[k])<1e6 and abs(up[k])>.9*np.linalg.norm(up),'use an upright bind pose')
    z=np.eye(3)[k]*np.sign(up[k])
    x=pivots[5]-pivots[8]
    x=x-z*np.dot(z,x)
    require(np.linalg.norm(x)>abs(up[k])*.05,'invalid shoulders')
    x/=np.linalg.norm(x)
    basis=np.stack((x,np.cross(z,x),z),axis=1)
    height=abs(up[k])
    # Preserve input metres and undo common decimal unit conversions exactly.
    units=10.**round(np.log10(.60/height))
    if not .40<=height*units<=.9:units=.60/height
    p=(pivots-pivots[0])@basis*units
    require(np.max(abs(p))<3 and np.min(np.linalg.norm(p[:,None]-p[None,:],axis=-1)+np.eye(len(p)))>1e-4,
            'invalid or overlapping pivots')
    require(max(p[13,2],p[16,2])<-.15 and p[11,0]>p[14,0],'invalid leg orientation')
    return lambda v:(v-pivots[0])@basis*units


def swing(obj,start,count,at,old,new):
    """Turn joints and the skin on them about `at`, so that the direction `old` becomes `new`."""
    axis=np.cross(old,new)
    size=np.linalg.norm(axis)
    angle=np.arctan2(size,np.dot(old,new))
    axis=axis/size if size>1e-9 else np.array([0.,1.,0.])
    def turned(p,share):
        q=p-at
        a=(angle*share)[:,None]
        return at+q*np.cos(a)+np.cross(axis,q)*np.sin(a)+axis*(q@axis)[:,None]*(1-np.cos(a))
    obj.joints[start:start+count]=turned(obj.joints[start:start+count],np.ones(count))
    obj.v[:]=turned(obj.v,obj.w[:,start:start+count].sum(1))


def pose_arms(obj):
    """Arms that hang, reach forward or are bent, straightened to the side with the model's own skin.
    align_arms takes the poses it always took itself. Returns the joints that were turned."""
    done=[]
    for start,side,name in ((5,1,'L'),(8,-1,'R')):
        a,b,c=obj.joints[start:start+3].copy()
        d,f=b-a,c-b
        reach,fore=np.linalg.norm(d),np.linalg.norm(f)
        if min(reach,fore)<1e-9:continue
        angle=np.degrees(np.arctan2(side*d[0],-d[2]))
        if 5<=angle<=110 and abs(d[1])<reach*.45 and np.dot(d,f)>.78*reach*fore:continue
        out=np.radians(40)
        along=np.array([side*np.sin(out),0,-np.cos(out)])
        # The elbow first, while the forearm still knows which way it bends.
        swing(obj,start+1,2,b,f/fore,d/reach)
        swing(obj,start,3,a,d/reach,along)
        done.append('Arm_'+name)
    return done


def align_arms(obj):
    # The native standing rest pose has the arms about 40 degrees from vertical.
    # Restore that angle around each shoulder before fitting the torso. Interpolate
    # rotations, not offsets, to preserve volume on shared sleeve/torso vertices.
    for start,side in ((5,1),(8,-1)):
        origin=obj.joints[start]
        d=obj.joints[start+1]-origin
        f=obj.joints[start+2]-obj.joints[start+1]
        angle=np.degrees(np.arctan2(side*d[0],-d[2]))
        if abs(angle-40)<1:continue
        if not (5<=angle<=110 and abs(d[1])<np.linalg.norm(d)*.45 and
                np.dot(d,f)>.78*np.linalg.norm(d)*np.linalg.norm(f)):
            raise ValueError('use a relaxed A or T bind pose with straight arms')
        theta=side*np.deg2rad(angle-40)
        c,s=np.cos(theta),np.sin(theta)
        R=np.array([[c,0,s],[0,1,0],[-s,0,c]])
        obj.joints[start+1:start+3]=(obj.joints[start+1:start+3]-origin)@R.T+origin
        influence=obj.w[:,start:start+3].sum(1)
        c=np.cos(theta*influence)
        s=np.sin(theta*influence)
        q=obj.v-origin
        obj.v[:,0]+=(c-1)*q[:,0]+s*q[:,2]
        obj.v[:,2]+=(c-1)*q[:,2]-s*q[:,0]


def smoothing_groups(inv,n):
    # Treat matching authored normals at a UV cut as a single smoothing
    # group. Recompute the directions after fitting. Keep hard edges split.
    lengths=np.linalg.norm(n,axis=1)
    valid=lengths>1e-6
    direction=n/np.maximum(lengths[:,None],1e-6)
    _,groups=np.unique(np.column_stack((inv,np.round(direction,4))),axis=0,return_inverse=True)
    groups=groups.ravel()
    groups[~valid]=len(inv)+np.flatnonzero(~valid)
    return groups


def prepare(path, overrides=None,static=False,large=False,scene=None,shapes=None,palette=None,editor=None,clothes=(),reference=None,legacy_layout=False,*,surfaces=None,finished=False,cap=None):
    from tools import wholechar as W
    from tools import vertex_colour
    digest=W.sha(path)
    normals=[]
    require(not finished or not (static or clothes),'a finished model takes no auto-rig and no extra layers')
    j,data,pivots,attrs,paint,changes=adapt(path,W.NAMES,overrides,static,large,scene,shapes,palette,editor,normals=normals,finished=finished,cap=cap)
    bones=pivots if finished else None
    axes=bones.axes if finished else coordinates(pivots)
    groups=[0]*len(attrs)
    if clothes:
        from tools.layers import dress
        data,changes['clothes']=dress(clothes,j,data,pivots,attrs,paint,axes,overrides,reference,groups,normals)
    materials=sorted(set(a[-1] for a in attrs))
    labels=[j['materials'][i]['name'] for i in materials]
    colours=None
    if surfaces is not None:
        require(not legacy_layout,'separate surfaces do not use the legacy layout')
        require(not any(c is not None and not np.all(c==1.) for c in paint),'vertex tint requires the atlas path')
    elif len(materials)>16 or any(c is not None and not np.all(c==1.) for c in paint):
        j['materials'],slots,colours=vertex_colour.layouts(j,attrs,paint)
    else:
        # Identical colour sources can share a tile. Keep material IDs in
        # labels and face metadata so future independent edits still work.
        unique,lookup={},{}
        table=[]
        for i in materials:
            m=j['materials'][i]
            p=m['pbrMetallicRoughness']
            key=i if legacy_layout else json.dumps([p.get('baseColorTexture'),p.get('baseColorFactor')],sort_keys=True)
            if key not in unique:
                unique[key]=len(table)
                table.append(m)
            lookup[i]=unique[key]
        j['materials']=table
        slots=np.array([lookup[a[-1]] for a in attrs])
    atlas=np.zeros((W.SIZE,W.SIZE,3),'u1')
    v=axes(np.vstack([a[0] for a in attrs]))
    require(np.max(abs(v))<5 and 0.6<np.ptp(v[:,2])<5,'mesh and skeleton do not share bind space')
    origin=np.array([0.,0.,0. if finished else v[:,2].min()])
    v-=origin
    count=skipped=0
    ids=[];faces=[]
    require(all(isinstance(m,str) and len(m)<=200 for m in labels),'invalid material name')
    for pos,tri,_,_,material in attrs:
        tri=tri.astype(int)+count
        edges=v[tri[:,1:]]-v[tri[:,:1]]
        keep=np.linalg.norm(np.cross(edges[:,0],edges[:,1]),axis=1)>1e-10
        skipped+=int((~keep).sum())
        ids.extend([labels[materials.index(material)]]*int(keep.sum()))
        faces.append(tri[keep])
        count+=len(pos)
    require(ids,'no usable triangles')
    credit=next((m.copy() for m in W.SOURCES.values() if m['sha256']==digest),
                dict(credit=j['asset'].get('copyright',''),sha256=digest,
                     license='Local input. Redistribution rights not established.',
                     modified='Retargeted, weighted, split and packed for offline evaluation.'))
    used,indices=np.unique(np.vstack(faces),return_inverse=True)
    obj=W.weld(v[used],indices.reshape(-1,3),[np.vstack([a[3] for a in attrs])[used]],
               bones.anchors() if finished else axes(pivots)-origin,[np.zeros((len(used),2))],labels,ids,atlas,skipped,credit,
               np.repeat(groups,[len(a[0]) for a in attrs])[used] if clothes else None)
    require(len(obj.faces)>0,'no usable triangles after welding')
    require(large or len(obj.v)<=65535,'more than 65535 distinct positions')
    obj.segmented=large
    obj.normal_groups=smoothing_groups(obj.inv,np.vstack(normals)[used])
    if surfaces is None:
        vertex_colour.render(obj,j,data,attrs,slots,paint,colours,used,legacy_layout)
    else:
        surfaces(obj,j,data,attrs,used)
    obj.custom=True
    if len(j.get('scenes',[]))>1:obj.credit['scene']=j.get('scene',0)
    obj.credit.update(changes)
    obj.credit['rig_source']='Estimated from geometry' if static else 'Authored skin'
    if finished:
        obj.credit['rig_source']='Finished model on the game skeleton'
        obj.finished=bones
        return obj
    if static:
        from tools.auto_rig import shoulder_blend,share_short_edges
        smooth=shoulder_blend(obj)
        smooth(.018)
    posed=pose_arms(obj)
    if posed:obj.credit['turned']=posed
    align_arms(obj)
    if static:
        smooth(.008)
        share_short_edges(obj)
    return obj

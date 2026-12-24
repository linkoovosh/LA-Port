"""Bake opaque linear vertex paint into unused regions of the diffuse atlas."""
import io
from PIL import Image
import numpy as np
from tools.custom_rig import pick,unpack,require
from gta6imp.wctexture import SIZE,TILE,PAD,atlas_tile


class TintConflict(ValueError):
    """Multiple surface colours cannot be represented by one texture tile."""


class AtlasFull(ValueError):
    """Independent paint layers need more regions than the current layout."""
    def __init__(self,needed):
        super().__init__('too many overlapping paint layers. Bake the colours first.')
        self.needed=needed


def read(j,b,a,n):
    if 'COLOR_0' not in a:return None
    i=a['COLOR_0']
    desc=pick(j['accessors'],i)
    kind=desc['type']
    require(kind in ('VEC3','VEC4') and desc['count']==n,'invalid vertex colour count or shape')
    dt=desc['componentType']
    require((dt==5126 and not desc.get('normalized')) or
            (dt in (5121,5123) and desc.get('normalized') is True),
            'vertex colours need floats or normalized unsigned bytes or shorts')
    values=unpack(j,b,i,kind)
    require(np.min(values)>=0 and np.max(values)<=1,'vertex colour out of range')
    # OPAQUE materials ignore vertex alpha.
    return values[:,:3].astype(float)


def layouts(js,attrs,paint):
    """Use existing tiles for textures. Deduplicate identical constant tints."""
    regular=[]
    index={}
    slots=[]
    colors=[]
    mats=js['materials']
    for i,((pos,tri,uv,w,mt),values) in enumerate(zip(attrs,paint)):
        m=mats[mt]
        p=m['pbrMetallicRoughness']
        factor=np.array(p.get('baseColorFactor',[1]*4),float)
        require(m.get('alphaMode','OPAQUE')=='OPAQUE' and factor[3]==1,'use opaque materials')
        if 'baseColorTexture' in p:
            # A primitive with its own gradient needs a private UV tile.
            varying=values is not None and not np.all(values==values[0])
            tint=np.ones(3) if values is None or varying else values[0]
            key=(mt,i if varying else tuple(tint))
            if key not in index:
                index[key]=len(regular)
                regular.append(dict(m,pbrMetallicRoughness=dict(p,baseColorFactor=[*(factor[:3]*tint),1.])))
            slots.append(index[key])
            colors.append(np.full((len(pos),3),-1.))
        else:
            slots.append(-1)
            colors.append(np.broadcast_to(factor[:3],(len(pos),3)) if values is None else values*factor[:3])
    require(len(regular)<=64,'more than 64 textured surfaces. Combine materials or bake a texture first.')
    return regular,np.array(slots),np.vstack(colors)


def regions_for(attrs,slots,paint,count,patches,compact=False,extra=0):
    """Reserve aligned 256-square blocks for paint before allocating textures."""
    count+=extra
    if not compact and count+(patches+255)//256<=16:
        return [(i%4*TILE,i//4*TILE,TILE) for i in range(16-(patches+255)//256)],None
    reserve=(patches+63)//64
    require(count+reserve<=64,
            f'{count} textured surfaces and {patches} painted triangles exceed the atlas. Combine or bake materials first.')
    # A full region consumes three additional blocks. Prioritise gradients,
    # then the visible area of each material, independent of mesh density.
    full=0 if compact else min(count,(64-reserve-count)//3)
    area=np.zeros(count)
    gradient=np.zeros(count,bool)
    # An extra region is another layer of a painted texture. Keep paired
    # surfaces at the same resolution when more space is available.
    if extra:gradient[-extra:]=True
    for (pos,tri,_,_,_),slot,c in zip(attrs,slots,paint):
        if slot<0:continue
        edges=pos[tri[:,1:]]-pos[tri[:,:1]]
        area[slot]+=np.linalg.norm(np.cross(edges[:,0],edges[:,1]),axis=1).sum()
        if c is not None and not np.all(c==c[0]):gradient[slot]=True
    order=sorted(range(count),key=lambda i:(not gradient[i],-round(float(area[i]),10),i))
    large=[(i%4*TILE,i//4*TILE,TILE) for i in range(full)]
    half=TILE//2
    small=[(i%4*TILE+x,i//4*TILE+y,half) for i in range(full,16)
           for y in (0,half) for x in (0,half)]
    pool=large+small
    assigned=[None]*count
    for i,region in zip(order,pool):assigned[i]=region
    stop=len(pool)-reserve
    return assigned+pool[count:stop],pool[stop:]


def adaptive_regions(attrs,slots,doc,buf):
    """Prioritise surface area and source detail, keeping tiles block aligned."""
    count=len(doc['materials'])
    if count==1:return [(0,0,SIZE)]
    areas=np.zeros(count)
    for (pos,tri,_,_,_),i in zip(attrs,slots):
        edges=pos[tri[:,1:]]-pos[tri[:,:1]]
        areas[i]+=np.linalg.norm(np.cross(edges[:,0],edges[:,1]),axis=1).sum()
    for i,m in enumerate(doc['materials']):
        tex=m['pbrMetallicRoughness'].get('baseColorTexture')
        if not tex:
            areas[i]=0
            continue
        image=doc['textures'][tex['index']]['source']
        view=doc['bufferViews'][doc['images'][image]['bufferView']]
        start=view.get('byteOffset',0)
        with Image.open(io.BytesIO(buf[start:start+view['byteLength']])) as im:
            areas[i]*=min(im.width*im.height,SIZE**2)
    large=min(count,(16-count)//3)
    size=TILE*2
    regions=[(q%2*size,q//2*size,size) for q in range(large)]
    regions.extend((q%2*size+x,q//2*size+y,TILE)
                   for q in range(large,4) for y in (0,TILE) for x in (0,TILE))
    result=[None]*count
    for i,r in zip(np.argsort(-areas,kind='stable'),regions):result[i]=r
    return result


def render(obj,doc,buf,attrs,slots,paint,colours,used,legacy_layout=False):
    """Allocate once the surviving faces and exact paint demand are known."""
    plan=patch_plan(obj,colours[used]) if colours is not None else None
    patches=0 if plan is None else len(plan[3])
    count=len(doc['materials'])
    extra=0
    for attempt in range(3):
        regions,reserved=regions_for(attrs,slots,paint,count,patches,attempt==2,extra)
        if not legacy_layout and colours is None and 0<count<=13:
            regions=adaptive_regions(attrs,slots,doc,buf)
            obj.credit['texture_tiles']=regions
        # Overlapping UV islands may need additional independent regions.
        # A retry uses a fresh material list and leaves no stale pixels.
        local=dict(doc,materials=list(doc['materials']))
        maps=[np.zeros_like(a[2],dtype=float) for a in attrs]
        try:
            for tile in range(count):
                ix=np.flatnonzero(slots==tile)
                uv=np.vstack([attrs[i][2] for i in ix]).astype(float)
                if colours is not None and len(ix)==1:
                    i=ix[0]
                    c=paint[i]
                    if c is not None and not np.all(c==c[0]):
                        maps[i]=tinted_tile(obj.atlas,local,buf,tile,uv,attrs[i][1],c,regions)
                        continue
                mapped=atlas_tile(obj.atlas,local,buf,tile,uv,region=regions[tile])
                start=0
                for i in ix:
                    end=start+len(attrs[i][2])
                    maps[i]=mapped[start:end]
                    start=end
        except AtlasFull as error:
            if attempt==2 or error.needed>64:raise
            extra=error.needed-count
            obj.atlas.fill(0)
            continue
        obj.uv=np.vstack(maps)[used]
        total=len(local['materials'])
        if plan is not None:bake(obj,None,total,plan,reserved)
        if reserved is not None:
            obj.credit['texture_layout']=dict(full=sum(r[2]==TILE for r in regions[:total]),
                                              small=sum(r[2]<TILE for r in regions[:total]),
                                              paint_patches=patches)
        return


def tinted_tile(atlas,doc,buf,tile,uv,tri,rgb,regions=None):
    """Keep overlapping islands separate when a common map loses their colours."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    region=regions[tile] if regions is not None else None
    side=region[2] if region else TILE
    try:
        return atlas_tile(atlas,doc,buf,tile,uv,lambda t:textured(t,tri,rgb,side),region)
    except TintConflict:
        # Split UV charts only. The skin, seam normals, face order and
        # vertex count must remain identical to the original mesh.
        rows=tri.ravel()
        cols=np.roll(tri,1,axis=1).ravel()
        adjacency=coo_matrix((np.ones(len(rows),dtype=np.uint8),(rows,cols)),shape=(len(uv),len(uv)))
        count,labels=connected_components(adjacency,directed=False)
        if count==1:raise
    mats=doc['materials']
    available=1+(len(regions) if regions is not None else 16)-len(mats)
    # Repeated flat colours use one texture copy, even on separate charts.
    first=np.full(count,len(uv),int)
    np.minimum.at(first,labels,np.arange(len(uv)))
    mixed=np.zeros(count,bool)
    np.logical_or.at(mixed,labels,(rgb!=rgb[first[labels]]).any(1))
    _,flat=np.unique(rgb[first[~mixed]],axis=0,return_inverse=True)
    groups=np.empty(count,int)
    groups[mixed]=np.arange(mixed.sum())
    groups[~mixed]=mixed.sum()+flat.ravel()
    layer=groups[labels]
    layers=int(layer.max())+1
    if layers>available:raise AtlasFull(len(mats)+layers-1)
    result=np.empty_like(uv,dtype=float)
    for k in range(layers):
        if k:
            dest=len(mats)
            mats.append(mats[tile])
        else:dest=tile
        region=regions[dest] if regions is not None else None
        side=region[2] if region else TILE
        mask=layer==k
        if k<mixed.sum():
            faces=tri[mask[tri[:,0]]]
            idx,local=np.unique(faces,return_inverse=True)
            def tint(t):return textured(t[idx],local.reshape(-1,3),rgb[idx],side)
        else:
            def tint(t):return rgb[mask][0]
        # Reuse the original full UV domain, repeat counts and padding.
        mapped=atlas_tile(atlas,doc,buf,dest,uv,tint,region)
        result[mask]=mapped[mask]
    return result


def textured(t,tri,rgb,tile_size=TILE):
    """Rasterize a per-corner tint on the same texel centres as the UV remap."""
    from scipy.ndimage import distance_transform_edt
    side=tile_size-2*PAD
    coords=t*(side-1)
    q=coords[tri]
    require(np.all((q>=-1.e-7)&(q<=side-1+1.e-7)),'invalid texture coordinates')
    # Batch bounding boxes so a stack of repeated or very large UV islands
    # cannot allocate a tensor with one full texture per face.
    lo=np.ceil(q.min(1)-1.e-8).astype(int).clip(0,side-1)
    hi=np.floor(q.max(1)+1.e-8).astype(int).clip(0,side-1)
    width,height=(hi-lo+1).T
    a=q[:,1]-q[:,0]
    b=q[:,2]-q[:,0]
    det=a[:,0]*b[:,1]-a[:,1]*b[:,0]
    total=np.cumsum(np.where(abs(det)>1.e-9,width*height,0),dtype=np.int64)
    require(total[-1]<=8_000_000,'too many overlapping texture regions. Bake vertex colours first.')
    conflict='different vertex colours share the same texture coordinates. Unwrap or bake the colours first.'
    if total[-1]==0:raise TintConflict(conflict)
    low=np.full((side*side,3),np.inf)
    high=np.full_like(low,-np.inf)
    for offset in range(0,int(total[-1]),65536):
        pixel=np.arange(offset,min(total[-1],offset+65536))
        face=np.searchsorted(total,pixel,side='right')
        local=pixel-total[face]+width[face]*height[face]
        x=lo[face,0]+local%width[face]
        y=lo[face,1]+local//width[face]
        dx=x-q[face,0,0]
        dy=y-q[face,0,1]
        u=(dx*b[face,1]-dy*b[face,0])/det[face]
        v=(dy*a[face,0]-dx*a[face,1])/det[face]
        weights=np.stack([1-u-v,u,v],axis=1)
        keep=weights.min(1)>=-1.e-8
        ids=y[keep]*side+x[keep]
        colour=np.einsum('ij,ijk->ik',weights[keep],rgb[tri[face[keep]]])
        # Min/max make a shared edge independent of the order of faces.
        np.minimum.at(low,ids,colour)
        np.maximum.at(high,ids,colour)
    hit=np.isfinite(low[:,0])
    if not hit.any() or (high[hit]-low[hit]).max()>1/255:raise TintConflict(conflict)
    low[hit]=np.clip((low[hit]+high[hit])*.5,0,1)
    field=low.reshape(side,side,3)
    if not hit.all():
        # Extend each island's tint for filtering at its boundary. Keep the
        # underlying diffuse texels intact, including the original sampler.
        near=distance_transform_edt(~hit.reshape(side,side),return_distances=False,return_indices=True)
        field=field[near[0],near[1]]
    # Thin triangles may cover no texel centres. Check the interpolated
    # result there as well, including endpoints with coincident UVs.
    def verify(p,expected):
        p=p.clip(0,side-1)
        x,y=p.astype(int).T
        dx,dy=(p-p.astype(int)).T
        right=np.minimum(x+1,side-1)
        down=np.minimum(y+1,side-1)
        top=field[y,x]*(1-dx[:,None])+field[y,right]*dx[:,None]
        bot=field[down,x]*(1-dx[:,None])+field[down,right]*dx[:,None]
        actual=top*(1-dy[:,None])+bot*dy[:,None]
        if np.max(abs(actual-expected))>.035:
            raise TintConflict('vertex colours overlap or are too fine for this texture. Unwrap or bake the colours first.')
    verify(coords,rgb)
    probes=np.array([[.5,.5,0],[.5,0,.5],[0,.5,.5],[1/3]*3])
    for first in range(0,len(tri),8192):
        block=tri[first:first+8192]
        verify((probes@coords[block]).reshape(-1,2),(probes@rgb[block]).reshape(-1,3))
    return field


def patch_plan(obj,paint):
    # Preserve split vertices and skin weights. Only split UVs where colours
    # actually differ between triangle patches. Keep original normal groups.
    selected=paint[obj.faces[:,0],0]>=0
    if not selected.any():return
    cols=paint[obj.faces[selected]]
    require((cols>=0).all(),'inconsistent vertex colours')
    # Canonical order means any orientation of one palette uses one patch.
    order=np.lexsort((cols[:,:,2],cols[:,:,1],cols[:,:,0]),axis=1)
    sorted_rgb=np.take_along_axis(cols,order[:,:,None],axis=1)
    patches,ids=np.unique(sorted_rgb,axis=0,return_inverse=True)
    ids=ids.ravel()
    return selected,cols,order,patches,ids


def bake(obj,paint,tiles,plan=None,regions=None):
    if plan is None:plan=patch_plan(obj,paint)
    if plan is None:return
    selected,cols,order,patches,ids=plan
    side=32
    per=(TILE if regions is None else TILE//2)//side
    capacity=(16-tiles if regions is None else len(regions))*per**2
    require(len(patches)<=capacity,
            f'{len(patches)} different painted triangles exceed {capacity} free patches. Bake to a texture first.')
    n=np.arange(len(patches))
    if regions is None:
        tile=tiles+n//(per*per)
        origins=np.column_stack([tile%4*TILE,tile//4*TILE])
    else:origins=np.asarray(regions)[n//(per*per),:2]
    xy=origins+np.column_stack([(n%per)*side,((n//per)%per)*side])
    y,x=np.indices((side,side))
    u,v=np.clip((np.stack([x,y])-PAD)/(side-1-2*PAD),0,1)
    # Extend a triangle into the padding without sampling unrelated paint.
    weights=np.stack([np.maximum(1-u-v,0),u,v],axis=-1)
    weights/=weights.sum(2,keepdims=True)
    for start in range(0,len(patches),64):
        block=slice(start,start+64)
        linear=weights@patches[block,None,:,:]
        srgb=np.where(linear<=.0031308,12.92*linear,1.055*linear**(1/2.4)-.055)
        origin=xy[block,None,None,:]
        obj.atlas[origin[...,1]+y,origin[...,0]+x]=np.rint(srgb*255).clip(0,255).astype('u1')
    corners=np.array([[PAD,PAD],[side-PAD-1,PAD],[PAD,side-PAD-1]])+.5
    uv=corners[np.argsort(order,axis=1)]
    flat=np.all(cols==cols[:,:1],axis=(1,2))
    uv[flat]=side/2
    mapped=obj.uv[obj.faces].copy()
    mapped[selected]=(uv+xy[ids,None,:])/SIZE
    unique,indices=np.unique(np.column_stack((obj.faces.ravel(),mapped.reshape(-1,2))),axis=0,return_inverse=True)
    cap=196605 if getattr(obj,'segmented',False) else 65535
    require(len(unique)<=cap,'too many painted vertices, simplify or bake to a texture')
    original=unique[:,0].astype(int)
    obj.normal_groups=obj.normal_groups[original] if hasattr(obj,'normal_groups') else original
    obj.inv=obj.inv[original]
    obj.uv=unique[:,1:]
    obj.faces=indices.reshape(-1,3)
    obj.paint_patches=len(patches)

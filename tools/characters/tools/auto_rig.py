"""Experimental geometry-only rig for upright, unskinned humanoids in an A or T pose.

No external templates or assets. Use anatomical landmarks and overlapping bone
segments. The result needs inspection before use, especially under loose clothing.
"""
import numpy as np
from scipy.spatial.transform import Rotation
from tools.custom_rig import require,pick,scene_graph


def node_matrix(node):
    """A node's own transform, from its matrix or its translation, rotation and scale."""
    if 'matrix' in node:
        require(not any(k in node for k in ('translation','scale','rotation')),'mixed transform types')
        require(np.shape(node['matrix'])==(16,),'invalid matrix')
        return np.array(node['matrix'],float).reshape(4,4).T
    for key,size in (('translation',3),('rotation',4),('scale',3)):
        if key in node:
            value=np.asarray(node[key],float)
            require(value.shape==(size,) and np.isfinite(value).all(),'invalid '+key)
            if key=='rotation':
                require(abs(np.linalg.norm(value)-1)<.001,'invalid rotation')
    local=np.eye(4)
    local[:3,:3]=Rotation.from_quat(node.get('rotation',[0,0,0,1])).as_matrix()@np.diag(node.get('scale',[1,1,1]))
    local[:3,3]=node.get('translation',[0,0,0])
    return local


def node_transforms(j,graph=None):
    nodes=j['nodes']
    roots,_,_=graph if graph is not None else scene_graph(j)
    stack=[(i,np.eye(4),0) for i in roots]
    result={}
    while stack:
        idx,M,depth=stack.pop()
        node=pick(nodes,idx)
        require('skin' not in node,'auto-rig expects unskinned objects')
        require(idx not in result and depth<128,'cyclic or excessively deep scene')
        world=M@node_matrix(node)
        require(np.isfinite(world).all() and np.allclose(world[3],[0,0,0,1]) and
                np.linalg.det(world[:3,:3])>1e-20,'invalid or mirrored object transform')
        result[idx]=(None,world)
        stack.extend((i,world,depth+1) for i in node.get('children',[]))
    return result


def landmarks(points):
    # Coordinates are floor-relative in units of full height, +Z up, -Y forward.
    x,y,z=points.T
    require(.38<np.ptp(x)<1.32 and .04<np.ptp(y)<.43,'use a single upright front-facing humanoid')
    require((z>.90).any() and (z<.2).any(),'head and feet must be present')
    require(max(abs(x[z>.90]).min(),abs(x[z<.2]).min())<.16,'centre the model over its feet')
    p=np.zeros((17,3))
    p[:5]=[[0,0,.54],[0,.005,.60],[0,.009,.70],[0,.016,.83],[0,.006,.886]]
    for n,sign in enumerate((1,-1)):
        a,l=5+n*3,11+n*3
        side=x*sign
        low=points[(side>.01)&(z>.1)&(z<.23)]
        require(len(low)>5,'both lower legs must be present')
        lateral=abs(float(np.median(low[:,0])))
        require(.023<lateral<.17,'use a symmetric standing pose')
        p[l]=[sign*.054,0,.525]
        p[l+1]=[sign*(.5*lateral+.027),-.006,.288]
        p[l+2]=[sign*lateral,.014,.049]
        candidates=points[(z>.32)&(z<.93)&(side>.158)]
        require(len(candidates)>10,'arms must be separated from the torso')
        reach=candidates[:,0]*sign
        tip=np.median(candidates[reach>=np.percentile(reach,97)],axis=0)
        base=np.array([sign*.098,.016,.788])
        direction=tip-base
        length=np.linalg.norm(direction)
        require(.26<length<.49 and abs(direction[1])<.18 and direction[0]*sign>.13,
                'use an A or T pose with both arms extended')
        p[a:a+3]=base+np.array([0,.415,.765])[:,None]*direction
    return p


def weights(v,p,falloff=.022,center=.45,width=.05):
    # Blend near joint ends. Outside joint regions, maintain rigid hands,
    # head and feet. Distances use projected segments in normalized space.
    ends={0:p[1],1:p[2],2:p[3],3:p[4],4:np.array([0,0,.98])}
    starts=p.copy()
    starts[0,2]=.474
    bias=np.zeros(17)
    bias[:5]=[.035,.03,.04,0,.022]
    for s in range(2):
        a,l=5+s*3,11+s*3
        ends[a]=p[a+1];ends[a+1]=p[a+2];ends[a+2]=p[a+2]+.6*(p[a+2]-p[a+1])
        ends[l]=p[l+1];ends[l+1]=p[l+2];ends[l+2]=p[l+2]+[0,-.09,-.025]
        bias[l:l+3]=[.024,.021,.017]
        bias[a:a+3]=[.017,.014,.007]
    scores=[]
    for k in range(17):
        vec=ends[k]-starts[k]
        rel=v-starts[k]
        t=np.clip((rel@vec)/(vec@vec),0,1)
        d=np.linalg.norm(rel-t[:,None]*vec,axis=1)
        scores.append((bias[k]**2-d**2)/(2*falloff**2))
    q=np.stack(scores,axis=1)
    q-=q.max(1,keepdims=True)
    w=np.exp(q)
    # A shirt's side seam can be closer to the shoulder endpoint than the
    # spine. Limit arm influence there by both lateral and radial distance.
    # Distribute the remaining influence across the axial joints.
    for k,sign in ((5,1),(8,-1)):
        delta=v-p[k]
        axis=p[k+1]-p[k]
        along=delta@axis/(axis@axis)
        radial=np.linalg.norm(delta-along[:,None]*axis,axis=1)
        side=sign*delta[:,0]
        m=(side>-.08)&(side<.075)&(v[:,2]>.61)&(v[:,2]<.89)
        goal=np.minimum(side+.001,.043-radial+np.maximum(side,0))
        confidence=1/(1+np.exp(np.clip(-goal/.006,-60,60)))
        limb=w[:,k:k+3].sum(1)
        rest=w.sum(1)-limb
        mask=m&(limb>0)&(rest>1.e-10)
        w[mask,k:k+3]*=(rest[mask]*confidence[mask]/((1-confidence[mask])*limb[mask]))[:,None]
    w/=w.max(1,keepdims=True)
    # In a wide shirt or jacket, the outside of the waist can be closer to
    # the hip joint than to the spine. A change of nearest bone there pulls
    # a band of cloth down the leg. Transfer load at the crease by height
    # and split the two sides about the sagittal plane.
    z=v[:,2]
    def ease(x):
        t=np.clip(x,0,1)
        return t*t*(3-2*t)
    thigh=1-ease((z-(p[11,2]-.082))/.115)
    # Near the centre the two legs pull in opposite directions. Keep the
    # midline coupled to the pelvis and fade smoothly towards each thigh.
    thigh*=1-center*np.exp(-.5*(v[:,0]/width)**2)
    left=1/(1+np.exp(np.clip(-v[:,0]/.010,-60,60)))
    axial=ease((z-p[0,2])/.093)
    pelvis=np.zeros_like(w)
    pelvis[:,11]=left*thigh
    pelvis[:,14]=(1-left)*thigh
    pelvis[:,0]=(1-thigh)*(1-axial)
    pelvis[:,1]=(1-thigh)*axial
    blend=ease((z-.365)/.065)*(1-ease((z-.572)/.07))
    # Preserve the weight already assigned to the distal arms.
    w/=w.sum(1,keepdims=True)
    pelvis*=1-w[:,5:11].sum(1,keepdims=True)
    pelvis[:,5:11]=w[:,5:11]
    w+=(pelvis-w)*blend[:,None]
    w[w<.003]=0
    return w/w.sum(1,keepdims=True)


def blend_surface(obj, radius=.012, steps=12):
    # Couple vertices along their own connected triangles. A fixed number of
    # Jacobi steps keeps memory use proportional to the edge count. The
    # original field anchors every vertex, so the result cannot drift across
    # the whole mesh or pick up skinning from a nearby disconnected sleeve.
    from scipy.sparse import csr_matrix
    t=obj.inv[obj.faces]
    edges=np.unique(np.sort(np.vstack((t[:,[0,1]],t[:,[1,2]],t[:,[2,0]])),axis=1),axis=0)
    a,b=edges.T
    d=np.sum((obj.v[a]-obj.v[b])**2,axis=1)
    amount=np.minimum(radius**2/np.maximum(d,1.e-8),3.)
    n=len(obj.v)
    neighbors=csr_matrix((np.r_[amount,amount],(np.r_[a,b],np.r_[b,a])),shape=(n,n))
    scale=1+np.asarray(neighbors.sum(1))
    seed=obj.w
    w=seed
    for _ in range(steps):
        w=(seed+neighbors@w)/scale
    w[w<.002]=0
    obj.w=w/w.sum(1,keepdims=True)
    require(np.isfinite(obj.w).all(),'cannot normalize weights')


def shoulder_blend(obj):
    # A small correction to an already relaxed pose needs less smoothing
    # across a sleeve. Full strength once a wrist travels half a shoulder span.
    joints=obj.joints
    direction=joints[[6,9]]-joints[[5,8]]
    angle=np.arctan2(abs(direction[:,0]),-direction[:,2])
    span=np.linalg.norm(joints[5]-joints[8])*.5
    arm=np.linalg.norm(joints[[7,10]]-joints[[5,8]],axis=1)
    u=np.clip((2*arm*np.sin(abs(angle-np.deg2rad(40))*.5)).max()/span,0,1)
    scale=float(.4+.6*u*u*(3-2*u))
    z=(obj.v[:,2]-obj.v[:,2].min())/np.ptp(obj.v[:,2])
    x=np.clip((z-.56)/.10,0,1)
    ramp=(x*x*(3-2*x))[:,None]
    def apply(radius):
        initial=obj.w
        blend_surface(obj,radius)
        if scale==1.:return
        strong=obj.w
        obj.w=initial
        blend_surface(obj,radius*scale)
        obj.w=strong+(obj.w-strong)*ramp
    return apply


def share_short_edges(obj):
    # A one-byte difference in a weight can pull apart vertices on a very
    # short edge. Give those neighbours the same weights before packing.
    # Preserve UV splits and positions, never bridge disconnected layers.
    from scipy.sparse import csr_matrix
    from scipy.sparse.csgraph import connected_components
    tri=obj.inv[obj.faces]
    a,b=tri.reshape(-1),tri[:,[1,2,0]].reshape(-1)
    threshold=.00075
    tiny=np.linalg.norm(obj.v[a]-obj.v[b],axis=1)<threshold
    if not tiny.any():return
    n=len(obj.v)
    adj=csr_matrix((np.ones(tiny.sum()),(a[tiny],b[tiny])),shape=(n,n))
    count,group=connected_components(adj,directed=False)
    lo=np.full((count,3),np.inf)
    hi=-lo
    np.minimum.at(lo,group,obj.v)
    np.maximum.at(hi,group,obj.v)
    small=(np.linalg.norm(hi-lo,axis=1)<threshold*2)&(np.bincount(group)>1)
    total=np.zeros((count,17))
    np.add.at(total,group,obj.w)
    mask=small[group]
    merged=total[group[mask]]
    obj.w[mask]=merged/merged.sum(1,keepdims=True)


def estimate(attrs):
    require(attrs and any(len(a[0]) for a in attrs),'no mesh to rig')
    pts=np.vstack([a[0] for a in attrs])
    # glTF Y-up, +Z faces the viewer.
    v=pts[:,[0,2,1]]*[1,-1,1]
    height=np.ptp(v[:,2])
    require(1e-4<height<1.e6,'invalid model height')
    v/=height
    v[:,2]-=v[:,2].min()
    low=v[(v[:,2]>.12)&(v[:,2]<.3)]
    require(len(low)>=12,'no lower leg samples')
    v[:,0]-=(low[:,0].min()+low[:,0].max())*.5
    v[:,1]-=np.median(low[:,1])
    p=landmarks(v)
    w=weights(v,p)
    def gltf(z):return z[:,[0,2,1]]*[1,1,-1]*1.75
    out=[]
    start=0
    for pos,tri,uv,_,material in attrs:
        stop=start+len(pos)
        out.append((gltf(v[start:stop]),tri,uv,w[start:stop],material))
        start=stop
    return gltf(p),out

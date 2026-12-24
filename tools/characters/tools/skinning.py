"""Skin transfer in bind space and conservative, optional seam smoothing."""
import numpy as np
from scipy.spatial import cKDTree


class Surface:
    """Use barycentric weights of a close triangle rather than unrelated nearby vertices."""
    def __init__(self,points,faces,weights):
        self.p=points
        self.w=weights
        self.near=cKDTree(points)
        self.f=np.asarray(faces,dtype=int)
        self.centres=cKDTree(points[self.f].mean(axis=1))
        self.height=np.ptp(points[:,2])
        if len(points)<3 or not len(self.f) or not np.isfinite(weights).all():
            raise ValueError('No weighted surface')

    def bind(self,points):
        if not np.isfinite(points).all():raise ValueError('Invalid garment positions')
        result=np.empty((len(points),self.w.shape[1]),dtype=float)
        for start in range(0,len(points),1024):
            batch=points[start:start+1024]
            best,index=self.near.query(batch)
            out=self.w[index].copy()
            best **= 2
            choices=self.centres.query(batch,k=min(24,len(self.f)))[1].reshape(len(batch),-1)
            ids=self.f[choices]
            a,b,c=(self.p[ids[:,:,k]] for k in range(3))
            def dot(x,y):return np.einsum('...i,...i->...',x,y)
            def test(q,u,v,inside=True):
                delta=q-batch[:,None,:]
                distance=np.where(inside,dot(delta,delta),np.inf)
                j=distance.argmin(1)
                rows=np.arange(len(batch))
                d=distance[rows,j]
                take=d<best
                if not take.any():return
                ij=(rows[take],j[take])
                x,y=u[ij],v[ij]
                bary=np.stack([1-x-y,x,y],axis=1).clip(0.,1.)
                out[take]=np.einsum('ij,ijk->ik',bary,self.w[ids[ij]])
                best[take]=d[take]
            e,f,r=b-a,c-a,batch[:,None,:]-a
            aa,bb,ab,ar,br=dot(e,e),dot(f,f),dot(e,f),dot(e,r),dot(f,r)
            det=aa*bb-ab*ab
            den=np.maximum(det,1e-22)
            u,v=(bb*ar-ab*br)/den,(aa*br-ab*ar)/den
            test(a+u[:,:,None]*e+v[:,:,None]*f,u,v,(det>1e-22)&(u>=0)&(v>=0)&(u+v<=1))
            # Include open boundaries and degenerate triangles.
            for k,(origin,axis) in enumerate(((a,e),(a,f),(b,c-b))):
                t=(dot(batch[:,None,:]-origin,axis)/np.maximum(dot(axis,axis),1e-22)).clip(0.,1.)
                zero=np.zeros_like(t)
                x,y=((t,zero),(zero,t),(1-t,t))[k]
                test(origin+t[:,:,None]*axis,x,y)
            if best.max()>(.18*self.height)**2:
                raise ValueError('Align the garment to the character in the same rest pose, units and origin')
            result[start:start+len(batch)]=out
        return result/result.sum(1,keepdims=True)


def check(points,faces,weights,repair=False):
    """Measure sharp changes along short connected edges, in the fitted rig's metres."""
    if not (np.isfinite(weights).all() and (weights>=0).all() and np.allclose(weights.sum(1),1)):
        raise ValueError('Invalid skin weights after fitting')
    edges=np.unique(np.sort(np.vstack([faces[:,[i,(i+1)%3]] for i in range(3)]),axis=1),axis=0)
    a,b=edges.T
    a,b=edges[np.linalg.norm(points[a]-points[b],axis=1)<.020].T
    def sharp(w):return np.abs(w[a]-w[b]).sum(1)>1.
    out=weights.copy()
    before=int(sharp(weights).sum())
    if repair:
        for _ in range(3):
            jumps=sharp(out)
            if not jumps.any():break
            # Blend only neighbouring endpoints of steep edges. Never bridge
            # gaps to unrelated geometry or diffuse weights across the mesh.
            i,j=a[jumps],b[jumps]
            row=np.r_[i,j]
            merged=np.zeros_like(out)
            np.add.at(merged,row,out[np.r_[j,i]])
            idx,counts=np.unique(row,return_counts=True)
            trial=out.copy()
            trial[idx]=.72*out[idx]+.28*merged[idx]/counts[:,None]
            if sharp(trial).sum()>=jumps.sum():break
            out=trial
    stats=dict(vertices=len(points),rigid=int((out.max(1)>.999).sum()),
               reduced_to_four=int(((out>0).sum(1)>4).sum()),sharp_before=before,
               sharp_after=int(sharp(out).sum()),changed=int(np.any(weights!=out,axis=1).sum()))
    return out if repair else weights,stats

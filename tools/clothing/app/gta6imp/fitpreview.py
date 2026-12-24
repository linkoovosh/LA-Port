"""Three orthographic, two-sided diagnostic views with a depth buffer."""
import numpy as np
from .preview import VIEWS, sheet, write_png


def render(meshes, view, center, extent, size, depth_only=False):
    sx,ss,sz,ds=VIEWS[view]
    w,h=size
    image=np.full((h*w,3),241,dtype=np.uint8)
    depth=np.full(w*h,-np.inf)
    for p,t,col in meshes:
        coords=(p-center)*min(w/extent[0],h/extent[1])
        u=coords[:,sx]*ss+w/2
        v=h/2-coords[:,2]
        z=coords[:,sz]*ds
        a,b,c=p[t].transpose(1,0,2)
        normal=np.cross(b-a,c-a)
        normal/=np.maximum(np.linalg.norm(normal,axis=1,keepdims=True),1.e-14)
        light=np.zeros(3)
        light[[sx,sz,2]]=[-.36*ss,.76*ds,.52]
        shade=.32+.68*np.abs(normal@light)
        x=u[t]; y=v[t]
        x0,x1=np.clip(np.array([np.floor(x.min(1)),np.ceil(x.max(1))],int),0,w)
        y0,y1=np.clip(np.array([np.floor(y.min(1)),np.ceil(y.max(1))],int),0,h)
        areas=(x1-x0)*(y1-y0)
        indices=np.flatnonzero(areas)
        limits=np.cumsum(areas[indices])
        cut=np.searchsorted(limits,np.arange(200000,limits[-1],200000)) if len(limits) else []
        for rows in np.split(indices,cut):
            if not len(rows):
                continue
            counts=areas[rows]
            i=np.repeat(rows,counts)
            off=np.arange(len(i))-np.repeat(counts.cumsum()-counts,counts)
            dy,dx=np.divmod(off,x1[i]-x0[i])
            xx,yy=x0[i]+dx,y0[i]+dy
            aa,bb,cc=t[i].T
            xa,xb,xc=u[aa],u[bb],u[cc]
            ya,yb,yc=v[aa],v[bb],v[cc]
            det=(yb-yc)*(xa-xc)+(xc-xb)*(ya-yc)
            det[np.abs(det)<1.e-10]=np.nan
            qx=xx+.5-xc
            qy=yy+.5-yc
            r=((yb-yc)*qx+(xc-xb)*qy)/det
            s=((yc-ya)*qx+(xa-xc)*qy)/det
            d=r*z[aa]+s*z[bb]+(1-r-s)*z[cc]
            px=yy*w+xx
            keep=(r>=0)&(s>=0)&(r+s<=1)&(d>depth[px])
            px,d,i=px[keep],d[keep],i[keep]
            np.maximum.at(depth,px,d)
            if depth_only:
                continue
            win=d==depth[px]
            image[px[win]]=shade[i[win],None]*col
    return depth.reshape(h,w) if depth_only else image.reshape(h,w,3)


def views(body,p,t,passed=True,size=(318,384)):
    meshes=[(body.V,body.F,(155,167,181)),(p,t,(36,184,172) if passed else (237,118,67))]
    center=(p.min(0)+p.max(0))*.5
    span=np.ptp(p,axis=0)
    a=max(span[0],span[1])+.10
    b=max(span[2]+.16,.31)
    # Only touch nearby triangles. Keep the complete fitted garment in frame.
    r=max(a,b)*.83
    sub=body.F[np.min(np.abs(body.V[body.F,2]-center[2]),axis=1)<r]
    meshes[0]=(body.V,sub,meshes[0][2])
    return sheet([render(meshes,v,center,(a,b),size) for v in ('front','side','back')])

"""Independent bind-space checks, using synthetic surfaces only."""
from pathlib import Path
import sys
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools/characters'))
from tools.skinning import Surface,check
points=np.array([[0,0,0],[1,0,0],[0,0,1.]],float)
faces=np.array([[0,1,2]])
skin=Surface(points,faces,np.eye(3))
out=skin.bind(np.tile([[.3,.06,.1],[.6,-.03,.6],[0,0,0]],(501,1)))
assert np.allclose(out,np.tile([[.6,.3,.1],[0,.5,.5],[1,0,0]],(501,1)))
for far in ([0,0,4],[0,np.inf,0]):
    try:skin.bind(np.array([far],float))
    except ValueError:pass
    else:raise AssertionError('unfitted garment accepted')
p=np.vstack([points,[[.01,0,0],[.01,.01,0],[.02,0,0]]])
p[1]=[.01,0,0]
w=np.array([[1,0],[0,1],[0,1],[0,1],[0,1],[0,1]],float)
f=np.array([[0,1,2],[3,4,5]])
base=w.copy()
off,s=check(p,f,w)
assert np.array_equal(off,base) and s['sharp_before']==1
on,s=check(p,f,w,True)
assert s['changed']==2 and not s['sharp_after']
assert np.allclose(on.sum(1),1) and np.array_equal(w,base) and np.array_equal(on[2:],base[2:])
print('PASS nearest triangle, edge and vertex transfer, input rejection, opt-in smoothing and disconnected weights')

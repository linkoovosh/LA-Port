"""Exercise the real rig mapper with distinguishable synthetic bind positions."""
from pathlib import Path
import sys
import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'/'characters'))
from tools import custom_rig, wholechar

labels=('pelvis spine_01 spine_02 spine_03 spine_04 spine_05 neck_01 head upperarm_l '
        'lowerarm_l hand_l upperarm_r lowerarm_r hand_r thigh_l calf_l foot_l thigh_r calf_r foot_r').split()
count=len(labels)
bind=np.tile(np.eye(4,dtype='<f4'),(count,1,1))
bind[:,3,1]=-np.arange(count)
doc=dict(nodes=[{'name':s} for s in labels]+[{'mesh':0,'skin':0}],
         skins=[dict(joints=list(range(count)),inverseBindMatrices=0)],
         accessors=[dict(bufferView=0,count=count,type='MAT4',componentType=5126)],
         bufferViews=[dict(byteLength=bind.nbytes)])
graph=custom_rig.scene_graph(doc)
def check(overrides,y):
    table,pivots,_=custom_rig.rig(doc,bind.tobytes(),wholechar.NAMES,overrides,graph)
    assert list(table[0][0][:6])==[0,1,1,2,2,2]
    assert list(pivots[:5,1])==[0,1,y,6,7]
check({},5)
check({'spine_03':'Chest'},3)
print('PASS five-spine Unreal chest pivot and explicit manual mapping')

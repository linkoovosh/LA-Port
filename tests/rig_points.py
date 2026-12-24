"""Run the exact post-pose function. Pass the local capture folder to check real binds and carry clips."""
import ctypes as ct
import json,math,re,struct,sys,tempfile,subprocess
from pathlib import Path
src=Path(__file__).resolve().parents[1]/'source/src'
st=(src/'posehook.inc').read_text()
shim=r'''
#include <cstdio>
#include <cmath>
#include <cstring>
#include <iterator>
#include <cstdint>
#include <cassert>
''' + st[st.index('inline void st_qrot'):st.index('constexpr uint64_t ST_HOOK_MAGIC')] + r'''
#include "rig_points.inc"
using namespace rig;
extern "C" bool fit(float* a,int dir,int scenario){
    Skeleton s; s.direction=dir;
    s.slots=count+points; s.bones=s.primary=s.slots;
    int16_t tab[count+points];
    for(int i=0;i<s.slots;++i)tab[i]=int16_t(i);
    for(int i=0;i<count;++i)s.joint[i]={i,i};
    for(int i=0;i<points;++i){
        s.point[i]={count+i,count+i};
        for(int k=0;k<count;++k) if(!strcmp(names[i],offsets[k].name)) s.point[i]=s.joint[k];
    }
    if(scenario==1)tab[0]=-1;
    if(scenario==2)tab[s.point[rightProp].bone]=-1;
    if(scenario==5)tab[0]=tab[s.point[leftProp].bone];
    if(scenario==6)tab[1]=tab[0];
    if(scenario==7)tab[s.point[rightProp].bone]=tab[s.point[leftProp].bone];
    if(scenario==8)s.primary=count/2;
    if(scenario==9)tab[s.point[rightWrist].bone]=s.slots;
    if(!refresh(s,tab))return false;
    Last l;
    if(!align(s,a,tab,l))return false;
    float first[(count+points)*12];memcpy(first,a,sizeof first);
    assert(align(s,a,tab,l) && !memcmp(first,a,sizeof first));
    return true;
}
extern "C" void lod(){
    // Same bone ids, new pose buffer. Reproduce Vodka's observed 327 to
    // 324 and 371 to 368, with and without a change in the total slot count.
    Skeleton base; base.slots=700; base.primary=base.bones=750; base.direction=1;
    int16_t map[750];
    int b=0;
    for(auto& p:base.point){ p={b,500+b};map[b]=500+b; ++b; }
    for(int i=0;i<count;++i){
        int slot=10+i;
        if(!strcmp(offsets[i].name,"skel_r_hand"))slot=327;
        base.joint[i]={b,slot};map[b]=slot; ++b;
        for(int k=0;k<points;++k) if(!strcmp(names[k],offsets[i].name))base.point[k]=base.joint[i];
    }
    map[base.point[rightProp].bone]=371;
    Last l;
    for(int i=0;i<120;++i){
        Skeleton s=base; s.slots-=(i%3==1 ? 4:0);
        int w=327-3*(i%2),p=371-3*(i%2);
        map[s.point[rightWrist].bone]=w; map[s.point[rightProp].bone]=p;
        assert(refresh(s,map) && s.point[rightWrist].slot==w && s.point[rightProp].slot==p);
        float pose[700][12]{};
        for(auto& q:pose)q[3]=q[8]=q[9]=q[10]=1;
        assert(align(s,&pose[0][0],map,l));
        assert(pose[w][4]!=0 && pose[651-w][4]==0 && pose[368][4]==0 && pose[371][4]==0);
    }
}
'''
defs=(src/'rig_points.inc').read_text()
names=re.findall(r'"([a-z_0-9]+)"',defs.split('names[points]=')[1].split('};')[0])
joints=re.findall(r'\{"([a-z_0-9]+)"',(src/'rig_offsets.inc').read_text())
arms=re.findall(r'\{"([a-z_0-9]+)"',(src/'rig_arm.inc').read_text())
assert len(joints)==76 and len(names)==len(set(names))==42 and len(arms)==60
hands=joints
joints=joints+arms
assert len(set(joints))==len(joints) and not any(k.startswith(('ph_','ik_','oh_','wh_')) for k in joints)
Pose=ct.c_float*((len(names)+len(joints))*12)
ident=[0,0,0,1,0,0,0,0,1,1,1,1]
def mul(p,q):
    x,y,z,w=p; a,b,c,d=q
    return [w*a+x*d+y*c-z*b,w*b+y*d+z*a-x*c,w*c+z*d+x*b-y*a,w*d-x*a-y*b-z*c]
def rot(q,x):
    return mul(mul(q,[*x,0]),[-q[0],-q[1],-q[2],q[3]])[:3]
def bind(bones):
    out={-1:([0,0,0,1],[0,0,0])}
    for e in bones:
        if e['parent'] not in out: continue
        q,t=out[e['parent']]
        v=struct.unpack_from('<7f',bytes.fromhex(e['bd']))
        out[e['i']]=mul(q,v[:4]),[x+y for x,y in zip(t,rot(q,v[4:]))]
    return {e['name'].lower():out[e['i']][1] for e in bones if e['i'] in out}
def apply(fr,delta,direction):
    a=Pose(*sum((fr[k] for k in joints+names),[]))
    before=a[:]
    assert lib.fit(a,direction,0)
    assert a[len(joints)*12:]==before[len(joints)*12:]
    largest=0
    for i,k in enumerate(joints):
        old=before[12*i:12*i+12]; new=a[12*i:12*i+12]
        assert old[:4]==new[:4] and old[7:]==new[7:]
        if k not in delta:
            assert math.dist(old[4:7],new[4:7])<=.165
            continue
        move=rot(old[:4],[old[8+j]*delta[k][j] for j in range(3)])
        rendered=[new[4+j]+move[j] for j in range(3)]
        largest=max(largest,math.dist(rendered,old[4:7]))
    return largest*1000
with tempfile.TemporaryDirectory() as d:
    dll=Path(d)/'points.so'
    subprocess.run(['clang++','-std=c++20','-O2','-shared','-fPIC','-I',str(src),'-x','c++','-','-o',str(dll)],input=shim.encode(),check=True)
    lib=ct.CDLL(str(dll));lib.fit.argtypes=[ct.POINTER(ct.c_float),ct.c_int,ct.c_int];lib.fit.restype=ct.c_bool
    lib.lod.restype=None
    lib.lod()
    print('PASS 120 changing pose buffers, right wrist 327/324 and phone 371/368')
    for mode in (1,-1):
        for case in range(10):
            a=Pose(*(ident*(len(joints)+len(names))))
            if case==3:a[12*(len(joints)-1)]=float('nan')
            old=bytes(a)
            assert lib.fit(a,0 if case==4 else mode,case)==(case==0)
            if case:assert bytes(a)==old
    print('PASS invalid, partial, stale mapping and missing anchor rejected atomically. Repeated poses stable.')
    if len(sys.argv)<2:sys.exit()
    home=Path(sys.argv[1])
    for actor,donor,clip,direction in [('jason','mandy','carry_a',1),('mandy','jason','carry_b',-1)]:
        read=lambda n:json.loads((home/'studio-data/raw'/('rawskel_'+n+'.json')).read_text())['bone']
        raw=read(actor)
        b={e['name'].lower():e for e in raw}
        rest=bind(read(donor))
        # Independently evaluate the source inverse bind on the destination
        # joint's rest origin from the actual parent chain.
        delta={}
        base=bind(raw)
        for k in joints:
            m=b[k]['m']
            if k in hands:
                x=rest[k]
                delta[k]=[m[12+i]+sum(m[4*j+i]*x[j] for j in range(3)) for i in range(3)]
            elif k.startswith('mh_') and 'wrist' in k or k.endswith('wrist01'):
                # Use the same virtual wrist point on each driver crossing
                # the join. Checking only the palm missed a live seam.
                w='skel_'+k.split('_')[1]+'_hand'
                d=[a-z for a,z in zip(rest[w],base[w])]
                delta[k]=[sum(m[4*j+i]*d[j] for j in range(3)) for i in range(3)]
        assert len(delta)==90
        fr={k:b[k]['g'][:] for k in joints+names}
        results=[apply(fr,delta,direction)]
        c=json.loads((home/'studio/data/clips'/(clip+'.json')).read_text())
        bones=json.loads((home/'studio/data/skeletons'/(actor+'.json')).read_text())['bones']
        for idx,qs in enumerate(c['q']):
            world={-1:([0,0,0,1],[0,0,0])}
            track=dict(zip(c['bones'],qs))
            for item in bones:
                q,p=world[item['parent']]; i=item['i']
                v=c['t'][str(i)][idx] if str(i) in c['t'] else item['t']
                world[i]=(mul(q,track.get(i,item['q'])),[x+y for x,y in zip(p,rot(q,v))])
                k=item['name'].lower()
                if k in fr:fr[k]=[*world[i][0],*world[i][1],0,1,1,1,1]
            for scale in (.9,1,1.142,1.25):
                for e in fr.values():e[8:11]=[scale]*3
                results.append(apply(fr,delta,direction))
        print(actor,'to',donor,'reference +',c['frames'],'carry frames x 4 scales. Simulated max joint error mm',max(results))
        assert max(results)<.01

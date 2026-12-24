// SixNG's uncompressed LOD0 GLBs already have model-space positions in bind pose.
import * as T from './three.js';
const post=async(name,data)=>{
    const r=await fetch(name,{method:'POST',body:data});
    if(!r.ok)throw Error(name+' HTTP '+r.status);
};
const started=performance.now();
const report={rendered:{A:0,B:0},failed:[],fallback:[],warnings:[]};
let renderer;
try {
    renderer=new T.WebGLRenderer({alpha:true,antialias:true,preserveDrawingBuffer:true});
} catch (error) {
    await post('error',JSON.stringify({error:'WebGL2 is unavailable. Check hardware acceleration in Edge or Chrome.'}));
    throw error;
}
renderer.setSize(384,384);
renderer.setClearColor(0,0);
const scene=new T.Scene();
scene.add(new T.HemisphereLight(0xfff7ed,0xcddafa,1.58));
for(const [x,y,z,c,i] of [[3,5,4,0xfff4e6,2.25],[-4,1,2,0xd0e0ff,1.1],[2,3,-4,0xd4e7ff,2.6]]){
    const l=new T.DirectionalLight(c,i);l.position.set(x,y,z);scene.add(l);
}
const camera=new T.OrthographicCamera(-1,1,1,-1,0.02,12);
const canvas=document.createElement('canvas');
canvas.width=canvas.height=192;
const ctx=canvas.getContext('2d',{willReadFrequently:true});
const V=T.Vector3;
async function getGLB(file){
    const raw=await (await fetch(file)).arrayBuffer();
    const dv=new DataView(raw);
    if(dv.getUint32(0,true)!==0x46546c67)throw Error('bad glb '+file);
    const n=dv.getUint32(12,true), doc=JSON.parse(new TextDecoder().decode(new Uint8Array(raw,20,n)));
    const attr=i=>{
        const a=doc.accessors[i],v=doc.bufferViews[a.bufferView];
        const type=({5120:Int8Array,5121:Uint8Array,5122:Int16Array,5123:Uint16Array,5125:Uint32Array,5126:Float32Array})[a.componentType];
        const k=({SCALAR:1,VEC2:2,VEC3:3,VEC4:4,MAT4:16})[a.type];
        if(v.byteStride&&v.byteStride!==k*type.BYTES_PER_ELEMENT)throw Error('interleaved GLB');
        const data=new type(raw,28+n+(v.byteOffset||0)+(a.byteOffset||0),k*a.count);
        return new T.BufferAttribute(data,k,!!a.normalized);
    };
    const bones=doc.skins?.[0]?.joints.map(i=>doc.nodes[i].name)||[];
    return {doc,attr,bones,file};
}
async function image(path){
    const r=await fetch(path);
    if(!r.ok)throw Error(path);
    const im=await createImageBitmap(await r.blob(),{colorSpaceConversion:'none',premultiplyAlpha:'none'});
    const tex=new T.Texture(im);
    tex.flipY=false;tex.colorSpace=T.SRGBColorSpace;tex.needsUpdate=true;
    return tex;
}
function clear(group){
    const textures=new Set();
    group.traverse(m=>{if(m.isMesh){m.geometry.dispose();m.material.dispose();if(m.material.map)textures.add(m.material.map)}});
    for(const t of textures){t.image.close();t.dispose()}
    group.removeFromParent();
}
function mask(mesh,hides){
    const {source,region,layer}=mesh.userData;
    if(!region||!source)return;
    const bits=hides.find(x=>x[0]===layer)?.[1];
    if(!bits){mesh.geometry.setIndex(source);return}
    const set=BigInt('0x'+bits);
    const hit=Array.from({length:256},(_,i)=>i>0&&!!(set&(1n<<BigInt(i-1))));
    const hidden=i=>hit[region.array[source.array[i]*region.itemSize]];
    const out=[];
    for(let i=0;i<source.count;i+=3){
        if(hidden(i)&&hidden(i+1)&&hidden(i+2))continue;
        out.push(source.array[i],source.array[i+1],source.array[i+2]);
    }
    mesh.geometry.setIndex(out);
}
async function make(glb,names,body=false,hair=false){
    const {doc,attr,bones,file}=glb;
    const group=new T.Group(),textures=new Map(),used=new Set();
    for(const m of doc.meshes){
        const name=m.name?.split('/')[0];
        if(hair && /^(beard|hair)_/.test(name) && !name.startsWith(hair+'_'))continue;
        if(!hair&&!Object.hasOwn(names,name))continue;
        for(const p of m.primitives){
            if((p.mode??4)!==4)continue;
            const a=p.attributes,g=new T.BufferGeometry();
            for(const [s,k] of [['POSITION','position'],['NORMAL','normal'],['TEXCOORD_0','uv'],['TEXCOORD_1','uv1'],['TEXCOORD_2','uv2'],['TEXCOORD_3','uv3']])
                if(s in a)g.setAttribute(k,attr(a[s]));
            if(p.indices!=null)g.setIndex(attr(p.indices));
            if(!g.attributes.normal)g.computeVertexNormals();
            for(let i=0;i<2;i++){
                if(!('JOINTS_'+i in a))continue;
                const js=attr(a['JOINTS_'+i]),ws=attr(a['WEIGHTS_'+i]);
                for(let k=0;k<js.array.length;k++)if(ws.array[k])used.add(bones[js.array[k]]);
            }
            const mat=doc.materials?.[p.material]||{},pbr=mat.pbrMetallicRoughness||{};
            const id=pbr.baseColorTexture?.index;
            const uri=doc.images?.[doc.textures?.[id]?.source]?.uri;
            let map=null;
            if(uri&&!body&&!hair){
                if(!textures.has(uri)){
                    const path=file.slice(0,file.lastIndexOf('/')+1)+uri.replaceAll('\\','/');
                    if(!/^[\w./-]+$/.test(path)||path.includes('..'))throw Error('bad texture path');
                    try{textures.set(uri,await image(path))}
                    catch{report.warnings.push([name,'missing texture',uri]);textures.set(uri,null)}
                }
                map=textures.get(uri);
                if(map)map.wrapS=map.wrapT=T.RepeatWrapping;
            }
            // Variant B is a matte, monochrome display form. No skin textures on the body.
            const material=new T.MeshStandardMaterial({map,side:T.DoubleSide,roughness:body?.86:.68,
                color:body?0x8c909c:hair?0x39251e:0xffffff,alphaTest:mat.alphaMode==='MASK'?.42:0});
            const mesh=new T.Mesh(g,material);
            const r=a._REGION??a.COLOR_1??a._COLOR1;
            mesh.userData={source:g.index,region:r==null?null:attr(r),layer:names[name]?.layer,slot:names[name]?.slot};
            group.add(mesh);
        }
    }
    if(!group.children.length)throw Error('empty mesh');
    group.userData.used=used;
    return group;
}
async function decals(group,row,job){
    const over=new T.Group();
    for(const id of row.style.decorations||[])for(const layer of job.decor[id]||[]){
        if(job.missing.includes(layer.hash))continue;
        const tex=await image('decals/'+layer.hash+'_m1.png');
        const mat=new T.MeshBasicMaterial({map:tex,transparent:true,depthWrite:false,side:T.DoubleSide,
            polygonOffset:true,polygonOffsetFactor:-1,polygonOffsetUnits:-1,opacity:layer.opacity});
        const transform=(m,u,v)=>[u*m[0][0]+v*m[1][0]+m[2][0],u*m[0][1]+v*m[1][1]+m[2][1]];
        for(const m of group.children){
            const g=m.geometry,uv=g.attributes['uv'+(layer.channel||'')]||g.attributes.uv;
            if(!uv)continue;
            // GUESS: SixNG retains record UV order. Clip the decal to its own projection.
            const attr=uv.clone();
            for(let i=0;i<uv.count;i++){
                const [u,v]=transform(layer.zone,uv.getX(i),uv.getY(i));
                attr.setXY(i,...transform(layer.uv,u,v));
            }
            const dg=new T.BufferGeometry();
            dg.setAttribute('position',g.attributes.position);dg.setAttribute('uv',attr);dg.setIndex(g.index);
            over.add(new T.Mesh(dg,mat));
        }
        mat.onBeforeCompile=s=>{s.fragmentShader=s.fragmentShader.replace('#include <map_fragment>',
            'if(any(lessThan(vMapUv,vec2(0.)))||any(greaterThan(vMapUv,vec2(1.)))) discard;\n#include <map_fragment>')};
    }
    return over;
}
function frame(row,group,form,head){
    const bb=new T.Box3().setFromObject(group,true);
    const center=bb.getCenter(new V()),size=bb.getSize(new V());
    const foot=row.slot==='feet',bottom=row.slot==='bottom';
    // Two small accessories can be far apart in bind pose. Fill the frame with one when separated.
    const wideHands=!form && ['gloves','ring','bracelet','watch'].includes(row.slot);
    if(((!form && row.slot==='ears') || wideHands) && size.x>2.5*Math.max(size.y,size.z)){
        const half=new T.Box3(),point=new V();
        for(const m of group.children){
            const a=m.geometry.attributes.position;
            for(let i=0;i<a.count;i++){
                point.fromBufferAttribute(a,i);
                if(point.x>center.x)half.expandByPoint(point);
            }
        }
        if(!half.isEmpty() && half.min.x>center.x+.15*size.x){
            half.getSize(size);half.getCenter(center);
        }
    }
    const detail=['watch','ring','neck','ears','bracelet'].includes(row.slot);
    let side=Math.max(size.x,size.y,size.z)*(detail?1.12:1.16);
    if(head&&form){
        for(const m of form.children)if(m.userData.slot==='head')bb.expandByObject(m,true);
        bb.getCenter(center);bb.getSize(size);
        side=Math.max(size.x,size.y,size.z,.29)*1.18;
    }else if(form){
        // GUESS: SixNG's player rigs have their origin at the pelvis. CARDS3 slot crops in metres.
        const crop={top:[row.body==='male'?.215:.17,.70],outer:[.185,.76],bottom:[-.43,1.16],feet:[-.82,.56],
            full:[-.08,2.02],hat:[.64,.53],helmet:[.64,.53],glasses:[.64,.36],mask:[.64,.42]}[row.slot];
        if(crop){center.y=crop[0];side=Math.max(side,crop[1])}
        else side=Math.max(side,.20);
    }
    if(!Number.isFinite(side)||side<.0005||side>6)throw Error('bad bounds');
    camera.left=camera.bottom=-side/2;camera.right=camera.top=side/2;
    camera.position.copy(center).add(new V(foot?.85:head?.36:.17,foot?.42:bottom?.03:.10,1).normalize().multiplyScalar(4));
    camera.lookAt(center);camera.updateProjectionMatrix();
    renderer.render(scene,camera);
    ctx.clearRect(0,0,192,192);ctx.drawImage(renderer.domElement,0,0,192,192);
    const p=ctx.getImageData(0,0,192,192).data;
    let count=0;
    for(let i=3;i<p.length;i+=4)if(p[i]>80)count++;
    if(count<60)throw Error('empty frame');
    return new Promise(resolve=>canvas.toBlob(resolve,'image/png'));
}
async function run(){
    const job=await (await fetch('job.json')).json();
    const forms={};
    for(const [body,parts] of Object.entries(job.base)){
        const glb=await getGLB(job.index[Object.keys(parts)[0]]);
        forms[body]=await make(glb,parts,true);
        forms[body].userData.bones=new Set(glb.bones);
    }
    let path,glb,last,group;
    for(const r of job.rows){
        const key=r.body+'/'+r.state+'/'+r.item,head=['hair','beard'].includes(r.slot);
        let over,tie;
        try{
            const file=r.file;
            if(file!==path){glb=await getGLB(file);path=file}
            if(file+r.drawable!==last){
                if(group)clear(group);
                group=null;last=null;
                group=await make(glb,{[r.drawable]:r},false,head?r.slot:false);last=file+r.drawable;
                scene.add(group);
            }
            // GUESS: tint the neutral fabric by sub-material zero when the store lists a layered preset.
            const rgb=r.style.preset_colours?.find(c=>c)||r.style.colour?.slice(1);
            if(!head&&!r.tinted)for(const m of group.children){
                m.material.color.setRGB(...(rgb||[235,235,235]).map(c=>c/255),T.SRGBColorSpace);
                if(m.material.map && rgb)m.material.color.multiplyScalar(1.6);
            }
            over=await decals(group,r,job);scene.add(over);
            if(r.accessories?.length){
                const doc=await getGLB(file.slice(0,file.lastIndexOf('/')+1)+'parts.glb');
                const available=new Set(doc.doc.meshes.map(m=>m.name.split('/')[0]));
                const acc=r.accessories.find(a=>available.has(a.drawable));
                if(acc){
                    tie=await make(doc,{[acc.drawable]:acc});
                    const color=acc.style.preset_colours?.find(c=>c);
                    if(color)for(const m of tie.children)m.material.color.setRGB(...color.map(c=>c/255),T.SRGBColorSpace);
                    scene.add(tie);
                }
            }
            // GUESS: some unisex catalogue entries still ship a single rig. Keep the item key on
            // both pages but show the native head instead of a detached groom on the opposite rig.
            const nativeBody=r.drawable.includes('_fr1_')?'female':r.drawable.includes('_mr1_')?'male':r.body;
            let form=forms[head && job.scope!=='npc'?nativeBody:r.body];
            const missing=form?[...group.userData.used].filter(b=>!form.userData.bones.has(b)):[];
            if(job.scope==='npc'){
                // GUESS: require a matching player rig and full weighted bone-name coverage.
                // No bone grafts, retargeting or alternate-body substitution in this path.
                const why=!form?'other':nativeBody!==r.body?'different rig':!group.userData.used.size?
                    'no weighted joints':missing.length?'missing weighted joints':null;
                if(why){
                    report.fallback.push({key,reason:why,missing:missing.length});form=null;
                }
            }
            let alone;
            for(const variant of job.variant==='both'?['A','B']:[job.variant]){
                const body=(variant==='B'||(head&&job.scope!=='npc'))?form:null;
                if(body){
                    for(const m of body.children){
                        m.visible=!head||['head','eyes','teeth'].includes(m.userData.slot);
                        mask(m,r.hides);
                    }
                    scene.add(body);
                }
                try{
                    const blob=(!body && alone) || await frame(r,group,body,head);
                    if(!body)alone=blob;
                    await post(variant+'/'+key+'.png',blob);report.rendered[variant]++;
                }finally{body?.removeFromParent()}
            }
        }catch(e){report.failed.push([key,String(e)]);if(report.failed.length===20&&!report.rendered.A&&!report.rendered.B)throw e}
        finally{if(over)clear(over);if(tie)clear(tie)}
    }
    report.seconds=(performance.now()-started)/1000;
    await post('complete',JSON.stringify(report));
}
run().catch(e=>post('error',JSON.stringify({error:e.stack,report})));

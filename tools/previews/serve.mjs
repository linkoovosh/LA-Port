// One isolated headless browser. Serve only generated data and this renderer on loopback.
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import {spawn} from 'node:child_process';
import {randomUUID} from 'node:crypto';
import {fileURLToPath} from 'node:url';
import {closeBrowser,exitedBadly,waitForRender} from './browser_lifecycle.mjs';
const here=path.dirname(fileURLToPath(import.meta.url));
const [browser,three,dir='cards',variant='both',limit='0',scope='story',mode='default']=process.argv.slice(2);
const root=path.resolve(dir);
const dataDir='';
const dataset=scope==='npc'?dataDir+'npc-map.json':'map.json';
const meshes=scope==='npc'?dataDir+'npc-glb':'glb';
const read=p=>JSON.parse(fs.readFileSync(p));
const index=read(meshes+'/index.json');
if(scope==='npc')Object.assign(index,read('glb/index.json'));
if(scope!=='npc'&&fs.existsSync('extras/index.json'))Object.assign(index,read('extras/index.json'));
const prefix=scope==='npc'?dataDir+'npc-':'';
const tints=fs.existsSync(prefix+'tints/index.json')?read(prefix+'tints/index.json'):{};
const rows=Object.values(read(dataset));
for(const x of rows){
    const k=x.body+':'+x.item+':'+x.state;
    x.file=tints[k]||index[x.asset||x.drawable];
    x.tinted=!!tints[k]&&!(scope==='npc'&&x.style.preset_colours?.length);
}
const todo=rows.filter(x=>x.file)
    .sort((a,b)=>a.file.localeCompare(b.file)||a.drawable.localeCompare(b.drawable));
if(!todo.length)throw Error('no exported cards');
const route='/'+randomUUID()+'/';
const profile=fs.mkdtempSync(path.resolve('edge-'));
fs.mkdirSync(root,{recursive:true});
const log=(...a)=>console.log(new Date().toISOString(),...a);
let done=false,err=false,last=Date.now(),writes=0,started=false;
const server=http.createServer(async(req,res)=>{
    const finish=(code,data='')=>{res.writeHead(code);res.end(data)};
    try{
        if(!req.url.startsWith(route)||req.headers.host!=='127.0.0.1:'+server.address().port)return finish(404);
        last=Date.now();
        let key=req.url.slice(route.length);
        if(req.method==='POST'){
            if(req.headers.origin!=='http://'+req.headers.host)return finish(403);
            let chunks=[],len=0;
            for await(const data of req){if((len+=data.length)>8e6)return finish(413);chunks.push(data)}
            const data=Buffer.concat(chunks);
            if(key==='complete'||key==='error'){
                fs.writeFileSync(path.join(root,key+'.json'),data);
                done=true;err=key==='error';
                log(key,writes,data.toString().slice(0,300));
            }else if(/^([AB])\/(female|male|other)\/[0-9a-f]{8}\/[0-9a-f]{8}\.png$/.test(key)){
                if(data.length<32||data.readUInt32BE(0)!==0x89504e47)return finish(400);
                const dst=path.join(root,key);
                fs.mkdirSync(path.dirname(dst),{recursive:true});
                fs.writeFileSync(dst,data,{flag:'wx'});
                if(++writes%250===0)log(writes,key);
            }else return finish(404);
            return finish(200);
        }
        if(!key){
            res.setHeader('Content-Type','text/html');
            res.setHeader('Content-Security-Policy',"default-src 'self'; img-src 'self' blob:; object-src 'none'");
            return finish(200,'<!doctype html><script type="module" src="render.mjs"></script>');
        }
        if(key==='job.json'){
            started=true;
            return finish(200,JSON.stringify({rows:todo.slice(0,+limit||todo.length),
                index,base:scope==='story'&&todo.some(x=>['hair','beard'].includes(x.slot))?read('base.json'):{},decor:read(prefix+'decor.json'),variant,scope,missing:read(prefix+'missing-decals.json')}));
        }
        let file;
        if(key==='render.mjs'||key==='three.js'){
            res.setHeader('Content-Type','text/javascript');
            file=key==='three.js'?three:path.join(here,key);
        }else if(/^(?:npc-glb|glb|extras|tints|npc-tints|extra-glb|extra-tints)\/[a-f0-9]{16}\/[a-z0-9_./-]+\.(?:glb|png)$/i.test(key)||/^decals\/[a-f0-9]{16}_m1.png$/.test(key)){
            if(key.includes('..'))return finish(400);
            if(key.endsWith('.png'))res.setHeader('Content-Type','image/png');
            file=key;
        }else return finish(404);
        if(!fs.existsSync(file))return finish(404);
        fs.createReadStream(file).on('error',()=>res.destroy()).pipe(res);
    }catch(e){log(e.message);finish(500)}
});
await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve));
const child=spawn(browser,['--headless=new','--no-first-run','--no-default-browser-check','--disable-sync',
    ...(mode==='software'?['--use-gl=angle','--use-angle=swiftshader']:[]),
    '--disable-background-networking','--disable-extensions','--disable-component-update','--disable-background-timer-throttling',
    '--no-proxy-server','--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1',
    '--user-data-dir='+profile,'--remote-debugging-port=0','--remote-debugging-address=127.0.0.1',
    'http://127.0.0.1:'+server.address().port+route],{windowsHide:true,stdio:'ignore'});
let launchError;
child.once('error',e=>{launchError=e});
const running=()=>!launchError&&child.exitCode===null&&child.signalCode===null;
log('browser',child.pid,mode,'available',todo.length,'total',rows.length);
try {
    // A clean exit of the first browser process can be a hand-off to another one (#81): wait for the renderer.
    await waitForRender({child,isDone:()=>done,launchFailed:()=>!!launchError,getLastActivity:()=>last,
        timeoutMs:()=>started?120000:30000});
    if(launchError)throw Error('Browser launch failed: '+launchError.code);
    if(!done)throw Error(exitedBadly(child)?'Browser exited before completion: '+(child.signalCode??child.exitCode):
        started?'No renderer progress for 120 seconds':'Browser did not start the local renderer within 30 seconds');
    if(err||!writes)throw Error('No complete preview batch');
}finally{
    server.close();
    // Close the browser through its own DevTools endpoint, wherever it runs now, before its profile is left behind.
    try{
        if(!await closeBrowser(profile)&&running())child.kill();
    }catch(e){
        if(running())child.kill();
        throw e;
    }
}

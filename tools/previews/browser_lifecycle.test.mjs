// node --test tools/previews/browser_lifecycle.test.mjs (#81, from PR #90 by gabriel-laurino)
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import {closeBrowser,exitedBadly,waitForRender} from './browser_lifecycle.mjs';

const clock=()=>{const c={now:0};c.sleep=async ms=>{c.now+=ms;c.tick?.();};return c;};

test('waits for the renderer after a successful browser launcher exit', async()=>{
    const c=clock();let done=false;c.tick=()=>{done=c.now>=2;};
    await waitForRender({child:{exitCode:0,signalCode:null},isDone:()=>done,getLastActivity:()=>0,
        timeoutMs:()=>20,pollMs:1,now:()=>c.now,sleep:c.sleep});
    assert.equal(done,true);
    assert.equal(c.now,2);
});

test('stops at once when the browser exits unsuccessfully or by a signal, or fails to launch', async()=>{
    for(const child of [{exitCode:1,signalCode:null},{exitCode:null,signalCode:'SIGKILL'}]){
        const c=clock();
        await waitForRender({child,isDone:()=>false,getLastActivity:()=>0,now:()=>c.now,sleep:c.sleep});
        assert.equal(c.now,0);
        assert.equal(exitedBadly(child),true);
    }
    const c=clock();
    await waitForRender({child:{exitCode:null,signalCode:null},isDone:()=>false,launchFailed:()=>true,
        getLastActivity:()=>0,now:()=>c.now,sleep:c.sleep});
    assert.equal(c.now,0);
    assert.equal(exitedBadly({exitCode:0,signalCode:null}),false);
    assert.equal(exitedBadly({exitCode:null,signalCode:null}),false);
});

test('keeps the inactivity timeouts when the launcher exited successfully', async()=>{
    for(const [started,limit] of [[false,30000],[true,120000]]){
        const c=clock();
        await waitForRender({child:{exitCode:0,signalCode:null},isDone:()=>false,getLastActivity:()=>0,
            timeoutMs:()=>started?120000:30000,now:()=>c.now,sleep:c.sleep});
        assert.equal(c.now,limit);
    }
});

test('closes the browser by its DevTools endpoint after the launcher exits', async t=>{
    const profile=fs.mkdtempSync(path.join(os.tmpdir(),'modmee-browser-lifecycle-'));
    t.after(()=>fs.rmSync(profile,{recursive:true,force:true}));
    fs.writeFileSync(path.join(profile,'DevToolsActivePort'),'9222\n/devtools/browser/test-id\n');
    let url,command;
    class FakeWebSocket {
        constructor(value){url=value;queueMicrotask(()=>this.onopen?.());}
        send(value){command=JSON.parse(value);queueMicrotask(()=>this.onclose?.());}
        close(){}
    }
    let checks=0,sleeps=0;
    assert.equal(await closeBrowser(profile,{
        WebSocketImpl:FakeWebSocket,
        portIsOpen:async()=>++checks<3,
        sleep:async()=>{sleeps++;},
    }),true);
    assert.equal(url,'ws://127.0.0.1:9222/devtools/browser/test-id');
    assert.equal(command.method,'Browser.close');
    assert.equal(checks,3);
    assert.equal(sleeps,2);
    assert.equal(fs.existsSync(profile),false);
});

test('leaves a profile without a DevTools port alone and refuses a bad one', async t=>{
    const profile=fs.mkdtempSync(path.join(os.tmpdir(),'modmee-browser-lifecycle-'));
    t.after(()=>fs.rmSync(profile,{recursive:true,force:true}));
    class NoSocket {constructor(){throw Error('no connection expected');}}
    assert.equal(await closeBrowser(profile,{WebSocketImpl:NoSocket}),false);
    assert.equal(fs.existsSync(profile),true);
    for(const text of ['0\n/devtools/browser/x\n','70000\n/devtools/browser/x\n','9222\nhttp://example.invalid/\n','abc\n/x\n']){
        fs.writeFileSync(path.join(profile,'DevToolsActivePort'),text);
        await assert.rejects(closeBrowser(profile,{WebSocketImpl:NoSocket}),/invalid DevToolsActivePort/);
    }
    assert.equal(fs.existsSync(profile),true);
});

test('a browser that keeps its DevTools port open is reported, not waited on forever', async t=>{
    const profile=fs.mkdtempSync(path.join(os.tmpdir(),'modmee-browser-lifecycle-'));
    t.after(()=>fs.rmSync(profile,{recursive:true,force:true}));
    fs.writeFileSync(path.join(profile,'DevToolsActivePort'),'9222\n/devtools/browser/test-id\n');
    class FakeWebSocket {
        constructor(){queueMicrotask(()=>this.onopen?.());}
        send(){queueMicrotask(()=>this.onclose?.());}
        close(){}
    }
    const c=clock();
    await assert.rejects(closeBrowser(profile,{WebSocketImpl:FakeWebSocket,timeoutMs:1000,now:()=>c.now,
        sleep:c.sleep,portIsOpen:async()=>true}),/did not stop listening/);
    assert.equal(fs.existsSync(profile),true);
});

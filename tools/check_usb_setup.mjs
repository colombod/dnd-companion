import test from "node:test";
import assert from "node:assert/strict";
import {findDials, openSetup} from "../usb/setup-port.mjs";

const identity={board:"waveshare-esp32-s3-knob-touch-lcd-1.8",protocol:1,dial:"6AF104",version:"0.1.9",build:"abc123abc"};
function fixture(handler) {
  let source;
  const requests=[];
  return {
    requests,
    async open({baudRate}) {
      assert.equal(baudRate,115200);
      this.readable=new ReadableStream({start(c){source=c;}});
      this.writable=new WritableStream({write(bytes){
        const line=new TextDecoder().decode(bytes);
        if(line==="HAPTIC\n"){
          requests.push({op:"locate"});
          source.enqueue(new TextEncoder().encode("HAPTIC acknowledged=1\n"));
          return;
        }
        assert.match(line,/^DIALCFG .*\n$/);
        const req=JSON.parse(line.slice(8));requests.push(req);
        const data=handler(req);if (data==null) return;
        const reply=new TextEncoder().encode("TOUCH 17,82\nDIALCFG 0 {}\nDIALCFG "+req.seq+" "+JSON.stringify(data)+"\n");
        source.enqueue(reply.slice(0,28));source.enqueue(reply.slice(28));
      }});
    },
    async close(){assert(!this.readable.locked && !this.writable.locked);this.closed=true;},
    unplug(){source.close();}
  };
}
test("discovery releases two matching dials and skips busy, silent and unrelated ports", async () => {
  const dial = id => fixture(() => ({...identity,dial:id}));
  const first = dial("A12345"), second = dial("B12345"), silent = fixture(() => null);
  const busy = {async open(){throw Error("Port in use");}};
  const other = {getInfo:() => ({usbVendorId:1}), async open(){assert.fail("unrelated port opened");}};
  for (const p of [first, second, silent, busy]) p.getInfo = () => ({usbVendorId:0x303a,usbProductId:0x1001});
  const results = await findDials([first,silent,busy,other,second], 20);
  assert.deepEqual(results.map(r => r.identity.dial), ["A12345","B12345"]);
  for (const p of [first,second,silent]) {
    assert.equal(p.closed,true);
    assert.deepEqual(p.requests.map(r => r.op),["hello"]);
  }
});

test("identifies the selected dial, matches split replies and serializes simultaneous requests",async()=>{
  const port=fixture(r=>r.op==="hello"?identity:r.op==="status"?{library:[["Lúna"]]}:{});
  const session=await openSetup(port);assert.deepEqual(session.identity,identity);
  const [status]=await Promise.all([session.request("status"),session.request("save",{ssid:"Table",pass:"a\n\"b"})]);
  assert.equal(status.library[0][0],"Lúna"); assert.equal(port.requests[2].pass,'a\n"b');
  await assert.rejects(session.request("add",{link:"x".repeat(4100)}),/fewer/);
  await session.close();assert.equal(port.closed,true);
});
test("old firmware, wrong board and unknown protocol close without a configuration write",async()=>{
  for(const reply of [null,{...identity,board:"other"},{...identity,protocol:2}]){
    const port=fixture(()=>reply);
    await assert.rejects(openSetup(port,undefined,15));
    assert.deepEqual(port.requests.map(r=>r.op),["hello"]);assert.equal(port.closed,true);
  }
});
test("a device rejection stays in session and an unplugged write is never replayed",async()=>{
  const port=fixture(r=>r.op==="hello"?identity:r.op==="forget"?{error:"Could not save"}:null);
  const session=await openSetup(port);
  await assert.rejects(session.request("forget",{ssid:"Table"}),/Could not save/);
  const lost=session.request("save",{ssid:"Table",pass:"test-only"});
  await new Promise(r=>setTimeout(r,5));port.unplug();
  await assert.rejects(lost,/Reconnect/);await session.close();
  assert.deepEqual(port.requests.map(r=>r.op),["hello","forget","save"]);
});

test("locate pulses the identified dial without a settings mutation",async()=>{
  const port=fixture(r=>r.op==="hello"?identity:{});
  const session=await openSetup(port);
  assert.deepEqual(await session.request("locate"),{acknowledged:true});
  await session.close();
  assert.deepEqual(port.requests.map(r=>r.op),["hello","locate"]);
});

import {usbSettingsApi} from "../usb/settings-api.mjs";
function artSession(handler) {
  const calls = [];
  return {identity:{artwork:1}, calls, async request(op, fields) {
    calls.push([op, fields]);
    return handler(op, fields);
  }};
}
function sendImage(api, bytes) {
  const body = new FormData();
  body.append("image",new Blob([bytes],{type:"image/jpeg"}),"background.jpg");
  return api("/avatar?id=17&kind=background&source=0",{method:"POST",body});
}

test("art upload is bounded and waits for every offset before committing the selected layer",async()=>{
  const input=Uint8Array.from({length:40960},(_,i)=>i%239), output=[];
  const session=artSession((op,f)=>{
    if(op==="art.begin"){assert.equal(f.id,17);assert.equal(f.kind,"background");assert.equal(f.size,input.length);return {token:256};}
    assert.equal(f.token,256);
    if(op==="art.part"){assert.equal(f.offset,output.length);assert(f.data.length<=160);output.push(...Buffer.from(f.data,"base64"));return {received:output.length};}
    assert.equal(op,"art.finish");return {};
  });
  const api=usbSettingsApi(session);
  assert.equal((await sendImage(api,input)).status,200);
  assert.deepEqual(Uint8Array.from(output),input);
  assert.equal(session.calls[0][1].hash,input.reduce((h,v)=>Math.imul(h^v,16777619)>>>0,2166136261));
  assert.equal((await sendImage(api,new Uint8Array(40961))).status,409);
  assert.equal(session.calls.filter(([op])=>op==="art.begin").length,1);
});
test("interrupted image does not finish and cannot write through a later session",async()=>{
  const session=artSession(op=>op==="art.begin"?{token:12}:{received:13});
  const api=usbSettingsApi(session);
  assert.equal((await sendImage(api,new Uint8Array(251))).status,409);
  assert.deepEqual(session.calls.map(([op])=>op),["art.begin","art.part","art.cancel"]);
  delete session.identity.artwork;
  assert.equal((await sendImage(api,new Uint8Array(251))).status,409);
  assert.equal(session.calls.length,3);
});
test("linked icon requests bind the character and current source; reset stays on its character",async()=>{
  const session=artSession((op,f)=>{
    assert.equal(f.id,17);
    if(op==="art.reset")return {};
    assert.equal(f.source,123);
    if(!Object.hasOwn(f,"offset"))return {pending:true};
    return {size:3,data:"AAEC"};
  });
  const api=usbSettingsApi(session);
  assert.equal((await api("/avatar/source?id=17&source=123")).status,202);
  assert.deepEqual(new Uint8Array(await (await api("/avatar/source?id=17&source=123&offset=0")).arrayBuffer()),Uint8Array.of(0,1,2));
  assert.equal((await api("/avatar/reset",{method:"POST",body:new URLSearchParams({id:"17"})})).status,200);
});

test("custom portraits use the portrait layer and 12 KiB limit, and restore never resets the background",async()=>{
  const session=artSession((op,fields)=>{
    if (op==="art.begin") {assert.equal(fields.kind,"portrait");assert.equal(fields.id,17);return {token:1};}
    if (op==="art.part") return {received:fields.offset+Buffer.from(fields.data,"base64").length};
    return {};
  });
  const api=usbSettingsApi(session);
  const portrait=size=>{
    const body=new FormData();
    body.append("image",new Blob([new Uint8Array(size)]));
    return api("/avatar?id=17&kind=portrait",{method:"POST",body});
  };
  const restore=()=>api("/avatar/restore-portrait",{method:"POST",body:new URLSearchParams({id:"17"})});
  assert.equal((await portrait(20)).status,409);
  assert.equal((await restore()).status,409);
  assert.equal(session.calls.length,0);
  session.identity.portraitEditing=true;
  assert.equal((await portrait(12289)).status,409);
  assert.equal((await portrait(12288)).status,200);
  assert.equal((await restore()).status,200);
  assert.deepEqual(session.calls.at(-1),["art.restorePortrait",{id:17}]);
  assert(!session.calls.some(([op])=>op==="art.reset"));
});

test("reading a saved crop checks the selected character, layer and snapshot across chunks",async()=>{
  const input=Uint8Array.from({length:3400},(_,i)=>i%251);
  let changed=false;
  const session=artSession((op,f)=>{
    assert.equal(op,"art.saved");assert.equal(f.id,15);assert.equal(f.kind,"background");
    if (f.offset) assert.equal(f.token,6);
    return {size:input.length,token:changed && f.offset?7:6,offset:f.offset,
      data:Buffer.from(input.subarray(f.offset,f.offset+1536)).toString("base64")};
  });
  session.identity.portraitEditing=true;
  const api=usbSettingsApi(session);
  const read=()=>api("/avatar/saved?id=15&kind=background");
  const response=await read();assert.equal(response.headers.get("content-type"),"image/jpeg");
  assert.deepEqual(new Uint8Array(await response.arrayBuffer()),input);
  changed=true;assert.equal((await read()).status,409);
  assert.equal((await api("/avatar/saved?id=15&kind=unrecognized")).status,409);
});

test("simultaneous character previews finish their snapshots before an upload starts", async () => {
  const payload = Buffer.alloc(1537, 48);
  const session = artSession((op, fields) => {
    if (op === "art.saved") {
      if (fields.offset) assert.equal(fields.token, fields.id);
      return {token:fields.id, size:payload.length, offset:fields.offset,
        data:payload.subarray(fields.offset, fields.offset + 1536).toString("base64")};
    }
    if (op === "art.begin") return {token:45};
    if (op === "art.part") return {received:1};
    assert.equal(op, "art.finish");
    return {};
  });
  session.identity.portraitEditing = true;
  const api = usbSettingsApi(session);
  const form = new FormData();
  form.set("image", new Blob(["x"]));
  const [icon, background, upload] = await Promise.all([
    api("/avatar/saved?id=17&kind=icon"),
    api("/avatar/saved?id=18&kind=background"),
    api("/avatar?id=18&kind=portrait", {method:"POST", body:form}),
  ]);
  for (const response of [icon, background]) {
    assert.equal(response.status, 200);
    assert.deepEqual(Buffer.from(await response.arrayBuffer()), payload);
  }
  assert.equal(upload.status, 200);
  assert.deepEqual(session.calls.map(([op, fields]) => [op, fields.id]), [
    ["art.saved",17], ["art.saved",17], ["art.saved",18], ["art.saved",18],
    ["art.begin",18], ["art.part",undefined], ["art.finish",undefined],
  ]);
});

test("the shipped setup page reads characters only after Use on the matched dial", async t => {
  const {resolve} = await import("node:path");
  const {pathToFileURL} = await import("node:url");
  const first = fixture(() => ({...identity,dial:"A12345"}));
  let secondCode = "B12345";
  const second = fixture(r => r.op === "hello" ? {...identity,dial:secondCode} : {error:"status requested"});
  for (const port of [first, second]) port.getInfo = () => ({usbVendorId:0x303a,usbProductId:0x1001});
  const serial = new EventTarget();
  serial.getPorts = async () => [first,second];
  serial.requestPort = async () => second;
  const elements = new Map();
  function element() {
    return {children:[], hidden:true, focus(){}, append(...nodes){this.children.push(...nodes);},
      replaceChildren(){this.children=[];}, get firstElementChild(){return this.children[0];}};
  }
  const doc = {documentElement:{}, querySelectorAll:()=>[], createElement:element, getElementById(id){
    if (!elements.has(id)) elements.set(id,element());
    return elements.get(id);
  }};
  for (const [name,value] of Object.entries({document:doc,window:{isSecureContext:true},navigator:{serial,language:"en"}})) {
    const previous = Object.getOwnPropertyDescriptor(globalThis,name);
    Object.defineProperty(globalThis,name,{value,configurable:true});
    t.after(()=>{if(previous) Object.defineProperty(globalThis,name,previous);else delete globalThis[name];});
  }
  const get = doc.getElementById;
  const site = process.env.COMPANION_USB_SITE || ".build/usb-site";
  await import(pathToFileURL(resolve(site,"setup.mjs")).href);
  await get("open").onclick();
  assert.equal(get("found").children.length,2);
  const stale = get("found").children[1];
  secondCode="C12345";
  await stale.onclick();
  assert.equal(get("match").hidden,true);
  assert.match(get("identity").textContent,/changed/);
  await get("open").onclick();
  await get("found").children[1].onclick();
  assert.match(get("identity").textContent,/C12345/);
  assert.equal(get("match").hidden,false);
  await get("pulse").onclick();
  assert.deepEqual(second.requests.map(r=>r.op),["hello","hello","hello","hello","locate"]);
  assert.deepEqual(first.requests.map(r=>r.op),["hello","hello"]);
  assert.equal(get("settings").hidden,true);
  await get("use").onclick();
  assert.equal(second.requests.at(-1).op,"status");
  await get("close").onclick();
  assert.equal(get("match").hidden,true);
});

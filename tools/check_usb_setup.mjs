import test from "node:test";
import assert from "node:assert/strict";
import {openSetup} from "../usb/setup-port.mjs";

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

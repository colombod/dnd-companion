import test from "node:test";
import assert from "node:assert/strict";
import {readFile} from "node:fs/promises";
import {resolve} from "node:path";
import {createHash} from "node:crypto";
import {identifyFactory,backupFactory,writeFactory,verifyLatest,flashBytes} from "../usb/factory.mjs";

const md5=b=>createHash("md5").update(b).digest("hex");
const mac="AA:01:02:03:04:05";
const expected=[[0,0x8000,"ecb8288adff76667d7ba73e1dff7bf80"],[0x8000,0x1000,"3006f87deb1c13b5492810cc026a608f"],[0x10000,0x300000,"4c984e6227b5a67ebf97affb4c3d9f3d"],[0xe000,0x2000,"11c30a9ae56317cafe1c25ac18da9f41"],[0x310000,0x300000,"498e23c82ca78a4bcd7ba88e5243b6fc"]];

function device(opts={}) {
  const memory=opts.image || Buffer.alloc(flashBytes,0xff);
  return {
    memory, writes:[],reads:0,IS_STUB:false,
    chip:{CHIP_NAME:opts.chip||"ESP32-S3",readMac:async()=>opts.mac||mac},
    async getSecurityInfo(){return {flashCryptCnt:opts.encrypted?1:0,parsedFlags:{SECURE_BOOT_EN:false,SECURE_DOWNLOAD_ENABLE:false}};},
    async flashSpiAttach(){},async detectFlashSize(){return opts.size||"16MB";},
    async checkCommand(label,op,payload) {
      if(op===0x0b)return 0;
      const v=new DataView(payload.buffer),at=v.getUint32(0,true),len=v.getUint32(4,true);
      if(op===0x0e){
        assert.equal(len,64);const data=Uint8Array.from(memory.subarray(at,at+len));
        if(opts.corrupt && at===0 && this.reads>0)data[0]^=1;
        this.reads+=len;return data;
      }
      assert.equal(op,0x13);
      const row=expected.find(([a,l])=>a===at&&l===len);
      let value = md5(memory.subarray(at,at+len));
      if (!opts.image && row && !this.writes.includes(at)) value = opts.bad===at ? "0".repeat(32) : row[2];
      return new TextEncoder().encode(value);
    },
    async writeFlash({fileArray,eraseAll}){
      assert.equal(eraseAll,false);const [{address,data}]=fileArray;
      this.writes.push(address);memory.set(data,address);
    }
  };
}

test("wrong board, flash capacity, encryption, chip identity and non-factory firmware stop before writing",async()=>{
  for(const opt of [{chip:"ESP32"},{size:"8MB"},{encrypted:true},{mac:"11:22:33:44:55:66"},...expected.map(([bad])=>({bad}))]){
    const dev=device(opt);await assert.rejects(identifyFactory(dev,mac));assert.deepEqual(dev.writes,[]);
  }
});
test("a mismatched recovery read stops before installation",async()=>{
  const dev=device({corrupt:true});dev.memory[0]=0;await assert.rejects(backupFactory(dev,mac,()=>{}),/reads differ/);assert.deepEqual(dev.writes,[]);
});
test("built release kit writes verified ranges only and preserves NVS, filesystem and second slot",async()=>{
  const firmware = resolve(process.env.COMPANION_USB_SITE || ".build/usb-site", "firmware");
  const parts=await Promise.all(["app","partitions","selector","bootloader"].map(n=>readFile(resolve(firmware,n+".bin"))));
  const image=process.env.FACTORY_FIXTURE?await readFile(process.env.FACTORY_FIXTURE):undefined;
  const dev=device({image}),before=Buffer.from(dev.memory);
  if(image){const saved=await backupFactory(dev,mac,()=>{});assert.deepEqual(Buffer.from(saved.bytes),before);dev.IS_STUB=false;}
  const {sha256,md5:appMd5,size,version,buildId}=JSON.parse(await readFile(resolve(firmware,"release.json"),"utf8"));
  const release={version,sha256,size,md5:appMd5,buildId};
  assert.equal(parts[0].subarray(176,208).toString("hex").slice(0,9),buildId);
  const bad=parts.map(p=>p.slice());bad[0]=Buffer.from(parts[0]);bad[0][8]^=1;
  await assert.rejects(writeFactory(dev,mac,bad,()=>{},release));assert.deepEqual(dev.writes,[]);
  const originalHash = md5(before);
  dev.memory[0x9001] ^= 1;
  await assert.rejects(writeFactory(dev,mac,parts,()=>{},release,originalHash), /since the recovery backup/);
  assert.deepEqual(dev.writes, []);
  dev.memory[0x9001] ^= 1;
  await writeFactory(dev,mac,parts,()=>{},release,originalHash);
  assert.deepEqual(dev.writes,[0x10000,0x8000,0xe000,0]);
  for(const [a,b] of [[0x9000,0xe000],[0x310000,flashBytes]])assert.deepEqual(dev.memory.subarray(a,b),before.subarray(a,b));
});

test("a cached installer cannot flash a superseded release or mismatched asset",async t=>{
  const tag="v1.2.3";
  const release={version:"1.2.3",sha256:"a".repeat(64),kitSha256:"b".repeat(64)};
  const assets=[
    {name:"first-usb-1.2.3.zip",digest:"sha256:"+release.kitSha256},
    {name:"waveshare-esp32-s3-knob-touch-lcd-1.8.bin",digest:"sha256:"+release.sha256},
  ];
  let published={tag_name:tag,draft:false,prerelease:false,assets};
  t.mock.method(globalThis,"fetch",async (url,options)=>{
    assert.equal(url,"https://api.github.com/repos/colombod/dnd-companion/releases/latest");
    assert.equal(options.cache,"no-store");
    return {ok:true,json:async()=>published};
  });
  await verifyLatest(release);
  for(const patch of [{tag_name:"v1.2.4"},{draft:true},{prerelease:true},{assets:assets.slice(1)}]){
    published={tag_name:tag,draft:false,prerelease:false,assets,...patch};
    await assert.rejects(verifyLatest(release),/latest release and the USB kit differ/);
  }
});

test("a factory dial can return with a new Chrome port handle while another ESP stays connected", async () => {
  const {factoryControls} = await import("../usb/factory-ui.mjs");
  const elements = new Map();
  const prior = globalThis.document;
  globalThis.document = {getElementById(id) {
    if (!elements.has(id)) elements.set(id, {});
    return elements.get(id);
  }};
  try {
    const port = () => ({getInfo: () => ({usbVendorId:0x303a, usbProductId:0x1001})});
    const original = port(), neighbor = port(), returned = port();
    let heading, inspected;
    const controls = factoryControls({
      choose: {},
      connectedPorts:async () => [neighbor, returned],
      show(title) { heading = title; },
      async withRom(selected) { inspected = selected; return mac; },
    });
    controls.begin(original, [original, neighbor]);
    assert.equal(controls.lost(neighbor), false);
    assert.equal(controls.lost(original), true);
    assert.equal(controls.reconnect(neighbor), true);
    assert.equal(heading, "Device did not match");
    assert.equal(inspected, undefined);
    await controls.arrived(returned);
    assert.equal(heading, "Cable identified");
    await elements.get("hardware").onclick();
    assert.equal(inspected, returned);
    assert.equal(heading, "Save a recovery copy");
    controls.begin(original, [original, neighbor]);
    controls.lost(original);
    await controls.arrived(returned);
    await controls.arrived(port());
    assert.equal(heading, "Repeat the cable check");
    assert.equal(elements.get("hardware").hidden, true);
  } finally {
    if (prior === undefined) delete globalThis.document;
    else globalThis.document = prior;
  }
});

test("factory backup uses one file picker, verifies the saved bytes, and supports Downloads", async t => {
  const {factoryControls} = await import("../usb/factory-ui.mjs");
  const release = {version:"0.1.10", buildId:"123456789", size:1024, md5:"0".repeat(32),
    sha256:"a".repeat(64), kitSha256:"b".repeat(64)};
  const dev = device();
  let picker, headings, contents, opened, saves, aborts, failRelease, downloaded, nodes;
  let mode, earliestPicker;
  const port = {getInfo: () => ({usbVendorId:0x303a, usbProductId:0x1001})};
  const oldDocument = globalThis.document;
  const oldPicker = globalThis.showSaveFilePicker;
  t.after(() => {
    if (oldDocument) globalThis.document = oldDocument; else delete globalThis.document;
    if (oldPicker) globalThis.showSaveFilePicker = oldPicker; else delete globalThis.showSaveFilePicker;
  });
  t.mock.method(globalThis, "fetch", async () => ({ok:!failRelease, json:async () => release}));
  t.mock.method(URL, "createObjectURL", blob => { downloaded = blob; return "blob:fixture"; });
  // Download URLs live for a minute in the browser. No real timers or file downloads in this fixture.
  const originalTimer = globalThis.setTimeout;
  t.mock.method(globalThis, "setTimeout", (fn, ms, ...rest) => ms === 60000 ? 0 : originalTimer(fn,ms,...rest));
  async function prepare(scenario) {
    mode = scenario; contents = new Blob(mode === "nonempty" ? ["keep this file"] : []);
    opened = saves = aborts = 0; failRelease = false; downloaded = null; headings = []; nodes = new Map();
    const element = id => {
      if (!nodes.has(id)) nodes.set(id, {});
      return nodes.get(id);
    };
    globalThis.document = {getElementById:element, createElement:() => ({click() {}})};
    picker = async () => {
      opened++;
      assert.equal(earliestPicker, true);
      if (mode === "cancel") throw new DOMException("Cancelled", "AbortError");
      if (mode === "denied") throw new DOMException("Blocked", "SecurityError");
      return {
        getFile:async () => contents,
        async createWritable() { return {
          async write(bytes) {
            saves++;
            if (mode === "interrupted") throw Error("Disk full");
            contents = new Blob([mode === "corrupt" ? new Uint8Array(flashBytes) : bytes]);
          },
          async close() {}, async abort() { aborts++; }
        }; }
      };
    };
    globalThis.showSaveFilePicker = mode === "fallback" ? undefined : picker;
    const controls = factoryControls({choose:{}, show:h=>headings.push(h), connectedPorts:async()=>[port],
      withRom:async (_,fn)=>fn(dev)});
    controls.begin(port,[port]);controls.lost(port);await controls.arrived(port);
    await element("hardware").onclick();
    assert.equal(headings.at(-1),"Save a recovery copy");
    return element;
  }
  async function save(el) {
    earliestPicker = true;
    const task = el("backup").onclick();
    earliestPicker = false;
    await task;
  }
  for (const mode of ["cancel","nonempty","interrupted","corrupt","native","retry","fallback","denied"]) {
    await t.test(mode, async () => {
      const el = await prepare(mode);
      failRelease = mode === "retry";
      await save(el);
      if (mode === "denied") await save(el);
      assert.equal(opened, mode === "fallback" ? 0 : 1);
      if (mode === "fallback" || mode === "denied") {
        assert.equal(el("recovery-label").hidden,false);
        assert.equal(el("first-install").hidden,true);
        el("recovery-file").files=[new Blob(["wrong"])];
        await el("recovery-file").onchange();
        assert.equal(el("first-install").hidden,true);
        el("recovery-file").files=[downloaded];
        await el("recovery-file").onchange();
      }
      if (mode === "retry") {
        assert.equal(el("retry-release").hidden,false);
        failRelease=false; await el("retry-release").onclick();
        assert.equal(opened,1); assert.equal(saves,1);
      }
      if (["native","retry","fallback","denied"].includes(mode)) {
        assert.equal(el("first-install").hidden,false);
        assert.equal(headings.at(-1),"Ready to replace the factory demo");
      } else {
        assert.equal(el("first-install").hidden,true);
        assert.equal(headings.at(-1), mode === "cancel" ? "Save cancelled" : "Backup incomplete");
        if (mode === "cancel" || mode === "nonempty") assert.equal(saves,0);
        if (mode === "interrupted") assert.equal(aborts,1);
      }
      assert.deepEqual(dev.writes,[]);
    });
  }
});

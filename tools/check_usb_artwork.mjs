import assert from "node:assert/strict";
import {execFileSync} from "node:child_process";
import {readFile} from "node:fs/promises";
import test from "node:test";

const source = execFileSync("python3", ["-c", [
  "from pathlib import Path",
  "import sys",
  "sys.path.insert(0,'tools')",
  "from setup_assets import setup_renderer",
  "print(setup_renderer(Path('.'),'en')('artwork-frame.js'))"
].join("\n")], {encoding:"utf8"});
const {readFrame,writeFrame} = new Function(source + "\nreturn {readFrame,writeFrame}")();
const picture = await readFile(new URL("../guide/birch-portrait.jpg",import.meta.url));
const blob = bytes => new Blob([bytes],{type:"image/jpeg"});

test("a saved frame retains the same full JPEG across edits and leaves the display stream intact",async()=>{
  const display = blob(picture);
  const reference = blob(await readFile(new URL("../docs/screens/art/dice.jpg",import.meta.url)));
  const oldFrame = await writeFrame(display,{source:reference,zoom:3.06,x:.8,y:.4});
  const reopened = await readFrame(oldFrame);
  assert.equal(reopened.zoom,3.06);
  assert(Math.abs(reopened.x-.8)<1/65535 && Math.abs(reopened.y-.4)<1/65535);
  const nextFrame = await writeFrame(display,{...reopened,x:.1,zoom:1});
  const next = await readFrame(nextFrame);
  assert.equal(next.zoom,1);
  assert.deepEqual(await next.source.arrayBuffer(),await reference.arrayBuffer());
  const bytes=Buffer.from(await nextFrame.arrayBuffer());
  const at=bytes.indexOf("QWC1")-4;
  assert.equal(bytes.readUInt16BE(at),0xffef);
  assert.deepEqual(Buffer.concat([bytes.subarray(0,at),bytes.subarray(at+2+bytes.readUInt16BE(at+2))]),picture);
});

test("legacy and truncated JPEG metadata do not supply a saved frame",async()=>{
  const legacy=blob(picture);
  assert.equal(await readFrame(legacy),null);
  const tagged=await writeFrame(legacy,{source:legacy,zoom:2,x:.5,y:.5});
  const bytes=Buffer.from(await tagged.arrayBuffer());
  assert.equal(await readFrame(blob(bytes.subarray(0,bytes.indexOf("QWC1")+10))),null);
  bytes.writeUInt16BE(0,bytes.indexOf("QWC1")+4);
  assert.equal(await readFrame(blob(bytes)),null);
});

test("a collapsed row reads saved previews once and retries a failed layer independently",async()=>{
  const script = execFileSync("python3", ["-c", [
    "from pathlib import Path",
    "import sys; sys.path.insert(0,'tools')",
    "from setup_assets import setup_renderer",
    "print(setup_renderer(Path('.'),'en')('settings.js'))"
  ].join("\n")], {encoding:"utf8"});
  const start=script.indexOf("const previewUrls=");
  const end=script.indexOf("function artworkImage",start);
  assert(start>=0 && end>start);
  const makePreview=new Function("requestSetup","stopped",script.slice(start,end)+
    "\nreturn {previewImage,clearPreviews,settled:()=>previewQueue};");
  const reads=[];
  let failBackground=true;
  const api=makePreview(async url=>{
    const kind=new URL(url,"http://dial").searchParams.get("kind");
    reads.push(kind);
    return {ok:kind!=="background" || !failBackground,blob:async()=>blob(picture)};
  },false);
  const portrait={hidden:true,dataset:{},decode:async()=>{}};
  const backdrop={hidden:true,dataset:{},decode:async()=>{}};
  const samples={".portrait-sample":{},".background-sample":{}};
  const row={open:false,isConnected:true,querySelector:s=>samples[s]};
  function show(){
    api.previewImage(row,portrait,5,"icon",()=>{});
    api.previewImage(row,backdrop,5,"background",()=>{});
  }
  try{
    show();show();await api.settled();
    assert.deepEqual(reads,["icon","background"]);
    assert.equal(portrait.hidden,false);assert.equal(samples[".portrait-sample"].src,portrait.src);
    assert(backdrop.hidden && backdrop.dataset.failed);
    failBackground=false;show();await api.settled();
    assert.deepEqual(reads,["icon","background","background"]);
    assert.equal(backdrop.hidden,false);assert.equal(backdrop.dataset.failed,undefined);
    assert.equal(samples[".background-sample"].src,backdrop.src);
  }finally{api.clearPreviews();}
});

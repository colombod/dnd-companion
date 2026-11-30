// Addresses and build identities are supplied by the installer, never by an archive.
import {checkFlash, checkRom, flashDigest, bootPlan, words, prelaunch, launch, offlinePack, gestures, questwheel014, questwheel015, questwheel016, release} from "./update.mjs";
import {digest} from "./factory.mjs";

const builds = [prelaunch, launch, offlinePack, gestures, questwheel014, questwheel015, questwheel016, release];
// Each forward edge names exact builds and the data conversion the target runs.
// Adding a new target to the download catalog must never create an import route.
const migrations = new Map([
  ["2cfdf2195/5f40fe6fc", "session-v6-to-v7-on-save"],
  ["fe8370202/5f40fe6fc", "preserve-session-v7"],
  ["936b8a358/5f40fe6fc", "preserve-session-v7"],
  ["b66bc9949/5f40fe6fc", "preserve-session-v7"],
  ["fe467dca4/5f40fe6fc", "preserve-session-v7"],
  ["a4311e3f0/5f40fe6fc", "preserve-session-v7"],
  ["28a1490c2/5f40fe6fc", "preserve-session-v7"],
  ["2cfdf2195/28a1490c2", "session-v6-to-v7-on-save"],
  ["fe8370202/28a1490c2", "preserve-session-v7"],
  ["936b8a358/28a1490c2", "preserve-session-v7"],
  ["b66bc9949/28a1490c2", "preserve-session-v7"],
  ["fe467dca4/28a1490c2", "preserve-session-v7"],
  ["a4311e3f0/28a1490c2", "preserve-session-v7"],
  ["2cfdf2195/a4311e3f0", "session-v6-to-v7-on-save"],
  ["fe8370202/a4311e3f0", "preserve-session-v7"],
  ["936b8a358/a4311e3f0", "preserve-session-v7"],
  ["b66bc9949/a4311e3f0", "preserve-session-v7"],
  ["fe467dca4/a4311e3f0", "preserve-session-v7"],
  ["2cfdf2195/fe467dca4", "session-v6-to-v7-on-save"],
  ["fe8370202/fe467dca4", "preserve-session-v7"],
  ["936b8a358/fe467dca4", "preserve-session-v7"],
  ["b66bc9949/fe467dca4", "preserve-session-v7"],
  ["2cfdf2195/fe8370202", "session-v6-to-v7-on-save"],
  ["2cfdf2195/936b8a358", "session-v6-to-v7-on-save"],
  ["fe8370202/936b8a358", "preserve-session-v7"],
  ["2cfdf2195/b66bc9949", "session-v6-to-v7-on-save"],
  ["fe8370202/b66bc9949", "preserve-session-v7"],
  ["936b8a358/b66bc9949", "preserve-session-v7"],
]);
const ranges = [{name:"settings",at:0x9000,length:0x5000},{name:"characters",at:0x610000,length:0x9e0000}];
const blockSize = 65536;
const erasedBlock = "ecb99e6ffea7be1e5419350f725da86b";
const magic = new TextEncoder().encode("DIALDATA1");
const payloadSize = ranges.reduce((n,r)=>n+r.length,0);
const headerLimit = 16000;
export const maxArchive = magic.length + 16 + 12 + 16 + 4 + headerLimit + payloadSize;
const macPattern = /^([A-F0-9]{2}:){5}[A-F0-9]{2}$/;
const hex32 = /^[0-9a-f]{32}$/;
const report = () => {};

export function supported(app) {
  return app?.channel==="release" && app.validity===2 && app.stage===0 && ["app0","app1"].includes(app.slot) &&
    builds.some(b=>b.version===app.version && b.buildId===app.buildId);
}
function approved(version,buildId) {
  return builds.find(b=>b.version===version && b.buildId===buildId);
}
// Across the launch boundary, the 0.1.11 production reader migrates the
// 0.1.10 v6 session (including Undo) when it next saves. The reverse is unsafe.
export function migration(source,target) {
  const from=approved(source.version,source.buildId),to=approved(target.version,target.buildId);
  if (!from || !to || (from!==to && !migrations.has(from.buildId+"/"+to.buildId)))
    throw Error("This export has no supported migration to the installed firmware.");
  return from===to ? "Restore" : "Migrate";
}
async function read64(loader,at) {
  const bytes=await loader.checkCommand("read player data",0x0e,words(at,64),0,64);
  if (!(bytes instanceof Uint8Array) || bytes.length!==64) throw Error("Incomplete USB read. Keep the dial connected and retry.");
  return bytes;
}
export async function identify(loader,expected) {
  await checkRom(loader);
  const mac=(await loader.chip.readMac(loader)).toUpperCase();
  if(!macPattern.test(mac) || (expected?.mac && expected.mac!==mac))throw Error("This file belongs to a different dial.");
  await checkFlash(loader,0,0x8000,"15bf2a1f056b4eabbc98313956c90ffd","Questwheel bootloader");
  await checkFlash(loader,0x8000,4096,"e26072f13a22f8f614b8e8b48bd41d7a","Questwheel partition map");
  const records=[];
  for(const at of [0xe000,0xf000])records.push((await read64(loader,at)).slice(0,32));
  let slot;
  for(const candidate of ["app0","app1"]){
    try{bootPlan(records,candidate);slot=candidate;break;}catch{/* Try the other slot. */}
  }
  if(!slot || (expected?.slot && expected.slot!==slot))throw Error("The installed boot selection could not be confirmed.");
  for(const build of builds){
    if(expected?.buildId && (build.buildId!==expected.buildId || build.version!==expected.version))continue;
    const at=slot==="app0"?0x10000:0x310000;
    if(await flashDigest(loader,at,build.size,"installed firmware")===build.md5)
      return {mac,slot,version:build.version,buildId:build.buildId};
  }
  throw Error("This firmware has no supported player-data transfer path.");
}
async function readRegion(loader,r,progress) {
  const data=new Uint8Array(r.length);
  for(let i=0;i<r.length;i+=blockSize){
    const size=Math.min(blockSize,r.length-i);
    const hash=await flashDigest(loader,r.at+i,size,r.name);

    if(size===blockSize && hash===erasedBlock)data.fill(0xff,i,i+size);
    else for(let pos=i;pos<i+size;pos+=64)data.set(await read64(loader,r.at+pos),pos);
    progress(r.name,(i+size)/r.length);
  }
  return data;
}
export async function snapshot(loader,expected,progress=report){
  const identity=await identify(loader,expected);
  const meta={format:1,board:"waveshare-esp32-s3-knob-touch-lcd-1.8",layout:"companion-fat-v1",
    ...identity,created:new Date().toISOString(),parts:[]};
  const parts=[];
  for(const r of ranges){
    const first=await readRegion(loader,r,(name,p)=>progress("Reading "+name,p));
    const check=await readRegion(loader,r,(name,p)=>progress("Verifying "+name,p));
    const sha=await digest(first);
    if(await digest(check)!==sha)
      throw Error("The two reads differed. Keep the dial connected and export again.");
    meta.parts.push({name:r.name,sha,md5:await flashDigest(loader,r.at,r.length,r.name)});
    parts.push(first);
  }
  return {meta,parts};
}

async function keyFor(pass,salt){
  if(typeof pass!=="string" || !pass.length)throw Error("Enter the export password.");
  const key=await crypto.subtle.importKey("raw",new TextEncoder().encode(pass),"PBKDF2",false,["deriveKey"]);
  return crypto.subtle.deriveKey({name:"PBKDF2",hash:"SHA-256",iterations:600000,salt},key,
    {name:"AES-GCM",length:256},false,["encrypt","decrypt"]);
}
export async function seal(archive,pass){
  if(pass.length<8)throw Error("Use an export password of at least eight characters.");
  const header=new TextEncoder().encode(JSON.stringify(archive.meta));
  if(header.length>headerLimit)throw Error("Archive metadata is too large.");
  const plain=new Uint8Array(4+header.length+payloadSize);
  new DataView(plain.buffer).setUint32(0,header.length,true);
  plain.set(header,4);let pos=4+header.length;
  for(const part of archive.parts){plain.set(part,pos);pos+=part.length;}
  const salt=crypto.getRandomValues(new Uint8Array(16)),iv=crypto.getRandomValues(new Uint8Array(12));
  const cipher=await crypto.subtle.encrypt({name:"AES-GCM",iv,additionalData:magic},await keyFor(pass,salt),plain);
  return new Blob([magic,salt,iv,cipher],{type:"application/octet-stream"});
}
export async function unseal(file,pass){
  if(file.size>maxArchive || file.size<payloadSize+magic.length+48)throw Error("Choose a complete Questwheel player-data export.");
  const encoded=new Uint8Array(await file.arrayBuffer());
  if(!magic.every((b,i)=>encoded[i]===b))throw Error("Unrecognized player-data file version.");
  const salt=encoded.slice(magic.length,magic.length+16),iv=encoded.slice(magic.length+16,magic.length+28);
  let plain;
  try{plain=new Uint8Array(await crypto.subtle.decrypt({name:"AES-GCM",iv,additionalData:magic},await keyFor(pass,salt),encoded.subarray(magic.length+28)));}
  catch{throw Error("The password is incorrect or the export was damaged.");}
  const length=new DataView(plain.buffer).getUint32(0,true);
  if(!length || length>headerLimit || plain.length!==4+length+payloadSize)throw Error("Invalid player-data layout.");
  const meta=JSON.parse(new TextDecoder("utf-8",{fatal:true}).decode(plain.subarray(4,4+length)));
  if(meta?.format!==1 || meta.board!=="waveshare-esp32-s3-knob-touch-lcd-1.8" || meta.layout!=="companion-fat-v1" ||
    !approved(meta.version,meta.buildId) || !macPattern.test(meta.mac) || !Number.isFinite(Date.parse(meta.created)) ||
    !Array.isArray(meta.parts) || meta.parts.length!==ranges.length)throw Error("Unsupported export, device or firmware.");
  const parts=[];let pos=4+length;
  for(const [i,r] of ranges.entries()){
    const info=meta.parts[i],data=plain.subarray(pos,pos+r.length);pos+=r.length;
    if(info?.name!==r.name || !hex32.test(info.md5) ||
       await digest(data)!==info.sha)throw Error("The saved "+r.name+" data failed verification.");
    parts.push(data);
  }
  return {meta,parts};
}
export async function checkCurrent(loader,identity,receipt){
  if(!receipt || receipt.mac!==identity.mac || receipt.buildId!==identity.buildId || receipt.version!==identity.version || receipt.parts?.length!==ranges.length)
    throw Error("First save and verify a fresh export from this dial.");
  for(const [i,r] of ranges.entries()){
    if(await flashDigest(loader,r.at,r.length,r.name)!==receipt.parts[i].md5)
      throw Error("The dial changed since your export. Save a new copy before continuing.");
  }
}
export async function restore(loader,archive,expected,current,progress=report){
  const target=await identify(loader,{...expected,mac:archive.meta.mac});
  migration(archive.meta,target);
  await checkCurrent(loader,target,current?.meta);
  loader.FLASH_WRITE_SIZE=0x400;
  // Install files before their settings and bank selectors. A retry can skip
  // previously verified blocks, even after losing power.
  let written=0;
  for(const i of [1,0]){
    const r=ranges[i],info=archive.meta.parts[i],data=archive.parts[i];
    for(let pos=0;pos<r.length;pos+=blockSize){
      const size=Math.min(blockSize,r.length-pos),at=r.at+pos;
      const block=data.subarray(pos,pos+size);
      if(!block.every((value,j)=>value===current.parts[i][pos+j])){
        await loader.writeFlash({eraseAll:false,compress:true,flashMode:"keep",flashFreq:"keep",flashSize:"keep",
          fileArray:[{address:at,data:block}]});
        written++;
      }
      progress("Restoring "+r.name,(pos+size)/r.length);
    }
    const readback=await readRegion(loader,r,(name,p)=>progress("Verifying restored "+name,p));
    if(await digest(readback)!==info.sha)throw Error("Restored "+r.name+" failed verification.");
  }
  return written;
}

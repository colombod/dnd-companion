import test from "node:test";
import assert from "node:assert/strict";
import {createHash} from "node:crypto";
import {readFile} from "node:fs/promises";
import {identify, snapshot, seal, unseal, restore, migration, checkCurrent, supported} from "../usb/player-data.mjs";
import {prelaunch,launch,offlinePack,gestures,questwheel014,questwheel015,questwheel016,release} from "../usb/update.mjs";

const mac="00:11:22:33:44:55", status=b=>({...b,stage:0,channel:"release",validity:2,slot:"app0"});
const settings=0x9000,files=0x610000,end=0xff0000;
function mock(build=prelaunch){
  const mem=new Uint8Array(0x1000000).fill(255);
  mem.set(Buffer.from("01000000ffffffffffffffffffffffffffffffffffffffff020000009a984347","hex"),0xe000);
  mem.set([3,7,2],settings+12);mem.set([4,9],files+600);
  const rom={mem,writes:[],build,IS_STUB:false,chip:{CHIP_NAME:"ESP32-S3",readMac:async()=>mac},
    getSecurityInfo:async()=>({flashCryptCnt:0,parsedFlags:{SECURE_BOOT_EN:false,SECURE_DOWNLOAD_ENABLE:false}}),
    flashSpiAttach:async()=>{},detectFlashSize:async()=>"16MB",
    async checkCommand(label,op,bytes){
      const v=new DataView(bytes.buffer),at=v.getUint32(0,true),n=v.getUint32(4,true);
      if(op===11)return 0;
      if(op===14)return mem.slice(at,at+n);
      assert.equal(op,0x13);
      const pin=at===0?"15bf2a1f056b4eabbc98313956c90ffd":at===0x8000?"e26072f13a22f8f614b8e8b48bd41d7a":at===0x10000 && n===this.build.size?this.build.md5:null;
      return new TextEncoder().encode(pin??createHash("md5").update(mem.subarray(at,at+n)).digest("hex"));
    },
    async writeFlash({eraseAll,fileArray}){
      assert.equal(eraseAll,false);
      const [{address,data}]=fileArray;
      assert((address>=settings && address+data.length<=0xe000)||(address>=files && address+data.length<=end));
      assert.equal(address%4096,0);assert.equal(data.length%4096,0);
      this.writes.push(address);
      if(address===this.fail){mem.fill(0xff,address,address+4096);throw Error("USB interrupted");}
      mem.set(data,address);
    }
  };return rom;
}
test("current installer and breaking route have a supported export and import",async()=>{
  assert(supported(status(prelaunch)) && supported(status(release)));
  assert(!supported({...status(release),stage:1}));
  assert(supported(status(questwheel016)));
  assert.equal(migration(questwheel016,release),"Migrate");
  assert.throws(()=>migration(release,questwheel016));
  assert(supported(status(questwheel015)));
  assert.equal(migration(questwheel015,release),"Migrate");
  assert.throws(()=>migration(release,questwheel015));
  assert(supported(status(questwheel014)));
  assert.equal(migration(questwheel014,release),"Migrate");
  assert.throws(()=>migration(release,questwheel014));
  assert(supported(status(gestures)));
  assert.equal(migration(gestures,release),"Migrate");
  assert.throws(()=>migration(release,gestures));
  assert(supported(status(launch)) && supported(status(offlinePack)));
  assert.equal(migration(offlinePack,release),"Migrate");
  assert.equal(migration(launch,offlinePack),"Migrate");
  assert.throws(()=>migration(release,offlinePack));
  assert.equal(migration(prelaunch,launch),"Migrate");
  assert.equal(migration(prelaunch,release),"Migrate");
  assert.equal(migration(launch,release),"Migrate");
  assert.throws(()=>migration(release,launch));
  assert.throws(()=>migration(release,prelaunch));
  assert.throws(()=>migration(prelaunch,{...release,buildId:"deadbeef0"}));
  const site=process.env.COMPANION_USB_SITE;
  if(site){const installed=JSON.parse(await readFile(site+"/firmware/release.json"));assert(supported(status(installed)),"Register export/import for the new default before publishing the installer.");}
});
test("encrypted export, verified replacement and resumable migration preserve firmware",async()=>{
  const loader=mock(),a=await snapshot(loader,status(prelaunch));
  const original=loader.mem.slice(),pass="keep this private";
  const blob=await seal(a,pass),file=await unseal(blob,pass);
  assert.deepEqual(file.meta,a.meta);
  assert.deepEqual(file.parts,a.parts);
  await assert.rejects(unseal(blob,"incorrect password"),/password/);
  const damaged=new Uint8Array(await blob.arrayBuffer());damaged[damaged.length-15]^=1;
  await assert.rejects(unseal(new Blob([damaged]),pass),/damaged/);
  await assert.rejects(unseal(blob.slice(0,50),pass));
  await assert.rejects(identify(loader,{mac:"22:33:44:55:66:77"}),/different dial/);
  await assert.rejects(checkCurrent(loader,a.meta,null),/export/);
  assert.equal(loader.writes.length,0);
  loader.build=release;
  loader.mem[settings+14]=12;loader.mem[files+600]=2;
  const before=await snapshot(loader,status(release));
  loader.mem[settings+14]++;
  await assert.rejects(restore(loader,file,status(release),before),/changed/);
  assert.equal(loader.writes.length,0);
  loader.mem[settings+14]--;
  loader.fail=settings;
  await assert.rejects(restore(loader,file,status(release),before),/interrupted/);
  assert.deepEqual(loader.writes,[files,settings]);
  loader.fail=null;
  const partial=await snapshot(loader,{mac});
  assert.equal(await restore(loader,file,status(release),partial),1);
  assert.deepEqual(loader.mem,original);
  assert.equal(loader.writes.at(-1),settings);
  const same=await snapshot(loader,status(release));
  assert.equal(await restore(loader,same,status(release),same),0);
  loader.build=prelaunch;
  await assert.rejects(restore(loader,same,status(prelaunch),a),/no supported migration/);
  assert.deepEqual(loader.mem,original);
});

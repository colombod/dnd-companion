import {checkFlash, checkRom, flashDigest, verifyImage, words} from "./update.mjs";

export const flashBytes = 16 * 1024 * 1024;
const bootFiles = [
  {name:"partitions.bin",address:0x8000,size:3072,sha256:"ace02503447d0f470692e65fa76002f2d77a92dc81cd3813d8aa66718d716da9",md5:"ba686c6c6fdf2b963448683d5bbd8380"},
  {name:"selector.bin",address:0xe000,size:8192,sha256:"7c0e7928b9f8d90fd5b0d4dcf7bf325674bf4367576345e4789c032e5475741f",md5:"78c57223ebf1edd9a21982ba805df8c5"},
  {name:"bootloader.bin",address:0,size:20096,sha256:"57be7946f0ada18ae40cb1fa1e6794ac903bd97ccc0de06e0291fd2a93431e84",md5:"8d772f0abec267d7c05e3504396be45a"},
];

function flashFiles(release) {
  const {version, size, sha256, md5} = release;
  return [{name:"app.bin", address:0x10000, version, size, sha256, md5}, ...bootFiles];
}

export async function factoryRelease() {
  const result = await fetch("./firmware/release.json", {cache:"no-store"});
  if (!result.ok) throw Error("Could not read the USB install version. Try again.");
  const release = await result.json();
  if (!/^\d+\.\d+\.\d+$/.test(release.version) || !/^[0-9a-f]{9}$/.test(release.buildId) ||
      !/^[0-9a-f]{64}$/.test(release.sha256) || !/^[0-9a-f]{64}$/.test(release.kitSha256) ||
      !/^[0-9a-f]{32}$/.test(release.md5) || !Number.isSafeInteger(release.size) ||
      release.size < 208 || release.size > 3*1024*1024) {
    throw Error("The USB kit is incomplete. Try again when it is available.");
  }
  return release;
}

export async function verifyLatest(release) {
  const response = await fetch("https://api.github.com/repos/colombod/dnd-companion/releases/latest", {cache:"no-store"});
  if (!response.ok) throw Error("Could not confirm the latest GitHub release. Try again before installing.");
  const latest = await response.json();
  const digest = name => latest.assets?.find(asset => asset.name === name)?.digest;
  if (latest.draft || latest.prerelease || latest.tag_name !== "v"+release.version ||
      digest("first-usb-"+release.version+".zip") !== "sha256:"+release.kitSha256 ||
      digest("waveshare-esp32-s3-knob-touch-lcd-1.8.bin") !== "sha256:"+release.sha256) {
    throw Error("GitHub’s latest release and the USB kit differ. Try again when the new kit is available.");
  }
}

export async function identifyFactory(loader, expectedMac) {
  await checkRom(loader);
  const mac = (await loader.chip.readMac(loader)).toUpperCase();
  if (!/^([A-F0-9]{2}:){5}[A-F0-9]{2}$/.test(mac) || (expectedMac && mac !== expectedMac))
    throw Error("A different device was selected. Reconnect the dial you identified.");
  await checkFlash(loader,0,0x8000,"ecb8288adff76667d7ba73e1dff7bf80","Waveshare factory bootloader");
  await checkFlash(loader,0x8000,0x1000,"3006f87deb1c13b5492810cc026a608f","Waveshare factory partition table");
  await checkFlash(loader,0x10000,0x300000,"4c984e6227b5a67ebf97affb4c3d9f3d","Waveshare factory demo");
  await checkFlash(loader,0xe000,0x2000,"11c30a9ae56317cafe1c25ac18da9f41","factory boot selection");
  await checkFlash(loader,0x310000,0x300000,"498e23c82ca78a4bcd7ba88e5243b6fc","unused second factory slot");
  return mac;
}

export async function digest(bytes) {
  const hash = new Uint8Array(await crypto.subtle.digest("SHA-256",bytes));
  return Array.from(hash,b=>b.toString(16).padStart(2,"0")).join("");
}

async function readImage(loader, progress) {
  const bytes = new Uint8Array(flashBytes).fill(0xff);
  const blockSize = 65536;
  // The S3 ROM computes the MD5 of each block. Fully erased blocks need no USB transfer.
  const erasedHash = "ecb99e6ffea7be1e5419350f725da86b";
  progress(0);
  for (let start = 0; start < bytes.length; start += blockSize) {
    if (await flashDigest(loader, start, blockSize, "recovery block") !== erasedHash) {
      for (let at = start; at < start + blockSize; at += 64) {
        const data = await loader.checkCommand("read recovery data", 0x0e, words(at, 64), 0, 64);
        if (data.length !== 64) throw Error("Incomplete recovery read.");
        bytes.set(data, at);
        if ((at - start) % 8192 === 0) progress(at / bytes.length);
      }
    }
    progress((start + blockSize) / bytes.length);
  }
  return bytes;
}

export async function backupFactory(loader,mac,progress) {
  await identifyFactory(loader,mac);
  const sourceHash = await flashDigest(loader, 0, flashBytes, "factory image");
  const bytes=await readImage(loader,n=>progress("Reading backup",n));
  const sha=await digest(bytes);
  const check=await readImage(loader,n=>progress("Verifying backup",n));
  if (await digest(check)!==sha) throw Error("The two flash reads differ. Reconnect and repeat the backup.");
  return {bytes,sha,sourceHash};
}

export async function loadKit(release) {
  const files = flashFiles(release);
  return Promise.all(files.map(async file=>{
    const r=await fetch("./firmware/"+file.name,{cache:"no-cache"});
    if(!r.ok) throw Error("Could not download the installer. You can retry before writing.");
    const data=new Uint8Array(await r.arrayBuffer());
    await verifyImage(data,file);
    return data;
  }));
}

export async function writeFactory(loader,mac,images,progress,release,sourceHash) {
  const files = flashFiles(release);
  if (images.length!==files.length) throw Error("Incomplete installer.");
  for (const [i,file] of files.entries()) await verifyImage(images[i],file);
  await identifyFactory(loader,mac);
  await checkFlash(loader, 0, flashBytes, sourceHash, "factory image since the recovery backup");
  loader.FLASH_WRITE_SIZE=0x400;
  for (const [i,file] of files.entries()) {
    await loader.writeFlash({eraseAll:false,compress:true,flashMode:"keep",flashFreq:"keep",flashSize:"keep",
      fileArray:[{address:file.address,data:images[i]}],
      reportProgress:(_index,sent,total)=>progress(file.name,Math.round(sent/total*100))});
    await checkFlash(loader,file.address,file.size,file.md5,file.name);
  }
}

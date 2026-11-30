// USB updates write only the inactive app slot and its OTA selector.
export const release = Object.freeze({
  "version": "0.1.17",
  "buildId": "5f40fe6fc",
  "size": 2778752,
  "md5": "1772ac23586a293f2e4c9ab3ca5813b1",
  "sha256": "a8a94f6b6ddd93706466be1570fd046eeec81a256914530565a7035ea2065a95"
});
export const questwheel016 = Object.freeze({
  "version": "0.1.16",
  "buildId": "28a1490c2",
  "size": 2775728,
  "md5": "daec227605fbeb4f5adca141c32e7921",
  "sha256": "71fe1ae0cd01291fb20aa575398faffa9d4ac045cb62fad80b4b71607e08709f"
});
export const questwheel015 = Object.freeze({
  "version": "0.1.15",
  "buildId": "a4311e3f0",
  "size": 2756400,
  "md5": "2ed7631f676356ce129f1f132ac81171",
  "sha256": "eb58f6bbd098817294f6f319611217e3ec560f88a76f27b89035756a857f168d"
});
export const questwheel014 = Object.freeze({
  "version": "0.1.14",
  "buildId": "fe467dca4",
  "size": 2688208,
  "md5": "54593681f422ee5190de30979c816813",
  "sha256": "e89f7a1a100aac7f06c911a8c18e842141cb29772b68a48c40f7611de679c46a"
});
export const gestures = Object.freeze({
  "version": "0.1.13",
  "buildId": "b66bc9949",
  "size": 2688336,
  "md5": "fdd0468395fd91b52699611d6fce3a42",
  "sha256": "21d90ca6c2dfbd385fb2e941e4574a9930ab17b3025dd763808a5581cf2c778e"
});
export const offlinePack = Object.freeze({
  "version": "0.1.12",
  "buildId": "936b8a358",
  "size": 2677840,
  "md5": "6ceaf1a481cd50f75cf37b1a3d140a7b",
  "sha256": "84bdec3f89326314353fed6d3abc7aac7afc15aeadd5913b2a54d8abddf0bc02"
});
export const launch = Object.freeze({
  "version": "0.1.11",
  "buildId": "fe8370202",
  "size": 2674128,
  "md5": "05ab167b7823ecb097cbcadc42431f6d",
  "sha256": "79ea75a293007157b1c9b7bf5c5f274e7684d8b0ccf6fc77a65a7a3dbb53aadb"
});
export const prelaunch = Object.freeze({"version": "0.1.10", "buildId": "2cfdf2195", "size": 2657344, "md5": "d4dd83f12cd9315591bfbae3e90f5d7e", "sha256": "02b7421ae776921c3861be4da8d8cfc9d4209effaa192a7182166c464455dc7c"});
const routes = [
  { source: questwheel016, channel: "release", target: release },
  { source: questwheel015, channel: "release", target: release },
  { source: questwheel014, channel: "release", target: release },
  { source: gestures, channel: "release", target: release },
  { source: offlinePack, channel: "release", target: release },
  { source: launch, channel: "release", target: release },
  { source: prelaunch, channel: "release", target: release },
];
const appAddress = [0x10000, 0x310000];
const selectorAddress = [0xe000, 0xf000];
const sector = 4096;

export function eligible(app) {
  return !!updateRoute(app);
}

export function updateRoute(app) {
  if (app?.validity !== 2 || app.stage !== 0 || slotIndex(app.slot) < 0) return null;
  return routes.find(({source, channel}) => app.version === source.version &&
    app.buildId === source.buildId && app.channel === channel) || null;
}

function slotIndex(label) {
  return ["app0", "app1"].indexOf(label);
}

export async function verifyImage(image, target = release) {
  if (image.length !== target.size) throw Error(`Choose the ${target.version} app-only firmware file.`);
  const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", image));
  const hex = Array.from(hash, byte => byte.toString(16).padStart(2, "0")).join("");
  if (hex !== target.sha256) throw Error(`The file checksum differs from the approved ${target.version} image.`);
}

export function words(...values) {
  const bytes = new Uint8Array(4 * values.length);
  const view = new DataView(bytes.buffer);
  values.forEach((n, i) => view.setUint32(i * 4, n, true));
  return bytes;
}

function sequenceCrc(sequence) {
  // ESP-IDF uses esp_rom_crc32_le(UINT32_MAX, &ota_seq, 4).
  let crc = 0;
  for (const byte of words(sequence)) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit++) crc = (crc >>> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
  }
  return ~crc >>> 0;
}

export function bootPlan(records, slot) {
  const usable = [];
  for (const [index, record] of records.entries()) {
    if (record.length !== 32) throw Error("Incomplete boot record.");
    if (record.every(byte => byte === 0xff)) continue;
    const view = new DataView(record.buffer, record.byteOffset, 32);
    const seq = view.getUint32(0, true);
    const state = view.getUint32(24, true);
    if (!seq || seq === 0xffffffff || sequenceCrc(seq) !== view.getUint32(28, true))
      throw Error("Boot record checksum or sequence is invalid.");
    if (state === 3 || state === 4) continue; // ESP_OTA_IMG_INVALID / ABORTED
    if (state !== 2 && state !== 0xffffffff) throw Error("The dial has an unconfirmed boot record.");
    usable.push({ seq, state, index });
  }
  usable.sort((a, b) => b.seq - a.seq);
  const current = usable[0];
  if (!current || current.state !== 2 || current.seq >= 0xfffffffe ||
      current.seq === usable[1]?.seq || (current.seq - 1) % 2 !== slotIndex(slot))
    throw Error("The boot records do not confirm the running slot.");
  const next = current.seq + 1;
  const record = new Uint8Array(32).fill(0xff);
  record.set(words(next), 0);
  record.set(words(0, sequenceCrc(next)), 24); // NEW, subject to first-boot health checks
  return { address: appAddress[(next - 1) % 2], slot: "app" + ((next - 1) % 2),
    selector: selectorAddress[1 - current.index], record };
}

async function readRecord(loader, address) {
  const block = await loader.checkCommand("read boot record", 0x0e, words(address, 64), 0, 64);
  return block.slice(0, 32);
}

export async function flashDigest(loader, address, size, label) {
  // The S3 ROM returns its MD5 as 32 ASCII digits. No flasher stub is uploaded.
  const result = await loader.checkCommand("verify " + label, 0x13, words(address, size, 0, 0), 0, 32, 30000);
  const hash = new TextDecoder().decode(result).toLowerCase();
  if (!/^[a-f0-9]{32}$/.test(hash)) throw Error("Could not verify " + label + ".");
  return hash;
}

export async function checkFlash(loader, address, size, expected, label) {
  if (await flashDigest(loader, address, size, label) !== expected)
    throw Error("The " + label + " checksum differs. USB update stopped.");
}

export async function checkRom(loader) {
  if (loader.chip.CHIP_NAME !== "ESP32-S3" || loader.IS_STUB !== false) throw Error("Expected the ESP32-S3 ROM.");
  const security = await loader.getSecurityInfo();
  if (security.flashCryptCnt !== 0 || security.parsedFlags.SECURE_BOOT_EN !== false ||
      security.parsedFlags.SECURE_DOWNLOAD_ENABLE !== false) throw Error("Unsupported flash protection settings.");
  await loader.flashSpiAttach(0);
  if (await loader.detectFlashSize() !== "16MB") throw Error("Expected 16 MiB of flash.");
  // SPI_SET_PARAMS sets the detected chip geometry in ROM RAM before accessing app1.
  await loader.checkCommand("set flash geometry", 0x0b, words(0, 16 * 1024 * 1024, 65536, sector, 256, 0xffff));
}

export async function install(loader, app, image, progress, checkpoint) {
  const route = updateRoute(app);
  if (!route) throw Error("The installed build is outside this USB update path.");
  await verifyImage(image, route.target);
  await checkRom(loader);
  await checkFlash(loader, 0, 0x8000, "15bf2a1f056b4eabbc98313956c90ffd", "bootloader");
  await checkFlash(loader, 0x8000, sector, "e26072f13a22f8f614b8e8b48bd41d7a", "partition map");
  await checkFlash(loader, appAddress[slotIndex(app.slot)], route.source.size, route.source.md5, "running firmware");
  progress("Reading both boot records…");
  const records = [];
  for (const address of selectorAddress) records.push(await readRecord(loader, address));
  const plan = bootPlan(records, app.slot);
  if(!checkpoint)throw Error("Save and verify your player-data export before updating.");
  const {checkCurrent,migration}=await import("./player-data.mjs");
  migration(checkpoint,route.target);
  const mac=(await loader.chip.readMac(loader)).toUpperCase();
  await checkCurrent(loader,{...app,mac},checkpoint);
  // ROM erases in multiples of the transfer block, rounded up to flash sectors.
  // A larger default block would erase the neighbouring boot record.
  loader.FLASH_WRITE_SIZE = 0x400;
  const options = { flashMode: "keep", flashFreq: "keep", flashSize: "keep", eraseAll: false };
  progress("Preparing the inactive slot…");
  await loader.writeFlash({ ...options, compress: true, fileArray: [{ address: plan.address, data: image }],
    reportProgress: (_i, sent, total) => progress("Writing " + plan.slot + " · " + Math.floor(100 * sent / total) + "%") });
  progress("Verifying the firmware on the dial…");
  await checkFlash(loader, plan.address, image.length, route.target.md5, "new firmware");
  progress("Selecting the verified firmware for its first boot…");
  await loader.writeFlash({ ...options, compress: false, fileArray: [{ address: plan.selector, data: plan.record }] });
  const written = await readRecord(loader, plan.selector);
  if (!plan.record.every((value, i) => value === written[i])) throw Error("Could not confirm the boot record.");
  return plan.slot;
}

export function healthyTarget(app, slot, target = release) {
  return app?.version === target.version && app.buildId === target.buildId && app.channel === "release" &&
    app.validity === 2 && app.slot === slot;
}

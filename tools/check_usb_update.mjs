import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";
import { bootPlan, eligible, healthyTarget, install, gestures, launch, offlinePack, prelaunch, questwheel014, questwheel015, questwheel016, release, updateRoute, verifyImage } from "../usb/update.mjs";

const old = Uint8Array.from(Buffer.from("01000000ffffffffffffffffffffffffffffffffffffffffffffffff9a984347", "hex"));
const valid = Uint8Array.from(Buffer.from("02000000ffffffffffffffffffffffffffffffffffffffff020000007437f655", "hex"));
const source = { channel: "release", version: "0.1.10", slot: "app1", buildId: "2cfdf2195", validity: 2, stage: 0 };
const plan = bootPlan([old, valid], "app1");

test("plan preserves the valid record whichever sector holds it", () => {
  assert.equal(plan.address, 0x10000);
  assert.equal(plan.selector, 0xe000);
  assert.equal(plan.slot, "app0");
  assert.equal(bootPlan([valid, old], "app1").selector, 0xf000);
  assert.deepEqual([...plan.record.slice(24, 28)], [0, 0, 0, 0]);
  const next = plan.record.slice();
  next[24] = 2;
  const reverse = bootPlan([next, valid], "app0");
  assert.equal(reverse.address, 0x310000);
  assert.equal(reverse.selector, 0xf000);
});

test("refuse mismatched, pending, ambiguous and corrupt boot records", () => {
  const corrupt = valid.slice();
  corrupt[31] ^= 1;
  for (const r of [[old, corrupt], [plan.record, valid], [valid, valid], [old, new Uint8Array(0)]])
    assert.throws(() => bootPlan(r, "app1"));
  assert.throws(() => bootPlan([old, valid], "app0"));
});

test("require exact healthy source, target, and local image", async () => {
  assert.ok(eligible(source));
  for (const change of [{ stage: 4 }, { validity: 1 }, { buildId: "" }, { channel: "dev" }, { slot: "factory" }])
    assert.equal(eligible({ ...source, ...change }), false);
  const target = { ...source, ...release, channel: "release", slot: "app0" };
  assert.ok(healthyTarget(target, "app0"));
  assert.equal(healthyTarget({ ...target, validity: 1 }, "app0"), false);
  assert.equal(healthyTarget(target, "app1"), false);
  await assert.rejects(verifyImage(new Uint8Array(1)), /app-only/);
  await assert.rejects(verifyImage(new Uint8Array(release.size)), /checksum/);
});

const packaged = process.env.COMPANION_USB_SITE;
const packagedVersion = packaged ? JSON.parse(await readFile(packaged + "/firmware/release.json")).version : null;
const imagePath = process.env.COMPANION_USB_IMAGE || (packagedVersion === release.version && packaged + "/firmware/app.bin");
for (const from of [prelaunch, launch, offlinePack, gestures, questwheel014, questwheel015, questwheel016]) test(`update from ${from.version} switches slots only after verifying the source and readback`, {
  skip: !imagePath && "Run with the candidate USB package to exercise the image",
}, async () => {
  const bytes = new Uint8Array(await readFile(imagePath));
  const mac="00:11:22:33:44:55";
  const running={...source,version:from.version,buildId:from.buildId};
  const receipt={mac,version:running.version,buildId:running.buildId,parts:[{md5:"1".repeat(32)},{md5:"2".repeat(32)}]};
  for (const fail of ["missing export","unsupported export","stale export","wrong dial","chip", "protected", "capacity", "bootloader", "partition map", "running firmware", "app write", "new firmware", null]) {
    const writes = [];
    const mock = {
      chip: { CHIP_NAME: fail === "chip" ? "other" : "ESP32-S3", readMac:async()=>fail==="wrong dial"?"66:55:44:33:22:11":mac }, IS_STUB: false,
      async getSecurityInfo() { return { flashCryptCnt: 0, parsedFlags: { SECURE_BOOT_EN: fail === "protected", SECURE_DOWNLOAD_ENABLE: false } }; },
      async flashSpiAttach() {}, async detectFlashSize() { return fail === "capacity" ? "8MB" : "16MB"; },
      async checkCommand(label, op, args) {
        const address = new DataView(args.buffer).getUint32(0, true);
        if (op === 0x0b) { assert.equal(new DataView(args.buffer).getUint32(4, true), 0x1000000); return 0; }
        if (op === 0x0e) return address === 0xe000 ? (writes.length === 2 ? plan.record : old) : valid;
        assert.equal(op, 0x13);
        const md5 = { [0x9000]:"1".repeat(32),[0x610000]:fail==="stale export"?"3".repeat(32):"2".repeat(32), 0: "15bf2a1f056b4eabbc98313956c90ffd", 32768: "e26072f13a22f8f614b8e8b48bd41d7a",
          3211264: from.md5, 65536: release.md5 };
        return new TextEncoder().encode(label === "verify " + fail ? "0".repeat(32) : md5[address]);
      },
      async writeFlash(options) {
        assert.equal(options.eraseAll, false);
        assert.ok(this.FLASH_WRITE_SIZE <= 4096);
        writes.push(options.fileArray[0].address);
        if (fail === "app write") throw Error("Disconnected");
      },
    };
    const action = install(mock, running, bytes, () => {}, fail==="missing export"?null:fail==="unsupported export"?{...receipt,buildId:"newformat"}:receipt);
    if (fail) await assert.rejects(action);
    else assert.equal(await action, "app0");
    assert.deepEqual(writes, !fail ? [0x10000, 0xe000] : ["app write", "new firmware"].includes(fail) ? [0x10000] : []);
  }
});

test("all supported official sources lead to the Questwheel release", () => {
  const route = updateRoute(source);
  assert.equal(route.target.version, "0.1.17");
  for (const from of [launch, offlinePack, gestures, questwheel014, questwheel015, questwheel016]) assert.equal(updateRoute({...source, ...from}).target, route.target);
  for (const app of [{...source, ...release}, {...source, version:"0.1.5"}, {...source, buildId:"unknown"}])
    assert.equal(updateRoute(app), null);
});

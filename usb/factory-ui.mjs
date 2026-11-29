import {factoryRelease, verifyLatest, backupFactory, digest, flashBytes, identifyFactory, loadKit, writeFactory} from "./factory.mjs";
import {healthyTarget} from "./update.mjs";
import {readCompanion} from "./probe.mjs";

export function factoryControls({show, withRom, choose, connectedPorts}) {
  const byId = id => document.getElementById(id);
  const cancel = byId("cancel-check");
  const hardware = byId("hardware");
  const backup = byId("backup");
  const file = byId("recovery-file");
  const label = byId("recovery-label");
  const install = byId("first-install");
  const retry = byId("retry-release");
  let stage, mac, port, arrival, checksum, sourceHash, current;
  let downloadOnly;
  let busy = false;
  const otherPorts = new Set();

  function reset() {
    stage = "";
    mac = port = arrival = checksum = sourceHash = current = null;
    downloadOnly = typeof globalThis.showSaveFilePicker !== "function";
    backup.textContent = "Save recovery backup";
    otherPorts.clear();
    cancel.hidden = hardware.hidden = backup.hidden = label.hidden = retry.hidden = install.hidden = true;
    file.value = "";
    choose.textContent = "Choose dial";
    choose.hidden = false;
    byId("chip-info").hidden = true;
  }

  function begin(selected, connected) {
    reset();
    stage = "waiting";
    port = selected;
    for (const device of connected) {
      if (device !== selected) otherPorts.add(device);
    }
    cancel.hidden = false;
    show("Unplug only this dial", "Unplug the dial at the computer and leave other devices connected. Wait for the page to say Dial disconnected, then reconnect it to the same socket.");
  }

  function lost(selected) {
    if (busy || !stage) return false;
    if (stage === "waiting" && selected === port) {
      stage = "reconnect";
      show("Dial disconnected", "Reconnect the same cable to the same socket. Keep the plug at the dial facing the same way.");
      return true;
    }
    if (selected === port || selected === arrival || stage === "reconnect" || stage === "confirm") {
      reset();
      show("Repeat the cable check", "The USB devices changed again. Choose the dial and reconnect just its cable.");
      return true;
    }
    return false;
  }

  async function arrived(selected) {
    if (!["reconnect", "confirm", "plugged"].includes(stage)) return;
    const {usbVendorId, usbProductId} = selected.getInfo();
    if (usbVendorId !== 0x303a || usbProductId !== 0x1001) return;
    if (otherPorts.has(selected) || (arrival && arrival !== selected)) {
      reset();
      show("Repeat the cable check", "Several devices changed. Choose the dial and reconnect only its cable.");
      return;
    }
    // The USB serial service can create a fresh handle after unplugging the same board.
    // All untouched grants must still be present and the arrival must be the sole addition.
    arrival = selected;
    stage = "confirm";
    const connected = await connectedPorts().catch(() => []);
    if (stage !== "confirm" || arrival !== selected) return;
    if (connected.length !== otherPorts.size + 1 || !connected.includes(selected) ||
        [...otherPorts].some(other => !connected.includes(other))) {
      reset();
      show("Repeat the cable check", "The connected ports changed. Keep the other devices plugged in and repeat the check.");
      return;
    }
    port = selected;
    stage = "plugged";
    hardware.hidden = false;
    choose.hidden = true;
    show("Cable identified", "The dial you reconnected is ready for its hardware check.");
  }

  function reconnect(selected) {
    if (!["reconnect", "confirm", "plugged"].includes(stage)) return false;
    if (selected !== arrival || otherPorts.has(selected)) {
      show("Device did not match", "Wait for the original dial to reconnect. You can cancel and start again if the cable moved to a different socket.");
    }
    return true;
  }

  cancel.onclick = () => {
    if (busy) return;
    reset();
    show("Find your dial", "Choose its port to start the cable check again.");
  };
  hardware.onclick=async()=>{
    if(stage!=="plugged" || !arrival || busy)return;
    const selected=arrival;busy=true;cancel.hidden=hardware.hidden=choose.disabled=true;
    try {
      const connected = await connectedPorts();
      if (connected.length !== otherPorts.size + 1 || !connected.includes(selected) ||
          [...otherPorts].some(other => !connected.includes(other))) throw Error("USB devices changed since the cable check.");
      show("Checking the dial", "Reading its chip ID and factory firmware signatures.");
      mac=await withRom(selected,loader=>identifyFactory(loader));
      port=selected;stage="matched";backup.hidden=false;
      byId("chip-info").hidden = false;
      byId("chip-id").textContent = mac;
      show("Save a recovery copy","Your Waveshare dial is running its factory demo. Save a copy on this computer so you can restore it later. The file is 16 MiB.","confirmed",1);
    }catch(error){reset();show("Factory dial unconfirmed",error.message+" Check the board model and cable orientation.","choose");}
    finally{busy=false;choose.disabled=false;}
  };
  async function matchesBackup(saved, expected) {
    return saved.size === flashBytes && await digest(await saved.arrayBuffer()) === expected;
  }
  async function loadOffer() {
    stage = "verified";
    backup.hidden = label.hidden = retry.hidden = true;
    const selected = port;
    show("Recovery copy verified", "Checking the current installer.", "confirmed", 2);
    try {
      const release = await factoryRelease();
      if (stage === "verified" && port === selected) offer(release);
    } catch (error) {
      if (stage !== "verified" || port !== selected) return;
      retry.hidden = false;
      show("Could not read the installer", error.message + " Your recovery copy is verified.", "reading", 2);
    }
  }
  retry.onclick = () => { if (stage === "verified") return loadOffer(); };
  backup.onclick = async () => {
    if (stage !== "matched" || busy) return;
    const selected = port;
    const name = "Companion-" + mac.replaceAll(":", "") + "-" + Date.now() + "-recovery.bin";
    busy = true; choose.disabled = backup.disabled = true;
    let handle;
    try {
      if (!downloadOnly) {
        // The file picker must open directly from the button's user activation.
        try {
          handle = await globalThis.showSaveFilePicker({suggestedName:name,
            types:[{description:"Dial recovery image", accept:{"application/octet-stream":[".bin"]}}]});
        } catch (error) {
          if (error.name === "AbortError") {
            show("Save cancelled", "Choose Save recovery backup when you are ready.", "confirmed", 1);
            return;
          }
          if (error.name === "SecurityError" || error.name === "NotAllowedError") {
            downloadOnly = true;
            backup.textContent = "Download recovery backup";
            show("Save through Downloads", "Download the backup, then choose the saved file to verify it.", "confirmed", 1);
            return;
          }
          throw error;
        }
        if ((await handle.getFile()).size) throw Error("Choose a new, empty backup file.");
      }
      show("Reading backup", "The screen may go black. Keep the dial plugged in.", "reading", 1, null);
      const result = await withRom(selected, loader => backupFactory(loader, mac, (step,n) =>
        show(step, Math.round(100*n) + "% · Keep the dial plugged in.", "reading", 1, n)));
      checksum = result.sha;
      sourceHash = result.sourceHash;
      if (handle) {
        show("Verifying your saved copy", "Checking the file in the location you chose.", "reading", 1, null);
        if ((await handle.getFile()).size) throw Error("The destination changed. Choose a new, empty backup file.");
        const writer = await handle.createWritable();
        try { await writer.write(result.bytes); await writer.close(); }
        catch (error) { await writer.abort().catch(() => {}); throw error; }
        if (!await matchesBackup(await handle.getFile(), checksum))
          throw Error("The saved file did not match this dial. Save a new recovery copy.");
        await loadOffer();
      } else {
        const link = document.createElement("a");
        const url = URL.createObjectURL(new Blob([result.bytes]));
        link.href = url; link.download = name; link.click();
        setTimeout(() => URL.revokeObjectURL(url), 60000);
        backup.hidden = true; label.hidden = false; stage = "file";
        show("Check your recovery file", "Choose the backup you just saved. The browser checks the file locally.", "reading", 1);
      }
    } catch (error) {
      checksum = sourceHash = null;
      show("Backup incomplete", error.message, "reading", 1);
    } finally { busy = false; choose.disabled = backup.disabled = false; }
  };
  file.onchange = async () => {
    const chosen = file.files[0], expected = checksum;
    if (!chosen || stage !== "file") return;
    let matches = false;
    try { matches = await matchesBackup(chosen, expected); }
    catch { /* A moved or unreadable file cannot establish a recovery copy. */ }
    if (stage !== "file" || checksum !== expected || file.files[0] !== chosen) return;
    if (!matches) {
      file.value = "";
      show("Recovery file did not match", "Choose the verified backup saved for this dial.");
      return;
    }
    await loadOffer();
  };
  function offer(release) {
    current=release;
    stage="ready";label.hidden=true;install.hidden=false;
    install.textContent="Install Questwheel "+current.version;
    show("Ready to replace the factory demo","Install Questwheel "+current.version+" on "+mac+". Keep the dial powered until it restarts.","reading",2);
  }
  install.onclick=async()=>{
    if(stage!=="ready" || busy)return;
    const selected=port;busy=true;choose.disabled=true;install.hidden=true;
    let images;
    try{
      show("Checking firmware","Checking the latest release and the four installation files.","reading",2,null);
      const published = await factoryRelease();
      if(published.version!==current.version || published.kitSha256!==current.kitSha256){
        offer(published);busy=false;choose.disabled=false;return;
      }
      images=await loadKit(current);
      await verifyLatest(current);
    }catch(error){
      show("Installer unavailable",error.message,"reading",2);
      busy=false;choose.disabled=false;install.hidden=false;return;
    }
    try{
      const labels = {"app.bin":"Firmware", "partitions.bin":"Flash layout", "selector.bin":"Boot selection", "bootloader.bin":"Startup software"};
      await withRom(selected, loader => writeFactory(loader, mac, images, (name, pct) =>
        show("Installing Questwheel", labels[name]+" · "+pct+"%. Keep the dial powered even if the screen is black.","reading",2,pct/100), current, sourceHash));
      show("Checking first boot","Waiting for the dial to confirm its firmware and build.","reading",2,null);
      for(let i=0;i<30;i++){
        await new Promise(r=>setTimeout(r,850));
        const app=await readCompanion(selected,1000).catch(()=>null);
        if(healthyTarget(app,"app0",current)){
          show("Questwheel is ready","Firmware "+app.version+" · Build "+app.buildId+". Open Phone setup on the dial to add your first character.","confirmed",3);
          return;
        }
      }
      throw Error("The dial has not confirmed its build. Choose it again to check.");
    }catch(error){show("Installation needs attention",error.message+" Keep your recovery file.");}
    finally{busy=false;reset();choose.disabled=false;}
  };
  reset();
  return {reset,begin,lost,arrived,reconnect,get busy(){return busy;}};
}

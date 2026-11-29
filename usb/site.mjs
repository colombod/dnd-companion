import {playerDataControls} from "./player-data-ui.mjs";
import {supported,identify} from "./player-data.mjs";
import {factoryRelease, verifyLatest} from "./factory.mjs";
import {factoryControls} from "./factory-ui.mjs";
import { readCompanion, pulseCompanion, withProcessor } from "./probe.mjs";
import { ESPLoader, Transport } from "./esptool.js";
import { updateRoute, verifyImage, install, healthyTarget } from "./update.mjs";

const connect = document.querySelector("#connect");
const hardware = document.querySelector("#hardware");
const title = document.querySelector("#title");
const message = document.querySelector("#message");
const flip = document.querySelector("#flip");
const bothWays = document.querySelector("#both-ways");
const update = document.querySelector("#update");
const preview = document.querySelector("#preview");
const confirm = document.querySelector("#install");
const filter = { usbVendorId: 0x303a, usbProductId: 0x1001 };
let port;
const locate=document.querySelector("#locate"), setupLink=document.querySelector("#setup-link");
const withRom=(selected,action)=>withProcessor(selected,{ESPLoader,Transport},action);
const factory=factoryControls({show,withRom,choose:connect,connectedPorts:()=>navigator.serial.getPorts()});
let route;
const recovery=document.getElementById("data-recover");
const data=playerDataControls({withRom,lock(busy){connect.disabled=locate.disabled=recovery.disabled=busy;confirm.disabled=busy || !data.saved;},
  onReceipt(saved){confirm.disabled=!saved;}});
recovery.disabled=!navigator.serial || !window.isSecureContext;
recovery.onclick=async()=>{
  if(connect.disabled || factory.busy || data.busy)return;
  factory.reset();clearUpdate();data.clear();port=null;locate.hidden=setupLink.hidden=true;
  connect.disabled=recovery.disabled=true;
  try{
    const selected=await navigator.serial.requestPort({filters:[filter]});
    const running=await readCompanion(selected).catch(()=>null);
    if(running && !supported(running))throw Error("Use a supported Questwheel build and finish its current update first.");
    const identity=await withRom(selected,loader=>identify(loader,running));
    port=selected;data.attach(selected,identity);
    show("Recovery dial identified","Questwheel "+identity.version+" · "+identity.mac+". Save the current state to a new file, then preview the export you want to restore.","confirmed",-1);
  }catch(error){show("Recovery stopped",error.message);}
  finally{connect.disabled=recovery.disabled=false;}
};

function clearUpdate() {
  update.hidden = true;
  confirm.hidden = true;
  route = null;
  preview.textContent = "";
}

let currentStep = 0;
function show(heading, detail, state = "reading", step = currentStep, fraction) {
  currentStep = step;
  const steps = document.querySelector(".steps");
  steps.hidden = step < 0;
  Array.from(steps.children).forEach((item,index) => {
    item.classList.toggle("done",index < step);
    if(index === step)item.setAttribute("aria-current","step");
    else item.removeAttribute("aria-current");
  });
  const meter = document.getElementById("progress");
  meter.hidden = fraction === undefined;
  if(typeof fraction === "number")meter.value = fraction;
  else meter.removeAttribute("value");
  if (title.textContent !== heading) title.textContent = heading;
  if (message.textContent !== detail) message.textContent = detail;
  title.parentElement.dataset.state = state;
  flip.hidden = state !== "choose";
  bothWays.hidden = false;
}

if (navigator.serial && window.isSecureContext) {
  connect.disabled=false;
  navigator.serial.addEventListener("connect",event=>factory.arrived(event.port || event.target));
  navigator.serial.addEventListener("disconnect", event => {
    const selected=event.port || event.target;
    if(data.busy)return;
    if(factory.lost(selected)){port=null;return;}
    if(factory.busy || selected!==port)return;
    locate.hidden=setupLink.hidden=true;
    data.clear();clearUpdate();
    port = null;
    hardware.hidden = true;
    show("Dial disconnected", "Reconnect the cable and select Choose dial to verify this orientation.", "choose");
  });
} else {
  show("Open in a desktop browser", "Open this page over HTTPS or localhost in Chrome or Edge on macOS, Windows or Linux.");
}

connect.addEventListener("click", async () => {
  connect.disabled = true;
  locate.hidden = setupLink.hidden = true;
  data.clear();port = null;
  clearUpdate();
  show("Choose the dial’s port", "If the names match, unplug the intended dial and choose the row that reappears when you reconnect.", "choose", 0);
  try {
    const selected = await navigator.serial.requestPort({ filters: [filter] });
    if(factory.reconnect(selected))return;
    factory.reset();port = selected;
    show("Reading firmware…", "Keep the dial connected.");
    let app;
    try {
      app = await readCompanion(selected);
    } catch {
      if (port === selected) show("Couldn’t read the port", "Close any serial monitor using the dial, reconnect it and select Choose dial again.");
      return;
    }
    if (port !== selected) return;
    if (app && [1, 4, 5].includes(app.stage)) {
      show("Firmware update in progress", "The USB plug is the right way round. Leave the cable connected until the update finishes.", "confirmed");
    } else if (app) {
      const build = app.buildId ? ` · Build ID ${app.buildId}` : "";
      show("Cable orientation confirmed", `Keep the plug this way. Questwheel ${app.version} (${app.channel}, ${app.slot})${build}.`, "confirmed", -1);
      locate.hidden=false;
      const [major,minor,patch]=app.version.split(".").map(Number);
      setupLink.hidden=major===0 && (minor<1 || (minor===1 && patch<9));
      if(supported(app))data.attach(selected,app);
      route = updateRoute(app);
      update.hidden = !route;
      if (route) {
        const version = route.target.version;
        preview.textContent = `Update to ${version} · Build ${route.target.buildId}. Save and verify your player-data export above to unlock the USB update.`;
        confirm.hidden = false;
        confirm.textContent = `Install ${version}`;
      }
    } else {
      factory.begin(selected, await navigator.serial.getPorts());
    }
  } catch (error) {
    if (error.name === "NotFoundError") {
      show("No port selected", "If the list was empty, follow the half-turn shown below. If you closed it by mistake, select Choose dial again.", "choose");
    } else {
      show("USB access unavailable", "Allow serial access in your desktop browser and select Choose dial again.");
    }
  } finally {
    connect.disabled = false;
  }
});

locate.onclick=async()=>{
  if(!port)return;
  const selected=port;locate.disabled=connect.disabled=true;
  try{
    if(!await readCompanion(selected))throw Error("Choose the dial again to read its identity.");
    const felt=await pulseCompanion(selected);
    show("Identify the dial",felt?"The selected Questwheel pulsed. Match the physical dial before continuing.":"Haptics unavailable on this dial.");
  }catch(error){show("Choose the dial again",error.message);}
  finally{locate.disabled=connect.disabled=false;}
};

confirm.addEventListener("click", async () => {
  if (!route || !port || connect.disabled || !data.saved) return;
  const selected = port;
  const selectedRoute = route;
  port = null;
  clearUpdate();
  hardware.hidden = true;
  connect.disabled = recovery.disabled = true;
  document.getElementById("data-controls").disabled=true;
  const progress = detail => show("Updating over USB", detail);
  try {
    progress("Checking the installed build and flash layout…");
    const published = await factoryRelease();
    if (published.sha256 !== selectedRoute.target.sha256 || published.version !== selectedRoute.target.version)
      throw Error("The release changed. Reload the installer.");
    await verifyLatest(published);
    const response = await fetch("./firmware/app.bin", {cache:"no-store"});
    if (!response.ok) throw Error("Could not download the firmware.");
    const bytes = new Uint8Array(await response.arrayBuffer());
    await verifyImage(bytes, selectedRoute.target);
    const source = await readCompanion(selected);
    if (!selectedRoute || updateRoute(source) !== selectedRoute) throw Error("Recheck the dial’s running firmware before installing.");
    const slot = await withProcessor(selected, { ESPLoader, Transport }, loader => install(loader, source, bytes, progress, data.checkpoint));
    progress("Restarting and waiting for the dial to confirm its build…");
    const deadline = Date.now() + 45000;
    while (Date.now() < deadline) {
      await new Promise(resolve => setTimeout(resolve, 1200));
      const app = await readCompanion(selected, 1200).catch(() => null);
      if (healthyTarget(app, slot, selectedRoute.target)) {
        show("USB update verified", `Questwheel ${app.version} (${app.channel}, ${app.slot}) · Build ID ${app.buildId}. On the dial, tap the top status arc and open Firmware to compare.`, "confirmed");
        return;
      }
    }
    throw Error("The dial has not confirmed the new build. Select Choose dial to read the installed version.");
  } catch (error) {
    show("Recheck the dial", error.message + " Reconnect if needed, then check the cable and installed build.");
  } finally {
    data.clear();connect.disabled = recovery.disabled = false;
  }
});

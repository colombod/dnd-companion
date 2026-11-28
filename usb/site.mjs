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
const fileInput = document.querySelector("#image");
const preview = document.querySelector("#preview");
const confirm = document.querySelector("#install");
const filter = { usbVendorId: 0x303a, usbProductId: 0x1001 };
let port;
const locate=document.querySelector("#locate"), setupLink=document.querySelector("#setup-link");
const withRom=(selected,action)=>withProcessor(selected,{ESPLoader,Transport},action);
const factory=factoryControls({show,withRom,choose:connect,connectedPorts:()=>navigator.serial.getPorts()});
let image;
let route;

function clearUpdate() {
  update.hidden = true;
  confirm.hidden = true;
  image = null;
  route = null;
  fileInput.value = "";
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
    if(factory.lost(selected)){port=null;return;}
    if(factory.busy || selected!==port)return;
    locate.hidden=setupLink.hidden=true;
    clearUpdate();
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
  port = null;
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
      show("Cable orientation confirmed", `Keep the plug this way. Companion ${app.version} (${app.channel}, ${app.slot})${build}.`, "confirmed", -1);
      locate.hidden=false;
      const [major,minor,patch]=app.version.split(".").map(Number);
      setupLink.hidden=major===0 && (minor<1 || (minor===1 && patch<9));
      route = updateRoute(app);
      update.hidden = !route;
      if (route) {
        const version = route.target.version;
        document.querySelector('label[for="image"]').textContent = `Choose the ${version} app-only firmware (.bin)`;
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
    show("Identify the dial",felt?"The selected Companion pulsed. Match the physical dial before continuing.":"Haptics unavailable on this dial.");
  }catch(error){show("Choose the dial again",error.message);}
  finally{locate.disabled=connect.disabled=false;}
};

fileInput.addEventListener("change", async () => {
  const file = fileInput.files[0];
  image = null;
  confirm.hidden = true;
  preview.textContent = "";
  if (!file || !route) return;
  const target = route.target;
  try {
    if (file.size !== target.size) throw Error(`Choose the ${target.version} app-only firmware file.`);
    const bytes = new Uint8Array(await file.arrayBuffer());
    await verifyImage(bytes, target);
    if (fileInput.files[0] !== file || route?.target !== target) return;
    image = bytes;
    preview.textContent = `Ready to install ${target.version} · Build ID ${target.buildId}. Keep the cable connected through the restart.`;
    confirm.hidden = false;
  } catch (error) {
    if (fileInput.files[0] === file) preview.textContent = error.message;
  }
});

confirm.addEventListener("click", async () => {
  if (!image || !port || connect.disabled) return;
  const selected = port;
  const bytes = image;
  const selectedRoute = route;
  port = null;
  clearUpdate();
  hardware.hidden = true;
  connect.disabled = true;
  const progress = detail => show("Updating over USB", detail);
  try {
    progress("Checking the installed build and flash layout…");
    const source = await readCompanion(selected);
    if (!selectedRoute || updateRoute(source) !== selectedRoute) throw Error("Recheck the dial’s running firmware before installing.");
    const slot = await withProcessor(selected, { ESPLoader, Transport }, loader => install(loader, source, bytes, progress));
    progress("Restarting and waiting for the dial to confirm its build…");
    const deadline = Date.now() + 45000;
    while (Date.now() < deadline) {
      await new Promise(resolve => setTimeout(resolve, 1200));
      const app = await readCompanion(selected, 1200).catch(() => null);
      if (healthyTarget(app, slot, selectedRoute.target)) {
        show("USB update verified", `Companion ${app.version} (${app.channel}, ${app.slot}) · Build ID ${app.buildId}. On the dial, tap the top status arc and open Firmware to compare.`, "confirmed");
        return;
      }
    }
    throw Error("The dial has not confirmed the new build. Choose Choose dial to read the installed version.");
  } catch (error) {
    show("Recheck the dial", error.message + " Reconnect if needed, then check the cable and installed build.");
  } finally {
    connect.disabled = false;
  }
});

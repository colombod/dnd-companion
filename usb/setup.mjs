import {openSetup} from "./setup-port.mjs";
const byId = id => document.getElementById(id);
const choose = byId("open"), close = byId("close"), settings = byId("settings");
const supported = !!navigator.serial && window.isSecureContext;
const network = byId("network"), characters = byId("characters");
let session, state, timer, polling = false, busy = false;
choose.disabled = !supported;
if (supported) byId("identity").textContent = "If the names match, unplug just the dial while the chooser is open. Reconnect it and select the row that reappears.";
function message(text) { byId("result").textContent = text; }
function reset() {
  clearInterval(timer); session = state = null; close.hidden = true; settings.hidden = true; byId("match").hidden = true; byId("pulse-result").textContent="";
  choose.hidden = false; byId("connection-heading").textContent="Connect your dial";
  choose.disabled = !supported; network.reset(); characters.reset(); network.elements.pass.type = "password";
  for (const name of ["library","saved","nearby","jobs"]) byId(name).replaceChildren();
  delete settings.dataset.saved; delete settings.dataset.nearby; delete settings.dataset.library;
  byId("identity").textContent = "Dial disconnected."; message("");
}
choose.onclick = async () => {
  choose.disabled = true;
  try {
    const port = await navigator.serial.requestPort({filters:[{usbVendorId:0x303a,usbProductId:0x1001}]});
    session = await openSetup(port, reset);
    const {version,build,dial} = session.identity;
    byId("identity").textContent = "Dial " + dial + " · Firmware " + version + " · Build " + build;
    await refresh(); close.hidden = false;choose.hidden=true;
    byId("connection-heading").textContent="Connected dial";
    byId("roster").textContent = state.library.map(row=>row[0]).join(" · ") || "Empty character library";
    byId("match").hidden=false;
    timer = setInterval(() => refresh().catch(error => message(error.message)),2000);
  } catch (error) {
    if (session) await session.close();
    byId("identity").textContent = error.name === "NotFoundError" ? "No port selected." : error.message;
    choose.disabled = !supported;
  }
};
close.onclick = () => session?.close();
byId("pulse").onclick=async()=>{
  if(!session)return;
  try{
    const result=await session.request("locate");
    byId("pulse-result").textContent=result.acknowledged?"Pulse sent. Did you feel it on your dial?":"Check the code on the dial.";
  }catch(error){byId("pulse-result").textContent=error.message;}
};
byId("use").onclick=()=>{if(session){byId("match").hidden=true;settings.hidden=false;}};
function button(text, action) {
  const node = document.createElement("button"); node.type = "button"; node.textContent = text; node.onclick = action; return node;
}
function item(text, ...actions) {
  const row = document.createElement("li");
  const name = document.createElement("strong"); name.textContent = text;
  const controls = document.createElement("div"); controls.className = "row-actions";
  controls.append(...actions); row.append(name, controls); return row;
}
function list(name, values, make) {
  const key = JSON.stringify(values);
  if (settings.dataset[name] === key) return;
  settings.dataset[name] = key;
  byId(name).replaceChildren(...values.map(make));
}
async function refresh() {
  if (!session || polling) return;
  const target = session;
  polling = true;
  try {
    const s = await target.request("status");
    if (target !== session) return;
    state = s;
    byId("network-state").textContent = !s.enabled ? "Wi-Fi is off. Turn it on in Device status on the dial to connect."
      : s.online ? "Connected to " + s.network : s.connecting ? "Connecting to " + s.connecting : "Offline. Choose or enter a table network.";
    byId("network-detail").textContent = s.networkMessage || "";
    byId("scan").disabled = !s.enabled || s.scanning || !!s.connecting;
    network.querySelector('[value="connect"]').disabled = !s.enabled || (!!s.connecting && !s.automaticJoin);
    list("nearby",s.nearby,([ssid]) => new Option(ssid,ssid));
    list("saved",s.saved,ssid => item(ssid,
      button("Connect saved",() => send("connect",{ssid,reuse:true},"Connection requested.")),
      button("Forget",() => confirm("Forget "+ssid+" on this dial?") && send("forget",{ssid},"Network forgotten."))));
    list("library",s.library,([name,detail,id]) => item(name+" · "+detail,
      button("Edit link",() => {
        const link = prompt("Replacement D&D Beyond character link","https://www.dndbeyond.com/characters/"+id);
        if (link) send("edit",{id:Number(id),link},"Checking the replacement link.");
      }),button("Remove",() => confirm("Remove "+name+" from this dial?") && send("remove",{id:Number(id)},"Character removed."))));
    byId("jobs").replaceChildren(...s.jobs.map(([id,msg]) => item(id+" · "+msg)));
    byId("review").hidden = !s.review;
    if (s.review) byId("change").textContent = s.review.before+" → "+s.review.after;
    byId("language").value = s.language; byId("art").value = s.pickerArt;
  } finally { polling = false; }
}
async function send(op,fields,ack) {
  if (!session || busy) return false;
  busy = true;
  try {
    await session.request(op,fields); message(ack); await refresh(); return true;
  } catch (error) { message(error.message); return false; }
  finally { busy = false; }
}
byId("scan").onclick = () => send("scan",{},"Scanning on the dial.");
byId("show").onchange = e => { network.elements.pass.type = e.target.checked ? "text" : "password"; };
network.onsubmit = async e => {
  e.preventDefault();
  const ssid = network.elements.ssid.value, pass = network.elements.pass.value;
  const op = e.submitter?.value || "connect";
  if (await send(op,{ssid,pass,reuse:!pass && state.saved.includes(ssid)},op==="save"?"Network saved.":"Connection requested.")) {
    network.elements.pass.value = ""; network.elements.pass.type = "password"; byId("show").checked = false;
  }
};
characters.onsubmit = async e => {
  e.preventDefault(); if (await send("add",{link:characters.elements.link.value},"Character import queued.")) characters.reset();
};
byId("language").onchange = e => send("language",{language:e.target.value},"Language saved.");
byId("art").onchange = e => send("picker",{mode:e.target.value},"Picker appearance saved.");
for (const [id,apply] of [["apply",true],["keep",false]]) byId(id).onclick = () => {
  if (state?.review) send("review",{id:state.review.ticket,apply},"Review saved.");
};

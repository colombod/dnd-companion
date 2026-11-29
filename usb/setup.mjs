import {openSetup} from "./setup-port.mjs";
import {usbSettingsApi} from "./settings-api.mjs";

const byId = id => document.getElementById(id);
const choose = byId("open"), close = byId("close"), settings = byId("settings");
const supported = !!navigator.serial && window.isSecureContext;
const localeModules = {
  en: () => import("./settings-en.mjs"),
  it: () => import("./settings-it.mjs"),
  es: () => import("./settings-es.mjs"),
};
let session, stopForm, generation = 0, formGeneration = 0;
let translate = text => text;
function showIdentity(message) { byId("identity").textContent = message; }
async function language(code) {
  const selected = Object.hasOwn(localeModules, code) ? code : "en";
  return {selected, ui:await localeModules[selected]()};
}
function localizeShell(code, ui) {
  document.documentElement.lang = code;
  translate = message => ui.messages[message] || message;
  for (const node of document.querySelectorAll("[data-label]")) node.textContent = translate(node.dataset.label);
}
function clearForm() {
  ++formGeneration;
  stopForm?.();stopForm = null;
  settings.replaceChildren(); settings.hidden = true; byId("compatibility").hidden = true;
}
function disconnected() {
  ++generation;
  clearForm(); session = null;
  choose.hidden = false; choose.disabled = !supported; close.hidden = true; byId("match").hidden = true;
  byId("pulse-result").textContent = ""; byId("roster").textContent = "";
  byId("connection-heading").textContent = translate("Connect your dial");
  showIdentity(translate("Dial disconnected."));
}
async function showForm(target, code) {
  clearForm();
  const version = formGeneration;
  const {selected, ui} = await language(code);
  if (session !== target || version !== formGeneration) return;
  localizeShell(selected, ui);
  byId("connection-heading").textContent = translate("Connected dial");
  byId("match").hidden = true;
  const form = document.createElement("div");
  form.className = "setup-form"; form.innerHTML = ui.markup;
  settings.replaceChildren(form); settings.hidden = false;
  const current = () => session === target && version === formGeneration;
  const api = usbSettingsApi(target, translate);
  stopForm = ui.mountSettings(form, (path, options) => {
    if (!current()) return Promise.reject(new Error(translate("Dial disconnected.")));
    return api(path, options);
  }, selected, next => { if (current()) showForm(target, next); }, target.identity.artwork === 1, target.identity.portraitEditing === true);
  const compatibility = byId("compatibility");
  compatibility.textContent = translate(target.identity.artwork === 1 ? "Update the dial firmware to edit portraits." : "Update the dial firmware for USB artwork.");
  compatibility.hidden = target.identity.artwork === 1 && target.identity.portraitEditing === true;
}

async function initialize() {
  const {selected, ui} = await language(navigator.language.split("-")[0]);
  localizeShell(selected, ui);
  choose.disabled = !supported;
  showIdentity(translate(supported ? "Select the dial’s USB port. If the names match, select the row that reappears when you reconnect it." : "Open this page in desktop Chrome or Edge."));
}
choose.onclick = async () => {
  choose.disabled = true;
  const attempt = ++generation;
  try {
    const port = await navigator.serial.requestPort({filters:[{usbVendorId:0x303a,usbProductId:0x1001}]});
    const target = await openSetup(port, () => {if (attempt === generation) disconnected();});
    session = target;
    const state = await target.request("status");
    const {selected, ui} = await language(state.language);
    if (session !== target) return;
    localizeShell(selected,ui);
    const {version, build, dial} = target.identity;
    showIdentity("Dial "+dial+" · Firmware "+version+" · Build "+build);
    byId("connection-heading").textContent = translate("Connected dial");
    byId("roster").textContent = state.library.map(row => row[0]).join(" · ") || translate("Empty character library");
    choose.hidden = true; close.hidden = false; byId("match").hidden = false;
    byId("use").onclick = () => {if(session === target) showForm(target,state.language);};
  } catch (error) {
    if (session) await session.close();
    showIdentity(error.name === "NotFoundError" ? translate("No port selected.") : error.message);
    choose.disabled = !supported;
  }
};
close.onclick = () => session?.close();
byId("pulse").onclick = async () => {
  const target = session;
  if (!target) return;
  try {
    const reply = await target.request("locate");
    if (session === target) byId("pulse-result").textContent = translate(reply.acknowledged ? "Pulse sent. Did you feel it on your dial?" : "Check the code on the dial.");
  } catch (error) { if (session === target) byId("pulse-result").textContent = error.message; }
};
initialize().catch(error => showIdentity(error.message));

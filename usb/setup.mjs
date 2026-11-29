import {dialFilter, findDials, openSetup} from "./setup-port.mjs";
import {usbSettingsApi} from "./settings-api.mjs";

const byId = id => document.getElementById(id);
const choose = byId("open"), close = byId("close"), settings = byId("settings");
const browse = byId("browse"), found = byId("found"), use = byId("use");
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
  found.replaceChildren(); found.hidden = true;
  choose.hidden = browse.hidden = false; choose.disabled = browse.disabled = !supported; close.hidden = true; byId("match").hidden = true;
  byId("pulse-result").textContent = "";
  use.disabled = false;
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
  choose.disabled = browse.disabled = !supported;
  showIdentity(translate(supported ? "Find previously connected dials, or choose a USB port for a new dial." : "Open this page in desktop Chrome or Edge."));
}
function dialLabel({dial, version, build}) {
  return translate("Dial") + " " + dial + " · Firmware " + version + " · Build " + build;
}
function clearChoices() {
  found.replaceChildren(); found.hidden = true;
  choose.disabled = browse.disabled = true;
  return ++generation;
}
async function selectDial(port, attempt, expected) {
  let target;
  try {
    target = await openSetup(port, () => { if (target && session === target) disconnected(); });
    if (generation !== attempt) { await target.close(); return; }
    if (expected && expected.dial !== target.identity.dial) {
      await target.close();
      throw Error(translate("The dial changed. Find dials again."));
    }
    session = target;
    showIdentity(dialLabel(target.identity));
    byId("connection-heading").textContent = translate("Connected dial");
    choose.hidden = browse.hidden = true; close.hidden = false;
    byId("match").hidden = false;
    byId("pulse").focus();
  } catch (error) {
    if (generation === attempt) showIdentity(error.message);
  } finally {
    if (generation === attempt) choose.disabled = browse.disabled = false;
  }
}
choose.onclick = async () => {
  const attempt = clearChoices();
  showIdentity(translate("Looking for dials…"));
  try {
    const candidates = await findDials(await navigator.serial.getPorts());
    if (generation !== attempt) return;
    showIdentity(translate(candidates.length ? "Choose the code shown on your dial." : "No available dials found. Choose a USB port or close other serial tools and try again."));
    for (const {port, identity} of candidates) {
      const row = document.createElement("button");
      row.type = "button"; row.className = "quiet";
      const code = document.createElement("strong"), build = document.createElement("small");
      code.textContent = translate("Dial") + " " + identity.dial;
      build.textContent = "Firmware " + identity.version + " · Build " + identity.build;
      row.append(code, build);
      row.onclick = () => selectDial(port, clearChoices(), identity);
      found.append(row);
    }
    found.hidden = !candidates.length;
    found.firstElementChild?.focus();
  } catch (error) {
    if (generation === attempt) showIdentity(error.message);
  } finally {
    if (generation === attempt) choose.disabled = browse.disabled = false;
  }
};
browse.onclick = async () => {
  const attempt = clearChoices();
  try {
    const port = await navigator.serial.requestPort({filters:[dialFilter]});
    if (attempt === generation) await selectDial(port, attempt);
  } catch (error) {
    if (generation === attempt) showIdentity(error.name === "NotFoundError" ? translate("No port selected.") : error.message);
  } finally {
    if (generation === attempt) choose.disabled = browse.disabled = false;
  }
};
if (supported) navigator.serial.addEventListener("disconnect", () => {
  if (!session && (!found.hidden || choose.disabled)) disconnected();
});
use.onclick = async () => {
  const target = session;
  if (!target || use.disabled) return;
  use.disabled = true;
  try {
    const state = await target.request("status");
    if (session === target) await showForm(target, state.language);
  } catch (error) {
    if (session === target) showIdentity(error.message);
  } finally { if (session === target) use.disabled = false; }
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

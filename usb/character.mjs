import {characterProblem} from "./character-file.mjs";

const language = navigator.language.split("-")[0];
const selected = ["it","es"].includes(language) ? language : "en";
const {blankCharacter, characterFields, downloadCharacter, modifierNames, slug, messages} =
  await import(`./character-fields-${selected}.mjs`);
const t = text => messages[text] || text;
document.documentElement.lang = selected;
document.title = t("Character editor") + " · Questwheel";
for (const node of document.querySelectorAll("[data-label]")) node.textContent = t(node.textContent);

const el = id => document.getElementById(id);
const form = el("editor"), fields = el("fields"), upload = el("upload");
const modifierKeys = new Set(modifierNames.map(slug));
let read = characterFields(fields, blankCharacter());
let dirty = false;
form.addEventListener("input", () => { dirty = true; });
form.addEventListener("click", event => {
  if (event.target.closest('#fields button')) dirty = true;
});
el("open-file").disabled = el("download").disabled = false;
el("open-file").onclick = () => { upload.value = ""; upload.click(); };
upload.onchange = async () => {
  const attachment = upload.files[0];
  if (!attachment) return;
  const status = el("open-status");
  try {
    if (attachment.size > 16384) throw Error(t("Choose a version 1 Questwheel character file."));
    const file = JSON.parse(await attachment.text());
    const problem = characterProblem(file, modifierKeys);
    if (problem) throw Error(t(problem));
    if (dirty && !confirm(t("Replace your unsaved edits with this file?"))) return;
    read = characterFields(fields, file);
    dirty = false;
    status.textContent = attachment.name;
    el("save-status").textContent = "";
  } catch (error) {
    status.textContent = error instanceof SyntaxError ? t("Choose a version 1 Questwheel character file.") : error.message;
  }
};
form.addEventListener("invalid", event => {
  for (let node = event.target.parentElement; node && node !== form; node = node.parentElement)
    if (node.tagName === "DETAILS") node.open = true;
}, true);
form.onsubmit = event => {
  event.preventDefault();
  const file = read();
  const problem = characterProblem(file, modifierKeys);
  if (problem) { el("save-status").textContent = t(problem); return; }
  downloadCharacter(file);
  dirty = false;
  el("save-status").textContent = t("Character file ready in your downloads.");
};

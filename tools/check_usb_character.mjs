import assert from "node:assert/strict";
import {readFile} from "node:fs/promises";
import {resolve} from "node:path";
import {pathToFileURL} from "node:url";
import test from "node:test";
import {characterProblem} from "../usb/character-file.mjs";

const site = process.env.COMPANION_USB_SITE || ".build/usb-site";
const fields = await import(pathToFileURL(resolve(site, "character-fields-en.mjs")).href);
const keys = new Set(fields.modifierNames.map(fields.slug));
const caster = JSON.parse(await readFile(new URL("./test_support/local-characters/caster.json", import.meta.url)));
const martial = JSON.parse(await readFile(new URL("./test_support/local-characters/martial.json", import.meta.url)));

test("browser accepts both dial fixtures with their extension data", () => {
  for (const character of [caster,martial]) assert.equal(characterProblem(character,keys),"");
});

test("a multiclass spell list fits the portable format up to 24 entries", () => {
  const spells = Array.from({length:24}, (_,i) => ({name:"Spell "+i,level:1}));
  assert.equal(characterProblem({...caster,spells},keys),"");
  assert.ok(characterProblem({...caster,spells:[...spells,spells[0]]},keys));
});

test("web editor rejects incompatible files and over-budget UTF-8 values before download", () => {
  for (const changes of [
    {version:2}, {maxHP:0}, {scores:[10]}, {name:"é".repeat(32)}, {slots:[1.5]},
    {modifiers:{arcana:101}}, {modifiers:{foo:1}}, {attacks:[{name:"Blade",toHit:1,damage:"1d8+bad"}]},
    {resources:[{id:1,name:"A",uses:1},{id:1,name:"B",uses:2}]}, {extensions:{notes:"è".repeat(1800)}}
  ]) assert.ok(characterProblem({...caster,...changes},keys), JSON.stringify(changes));
});

test("Files opens a preview before connecting to the dial and preserves it on an invalid replacement", async () => {
  const {runInNewContext} = await import("node:vm");
  const {execFileSync} = await import("node:child_process");
  const controller = execFileSync("python3", ["-c", [
    "from pathlib import Path",
    "import sys",
    "sys.path.insert(0, 'tools')",
    "from setup_assets import setup_renderer",
    "print(setup_renderer(Path('.'), 'en')('local-editor.js'))"
  ].join("\n")], {encoding:"utf8"});
  const controls = new Map();
  function el(id) {
    if (!controls.has(id)) controls.set(id, {parentElement:{}, removeAttribute(){}, focus(){}, showModal(){this.open=true}});
    return controls.get(id);
  }
  let preview, requests = 0;
  class FileReader {
    readAsText(file) { this.result=file.text; this.onload(); }
  }
  runInNewContext(controller, {el, FileReader, crypto, characterProblem,artwork:true,portraitEditing:true,
    modifierNames:fields.modifierNames, slug:fields.slug, state:{library:[]},
    characterFields:(_root,file)=>{preview=file; return ()=>file},
    requestSetup:()=>{++requests; throw Error("Dial disconnected")},
  });
  function choose(text) { return el("localUpload").onchange({target:{files:[{text,size:text.length}]}}); }
  await choose("\uFEFF"+JSON.stringify(martial));
  assert.equal(el("localEditor").open,true);
  assert.equal(preview.name,"Ember Vale");
  assert.equal(preview.maxHP,29);
  await choose("{");
  assert.equal(el("localError").textContent,"Choose a Questwheel character JSON file.");
  assert.equal(preview.name,"Ember Vale");
  assert.equal(requests,0);
});

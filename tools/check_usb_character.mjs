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

test("web editor rejects incompatible files and over-budget UTF-8 values before download", () => {
  for (const changes of [
    {version:2}, {maxHP:0}, {scores:[10]}, {name:"é".repeat(32)}, {slots:[1.5]},
    {modifiers:{arcana:101}}, {modifiers:{foo:1}}, {attacks:[{name:"Blade",toHit:1,damage:"1d8+bad"}]},
    {resources:[{id:1,name:"A",uses:1},{id:1,name:"B",uses:2}]}, {extensions:{notes:"è".repeat(1800)}}
  ]) assert.ok(characterProblem({...caster,...changes},keys), JSON.stringify(changes));
});

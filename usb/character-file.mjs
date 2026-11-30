// These are the v1 limits accepted by localchar::convert on the dial.
const utf8 = new TextEncoder();
const object = value => value !== null && typeof value === "object" && !Array.isArray(value);
const integer = (value, min, max) => Number.isInteger(value) && value >= min && value <= max;
const label = (value, max) => typeof value === "string" && value.trim().length > 0 &&
  !/[\u0000-\u001f\u007f]/.test(value) && utf8.encode(value).length <= max;

function attackDice(text) {
  if (!label(text, 24)) return false;
  const match = /^ *\+?(\d+)[dD] *\+?(\d+) *(?:[+-] *(\d+) *)?$/.exec(text);
  return !!match && integer(Number(match[1]), 1, 100) && integer(Number(match[2]), 2, 100) &&
    Number(match[3] || 0) <= 1000;
}

export function characterProblem(file, modifierKeys) {
  if (!object(file) || file.format !== "questwheel.character" || file.version !== 1)
    return "Choose a version 1 Questwheel character file.";
  if (!label(file.name, 63) || ("class" in file && !label(file.class, 96)) ||
      !integer(file.level, 1, 20) || !integer(file.maxHP, 1, 9999))
    return "Check the name, class, level and maximum HP.";
  if (!Array.isArray(file.scores) || file.scores.length !== 6 || !file.scores.every(n => integer(n, 1, 30)))
    return "Enter six ability scores from 1 to 30.";
  if ("modifiers" in file && (!object(file.modifiers) ||
      !Object.entries(file.modifiers).every(([key,n]) => modifierKeys.has(key) && integer(n, -100, 100))))
    return "Check your skill, check and save modifiers.";
  function validList(key, max, valid) {
    return !(key in file) || (Array.isArray(file[key]) && file[key].length <= max && file[key].every(valid));
  }
  if (!validList("attacks", 12, a => object(a) && label(a.name, 60) && integer(a.toHit, -100, 100) && attackDice(a.damage)))
    return "Check the attacks. Use damage dice such as 1d8+3.";
  if (!validList("slots", 9, n => integer(n, 0, 99)) ||
      !validList("spells", 24, s => object(s) && label(s.name, 60) && integer(s.level, 0, 9)))
    return "Check spell names, levels and slot counts.";
  if (!validList("resources", 10, r => object(r) && label(r.name, 60) && integer(r.id, 1, 65535) && integer(r.uses, 0, 9999)) ||
      (file.resources && new Set(file.resources.map(r => r.id)).size !== file.resources.length))
    return "Each resource needs a name, a unique ID and a use count.";
  if (utf8.encode(JSON.stringify(file)).length > 3500) return "Shorten the file to fit the dial’s 3,500-byte limit.";
  // USB wraps the file in a request object. Leave room in the firmware JSON reader's nesting budget.
  let level = [file];
  for (let depth = 1; level.length; ++depth) {
    if (depth > 9) return "Use fewer nested objects in the character file.";
    level = level.flatMap(Object.values).filter(v => v !== null && typeof v === "object");
  }
  return "";
}

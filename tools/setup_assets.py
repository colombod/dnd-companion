"""Render the shared player setup form for the flash-resident portal and Web Serial."""
from html import escape
import json
import re

LANGUAGES = ("en", "it", "es")


def setup_renderer(root, lang):
    catalog = json.loads((root / "locales/dial.json").read_text())
    catalog.update(json.loads((root / "locales/phone.json").read_text()))
    def translate(match):
        context, key = match.groups()
        value = key if lang == "en" else catalog[key][lang]
        return json.dumps(value, ensure_ascii=False) if context == "js" else escape(value)
    def render(name):
        source = (root / "firmware/phone" / name).read_text().replace("{{lang}}", lang)
        if name == "settings.js":
            validator = (root / "usb/character-file.mjs").read_text().replace(
                "export function characterProblem(", "function characterProblem(")
            errors = json.loads((root / "locales/editor.json").read_text())
            if lang != "en":
                validator = re.sub(r'return "([^"]+)";', lambda m:
                    "return " + json.dumps(errors[m[1]][lang], ensure_ascii=False) + ";", validator)
            editor = "\n".join((validator, render("character-fields.js"), render("artwork-frame.js"), render("local-editor.js")))
            source = source.replace("/* local-character-editor */", editor)
        return re.sub(r"\{\{(js|html):([^{}]+)\}\}", translate, source)
    return render


def render_setup(root, lang):
    render = setup_renderer(root, lang)
    return render("setup.html"), render("controls.html"), render("settings.js")


def write_usb_settings(root, output):
    messages = {}
    editor = json.loads((root / "locales/editor.json").read_text())
    for name in ("dial", "phone", "usb"):
        messages.update(json.loads((root / "locales" / (name + ".json")).read_text()))
    # Only ship the desktop shell and transport acknowledgements outside the shared form.
    keys = set(json.loads((root / "locales/usb.json").read_text()))
    keys.update(re.findall(r'"([^"\n]+)"', (root / "usb/settings-api.mjs").read_text()))
    for lang in LANGUAGES:
        _, markup, controller = render_setup(root, lang)
        standalone = setup_renderer(root, lang)("character-fields.js")
        (output / f"character-fields-{lang}.mjs").write_text(
            "export const messages = " + json.dumps({k:v[lang] for k,v in editor.items()} if lang != "en" else {}, ensure_ascii=False) + ";\n" +
            standalone + "\nexport {blankCharacter, characterFields, downloadCharacter, modifierNames, slug};\n")
        (output / f"settings-{lang}.mjs").write_text(
            "export const messages = " + json.dumps({k:messages[k][lang] for k in sorted(keys & messages.keys())} if lang!="en" else {}, ensure_ascii=False) + ";\n" +
            "export const markup = " + json.dumps(markup, ensure_ascii=False) + ";\nexport " + controller)

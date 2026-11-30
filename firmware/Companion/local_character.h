#pragma once

#include "sheet.h"

namespace localchar {
// Marker in the roll snapshot's unused header byte; older linked saves have zero.
constexpr uint8_t sourceMarker = 0x51;
constexpr size_t fileLimit = 3500;
constexpr size_t spellLimit = 24;
inline bool owns(const Sheet &sheet) { return sheet.rolls.reserved == sourceMarker; }

inline bool number(JsonVariantConst value, int low, int high) {
    return value.is<int>() && value.as<int>() >= low && value.as<int>() <= high;
}
inline bool label(JsonVariantConst value, size_t max) {
    if (!value.is<const char *>()) return false;
    auto text = value.as<JsonString>();
    if (!text.size() || text.size() > max || std::strlen(text.c_str()) != text.size()) return false;
    bool visible = false;
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned char c = text.c_str()[i];
        if (c < 32 || c == 127) return false;
        visible |= c != ' ';
    }
    return visible;
}
inline bool list(JsonObjectConst input, const char *key, size_t limit) {
    auto v = input[key];
    return v.isUnbound() || (v.is<JsonArrayConst>() && v.size() <= limit);
}
inline const char *convert(JsonObjectConst file, uint32_t id, Sheet &sheet, JsonDocument &book) {
    if (file["format"] != "questwheel.character" || !number(file["version"], 1, 1))
        return "Unrecognized character file";
    if (!id || !label(file["name"], sizeof(sheet.name)-1) || !number(file["level"],1,20) ||
        !number(file["maxHP"],1,vitals::limit)) return "Check name, level and maximum HP";
    if (!file["class"].isUnbound() && !label(file["class"],96)) return "Check class name";
    auto scores = file["scores"].as<JsonArrayConst>();
    if (scores.size() != 6) return "Enter six ability scores";
    Sheet next{};
    next.id = id;
    strcpy(next.name,file["name"].as<const char *>());
    next.level = file["level"];
    snprintf(next.classes,sizeof(next.classes),"%s %u",file["class"] | "Level",next.level);
    next.rolls.version = 1;
    next.rolls.reserved = sourceMarker;
    for (int i=0; i<6; ++i) {
        if (!number(scores[i],1,30)) return "Ability scores must be 1 to 30";
        next.rolls.scores[i] = scores[i];
    }
    auto modifiers = file["modifiers"].as<JsonObjectConst>();
    if (!file["modifiers"].isUnbound() && modifiers.isNull()) return "Check roll modifiers";
    unsigned matched = 0;
    for (int i=0; i<checks::count; ++i) {
        auto &row = next.rolls.rows[i];
        row.ability = i<checks::plain ? checks::skills[i].ability : (i-checks::plain)%6;
        char key[32];
        if (i<checks::plain) snprintf(key,sizeof(key),"%s",checks::skills[i].slug);
        else snprintf(key,sizeof(key),"%s-%s",checks::slugs[row.ability],i<checks::saves?"check":"save");
        if (!modifiers[key].isUnbound()) {
            if (!number(modifiers[key],-100,100)) return "Check roll modifiers";
            row.flags = checks::Override;
            row.overrideTotal = modifiers[key];
            ++matched;
        }
    }
    if (matched != modifiers.size()) return "Unknown roll modifier";
    if (!list(file,"attacks",12) || !list(file,"spells",spellLimit) ||
        !list(file,"slots",9) || !list(file,"resources",10)) return "Check character lists";
    if (measureJson(file)>fileLimit) return "Character file too large";
    book.clear();
    book["local"] = file; // Retain optional extensions for future editors.
    book["schema"] = casting::version;
    book["revision"] = casting::importRevision;
    book["poolsKnown"] = true;
    book["health"]["hint"] = file["maxHP"];
    auto limits = book["limits"].to<JsonArray>();
    for (auto value:file["slots"].as<JsonArrayConst>()) {
        if (!number(value,0,99)) return "Check spell slot counts";
        limits.add(value);
    }
    auto actions = book["actions"].to<JsonArray>();
    for (auto a:file["attacks"].as<JsonArrayConst>()) {
        if (!label(a["name"],60) || !number(a["toHit"],-100,100) ||
            !label(a["damage"],24) || !moves::readDice(a["damage"]).valid()) return "Check attack name, bonus and damage dice";
        auto row=actions.add<JsonObject>();
        row["name"]=a["name"]; row["toHit"]=a["toHit"]; row["die"]=a["damage"]; row["time"]=1;
    }
    auto spells = book["spells"].to<JsonArray>();
    for (auto s:file["spells"].as<JsonArrayConst>()) {
        if (!label(s["name"],60) || !number(s["level"],0,9)) return "Check spell name and level";
        auto row=spells.add<JsonObject>();
        row["name"]=s["name"]; row["lv"]=s["level"]; row["usesSlot"]=s["level"].as<int>()>0; row["time"]=1;
    }
    auto items = book["pack"].to<JsonArray>();
    for (auto r:file["resources"].as<JsonArrayConst>()) {
        if (!label(r["name"],60) || !number(r["id"],1,65535) || !number(r["uses"],0,9999))
            return "Check resource name, ID and uses";
        for (auto item:items) if (item["id"]==r["id"]) return "Resource IDs must be unique";
        auto item=items.add<JsonObject>();
        item["id"]=r["id"]; item["qty"]=r["uses"]; item["name"]=r["name"];
    }
    if (book.overflowed()) return "Could not prepare character";
    next.bookVersion=casting::version; next.bookRevision=casting::importRevision;
    sheet=next;
    return nullptr;
}
}

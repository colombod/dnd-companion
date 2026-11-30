// Host adapter: use the same Beyond importer and portable-file validator as the dial.
#include "../firmware/Companion/local_character.h"
#include <iostream>
#include <set>
#include <sstream>
#include <string>

static void omit(const char *field, const char *name) {
    std::cerr << "Review " << field << ": " << name << "\n";
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    Sheet sheet{};
    JsonDocument book, file;
    std::ostringstream input;
    input << std::cin.rdbuf();
    std::istringstream sheetInput(input.str());
    if (auto error = parseSheet(sheetInput, std::stoul(argv[1]), sheet, &book)) {
        std::cerr << error << "\n";
        return 1;
    }
    file["format"] = "questwheel.character";
    file["version"] = 1;
    file["name"] = *argv[2] ? argv[2] : sheet.name;
    std::string classes = sheet.classes;
    if (classes.find(" / ") == std::string::npos) classes.erase(classes.rfind(' '));
    file["class"] = classes;
    file["level"] = sheet.level;
    file["maxHP"] = book["health"]["hint"];
    for (auto score : sheet.rolls.scores) file["scores"].add(score);
    for (int i = 0; i < checks::count; ++i) {
        int total;
        if (!checks::Prepared(sheet.rolls, sheet.level, i).modifier(total)) {
            omit("unresolved roll", checks::name(i));
            continue;
        }
        const int ability = i < checks::plain ? checks::skills[i].ability : (i - checks::plain) % 6;
        if (total == dnd::abilityModifier(sheet.rolls.scores[ability])) continue;
        std::string key = i < checks::plain ? checks::skills[i].slug :
            std::string(checks::slugs[ability]) + (i < checks::saves ? "-check" : "-save");
        file["modifiers"][key] = total;
    }
    auto bond = equipment::resolveBond(book.as<JsonObjectConst>(), 0);
    for (auto row : book["actions"].as<JsonArrayConst>()) {
        if (row["defense"] == true) continue;
        auto roll = bond.roll(row);
        auto damage = moves::readDice(row["die"] | "");
        const char *name = row["name"] | "";
        if (!damage.valid() || !roll["toHit"].is<int>() || roll["weaponReview"] == true ||
            file["attacks"].size() >= 12 || !localchar::label(row["name"],60)) {
            omit("action outside portable attack format", name);
            continue;
        }
        damage.bonus += roll["weaponBonus"] | 0;
        std::string expression = std::to_string(damage.count) + "d" + std::to_string(damage.sides);
        if (damage.bonus) expression += (damage.bonus > 0 ? "+" : "") + std::to_string(damage.bonus);
        auto attack = file["attacks"].add<JsonObject>();
        attack["name"] = name;
        attack["toHit"] = roll["toHit"];
        attack["damage"] = expression;
    }
    auto caps = book["limits"].as<JsonArrayConst>();
    if (book["poolsKnown"] == true) {
        int last = 8;
        while (last >= 0 && !(caps[last] | 0)) --last;
        for (int i = 0; i <= last; ++i) file["slots"].add(caps[i]);
    } else omit("spell slots", "check totals on the sheet");
    std::set<std::pair<std::string,int>> seen;
    for (auto spell : book["spells"].as<JsonArrayConst>()) {
        const char *name = spell["name"] | "";
        int level = spell["lv"] | 0;
        if (!seen.emplace(name,level).second) continue;
        if (file["spells"].size() >= localchar::spellLimit || !localchar::label(spell["name"],60)) {
            omit("spell outside portable list", name);
            continue;
        }
        auto saved = file["spells"].add<JsonObject>();
        saved["name"] = name;
        saved["level"] = level;
    }
    std::set<unsigned> resourceIds;
    auto counter = [&](unsigned id, std::string name, int uses) {
        if (file["resources"].size() >= 10 || name.size() > 60 || uses < 0 || uses > 9999) {
            omit("resource outside portable list", name.c_str()); return;
        }
        while (!resourceIds.insert(id).second) id = id % 65535 + 1;
        auto item = file["resources"].add<JsonObject>();
        item["id"] = id; item["name"] = name; item["uses"] = uses;
    };
    for (int i = 0; i < 9; ++i) if ((caps[9+i] | 0) > 0)
        counter(i+1, "Level " + std::to_string(i+1) + " pact slots", caps[9+i]);
    if ((book["spMax"] | 0) > 0) counter(10,"Sorcery points",book["spMax"]);
    // Beyond provides usage formulas separately from attack rolls. Only translate
    // fixed and additive pools whose inputs are present in this sheet.
    JsonDocument usageFilter, usage;
    for (auto group : {"class","race","feat","background"}) {
        auto action = usageFilter["data"]["actions"][group][0];
        action["name"] = action["id"] = action["limitedUse"] = true;
    }
    std::istringstream usageInput(input.str());
    if (deserializeJson(usage,usageInput,DeserializationOption::Filter(usageFilter),
                        DeserializationOption::NestingLimit(60))) return 1;
    for (auto group : usage["data"]["actions"].as<JsonObjectConst>()) {
        for (auto action : group.value().as<JsonArrayConst>()) {
            auto uses = action["limitedUse"].as<JsonObjectConst>();
            const char *name = action["name"] | "";
            if (!name[0] || uses.isNull() || !strcmp(name,"Font of Magic: Sorcery Points")) continue;
            int base = uses["maxUses"] | 0;
            int ability = uses["statModifierUsesId"] | 0;
            bool prof = uses["useProficiencyBonus"] == true;
            if (base < 0 || (ability && (ability < 1 || ability > 6 || (uses["operator"] | 1) != 1))
                || (prof && (uses["proficiencyBonusOperator"] | 1) != 1) || !action["id"].as<uint32_t>()) {
                omit("unresolved resource",name); continue;
            }
            if (ability) base += dnd::abilityModifier(sheet.rolls.scores[ability-1]);
            if (prof) base += dnd::proficiencyBonus(sheet.level);
            if (base > 0) counter(11 + action["id"].as<uint32_t>() % 65525, name, base);
        }
    }
    for (auto item : book["pack"].as<JsonArrayConst>()) {
        counter(11 + item["id"].as<uint32_t>() % 65525, item["name"] | "", item["qty"] | 0);
    }
    Sheet local{};
    JsonDocument localBook;
    if (auto error = localchar::convert(file.as<JsonObjectConst>(), 0x80000001, local, localBook)) {
        std::cerr << "Cannot import the converted character: " << error << "\n"; return 1;
    }
    serializeJsonPretty(file, std::cout);
    std::cout << "\n";
}

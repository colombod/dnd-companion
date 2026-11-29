"""Synthetic level-five public-sheet envelopes for the four edition-specific combat turns."""
import json


def profile(index):
    monk = index >= 2
    modern = index % 2 == 1
    class_name = "Monk" if monk else "Paladin"
    weapon = "Quarterstaff" if monk else "Longsword"
    definition = {"name": class_name, "id": [4, 2190881, 11, 2190880][index], "canCastSpells": not monk}
    if not monk:
        definition["spellRules"] = {"levelSpellSlots": [[0]] * 5 + [[4, 2]], "multiClassSpellSlotDivisor": 2,
                                    "multiClassSpellSlotRounding": 2}
    data = {"id": 900001 + index, "name": f"{class_name} {2024 if modern else 2014}",
            "classes": [{"id": 1, "level": 5, "isStartingClass": True, "definition": definition}],
            "stats": [{"id": i, "value": n} for i, n in enumerate([10 if monk else 18, 18 if monk else 12, 14, 10, 16, 12], 1)],
            "modifiers": {"class": [{"type": "proficiency", "subType": "simple-weapons"}]},
            "classSpells": [{"characterClassId": 1, "spells": []}], "actions": {"class": []}, "baseHitPoints": 35,
            "inventory": [{"id": 7, "equipped": True, "definition": {"name": weapon, "type": weapon,
                           "attackType": 1, "categoryId": 1 if monk else 2, "filterType": "Weapon",
                           "damage": {"diceString": "1d6" if monk else "1d8"},
                           "damageType": "bludgeoning" if monk else "slashing", "properties": []}}]}
    return json.dumps({"success": True, "data": data}, separators=(",", ":"))

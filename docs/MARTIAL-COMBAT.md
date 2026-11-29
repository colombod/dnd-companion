# A martial turn on the dial

This guide covers the development build on the Waveshare 1.8-inch knob. The public 0.1.10 guide describes the released controls. Refresh the character and accept the sheet update to load its weapon, unarmed and class data. Existing cached books keep their original rolls until refreshed.

### Attack with your equipped weapon

1. On the sheet, turn or swipe to **Spells / Actions** and tap **Actions**. Choose the equipped weapon, select the grip for a versatile weapon, then tap **Roll attack**.
2. Tap **Start turn** if tracking is off. **Attack 2** means the Attack action offers two swings. Choose **Attack**, set advantage or disadvantage by touch, then spin. Tap the total or **Resolve attack** after the die settles.
3. Compare the roll with the target at the table. Tap **Miss**, **Hit** or **Critical**. A natural 1 can only miss. A natural 20 hits, with **Hit** available if the target negates the critical. Review the damage and any Smite cost. **Confirm** records the swing and rolls the damage. The first swing spends the action even on a miss. The next swing uses the remaining attack.
4. **Next** returns to attack choices. **Undo** on the receipt restores the turn and resource state immediately before that swing. Return to the sheet’s **Turn** page to begin the next turn.

### Paladin

| Rule | 2014 Paladin | 2024 Paladin |
| --- | --- | --- |
| Eligible hit | Melee weapon hit | Melee weapon hit or damaging Unarmed Strike |
| Payment | Choose an available spell slot, including Pact Magic | Choose a slot or the available level-2 feature’s free casting |
| Timing | May spend on each eligible hit | Uses the bonus action. A slotted casting also checks the tracked spell-slot casting limit for this turn |
| Recovery | Each slot follows its own recovery rules | The free casting returns on a long rest |

On the confirmation screen, tap **No Smite** or turn the ring to cycle through eligible payments. Tap the target type for a Fiend or Undead. Each change updates the damage formula before you commit. When no payment is eligible, the preview shows the weapon damage alone. The receipt separates the weapon damage from radiant damage. [(2014) Divine Smite](https://www.dndbeyond.com/sources/dnd/basic-rules-2014/classes#Paladin) · [(2024) Divine Smite](https://www.dndbeyond.com/sources/dnd/br-2024/spell-descriptions#DivineSmite)

![On-dial capture. A critical longsword hit against a Fiend or Undead previews 2d8+4 weapon damage and 6d8 radiant using a level-one slot.](screens/guide/martial-paladin.png)

### Monk

Open **Unarmed Strike** to choose **Attack**, **Bonus strike** or **Flurry of Blows** as available. A 2014 Monk starts Flurry after taking the Attack action. Starting Flurry closes any unused swings from that action. A 2024 Monk can use Flurry first and take the Attack action afterward. The first Flurry strike spends one Ki or Focus and the bonus action. Further Flurry strikes use the same payment. From 2024 Monk level 10, Flurry grants three strikes. [(2014) Monk](https://www.dndbeyond.com/sources/dnd/basic-rules-2014/classes#Monk) · [(2024) Monk](https://www.dndbeyond.com/sources/dnd/br-2024/character-classes#Monk)

![On-dial capture. A 2024 Monk's opening Flurry receipt shows the unarmed damage, remaining attacks, remaining Flurry strike and Focus.](screens/guide/martial-monk.png)

A level-five 2024 Monk with STR 10, DEX 18 and WIS 16, wearing no armor or shield and wielding a quarterstaff, has **AC 17**, **+7 to hit** and **1d8+4** one-handed damage. The same 2014 Monk uses **1d6+4** one-handed. A shield removes the Martial Arts and Monk defense benefits. The imported equipped weapon list determines whether the Monk is wielding only eligible weapons. During a 2014 rest, tap **Meditated 30 min?** if the Monk met the meditation requirement to recover Ki. A 2024 short or long rest restores Focus.

### What the table decides

The player supplies the target, range, hit outcome, creature type, advantage sources and situational modifiers. Use the melee weapon entry for a melee swing. Resolve thrown use of that weapon, grapple, shove, opportunity attacks, special weapon mastery effects, subclasses that grant extra attacks, and other on-hit riders at the table. The dial covers ordinary Extra Attack for the core Fighter, Barbarian, Monk, Ranger and Paladin, using class levels for progression. Unknown class definitions and homebrew grants need their own rule mapping. For supported Monks, the dial picks the higher eligible attack ability and retains the larger ordinary weapon die when appropriate.

### Verifying the engine

With the build dependencies prepared and Lean 4.24.0 installed, run:

```sh
python3 tools/check_combat.py --lean /path/to/lean
```

The test imports four synthetic sheets through the production filter, exercises the previous session format and durable Undo, then compares the C++ engine and executable Lean model across 1,302 cases. Lean proves specific properties of attack payment, critical dice, stale confirmation, missed Smite, slot spending and Undo. The firmware, importer, storage driver and UI are exercised separately. The four physical turns on development build `42d9988d5` use injected touch and encoder events on the ESP32-S3, real rolls and flash storage, and captures of the 360 × 360 display buffer. [Combat specification](../rules/Combat.lean) · [Production engine tests](../tools/check_combat.cpp)

| On-dial scenario | Observed state after confirmation |
| --- | --- |
| 2014 Paladin 5 misses, then records a critical against a Fiend or Undead and spends a first-level slot | One action covers both swings. Four slots become three. The critical preview shows 2d8+4 weapon damage and 6d8 radiant. Undo restores the slot and second swing. |
| 2024 Paladin 5 uses the free Smite on the second swing | All four slots remain. The bonus action and free use are spent. Undo restores both. |
| 2014 Monk 5 attacks with a staff, then uses Flurry | The bonus action and one Ki buy both strikes. The second strike spends no additional Ki. Undo restores one Flurry strike. |
| 2024 Monk 5 opens with Flurry | The receipt shows one Flurry strike, four Focus and two main-action attacks available. The two staff attacks then use one action. |

The tests use synthetic level-five sheets. A real-world Beyond export with unusual modifiers or source grants still needs comparison against that character’s sheet. A release also needs a separate downgrade test. The development firmware reads the 0.1.10 save format and writes a new combat record that 0.1.10 cannot read directly.

# Champion mechanics

A champion starts with 75 health, 80 stamina and 18 mana. The six displayed attributes start at 40 and a seventh attribute supplies luck. This starting profile belongs to the ossuary. Health, stamina and mana use separate current and maximum values. Death occurs at zero health. The game runs champion updates from its shared world clock, including on a desktop. [Native champion rules](../native/champion.hpp) · [Original FTL manual, inventory and statistics](https://www.gamesdatabase.org/Media/SYSTEM/Commodore_Amiga/Manual/formated/Dungeon_Master_-_1988_-_FTL_Games.pdf)

## Practice and promotion

A resolved action calls `train(skill, xp)` once. The specialty and its parent class both gain the award. Direct class awards use `gainExperience(discipline, xp)`. Permanent XP doubles between ranks, starting with Neophyte at 500, Novice at 1,000 and Apprentice at 2,000. Archmaster begins at 8,192,000. A specialty’s effective rank uses the average of its own XP and its class XP. Each crossed class threshold applies its growth once, including when one award crosses several thresholds. [Dungeon Master skill calculations](https://github.com/scummvm/scummvm/blob/99c131b64bec5dac0801ec65f05118332fc5a81f/engines/dm/champion.cpp) · [Rank names](https://github.com/scummvm/scummvm/blob/99c131b64bec5dac0801ec65f05118332fc5a81f/engines/dm/inventory.cpp)

| Discipline | Specialties | Promotion emphasis |
|---|---|---|
| Fighter | Swing, thrust, club, parry | Strength and the largest health and stamina gains |
| Ninja | Steal, fight, throw, shoot | Dexterity, health and stamina |
| Priest | Identify, heal, influence, defend | Mana, anti-magic and a chance of additional vitality |
| Wizard | Fire, air, earth, water | Wisdom and the largest mana gain |

Promotion raises maxima and attributes. The current resource pools refill through normal recovery. Vesper measures stamina in whole display points, grants persistent practice XP, and leaves action- and encounter-specific award sizes to the balance catalog. The seeded native generator makes promotion rolls reproducible. The host decides a tracked hit or block from the accepted weapon contact. Luck rolls are available for uncertain gameplay outcomes. [Melee and ranged contact rules](player-weapons.md) · [Dungeon Master action assignments](https://github.com/scummvm/scummvm/blob/99c131b64bec5dac0801ec65f05118332fc5a81f/engines/dm/menus.cpp)

## Load and wounds

At full stamina and strength 40, capacity is **42 kg**. Walking takes two dungeon ticks through 26.25 kg, three ticks above that through 42 kg, and at least four when overloaded. The simulation supplies total carried mass to `walk(kg)` and schedules the next square using the returned delay. Resting stamina below half reduces carrying capacity and strength. A leg wound cuts capacity by a quarter and adds movement delay. Other wounds cut capacity by an eighth. A wounded arm reduces effective strength and agility. A head wound lowers concentration on difficult spells.

Apply a confirmed hit with `takeHit(part, type, raw, armour)`. The armour argument is the struck slot’s protection for that damage type on a 0–100 scale. Anti-fire, anti-magic and vitality scale fire, magic and poison respectively. Heavier surviving physical, fire or magic hits wound the struck part. `heal(part, points)` restores up to the health cap and clears that wound. The four wound regions match the four equipment layers. Vesper uses a deterministic wound threshold and typed local armour percentages for its VR equipment. [Reference load and resistance calculations](https://github.com/scummvm/scummvm/blob/99c131b64bec5dac0801ec65f05118332fc5a81f/engines/dm/champion.cpp)

## Recovery and basic magic

Call `tick(sleeping)` once per four seconds of elapsed simulation time. Preserve any remaining fraction on the caller’s clock. Food and water each support stamina regeneration. Below −512 in either reserve, exhaustion consumes stamina and then health. Sleeping accelerates recovery and consumes supplies faster. Mana recovers at a rate influenced by wisdom and costs stamina. Vitality supports periodic health recovery when stamina is at least one quarter full. The four-second cadence, deficit rounding, supply rates and single-champion sleep state are Vesper tuning. An incoming threat wakes the champion through the host’s sleep state. [Original FTL manual](https://www.gamesdatabase.org/Media/SYSTEM/Commodore_Amiga/Manual/formated/Dungeon_Master_-_1988_-_FTL_Games.pdf)

`cast(spell, power, target)` accepts six power levels and resolves two complete spells. Light uses fire practice and signals the renderer with a successful cast. Mend uses healing practice and treats the chosen wound. Power increases cost, difficulty and the effect of a successful Mend. Mana is spent on a paid attempt, and a fizzle still trains the specialty. This compact spell command combines the power and effect symbol costs. The full rune grammar, potions and temporary skill bonuses belong to the original game. [Reference spell resolution](https://github.com/scummvm/scummvm/blob/99c131b64bec5dac0801ec65f05118332fc5a81f/engines/dm/menus.cpp)

## Checkpoints and native check

Save `champion.save()` in the session checkpoint. `Champion::load(json)` validates the version, attributes, pools, skill awards and wound flags before returning a fresh champion. Recovery phase and random-generator state travel with it so a resumed session continues the same sequence. Authoritative game events should be applied once by the host. The native rules remain independent of rendering and tracked pose sampling, following the separation used in Mecha Hack XR. [Mecha Hack XR rules](../../Mecha-Hack-XR/src/rpg/rules.cpp)

```sh
c++ -std=c++20 -O2 native/check_champion.cpp -o /tmp/vesper-check-champion
/tmp/vesper-check-champion
```

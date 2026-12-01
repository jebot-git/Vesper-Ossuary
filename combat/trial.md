# Ward trial

Train at the camp against the Warden's directional crush or the Widow's Oculus volley. The champion starts with a Sainted Sabre and a six-round Grafting Knuckle pistol. Health, wounds, armour, resource costs and earned skill practice carry between fights in the same session.

Run the native `ward_trial` executable from the asset root, or start it with `--root PATH`. For a direct build:

```sh
c++ -std=c++20 -O2 native/ward_trial.cpp -o /tmp/ward_trial
/tmp/ward_trial .
```

At camp, use `sets` to list armour IDs, then `wear arms candle_novice` or `wear arms bare`. Head, body, arms and legs can each use a different set. `status` shows vitals, food, water, load, practice across the four disciplines, local armour protection and wounds. Use `rest 4` to sleep for four metabolic pulses (16 seconds). A successful `mend arms` spends mana, heals and clears the arm wound. Inexperienced casters may fizzle.

- **Melee** — Start with `fight warden`. Read the threatened body part and guard axis. Enter `guard` to simulate a matched blade angle, `evade` to step clear, or `take` to accept the local hit. During recovery, use `strike` to remove guard. When it breaks, enter `counter` for each marked weakpoint in the chain. `miss` spends the cost of a swing and closes its ticket.
- **Ranged** — Start with `fight widows_oculus`. Enter `catch` to intercept the marked projectile and `riposte` to send it into the open weakpoint. Ordinary `fire` deals reduced damage against a closed weakpoint. `wait` lets an opening expire.
- **End a round** — Defeating the enemy returns you to camp. `retreat` also returns to camp, preserving the champion. The trial ends at zero health, on `quit` or at end of input.

The terminal advances simulation time on combat actions and rest, so the player can read a tell at their own pace. The commands submit simulated contacts to the same Encounter API used by native combat. The drill alternates the authored attack and counter, rotates the target slot each exchange, and presents one marked bolt per volley. In VR the host supplies measured 6DoF intersections, tracking, timing and individual projectile contacts. [Combat rules and progression](champions.md)

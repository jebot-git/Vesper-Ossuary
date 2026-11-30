# Player combat feedback

The weapon grip supplies the stroke plane, muzzle direction and guard segment. The renderer places a cut along the path of the striking surface, a thrust along the point and a parry brace at the intersection with the incoming attack. It leaves a gap inside each release mark for the player's sightline. A stronger impact spreads farther and its lifetime follows the action. [Native markers](../native/combat_fx.hpp) · [Tracked weapon actions](../combat/player-weapons.md)

A shot has a forward shaft. A returned bolt has paired chevrons, and an aimed rune extends along a longer lance. The hollow diamond of an incoming catchable bolt and the crossed hazard remain recognizable when viewed along their flight axes. The central position of each mark follows the simulated projectile.

The shared encounter clock groups the opposition's wind-ups and volleys into audible, visible beats. The player can fire between beats, prepare a guard early and follow through on a counter for as long as the opening lasts. The hand and weapon are sampled every simulation step.

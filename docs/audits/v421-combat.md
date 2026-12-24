# Vape 4.21 comparison for Fabric 1.21.11

The 17 entries under Vape run through V421Game. The comparisons below describe the adapter. The registration test only establishes the names and order of the modules. It does not establish behavioral equivalence.

| Module | Compared behavior | Remaining difference or limit |
| --- | --- | --- |
| AimAssist | Mouse requirement, aim area, speed, angle and distance | Adaptive gain uses local interpolation. The shared entity filters still differ. Custom item lists and breaking tools are independent. |
| AutoClicker | Timing state, randomization, hold and trigger | The delay calculation uses the source branches. Input uses the local client. Item names and groups are resolved against the 1.21.11 registry. |
| AutoMace | Mace selection, falling, automatic attack, silent aim and signed cooldown offset | Target selection uses the current position instead of a full movement snapshot. |
| BlockHit | Manual, Predict, Auto and Lag | Lag preserves packet order from shield release to timeout or target loss. Prediction uses hurt time. |
| CrystalAura | Auto by default, manual use, two-height search, exposure and armor | Rapid fire and Predict are selectable. The projection reads block friction, speed factors, landing callbacks, climbing, gravity effects and fluid drag. Target overlays are absent. |
| HitFlick | Direction, angle variation, blink and attack ordering | Blink releases queued packets on an attack or timeout. Ordinary entity interaction does not trigger release. |
| HitSelect | Pause and Active | The two local hit conditions approximate the original event handlers. |
| JumpReset | Velocity, water, Jump Boost and accuracy | Timing uses the 1.21.11 velocity event and tick window. |
| Reach | Chance, minimum range, Misplace and Disadvantage | Shifts the render state and local selection box. No writes to historical positions. |
| RightClicker | Default CPS, hold, jitter and randomization | Custom item rules also check the offhand. |
| ShieldBreaker | Swap delays, cancellation, double click and slot restoration | Uses local axe selection and targeting. |
| SilentAura | Distance priority, APS, Perfect swing, speed and gain calculation | The shared controller uses local ray alignment, render updates and tick reconciliation. Target overlays are absent. |
| Sprint | Sprint key, collision and invisibility with flight permission | No Vape Scaffold state is available. |
| Triggerbot | First hit, cooldown, critical hits and hover delay | Uses the local target and input state. |
| WTap | Hit selection, release and re-press delays | Timing follows the client tick. |
| AutoAnchor | On bind, On place, random delay, silent aim, cover and double placement | Cover search is simplified. Explosion item selection supports presets and custom lists. |
| AutoTotem | Inventory modes, movement restoration, random slot and count | Uses OneStep inventory handling. |

## Shared behavior

V421Rotation uses priority 8 for AutoAnchor, 6 for CrystalAura and HitFlick, and 5 for AutoMace and SilentAura. AimAssist yields to these owners. Mouse step counts scale with sensitivity. The pre-render callback runs before GameRenderer renders the world. Elapsed milliseconds scale with the active tick length and mouse sensitivity. Fractional updates carry over. The tick callback advances only the remaining steps of the 50 ms budget.

V421Motion uses a detached remote player to run landing callbacks without repositioning the target. It reads the surface on every prediction step. The projection uses the game fluid interaction and block collision routines with the projected bounding box. Nearby entity pushes, gliding and flight are outside this surface simulation.

Select Custom under Allowed items. Enter comma-separated aliases, registry IDs, display names, numeric IDs or slot numbers. For example, \`swords, slot2, minecraft:mace, diamond_axe:7\` allows swords, the selected second slot, a mace or a diamond axe with damage 7. The breaking whitelist has its own list. Item names depend on the installed game language. The profile records the lists as text and does not import Vape JSON entries.

Predict is off by default. It removes the attacked crystal locally at the end of the adapter tick in multiplayer. The crystal can disappear before the server confirms the attack. Rapid fire attempts replacement when damage efficiency meets the threshold and a valid base and crystal are available.

Blink buffers client-thread packets until the attack, invalidation, disable or the seventh tick. It has no additional packet-count or wall-clock threshold. Lag starts on a release-use action, passes keepalive messages through and uses its configured delay and target checks. The modules share one queue owner at a time. A world or connection change discards stale actions. The adapter uses the Fabric client send path and does not run Vape's full event bus.

## Profile changes

AutoAnchor and CrystalAura use new mode keys. Old mode and hold flags no longer set these choices. Select On place or Manual again if needed. The SilentAura attack range and delay and AutoMace extra delay now use separate keys for their revised meanings. OneStep module settings are independent.

## Checks

Run python tests/check_v421_catalog.py with the sibling Vape-V4.21 tree available. Run python scripts/Test-V421.py after rebuilding the Java resources. The latter uses deterministic fixtures for game behavior and inspects event sites in the local Fabric classes.

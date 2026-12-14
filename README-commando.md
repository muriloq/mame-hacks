# Commando Dual Stick for MAME

This custom MAME build adds optional controls and shooting enhancements for Player 1 in **Commando (World)**. Use the original `commando.zip` ROM set.

## Run the game

Place `commando.zip` in the `roms` folder next to the executable. Run this command from the package folder in PowerShell.

```powershell
.\mame-hacks.exe commando
```

The standalone Commando build uses `.\commando.exe commando`.

Audio follows the Windows default output device. If sound is missing, open **Tab → Audio Mixer** and check that the speaker output uses the system default or your intended speakers rather than a virtual device such as Steam Streaming Speakers.

## Configure the enhancements

Press **Tab → Machine Configuration**. The enhancement switches default to **Off**, and both direction settings default to **8**. A bundled `cfg\commando.cfg` restores the settings and bindings saved in that file.

| Setting | Effect when enabled |
| --- | --- |
| **Dual Stick (P1)** | Move with one stick and aim and fire with the other. Holding an aim direction repeats three-round bursts. The character briefly faces the direction of each shot. |
| **Aim Directions (P1)** | Select **8**, **12**, or **16** directions while Dual Stick is On. The default **8** retains the original digital aiming controls. **12** and **16** read the right analog stick and fire at 30° and 22.5° intervals, respectively. |
| **Movement Directions (P1)** | Select **8**, **12**, or **16** directions independently of aiming. **12** and **16** read the left analog stick, retaining native movement speed, collision checks and camera scrolling. Movement works with Dual Stick either On or Off. |
| **Air Support (P1)** | Call the opening helicopter with the **P1 Air Support** button. It flies vertically across the screen, animates nearby palms, and drops up to 99 grenades from the available stock in one salvo. Grenades land at random points and explode together, damaging enemies caught in the blast. |
| **More Bullets (P1)** | Raises the limit from six to ten simultaneous player bullets and extends their range. Turning it off restores the original six-bullet limit and range. The setting applies to manual fire and Dual Stick fire. |

## Bind the controls

Open **Tab → Input Settings → Input Assignments (this system)**. Select an input, press **Enter**, and move the stick or press the button you want to assign.

| MAME input | Example controller binding |
| --- | --- |
| P1 joystick directions | Left stick |
| P1 Aim Up / Down / Left / Right | Right stick directions |
| P1 Aim X (Analog) | Right stick horizontal axis, for 12/16-direction aiming |
| P1 Aim Y (Analog) | Right stick vertical axis, for 12/16-direction aiming |
| P1 Move X (Analog) | Left stick horizontal axis, for 12/16-direction movement |
| P1 Move Y (Analog) | Left stick vertical axis, for 12/16-direction movement |
| P1 Button 1 | **RT** for manual fire and confirming initials |
| P1 Button 2 | **LT** for a manual grenade |
| P1 Air Support | **Right-stick click (R3)** |

Press the right stick straight down to bind **P1 Air Support**. For high-score entry, center the right stick and tap the fire button to confirm each letter. Wait for the shot to reach the letter before firing again.

### Use 12- or 16-direction aiming

Enable **Dual Stick (P1)** and select **12** or **16** under **Aim Directions (P1)**. The analog inputs default to controller 1's right-stick Z/RZ axes on Windows XInput; remap both analog inputs if your controller exposes different axes. These inputs do not use the movement keys or left stick. For keyboard aiming, retain **8** and use the existing digital aim bindings.

Tilting the right stick repeats the same three-round bursts at a fixed shooting speed. A center dead zone prevents drift from firing; centering the stick finishes the current burst and stops starting new bursts. A normal fire-button press while centered retains the original manual shooting behavior. Changing direction modes cancels queued rounds, while bullets already in flight continue along their existing trajectories. No reset is needed.

Directions are evenly spaced around the full circle. In **12**, a diagonal stick position snaps to 30° or 60° rather than exactly 45°. **16** includes the original diagonal directions. The complete player sprite, including the legs and boots, follows the selected heading. It uses a stable standing pose and an animated walk cycle, and keeps its directional artwork between bursts. Eight-direction mode retains the original sprites when both direction settings are **8**. **More Bullets (P1)** and **Air Support (P1)** remain available in every aiming mode.

To move in 12 or 16 directions, set **Movement Directions (P1)** to the desired count. The new movement inputs default to controller 1's left-stick X/Y axes; remap them under **Input Assignments (this system)** if needed. The right stick continues to aim independently, and the complete player faces the aiming heading while strafing. A center dead zone stops analog movement; digital movement controls remain available with their original eight directions. Both direction settings can be changed without resetting the game.

The same `mame-hacks.exe` also runs [Choplifter](README-choplifter.md).

## External determinism and beam search

The standalone [determinism runner](scripts/commando/DETERMINISM.md) replays identical
16-way twin-stick inputs with Air Support from one checkpoint and compares every
frame. It runs as a normal local Python process, uses isolated settings and
retains traces and the first differing frame for inspection. Launch instructions
for PowerShell and MSYS2 are included; no agent or model API is needed.

The [search and recording guide](scripts/commando/README.md) covers resumable
search through all eight unique stages, parallel workers, partial checkpoints,
exact-input replay and AVI/MP4 recording. The
[algorithm reference](scripts/commando/ALGORITHM.md) explains candidate inputs,
ranking, spatial diversity, recovery and verification limits.

The latest [verified run](scripts/commando/RESULTS.md) clears twelve stages with
no lives lost, 383,900 points and eleven lives remaining. It collects 167 grenades
from 59 pickups, kills 18 green officers, destroys seven emplacements and calls
Air Support sixteen times, including once at every stage fort.
[Watch the twelve-stage recording](https://youtu.be/cwlbgrwp1s0), with boot omitted
and game audio included. All 729 endpoint comparisons matched during continuous
verification and again during recording. Eight unique stages are followed by four
repeated areas. The earlier eight-stage movie and its measurements remain documented.

The search now rewards grenade collection, green-officer kills and grenade hits
on destructible buildings and emplacements. It requests Air Support at fort
encounters and when grenade stock exceeds 16. See the
[collision audit](scripts/commando/COLLISIONS.md) for native truck/soldier contact
tests and the distinction between a no-death and a no-damage run. The new input
handoff protocol requires a fresh search; preserve the original tools for old runs.

# Commando Dual Stick for MAME

This custom MAME build adds optional dual-stick controls for Player 1 in **Commando (World)**, ROM set `commando`. It works with the original ROM set.

- **Dual-stick shooting.** Move with the left stick and aim and fire with the right stick. Holding a direction fires repeating three-round bursts. Aimed bullets travel farther, up to ten player bullets can be on screen at once, and the character briefly faces the direction of each shot.
- **Helicopter air support.** Click the right stick to call in the helicopter from the opening sequence. It flies vertically across the screen, animates nearby palm trees, and drops the available grenade stock in one salvo. Up to 99 grenades can land at random points and explode together, killing enemies caught in the blast. You can still throw individual grenades with **LT**.
- **High-score entry.** Leave the right stick centered and tap the fire button to confirm each letter. Wait for the shot to reach the letter before firing again.

## Enable and configure it

1. Launch **Commando (World)** in the custom build. On Windows, run `.\commando.exe commando`.
2. Press **Tab**, open **Machine Configuration**, and set **Dual Stick (P1)** to **On**. It defaults to **Off**.
3. Go to **Input Settings → Input Assignments (this system)** and set the following bindings.

| MAME input | Controller binding |
| --- | --- |
| P1 joystick directions | Left stick |
| P1 Aim Up / Down / Left / Right | Corresponding right-stick directions |
| P1 Button 1 | **RT** for manual fire and confirming initials |
| P1 Button 2 | **LT** for a manual grenade |
| P1 Air Support | **Right-stick click (R3)** |

Select each input, press **Enter**, then move the stick or press the corresponding control. For **P1 Air Support**, press the right stick straight down like a button.

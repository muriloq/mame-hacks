# Commando Dual Stick for MAME

This custom MAME build adds three independent options for Player 1 in **Commando (World)**. Use the original `commando.zip` ROM set.

## Run the game

Place `commando.zip` in the `roms` folder next to the executable. Run this command from the package folder in PowerShell.

```powershell
.\mame.exe commando
```

The standalone Commando build uses `.\commando.exe commando`.

## Configure the enhancements

Press **Tab → Machine Configuration**. All three options default to **Off** in a fresh configuration. A bundled `cfg\commando.cfg` restores the settings and bindings saved in that file.

| Setting | Effect when enabled |
| --- | --- |
| **Dual Stick (P1)** | Move with one stick and aim and fire with the other. Holding an aim direction repeats three-round bursts. The character briefly faces the direction of each shot. |
| **Air Support (P1)** | Call the opening helicopter with the **P1 Air Support** button. It flies vertically across the screen, animates nearby palms, and drops up to 99 grenades from the available stock in one salvo. Grenades land at random points and explode together, damaging enemies caught in the blast. |
| **More Bullets (P1)** | Raises the limit from six to ten simultaneous player bullets and extends their range. Turning it off restores the original six-bullet limit and range. The setting applies to manual fire and Dual Stick fire. |

## Bind the controls

Open **Tab → Input Settings → Input Assignments (this system)**. Select an input, press **Enter**, and move the stick or press the button you want to assign.

| MAME input | Example controller binding |
| --- | --- |
| P1 joystick directions | Left stick |
| P1 Aim Up / Down / Left / Right | Right stick directions |
| P1 Button 1 | **RT** for manual fire and confirming initials |
| P1 Button 2 | **LT** for a manual grenade |
| P1 Air Support | **Right-stick click (R3)** |

Press the right stick straight down to bind **P1 Air Support**. For high-score entry, center the right stick and tap the fire button to confirm each letter. Wait for the shot to reach the letter before firing again.

The same `mame.exe` also runs [Choplifter](README-choplifter.md).

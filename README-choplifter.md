# Choplifter Widescreen for MAME

This custom MAME build adds widescreen and optional side-fire turbo to **Choplifter (8751 315-5151)**. Use the original `choplift.zip` ROM set.

## Run the game

Place `choplift.zip` in the `roms` folder next to the executable. Run this command from the package folder in PowerShell.

```powershell
.\mame.exe choplift
```

The standalone Choplifter build uses `.\choplifter.exe choplift`.

## Choose the screen format

Open **Tab → Machine Configuration → Screen Format (Reset Required)**. Select a format and press **F3** to restart the emulated game.

| Format | Display |
| --- | --- |
| **Original (4:3)** | Original playfield |
| **Widescreen (16:9)** | Expanded playfield and the default for a fresh configuration |
| **Ultrawide (21:9)** | Wider playfield fitted to a 2560×1080 display, using its exact 64:27 aspect ratio |

In both wide modes, scenery scrolls into the margins across all four stages. Enemies enter and leave the wider playfield, and player shots can hit targets in the margins. The strips beside the HUD stay clear of sprites and collisions. The margins also clear when the high-score table opens. Hostages can walk through the wide margins, and the camera stops at the terrain boundary at the end of the stage.

## Configure the controls

Use **Tab → Input Settings → Input Assignments (this system)** to map the joystick to move the helicopter, **P1 Button 1** to fire, and **P1 Button 2** to turn.

**Side-Fire Turbo** is a separate setting under **Machine Configuration**. It defaults to **On**. Hold fire to repeat shots while the helicopter faces sideways. When it faces forward, each press fires once.

A bundled `cfg\choplift.cfg` restores the saved format, turbo setting, and input mappings.

## Play on an external monitor

Use the [PowerShell monitor-detection instructions](README-mame-hacks.md#detect-monitors-in-powershell) to find the external display's DeviceName. If it is `\\.\DISPLAY5`, use this command:

```powershell
.\mame-hacks.exe choplift -monitorprovider win32 -screen0 '\\.\DISPLAY5' -nowindow -noswitchres -keepaspect
```

Select **Ultrawide (21:9)** to fill a 2560×1080 display at the intended proportions.

For automatic selection based on the saved 21:9 setting, see the [automatic monitor launcher](README-mame-hacks.md#automatically-detect-the-monitor-from-the-saved-game-format). It also supports `choplifter.exe`.

The same `mame.exe` also runs [Commando](README-commando.md).

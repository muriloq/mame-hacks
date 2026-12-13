# Compact MAME Hacks for Windows

The combined `mame-hacks.exe` runs **Commando**, **Choplifter**, and **In the Hunt**. Each standalone executable includes its own game.

The Windows executables use size optimization throughout MAME and its support libraries, with unused code and debugging symbols removed. The current builds occupy approximately **31–33 MiB each**, about **35% smaller** than the earlier builds. Each standalone includes its own MAME runtime; use the combined executable when you want all three games with the smallest total installation size.

Run these commands in PowerShell from the folder containing the executables:

```powershell
Set-Location C:\mame-muriloq
.\mame-hacks.exe commando
.\mame-hacks.exe choplift
.\mame-hacks.exe inthunt
```

The standalone commands are:

```powershell
.\commando.exe commando
.\choplifter.exe choplift
.\inthunt.exe inthunt
```

Place the corresponding `commando.zip`, `choplift.zip`, and `inthunt.zip` files in `roms`. Settings are saved separately for each game in `cfg`.

## Game settings

Press **Tab → Machine Settings / Machine Configuration** to configure each game.

| Game | Settings |
| --- | --- |
| Commando | Dual Stick (P1), Aim Directions (P1): 8/12/16, Movement Directions (P1): 8/12/16, Air Support (P1), More Bullets (P1) |
| Choplifter | Screen Format (Reset Required), Side-Fire Turbo |
| In the Hunt | Screen Format (Reset Required), Rapid Fire, Invincibility |

See the [Commando controls](README-commando.md) and [Choplifter controls](README-choplifter.md). In the Hunt's **Invincibility** keeps the native shield active; it defaults to Off.

## External monitors and ultrawide displays

In Windows **Settings → System → Display**, use **Extend these displays** and select the monitor's native resolution. PowerShell and MAME must run on Windows to see its active displays.

Use the game's **Screen Format** setting to expand the playfield, and `-screen0` to select the physical monitor.

### Save the game's ultrawide format

For Choplifter or In the Hunt:

1. Open **Tab → Machine Settings / Machine Configuration → Screen Format (Reset Required)**.
2. Select **Ultrawide (21:9)**. For a conventional widescreen monitor, select **Widescreen (16:9)**.
3. Press **F3** to reset the emulated game.
4. Exit MAME normally to save the choice before using the automatic launcher below.

Commando retains its original vertical aspect ratio, including black side margins on an ultrawide display. The other two games offer expanded 16:9 and 21:9 playfields. Wider monitors, such as 32:9 displays, can retain side margins with **Keep Aspect** enabled.

### Detect monitors in PowerShell

This lists active displays, their desktop dimensions, and their aspect ratios. An aspect ratio of at least 2.2 identifies the 21:9 family and wider displays, including 2560×1080, 3440×1440, and 5120×1440 monitors.

```powershell
Add-Type -AssemblyName System.Windows.Forms
$monitors = [System.Windows.Forms.Screen]::AllScreens | ForEach-Object {
    $ratio = $_.Bounds.Width / [double]$_.Bounds.Height
    [pscustomobject]@{
        DeviceName = $_.DeviceName
        Primary    = $_.Primary
        Width      = $_.Bounds.Width
        Height     = $_.Bounds.Height
        Aspect     = [math]::Round($ratio, 3)
        Ultrawide  = ($ratio -ge 2.2)
    }
}
$monitors | Format-Table -AutoSize

# Show just the active ultrawide monitors.
$monitors | Where-Object Ultrawide | Format-Table -AutoSize
```

Use the returned **DeviceName**, such as `\\.\DISPLAY5`, with MAME. `Primary` describes the Windows primary-display setting; an external monitor can also be primary. Display numbers may change after reconnecting a dock or cable.

### Launch on a specific external monitor

Replace `\\.\DISPLAY5` with the name found above. PowerShell single-quoted strings preserve the backslashes exactly.

```powershell
.\mame-hacks.exe inthunt -monitorprovider win32 -screen0 '\\.\DISPLAY5' -nowindow -noswitchres -keepaspect
.\choplifter.exe choplift -monitorprovider win32 -screen0 '\\.\DISPLAY5' -nowindow -noswitchres -keepaspect
```

`-monitorprovider win32` uses the same display names as the PowerShell commands. `-nowindow` selects fullscreen, `-noswitchres` keeps the Windows desktop resolution, and `-keepaspect` preserves the game's proportions.

To select an ultrawide monitor automatically using the `$monitors` list:

```powershell
$target = $monitors | Where-Object Ultrawide |
    Sort-Object @{ Expression = 'Primary'; Ascending = $true },
                @{ Expression = { $_.Width * [long]$_.Height }; Descending = $true } |
    Select-Object -First 1
if ($null -eq $target) { throw 'No active ultrawide monitor was found.' }
& .\mame-hacks.exe inthunt -monitorprovider win32 -screen0 $target.DeviceName -nowindow -noswitchres -keepaspect
```

This prefers a non-primary ultrawide monitor, then the one with the most pixels. Use an explicit DeviceName when you have several suitable monitors.

### Automatically detect the monitor from the saved game format

The Windows build folder includes `Start-MameHacks.ps1` beside the executables. The source copy is [docs/mame-hacks/Start-MameHacks.ps1](docs/mame-hacks/Start-MameHacks.ps1).

From the executable folder, use:

```powershell
# List displays without starting a game.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Start-MameHacks.ps1 -ListMonitors

# Read cfg\inthunt.cfg; automatically choose an ultrawide if saved in 21:9.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Start-MameHacks.ps1 -Game inthunt

# The same behavior with the standalone Choplifter executable.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Start-MameHacks.ps1 -Game choplift -Executable choplifter.exe

# Preview the saved format, selected monitor and arguments without launching.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Start-MameHacks.ps1 -Game inthunt -ShowCommand

# Select an external monitor explicitly, including for 4:3 or 16:9 play.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Start-MameHacks.ps1 -Game commando -Screen '\\.\DISPLAY5'
```

`-ExecutionPolicy Bypass` applies only to that PowerShell process. It does not change the user's saved execution policy.

The launcher reads each game's saved Screen Format, detects active displays on every launch, and uses the same selection order as the snippet above when the game is saved in 21:9. If no ultrawide display is active, it stops with a message instead of silently opening on the laptop. In 4:3 or 16:9, it uses MAME's default display unless you pass `-Screen`.

Use `-Directory C:\mame-muriloq` when calling the script from another folder. If you store settings elsewhere, pass `-ConfigDirectory` with that path; the script reads and launches MAME with that same configuration directory. The launcher reads the saved format; change the format in MAME using the steps above.

### MSYS2 and troubleshooting

In MSYS2, prevent conversion of the Windows monitor name into a Unix path:

```bash
cd /c/mame-muriloq
MSYS2_ARG_CONV_EXCL='*' ./mame-hacks.exe inthunt -monitorprovider win32 -screen0 '\\.\DISPLAY5' -nowindow -noswitchres -keepaspect
```

If the game opens on the laptop, run monitor detection again and use the current DeviceName with `-monitorprovider win32`. Keep Windows display mode set to **Extend**, so the two monitors can be addressed separately.

If the game opens on the right monitor but the playfield is still 4:3, select the game's **Screen Format**, press **F3**, and exit normally to save it. Fullscreen selection and the game's playfield format are separate settings.

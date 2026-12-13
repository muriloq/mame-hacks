# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
[CmdletBinding()]
param(
    [ValidateSet('commando', 'choplift', 'inthunt')]
    [string]$Game = 'inthunt',
    [string]$Directory = (Get-Location).Path,
    [string]$Executable = 'mame-hacks.exe',
    [string]$ConfigDirectory = 'cfg',
    [string]$Screen,
    [switch]$ListMonitors,
    [switch]$ShowCommand
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms

$displays = @([System.Windows.Forms.Screen]::AllScreens | ForEach-Object {
    $width = $_.Bounds.Width
    $height = $_.Bounds.Height
    $ratio = if ($height -gt 0) { $width / [double]$height } else { 0 }
    [pscustomobject]@{
        DeviceName = $_.DeviceName
        Primary = $_.Primary
        Width = $width
        Height = $height
        Aspect = [math]::Round($ratio, 3)
        Ultrawide = ($ratio -ge 2.2)
        Pixels = [long]$width * $height
    }
})

if ($ListMonitors) {
    $displays | Format-Table DeviceName, Primary, Width, Height, Aspect, Ultrawide
    return
}

$Directory = (Resolve-Path -LiteralPath $Directory).Path
$exePath = if ([IO.Path]::IsPathRooted($Executable)) { $Executable } else { Join-Path $Directory $Executable }
if (-not (Test-Path -LiteralPath $exePath -PathType Leaf)) {
    throw "Executable not found: $exePath"
}
$cfgPath = if ([IO.Path]::IsPathRooted($ConfigDirectory)) { $ConfigDirectory } else { Join-Path $Directory $ConfigDirectory }

$formatName = 'Original (4:3)'
$isUltrawide = $false
if ($Game -eq 'choplift' -or $Game -eq 'inthunt') {
    $tag = if ($Game -eq 'choplift') { 'CHOPLIFT_CONFIG' } else { 'INTHUNT_FORMAT' }
    $formatMask = if ($Game -eq 'choplift') { 5 } else { 3 }
    $wideValue = 1
    $ultraValue = if ($Game -eq 'choplift') { 4 } else { 2 }
    $formatValue = if ($Game -eq 'choplift') { 1 } else { 0 }
    $gameConfig = Join-Path $cfgPath "$Game.cfg"
    if (Test-Path -LiteralPath $gameConfig -PathType Leaf) {
        [xml]$config = Get-Content -LiteralPath $gameConfig -Raw
        $port = $config.SelectNodes("/mameconfig/system[@name='$Game']/input/port") |
            Where-Object {
                $_.GetAttribute('type') -eq 'CONFIG' -and
                $_.GetAttribute('tag').TrimStart(':') -eq $tag -and
                (([int]$_.GetAttribute('mask') -band $formatMask) -eq $formatMask)
            } | Select-Object -First 1
        if ($null -ne $port) {
            $formatValue = [int]$port.GetAttribute('value') -band $formatMask
        }
    }
    $isUltrawide = ($formatValue -eq $ultraValue)
    if ($isUltrawide) { $formatName = 'Ultrawide (21:9)' }
    elseif ($formatValue -eq $wideValue) { $formatName = 'Widescreen (16:9)' }
}
elseif ($Game -eq 'commando') {
    $formatName = 'Original vertical display'
}

$selectedDisplay = $null
if ($Screen) {
    $selectedDisplay = $displays | Where-Object { $_.DeviceName -eq $Screen } | Select-Object -First 1
    if ($null -eq $selectedDisplay) {
        throw "Display '$Screen' is not active. Run this script with -ListMonitors."
    }
}
elseif ($isUltrawide) {
    $selectedDisplay = $displays | Where-Object Ultrawide |
        Sort-Object @{ Expression = 'Primary'; Ascending = $true }, @{ Expression = 'Pixels'; Descending = $true } |
        Select-Object -First 1
    if ($null -eq $selectedDisplay) {
        throw "$Game is saved in 21:9, but no active ultrawide display was found. Run -ListMonitors or choose an active display explicitly with -Screen."
    }
}

$mameArguments = @($Game, '-cfg_directory', $cfgPath, '-monitorprovider', 'win32', '-nowindow', '-noswitchres', '-keepaspect')
if ($null -ne $selectedDisplay) { $mameArguments += @('-screen0', $selectedDisplay.DeviceName) }
if ($ShowCommand) {
    [pscustomobject]@{
        Executable = $exePath
        SavedFormat = $formatName
        Monitor = if ($selectedDisplay) { $selectedDisplay.DeviceName } else { 'MAME default' }
        Arguments = $mameArguments
    }
    return
}

Write-Host "$Game - $formatName - $(if ($selectedDisplay) { $selectedDisplay.DeviceName } else { 'MAME default display' })"
Push-Location -LiteralPath $Directory
try {
    & $exePath @mameArguments
    $gameExitCode = $LASTEXITCODE
}
finally {
    Pop-Location
}
exit $gameExitCode

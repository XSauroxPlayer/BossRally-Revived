# Runs BossRally.exe from game/ for a few seconds with the full wrapper log, closes it and prints what happened.
# Usage: powershell -File tools/run_test.ps1 [-Seconds 20] [-GameArgs ""] [-FrameShots 5]
#        [-Keys "8:Enter 12:Esc"] [-Level 2]
#   -FrameShots n  the wrapper saves the frame it shows every n seconds in game\shots
#   -Keys          "second:key[+ms] ..." keys the game sees (key names of [keys] in BossRallyRevived.ini: Esc Enter
#                  Space Up Down Left Right LCtrl LAlt LShift Tab F1..F12 A..Z 0..9; ESC CTRL ALT SHIFT work too);
#                  +ms holds the key that long (default 150); KEY~KEY presses them together (ALT~F4);
#                  MouseTo=x,y moves the game's pointer (640x480 screen), Click presses the left button;
#                  CLOSE sends WM_CLOSE to the window (the close button)
#   -Level 3       also logs every file the game opens
#   -Intro         shows the intro film first (skipped in tests otherwise)
param([int]$Seconds = 20, [string]$GameArgs = "", [int]$FrameShots = 0, [string]$Keys = "",
      [int]$Level = 2, [switch]$Intro)

$root = Split-Path -Parent $PSScriptRoot
$game = Join-Path $root "game"
$exe = Join-Path $game "BossRally.exe"
$env:BRW_LOG_LEVEL = $Level
$env:BRW_BACKGROUND_INPUT = 1
if ($Intro) { Remove-Item Env:BRW_NO_INTRO -ErrorAction SilentlyContinue } else { $env:BRW_NO_INTRO = 1 }
if ($FrameShots) { $env:BRW_SHOTS = $FrameShots; Remove-Item (Join-Path $game "shots") -Recurse -ErrorAction SilentlyContinue }
Remove-Item (Join-Path $game "ddraw_log.txt") -ErrorAction SilentlyContinue

# Keys and mouse go to the game through the wrapper (BRW_TEST_KEYS): nothing is typed into other windows, and the
# real keyboard and mouse are ignored by the game during the test. CLOSE is sent by this script as WM_CLOSE to the game window.
$alias = @{ ESC = "Esc"; CTRL = "LCtrl"; ALT = "LAlt"; SHIFT = "LShift" }
$scripted = @(); $closes = @()
foreach ($k in ($Keys -split " " | Where-Object { $_ })) {
    $at, $key = $k -split ":", 2
    if ($key -eq "CLOSE") { $closes += [int]$at; continue }
    $names, $hold = $key -split "\+", 2
    $names = ($names -split "~" | ForEach-Object { if ($alias[$_.ToUpper()]) { $alias[$_.ToUpper()] } else { $_ } }) -join "~"
    $scripted += "${at}:$names" + $(if ($hold) { "+$hold" } else { "" })
}
$env:BRW_TEST_KEYS = $scripted -join " "
if (-not $env:BRW_TEST_KEYS) { Remove-Item Env:BRW_TEST_KEYS -ErrorAction SilentlyContinue }
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class GameWindow {
    [DllImport("user32.dll")] static extern IntPtr SendMessageTimeoutA(IntPtr h, uint msg, IntPtr w, IntPtr l, uint flags, uint ms, out IntPtr r);
    public static void Close(IntPtr h) { IntPtr r; SendMessageTimeoutA(h, 0x10, IntPtr.Zero, IntPtr.Zero, 0, 5000, out r); }
}
"@
$t0 = Get-Date
$start = @{ FilePath = $exe; WorkingDirectory = $game; PassThru = $true }
if ($GameArgs) { $start.ArgumentList = $GameArgs }
$p = Start-Process @start
if ($scripted) { Write-Output "keys: $env:BRW_TEST_KEYS" }
foreach ($at in $closes) {
    $left = $at * 1000 - ((Get-Date) - $t0).TotalMilliseconds
    if ($left -gt 0 -and $p.WaitForExit([int]$left)) { break }
    $p.Refresh(); [GameWindow]::Close($p.MainWindowHandle)
    Write-Output "sent CLOSE at $at s"
}
$p.WaitForExit([Math]::Max(0, $Seconds * 1000 - ((Get-Date) - $t0).TotalMilliseconds)) | Out-Null
if ($p.HasExited) { Write-Output ("game exited after {0:n1}s with code 0x{1:X8}" -f ((Get-Date) - $t0).TotalSeconds, $p.ExitCode) }
else { Write-Output "game still running after $Seconds s: closing it"; Stop-Process -Id $p.Id -Force }
Start-Sleep -Seconds 1
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = $t0 } -ErrorAction SilentlyContinue |
    Where-Object { $_.Message -match 'BossRally|BRD3D' } | ForEach-Object { "WER: " + (($_.Message -split "`n")[0..4] -join " | ") }

# The part of prove.ps1's mode `shortcut` that runs in the desktop of the user signed in at the PC (prove.ps1 starts
# it there, hidden, through a scheduled task): it starts the installed game the way its player does, by the shortcut
# "Cyberlane" on the desktop, looks at the window the game makes, presses Enter in the menu (a match against bots),
# clicks into the match and takes pictures of the screen. Nothing is handed to the game: no argument, no script; it
# runs with the player's own settings.
#
# Everything it sees goes to <out>\session.log; it ends with a line "SESSION done". The pictures are the screen as
# the player sees it (screen-<name>.png, the primary screen at its own pixels).
#
#   -Action screen   only writes the primary screen's size to <out>\screen.txt ("3840 2560 2.00": pixels and Windows'
#                    scale; the ssh session has no screen to ask) and ends
#   -Action shot     a picture of the screen as it is (screen-now.png) and ends
param(
  [Parameter(Mandatory = $true)][string]$Out,
  [string]$Shortcut = '',
  [int]$Seconds = 60,
  [ValidateSet('play', 'screen', 'shot')][string]$Action = 'play'
)
$ErrorActionPreference = 'Continue'
$log = "$Out\session.log"
function Say($m) { Add-Content -Path $log -Value ("{0:HH:mm:ss} {1}" -f (Get-Date), $m) }
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class CyberlaneWin {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int index);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extra);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern uint GetDpiForSystem();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, System.Text.StringBuilder s, int n);
  public static string Title(IntPtr h) { var s = new System.Text.StringBuilder(256); GetWindowText(h, s, 256); return s.ToString(); }
}
'@
# The screen's real pixels, whatever Windows scales the desktop by.
[void][CyberlaneWin]::SetProcessDPIAware()
$screen = [Windows.Forms.Screen]::PrimaryScreen
$b = $screen.Bounds
$scale = [CyberlaneWin]::GetDpiForSystem() / 96.0
Set-Content -Path "$Out\screen.txt" -Value ("{0} {1} {2}" -f $b.Width, $b.Height, $scale.ToString('0.00', [Globalization.CultureInfo]::InvariantCulture)) -Encoding ascii
if ($Action -eq 'screen') { exit 0 }
Say "primary screen: $($screen.DeviceName) $($b.Width) x $($b.Height) at $($b.X),$($b.Y), Windows scales it by $scale; screens: $(([Windows.Forms.Screen]::AllScreens | ForEach-Object { "$($_.Bounds.Width)x$($_.Bounds.Height)@$($_.Bounds.X),$($_.Bounds.Y)" }) -join ' ')"

function Shot($name) {
  try {
    $bmp = New-Object Drawing.Bitmap $b.Width, $b.Height
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($b.X, $b.Y, 0, 0, $bmp.Size)
    $g.Dispose()
    $bmp.Save("$Out\screen-$name.png", [Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Say "picture screen-$name.png"
  } catch { Say "picture $name failed: $_" }
}
function Tap([byte]$vk) { [CyberlaneWin]::keybd_event($vk, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 60; [CyberlaneWin]::keybd_event($vk, 0, 2, [UIntPtr]::Zero) }
function RightClick($x, $y) {
  [void][CyberlaneWin]::SetCursorPos($x, $y); Start-Sleep -Milliseconds 150
  [CyberlaneWin]::mouse_event(0x0008, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 60; [CyberlaneWin]::mouse_event(0x0010, 0, 0, 0, [UIntPtr]::Zero)
}
# The game's own log, in the player's folder (the game's log is where its settings are).
$gameLog = "$env:LOCALAPPDATA\Cyberlane\Saved\Logs\Cyberlane.log"
function LogHas($pattern) {
  try {
    $fs = [IO.File]::Open($gameLog, 'Open', 'Read', 'ReadWrite,Delete'); $sr = New-Object IO.StreamReader $fs
    $text = $sr.ReadToEnd(); $sr.Close(); $fs.Close()
    return $text -match $pattern
  } catch { return $false }
}
function WaitLog($pattern, $limit, $what) {
  $until = (Get-Date).AddSeconds($limit)
  while ((Get-Date) -lt $until) { if (LogHas $pattern) { Say "$what"; return $true }; Start-Sleep -Milliseconds 500 }
  Say "NOT SEEN within $limit s: $what"
  return $false
}
function Window() {
  $p = Get-Process -Name 'Cyberlane*' -EA SilentlyContinue | Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero } | Select-Object -First 1
  if (-not $p) { Say 'window: none'; return $null }
  $r = New-Object CyberlaneWin+RECT; [void][CyberlaneWin]::GetWindowRect($p.MainWindowHandle, [ref]$r)
  $c = New-Object CyberlaneWin+RECT; [void][CyberlaneWin]::GetClientRect($p.MainWindowHandle, [ref]$c)
  $style = [CyberlaneWin]::GetWindowLong($p.MainWindowHandle, -16)
  $front = ([CyberlaneWin]::GetForegroundWindow() -eq $p.MainWindowHandle)
  $covers = ($r.Left -eq $b.X -and $r.Top -eq $b.Y -and ($r.Right - $r.Left) -eq $b.Width -and ($r.Bottom - $r.Top) -eq $b.Height)
  Say ("window: process {0} ({1}), {2} x {3} at {4},{5}, drawing area {6} x {7}, title bar {8}, in front {9}, covers the primary screen {10}, dpi {11}" -f $p.Id, $p.ProcessName,
    ($r.Right - $r.Left), ($r.Bottom - $r.Top), $r.Left, $r.Top, $c.Right, $c.Bottom, (($style -band 0x00C00000) -eq 0x00C00000), $front, $covers, [CyberlaneWin]::GetDpiForWindow($p.MainWindowHandle))
  return $p
}

if ($Action -eq 'shot') { Say "in front: '$([CyberlaneWin]::Title([CyberlaneWin]::GetForegroundWindow()))'"; Shot 'now'; Say 'SESSION done'; exit 0 }
# Keys and clicks go to whatever window is in front: they are sent only while that is the game's.
function InFront() {
  $p = Get-Process -Name 'Cyberlane*' -EA SilentlyContinue | Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero } | Select-Object -First 1
  if (-not $p) { return $false }
  if ([CyberlaneWin]::GetForegroundWindow() -eq $p.MainWindowHandle) { return $true }
  # A window started from a hidden program may not come to the front by itself (a player's double click does bring
  # it there): a tap on Alt lets this program ask for it.
  Tap 0x12; [void][CyberlaneWin]::SetForegroundWindow($p.MainWindowHandle); Start-Sleep -Milliseconds 500
  if ([CyberlaneWin]::GetForegroundWindow() -eq $p.MainWindowHandle) { Say 'the game was brought to the front'; return $true }
  Say "NOT IN FRONT: '$([CyberlaneWin]::Title([CyberlaneWin]::GetForegroundWindow()))' is; no key or click is sent"
  return $false
}
if (Get-Process -Name 'Cyberlane*' -EA SilentlyContinue) { Say 'Cyberlane runs already: nothing started'; Say 'SESSION done'; exit 1 }
if (Test-Path $gameLog) { Remove-Item $gameLog -EA SilentlyContinue }
$t0 = Get-Date
Say "start: $Shortcut"
Invoke-Item $Shortcut
if (WaitLog 'CYBERLANE screen \w+ -> Home' 180 'the menu shows') {
  Say ("  {0:N1} s from the double click to the menu" -f ((Get-Date) - $t0).TotalSeconds)
  Start-Sleep -Seconds 3
  $p = Window
  Shot 'menu'
  $front = InFront
  if ($front) { Tap 0x0D }  # Enter: "Play", a match against bots
  if ($front -and (WaitLog 'CYBERLANE screen \w+ -> Loading' 30 'loading shows')) { Start-Sleep -Seconds 2; Shot 'loading' }
  if ($front -and (WaitLog 'CYBERLANE screen Loading -> Match' 240 'the match shows')) {
    Start-Sleep -Seconds 4
    Shot 'match-start'
    $cx = $b.X + [int]($b.Width / 2); $cy = $b.Y + [int]($b.Height / 2)
    $i = 0
    for ($t = 0; $t -lt $Seconds; $t += 10) {
      # A right click beside the own Operative walks it; every ten seconds a picture.
      if (InFront) { RightClick ($cx + [int]($b.Width * 0.18)) ($cy - [int]($b.Height * (0.10 + 0.05 * ($i % 2)))) }
      Start-Sleep -Seconds 9
      $i++
      Shot ("match-{0:D2}" -f ($t + 10))
    }
    [void](Window)
  }
}
# The end: the window's close, as Alt+F4 would; prove.ps1 ends what is left by its process id.
$p = Get-Process -Name 'Cyberlane*' -EA SilentlyContinue | Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero } | Select-Object -First 1
if ($p) { [void]$p.CloseMainWindow(); if ($p.WaitForExit(20000)) { Say "the game closed (exit $($p.ExitCode))" } else { Say "the game did not close by itself within 20 s (process $($p.Id))" } }
Say 'SESSION done'

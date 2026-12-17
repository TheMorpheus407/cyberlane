# Proves a Windows package on the Windows machine, the way prove.sh and connect.sh prove the Linux one. Run there
# (build.ps1's steps proof and play, or by hand for the network proofs).
#
#   prove.ps1 -Package <dir> -Out <dir> -Mode still     offscreen, the default scene at the screen's size: a still, and the
#                                                       game ends by itself
#   prove.ps1 -Package <dir> -Out <dir> -Mode connect [-Server ws://host:port/ws]
#                                                       offscreen, from the menu into a match against bots; without
#                                                       -Server the game starts its own server, as a player's start does
#   prove.ps1 -Package <dir> -Out <dir> -Mode play [-Server ...] [-Seconds 60]
#                                                       on the PC's own screen, full screen, in the desktop of the
#                                                       signed-in user: menu, loading, a match with walking and
#                                                       fighting, stills, and the frame times
#   prove.ps1 -Package <dir> -Out <dir> -Mode script -InputFile <file> [-OnScreen] [-Server ...] [-Extra "-a=b -c"]
#                                                       the game plays the given input script (a game in the local
#                                                       network: Build/checks/lan/*.input); the script's own lines in
#                                                       the log are the proof
#   prove.ps1 -Out <dir> -Mode shortcut [-Seconds 60]   the installed game started by its desktop shortcut, as its player
#                                                       starts it, with no argument and the kept settings (session.ps1):
#                                                       full screen on the main screen, Enter, a match against bots,
#                                                       pictures of the screen
#
# Except in mode shortcut the game's settings and logs go to <out>\user (-userdir), never to a player's. Every mode
# ends with "PROVE <mode> OK" or "PROVE <mode> FAILED: <why>" and exit 0 or 1; the stills and logs stay in <out>.
param(
  [string]$Package = 'C:\Games\Cyberlane',
  [Parameter(Mandatory = $true)][string]$Out,
  [ValidateSet('still', 'connect', 'play', 'script', 'shortcut')][string]$Mode = 'still',
  [string]$Server = '',
  [int]$Seconds = 60,
  [int]$Limit = 0,
  [string]$Scene = 'default',
  [string]$InputFile = '',
  [switch]$OnScreen,
  [string]$Extra = '',
  # The size the offscreen modes draw at, "3840x2560". Empty: the main screen's own.
  [string]$Size = '',
  [string]$Shortcut = "$env:PUBLIC\Desktop\Cyberlane.lnk"
)
# 'Continue': the game's and the tools' standard error is no failure here; exit codes and the log decide.
$ErrorActionPreference = 'Continue'
function Say($m) { [Console]::Out.WriteLine(("{0:HH:mm:ss} {1}" -f (Get-Date), $m)) }
function Fail($why) { Say "PROVE $Mode FAILED: $why"; exit 1 }

New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
foreach ($f in Get-ChildItem $Out -File -EA SilentlyContinue | Where-Object { $_.Extension -in '.png', '.log', '.tsv' }) { Remove-Item $f.FullName }
if (Test-Path "$Out\user") { Remove-Item -Recurse -Force "$Out\user" }

# A program in the desktop of the user signed in at the PC: through a task that runs only while that user is signed
# in (the ssh session itself has no screen). Returns when the program ended or after $limit seconds.
function InSession($exe, $arguments, $dir, $limit) {
  $user = (Get-CimInstance Win32_ComputerSystem).UserName
  if (-not $user) { Fail 'nobody is signed in at the PC (this proof needs its screen)' }
  # That user writes into <out> (icacls: Set-Acl refused a folder whose list of rights was "not in canonical form").
  & icacls.exe $Out /grant "${user}:(OI)(CI)M" /T /Q | Out-Null
  $task = 'CyberlaneProof'
  Unregister-ScheduledTask -TaskName $task -Confirm:$false -EA SilentlyContinue
  $action = New-ScheduledTaskAction -Execute $exe -Argument $arguments -WorkingDirectory $dir
  $principal = New-ScheduledTaskPrincipal -UserId $user -LogonType Interactive -RunLevel Limited
  $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit (New-TimeSpan -Seconds ($limit + 60)) -Priority 4
  Register-ScheduledTask -TaskName $task -Action $action -Principal $principal -Settings $settings | Out-Null
  Start-ScheduledTask -TaskName $task
  Say "started in the desktop of $user"
  $sw = [Diagnostics.Stopwatch]::StartNew()
  do {
    Start-Sleep -Seconds 2
    $state = (Get-ScheduledTask -TaskName $task).State
  } while ($state -eq 'Running' -and $sw.Elapsed.TotalSeconds -lt $limit)
  if ($state -eq 'Running') { Stop-ScheduledTask -TaskName $task; Say "stopped after $limit s" }
  $rc = (Get-ScheduledTaskInfo -TaskName $task).LastTaskResult
  Unregister-ScheduledTask -TaskName $task -Confirm:$false
  return $rc
}
function LogLines($file) {
  Select-String -Path $file -Pattern 'CYBERLANE (client|server|screen|script|frames|frame time|interface scale)|RHI Adapter|Using .*RHI|FeatureLevel|ShaderPlatform|LogInit: Display: .*Resolution|Fatal error|Unhandled Exception' |
    Select-Object -First 80 | ForEach-Object { $l = ($_.Line -replace '^\[[^\]]*\]\[[ 0-9]*\]', ''); '  ' + $l.Substring(0, [Math]::Min(220, $l.Length)) }
}
$faults = 'CYBERLANE asset missing', 'CYBERLANE scene unreadable', 'Fatal error', 'Unhandled Exception', 'Assertion failed'

# ---- the installed game, started by its shortcut --------------------------------------------------------------------
if ($Mode -eq 'shortcut') {
  if (-not (Test-Path $Shortcut)) { Fail "no shortcut $Shortcut (step install first)" }
  if (-not $Limit) { $Limit = 480 + $Seconds }
  $user = (Get-CimInstance Win32_ComputerSystem).UserName
  # Hidden: the helper has no window of its own; the game it starts has.
  $rc = InSession "$env:SystemRoot\System32\conhost.exe" "--headless powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$PSScriptRoot\session.ps1`" -Out `"$Out`" -Shortcut `"$Shortcut`" -Seconds $Seconds" $Out $Limit
  # Whatever of the game is left is ended by its process id.
  foreach ($p in Get-CimInstance Win32_Process -Filter "Name like 'Cyberlane%.exe'") { Say "ending the game left over (process $($p.ProcessId))"; & taskkill.exe /PID $p.ProcessId /T /F | Out-Null }
  if (-not (Test-Path "$Out\session.log")) { Fail 'the helper in the desktop wrote nothing' }
  Get-Content "$Out\session.log" | ForEach-Object { "  $_" }
  $session = Get-Content "$Out\session.log" -Raw
  $profile = (Get-CimInstance Win32_UserProfile | Where-Object { $_.SID -eq (New-Object Security.Principal.NTAccount($user)).Translate([Security.Principal.SecurityIdentifier]).Value }).LocalPath
  $gameLog = "$profile\AppData\Local\Cyberlane\Saved\Logs\Cyberlane.log"
  if (-not (Test-Path $gameLog)) { Fail "the game wrote no log ($gameLog)" }
  Copy-Item $gameLog "$Out\game.log"
  Copy-Item "$profile\AppData\Local\Cyberlane\Saved\Logs\cyberlane-server.log" "$Out\server.log" -EA SilentlyContinue
  LogLines "$Out\game.log"
  $log = Get-Content "$Out\game.log" -Raw
  $bad = @()
  foreach ($pat in $faults) { if ($log -match [regex]::Escape($pat)) { $bad += $pat } }
  if ($log -notmatch 'CYBERLANE client: native/client') { $bad += 'the game did not run the real client' }
  if ($log -notmatch 'CYBERLANE server: ws://') { $bad += 'the game did not start its own server' }
  if ($session -notmatch 'covers the primary screen True') { $bad += 'the window does not cover the primary screen' }
  if ($session -match 'title bar True') { $bad += 'the window has a title bar' }
  if ($session -notmatch 'the match shows') { $bad += 'no match' }
  if ($session -notmatch 'SESSION done') { $bad += 'the helper did not end' }
  if ($session -match 'NOT IN FRONT') { $bad += 'another window was in front of the game' }
  # Windows writes block rules for a program the moment it asks its player whether the program may listen.
  # (The installation's own block rule, for the engine's trace port, is in the group Cyberlane.)
  $blocked = @(Get-NetFirewallApplicationFilter -Program "$Package\Cyberlane\Binaries\Win64\Cyberlane.exe" -EA SilentlyContinue | Get-NetFirewallRule | Where-Object { $_.Action -eq 'Block' -and $_.Group -ne 'Cyberlane' })
  if ($blocked.Count) { $bad += "the firewall asked about the game and holds $($blocked.Count) block rule(s) for it" }
  if ($session -match "Windows-Sicherheit|Windows Security") { $bad += 'Windows asked a question over the game' }
  if ($bad.Count) { Fail ($bad -join '; ') }
  Say "PROVE $Mode OK"
  exit 0
}

# ---- a package, with arguments -------------------------------------------------------------------------------------
$Package = (Resolve-Path $Package).Path
$game = "$Package\Cyberlane.exe"
if (-not (Test-Path $game)) { Fail "no Cyberlane.exe in $Package" }
$sceneFile = "$Package\Scenes\$Scene.json"
if (-not (Test-Path $sceneFile)) { Fail "no scene $sceneFile" }

# The main screen's own size; the offscreen modes draw at it too. The ssh session has no screen to ask: a helper in
# the desktop of the signed-in user says it (session.ps1 -Action screen); with nobody signed in, 3840 x 2560.
$W = 0; $H = 0; $UiScale = '1'
if ($Size -match '^(\d+)x(\d+)$') { $W = [int]$Matches[1]; $H = [int]$Matches[2] }
elseif ((Get-CimInstance Win32_ComputerSystem).UserName) {
  [void](InSession "$env:SystemRoot\System32\conhost.exe" "--headless powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$PSScriptRoot\session.ps1`" -Out `"$Out`" -Action screen" $Out 60)
  if ((Test-Path "$Out\screen.txt") -and ((Get-Content "$Out\screen.txt" -Raw) -match '^(\d+) (\d+) ([0-9.]+)')) { $W = [int]$Matches[1]; $H = [int]$Matches[2]; $UiScale = $Matches[3] }
}
if (-not $W) { $W = 3840; $H = 2560; $UiScale = '2' }
Say "size: $W x $H, Windows scales the screen by $UiScale"

if ($Mode -eq 'script') {
  if (-not (Test-Path $InputFile)) { Fail "no input script $InputFile" }
  Copy-Item $InputFile "$Out\proof.input"
} else {
  $steps = @'
0.0 wait home
1.0 key Enter tap
0.0 wait loading
0.5 shot loading
0.0 wait match
1.5 say at the start
1.6 shot start
2.4 beside 6 3
2.6 key RightMouseButton tap
5.6 say three seconds after the click
5.7 shot moved
'@
  if ($Mode -eq 'play') {
    # A minute of the match: walking to the lane, the first fights, a still every ten seconds.
    $t = 6.0
    for ($i = 1; $t -lt 6 + $Seconds; $i++) {
      $steps += "`n$([math]::Round($t + 0.2, 1)) beside $(8 + ($i % 3) * 4) $((-2 + ($i % 2) * 4))`n$([math]::Round($t + 0.4, 1)) key RightMouseButton tap`n$([math]::Round($t + 5, 1)) key Q tap"
      if ($i % 2 -eq 0) { $steps += "`n$([math]::Round($t + 9.5, 1)) shot m$('{0:D2}' -f [int]($t + 4))" }
      $t += 10
    }
  }
  $steps += "`n$([math]::Round($(if ($Mode -eq 'play') { 6.5 + $Seconds } else { 6.3 }), 1)) quit`n"
  Set-Content -Path "$Out\proof.input" -Value $steps -Encoding ascii
}

$screenMode = ($Mode -eq 'play' -or ($Mode -eq 'script' -and $OnScreen))
$gameArgs = @("-CyberlaneScene=$sceneFile", "-userdir=$Out\user", '-nosplash', "-abslog=$Out\game.log")
# Without a window the game draws at the screen's size and is told the screen's scale. On the screen it finds both
# itself, as a player's start does; -unattended is left out there, because Unreal takes an unattended game for
# unaware of the desktop's scaling (it then saw 1920 x 1280 on the 3840 x 2560 screen and Windows stretched it).
$offscreen = @('-unattended', '-RenderOffscreen', '-windowed', "-ResX=$W", "-ResY=$H", '-ForceRes', "-CyberlaneUiScale=$UiScale", '-nosound')
if ($Mode -eq 'still') {
  $gameArgs += $offscreen + @("-CyberlaneShot=$Out\still.png", '-CyberlaneWarmup=12')
} else {
  $gameArgs += @("-CyberlaneInput=$Out\proof.input", "-CyberlaneShot=$Out\play.png", '-CyberlaneLogIntents', "-CyberlaneFrameLog=$Out\frames.tsv")
  if ($Server) { $gameArgs += "-CyberlaneServer=$Server" }
  if (-not $screenMode) { $gameArgs += $offscreen }
}
if ($Extra) { $gameArgs += ($Extra -split ' ' | Where-Object { $_ }) }
if (-not $Limit) { $Limit = $(if ($Mode -eq 'play') { 240 + $Seconds } elseif ($Mode -eq 'still') { 180 } else { 300 }) }
Say "game: $game $($gameArgs -join ' ')"
$sw = [Diagnostics.Stopwatch]::StartNew()

if ($screenMode) {
  $quoted = ($gameArgs | ForEach-Object { if ($_ -match ' ') { "`"$_`"" } else { $_ } }) -join ' '
  $rc = InSession $game $quoted $Package $Limit
  foreach ($p in Get-CimInstance Win32_Process -Filter "Name like 'Cyberlane%.exe'" | Where-Object { $_.CommandLine -like "*$Out*" }) { & taskkill.exe /PID $p.ProcessId /T /F | Out-Null }
} else {
  $p = Start-Process -FilePath $game -ArgumentList $gameArgs -WorkingDirectory $Package -PassThru -WindowStyle Hidden
  if (-not $p.WaitForExit($Limit * 1000)) {
    # The game and what it started (the server ends with the game's job): by the process this script started.
    & taskkill.exe /PID $p.Id /T /F | Out-Null
    $rc = 124
  } else { $rc = $p.ExitCode }
}
Say ("the game ran {0:N1} s and ended with {1}" -f $sw.Elapsed.TotalSeconds, $rc)
if (-not (Test-Path "$Out\game.log")) { Fail 'the game wrote no log' }
$log = Get-Content "$Out\game.log" -Raw
LogLines "$Out\game.log"
$bad = @()
foreach ($pat in $faults) { if ($log -match [regex]::Escape($pat)) { $bad += $pat } }
if ($screenMode -and $log -notmatch "interface scale [0-9.]+ \([^)]*\) for a view of $W x $H") { $bad += "the game did not draw the screen's $W x $H" }
if ($Mode -eq 'still') {
  if (-not (Test-Path "$Out\still.png")) { $bad += 'no still' }
} else {
  if ($log -notmatch 'CYBERLANE client: native/client') { $bad += 'the game did not run the real client' }
  if (-not $Server -and $log -notmatch 'CYBERLANE server: ws://') { $bad += 'the game did not start its own server' }
  if ($Mode -eq 'script') {
    # The script's last line is `quit`: a game that ended by itself with 0 played every line before it. What the
    # lines saw is in the log above, for the reader.
  } else {
    foreach ($step in 'Loading', 'Loading -> Match') { if ($log -notmatch "CYBERLANE screen .*$([regex]::Escape($step))") { $bad += "no screen change '$step'" } }
    $at = { param($what) if ($log -match "CYBERLANE script: $what[^\n]*own Operative [0-9-]* at ([0-9.]+/[0-9.]+),") { $Matches[1] } else { '' } }
    $a = & $at 'at the start'; $b = & $at 'three seconds'
    if (-not $a -or -not $b -or $a -eq $b -or $a -eq '0.00/0.00') { $bad += "the own Operative did not move (start '$a', after the click '$b')" } else { Say "the own Operative went from $a to $b" }
    if (-not (Test-Path "$Out\play-moved.png")) { $bad += 'no still after the click' }
  }
}
if ($rc -ne 0) { $bad += "exit code $rc" }
if ($bad.Count) { Fail ($bad -join '; ') }
Say "PROVE $Mode OK"
exit 0

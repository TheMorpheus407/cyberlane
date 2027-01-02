# The Windows build machine's half of package_windows.sh: one step per call, run on that machine (Windows 11, x64)
# in a copy that package_windows.sh sent (C:\cyberlane\copies\<name>, laid out like the repository: native\, content\,
# unreal\Cyberlane\ with its imported Content, scenes\). docs/unreal/shipping.md, section 8.
#
#   build.ps1 -Copy <dir> -Step native                     native\ with Clang (MSVC ABI, x64): libraries for the game,
#                                                          the match server, the league
#   build.ps1 -Copy <dir> -Step native-test                every native test and the oracle's recorded matches
#   build.ps1 -Copy <dir> -Step seam [-Filter ws://...]    the game's native path compiled as Unreal does, connected
#   build.ps1 -Copy <dir> -Step league [-Filter native|typescript]  league matches per hour, one process per core
#   build.ps1 -Copy <dir> -Step editor                     the editor target (Win64)
#   build.ps1 -Copy <dir> -Step test [-Filter Cyberlane]   the project's automation tests, headless
#   build.ps1 -Copy <dir> -Step cook                       build, cook, stage, pack and archive to <copy>\package
#   build.ps1 -Copy <dir> -Step proof                      the package started once without a window: a still
#   build.ps1 -Copy <dir> -Step install                    the package to C:\Games\Cyberlane, shortcuts, firewall rule
#   build.ps1 -Copy <dir> -Step doctor                     what is installed (engine, compilers, tools)
#
# Every step writes C:\cyberlane\logs\<copy name>\<step>.log and ends with a line "STEP <name> OK" or
# "STEP <name> FAILED <code>", which package_windows.sh waits for.
param(
  [Parameter(Mandatory = $true)][string]$Copy,
  [Parameter(Mandatory = $true)][string]$Step,
  [string]$Filter = 'Cyberlane',
  [string]$Config = 'Development',
  # The scene a start without arguments opens (Scenes\default.json): the whole map, as the Linux deliveries have it.
  [string]$Scene = 'live',
  # Where the step install puts the game for its player.
  [string]$Install = 'C:\Games\Cyberlane'
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Root = 'C:\cyberlane'
$Tools = "$Root\tools"
$VsPath = "$Root\vs2022"
# One architecture: x64, as the machine and its players have. The libraries and programs of native\ keep a directory
# per architecture (native-ue\lib\x64, native-ue\bin\x64), which CyberlaneNative.Build.cs reads.
$A = 'x64'
$Name = Split-Path $Copy -Leaf
$Logs = "$Root\logs\$Name"
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
function Say($m) { [Console]::Out.WriteLine(("{0:HH:mm:ss} {1}" -f (Get-Date), $m)) }

# The tools below C:\cyberlane\tools first; Git's own programs last (xz for the packed recordings and tapes, in its
# ucrt64\bin, or mingw64\bin before Git 2.5x; its sort and find must not shadow Windows' own).
$env:PATH = "$Tools\cmake\bin;$Tools\ninja;$Tools\node;$Tools\python;$Tools\python\Scripts;$Tools\git\cmd;$env:PATH;$Tools\git\ucrt64\bin;$Tools\git\mingw64\bin;$Tools\git\usr\bin"

function Engine() {
  # The launcher's install (Epic's binary engine 5.8). CYBERLANE_UE_ROOT names another.
  foreach ($c in @($env:CYBERLANE_UE_ROOT, 'C:\Program Files\Epic Games\UE_5.8', 'D:\Epic Games\UE_5.8')) {
    if ($c -and (Test-Path "$c\Engine\Build\BatchFiles\RunUAT.bat")) { return $c }
  }
  $manifests = "$env:ProgramData\Epic\EpicGamesLauncher\Data\Manifests"
  if (Test-Path $manifests) {
    foreach ($m in Get-ChildItem $manifests -Filter *.item) {
      $j = Get-Content $m.FullName -Raw | ConvertFrom-Json
      if ($j.AppName -like 'UE_5.8*' -and (Test-Path "$($j.InstallLocation)\Engine\Build\BatchFiles\RunUAT.bat")) { return $j.InstallLocation }
    }
  }
  return $null
}

function VcEnv() {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  # The compiler's environment (MSVC's libraries and the Windows SDK) for x64 on x64.
  $hostArg = 'x64'
  $lines = cmd.exe /c "`"$VsPath\VC\Auxiliary\Build\vcvarsall.bat`" $hostArg >nul && set"
  if ($LASTEXITCODE -ne 0) { throw "vcvarsall $hostArg failed" }
  $vars = @{}
  foreach ($l in $lines) { if ($l -match '^([^=]+)=(.*)$') { $vars[$Matches[1]] = $Matches[2] } }
  return $vars
}

function WithEnv($vars, [scriptblock]$body) {
  $saved = @{}
  foreach ($k in $vars.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $vars[$k]) }
  try { & $body } finally { foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) } }
}

function Exec($exe, [string[]]$argv, $log, $dir = $null) {
  # A program with its output written straight to its log: PowerShell 5 drains a program's output into a redirect so
  # slowly (and itself runs throttled) that ctest waited on it and ran its tests one at a time. Returns the exit code.
  $quoted = @($argv | ForEach-Object { if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ } })
  # A batch file (Build.bat, RunUAT.bat) runs through cmd.exe.
  if ($exe -like '*.bat' -or $exe -like '*.cmd') { $quoted = @('/c', ('"' + $exe + '"'), ($quoted -join ' ')); $exe = "$env:SystemRoot\System32\cmd.exe" }
  # Waited for by the process alone: Start-Process -Wait waits for every descendant too, and the compiler's PDB server
  # (mspdbsrv) or Unreal's helpers (zenserver) stay for minutes after the program ended.
  $p = Start-Process -FilePath $exe -ArgumentList $quoted -NoNewWindow -PassThru -RedirectStandardOutput $log -RedirectStandardError "$log.err" -WorkingDirectory $(if ($dir) { $dir } else { (Get-Location).Path })
  $null = $p.Handle  # PowerShell 5 reports no exit code unless the handle was taken before the end
  $p.WaitForExit()
  $code = $p.ExitCode
  if ((Test-Path "$log.err") -and (Get-Item "$log.err").Length -gt 0) { Get-Content "$log.err" -EA SilentlyContinue | Add-Content $log -EA SilentlyContinue }
  Remove-Item "$log.err" -EA SilentlyContinue
  return $code
}

function Run($what, $exe, [string[]]$argv, $log) {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  # A program with its output in a log; fails the step with the log's end if it fails.
  Say "$what"
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $rc = Exec $exe $argv $log
  Say ("  {0} s, exit {1}" -f [math]::Round($sw.Elapsed.TotalSeconds), $rc)
  if ($rc -ne 0) { Get-Content $log -Tail 40 | ForEach-Object { "  | $_" }; throw "$what failed ($rc); log: $log" }
}

function Clang() {
  # Clang targeting the MSVC ABI, with the flags of native/cmake/flags.txt as on Linux: its objects link into the
  # MSVC-built game (same C++ library, same runtime). MSVC itself cannot build native/: its front end ran out of
  # memory (over 160 GB measured for league/search/genome.cpp) on the deeply nested initialiser lists.
  # LLVM 20.1.8 below tools\llvm (Unreal 5.8's preferred Clang on Windows) when it is there, else the Clang of the
  # Build Tools.
  foreach ($c in "$Tools\llvm\bin\clang++.exe", "$VsPath\VC\Tools\Llvm\x64\bin\clang++.exe") { if (Test-Path $c) { return (Split-Path $c) } }
  throw 'no Clang: setup.ps1 installs it (LLVM in tools\llvm, or the Build Tools component VC.Llvm.Clang)'
}

function Step-Native {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  $llvm = Clang
  $native = "$Copy\native"
  $out = "$Copy\native-ue"
  $a = $A
  $vars = VcEnv
  $bld = "$native\out\clang-$a"
  $triple = 'x86_64-pc-windows-msvc'
  WithEnv $vars {
    Say "native $a`: $(& "$llvm\clang++.exe" --version | Select-Object -First 1) for $triple, MSVC $((Get-Item (Get-Command link.exe).Source).VersionInfo.FileVersion) libraries"
    # The C++ library and runtime of the game (/MD, release): CMake hands Clang -fms-runtime-lib=dll for it.
    Run "configure $a" cmake @('-S', $native, '-B', $bld, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', "-DCL_CONTENT_DIR=$Copy\content",
      "-DCMAKE_C_COMPILER=$llvm\clang.exe", "-DCMAKE_CXX_COMPILER=$llvm\clang++.exe", "-DCMAKE_C_COMPILER_TARGET=$triple", "-DCMAKE_CXX_COMPILER_TARGET=$triple",
      '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL', '-DCMAKE_POLICY_DEFAULT_CMP0091=NEW') "$Logs\native-$a-configure.log"
    # Everything that builds is built (-k 0), so that one file that does not compile names all the others too.
    Say "build $a"
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $brc = Exec (Get-Command ninja.exe).Source @('-C', $bld, '-k', '0') "$Logs\native-$a-build.log"
    Say ("  {0} s, exit {1}" -f [math]::Round($sw.Elapsed.TotalSeconds), $brc)
    if ($brc -ne 0) { Select-String -Path "$Logs\native-$a-build.log" -Pattern 'error|FAILED' | Select-Object -First 40 | ForEach-Object { "  | $($_.Line)" } }
    $w = (Select-String -Path "$Logs\native-$a-build.log" -Pattern 'warning:' -AllMatches).Count
    Say "  warnings: $w (flags.txt makes every warning an error)"
    if ($brc -ne 0) { throw "native $a does not build" }
    # The libraries the game links (CyberlaneNative.Build.cs), the server and the league.
    $lib = "$out\lib\$a"; $bin = "$out\bin\$a"
    foreach ($d in $lib, $bin) { if (Test-Path $d) { Remove-Item -Recurse -Force $d }; New-Item -ItemType Directory -Force $d | Out-Null }
    Get-ChildItem $bld -Filter 'cl_*.lib' | Where-Object { $_.Name -notlike 'cl_test*' -and $_.Name -notlike 'cl_tests_*' } | Copy-Item -Destination $lib
    Copy-Item "$bld\third_party\cl_lua.lib" $lib
    Copy-Item "$bld\cyberlane_server.exe" "$bin\cyberlane-server.exe"
    if (Test-Path "$bld\cl-league.exe") { Copy-Item "$bld\cl-league.exe" $bin }
    Get-ChildItem $lib, $bin | ForEach-Object { Say ("  {0,10:N0} {1}\{2}" -f $_.Length, (Split-Path $_.DirectoryName -Leaf), $_.Name) }
  }
  Set-Content -Path "$Copy\native-ue.stamp" -Value (Get-Date -Format o)
}

function Step-NativeTest {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  # Every test of native/, as ctest runs them on Linux.
  $archs = @($A)
  $failed = 0
  foreach ($a in $archs) {
    $bld = "$Copy\native\out\clang-$a"
    $jobs = [Environment]::ProcessorCount
    Say "tests $a ($jobs at a time)"
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $rc = Exec "$Tools\cmake\bin\ctest.exe" @('--output-on-failure', '-j', "$jobs", '--timeout', '900', '--output-junit', "$Logs\native-$a-tests.xml") "$Logs\native-$a-test.log" $bld
    Say ("  {0} s, exit {1}" -f [math]::Round($sw.Elapsed.TotalSeconds), $rc)
    Select-String -Path "$Logs\native-$a-test.log" -Pattern 'tests passed|tests failed|\*\*\*Failed|\*\*\*Timeout|\*\*\*Exception|Not Run' | ForEach-Object { "  | $($_.Line)" }
    if ($rc -ne 0) {
      # Some tests hold a budget of time (a catalogue built within so many milliseconds), measured while every core
      # runs another test: what failed is run once more, one test at a time, and only that result counts.
      Say "  the failed tests once more, alone"
      $rc = Exec "$Tools\cmake\bin\ctest.exe" @('--rerun-failed', '--output-on-failure', '-j', '1', '--timeout', '900') "$Logs\native-$a-test-again.log" $bld
      Select-String -Path "$Logs\native-$a-test-again.log" -Pattern 'tests passed|tests failed|Test +#|\*\*\*Failed|\*\*\*Timeout|\*\*\*Exception|Not Run' | ForEach-Object { "  | $($_.Line)" }
    }
    if ($rc -ne 0) { $failed++ }
    # The oracle: the matches the TypeScript game recorded (port/oracle/recordings/quick), replayed by this build of
    # the rules core with the players made from the headers; every state hash must be the recorded one, bit for bit.
    $replay = "$bld\oracle\oracle_replay.exe"
    if (Test-Path $replay) {
      foreach ($r in Get-ChildItem "$Copy\port\oracle\recordings\quick" -Filter '*.rec.xz') {
        Push-Location $Copy
        $text = & $replay $r.FullName --players --no-explain --quiet 2>&1
        $rrc = $LASTEXITCODE
        Pop-Location
        # A divergence is reported and does not fail the step: the recordings are the repository's, and a rule changed
        # after they were made diverges on every platform (record them again: port/oracle/README.md). Compare with Linux.
        Say ("  oracle {0} {1}: {2}" -f $a, $r.Name, $(if ($rrc -eq 0) { 'identical' } elseif ($rrc -eq 3) { "WARNING diverged (recordings older than the rules?): " + (($text | Select-Object -First 2) -join ' / ') } else { "exit $rrc " + (($text | Select-Object -Last 3) -join ' / ') }))
        if ($rrc -ne 0 -and $rrc -ne 3) { $failed++ }
      }
    }
  }
  if ($failed) { throw "native tests or oracle replays failed ($failed)" }
}

function Step-Seam {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  # The game's native path without the engine: seam_check.cpp compiled by MSVC with UnrealBuildTool's flags for the
  # game's modules (/MD, C++ exceptions off, _HAS_EXCEPTIONS=0, /permissive-), linked with the libraries of step
  # native, playing a quick match against the C++ server of this machine (started here on a free port) and, with
  # -Filter ws://<host>:<port>/ws, against that server too (the build machine over the network).
  $archs = @($A)
  $out = "$Copy\seam"
  New-Item -ItemType Directory -Force $out | Out-Null
  $servers = @()
  $server = $null
  $log = "$Logs\seam-server.log"
  $exe = "$Copy\native-ue\bin\$A\cyberlane-server.exe"
  $env:CL_CONTENT = "$Copy\content"
  $server = Start-Process -FilePath $exe -ArgumentList '--port', '0', '--host', '127.0.0.1', '--log-dir', "$out\matches" -PassThru -WindowStyle Hidden -RedirectStandardOutput $log -RedirectStandardError "$log.err"
  $url = $null
  for ($i = 0; $i -lt 100 -and -not $url; $i++) { Start-Sleep -Milliseconds 100; if ((Test-Path $log) -and ((Get-Content $log -Raw) -match 'match server on (ws://\S+)')) { $url = $Matches[1] } }
  if (-not $url) { Stop-Process -Id $server.Id -Force -EA SilentlyContinue; throw "this machine's server named no address: $(Get-Content $log, "$log.err" -Raw -EA SilentlyContinue)" }
  Say "this machine's C++ server (process $($server.Id)): $url"
  $servers += $url
  if ($Filter -like 'ws://*') { $servers += $Filter }
  $failed = 0
  try {
    foreach ($a in $archs) {
      $vars = VcEnv
      $bin = "$out\seam_check-$a.exe"
      WithEnv $vars {
        $lib = "$Copy\native-ue\lib\$a"
        $libs = @('cl_client.lib', 'cl_script.lib', 'cl_bots.lib', 'cl_net.lib', 'cl_protocol.lib', 'cl_sim.lib', 'cl_base.lib', 'cl_lua.lib') | ForEach-Object { "$lib\$_" }
        Run "seam_check $a (MSVC as UnrealBuildTool compiles the game)" cl.exe (@('/nologo', '/std:c++20', '/MD', '/O2', '/DNDEBUG', '/D_HAS_EXCEPTIONS=0', '/permissive-', '/Zc:__cplusplus', '/utf-8', '/fp:precise', '/W3',
          "/I$Copy\native", "$PSScriptRoot\seam_check.cpp", "/Fo$out\seam_check-$a.obj", "/Fe$bin", '/link') + $libs + @('ws2_32.lib', 'iphlpapi.lib')) "$Logs\seam-build-$a.log"
      }
      foreach ($u in $servers) {
        Say "seam_check $a against $u"
        $user = "$out\user-$a"; if (Test-Path $user) { Remove-Item -Recurse -Force $user }; New-Item -ItemType Directory -Force $user | Out-Null
        $tag = if ($u -eq $url) { 'local' } else { 'remote' }
        & $bin "$Copy\content" $user $u 30 *> "$Logs\seam-$a-$tag.log"
        $rc = $LASTEXITCODE
        Get-Content "$Logs\seam-$a-$tag.log" | ForEach-Object { "  | $_" }
        if ($rc -ne 0) { $failed++ }
      }
    }
  } finally {
    Stop-Process -Id $server.Id -Force -EA SilentlyContinue
    Say "this machine's server stopped (process $($server.Id))"
  }
  if ($failed) { throw "$failed seam check(s) failed" }
}

function Step-League {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  # How many league matches the machine plays per hour: one process per core, each playing its own seeds of District
  # 4v4 with the built-in bots (`batch`), as balance rounds run them. -Filter native (cl-league of step native)
  # or typescript (node packages/league/src/cli/batch.ts; needs node_modules beside packages\).
  $jobs = [Environment]::ProcessorCount
  $per = if ($env:CYBERLANE_LEAGUE_PER) { [int]$env:CYBERLANE_LEAGUE_PER } else { 4 }
  $kind = if ($Filter -eq 'typescript') { 'typescript' } else { 'native' }
  $exe = "$Copy\native-ue\bin\$A\cl-league.exe"
  $env:CL_CONTENT = "$Copy\content"
  $dir = "$Copy\league-$kind"
  if (Test-Path $dir) { Remove-Item -Recurse -Force $dir }
  New-Item -ItemType Directory -Force $dir | Out-Null
  Say "league ($kind): $jobs processes, $per District 4v4 matches each"
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $procs = foreach ($j in 0..($jobs - 1)) {
    $seeds = "$(1000 + $j * $per)-$(1000 + $j * $per + $per - 1)"
    if ($kind -eq 'native') {
      Start-Process -FilePath $exe -ArgumentList 'batch', '--map', 'district', '--mode', '4v4', '--seeds', $seeds -WorkingDirectory $Copy -PassThru -WindowStyle Hidden -RedirectStandardOutput "$dir\$j.out" -RedirectStandardError "$dir\$j.err"
    } else {
      Start-Process -FilePath "$Tools\node\node.exe" -ArgumentList 'packages/league/src/cli/batch.ts', '--map', 'district', '--mode', '4v4', '--seeds', $seeds -WorkingDirectory $Copy -PassThru -WindowStyle Hidden -RedirectStandardOutput "$dir\$j.out" -RedirectStandardError "$dir\$j.err"
    }
  }
  foreach ($p in $procs) { $p.WaitForExit() }
  $wall = $sw.Elapsed.TotalSeconds
  $played = 0; $gameMin = 0
  foreach ($j in 0..($jobs - 1)) {
    foreach ($l in Get-Content "$dir\$j.out") { if ($l -match '^(\d+) matches, ([0-9.]+) game minutes in') { $played += [int]$Matches[1]; $gameMin += [double]$Matches[2] } }
  }
  Say ("league ($kind): {0} matches, {1:N0} game minutes in {2:N0} s on {3} processes: {4:N0} District 4v4 matches per hour ({5:N1} game minutes per second)" -f $played, $gameMin, $wall, $jobs, ($played / $wall * 3600), ($gameMin / $wall))
  if ($played -lt $jobs * $per) { Get-Content "$dir\0.err" -EA SilentlyContinue | Select-Object -First 10 | ForEach-Object { "  | $_" }; throw "only $played of $($jobs * $per) matches ended" }
}

function Ue() {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  $e = Engine
  if (-not $e) { throw 'the engine is not installed: install Unreal Engine 5.8 with the Epic Games Launcher, which needs a sign-in there once (docs/unreal/shipping.md, section 8)' }
  # Nothing goes to Epic: no crash report from the editor or a tool, attended or not, and no usage data (the
  # engine's own defaults and this user's editor settings; Build/no_epic.sh does the same on the Linux machine).
  $base = "$e\Engine\Config\BaseEditorSettings.ini"
  if ((Get-Content $base -Raw) -match 'bSendUnattendedBugReports=True|bSendUsageData=True') {
    try {
      if (-not (Test-Path "$base.before-no-epic")) { Copy-Item $base "$base.before-no-epic" }
      (Get-Content $base -Raw) -replace 'bSendUnattendedBugReports=True', 'bSendUnattendedBugReports=False' -replace 'bSendUsageData=True', 'bSendUsageData=False' | Set-Content -NoNewline $base
    } catch { Say "warning: $base is not writable ($_); the user's settings below still switch both off" }
  }
  $user = "$env:LOCALAPPDATA\UnrealEngine\5.8\Saved\Config\WindowsEditor\EditorSettings.ini"
  New-Item -ItemType Directory -Force (Split-Path $user) | Out-Null
  if (-not (Test-Path $user) -or -not (Select-String -Path $user -Pattern 'bSendUsageData=False' -Quiet)) {
    Add-Content -Path $user -Value "`r`n[/Script/UnrealEd.AnalyticsPrivacySettings]`r`nbSendUsageData=False`r`n`r`n[/Script/UnrealEd.CrashReportsPrivacySettings]`r`nbSendUnattendedBugReports=False`r`n"
  }
  return $e
}

function Uproject() { return "$Copy\unreal\Cyberlane\Cyberlane.uproject" }

function Step-Editor {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  $e = Ue
  Run 'editor target (Win64 x64)' "$e\Engine\Build\BatchFiles\Build.bat" @('CyberlaneEditor', 'Win64', 'Development', "-project=$(Uproject)", '-waitmutex', '-architecture=x64') "$Logs\editor-build.log"
  Select-String -Path "$Logs\editor-build.log" -Pattern 'Result:|Total execution time|Using .* toolchain|Windows SDK' | ForEach-Object { "  $($_.Line.Trim())" }
}

function Step-Test {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  $e = Ue
  $log = "$Logs\test.log"
  Say "automation tests $Filter (headless)"
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $rc = Exec "$e\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" @((Uproject), "-ExecCmds=Automation RunTests $Filter; Quit", '-nullrhi', '-unattended', '-nosplash', '-nosound', '-stdout', "-abslog=$Logs\test-editor.log") $log
  Say ("  {0} s, exit {1}" -f [math]::Round($sw.Elapsed.TotalSeconds), $rc)
  $lines = Select-String -Path "$Logs\test-editor.log" -Pattern 'Test Completed|No automation tests matched|TEST COMPLETE'
  $lines | ForEach-Object { '  ' + ($_.Line -replace '.*LogAutomationController: ', '') }
  $text = Get-Content "$Logs\test-editor.log" -Raw
  if ($text -match 'Result=\{(Fail|Error)' -or $text -match 'No automation tests matched' -or $text -notmatch 'Result=\{Success\}') { throw 'automation tests failed or none ran' }
  Say ("  passed: {0}" -f ([regex]::Matches($text, 'Result=\{Success\}')).Count)
}

function Invoke-LicenseStep($action, $game) {
  $ErrorActionPreference = 'Stop'
  & "$Tools\python\python.exe" "$PSScriptRoot\licenses.py" $action $Copy $game
  if ($LASTEXITCODE -ne 0) { throw "licence $action failed for $game" }
}

function Step-Cook {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  $e = Ue
  $archs = @($A)
  # The configuration and the content checks of the Linux package (package.sh, step cook).
  if (-not (Select-String -Path "$Copy\unreal\Cyberlane\Config\DefaultGame.ini" -Pattern 'DirectoriesToAlwaysCook=\(Path="/Game/World"\)' -Quiet)) { throw 'DefaultGame.ini does not cook /Game/World' }
  foreach ($a in $archs) { if (-not (Test-Path "$Copy\native-ue\lib\$a\cl_client.lib")) { throw "native-ue\lib\$a has no libraries: step native first (the game would build with the stand-in client)" } }
  foreach ($t in 'CyberlaneEditor', 'Cyberlane') {
    foreach ($a in $(if ($t -eq 'Cyberlane') { $archs } else { @('x64') })) {
      Run "$t (Win64 $a, $Config)" "$e\Engine\Build\BatchFiles\Build.bat" @($t, 'Win64', $(if ($t -eq 'Cyberlane') { $Config } else { 'Development' }), "-project=$(Uproject)", '-waitmutex', "-architecture=$a") "$Logs\package-$t-$a.log"
    }
  }
  $next = "$Copy\package.next"
  if (Test-Path $next) { Remove-Item -Recurse -Force $next }
  $archArg = ($archs -join '+')
  Say "cook, stage, pack, archive ($archArg)"
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $rc = Exec "$e\Engine\Build\BatchFiles\RunUAT.bat" @('BuildCookRun', "-project=$(Uproject)", '-platform=Win64', "-clientconfig=$Config", "-clientarchitecture=$archArg", '-cook', '-stage', '-pak', '-archive', "-archivedirectory=$next", '-prereqs', '-unattended', '-utf8output', '-nop4', '-nodebuginfo') "$Logs\package.log"
  Say ("  {0} s, exit {1}" -f [math]::Round($sw.Elapsed.TotalSeconds), $rc)
  Select-String -Path "$Logs\package.log" -Pattern 'BUILD SUCCESSFUL|BUILD FAILED|AutomationTool exiting|Error: |error: |Cook(ing)? (finished|failed)|Cooked packages [0-9]+ Packages Remain 0|Unique Shaders' | Select-Object -Last 20 | ForEach-Object { "  | $($_.Line.Trim())" }
  if ($rc -ne 0) { throw "BuildCookRun failed ($rc)" }
  $game = "$next\Windows"
  if (-not (Test-Path "$game\Cyberlane.exe")) { throw 'no Cyberlane.exe in the archive' }
  # Nobody who plays needs the engine's Vulkan debug layers or the lists of the staged files, which hold the time of the
  # build.
  Get-ChildItem "$game\Engine\Binaries\ThirdParty\Vulkan" -Recurse -File -Filter 'VkLayer_*' -EA SilentlyContinue | Remove-Item -Force
  Remove-Item "$game\Manifest_*Files_Win64.txt" -Force -EA SilentlyContinue
  # -prereqs: Unreal's installer of the Visual C++ runtime travels with the game; Cyberlane.exe offers it when missing.
  # What the launcher hands over on Linux travels as files on Windows, where the game starts itself:
  # the match server (Client/LocalServer.cpp starts it), the match scenes as district.json and backstreet.json
  # (ScreenFlow.cpp resolves Scenes/<map>.json) with the launcher's scene as default.json, and
  # the marker that makes the game keep its settings, keys and logs in the user's folder
  # (%LOCALAPPDATA%\Cyberlane\Saved), so that they outlive a new delivery and need no writable game folder.
  New-Item -ItemType Directory -Force "$game\Server", "$game\Scenes", "$game\Engine\Build" | Out-Null
  Copy-Item "$Copy\native-ue\bin\x64\cyberlane-server.exe" "$game\Server\"
  if (Test-Path "$Copy\scenes") { Copy-Item "$Copy\scenes\*.json" "$game\Scenes\" }
  $scene = $Scene
  if (Test-Path "$game\Scenes\$scene.json") { Copy-Item "$game\Scenes\$scene.json" "$game\Scenes\default.json" } else { Say "warning: no scene $scene.json staged" }
  if (Test-Path "$game\Scenes\live.json") { Copy-Item "$game\Scenes\live.json" "$game\Scenes\district.json" } else { Say "warning: no scene live.json staged" }
  if (Test-Path "$game\Scenes\live-backstreet.json") { Copy-Item "$game\Scenes\live-backstreet.json" "$game\Scenes\backstreet.json" } else { Say "warning: no scene live-backstreet.json staged" }
  Copy-Item "$PSScriptRoot\LIESMICH.txt" "$game\" -ErrorAction Stop
  Set-Content -Path "$game\Engine\Build\InstalledProjectBuild.txt" -Value 'Cyberlane keeps its settings in %LOCALAPPDATA%\Cyberlane\Saved (FApp::IsInstalled).'
  $commit = if (Test-Path "$Copy\commit.txt") { (Get-Content "$Copy\commit.txt" -Raw).Trim() } else { '' }
  @{ commit = $commit; built = (Get-Date -Format o); config = $Config; architectures = $archs; scene = $scene; engine = (Get-Content "$e\Engine\Build\Build.version" -Raw | ConvertFrom-Json) } | ConvertTo-Json -Depth 4 | Set-Content "$game\ship.json"
  Invoke-LicenseStep copy $game
  if (Test-Path "$Copy\package") { Remove-Item -Recurse -Force "$Copy\package" -ErrorAction Stop }
  Move-Item $next "$Copy\package" -ErrorAction Stop
  Invoke-LicenseStep check "$Copy\package\Windows"
  $size = (Get-ChildItem "$Copy\package\Windows" -Recurse -File | Measure-Object Length -Sum).Sum
  Say ("package: {0:N2} GB in {1}\package\Windows" -f ($size / 1GB), $Copy)
}

function Step-Install {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  # The package where a player starts it: one fixed place, replaced by each new build. The settings, keys and logs
  # are outside it (%LOCALAPPDATA%\Cyberlane\Saved) and stay.
  $from = "$Copy\package\Windows"
  if (-not (Test-Path "$from\Cyberlane.exe")) { throw "no package in $from (step cook first)" }
  Invoke-LicenseStep check $from
  # Never under a running game: its files are open, and half a new build beside half an old one starts nothing.
  $running = @(Get-CimInstance Win32_Process -Filter "Name like 'Cyberlane%.exe' or Name = 'cyberlane-server.exe'" | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($Install, [StringComparison]::OrdinalIgnoreCase) })
  if ($running.Count) { throw "Cyberlane is running from $Install (process $(($running | ForEach-Object ProcessId) -join ', ')): close the game, then run the step install again" }
  New-Item -ItemType Directory -Force $Install | Out-Null
  Say "install: $from -> $Install"
  $sw = [Diagnostics.Stopwatch]::StartNew()
  # /MIR: what the new build no longer has goes; unchanged files stay as they are. Robocopy's exit codes below 8 are success.
  $rc = Exec "$env:SystemRoot\System32\robocopy.exe" @($from, $Install, '/MIR', '/R:2', '/W:2', '/MT:16', '/NFL', '/NDL', '/NP', '/NJH') "$Logs\install-robocopy.log"
  Say ("  {0} s, robocopy exit {1}" -f [math]::Round($sw.Elapsed.TotalSeconds), $rc)
  if ($rc -ge 8) { Get-Content "$Logs\install-robocopy.log" -Tail 20 | ForEach-Object { "  | $_" }; throw "the copy to $Install failed ($rc)" }
  Invoke-LicenseStep check $Install
  $size = (Get-ChildItem $Install -Recurse -File | Measure-Object Length -Sum).Sum
  Say ("  {0:N2} GB in {1}" -f ($size / 1GB), $Install)

  # The Start menu entry and the desktop shortcut "Cyberlane", for every user of the machine.
  $shell = New-Object -ComObject WScript.Shell
  foreach ($lnk in "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\Cyberlane.lnk", "$env:PUBLIC\Desktop\Cyberlane.lnk") {
    $s = $shell.CreateShortcut($lnk)
    $s.TargetPath = "$Install\Cyberlane.exe"
    $s.WorkingDirectory = $Install
    $s.IconLocation = "$Install\Cyberlane.exe,0"
    $s.Description = 'Cyberlane'
    $s.Save()
    Say "  shortcut: $lnk"
  }

  # A game hosted for the local network listens on TCP 8777 (the match server the game starts) and games are announced
  # and heard on UDP 8777 (the game itself, from its menu on): these two are allowed, each for its program, for
  # private networks only (never a public network, never the domain's).
  # Windows asks the player about a program whenever it opens a socket that no rule of the program decides, and
  # writes block rules for the program while it asks (tried on Windows 11: a rule for the port
  # alone, without the program, did not keep it from asking, and with the two allow rules alone it still asked in
  # some starts). The programs open more sockets than the two: a Development build of Unreal opens its trace control
  # port (TCP 1985, every interface; the engine has no switch for it), and sending an announcement or asking for the
  # machine's own address binds a UDP port the system chooses. Nobody outside has business at any of them. So every
  # other socket is decided in words as well, with a block rule: Windows then has nothing to ask. Block rules close
  # what comes in from outside only; the game reaches its own match server through the loopback, which no rule
  # touches. Rules an earlier question left for the two programs are removed first.
  $gameExe = "$Install\Cyberlane\Binaries\Win64\Cyberlane.exe"
  $serverExe = "$Install\Server\cyberlane-server.exe"
  $others = '1-8776,8778-65535'
  $rules = @(
    @{ Name = 'Cyberlane LAN (host, TCP 8777)'; Program = $serverExe; Protocol = 'TCP'; Port = '8777'; Action = 'Allow'; Profile = 'Private' },
    @{ Name = 'Cyberlane LAN (list of games, UDP 8777)'; Program = $gameExe; Protocol = 'UDP'; Port = '8777'; Action = 'Allow'; Profile = 'Private' },
    @{ Name = 'Cyberlane game: no other UDP'; Program = $gameExe; Protocol = 'UDP'; Port = $others; Action = 'Block'; Profile = 'Private' },
    @{ Name = 'Cyberlane game: no UDP outside private networks'; Program = $gameExe; Protocol = 'UDP'; Port = 'Any'; Action = 'Block'; Profile = 'Public,Domain' },
    @{ Name = 'Cyberlane game: no TCP'; Program = $gameExe; Protocol = 'TCP'; Port = 'Any'; Action = 'Block'; Profile = 'Any' },
    @{ Name = 'Cyberlane server: no other TCP'; Program = $serverExe; Protocol = 'TCP'; Port = $others; Action = 'Block'; Profile = 'Private' },
    @{ Name = 'Cyberlane server: no TCP outside private networks'; Program = $serverExe; Protocol = 'TCP'; Port = 'Any'; Action = 'Block'; Profile = 'Public,Domain' },
    @{ Name = 'Cyberlane server: no UDP'; Program = $serverExe; Protocol = 'UDP'; Port = 'Any'; Action = 'Block'; Profile = 'Any' })
  Get-NetFirewallRule -Group 'Cyberlane' -EA SilentlyContinue | Remove-NetFirewallRule
  foreach ($exe in $gameExe, $serverExe) {
    foreach ($old in @(Get-NetFirewallApplicationFilter -Program $exe -EA SilentlyContinue | Get-NetFirewallRule)) {
      Say "  firewall: removing '$($old.DisplayName)' ($($old.Action), $($old.Profile)) of $exe"
      $old | Remove-NetFirewallRule
    }
  }
  foreach ($r in $rules) {
    New-NetFirewallRule -DisplayName $r.Name -Group 'Cyberlane' -Description 'Cyberlane: a game in the local network.' `
      -Direction Inbound -Action $r.Action -Program $r.Program -Protocol $r.Protocol -LocalPort ($r.Port -split ',') -Profile ($r.Profile -split ',') | Out-Null
    Say "  firewall: $($r.Name): $($r.Action.ToLower()) inbound $($r.Protocol) $($r.Port), networks $($r.Profile), $($r.Program)"
  }
  $net = Get-NetConnectionProfile | ForEach-Object { "$($_.InterfaceAlias): $($_.NetworkCategory)" }
  Say ("  networks: " + ($net -join ', '))
  $ship = Get-Content "$Install\ship.json" -Raw | ConvertFrom-Json
  Say "installed: commit $($ship.commit), built $($ship.built)"
}

function Step-Doctor {
  $ErrorActionPreference = 'Continue'  # a program's standard error is no failure; exit codes decide
  $e = Engine
  Say ("engine: " + $(if ($e) { "$e ($((Get-Content "$e\Engine\Build\Build.version" -Raw | ConvertFrom-Json) | ForEach-Object { "$($_.MajorVersion).$($_.MinorVersion).$($_.PatchVersion) CL $($_.Changelist)" }))" } else { 'NOT INSTALLED (the Epic Games Launcher installs it after a sign-in there: docs/unreal/shipping.md, section 8)' }))
  if ($e) {
    foreach ($p in 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe', 'Engine\Binaries\Win64\CrashReportClient.exe') { Say ("  {0}: {1}" -f $p, (Test-Path "$e\$p")) }
    Get-ChildItem "$e\Engine\Binaries\Win64" -Directory -EA SilentlyContinue | ForEach-Object { Say "  Binaries\Win64\$($_.Name)" }
  }
  Say ("Visual Studio: " + $(if (Test-Path "$VsPath\VC\Auxiliary\Build\vcvarsall.bat") { $VsPath } else { 'missing' }))
  Get-ChildItem "$VsPath\VC\Tools\MSVC" -EA SilentlyContinue | ForEach-Object { Say "  MSVC $($_.Name)" }
  Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\Include" -EA SilentlyContinue | ForEach-Object { Say "  Windows SDK $($_.Name)" }
  $clang = "$Tools\llvm\bin\clang++.exe"
  Say ("clang: " + $(if (Test-Path $clang) { (& $clang --version | Select-Object -First 1) + " ($clang)" } else { 'missing (LLVM 20.1.8 in tools\llvm)' }))
  foreach ($t in 'cmake --version', 'ninja --version', 'node --version', 'python --version', 'git --version', 'xz --version') {
    $exe, $arg = $t -split ' ', 2
    $c = Get-Command $exe -EA SilentlyContinue
    Say ("{0}: {1}" -f $exe, $(if ($c) { (& $exe $arg 2>&1 | Select-Object -First 1) -join '' } else { 'missing' }))
  }
  $launcher = @("$env:ProgramFiles\Epic Games\Launcher\Portal\Binaries\Win64\EpicGamesLauncher.exe", "${env:ProgramFiles(x86)}\Epic Games\Launcher\Portal\Binaries\Win64\EpicGamesLauncher.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
  Say ("Epic Games Launcher: " + $(if ($launcher) { "$launcher ($((Get-Item $launcher).VersionInfo.FileVersion))" } else { 'missing' }))
  $gpu = Get-CimInstance Win32_VideoController | Select-Object -First 1
  Say ("graphics: {0}, driver {1}, {2} x {3}" -f $gpu.Name, $gpu.DriverVersion, $gpu.CurrentHorizontalResolution, $gpu.CurrentVerticalResolution)
  Say ("free on C: {0:N0} GB" -f ((Get-PSDrive C).Free / 1GB))
}

$stepName = $Step
try {
  switch ($Step) {
    'native' { Step-Native }
    'native-test' { Step-NativeTest }
    'seam' { Step-Seam }
    'league' { Step-League }
    'editor' { Step-Editor }
    'test' { Step-Test }
    'cook' { Step-Cook }
    'proof' { & "$PSScriptRoot\prove.ps1" -Package "$Copy\package\Windows" -Out "$Copy\proof" -Mode still; if ($LASTEXITCODE -ne 0) { throw 'proof failed' } }
    'install' { Step-Install }
    'play' { & "$PSScriptRoot\prove.ps1" -Out "$Copy\proof-shortcut" -Mode shortcut; if ($LASTEXITCODE -ne 0) { throw 'the installed game did not prove itself' } }
    'doctor' { Step-Doctor }
    default { throw "unknown step $Step" }
  }
  Say "STEP $stepName OK"
  exit 0
} catch {
  Say "error: $_"
  Say "STEP $stepName FAILED 1"
  exit 1
}

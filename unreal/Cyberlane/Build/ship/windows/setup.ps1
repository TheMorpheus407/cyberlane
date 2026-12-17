# Sets up the Windows build machine (Windows 11 on x64, reached with ssh as CYBERLANE_WIN_HOST) for Cyberlane:
# the compilers and the tools the scripts use. Run it again at any time: what is there is left as it is. Driven from
# the workstation by `package_windows.sh setup`; its output goes to C:\cyberlane\logs\setup.log.
# docs/unreal/shipping.md, section 8, says what each part is for.
#
# What it cannot do: sign in to Epic. The engine (Unreal Engine 5.8 from the Epic Games Launcher) is installed by
# hand once through the launcher; `package_windows.sh doctor` says whether it is.
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$Root = 'C:\cyberlane'
$Tools = "$Root\tools"
$Dl = "$Root\downloads"
foreach ($d in $Root, $Tools, $Dl, "$Root\logs") { New-Item -ItemType Directory -Force -Path $d | Out-Null }
function Say($m) { [Console]::Out.WriteLine(("{0:HH:mm:ss} {1}" -f (Get-Date), $m)) }
function Fetch($url, $file) {
  $out = Join-Path $Dl $file
  if (-not (Test-Path $out) -or (Get-Item $out).Length -eq 0) {
    Say "download $url"
    # Windows' own curl: PowerShell 5's Invoke-WebRequest holds the whole download in memory and stalled for minutes.
    & curl.exe -sSfL --retry 3 -o "$out.part" $url
    if ($LASTEXITCODE -ne 0) { throw "download failed ($LASTEXITCODE): $url" }
    Move-Item -Force "$out.part" $out
  }
  return $out
}
function GitHubAsset($repo, $pattern) {
  $rel = Invoke-RestMethod -UseBasicParsing -Headers @{ 'User-Agent' = 'cyberlane-setup' } "https://api.github.com/repos/$repo/releases/latest"
  $a = $rel.assets | Where-Object { $_.name -match $pattern } | Select-Object -First 1
  if (-not $a) { throw "no asset matching $pattern in $repo $($rel.tag_name)" }
  return $a
}
function Unzip($zip, $dest) {
  $tmp = "$dest.unpack"
  if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
  New-Item -ItemType Directory -Force $tmp | Out-Null
  # Windows' own tar reads zip archives, in seconds where Expand-Archive takes minutes.
  & tar.exe -xf $zip -C $tmp
  if ($LASTEXITCODE -ne 0) { throw "cannot unpack $zip" }
  $inner = Get-ChildItem $tmp
  if ($inner.Count -eq 1 -and $inner[0].PSIsContainer) { $src = $inner[0].FullName } else { $src = $tmp }
  if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
  Move-Item $src $dest
  if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
}

# ---- the machine ------------------------------------------------------------------------------------------------
# Unreal's paths are long (Intermediate below a project copy); Windows refuses paths over 260 characters without this.
Set-ItemProperty -Path 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem' -Name LongPathsEnabled -Value 1 -Type DWord
# Builds and cooks write hundreds of thousands of files; the virus scanner would read every one. Only the build root
# and the engine are excluded.
try {
  foreach ($p in $Root, 'C:\Program Files\Epic Games') { Add-MpPreference -ExclusionPath $p }
  Say ("scanner exclusions: " + ((Get-MpPreference).ExclusionPath -join ', '))
} catch { Say "scanner exclusions not set: $_" }
# A build runs for an hour; the machine must not go to sleep under it.
powercfg /change standby-timeout-ac 0
powercfg /change hibernate-timeout-ac 0

# ---- Visual Studio 2022 Build Tools -----------------------------------------------------------------------------
# Unreal 5.8 (Engine/Config/Windows/Windows_SDK.json) prefers MSVC 14.44 (VS 2022 17.14) or 14.50 (VS 2026) and
# Windows SDK 10.0.22621. The Build Tools need no Microsoft sign-in.
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
# An instance of its own below C:\cyberlane: a Build Tools instance the machine already has (below
# Program Files (x86)) is left exactly as it is.
$VsPath = "$Root\vs2022"
$components = @(
  'Microsoft.VisualStudio.Workload.VCTools',
  'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
  'Microsoft.VisualStudio.Component.VC.ATL',
  'Microsoft.VisualStudio.Component.Windows11SDK.22621',
  'Microsoft.Net.Component.4.6.2.TargetingPack',
  # The .NET Framework SDK: UnrealBuildTool refuses the editor target without it (the engine's SwarmInterface module).
  'Microsoft.Net.Component.4.8.SDK',
  # Clang: native/ is built with it on Windows (build.ps1 says why); LLVM 20.1.8 below replaces it when present.
  'Microsoft.VisualStudio.Component.VC.Llvm.Clang',
  'Microsoft.VisualStudio.Component.VC.Llvm.ClangToolset'
)
$missing = -not (Test-Path "$VsPath\VC\Auxiliary\Build\vcvarsall.bat")
$netfx = Test-Path 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Microsoft SDKs\NETFXSDK'
if (-not $missing -and (-not $netfx -or -not (Test-Path "$VsPath\VC\Tools\Llvm\x64\bin\clang++.exe"))) {
  # An instance from before a component was on the list: the components are added to it.
  $boot = Fetch 'https://aka.ms/vs/17/release/vs_buildtools.exe' 'vs_buildtools.exe'
  $vsArgs = @('modify', '--installPath', $VsPath, '--quiet', '--wait', '--norestart', '--nocache')
  foreach ($c in $components) { $vsArgs += @('--add', $c) }
  $p = Start-Process -FilePath $boot -ArgumentList $vsArgs -Wait -PassThru
  Say "Visual Studio Build Tools 2022: components added, exit $($p.ExitCode)"
}
if ($missing) {
  $boot = Fetch 'https://aka.ms/vs/17/release/vs_buildtools.exe' 'vs_buildtools.exe'
  $vsArgs = @('--quiet', '--wait', '--norestart', '--nocache', '--installPath', $VsPath)
  foreach ($c in $components) { $vsArgs += @('--add', $c) }
  Say "Visual Studio Build Tools 2022: installing into $VsPath ($($components.Count) components)"
  $p = Start-Process -FilePath $boot -ArgumentList $vsArgs -Wait -PassThru
  Say "Visual Studio Build Tools 2022: exit $($p.ExitCode)"
  if ($p.ExitCode -ne 0 -and $p.ExitCode -ne 3010) { throw "Build Tools failed with $($p.ExitCode)" }
}
Say "Visual Studio: $VsPath"
Get-ChildItem "$VsPath\VC\Tools\MSVC" | ForEach-Object { Say "  MSVC $($_.Name)" }
Get-ChildItem "$VsPath\VC\Tools\MSVC\*\bin\Host*\*\cl.exe" | ForEach-Object { Say ("  {0} {1}" -f $_.FullName.Substring($VsPath.Length), $_.VersionInfo.FileVersion) }

# ---- the Visual C++ runtime ------------------------------------------------------------------------------------
foreach ($arch in @('x64')) {
  $key = "HKLM:\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\$arch"
  if (-not (Test-Path $key) -or -not (Get-ItemProperty $key).Installed) {
    $exe = Fetch "https://aka.ms/vs/17/release/vc_redist.$arch.exe" "vc_redist.$arch.exe"
    $p = Start-Process -FilePath $exe -ArgumentList '/install', '/quiet', '/norestart' -Wait -PassThru
    Say "VC++ runtime $arch`: exit $($p.ExitCode)"
  } else { Say "VC++ runtime $arch`: $((Get-ItemProperty $key).Version)" }
}

# ---- portable tools below C:\cyberlane\tools (nothing in the registry; delete the directory to remove them) ------
if (-not (Test-Path "$Tools\cmake\bin\cmake.exe")) {
  $a = GitHubAsset 'Kitware/CMake' 'windows-x86_64\.zip$'
  Unzip (Fetch $a.browser_download_url $a.name) "$Tools\cmake"
}
if (-not (Test-Path "$Tools\ninja\ninja.exe")) {
  $a = GitHubAsset 'ninja-build/ninja' '^ninja-win\.zip$'
  $zip = Fetch $a.browser_download_url $a.name
  New-Item -ItemType Directory -Force "$Tools\ninja" | Out-Null
  & tar.exe -xf $zip -C "$Tools\ninja"
}
if (-not (Test-Path "$Tools\node\node.exe")) {
  # Node 22 like the repository asks (package.json: >= 22.18), for the league's TypeScript tools and the scene dump.
  $idx = Invoke-RestMethod -UseBasicParsing 'https://nodejs.org/dist/index.json'
  $v = ($idx | Where-Object { $_.version -like 'v22.*' -and $_.files -contains 'win-x64-zip' } | Select-Object -First 1).version
  Unzip (Fetch "https://nodejs.org/dist/$v/node-$v-win-x64.zip" "node-$v-win-x64.zip") "$Tools\node"
}
if (-not (Test-Path "$Tools\python\python.exe")) {
  # The python.org build as NuGet publishes it (a plain directory, no installer).
  $vs = (Invoke-RestMethod -UseBasicParsing 'https://api.nuget.org/v3-flatcontainer/python/index.json').versions |
    Where-Object { $_ -match '^3\.13\.\d+$' } | Sort-Object { [version]$_ }
  $v = $vs[-1]
  $pkg = Fetch "https://api.nuget.org/v3-flatcontainer/python/$v/python.$v.nupkg" "python.$v.zip"
  $tmp = "$Tools\python.unpack"
  if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
  New-Item -ItemType Directory -Force $tmp | Out-Null
  & tar.exe -xf $pkg -C $tmp
  Move-Item "$tmp\tools" "$Tools\python"
  Remove-Item -Recurse -Force $tmp
  cmd.exe /c "`"$Tools\python\python.exe`" -m ensurepip --upgrade >nul 2>&1"
}
if (-not (Test-Path "$Tools\git\cmd\git.exe")) {
  $a = GitHubAsset 'git-for-windows/git' '^PortableGit-.*-64-bit\.7z\.exe$'
  $exe = Fetch $a.browser_download_url $a.name
  $p = Start-Process -FilePath $exe -ArgumentList "-o`"$Tools\git`"", '-y' -Wait -PassThru
  Say "PortableGit: exit $($p.ExitCode)"
}
if (-not (Test-Path "$Tools\llvm\bin\clang++.exe")) {
  # LLVM 20.1.8 (Unreal 5.8's preferred Clang on Windows): native/ is built with it (build.ps1 says why). Its
  # installer is silent with /S and takes the directory with /D.
  $llvm = Fetch 'https://github.com/llvm/llvm-project/releases/download/llvmorg-20.1.8/LLVM-20.1.8-win64.exe' 'LLVM-20.1.8-win64.exe'
  $p = Start-Process -FilePath $llvm -ArgumentList '/S', "/D=$Tools\llvm" -Wait -PassThru
  Say "LLVM 20.1.8: exit $($p.ExitCode)"
}
# The packages the build's Python scripts use outside the editor (glb_for_unreal.py, still_check.py).
# Through cmd.exe: PowerShell 5 turns a program's warnings on standard error into a terminating error here.
cmd.exe /c "`"$Tools\python\python.exe`" -m pip install --quiet --disable-pip-version-check --no-warn-script-location pillow numpy 2>&1"
Say "pip: exit $LASTEXITCODE"
foreach ($t in 'llvm\bin\clang++.exe --version', 'cmake\bin\cmake.exe --version', 'ninja\ninja.exe --version', 'node\node.exe --version', 'python\python.exe --version', 'git\cmd\git.exe --version') {
  $exe, $arg = $t -split ' ', 2
  Say ("{0}: {1}" -f $exe, ((cmd.exe /c "`"$Tools\$exe`" $arg 2>&1" | Select-Object -First 1) -join ''))
}

# ---- the engine -------------------------------------------------------------------------------------------------
# Only the Epic Games Launcher installs Epic's binary engine, after a sign-in with an Epic account: done by hand,
# once (docs/unreal/shipping.md, section 8). `package_windows.sh doctor` names the engine it finds.
Get-ChildItem "$env:ProgramFiles\Epic Games", "${env:ProgramFiles(x86)}\Epic Games" -EA SilentlyContinue | ForEach-Object { Say "  $($_.FullName)" }

Say 'setup done'

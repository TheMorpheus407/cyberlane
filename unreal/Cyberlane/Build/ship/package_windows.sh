#!/usr/bin/env bash
# Builds the game for Windows from one commit of the tree, on the Windows build machine ("the PC": Windows 11 on
# x64, reached with ssh as CYBERLANE_WIN_HOST), installs it there and fetches the package. Run from any worktree;
# nothing heavy runs on this workstation. The way of package.sh, with the Windows steps on the PC (build.ps1 beside
# this script):
#
#   package_windows.sh [--commit <rev>] [--with <branch>]... [step...]
#
# Steps, in order (no step named: tree dump content stage send native seam editor test cook proof fetch install):
#   setup    install the compilers and tools on the PC (windows/setup.ps1; once, and again at any time)
#   doctor   say what the PC has: the engine, the compilers, the tools, the screen
#   tree     the commit in a checkout of its own ($SHIP_HOME/tree, as package.sh does it)
#   dump     the whole map as the TypeScript layout code places it (package.sh's step)
#   content  the project's imported assets (Content/), made by the asset scripts on the build machine as for Linux:
#            taken from the Linux copy when its asset inputs and dump settings match, else imported in a copy
#            of their own there (package.sh assets with CYBERLANE_SHIP_COPY=windows); then sent to the PC,
#            changed files only
#   stage    the scene files (package.sh's step)
#   send     the tree's sources, native/, content/ and the scenes to the PC's copy C:\cyberlane\copies\<name>
#   native   native/ with Clang for the MSVC ABI (MSVC runs out of memory on it: shipping.md section 8): the
#            libraries the game links, the match server, the league; then every native test and the oracle's
#            recorded matches
#   seam     the game's native path compiled as Unreal compiles it (MSVC), linked with those libraries, playing a
#            quick match against the PC's C++ server and against one on the build machine over the network
#   league   (only when named) league matches per hour on the PC, the C++ and the TypeScript league
#   editor   the editor target (Win64)
#   test     the project's automation tests, headless
#   cook     the game target, cook, stage, pack, archive (BuildCookRun -platform=Win64) into <copy>\package\Windows
#   proof    start the archive once without a window at the screen's own size: it must write a still and end
#   fetch    bring the archive here: $SHIP_HOME/package/Windows (unchanged files stay; a zip of it beside it)
#   install  put the package where a player starts it: C:\Games\Cyberlane (replaced; refused while the game runs),
#            the Start menu entry and the desktop shortcut "Cyberlane" of the signed-in user, and the firewall rule a
#            host in the local network needs (TCP and UDP 8777, private networks only)
#   play     (only when named) the installed game on the PC's own screen, started by its shortcut: full screen, a
#            match against bots with stills (windows/prove.ps1 -Mode play)
#
# Environment: CYBERLANE_WIN_HOST (required), CYBERLANE_WIN_COPY (name of the PC's copy, default ship),
# CYBERLANE_SHIP_HOME (default ~/.cache/cyberlane-ship-windows), CYBERLANE_SHIP_WITH (branches merged into the
# checkout, default none) and CYBERLANE_DEFAULT_SCENE (default live: the whole map), both as the Linux deliveries
# run today.
# Times and exit codes of every step go to $SHIP_HOME/logs/<run>/times.tsv, the PC's logs to logs/<run>/win/.
# The whole script is one function, read completely before it runs.
# shellcheck disable=SC2329 # timed dispatches step functions by name.
main() {
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
export CYBERLANE_SHIP_HOME=${CYBERLANE_SHIP_HOME:-$HOME/.cache/cyberlane-ship-windows}
export CYBERLANE_SHIP_COPY=${CYBERLANE_SHIP_COPY:-windows}
export CYBERLANE_SHIP_WITH=${CYBERLANE_SHIP_WITH-}
export CYBERLANE_DEFAULT_SCENE=${CYBERLANE_DEFAULT_SCENE:-live}
# shellcheck disable=SC1091 # Resolved relative to this script at run time.
. "$HERE/env.sh"
CALLER_REPO=$(cd "$HERE/../../../.." && pwd)
WIN=${CYBERLANE_WIN_HOST:?name the Windows machine in CYBERLANE_WIN_HOST (Build/machines.env.example)}
WCOPY_NAME=${CYBERLANE_WIN_COPY:-ship}
WCOPY="C:\\cyberlane\\copies\\$WCOPY_NAME"
WCOPY_FWD="C:/cyberlane/copies/$WCOPY_NAME"
LINUX_SHIP_HOME=$HOME/.cache/cyberlane-ship

COMMIT=""
STEPS=()
PASS=()
read -r -a WITH_DEFAULT <<<"$SHIP_WITH"
for b in "${WITH_DEFAULT[@]}"; do PASS+=(--with "$b"); done
while [ $# -gt 0 ]; do
  case "$1" in
    --commit) COMMIT=$2; shift 2;;
    --with) PASS+=(--with "$2"); shift 2;;
    setup|doctor|tree|dump|content|stage|send|native|seam|league|editor|test|cook|proof|fetch|install|play) STEPS+=("$1"); shift;;
    *) sed -n 2,39p "$0"; exit 2;;
  esac
done
[ ${#STEPS[@]} -gt 0 ] || STEPS=(tree dump content stage send native seam editor test cook proof fetch install)
# The commit as a hash of the calling worktree: a name like HEAD would mean the delivery checkout's own HEAD there.
COMMIT=$(git -C "$CALLER_REPO" rev-parse --verify "${COMMIT:-HEAD}^{commit}")
TREE="$SHIP_HOME/tree"
RUN=${SHIP_RUN:-$(date +%Y%m%d-%H%M%S)}
LOGS="$SHIP_HOME/logs/$RUN"
mkdir -p "$LOGS/win"
TIMES="$LOGS/times.tsv"

exec 8>"$SHIP_HOME/package-windows.lock"
flock -n 8 || ship_die "another Windows package build holds $SHIP_HOME/package-windows.lock"
# Stopped from outside, the script takes its own children along (a step's subshell would keep the lock and go on
# polling the PC). A step already started on the PC runs on; its pid is in C:\cyberlane\logs\<copy>\step-<step>.pid.
kill_tree() { local c; for c in $(pgrep -P "$1" 2>/dev/null); do kill_tree "$c"; done; kill "$1" 2>/dev/null; }
trap 'for c in $(pgrep -P $$ 2>/dev/null); do kill_tree "$c"; done; exit 143' TERM INT

# ---- the PC ---------------------------------------------------------------------------------------------------
# PowerShell on the PC, the script given as text (encoded, so that no quoting of cmd.exe or ssh is involved).
wps() {
  local enc
  enc=$(printf '%s' "\$ProgressPreference='SilentlyContinue'; $1" | iconv -f UTF-8 -t UTF-16LE | base64 -w0)
  ssh -o BatchMode=yes -o ServerAliveInterval=30 "$WIN" "powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand $enc"
}
# A step of build.ps1, started outside the ssh session (a dropped connection does not end a build of an hour) and
# followed through its log until it says it ended.
wstep() {
  local step=$1; shift
  local log="C:\\cyberlane\\logs\\$WCOPY_NAME\\step-$step.log" shown=0 lines rc
  wps "New-Item -ItemType Directory -Force 'C:\\cyberlane\\logs\\$WCOPY_NAME' | Out-Null; Remove-Item -Force -EA SilentlyContinue '$log'
    \$cmd = 'cmd.exe /c powershell -NoProfile -ExecutionPolicy Bypass -File $WCOPY\\build\\build.ps1 -Copy $WCOPY -Step $step $* > $log 2>&1'
    \$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = \$cmd; CurrentDirectory = '$WCOPY' }
    if (\$r.ReturnValue -ne 0) { throw 'could not start the step' }
    Set-Content -Path 'C:\\cyberlane\\logs\\$WCOPY_NAME\\step-$step.pid' -Value \$r.ProcessId" >/dev/null
  local quiet=0
  while :; do
    sleep 10
    lines=$(ssh -o BatchMode=yes "$WIN" "type $log" 2>/dev/null | tr -d '\r') || continue
    printf '%s\n' "$lines" | tail -n +$((shown + 1))
    shown=$(printf '%s\n' "$lines" | wc -l)
    if printf '%s\n' "$lines" | grep -q "^[0-9:]* STEP $step OK"; then rc=0; break; fi
    if printf '%s\n' "$lines" | grep -q "^[0-9:]* STEP $step FAILED"; then rc=1; break; fi
    # Every minute: is the step still there? One that was stopped or died says nothing more.
    quiet=$((quiet + 1))
    if [ $((quiet % 6)) = 0 ] && ! wps "\$i = [int](Get-Content 'C:\\cyberlane\\logs\\$WCOPY_NAME\\step-$step.pid' -Raw).Trim(); if (Get-Process -Id \$i -EA SilentlyContinue) { 'alive' }" | grep -q alive; then
      sleep 5
      ssh -o BatchMode=yes "$WIN" "type $log" 2>/dev/null | tr -d '\r' | grep -q "STEP $step OK" && { rc=0; break; }
      echo "the step $step ended on the PC without saying so"; rc=1; break
    fi
  done
  scp -q "$WIN:C:/cyberlane/logs/$WCOPY_NAME/*.log" "$LOGS/win/" 2>/dev/null || true
  return "$rc"
}
# A directory tree from this workstation into the PC's copy, as one tar stream (Windows' own tar unpacks it).
send_tar() {  # send_tar <source dir> <tar arguments...>
  local src=$1; shift
  tar -C "$src" -cf - "$@" | ssh -o BatchMode=yes "$WIN" "tar -xf - -C $WCOPY_FWD"
}

timed() {  # timed <name> <command...>: runs it, records the duration, keeps its output in the run's log
  local name=$1; shift
  local t0 rc
  t0=$(date +%s)
  ship_log "package_windows: $name"
  set +e
  # In the background and waited for: a signal to the script interrupts `wait` (not a foreground pipeline), so the
  # trap above can stop the step.
  { ( set -e; "$@" ); echo $? >"$LOGS/$name.rc"; } 2>&1 | tee "$LOGS/$name.log" | sed "s/^/  [$name] /" >&2 &
  wait $!
  rc=$(cat "$LOGS/$name.rc" 2>/dev/null || echo 1)
  set -e
  printf '%s\t%s\t%s\n' "$name" "$(( $(date +%s) - t0 ))" "$rc" >>"$TIMES"
  [ "$rc" = 0 ] || ship_die "step $name failed ($rc); log: $LOGS/$name.log"
}

# ---- steps ----------------------------------------------------------------------------------------------------
step_setup() {
  wps "New-Item -ItemType Directory -Force C:\\cyberlane\\scripts, C:\\cyberlane\\logs, C:\\cyberlane\\downloads | Out-Null" >/dev/null
  scp -q "$HERE/windows/setup.ps1" "$WIN:C:/cyberlane/scripts/setup.ps1"
  wps "\$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = 'cmd.exe /c powershell -NoProfile -ExecutionPolicy Bypass -File C:\\cyberlane\\scripts\\setup.ps1 > C:\\cyberlane\\logs\\setup.log 2>&1'; CurrentDirectory = 'C:\\cyberlane' }; 'setup started: ' + \$r.ProcessId"
  local shown=0 lines
  while :; do
    sleep 15
    lines=$(ssh -o BatchMode=yes "$WIN" 'type C:\cyberlane\logs\setup.log' 2>/dev/null | tr -d '\r') || continue
    printf '%s\n' "$lines" | tail -n +$((shown + 1)); shown=$(printf '%s\n' "$lines" | wc -l)
    printf '%s\n' "$lines" | grep -q 'setup done' && return 0
    printf '%s\n' "$lines" | grep -qE 'Exception|FullyQualifiedErrorId' && return 1
  done
}

step_doctor() {
  send_scripts
  wstep doctor
}

package_linux_steps() {  # package.sh's own steps, in the Windows build's home and project copy (its logs: <run>-package)
  SHIP_RUN=$RUN-package "$HERE/package.sh" --commit "$COMMIT" "${PASS[@]}" "$@"
}
step_tree() { package_linux_steps tree; }
step_dump() { package_linux_steps dump; }
step_stage() { package_linux_steps stage; }

step_content() {
  # The uncooked assets are the same for every platform: made once by the asset scripts on the build machine.
  local from="" theirs ours
  ours=$(cat "$SHIP_HOME/built-from" 2>/dev/null || true)
  # Keep the Linux copy stable from the settings check through both transfers. Its import must have used the dump
  # settings of this build's own dump (the scenes are cut from it); an import or dump without a record of them
  # needs a fresh import, even at the same commit.
  theirs=""
  if [ -f "$LINUX_SHIP_HOME/package.lock" ] && exec 9<"$LINUX_SHIP_HOME/package.lock" && flock -sn 9 \
     && [ -f "$LINUX_SHIP_HOME/content-settings" ] && [ -f "$SHIP_HOME/dump/settings" ] \
     && cmp -s "$LINUX_SHIP_HOME/content-settings" "$SHIP_HOME/dump/settings"; then
    theirs=$(cat "$LINUX_SHIP_HOME/built-from" 2>/dev/null || true)
  fi
  # The same tree, or two commits between which nothing changed that the asset scripts read (the images, the game's
  # content, the layout code, the scripts themselves, and of this directory env.sh and package.sh, which name the
  # dumped maps and models and the asset steps, and the bridges; not the other delivery scripts or the checks).
  # content/locales is not read by them either: the texts travel with content/ below (step send).
  # A file of this directory that is in neither list counts as read: a new one costs an import, never stale assets.
  local not_read=(package_windows.sh ship.sh prove.sh connect.sh still_check.py licenses.py ue-clang.cmake LIESMICH.txt launcher windows)
  not_read=("${not_read[@]/#/:!unreal/Cyberlane/Build/ship/}")
  if [ -n "$theirs" ] && [ "$theirs" != "$ours" ] && git -C "$CALLER_REPO" rev-parse -q --verify "$theirs^{commit}" >/dev/null 2>&1 \
     && git -C "$CALLER_REPO" rev-parse -q --verify "$ours^{commit}" >/dev/null 2>&1 \
     && git -C "$CALLER_REPO" diff --quiet "$theirs" "$ours" -- art content packages unreal/Cyberlane/Build unreal/Cyberlane/Content "${not_read[@]}" ':!unreal/Cyberlane/Build/checks' ':!content/locales'; then
    echo "content: nothing the asset scripts read differs between the Linux delivery (${theirs:0:8}) and this tree (${ours:0:8})"
    theirs=$ours
  fi
  if [ -n "$ours" ] && [ "$theirs" = "$ours" ] \
     && on_host "test -d $BUILD_ROOT/copies/ship/Cyberlane/Content/World"; then
    from="$BUILD_ROOT/copies/ship"
    echo "content: from the Linux delivery's copy on $BUILD_HOST"
  else
    exec 9<&-
    echo "content: the asset scripts in the copy $REMOTE_REL on $BUILD_HOST"
    package_linux_steps assets
    from=$REMOTE_REL
  fi
  # Changed files only: the PC's list of what it has (size and time), against the build machine's.
  python3 "$HERE/windows/wsync.py" --src-host "$BUILD_HOST" --src "$from/Cyberlane/Content" \
    --dst-host "$WIN" --dst "$WCOPY_FWD/unreal/Cyberlane/Content"
  # What remote.sh's sync puts beside the sources there (the effects' shader files, the registries) comes along too.
  python3 "$HERE/windows/wsync.py" --src-host "$BUILD_HOST" --src "$from/Cyberlane/Shaders" \
    --dst-host "$WIN" --dst "$WCOPY_FWD/unreal/Cyberlane/Shaders"
}

send_scripts() {
  wps "New-Item -ItemType Directory -Force '$WCOPY\\build' | Out-Null" >/dev/null
  scp -q "$HERE/windows/build.ps1" "$HERE/windows/prove.ps1" "$HERE/windows/session.ps1" "$HERE/windows/seam_check.cpp" "$HERE/windows/LIESMICH.txt" "$HERE/licenses.py" "$WIN:$WCOPY_FWD/build/"
}

step_send() {
  [ -d "$TREE/native" ] || ship_die "no tree at $TREE (step tree first)"
  python3 "$HERE/licenses.py" files "$TREE" > "$LOGS/licenses.list"
  python3 "$TREE/unreal/Cyberlane/Build/make_registries.py" >/dev/null
  (cd "$TREE/unreal/Cyberlane/Build" && python3 write_figure_data.py >/dev/null)
  # The sources are replaced as a whole (a file deleted in the tree must go there too); native\out (the build),
  # Content (sent by the step content), Binaries, Intermediate and Saved stay.
  wps "\$c = '$WCOPY'; New-Item -ItemType Directory -Force \$c, \"\$c\\unreal\\Cyberlane\" | Out-Null
    foreach (\$d in 'native', 'content', 'packages', 'docs', 'port', 'scenes') {
      if (Test-Path \"\$c\\\$d\") { Get-ChildItem \"\$c\\\$d\" -Force | Where-Object { -not (\$d -eq 'native' -and \$_.Name -eq 'out') } | Remove-Item -Recurse -Force }
    }
    foreach (\$d in 'Source', 'Config', 'Build') { if (Test-Path \"\$c\\unreal\\Cyberlane\\\$d\") { Remove-Item -Recurse -Force \"\$c\\unreal\\Cyberlane\\\$d\" } }" >/dev/null
  # native/ and content/, and what the native tests read of the repository (base::repoPath): the TypeScript
  # sources and tests, the documents, the oracle's recordings and the image tables.
  (cd "$TREE" && { git ls-files native content port/oracle; git ls-files 'packages/*/src/*' 'packages/*/test/*' 'packages/*/package.json'; git ls-files 'docs/*.md'; git ls-files 'art/*.json'; } \
    | grep -v '^native/out/' | tar -cf - -T - ) | ssh -o BatchMode=yes "$WIN" "tar -xf - -C $WCOPY_FWD"
  # The league's TypeScript tools (step league): the commit's node modules (pure JavaScript), the workspace's own
  # packages as directory junctions in place of the links npm made.
  if [ -d "$TREE/node_modules" ]; then
    tar -C "$TREE" -chf - --exclude='node_modules/@cyberlane' node_modules package.json | ssh -o BatchMode=yes "$WIN" "tar -xf - -C $WCOPY_FWD"
    wps "\$c = '$WCOPY'; New-Item -ItemType Directory -Force \"\$c\\node_modules\\@cyberlane\" | Out-Null
      foreach (\$p in Get-ChildItem \"\$c\\packages\" -Directory) { \$l = \"\$c\\node_modules\\@cyberlane\\\$(\$p.Name)\"; if (-not (Test-Path \$l)) { cmd.exe /c \"mklink /J \`\"\$l\`\" \`\"\$(\$p.FullName)\`\"\" | Out-Null } }" >/dev/null
  fi
  # The delivered models some client tests measure (art/world/gen, art/models: some GB the first time, then changes).
  local a
  for a in art/world/gen art/models; do python3 "$HERE/windows/wsync.py" --src "$TREE/$a" --dst-host "$WIN" --dst "$WCOPY_FWD/$a"; done
  # The Unreal project as remote.sh syncs it: sources with their generated registries, configuration, build scripts,
  # the project file; Content/Data (figures, fonts, the game's content) from the tree.
  send_tar "$TREE" --exclude 'unreal/Cyberlane/Content/World' \
    unreal/Cyberlane/Source unreal/Cyberlane/Config unreal/Cyberlane/Build unreal/Cyberlane/Cyberlane.uproject
  local data=$SHIP_HOME/win-data; rm -rf "$data"; mkdir -p "$data/Data/art/ui/fonts"
  cp -a "$TREE/unreal/Cyberlane/Content/Data/." "$data/Data/" 2>/dev/null || true
  rsync -a --delete --exclude README.md "$TREE/art/ui/fonts/" "$data/Data/art/ui/fonts/"
  rsync -a --delete "$TREE/content/" "$data/Data/content/"
  send_tar "$data" --transform 's,^Data,unreal/Cyberlane/Content/Data,' Data
  send_tar "$TREE" -T "$LOGS/licenses.list"
  if [ -d "$SHIP_HOME/scenes" ]; then send_tar "$SHIP_HOME" scenes; fi
  send_scripts
  wps "Set-Content -Path '$WCOPY\\commit.txt' -Value '$COMMIT'" >/dev/null
  echo "sent $(git -C "$TREE" log -1 --format='%h %s' | cut -c1-100) to $WIN:$WCOPY"
}

step_native() {
  send_scripts
  wstep native
  wstep native-test
}
# The game's native path compiled as Unreal compiles it, against the PC's C++ server and one on the build
# machine over the network (windows/seam_check.cpp). The build machine's server is the Linux delivery's
# (copies/ship/native-ue/bin), started for this check bound to 127.0.0.1 and stopped again by its process id. A
# firewall there may let nothing but ssh in, so the PC reaches it through two ssh tunnels of this workstation
# (PC 127.0.0.1:<port> -> this workstation -> the build machine 127.0.0.1:<port>): the match's traffic crosses
# the network twice. A direct connection needs a rule there (ufw: allow from the local network to any port <port>).
step_seam() {
  local port=${CYBERLANE_WIN_SEAM_PORT:-18799} pid="" fwd="" rev="" remote=""
  local bin="$BUILD_ROOT/copies/ship/native-ue/bin/cyberlane-server" there="$ROOT_THERE/copies"
  if [ "$BUILD_HOST" != local ] && on_host "test -x $bin"; then
    pid=$(on_host_script "mkdir -p $there/windows-seam && cd $there/windows-seam
CL_CONTENT=$there/ship/ship/content setsid nohup $there/ship/native-ue/bin/cyberlane-server --port $port --host 127.0.0.1 --log-dir matches > server.log 2>&1 < /dev/null &
echo \$!")
    ssh -o BatchMode=yes -o ExitOnForwardFailure=yes -N -L "127.0.0.1:$((port + 1)):127.0.0.1:$port" "$BUILD_HOST" & fwd=$!
    ssh -o BatchMode=yes -o ExitOnForwardFailure=yes -N -R "127.0.0.1:$port:127.0.0.1:$((port + 1))" "$WIN" & rev=$!
    sleep 3
    remote="ws://127.0.0.1:$port/ws"
    echo "build machine's C++ server: process $pid there, reached from the PC as $remote"
  else
    echo "no C++ server built on $BUILD_HOST ($bin): the seam is checked against the PC's server only"
  fi
  local rc=0
  wstep seam ${remote:+-Filter $remote} || rc=$?
  [ -n "$rev" ] && kill "$rev" 2>/dev/null
  [ -n "$fwd" ] && kill "$fwd" 2>/dev/null
  if [ -n "$pid" ]; then
    on_host_script "kill $pid 2>/dev/null; sleep 1; kill -0 $pid 2>/dev/null && kill -9 $pid
tail -3 $there/windows-seam/server.log" || true
  fi
  return "$rc"
}
# League matches per hour on the PC: the C++ league (native's cl-league.exe) and the TypeScript one, one process per
# core (windows/build.ps1, step league).
step_league() {
  wstep league -Filter native
  if wps "Test-Path '$WCOPY\\node_modules\\@cyberlane\\sim'" | grep -q True; then wstep league -Filter typescript; else echo "league: no node_modules in the copy, the TypeScript league is not measured"; fi
}
step_editor() { wstep editor; }
step_test() { wstep test; }
step_cook() { wstep cook -Scene "$CYBERLANE_DEFAULT_SCENE"; }
step_proof() { wstep proof; }
step_install() { send_scripts; wstep install; }
step_play() { send_scripts; wstep play; }

step_fetch() {
  local dest="$SHIP_HOME/package"
  mkdir -p "$dest"
  python3 "$HERE/windows/wsync.py" --src-host "$WIN" --src "$WCOPY_FWD/package/Windows" --dst "$dest/Windows"
  python3 "$HERE/licenses.py" check "$TREE" "$dest/Windows"
  du -sh "$dest/Windows" | cut -f1 | sed 's/^/package: /'
  # Python's zip writer: not every machine has a zip program (this workstation has none).
  (cd "$dest" && rm -f Cyberlane-Windows.zip && python3 -c '
import os, sys, zipfile
with zipfile.ZipFile("Cyberlane-Windows.zip", "w", zipfile.ZIP_DEFLATED, compresslevel=1) as z:
    for root, _, names in os.walk("Windows"):
        for n in sorted(names): z.write(os.path.join(root, n))
')
  python3 "$HERE/licenses.py" check-zip "$TREE" "$dest/Cyberlane-Windows.zip"
  stat -c 'zip: %s %n' "$dest/Cyberlane-Windows.zip"
}

for s in "${STEPS[@]}"; do timed "$s" "step_$s"; done
ship_log "package_windows: done ($RUN); seconds per step:"
column -t "$TIMES" >&2
}
main "$@"; exit $?

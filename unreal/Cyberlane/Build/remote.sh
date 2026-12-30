#!/usr/bin/env bash
# Drives the Unreal project on the build machine from a checkout. The build machine is this machine or one reached
# with ssh (Build/machines.sh reads which from the local file machines.env). Nothing opens on a screen: the editor
# and the game run with -RenderOffscreen (Vulkan, no window).
#   remote.sh sync                     generate the registries, copy unreal/Cyberlane and native/ to the project copy
#   remote.sh build                    sync, then build the C++ editor target
#   remote.sh models <dir or files>    repack GLBs for Unreal (WebP -> PNG) into <copy>/models/
#   remote.sh import [--force] [--only=<key>]   import <copy>/models/*.glb as /Game/World/<key>
#   remote.sh figures [--force] [--only=<id>]   repack the rigged models (Operatives, units, Holdfast structures), import them as
#                                    /Game/Figures/<id> and prove every clip against the delivered file (import_figures.py)
#   remote.sh ground [map]             bake the ground's maps (bake_ground_map.py) and build M_Ground from them (make_ground.py)
#   remote.sh decals                   import the delivered decal atlases and build one decal material per cell (make_decals.py)
#   remote.sh life                     the street's life: the delivered grate texture and the materials below /Game/StreetLife (make_street_life.py)
#   remote.sh fog                      the fog of war's veil: the post-process material /Game/FogOfWar/M_FogOfWar (make_fog_of_war.py)
#   remote.sh py <script.py> [args]    run a script of unreal/Cyberlane/Build in the headless editor (make_materials.py)
#   remote.sh shot <scene.json> <out.png> [resx resy warmup] [-- extra game arguments]
#                                    render one still of a scene, print the frame times, fetch the still
#   remote.sh live <scene.json> <replay | remote:stream> <out dir> <s1,s2,...> [resx resy warmup]
#                                    play a recorded match through the seam, one still per match second named
#   remote.sh play <scene.json> <replay | remote:stream | none> <out dir> <script.input> [-- extra game arguments]
#                                    the game from its menu on, driven by a script of inputs; intents logged, stills fetched
#   remote.sh server start [port] | stop   the C++ match server of this tree on the build machine (127.0.0.1) for checks
#   remote.sh fx [--only=<Kit>/<Pool>] [--force]   one material per effect shader file (Source/CyberlaneFx/Shaders/<Kit>/<Pool>.ush)
#   remote.sh ui [--force]             the interface's pictures as textures below /Game/UI and /Game/Icons, and M_ProgramIcon (import_ui.py)
#   remote.sh native [clean]            native/ with the engine's toolchain into <copy>/native-ue/lib: the game links the real client
#   remote.sh assets <models dir>      every asset step in order (models, import, materials, ground, figures, figure materials, effects, street life, interface)
#   remote.sh test [filter]            run the project's automation tests headless (default filter: Cyberlane)
#   remote.sh mcp [start|stop]         offscreen editor with Epic's MCP server on the build machine, 127.0.0.1:8791
#   remote.sh run <command...>         any command on the build machine with UE_ROOT, PROJECT and U set
#
# Project copies: CYBERLANE_COPY=<name> (for example a branch's name) works in <build root>/copies/<name>/ with its
# own project directory, build, logs and models, so that several lines of work do not build into each other.
# Without it, the copy is the main one: <build root>/. A new copy links the main copy's imported world
# (Content/World, Content/Materials), read-only by convention: import your own assets below another content path
# (for example /Game/Figures) and leave `import` and `py make_materials.py` to the main copy. A copy that imports
# everything itself (a delivery's: ship/package.sh) makes those two folders before its first sync.
# The engine is shared by all copies and never changed: CYBERLANE_ENGINE_ROOT (docs/unreal/shipping.md).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
REPO=$(cd "$ROOT/.." && pwd)
# shellcheck disable=SC1091 # beside this script, found at run time
. "$HERE/machines.sh"
COPY=${CYBERLANE_COPY:-}
REL="$BUILD_ROOT${COPY:+/copies/$COPY}"
ENVS="export M=$ROOT_THERE U=$ROOT_THERE${COPY:+/copies/$COPY}; export UE_ROOT=$ENGINE_THERE PROJECT=\$U/Cyberlane/Cyberlane.uproject; export SDL_VIDEODRIVER=offscreen; unset DISPLAY WAYLAND_DISPLAY;"
remote() { on_host_script "$ENVS set -o pipefail; $1"; }
# rsync -a keeps this workstation's file times. A source that arrives older than the objects an earlier build left in
# the copy (a file edited while a build ran, another tree synced into the same copy) was not compiled again, and the
# game mixed old and new code (a SIGSEGV from two layouts of one class; a rule that still had its old number).
# So the sources travel by content (--checksum) without the times (--no-times): a file whose content
# arrives is written now and is newer than every object, an unchanged one is left as it is. Only the sources: the
# editor rewrites the copy's Config/*.ini, and a restored config with a new time makes UnrealBuildTool read every
# rule again; those keep the workstation's times as before.
SYNC_COMPILED="-a --no-times --checksum --delete"
sync() {
  python3 "$HERE/make_registries.py" >/dev/null
  on_host "bash -c 'mkdir -p $REL/Cyberlane/Content $REL/logs $REL/native; [ -f $REL/native-ue.stamp ] || touch $REL/native-ue.stamp'"
  rsync -a --delete --exclude /Plugins/CyberlaneEye --exclude /Shaders --exclude Content --exclude Binaries --exclude Intermediate --exclude Saved --exclude DerivedDataCache \
    --exclude /Source "$ROOT/Cyberlane/" "$AT$REL/Cyberlane/"
  on_host "mkdir -p $REL/Cyberlane/Source"
  # shellcheck disable=SC2086 # the options split into words
  rsync $SYNC_COMPILED "$ROOT/Cyberlane/Source/" "$AT$REL/Cyberlane/Source/"
  # Content is imported on the build machine; Content/Data is the build's own data (figures.json) and travels.
  python3 "$HERE/write_figure_data.py" >/dev/null
  rsync -a --delete --exclude /content --exclude /art --exclude /audio "$ROOT/Cyberlane/Content/Data/" "$AT$REL/Cyberlane/Content/Data/"
  # The interface's fonts, read as files from Content/Data/art/ui/fonts (UiStyle.cpp), with their licence texts.
  on_host "bash -c 'mkdir -p $REL/Cyberlane/Content/Data/art/ui/fonts'"
  rsync -a --delete --exclude README.md "$REPO/art/ui/fonts/" "$AT$REL/Cyberlane/Content/Data/art/ui/fonts/"
  # The effects' shader files, served by the engine as /Project/CyberlaneFx/ (the project's Shaders directory), with
  # the shared flow noise as a PNG for the importer.
  on_host "bash -c 'mkdir -p $REL/Cyberlane/Shaders/CyberlaneFx'"
  rsync -a --delete --exclude T_FxNoiseFlow.png "$ROOT/Cyberlane/Source/CyberlaneFx/Shaders/" "$AT$REL/Cyberlane/Shaders/CyberlaneFx/"
  mkdir -p "$REPO/tmp/unreal"   # a fresh checkout (a delivery's new tree) has no tmp/ yet
  [ -f "$REPO/tmp/unreal/T_FxNoiseFlow.png" ] || python3 -c "import sys; from PIL import Image; Image.open(sys.argv[1]).convert('RGB').save(sys.argv[2])" "$REPO/art/vfx/gen/sudo/fx_noise_flow.webp" "$REPO/tmp/unreal/T_FxNoiseFlow.png"
  rsync -a "$REPO/tmp/unreal/T_FxNoiseFlow.png" "$AT$REL/Cyberlane/Shaders/CyberlaneFx/"
  # The game's content as the client reads it (ClientConfig::contentDir = Content/Data/content).
  rsync -a --delete "$REPO/content/" "$AT$REL/Cyberlane/Content/Data/content/"
  # shellcheck disable=SC2086
  rsync $SYNC_COMPILED --exclude /out --exclude /build "$REPO/native/" "$AT$REL/native/"
  if [ -n "$COPY" ]; then
    remote "for d in World Materials; do [ -e \$U/Cyberlane/Content/\$d ] || ln -s \$M/Cyberlane/Content/\$d \$U/Cyberlane/Content/\$d; done"
  fi
}
# The stills <prefix>-*.png of the copy into a folder here: stills <prefix> <out dir>. By a filter and not by a wildcard
# in the path: rsync has that expanded by the other machine's shell, and there is none when the build machine is this one.
stills() {
  mkdir -p "$2"
  rsync -a --include "/$1-*.png" --exclude '*' "$AT$REL/" "$2/"
}
# -trace=off -notraceserver: the trace thread crashed three editor starts in a row (SIGSEGV in
# Writer_UpdateControl while the trace server was being forked); nothing here uses Unreal Insights. -notracethreading:
# the same crash came back later (the trace's own thread logged while the editor made its console output device);
# without that thread the trace has no thread of its own to race with.
EDITOR_ARGS="-RenderOffscreen -unattended -nosplash -nosound -stdout -trace=off -notraceserver -notracethreading"
# A script of Build in the copy's headless editor: `$EDITOR_STEP <name> <script.py> [args...]` in a remote command.
# shared_machine.sh keeps one editor at a time in a copy, waits for room on the shared card and in memory, writes the
# editor's log to $U/logs/<name>-editor.log and its output to $U/logs/<name>.log, and tries again when the shared
# machine kills the editor; it fails when the script fails (run_step.py) or after six tries. Its knobs set here
# (CYBERLANE_EDITOR_NULLRHI=1: no graphics device, as a delivery's assets run) travel with the command.
EDITOR_STEP="EDITOR_ARGS='$EDITOR_ARGS'"
for v in CYBERLANE_EDITOR_NULLRHI CYBERLANE_EDITOR_TRIES CYBERLANE_EDITOR_CARD_MB CYBERLANE_EDITOR_MEMORY_MB CYBERLANE_EDITOR_TIMEOUT CYBERLANE_ROOM_WAIT CYBERLANE_RETRY_PAUSE; do
  [ -n "${!v:-}" ] && EDITOR_STEP+=" $v=${!v//[^0-9]/}"
done
EDITOR_STEP+=" bash \$U/Cyberlane/Build/shared_machine.sh editor"
# native/ configured with the engine's own clang and libc++ (Build/ship/ue-clang.cmake) in <copy>/native-ue (\$O), for
# the game's libraries (`native`) and the match server (`server`).
NATIVE="export PATH=\$HOME/.local/bin:\$PATH; O=\$U/native-ue"
NATIVE_CONFIGURE="cmake -S \$U/native -B \$O -G Ninja -DCMAKE_TOOLCHAIN_FILE=\$U/ue-clang.cmake -DUE_ROOT=\$UE_ROOT -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY > \$U/logs/native-configure.log 2>&1 || { tail -15 \$U/logs/native-configure.log; exit 1; }"
cmd=${1:-}; shift || true
case "$cmd" in
  sync) sync ;;
  build)
    sync
    # Built again (three times at most) when it ends without an error in a source file: UnrealBuildTool or a compiler
    # killed while the shared machine's memory was full (shared_machine.sh).
    # UnrealBuildTool sets its parallelism from the free memory at its start (one action at 1.2 GB free): a few minutes
    # of waiting for 8 GB pay off when much is compiled.
    remote "for try in 1 2 3; do
        for i in \$(seq 1 20); do [ \$(awk '/^MemAvailable:/ { print int(\$2 / 1024) }' /proc/meminfo) -ge 8000 ] && break; sleep 15; done
        nice -n 5 \$UE_ROOT/Engine/Build/BatchFiles/Linux/Build.sh CyberlaneEditor Linux Development -project=\$PROJECT -waitmutex > \$U/logs/build.log 2>&1
        grep -E 'error|Error|warning: |Result:|Total execution' \$U/logs/build.log | tail -40
        grep -q 'Result: Succeeded' \$U/logs/build.log && exit 0
        [ \$try = 3 ] && exit 1
        grep -q -E '\\.(cpp|h|hpp|inl|cs)(\\([0-9]+\\)|:[0-9]+(:[0-9]+)?): (fatal )?error' \$U/logs/build.log && exit 1
        echo \"build: try \$try ended without a result or an error in a source file; again\"; sleep 30
        bash \$U/Cyberlane/Build/shared_machine.sh room 0 8000
      done" ;;
  models)
    sync
    remote "mkdir -p \$U/models-src \$U/models"
    for f in "$@"; do
      if [ -d "$f" ]; then rsync -aL --include '*.glb' --exclude '*' "$f/" "$AT$REL/models-src/"; else rsync -aL "$f" "$AT$REL/models-src/"; fi
    done
    remote "cd \$U/models-src && ls *.glb | nice xargs -P 12 -I{} sh -c '[ \$U/models/{} -nt {} ] || $BUILD_PYTHON \$U/Cyberlane/Build/glb_for_unreal.py {} \$U/models/{}' && ls \$U/models | wc -l" ;;
  import)
    sync
    remote "$EDITOR_STEP import import_world.py \$U/models $*; rc=\$?; grep -a -h -E 'CYBERLANE_|LogPython: Error|Traceback' \$U/logs/import-editor.log | cut -c30-\${COLS:-230} | tail -\${LINES_OUT:-12}; exit \$rc" ;;
  figures)
    sync
    remote "mkdir -p \$U/figures-src \$U/figures"
    ops=(); for d in "$REPO"/art/models/operatives/*/; do f="$d$(basename "$d").glb"; [ -f "$f" ] && ops+=("$f"); done
    rsync -aL "${ops[@]}" "$REPO"/art/models/field/units/*.glb "$REPO"/art/world/gen/holdfast/{node,gate,core}.glb "$AT$REL/figures-src/"
    rsync -aL "$REPO/art/models/operatives/operatives_table.json" "$REPO/art/models/units_table.json" "$REPO/art/models/structures_table.json" "$AT$REL/figures/"
    remote "cd \$U/figures-src && ls *.glb | nice xargs -P 12 -I{} sh -c '[ \$U/figures/{} -nt {} ] && [ \$U/figures/{} -nt \$U/Cyberlane/Build/glb_for_unreal.py ] || $BUILD_PYTHON \$U/Cyberlane/Build/glb_for_unreal.py {} \$U/figures/{}'
      $EDITOR_STEP figures import_figures.py \$U/figures $*; rc=\$?
      grep -a -h -E 'CYBERLANE_|LogPython: Error|Traceback|sampler corrupt' \$U/logs/figures-editor.log | cut -c30-\${COLS:-700} | tail -\${LINES_OUT:-40}
      [ \$rc = 0 ] && grep -a -q CYBERLANE_FIGURES_DONE \$U/logs/figures-editor.log"
    rsync -a "$AT$REL/figures/catalogue.json" "$ROOT/Cyberlane/Build/figures_catalogue.json" ;;
  ground)
    # The ground's baked maps and its material: bake here, send, build M_Ground in the editor.
    sync
    mkdir -p "$REPO/tmp/unreal/ground"
    python3 "$HERE/bake_ground_map.py" "$REPO/content/maps/${1:-district}.json" "$REPO/art/models/structures_table.json" "$REPO/tmp/unreal/ground"
    rsync -a "$REPO/tmp/unreal/ground/" "$AT$REL/ground/"
    remote "$EDITOR_STEP ground-${1:-district} make_ground.py \$U/ground ${1:-district}; rc=\$?; grep -a -h -E 'CYBERLANE_|LogPython: Error|Traceback|rror: .*[Mm]aterial|error X' \$U/logs/ground-${1:-district}-editor.log | cut -c30-\${COLS:-330} | tail -\${LINES_OUT:-25}; exit \$rc" ;;
  decals)
    # The delivered decal atlases (art/world/gen/decals) as textures and one decal material per cell (make_decals.py).
    sync
    rsync -a --exclude raw "$REPO/art/world/gen/decals/" "$AT$REL/decals/"
    remote "$EDITOR_STEP decals make_decals.py \$U/decals; rc=\$?; grep -a -h -E 'CYBERLANE_|LogPython: Error|Traceback|rror: .*[Mm]aterial|error X' \$U/logs/decals-editor.log | cut -c30-\${COLS:-330} | tail -\${LINES_OUT:-25}; exit \$rc" ;;
  life)
    # Steam, grates, rain splashes, traffic, sign auras: the grate's delivered picture as PNG, then the materials.
    sync
    mkdir -p "$REPO/tmp/unreal/street-life"
    python3 -c "import sys; from PIL import Image; Image.open(sys.argv[1]).convert('RGB').save(sys.argv[2])" "$REPO/art/world/gen/grate.webp" "$REPO/tmp/unreal/street-life/T_Grate.png"
    rsync -a "$REPO/tmp/unreal/street-life/" "$AT$REL/street-life/"
    remote "$EDITOR_STEP life make_street_life.py \$U/street-life; rc=\$?; grep -a -h -E 'CYBERLANE_|LogPython: Error|Traceback|Error: .*[Mm]aterial|error X|rror: \\[' \$U/logs/life-editor.log | cut -c30-\${COLS:-330} | tail -\${LINES_OUT:-25}; [ \$rc = 0 ] && grep -a -q CYBERLANE_STREET_LIFE_DONE \$U/logs/life-editor.log" ;;
  fog)
    # The fog of war in the world (World.md 5.7): the post-process material and the field's texture below
    # /Game/FogOfWar, a directory of its own, so that a named copy builds it without writing into the main
    # copy's linked content.
    "$0" py make_fog_of_war.py && remote "grep -a -q CYBERLANE_FOG_OF_WAR_DONE \$U/logs/py-make_fog_of_war-editor.log" ;;
  py)
    script=$1; shift
    name=py-$(basename "${script%.py}")
    sync
    remote "$EDITOR_STEP $name $script $*; rc=\$?; grep -a -h -E 'CYBERLANE_|LogPython: Error|Traceback|Error: .*[Mm]aterial|error X' \$U/logs/$name-editor.log | cut -c30-\${COLS:-330} | tail -\${LINES_OUT:-25}; exit \$rc" ;;
  shot)
    scene=$1; out=$2; shift 2
    rx=3428; ry=1624; warm=14
    if [ "${1:-}" != "--" ] && [ $# -ge 1 ]; then rx=$1; shift; fi
    if [ "${1:-}" != "--" ] && [ $# -ge 1 ]; then ry=$1; shift; fi
    if [ "${1:-}" != "--" ] && [ $# -ge 1 ]; then warm=$1; shift; fi
    [ "${1:-}" = "--" ] && shift
    sync
    rsync -a "$scene" "$AT$REL/scene.json"
    remote "rm -f \$U/shot.png; \$UE_ROOT/Engine/Binaries/Linux/UnrealEditor \$PROJECT -game -windowed -ResX=$rx -ResY=$ry -ForceRes -CyberlaneScene=\$U/scene.json -CyberlaneShot=\$U/shot.png -CyberlaneWarmup=$warm $* $EDITOR_ARGS > \$U/logs/shot.log 2>&1; echo exit \$?; grep -E 'CYBERLANE|Fatal|Error: ' \$U/logs/shot.log | cut -c1-400 | tail -\${LINES_OUT:-30}; [ -f \$U/shot.png ]"
    rsync -a "$AT$REL/shot.png" "$out" ;;
  live)
    # A recorded match played through the seam: stills at fixed match seconds, at the match camera on the seat's own
    # Operative. <replay> is a .replay.jsonl here, or remote:<path of an oracle stream on the build machine>.
    scene=$1; replay=$2; outdir=$3; moments=$4; shift 4
    rx=${1:-3440}; ry=${2:-1440}; warm=${3:-14}
    sync
    rsync -a "$scene" "$AT$REL/scene-live.json"
    rfile="\$U/live.replay.jsonl"
    case "$replay" in
      remote:*) rfile="\$U/stream-$(basename "${replay#remote:}" .stream.jsonl).replay.jsonl"
              remote "[ $rfile -nt ${replay#remote:} ] && [ $rfile -nt \$U/Cyberlane/Build/stream_to_replay.py ] || python3 \$U/Cyberlane/Build/stream_to_replay.py ${replay#remote:} $rfile" ;;
      *) rsync -a "$replay" "$AT$REL/live.replay.jsonl" ;;
    esac
    remote "rm -f \$U/live-*.png; \$UE_ROOT/Engine/Binaries/Linux/UnrealEditor \$PROJECT -game -windowed -ResX=$rx -ResY=$ry -ForceRes -CyberlaneScene=\$U/scene-live.json -CyberlaneReplay=$rfile -CyberlaneMoments=$moments -CyberlaneShot=\$U/live.png -CyberlaneWarmup=$warm ${CYBERLANE_GAME_ARGS:-} $EDITOR_ARGS > \$U/logs/live.log 2>&1 & echo \$! > \$U/logs/live.pid; wait \$!; echo exit \$?; grep -E 'CYBERLANE|Fatal|Error: |error X' \$U/logs/live.log | cut -c1-420 | tail -\${LINES_OUT:-40}; ls \$U/live-*.png | wc -l"
    stills live "$outdir" ;;
  play)
    # The game as it starts (menu, loading, match), driven by a script of inputs (Build/checks/*.input); every intent
    # is logged with what the client would send. Stills the script asks for come back as <out dir>/play-<name>.png.
    scene=$1; replay=$2; outdir=$3; script=$4; shift 4
    [ "${1:-}" = "--" ] && shift
    sync
    rsync -a "$scene" "$AT$REL/scene-live.json"
    rsync -a "$script" "$AT$REL/play.input"
    rfile="\$U/live.replay.jsonl"
    case "$replay" in
      none) rfile="" ;;   # no recorded match: the real client and a match server (-- -CyberlaneServer=...), or the empty stand-in
      remote:*) rfile="\$U/stream-$(basename "${replay#remote:}" .stream.jsonl).replay.jsonl"
              remote "[ $rfile -nt ${replay#remote:} ] && [ $rfile -nt \$U/Cyberlane/Build/stream_to_replay.py ] || python3 \$U/Cyberlane/Build/stream_to_replay.py ${replay#remote:} $rfile" ;;
      *) rsync -a "$replay" "$AT$REL/live.replay.jsonl" ;;
    esac
    remote "rm -f \$U/play-*.png; timeout 900 \$UE_ROOT/Engine/Binaries/Linux/UnrealEditor \$PROJECT -game -windowed -ResX=${RESX:-3440} -ResY=${RESY:-1440} -ForceRes -CyberlaneScene=\$U/scene-live.json ${rfile:+-CyberlaneReplay=$rfile} -CyberlaneInput=\$U/play.input -CyberlaneShot=\$U/play.png -CyberlaneLogIntents $* $EDITOR_ARGS > \$U/logs/play.log 2>&1; echo exit \$?; grep -E 'CYBERLANE|Fatal|Error: ' \$U/logs/play.log | sed 's/^\\[[^]]*\\]\\[[ 0-9]*\\]//' | cut -c1-\${COLS:-260} | tail -\${LINES_OUT:-120}"
    stills play "$outdir" ;;   # none when the script asks for none
  server)
    # The match server for checks: the C++ server cyberlane_server (native/server, the one the delivered game runs),
    # built with the engine's toolchain into <copy>/native-ue, on the build machine bound to 127.0.0.1.
    # `server start [port]` (default 8787), `server stop`. A port another program listens on (another copy's server,
    # anything else) is refused: the game would play against that one.
    port=${2:-8787}
    if [ "${1:-start}" = stop ]; then remote "kill -- -\$(cat \$U/logs/server.pgid) 2>/dev/null; rm -f \$U/logs/server.pgid; echo stopped"; exit 0; fi
    sync
    rsync -a "$HERE/ship/ue-clang.cmake" "$AT$REL/ue-clang.cmake"
    remote "$NATIVE
      if [ -f \$U/logs/server.pgid ]; then pg=\$(cat \$U/logs/server.pgid); kill -- -\$pg 2>/dev/null
        for i in \$(seq 1 20); do kill -0 -- -\$pg 2>/dev/null || break; sleep 0.25; done; rm -f \$U/logs/server.pgid; fi
      [ -z \"\$(ss -ltnH 'sport = :$port')\" ] || { echo 'port $port is taken on the build machine by another program (ss -ltnp \"sport = :$port\"); stop it or start on another port'; exit 1; }
      [ -f \$O/build.ninja ] || $NATIVE_CONFIGURE
      nice cmake --build \$O --target cyberlane_server > \$U/logs/native-server.log 2>&1 || { grep -E 'error|FAILED' \$U/logs/native-server.log | head -20; exit 1; }
      CL_CONTENT=\$U/Cyberlane/Content/Data/content setsid nohup \$O/cyberlane_server --port $port --host 127.0.0.1 --log-dir \$U/logs/matches > \$U/logs/server.log 2>&1 < /dev/null &
      pg=\$!; echo \$pg > \$U/logs/server.pgid
      for i in \$(seq 1 40); do
        for p in \$(ss -ltnpH 'sport = :$port' | grep -o 'pid=[0-9]*' | cut -d= -f2); do
          [ \"\$(ps -o pgid= -p \$p | tr -d ' ')\" = \$pg ] && { echo 'match server on ws://127.0.0.1:$port/ws'; exit 0; }
        done
        kill -0 \$pg 2>/dev/null || break; sleep 0.5
      done
      echo 'the match server did not listen on port $port:'; tail -5 \$U/logs/server.log; kill -- -\$pg 2>/dev/null; rm -f \$U/logs/server.pgid; exit 1" ;;
  fx)
    # One material per effect shader file (make_fx_materials.py; Fx.md 5.3). The shader files travel with every sync.
    sync
    remote "$EDITOR_STEP fx make_fx_materials.py $*; rc=\$?; grep -a -h -A1 -E 'CYBERLANE_|LogPython: Error|Traceback|Failed to compile Material|rror: .*[Mm]aterial|error X|\\.ush\\(' \$U/logs/fx-editor.log | grep -v '^--\$' | grep -v '^\$' | cut -c30-\${COLS:-330} | tail -\${LINES_OUT:-40}; exit \$rc" ;;
  ui)
    # The interface's pictures and the Program tile's material (import_ui.py; docs/unreal/modules/ui/tokens.md). The
    # staging directory mirrors the content tree; every picture is the delivered one, WebP repacked as PNG.
    # The editor writes its log to logs/ui-editor.log: a game running on the same copy holds Saved/Logs/Cyberlane.log.
    sync
    S="$REPO/tmp/unreal/ui"
    mkdir -p "$S/UI/Gen/Portraits" "$S/UI/Portraits" "$S/Icons/round16/tiles"
    for f in bezel credit portraits/afk portraits/halo portraits/hush portraits/lux portraits/magpie portraits/mvp portraits/oma portraits/opal portraits/sudo portraits/volty; do
      out="$S/UI/Gen/$(dirname "$f" | sed 's/^portraits$/Portraits/; s/^\.$//')/$(basename "$f").png"
      [ "$out" -nt "$REPO/art/ui/gen/$f.webp" ] || python3 -c "import sys; from PIL import Image; Image.open(sys.argv[1]).save(sys.argv[2])" "$REPO/art/ui/gen/$f.webp" "$out"
    done
    rsync -a --delete --include '*.png' --exclude '*' "$REPO/packages/client/portraits/" "$S/UI/Portraits/"
    rsync -a --delete --include '*/' --include '*.png' --exclude '*' "$REPO/art/icons/round16/tiles/" "$S/Icons/round16/tiles/"
    # The shop's pictures (ui/shop.md, "Icons"): the two stat atlases, the heroes' stage paintings, the shop tiles.
    mkdir -p "$S/UI/Gen/Stages" "$S/Icons/shop"
    webp() { [ "$2" -nt "$1" ] || python3 -c "import sys; from PIL import Image; Image.open(sys.argv[1]).save(sys.argv[2])" "$1" "$2"; }
    webp "$REPO/art/ui/gen/stats.webp" "$S/UI/Gen/stats.png"
    webp "$REPO/art/ui/gen/stats-extra.webp" "$S/UI/Gen/stats_extra.png"
    for f in "$REPO"/art/ui/gen/stages/*.webp; do webp "$f" "$S/UI/Gen/Stages/$(basename "$f" .webp).png"; done
    rsync -a --delete --include '*.png' --exclude '*' "$REPO/art/icons/shop/" "$S/Icons/shop/"
    rsync -a --delete "$S/" "$AT$REL/ui/"
    remote "$EDITOR_STEP ui import_ui.py \$U/ui $*; rc=\$?; grep -a -h -E 'CYBERLANE_|LogPython: Error|Traceback|Error: .*[Mm]aterial|error X|rror: \\[' \$U/logs/ui-editor.log | cut -c30-\${COLS:-330} | tail -\${LINES_OUT:-25}; [ \$rc = 0 ] && grep -a -q 'CYBERLANE_UI_DONE .* 0 missing' \$U/logs/ui-editor.log"
    # The interface images (make_ui_art.py): the tiles' atlas /Game/UI/Icons/Tiles, the portraits below
    # /Game/UI/Art/Portraits and the two materials M_ProgramTile and M_Portrait that SProgramIcon.cpp and SPortrait.cpp
    # draw with; bezel and Credits mark as above. Staged with their content hashes; unchanged assets are kept.
    python3 "$HERE/make_ui_art.py" --stage "$REPO/tmp/unreal/ui-art" | tail -1
    rsync -a --delete "$REPO/tmp/unreal/ui-art/" "$AT$REL/ui-src/"
    remote "$EDITOR_STEP ui-art make_ui_art.py \$U/ui-src $*; rc=\$?; grep -a -h -E 'CYBERLANE_UI|LogPython: Error|Traceback|error X' \$U/logs/ui-art-editor.log | cut -c30-\${COLS:-330} | tail -\${LINES_OUT:-40}; [ \$rc = 0 ] && grep -a -q CYBERLANE_UI_DONE \$U/logs/ui-art-editor.log"
    # The menus' pictures (make_menu_art.py): key image, deck, stage paintings, loading pictures, the tiles'
    # portraits and the material M_Picture. Without them the menus draw no picture.
    python3 "$HERE/make_menu_art.py" --stage "$REPO/tmp/unreal/menu-art" | tail -1
    rsync -a --delete "$REPO/tmp/unreal/menu-art/" "$AT$REL/menu-src/"
    remote "$EDITOR_STEP menu-art make_menu_art.py \$U/menu-src $*; rc=\$?; grep -a -h -E 'CYBERLANE_MENU_ART|LogPython: Error|Traceback|error X' \$U/logs/menu-art-editor.log | cut -c30-\${COLS:-330} | tail -\${LINES_OUT:-40}; [ \$rc = 0 ] && grep -a -q CYBERLANE_MENU_ART_DONE \$U/logs/menu-art-editor.log" ;;
  audio)
    # The delivered sounds (art/audio: effects, music, voices, the announcer) as sound waves and the catalogue the
    # Audio module reads (import_audio.py; 539 files, about three minutes). The catalogue also goes to
    # Content/Data/audio, which every delivery stages as a file: the module reads it there in a package.
    sync
    rsync -a --prune-empty-dirs --exclude previous/ --exclude raw/ --exclude round1/ --exclude designs/ --exclude dialogues/ \
      --include '*/' --include 'sfx/*/*.ogg' --include 'music/*.ogg' --include 'voices/*/*.mp3' --include 'announcer/*/*.mp3' \
      --exclude '*' "$REPO/art/audio/" "$AT$REL/audio-src/"
    # shellcheck disable=SC2016 # $U is the build machine's, expanded there
    "$0" py import_audio.py '$U/audio-src' || exit 1
    remote "[ -s \$U/Cyberlane/Content/Audio/catalogue.json ] && mkdir -p \$U/Cyberlane/Content/Data/audio && cp \$U/Cyberlane/Content/Audio/catalogue.json \$U/Cyberlane/Content/Data/audio/catalogue.json && echo \"catalogue: \$(grep -o '\"id\"' \$U/Cyberlane/Content/Audio/catalogue.json | wc -l) entries\"" ;;
  native)
    # native/ built with the engine's own clang and libc++ (Build/ship/ue-clang.cmake) into <copy>/native-ue/lib, where
    # CyberlaneNative.Build.cs finds the libraries: with them the game links the real client. `native clean` removes
    # them (the game then builds with the stand-in again).
    sync
    if [ "${1:-}" = clean ]; then remote "rm -rf \$U/native-ue/lib; touch \$U/native-ue.stamp; echo removed"; exit 0; fi
    rsync -a "$HERE/ship/ue-clang.cmake" "$AT$REL/ue-clang.cmake"
    remote "$NATIVE
      $NATIVE_CONFIGURE
      nice cmake --build \$O --target cl_base cl_sim cl_protocol cl_net cl_bots cl_script cl_lua cl_client > \$U/logs/native-build.log 2>&1 || { grep -E 'error|FAILED' \$U/logs/native-build.log | head -\${LINES_OUT:-30}; exit 1; }
      rm -rf \$O/lib; mkdir -p \$O/lib; find \$O -maxdepth 1 -name 'libcl_*.a' ! -name 'libcl_test*' -exec cp -f {} \$O/lib/ \\; ; cp -f \$O/third_party/libcl_lua.a \$O/lib/; touch \$U/native-ue.stamp; ls -l \$O/lib | tail -n +2 | awk '{print \$5, \$9}'" ;;
  assets)
    # Every asset step in order, for a fresh project copy: models of <dir>, world import, materials, ground, figures, look.
    # The look is part of them: the wear of the world's materials, the figures' drawn look and its material parents,
    # the decal atlases, the clutter models. A package that skips one of these draws a clean, dry, flat city.
    # A step that fails ends the chain: a copy with half its assets cooks a package that the proof refuses much later.
    step() { "$0" "$@" || { echo "assets: step '$*' failed"; exit 1; }; }
    step models "$1" "$REPO/art/world/gen/clutter"
    step import
    step py make_materials.py
    step ground
    step ground backstreet      # the same street for the second map (instances on its ground meshes, when the copy has them)
    step figures
    step py make_figure_materials.py
    step py make_figure_toon.py
    step py make_wear.py
    step decals
    step fx
    step life
    step fog
    step audio
    step ui ;;
  test)
    sync
    remote "\$UE_ROOT/Engine/Binaries/Linux/UnrealEditor-Cmd \$PROJECT -ExecCmds=\"Automation RunTests ${1:-Cyberlane}; Quit\" -nullrhi -unattended -nosplash -nosound -stdout > \$U/logs/test.log 2>&1; grep -E 'Test Completed|No automation tests matched|TEST COMPLETE' \$U/logs/test.log | sed 's/.*LogAutomationController: //' | cut -c1-200 | tail -60; ! grep -q -E 'Result=\\{(Fail|Error)|No automation tests matched' \$U/logs/test.log && grep -q 'Result={Success}' \$U/logs/test.log" ;;
  mcp)
    # Epic's own MCP server (plugin ModelContextProtocol, experimental in 5.8) in an offscreen editor, bound to
    # 127.0.0.1:8791 on the build machine. From another machine: ssh -N -L 8791:127.0.0.1:8791 <build host>, then
    # http://127.0.0.1:8791/mcp.
    sync
    if [ "${1:-start}" = stop ]; then remote "kill \$(cat \$U/logs/mcp-editor.pid) 2>/dev/null; rm -f \$U/logs/mcp-editor.pid"; exit 0; fi
    remote "[ -f \$U/logs/mcp-editor.pid ] && kill -0 \$(cat \$U/logs/mcp-editor.pid) 2>/dev/null && { echo already running; exit 0; }
      nohup \$UE_ROOT/Engine/Binaries/Linux/UnrealEditor \$PROJECT -EnablePlugins=ModelContextProtocol,AllToolsets -ExecCmds=\"ModelContextProtocol.StartServer 8791\" $EDITOR_ARGS > \$U/logs/mcp-editor.log 2>&1 &
      echo \$! > \$U/logs/mcp-editor.pid
      for i in \$(seq 1 60); do ss -ltn | grep -q ':8791 ' && break; sleep 3; done; ss -ltn | grep ':8791 ' || { echo 'MCP server did not come up'; exit 1; }" ;;
  run) remote "$*" ;;
  *) sed -n 2,33p "$0"; exit 2 ;;
esac

#!/usr/bin/env bash
# Builds the game for Linux from one commit of the tree, on the build machine, into a directory that runs without
# the engine and without the editor. Run from any worktree; nothing heavy runs on this workstation.
#
#   package.sh [--commit <rev>] [step...]
#
# Steps, in order (no step named: all of them):
#   tree     check the commit out into the delivery's own checkout ($SHIP_HOME/tree); the package is built from it
#            alone, never from a worktree's uncommitted files
#   dump     the whole map as the TypeScript layout code places it (Build/dump_scene.ts, Node, seconds)
#   assets   models, world import, materials, figures on the build machine, in the project copy of the delivery
#            (Build/remote.sh with CYBERLANE_COPY=ship; that copy imports everything itself and links nothing)
#   native   native/ with its own flags (native/cmake/flags.txt), compiled with the engine's clang and libc++ so that
#            Unreal can link it (ship/ue-clang.cmake); the base tests run against that library
#   stage    one scene file per staging file of Build/scenes (Build/stage_scene.py)
#   cook     build the game target, cook, stage and pack (BuildCookRun) into <copy>/package/Linux
#   proof    start the archive there once without a window: it must write a still of the default scene and end
#
# Times and sizes of every step go to $SHIP_HOME/logs/<run>/times.tsv; package.sh prints them at the end.
# The whole script is one function, read completely before it runs: a delivery in progress is not disturbed when
# the file is changed meanwhile (bash reads a script as it goes).
# shellcheck disable=SC2329 # timed dispatches step functions by name.
main() {
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
# shellcheck disable=SC1091 # Resolved relative to this script at run time.
. "$HERE/env.sh"
CALLER_REPO=$(cd "$HERE/../../../.." && pwd)

COMMIT=""
STEPS=()
WITH=()
while [ $# -gt 0 ]; do
  case "$1" in
    --commit) COMMIT=$2; shift 2;;
    # A branch merged into the checkout before anything is built (a bridge while something the delivery
    # needs lives on a branch the tree has not merged yet; docs/unreal/shipping.md, section 5).
    --with) WITH+=("$2"); shift 2;;
    tree|dump|assets|native|stage|cook|proof) STEPS+=("$1"); shift;;
    *) sed -n 2,24p "$0"; exit 2;;
  esac
done
[ ${#STEPS[@]} -gt 0 ] || STEPS=(tree dump assets native stage cook proof)
[ -n "$COMMIT" ] || COMMIT=$(git -C "$CALLER_REPO" rev-parse HEAD)

TREE="$SHIP_HOME/tree"
DUMP="$SHIP_HOME/dump"
SCENES="$SHIP_HOME/scenes"
RUN=${SHIP_RUN:-$(date +%Y%m%d-%H%M%S)}
LOGS="$SHIP_HOME/logs/$RUN"
mkdir -p "$SHIP_HOME" "$LOGS"
TIMES="$LOGS/times.tsv"
REMOTE="$TREE/unreal/Cyberlane/Build/remote.sh"

# One delivery at a time: they share the checkout and the project copy on the build machine.
exec 8>"$SHIP_HOME/package.lock"
flock -n 8 || ship_die "another package build holds $SHIP_HOME/package.lock"

ENVS="export M=$ROOT_THERE U=$REMOTE_THERE; export UE_ROOT=$ENGINE_THERE PROJECT=\$U/Cyberlane/Cyberlane.uproject; unset DISPLAY WAYLAND_DISPLAY;"
# A remote script stops at its first failing command and names it (errexit alone ends without a word).
remote() { on_host_script "$ENVS set -eo pipefail; trap 'echo \"failed on $BUILD_HOST: \$BASH_COMMAND\" >&2' ERR; $1"; }

# The copy on the build machine is this build's alone as well: a package build of another SHIP_HOME naming the same
# copy (CYBERLANE_SHIP_COPY) would sync, import and cook into it at the same time. The lock above covers one SHIP_HOME
# only, so the copy names its holder (host, pid, SHIP_HOME); a holder whose process has ended is stale.
OWNER="$(hostname) $$ $SHIP_HOME"
HELD=$(on_host "mkdir -p $REMOTE_REL && cat $REMOTE_REL/package.owner 2>/dev/null" || true)
if [ -n "$HELD" ]; then
  read -r held_host held_pid held_home <<<"$HELD"
  if [ "$held_host" = "$(hostname)" ] && [ "$held_pid" != "$$" ] && kill -0 "$held_pid" 2>/dev/null; then
    ship_die "the copy $SHIP_COPY on $BUILD_HOST is in use by package build $held_pid ($held_home)"
  fi
fi
on_host "printf '%s\n' '$OWNER' > $REMOTE_REL/package.owner"
trap 'on_host "grep -qxF '"'"'$OWNER'"'"' $REMOTE_REL/package.owner 2>/dev/null && rm -f $REMOTE_REL/package.owner" 2>/dev/null || true' EXIT

# The build machine may be shared with other work (Build/shared_machine.sh says how it fails when full). On it, in a
# remote script: `again <command...>` runs a command up to three times, waiting for memory in between (a compiler or
# UnrealBuildTool killed while memory was full); `room <card MiB> <memory MiB>` waits for room. SOURCE_ERROR is what a
# build's log says when the code itself is wrong (no point in building it again).
SOURCE_ERROR='\.(cpp|h|hpp|inl|cs)(\([0-9]+\)|:[0-9]+(:[0-9]+)?): (fatal )?error'
SHARED="room() { bash \$U/Cyberlane/Build/shared_machine.sh room \"\$@\"; }
again() { local i; for i in 1 2 3; do \"\$@\" && return 0; [ \$i = 3 ] && break; echo \"again: try \$i of '\$*' failed; waiting for memory and trying again\" >&2; sleep 30; room 0 \${CYBERLANE_EDITOR_MEMORY_MB:-8000} >&2; done; return 1; }"

timed() {  # timed <name> <command...>: runs it, records the duration, keeps its output in the run's log
  local name=$1; shift
  local t0 rc
  t0=$(date +%s)
  ship_log "package: $name"
  # The step runs in a subshell of its own with errexit on: any failing command in it ends the step.
  set +e
  ( set -e; "$@" ) 2>&1 | tee "$LOGS/$name.log" | sed "s/^/  [$name] /" >&2
  rc=${PIPESTATUS[0]}
  set -e
  printf '%s\t%s\t%s\n' "$name" "$(( $(date +%s) - t0 ))" "$rc" >>"$TIMES"
  [ "$rc" = 0 ] || ship_die "step $name failed ($rc); log: $LOGS/$name.log"
}

step_tree() {
  # A new checkout changes built-from before any models have been dumped or imported.
  rm -f "$DUMP/settings" "$SHIP_HOME/content-settings"
  if [ ! -e "$TREE/.git" ]; then
    git -C "$CALLER_REPO" worktree add --detach "$TREE" "$COMMIT" >/dev/null
  fi
  # The delivery's checkout is a worktree of the repository this script lies in. One left by another clone cannot
  # check this repository's commits out: say so instead of failing in git.
  [ "$(git -C "$TREE" rev-parse --path-format=absolute --git-common-dir)" = "$(git -C "$CALLER_REPO" rev-parse --path-format=absolute --git-common-dir)" ] \
    || { echo "$TREE is a worktree of another clone; remove it there (git worktree remove) or name another CYBERLANE_SHIP_HOME"; return 1; }
  git -C "$TREE" merge --abort >/dev/null 2>&1 || true
  git -C "$TREE" checkout -q -f --detach "$COMMIT"
  git -C "$TREE" clean -q -fd
  local b built="$COMMIT"
  # <branch> merges as git would; <branch>:theirs lets the branch's side win where both changed the same lines.
  local strategy
  for b in "${WITH[@]}"; do
    strategy=(); case "$b" in *:theirs) b=${b%:theirs}; strategy=(-X theirs);; esac
    git -C "$TREE" -c user.name=ship -c user.email=ship@localhost merge --no-edit -q "${strategy[@]}" "$b" \
      || { git -C "$TREE" diff --name-only --diff-filter=U | sed 's/^/conflict: /'; echo "--with $b does not merge cleanly"; return 1; }
    built="$built + $b $(git -C "$CALLER_REPO" rev-parse --short "$b")${strategy[*]:+ (its side wins conflicts)}"
  done
  # Bridges: a fix the tree does not have yet (ship/bridge/*.patch), applied to this checkout only (never committed).
  # A bridge that no longer applies because the tree has the fix is retired by itself; one that conflicts is reported.
  local p name
  for p in "$HERE"/bridge/*.patch; do
    [ -f "$p" ] || continue
    name=$(basename "$p" .patch)
    if git -C "$TREE" apply --check "$p" 2>/dev/null; then
      git -C "$TREE" apply "$p"; built="$built + bridge $name"; echo "bridge applied: $name"
    elif git -C "$TREE" apply --reverse --check "$p" 2>/dev/null; then
      echo "bridge not needed any more (the tree has it): $name"
    else
      echo "WARNING: bridge $name does not apply to this tree; the package is built without it"
    fi
  done
  printf '%s\n' "$built" >"$SHIP_HOME/built-from"
  # The layout code imports this checkout's packages by name (@cyberlane/sim) and three.js: the dependencies of the
  # commit's lock file, from npm's cache (under a second when nothing is new).
  (cd "$TREE" && npm ci --omit=dev --ignore-scripts --prefer-offline --no-audit --no-fund --loglevel=error)
  printf '%s\n' "$COMMIT" >"$SHIP_HOME/commit"
  echo "tree at $(git -C "$TREE" log -1 --format='%h %cI %s' | cut -c1-120)"
  if [ -n "$(git -C "$CALLER_REPO" status --porcelain -- unreal native packages content art 2>/dev/null)" ]; then
    echo "note: the caller's worktree has uncommitted changes below unreal/ native/ packages/ content/ art/; they are not in the package"
  fi
}

step_dump() {
  local map args=()
  rm -f "$DUMP/settings"
  read -r -a args <<<"$DUMP_ARGS"
  [ ${#args[@]} -eq 4 ] && args+=(2.3889 unreal/Cyberlane/Build/scenes/night.json)
  rm -rf "$DUMP/models"; mkdir -p "$DUMP/models"
  for map in $DUMP_MAPS; do
    mkdir -p "$DUMP/$map"
    (cd "$TREE" && node unreal/Cyberlane/Build/dump_scene.ts "$DUMP/$map" "${args[@]}" "$map") | tail -25
    [ -s "$DUMP/$map/scene.json" ] || { echo "no $map/scene.json"; return 1; }
    cp -a --remove-destination "$DUMP/$map/models/." "$DUMP/models/"
  done
  echo "models: $(find "$DUMP/models" -mindepth 1 -maxdepth 1 -printf . | wc -c)"
  # Steps can run separately, with different environments. Keep both values with the models.
  printf '%s\0' "$DUMP_MAPS" "$DUMP_ARGS" >"$DUMP/settings"
}

step_assets() {
  rm -f "$SHIP_HOME/content-settings"
  # A copy of its own imports its own world: Content/World and Content/Materials exist before remote.sh links the
  # main copy's there.
  remote "mkdir -p \$U/Cyberlane/Content/World \$U/Cyberlane/Content/Materials \$U/logs"
  export CYBERLANE_COPY=$SHIP_COPY
  # The editor steps start without a graphics device: none of them draws, and a shared card may be full
  # (Build/shared_machine.sh). The cook compiles the shaders; the proof is the step that needs the card.
  export CYBERLANE_EDITOR_NULLRHI=${CYBERLANE_EDITOR_NULLRHI:-1}
  local build_dir="$TREE/unreal/Cyberlane/Build"
  # One entry for every asset of the project, once the tree has it; else the single steps in their order.
  "$REMOTE" build
  if grep -qE '^ *assets\)' "$REMOTE"; then "$REMOTE" assets "$DUMP/models"; else
    "$REMOTE" models "$DUMP/models"
    "$REMOTE" import
    "$REMOTE" py make_materials.py
    if grep -qE '^ *ground\)' "$REMOTE"; then "$REMOTE" ground; fi
    if [ -f "$build_dir/make_figure_materials.py" ]; then "$REMOTE" py make_figure_materials.py; fi
    "$REMOTE" figures
  fi
  remote "du -sh \$U/Cyberlane/Content | cut -f1 | sed 's/^/content: /'; ls \$U/Cyberlane/Content"
  # Only a successful import into the copy Windows reads can vouch for its content.
  if [ "$SHIP_COPY" = ship ] && [ -f "$DUMP/settings" ]; then
    cp "$DUMP/settings" "$SHIP_HOME/content-settings"
  fi
}

step_native() {
  # The whole of native/ (sources, flags, module list) and content/ for the tests; built in <copy>/native-ue.
  on_host "mkdir -p $REMOTE_REL/ship"
  rsync -a --delete --exclude /native/out "$TREE/native" "$TREE/content" "$HERE/ue-clang.cmake" "$AT$REMOTE_REL/ship/"
  remote "$SHARED
    S=\$U/ship; O=\$U/native-ue; export PATH=\$HOME/.local/bin:\$PATH
    cmake -S \$S/native -B \$O -G Ninja -DCMAKE_TOOLCHAIN_FILE=\$S/ue-clang.cmake -DUE_ROOT=\$UE_ROOT \
      -DCMAKE_BUILD_TYPE=Release -DCL_CONTENT_DIR=\$S/content > \$O.configure.log 2>&1 || { tail -30 \$O.configure.log; exit 1; }
    grep -m1 'CXX compiler identification' \$O.configure.log || grep -m1 '^CMAKE_CXX_COMPILER:' \$O/CMakeCache.txt || true
    # Hard: the base library and its tests. The client and what it depends on, once native/client has sources.
    hard='cl_base'; ls \$S/native/client/*.cpp >/dev/null 2>&1 && hard='cl_base cl_sim cl_protocol cl_client'
    again nice cmake --build \$O --target \$hard > \$O.build.log 2>&1 || { grep -E 'error|FAILED' \$O.build.log | head -20; echo 'native: a library the game links does not build'; exit 1; }
    tests=\$(ninja -C \$O -t targets all | grep -oE '^t\.base\.[^:]+' | sort -u)
    again nice cmake --build \$O --target \$tests >/dev/null 2>&1 || { echo 'native: the base tests do not build with the engine toolchain'; exit 1; }
    (cd \$O && ctest -R '^base\.' --output-on-failure 2>&1 | tail -4)
    # Soft: every other library of native/ that has sources; reported, not required until the game links it.
    for m in sim protocol script bots server league client; do
      [ -n \"\$(ninja -C \$O -t targets all | grep \"^libcl_\$m.a:\")\" ] || continue
      case \" \$hard \" in *\" cl_\$m \"*) continue;; esac
      if nice cmake --build \$O --target cl_\$m >/dev/null 2>&1; then echo \"native: cl_\$m builds\"; else echo \"native: cl_\$m does not build yet (not linked by the game)\"; fi
    done
    # Lua (native/third_party's cl_lua) is built below third_party/; the client links it for the player's script.
    had=\$(ls \$O/lib 2>/dev/null | tr '\\n' ' ' || true)
    rm -rf \$O/lib; mkdir -p \$O/lib; find \$O -maxdepth 1 -name 'libcl_*.a' ! -name 'libcl_test_main.a' -exec cp -f {} \$O/lib/ \; ; [ -f \$O/third_party/libcl_lua.a ] && cp -f \$O/third_party/libcl_lua.a \$O/lib/; ls -l \$O/lib | tail -n +2 | awk '{print \"native lib:\", \$5, \$9}'
    # CyberlaneNative.Build.cs links the client (CYBERLANE_NATIVE_CLIENT=1) only when every library is there, and
    # UnrealBuildTool reads that rule again only when native-ue.stamp changes: when the libraries appear or go (a fresh
    # copy, whose editor was built before them), the cook would otherwise link the stand-in.
    [ \"\$had\" = \"\$(ls \$O/lib | tr '\\n' ' ')\" ] || { touch \$U/native-ue.stamp; echo 'native: the set of libraries changed; native-ue.stamp touched'; }
    # The C++ match server (target cyberlane_server). Once it exists it must build.
    rm -rf \$O/bin
    # (No grep -q on a pipe here: it ends at the first match, ninja dies of the closed pipe, and pipefail calls that a failure.)
    if [ -n \"\$(ninja -C \$O -t targets all | grep '^cyberlane_server:')\" ]; then
      again nice cmake --build \$O --target cyberlane_server > \$O.server.log 2>&1 || { grep -E 'error|FAILED' \$O.server.log | head -20; echo 'native: the match server does not build'; exit 1; }
      mkdir -p \$O/bin; cp \$(find \$O -type f -name cyberlane_server -perm -u+x | head -1) \$O/bin/cyberlane-server
      echo \"native: match server \$(du -h \$O/bin/cyberlane-server | cut -f1)\"
    else
      echo 'native: no match server target yet (the launcher uses the TypeScript stand-in)'
    fi
    file \$O/tests/t.base.* 2>/dev/null | head -1 | cut -c1-200
  "
}

step_stage() {
  local catalogue="$TREE/unreal/Cyberlane/Build/figures_catalogue.json"
  local map dump_file
  rm -rf "$SCENES"; mkdir -p "$SCENES"
  for staging in "$TREE"/unreal/Cyberlane/Build/scenes/*.json; do
    # A staging file names a camera; the others (night.json, lane-look.json) are looks it includes.
    map=$(python3 -c 'import json,sys; s=json.load(open(sys.argv[1])); sys.exit(1) if "camera" not in s else None; d=s.get("dress"); print(d.get("map","district") if isinstance(d,dict) else "district")' "$staging") || continue
    dump_file="$DUMP/$map/scene.json"
    [ -s "$dump_file" ] || { echo "no dump for map $map ($dump_file)"; return 1; }
    python3 "$TREE/unreal/Cyberlane/Build/stage_scene.py" "$dump_file" "$catalogue" "$staging" "$SCENES/$(basename "$staging")"
  done
  if [ -s "$SCENES/live.json" ]; then cp "$SCENES/live.json" "$SCENES/district.json"; fi
  if [ -s "$SCENES/live-backstreet.json" ]; then cp "$SCENES/live-backstreet.json" "$SCENES/backstreet.json"; fi
  [ -s "$SCENES/$DEFAULT_SCENE.json" ] || { echo "the default scene $DEFAULT_SCENE was not staged"; return 1; }
  [ -s "$SCENES/district.json" ] || { echo "district.json was not staged"; return 1; }
  [ -s "$SCENES/backstreet.json" ] || { echo "backstreet.json was not staged"; return 1; }
}

step_cook() {
  export CYBERLANE_COPY=$SHIP_COPY
  # Include the root documents and the font and library notices from this checkout.
  python3 "$HERE/licenses.py" files "$TREE" > "$LOGS/licenses.list"
  rsync -a --checksum --files-from="$LOGS/licenses.list" "$TREE/" "$AT$REMOTE_REL/license-source/"
  rsync -a --checksum "$HERE/licenses.py" "$HERE/LIESMICH.txt" "$AT$REMOTE_REL/license-source/"
  "$REMOTE" sync
  # The game loads its world, figures and materials by path, so the cooker finds them only through the project's
  # packaging settings; without them the package would start and draw nothing of the world.
  remote "grep -q 'DirectoriesToAlwaysCook=(Path=./Game/World.)' \$U/Cyberlane/Config/DefaultGame.ini" \
    || { echo "DefaultGame.ini of the tree does not cook /Game/World"; return 1; }
  # Both targets are built first with -waitmutex: the engine is shared, and BuildCookRun's own build gives up at once
  # when another copy's UnrealBuildTool holds the engine's mutex (ConflictingInstance, exit 10).
  # A build that ends without an error in a source file (UnrealBuildTool or a compiler killed while the shared machine's
  # memory was full) is built again, three times at most; so is the cook (its commandlet needs no graphics card, but
  # 8 to 11 GB of memory, and dies as the editors do when it is full). Every failed try's log is kept (package-try<n>.log).
  remote "$SHARED
    mkdir -p \$U/logs
    for target in CyberlaneEditor Cyberlane; do
      for try in 1 2 3; do
        for i in \$(seq 1 20); do [ \$(awk '/^MemAvailable:/ { print int(\$2 / 1024) }' /proc/meminfo) -ge 8000 ] && break; sleep 15; done
        rc=0; nice -n 5 \$UE_ROOT/Engine/Build/BatchFiles/Linux/Build.sh \$target Linux $SHIP_CONFIG -project=\$PROJECT -waitmutex > \$U/logs/package-\$target.log 2>&1 || rc=\$?
        [ \$rc = 0 ] && break
        if [ \$try = 3 ] || grep -q -E '$SOURCE_ERROR' \$U/logs/package-\$target.log; then grep -E 'error|Error' \$U/logs/package-\$target.log | head -20; exit 1; fi
        echo \"\$target: try \$try ended with \$rc and no error in a source file; again\"; sleep 30; room 0 8000
      done
      grep -E 'Result:|Total execution' \$U/logs/package-\$target.log | sed \"s/^/\$target: /\"
    done
    for try in 1 2 3; do
      room 0 12000
      rm -rf \$U/package.next; rc=0
      nice -n 5 \$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh BuildCookRun -project=\$PROJECT -platform=Linux \
        -clientconfig=$SHIP_CONFIG -cook -stage -pak -archive -archivedirectory=\$U/package.next \
        -unattended -utf8output -nop4 -nodebuginfo > \$U/logs/package.log 2>&1 || rc=\$?
      grep -E 'BUILD SUCCESSFUL|BUILD FAILED|AutomationTool exiting|Error: |error: |Cook(ing)? (finished|failed)|LogCook: Display: Cooked packages 0 |LogCook: Display: Cooked packages [0-9]+ Packages Remain 0|Total execution time|Unique Shaders' \$U/logs/package.log | cut -c1-260 | tail -25
      [ \$rc = 0 ] && break
      cp -f \$U/logs/package.log \$U/logs/package-try\$try.log
      [ \$try = 3 ] && exit \$rc
      echo \"cook: try \$try ended with \$rc; the machine is shared, again in 60 s (log: \$U/logs/package-try\$try.log)\"; sleep 60
    done
    [ -x \$U/package.next/Linux/Cyberlane.sh ] || { echo 'no Cyberlane.sh in the archive'; exit 1; }
    # The C++ match server, once native/ builds one (step native), travels with the game.
    if [ -x \$U/native-ue/bin/cyberlane-server ]; then mkdir -p \$U/package.next/Server; cp \$U/native-ue/bin/cyberlane-server \$U/package.next/Server/; fi
    # Nobody who plays needs the engine's Vulkan debug layers (270 MB; the loader beside them stays) or the lists of the
    # staged files, which hold the time of the build.
    find \$U/package.next/Linux -type f \\( -name 'libVkLayer_*.so' -o -name 'VkLayer_*.json' -o -name 'Manifest_*Files_Linux.txt' \\) -delete
    if [ -n \"$SHIP_REPLAY\" ]; then
      mkdir -p \$U/package.next/Replays
      case \"$SHIP_REPLAY\" in
        *.replay.jsonl) cp \"$SHIP_REPLAY\" \$U/package.next/Replays/default.replay.jsonl ;;
        *) python3 \$U/Cyberlane/Build/stream_to_replay.py \"$SHIP_REPLAY\" \$U/package.next/Replays/default.replay.jsonl ;;
      esac
      echo \"replay: \$(du -h \$U/package.next/Replays/default.replay.jsonl | cut -f1) from $SHIP_REPLAY\"
    fi
    src=\$U/license-source
    cp \$src/LIESMICH.txt \$U/package.next/Linux/
    python3 \$src/licenses.py copy \$src \$U/package.next/Linux
    rm -rf \$U/package; mv \$U/package.next \$U/package
    python3 \$src/licenses.py check \$src \$U/package/Linux
    du -sh \$U/package/Linux | cut -f1 | sed 's/^/package: /'; du -sh \$U/package/*/* | sed 's/^/  /'
  "
}

step_proof() {
  # The archive on the machine that built it: one offscreen start that writes a still and ends (prove.sh). The build
  # machine may be shared: writing the still stalled the game for 38 s on a loaded machine (one frame, which the engine
  # counts as 0.4 s), and the minute's limit ended the game 0.1 s before it would have ended itself. 150 s there.
  rsync -a --delete "$SCENES/" "$AT$REMOTE_REL/ship/scenes/"
  rsync -a "$HERE/prove.sh" "$HERE/still_check.py" "$AT$REMOTE_REL/ship/"
  local rc=0
  # Before every start it waits for room on the shared card, and a start that the shared machine killed (a full card
  # or memory, a lost device, the time limit while it stalled) is repeated, four starts at most (prove.sh).
  remote "CYBERLANE_PROVE_PYTHON=$BUILD_PYTHON CYBERLANE_SHARED_MACHINE=\$U/Cyberlane/Build/shared_machine.sh CYBERLANE_PROVE_TRIES=${CYBERLANE_PROVE_TRIES:-4} CYBERLANE_PROVE_TIMEOUT=${CYBERLANE_PROVE_TIMEOUT:-150} CYBERLANE_SCENES=\$U/ship/scenes CYBERLANE_SCENE=$DEFAULT_SCENE CYBERLANE_REPLAY=\$U/package/Replays/default.replay.jsonl \$U/ship/prove.sh \$U/package/Linux \$U/ship/proof 3840 2560" || rc=$?
  mkdir -p "$SHIP_HOME/proof-build"
  rsync -a "$AT$REMOTE_REL/ship/proof/still.jpg" "$AT$REMOTE_REL/ship/proof/game.log" "$SHIP_HOME/proof-build/" 2>/dev/null || true
  echo "still: $SHIP_HOME/proof-build/still.jpg"
  return "$rc"
}

for s in "${STEPS[@]}"; do timed "$s" "step_$s"; done
ship_log "package: done ($RUN); seconds per step:"
column -t "$TIMES" >&2
}
main "$@"; exit $?

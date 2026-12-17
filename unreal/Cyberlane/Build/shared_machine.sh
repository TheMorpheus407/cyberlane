#!/usr/bin/env bash
# A build machine may be shared: several project copies' editors, games and compilers use its graphics card and its
# memory at the same time. An editor or game that starts while either is full dies on the way:
# "Cannot create a Vulkan device", a fatal "Out of memory on Vulkan" in VulkanMemory.cpp (signal 11), or the kernel's
# OOM killer (signal 9); a delivery's asset steps then fail one after the other, each at another step.
# This script makes a step wait for room and try again by itself. It runs on the build machine, called by
# remote.sh and ship/package.sh with U, UE_ROOT and PROJECT set (remote.sh's ENVS).
#
#   shared_machine.sh room <card MiB> <memory MiB> [max seconds]
#       wait until the card has <card MiB> free and the memory (available + free swap) <memory MiB>; at most
#       CYBERLANE_ROOM_WAIT seconds (1200), then go on anyway
#   shared_machine.sh editor <name> <script.py> [args...]
#       one script of Build in this copy's headless editor: one editor at a time in a copy, room first, the editor's
#       log in $U/logs/<name>-editor.log and its output in $U/logs/<name>.log (never the copy's Saved/Logs, which a
#       game in the same copy may hold). Done only when the editor ended with 0 and the script ran to its end
#       (run_step.py logs CYBERLANE_STEP_OK). An end that looks like the shared machine's (a signal, the time limit,
#       a full card or memory, no Vulkan device: `blame`) makes the step wait and try again, CYBERLANE_EDITOR_TRIES
#       times (6); the logs of every failed try are kept (<name>-try<n>.log). Any other end fails at once: the script
#       failed by itself (CYBERLANE_STEP_FAILED), or the editor did not get to it (a module that does not load).
#   shared_machine.sh blame <log> <exit code>
#       exit 0 when a run that ended with <exit code> and wrote <log> died of the shared machine (a signal, a full card
#       or memory, a lost device), 1 when it did not; prints the reason
#
# Without a graphics device: none of the asset scripts draws; they import, build materials and save, and the cook
# compiles the shaders. With CYBERLANE_EDITOR_NULLRHI=1 (package.sh sets it) the editor starts with -nullrhi and
# needs no room on the card at all; the assets are the same but for the editor-only thumbnail the card's editor
# renders into each saved asset (about 5 KB, never cooked; compared on M_Ground and its instances).
# Without it, a try that died of the card is followed by tries without a device, and the step says so (shader
# errors of a material, which `fx` shows, are then only seen by the cook).
#
# Knobs (environment): CYBERLANE_EDITOR_NULLRHI (0), CYBERLANE_EDITOR_TRIES (6), CYBERLANE_EDITOR_CARD_MB (6000),
# CYBERLANE_EDITOR_MEMORY_MB (8000), CYBERLANE_EDITOR_TIMEOUT (2700 s per try), CYBERLANE_ROOM_WAIT (1200 s),
# CYBERLANE_RETRY_PAUSE (60 s).
set -uo pipefail

ROOM_WAIT=${CYBERLANE_ROOM_WAIT:-1200}
TRIES=${CYBERLANE_EDITOR_TRIES:-6}
CARD_MB=${CYBERLANE_EDITOR_CARD_MB:-6000}
MEMORY_MB=${CYBERLANE_EDITOR_MEMORY_MB:-8000}
TIMEOUT=${CYBERLANE_EDITOR_TIMEOUT:-2700}
PAUSE=${CYBERLANE_RETRY_PAUSE:-60}
# -notracethreading: the trace's worker thread logged from its own thread while the editor was still making its
# console output device, and the editor died of signal 11 in Writer_UpdateControl (seen in the audio step, and
# three starts in a row before). Nothing here uses Unreal Insights.
EDITOR_ARGS=${EDITOR_ARGS:-"-RenderOffscreen -unattended -nosplash -nosound -stdout -trace=off -notraceserver -notracethreading"}

# What a run that died of the graphics card leaves in its log or output, and what any death of the shared machine does.
CARD_FAULTS='Out of memory on Vulkan|VulkanMemory\.cpp|Cannot create a Vulkan device|Vulkan device creation failed|VK_ERROR_OUT_OF_DEVICE_MEMORY|VK_ERROR_DEVICE_LOST|DeviceLost|Failed to allocate Device Memory'
MACHINE_FAULTS='Out of memory on Vulkan|VulkanMemory\.cpp|Cannot create a Vulkan device|Vulkan device creation failed|VK_ERROR_OUT_OF_(DEVICE|HOST)_MEMORY|VK_ERROR_DEVICE_LOST|VK_ERROR_INITIALIZATION_FAILED|DeviceLost|Failed to allocate Device Memory|Ran out of memory|Out Of Memory|Signal 11 caught|Unhandled Exception: SIG|CommonUnixCrashHandler'

card_free() { nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits 2>/dev/null | head -1 | tr -dc 0-9; }
memory_free() { awk '/^MemAvailable:/ { a = $2 } /^SwapFree:/ { s = $2 } END { print int((a + s) / 1024) }' /proc/meminfo; }

room() {  # room <card MiB> <memory MiB> [max seconds]
  local need_card=$1 need_memory=$2 max=${3:-$ROOM_WAIT} t0=$SECONDS card memory said=0
  while :; do
    card=$(card_free); card=${card:-0}; memory=$(memory_free)
    if [ "$card" -ge "$need_card" ] && [ "$memory" -ge "$need_memory" ]; then break; fi
    if [ $((SECONDS - t0)) -ge "$max" ]; then echo "room: waited $((SECONDS - t0)) s without room; starting anyway"; break; fi
    if [ "$said" = 0 ]; then echo "room: waiting for $need_card MiB of the card and $need_memory MiB of memory (now $card and $memory)"; said=1; fi
    sleep 15
  done
  echo "room: card $card MiB free, memory $memory MiB (available + free swap), after $((SECONDS - t0)) s"
}

reason() {  # reason <exit code> <file>...: one line on how a run ended
  local rc=$1; shift
  local line
  line=$(grep -a -h -o -m1 -E "$MACHINE_FAULTS" "$@" 2>/dev/null | head -1)
  case "$rc" in
    124) echo "the time limit ended it${line:+; $line}";;
    137) echo "killed by signal 9 (the kernel's OOM killer when memory is full)${line:+; $line}";;
    *) if [ "$rc" -ge 128 ] 2>/dev/null; then echo "signal $((rc - 128))${line:+; $line}"
       else echo "exit $rc${line:+; $line}"; fi;;
  esac
}

blame() {  # blame <log> <exit code>
  local log=$1 rc=$2
  if [ "$rc" -ge 124 ] 2>/dev/null || grep -a -q -E "$MACHINE_FAULTS" "$log" 2>/dev/null; then
    echo "the shared machine: $(reason "$rc" "$log")"; return 0
  fi
  return 1
}

editor() {  # editor <name> <script.py> [args...]
  local name=$1 script=$2; shift 2
  local log=$U/logs/$name-editor.log out=$U/logs/$name.log try rc why args
  local nullrhi=${CYBERLANE_EDITOR_NULLRHI:-0}
  mkdir -p "$U/logs"
  # One editor at a time in a copy: two would write the same packages and derived data.
  exec 9>>"$U/logs/editor.lock"
  if ! flock -n 9; then
    echo "editor: another editor works in this copy; waiting for it"
    flock -w 7200 9 || { echo "editor: the copy stayed busy for two hours"; return 1; }
  fi
  # No core files: the editor writes its own call stack into its log, and with core files every crash also has
  # systemd-coredump write hundreds of megabytes while memory is full (the OOM killer ended coredump processes).
  # The hard limit too, since the engine raises the soft one to the hard one.
  ulimit -S -c 0 2>/dev/null; ulimit -H -c 0 2>/dev/null
  for try in $(seq 1 "$TRIES"); do
    if [ "$nullrhi" = 1 ]; then
      args=$(printf '%s' "$EDITOR_ARGS" | sed 's/-RenderOffscreen/-nullrhi/'); case " $args " in *" -nullrhi "*) ;; *) args="$args -nullrhi";; esac
      room 0 "$MEMORY_MB"
    else
      args=$EDITOR_ARGS
      room "$CARD_MB" "$MEMORY_MB"
    fi
    rm -f "$log"
    # shellcheck disable=SC2086
    timeout -k 30 "$TIMEOUT" "$UE_ROOT/Engine/Binaries/Linux/UnrealEditor-Cmd" "$PROJECT" \
      -ExecutePythonScript="$U/Cyberlane/Build/run_step.py $U/Cyberlane/Build/$script $*" $args -abslog="$log" \
      >"$out" 2>&1 9>&-
    rc=$?
    echo "exit $rc"
    if [ "$rc" = 0 ] && grep -a -q "CYBERLANE_STEP_OK" "$log" 2>/dev/null; then
      [ "$try" = 1 ] || echo "editor: $name done in try $try$([ "$nullrhi" = 1 ] && echo ', without a graphics device')"
      return 0
    fi
    if grep -a -q "CYBERLANE_STEP_FAILED" "$log" 2>/dev/null; then
      echo "editor: $script failed by itself ($log):"
      grep -a -h -E 'LogPython: Error' "$log" | cut -c30-330 | tail -15
      return 1
    fi
    why=$(reason "$rc" "$log" "$out")
    if ! blame "$log" "$rc" >/dev/null && ! blame "$out" "$rc" >/dev/null; then
      echo "editor: $name ended ($why) before the script's end, and not of the shared machine; see $log:"
      grep -a -h -E 'Error|error|Fatal|dlopen failed|Exiting abnormally' "$log" "$out" 2>/dev/null | cut -c1-300 | tail -8
      return 1
    fi
    cp -f "$log" "$U/logs/$name-try$try-editor.log" 2>/dev/null
    cp -f "$out" "$U/logs/$name-try$try.log" 2>/dev/null
    if [ "$nullrhi" != 1 ] && grep -a -q -E "$CARD_FAULTS" "$log" "$out" 2>/dev/null; then
      nullrhi=1
      echo "editor: the card failed this editor; the next tries start without a graphics device (-nullrhi): the assets are the same, a material's shader errors are then only seen by the cook"
    fi
    if [ "$try" -lt "$TRIES" ]; then
      echo "editor: try $try of $TRIES ended before the script's end ($why); the machine is shared, again in $PAUSE s"
      sleep "$PAUSE"
    else
      echo "editor: try $try of $TRIES ended before the script's end ($why); giving up (logs: $U/logs/$name-try*.log)"
    fi
  done
  return 1
}

cmd=${1:-}; shift || true
case "$cmd" in
  room) room "$@" ;;
  editor) editor "$@" ;;
  blame) blame "$@" ;;
  *) sed -n 2,28p "$0"; exit 2 ;;
esac

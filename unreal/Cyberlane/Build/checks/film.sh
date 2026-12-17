#!/usr/bin/env bash
# A row of stills over time from the recorded match, with the trace of what the bodies play, for proofs of motion
# (the game's -CyberlaneFilm switches, CyberlaneGame/Private/Proof/Film.h; -CyberlaneTrace, CyberlaneFigures/Private/Proof).
#   film.sh <out dir> <name> <match seconds> <frames> <fps> <body id | own> [close[=<distance>,<pitch>,<fov>]] [-- game arguments]
# Runs on the build machine in the project copy of CYBERLANE_COPY, offscreen, at 3440 x 1440. Scene and replay
# are the copy's scene-live.json and live.replay.jsonl (taken from the main copy when the copy has none;
# CYBERLANE_FILM_REPLAY names another replay file of the copy).
# Brings back <out dir>/<name>-NNN.jpg and <out dir>/<name>.log (the lines "CYBERLANE film" and "CYBERLANE trace").
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/../machines.sh"
out=$1; name=$2; at=$3; frames=$4; fps=$5; body=$6; shift 6
close=""
if [ "${1:-}" != "--" ] && [ $# -ge 1 ]; then
  case "$1" in close) close="-CyberlaneFilmClose=7,22,35";; close=*) close="-CyberlaneFilmClose=${1#close=}";; esac
  shift
fi
[ "${1:-}" = "--" ] && shift
on=""; trace="all"
if [ "$body" != own ]; then on="-CyberlaneFilmOn=$body"; fi
replay=${CYBERLANE_FILM_REPLAY:-live.replay.jsonl}
"$HERE/../remote.sh" sync
"$HERE/../remote.sh" run "for f in scene-live.json live.replay.jsonl; do [ -e \$U/\$f ] || cp \$M/\$f \$U/\$f; done
  rm -rf \$U/film; mkdir -p \$U/film
  timeout 900 \$UE_ROOT/Engine/Binaries/Linux/UnrealEditor \$PROJECT -game -windowed -ResX=${RESX:-3440} -ResY=${RESY:-1440} -ForceRes -CyberlaneScene=\$U/scene-live.json -CyberlaneReplay=\$U/$replay -CyberlaneInMatch -CyberlaneFilm=\$U/film/$name -CyberlaneFilmAt=$at -CyberlaneFilmFrames=$frames -CyberlaneFilmFps=$fps $on $close -CyberlaneTrace=$trace $* -RenderOffscreen -unattended -nosplash -nosound -stdout -trace=off -notraceserver > \$U/logs/film.log 2>&1; echo exit \$?
  grep -E 'CYBERLANE (film|trace)' \$U/logs/film.log | sed 's/^\\[[^]]*\\]\\[[ 0-9]*\\]//' > \$U/film/$name.log
  grep -E 'Fatal|Error: ' \$U/logs/film.log | cut -c1-300 | tail -8
  cd \$U/film && for f in $name-*.png; do $BUILD_PYTHON -c 'import sys; from PIL import Image; Image.open(sys.argv[1]).convert(\"RGB\").save(sys.argv[1][:-4] + \".jpg\", quality=92)' \$f && rm \$f; done; ls | wc -l"
mkdir -p "$out"
rsync -a "$AT$BUILD_ROOT${CYBERLANE_COPY:+/copies/$CYBERLANE_COPY}/film/" "$out/"

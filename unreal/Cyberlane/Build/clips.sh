#!/usr/bin/env bash
# The clips as rows of frames, engine beside delivered file (clip_sheet.py, Staging/ClipSheet.cpp, clip_reference.py).
#   clips.sh sheets <dumped scene.json> <work dir> [close,large,match] [--only=opal,lux]
#        plans the pages, draws them in the engine on the build machine (offscreen), fetches the stills
#   clips.sh reference <work dir> [--only=opal]
#        renders the same clip times from the delivered files with Blender on the build machine
#   clips.sh compose <work dir> <out dir>
# Uses the project copy of CYBERLANE_COPY like remote.sh; the scene is a dump of the map (remote.sh shot's scene file).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/machines.sh"
COPY=${CYBERLANE_COPY:-}
REL="$BUILD_ROOT${COPY:+/copies/$COPY}"
cmd=$1; shift
case "$cmd" in
  sheets)
    dump=$1; work=$2; views=${3:-close,large,match}; shift 3 || shift 2
    python3 "$HERE/clip_sheet.py" plan "$dump" "$work" "$@"
    "$HERE/remote.sh" sync
    on_host "mkdir -p $REL/clips/stills"
    mkdir -p "$work/stills"
    for view in ${views//,/ }; do
      there=$(on_host "cd $REL/clips/stills && pwd")
      sed "s|@OUT@|$there|" "$work/sheet-$view.json" > "$work/sheet-$view.remote.json"
      rsync -a "$work/sheet-$view.remote.json" "$AT$REL/clips/sheet-$view.json"
      rsync -a "$work/scene-$view.json" "$AT$REL/clips/scene-$view.json"
      "$HERE/remote.sh" run "rm -f \$U/clips/stills/$view-*; \$UE_ROOT/Engine/Binaries/Linux/UnrealEditor \$PROJECT -game -windowed -ResX=3440 -ResY=1440 -ForceRes -CyberlaneScene=\$U/clips/scene-$view.json -CyberlaneShot=\$U/clips/none.png -CyberlaneWarmup=999999 -CyberlaneClipSheet=\$U/clips/sheet-$view.json -RenderOffscreen -unattended -nosplash -nosound -stdout -trace=off -notraceserver > \$U/logs/clips-$view.log 2>&1; echo exit \$?; grep -E 'CYBERLANE clip|Fatal|Error: ' \$U/logs/clips-$view.log | cut -c1-300 | tail -12; ls \$U/clips/stills/$view-*.png | wc -l"
      # A filter, not a wildcard in the path: that one arrives nowhere when the build machine is this one (remote.sh, stills).
      rsync -a --include "/$view-*" --exclude '*' "$AT$REL/clips/stills/" "$work/stills/"
    done ;;
  reference)
    work=$1; shift
    rsync -a "$work/manifest.json" "$HERE/clip_reference.py" "$AT$REL/clips/"
    "$HERE/remote.sh" run "cd \$U/clips && python3 - \"\$@\" <<'EOF'
import json, os, subprocess, sys
only = [a.split('=', 1)[1].split(',') for a in '$*'.split() if a.startswith('--only=')]
jobs = [r for r in json.load(open('manifest.json'))['reference'] if not only or r['model'] in only[0]]
procs = []
for job in jobs:
    json.dump(job, open('reference-%s.json' % job['model'], 'w'))
    procs.append(subprocess.Popen(['nice', 'blender', '-b', '--factory-startup', '-P', 'clip_reference.py', '--', os.path.expandvars('\$U/figures/%s.glb' % job['model']), 'reference-%s.json' % job['model'], 'reference/%s' % job['model']], stdout=open('reference-%s.log' % job['model'], 'w'), stderr=subprocess.STDOUT))
    if len(procs) >= 6:
        procs.pop(0).wait()
for p in procs:
    p.wait()
for job in jobs:
    print(job['model'], len(os.listdir('reference/%s' % job['model'])) if os.path.isdir('reference/%s' % job['model']) else 'NOTHING')
EOF"
    mkdir -p "$work/reference"
    rsync -a "$AT$REL/clips/reference/" "$work/reference/" ;;
  compose)
    python3 "$HERE/clip_sheet.py" compose "$@" ;;
  *) sed -n 2,9p "$0"; exit 2 ;;
esac

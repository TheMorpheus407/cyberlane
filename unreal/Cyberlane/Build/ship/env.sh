# Paths and names shared by the scripts of unreal/Cyberlane/Build/ship (sourced, not run).
# Every value can be overridden from the environment or from the local file machines.env (Build/machines.sh);
# docs/unreal/shipping.md says what each one is for.
. "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/machines.sh"

# This machine: where the work of a delivery lives (a checkout of the commit, the scene dump, logs) and where
# the game is delivered. The play directory is replaced as a whole; the previous delivery stays beside it.
SHIP_HOME=${CYBERLANE_SHIP_HOME:-$HOME/.cache/cyberlane-ship}
PLAY=${CYBERLANE_PLAY:-$HOME/Games/Cyberlane}
PLAY_PREV="$PLAY.prev"
PLAY_NEXT="$PLAY.next"
# Held shared by the launcher while the game runs, exclusively by a delivery while it replaces the directory.
PLAY_LOCK="$PLAY.lock"
# The browser game's checkout whose match server stands in until the C++ server is delivered with the package.
TS_PLAY=${CYBERLANE_TS_PLAY:-$HOME/Games/cyberlane-typescript}

# The build machine (BUILD_HOST, BUILD_ROOT, ENGINE_ROOT from machines.sh) and the project copy the package is built
# in (its own copy: never the main copy). REMOTE_REL is that copy's folder there; REMOTE_THERE the same as the build
# machine's shell writes it.
SHIP_COPY=${CYBERLANE_SHIP_COPY:-ship}
REMOTE_REL="$BUILD_ROOT/copies/$SHIP_COPY"
REMOTE_THERE="$ROOT_THERE/copies/$SHIP_COPY"

# What a delivery builds: the configuration of the game target and the whole-map dumps the scenes are cut from
# (focus x, focus y, camera distance, radius in metres: 400 covers both maps; aspect and base look before the map id).
SHIP_CONFIG=${CYBERLANE_SHIP_CONFIG:-Development}
DUMP_MAPS=${CYBERLANE_DUMP_MAPS:-"district backstreet"}
DUMP_ARGS=${CYBERLANE_DUMP_ARGS:-"120 125 24 400 2.3889 unreal/Cyberlane/Build/scenes/night.json"}
# A recorded match to deliver with the game, played by its stand-in client (docs/unreal/modules/Game.md, section 8):
# a path on the build machine to an oracle stream (<match>.seat<n>.stream.jsonl) or a replay made of one. Empty: none.
SHIP_REPLAY=${CYBERLANE_SHIP_REPLAY:-}
# The scene the launcher opens (a staging file of Build/scenes without .json): the whole map, on which a match is
# played. `lane-base` is a still scene for looking at the world without a match.
DEFAULT_SCENE=${CYBERLANE_DEFAULT_SCENE:-live}
# Branches merged into the delivery's checkout before it is built (<branch> or <branch>:theirs, see package.sh).
SHIP_WITH=${CYBERLANE_SHIP_WITH-}

ship_log() { printf '%s %s\n' "$(date +%H:%M:%S)" "$*" >&2; }
ship_die() { ship_log "ship: $*"; exit 1; }

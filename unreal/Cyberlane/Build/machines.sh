# Where the heavy work runs (sourced by remote.sh, ship/env.sh and the scripts beside them, not run).
#
# Everything that builds, imports, cooks or renders runs on "the build machine": this machine itself, or another one
# reached with ssh. Which one, and where its folders are, is local knowledge and not part of the repository: it is
# read from the first of these files that exists (KEY=value lines, see machines.env.example):
#   $CYBERLANE_MACHINES, <this folder>/machines.env (ignored by git), ${XDG_CONFIG_HOME:-~/.config}/cyberlane/machines.env
# A variable that is already set in the environment wins over the file.
#
#   CYBERLANE_BUILD_HOST     ssh name of the build machine; `local` (the default) builds on this machine
#   CYBERLANE_BUILD_ROOT     folder of the project copies there, absolute or below the home folder (cyberlane-build):
#                            <root>/Cyberlane is the main copy, <root>/copies/<name> a named one (CYBERLANE_COPY)
#   CYBERLANE_ENGINE_ROOT    Unreal Engine 5.8 there, absolute or below the home folder (<root>/UnrealEngine/5.8.3)
#   CYBERLANE_BUILD_PYTHON   Python there with Pillow, numpy and pygltflib for the model repack (python3)
#
# What this file gives the scripts:
#   BUILD_HOST, BUILD_ROOT, ENGINE_ROOT   the values above
#   ROOT_THERE, ENGINE_THERE   the two folders as the build machine's shell writes them (\$HOME/... when relative)
#   AT                         what rsync puts in front of a path below BUILD_ROOT: "<host>:" or this machine's home
#   on_host <command>          run one command line there (ssh, or here), from the home folder
#   on_host_script <script>    run a bash script there, given as one string; its commands read an empty standard input
_cyberlane_machines_file() {
  local f
  for f in "${CYBERLANE_MACHINES:-}" "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/machines.env" "${XDG_CONFIG_HOME:-$HOME/.config}/cyberlane/machines.env"; do
    [ -n "$f" ] && [ -f "$f" ] && { printf '%s\n' "$f"; return 0; }
  done
  return 1
}
if _cyberlane_machines=$(_cyberlane_machines_file); then
  while IFS= read -r _line || [ -n "$_line" ]; do
    case "$_line" in ''|'#'*) continue;; esac
    _key=${_line%%=*}; _value=${_line#*=}
    case "$_key" in *[!A-Za-z0-9_]*|'') continue;; esac
    _value=${_value#\"}; _value=${_value%\"}; _value=${_value#\'}; _value=${_value%\'}
    # Only what the environment has not set already.
    [ -n "${!_key+x}" ] || export "$_key=$_value"
  done <"$_cyberlane_machines"
fi
unset _line _key _value _cyberlane_machines

BUILD_HOST=${CYBERLANE_BUILD_HOST:-local}
BUILD_ROOT=${CYBERLANE_BUILD_ROOT:-cyberlane-build}
ENGINE_ROOT=${CYBERLANE_ENGINE_ROOT:-$BUILD_ROOT/UnrealEngine/5.8.3}
BUILD_PYTHON=${CYBERLANE_BUILD_PYTHON:-python3}
case "$BUILD_ROOT" in /*) ROOT_THERE=$BUILD_ROOT;; *) ROOT_THERE="\$HOME/$BUILD_ROOT";; esac
case "$ENGINE_ROOT" in /*) ENGINE_THERE=$ENGINE_ROOT;; *) ENGINE_THERE="\$HOME/$ENGINE_ROOT";; esac
# The script travels through standard input (a command line has a length limit) and is read to its end before its first
# line runs: with `bash -s` a command of the script that reads standard input would take the lines after it. The text
# has no single quote, so every login shell hands it to bash as it stands.
_cyberlane_run_stdin='script=$(cat); eval "$script" </dev/null'
if [ "$BUILD_HOST" = local ]; then
  case "$BUILD_ROOT" in /*) AT="";; *) AT="$HOME/";; esac
  on_host() { ( cd "$HOME" && bash -c "$1" ); }
  on_host_script() { ( cd "$HOME" && bash -c "$_cyberlane_run_stdin" <<<"$1" ); }
else
  AT="$BUILD_HOST:"
  on_host() { ssh -o BatchMode=yes "$BUILD_HOST" "$1"; }
  on_host_script() { ssh -o BatchMode=yes "$BUILD_HOST" "bash -c '$_cyberlane_run_stdin'" <<<"$1"; }
fi

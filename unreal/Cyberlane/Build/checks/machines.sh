#!/usr/bin/env bash
# Test of on_host_script (machines.sh), on this machine and through a stand-in for ssh; needs no build machine.
#
# usage: unreal/Cyberlane/Build/checks/machines.sh
# Prints one line per case; exit code 0 if all pass.
set -u
BUILD=$(cd "$(dirname "$0")/.." && pwd)
WORK=$(mktemp -d) || exit 1
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/bin" "$WORK/home"
: >"$WORK/machines.env"
# ssh as the far side sees it: options and host dropped, the rest joined with spaces and given to the login shell.
cat >"$WORK/bin/ssh" <<'SSH'
#!/usr/bin/env bash
while [ "${1:-}" = -o ]; do shift 2; done
shift
cd "$HOME" && exec "${LOGIN_SHELL:-sh}" -c "$*"
SSH
chmod +x "$WORK/bin/ssh"

FAILED=0
# run <host> <script>: on_host_script in a shell of its own, from a folder that is not the home folder
run() {
  printf '%s' "$2" >"$WORK/script"
  env HOME="$WORK/home" PATH="$WORK/bin:$PATH" CYBERLANE_MACHINES="$WORK/machines.env" CYBERLANE_BUILD_HOST="$1" \
    bash -c 'cd / && . "$1/machines.sh" && on_host_script "$(cat "$2")"' _ "$BUILD" "$WORK/script" </dev/null
}
check() { # name, expected output, expected exit code, host, script
  local got rc
  got=$(run "$4" "$5" 2>&1); rc=$?
  if [ "$got" = "$2" ] && [ $rc -eq "$3" ]; then echo "ok  $4: $1"; return; fi
  echo "FAILED  $4: $1"
  printf 'expected (%s): %s\ngot (%s): %s\n' "$3" "$2" "$rc" "$got" | sed 's/^/    | /'
  FAILED=1
}
LONG=$(head -c 300000 /dev/zero | tr '\0' '#')
for host in local far; do
  check "a command that reads standard input leaves the lines after it" $'before\n0\nafter' 0 "$host" $'echo before\ncat | wc -c\necho after'
  check "the exit code is the script's" "" 7 "$host" $'cat\nexit 7'
  check "the exit code is the last command's" "" 1 "$host" "false"
  check "the script starts in the home folder" "$WORK/home" 0 "$host" "pwd"
  check "quotes, dollars and backslashes arrive as written" "a'b \"c\" \$d \\e" 0 "$host" "x=\"a'b\"; printf '%s \"c\" \$d \\\\e' \"\$x\""
  check "a script longer than one argument may be" "end" 0 "$host" "$LONG"$'\necho end'
done
# The far side's login shell need not be a POSIX shell.
if command -v fish >/dev/null; then
  export LOGIN_SHELL=fish
  check "with fish as the login shell" $'before\nafter' 7 far $'echo before\ncat\necho after\nexit 7'
fi
exit $FAILED

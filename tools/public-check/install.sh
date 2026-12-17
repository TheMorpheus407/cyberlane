#!/usr/bin/env bash
# Installs the two hooks of tools/public-check into this clone (its git directory, so every worktree has them):
#   pre-commit   checks what is staged
#   pre-push     checks every file of each commit that is pushed
# Both also run tools/legacy-check (the TypeScript legacy only shrinks) where the checkout has it.
# usage: tools/public-check/install.sh [private list]
# The private list (names of the maintainers' machines, people and accounts; see README.md) is copied to
# <git directory>/public-check.local when a file is given. Run again at any time.
set -euo pipefail
cd "$(dirname "$0")/../.."
GIT_DIR=$(git rev-parse --git-common-dir)
HOOKS="$GIT_DIR/hooks"
mkdir -p "$HOOKS"

cat >"$HOOKS/pre-commit" <<'HOOK'
#!/usr/bin/env bash
# Installed by tools/public-check/install.sh: nothing of the private workshop enters this public repository,
# and the TypeScript legacy does not grow.
root=$(git rev-parse --show-toplevel)
rc=0
python3 "$root/tools/public-check/check.py" --staged || rc=1
if [ -f "$root/tools/legacy-check/check.py" ]; then python3 "$root/tools/legacy-check/check.py" --staged || rc=1; fi
exit $rc
HOOK

cat >"$HOOKS/pre-push" <<'HOOK'
#!/usr/bin/env bash
# Installed by tools/public-check/install.sh: every commit that is pushed is checked as a whole tree.
root=$(git rev-parse --show-toplevel)
zero=0000000000000000000000000000000000000000
rc=0
while read -r local_ref local_sha remote_ref remote_sha; do
  [ "$local_sha" = "$zero" ] && continue
  if [ "$remote_sha" = "$zero" ]; then revs=$(git rev-list "$local_sha" --not --remotes); else revs=$(git rev-list "$remote_sha..$local_sha"); fi
  for rev in $revs; do
    python3 "$root/tools/public-check/check.py" --tree "$rev" || { echo "public-check: commit $rev is refused" >&2; rc=1; }
    if [ -f "$root/tools/legacy-check/check.py" ]; then
      python3 "$root/tools/legacy-check/check.py" --tree "$rev" || { echo "legacy-check: commit $rev is refused" >&2; rc=1; }
    fi
  done
done
exit $rc
HOOK
chmod +x "$HOOKS/pre-commit" "$HOOKS/pre-push"
echo "hooks installed in $HOOKS"

if [ $# -ge 1 ]; then
  cp "$1" "$GIT_DIR/public-check.local"
  echo "private list installed: $GIT_DIR/public-check.local"
elif [ ! -f "$GIT_DIR/public-check.local" ]; then
  echo "no private list in $GIT_DIR/public-check.local: only the general rules are applied (README.md)"
fi

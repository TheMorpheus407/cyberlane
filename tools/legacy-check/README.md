# legacy-check: the TypeScript legacy only shrinks

Cyberlane began as a browser game in TypeScript. The game is now the C++ code in `native/` and `unreal/`; the old tree
stays in the repository only while the scene build and some tests still read it (see the folder table in the top
`README.md`), and it is retired piece by piece. `check.py` keeps it from growing back: nothing in it may be added or
changed, and the rest of the repository may not name it more often than it does today.

    tools/public-check/install.sh                 # once per clone: the hooks run this check next to public-check
    tools/legacy-check/check.py                   # every tracked file (what CI runs)
    tools/legacy-check/check.py --staged          # the index (the pre-commit hook)
    tools/legacy-check/check.py --tree <rev>      # one commit (the pre-push hook, for each pushed commit)
    tools/legacy-check/check.py <path>...         # the frozen-file rule for single files or folders
    tools/legacy-check/check.py --lower-ratchet   # record the counts that fell

## What is frozen

Every path under `packages/` and `port/`, every `package.json`, `package-lock.json` and `tsconfig*.json`, and every
file ending in `.ts .tsx .js .jsx .mjs .cjs .mts .cts` anywhere, such as the three scene scripts under
`unreal/Cyberlane/Build/` and the Node scripts of a few native tests. `frozen.txt` holds `sha256  path` for each of
them as they were when the check was added. A legacy file whose content differs from its line, or that has no line,
is refused. `frozen.txt` never gains lines.

## Deleting legacy files

Deleting is always allowed: a listed file that is gone passes. Delete the file, move what still needs it to the C++
side, and remove its line from `frozen.txt` in the same commit (a line left behind does no harm). When the deletion
also removes references elsewhere, lower the ratchet in that commit too.

## The ratchet

For each top-level folder outside the legacy set (`(root)` for the files at the top), `ratchet.json` holds two counts:

- `references`: lines of text files that match `packages/|[A-Za-z0-9_-]+\.(ts|tsx|mjs)\b`;
- `node-calls`: lines of `*.sh *.py *.ps1 *.cpp *.h` files that match
  `\bnpm (ci|run|install)\b|\bnpx\b|\bnode [^ ]+\.(ts|mjs|js)\b`.

A folder that `ratchet.json` does not name may have none. This folder is not counted. A higher count is refused; to
find the new line, `git diff` the folder or `git grep -nE '<expression>' -- <folder>`. A lower count passes and is
printed; `check.py --lower-ratchet` writes the lower numbers into `ratchet.json` (it never raises one). Commit that
with the change that lowered them, so the next change cannot spend the room.

## Exceptions

When a legacy file truly has to change before it can go (say, the scene build breaks without a fix), add a line to
`allow.txt`:

    <path><TAB><sha256 of the new content><TAB><reason>

The exception covers exactly that content: the next change to the file needs a new hash. Every line needs a reason
that says why the file cannot be deleted or replaced yet. `allow.txt` starts empty, and a line goes again when its
file is deleted. The ratchet has no exceptions: a new reference to the legacy means the work belongs on the C++ side.

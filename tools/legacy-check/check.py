#!/usr/bin/env python3
"""Fails when the TypeScript legacy grows: a frozen file changes, a new one appears, or the rest of the game names it
more often than before.

    tools/legacy-check/check.py                  every tracked file of the working tree (what CI runs)
    tools/legacy-check/check.py --staged         the index, as the next commit will hold it (the pre-commit hook)
    tools/legacy-check/check.py --tree <rev>     every file of a commit (the pre-push hook, for each pushed commit)
    tools/legacy-check/check.py <path>...        the frozen-file rule for the given files (the ratchet needs a whole tree)
    tools/legacy-check/check.py --lower-ratchet  the working tree check; then writes the lower counts to ratchet.json

The legacy set: every path under packages/ and port/, every package.json, package-lock.json and tsconfig*.json, and
every file ending in .ts .tsx .js .jsx .mjs .cjs .mts .cts anywhere.

1. Frozen files. `frozen.txt` lists `sha256  path` for every legacy file of the commit that added this check. A legacy
   file that is not listed, or whose content differs from its listed hash, is a finding, unless `allow.txt` holds
   `<path><TAB><sha256><TAB><reason>` with exactly its hash. A listed file that is gone is fine: deleting is the way out.
2. Ratchet. Per top-level folder outside the legacy set (files at the top count as `(root)`), the lines of text files
   that name the legacy (REFERENCE), and separately the lines of *.sh *.py *.ps1 *.cpp *.h files that call Node
   (NODE_CALL). `ratchet.json` holds the allowed counts; a folder it does not name is allowed none. A higher count is a
   finding; a lower one passes and is printed, and --lower-ratchet records it. This folder is not counted: it has to
   name the legacy to guard it.

`frozen.txt`, `ratchet.json` and `allow.txt` are read from the tree that is checked. A commit without `frozen.txt`
(from before this check) passes. Exit code 0: clean. 1: findings, one per line.
"""
import hashlib, json, os, re, subprocess, sys

HOME = "tools/legacy-check/"
FROZEN, RATCHET, ALLOW = HOME + "frozen.txt", HOME + "ratchet.json", HOME + "allow.txt"

LEGACY = re.compile(r"^(packages|port)/|(^|/)(package\.json|package-lock\.json|tsconfig[^/]*\.json)$"
                    r"|\.(ts|tsx|js|jsx|mjs|cjs|mts|cts)$")
# `packages/|[A-Za-z0-9_-]+\.(ts|tsx|mjs)\b` with the name shortened to its last character: the same lines match, and
# long runs of digits in data files no longer make the search quadratic.
REFERENCE = re.compile(r"packages/|[A-Za-z0-9_-]\.(ts|tsx|mjs)\b")
NODE_CALL = re.compile(r"\bnpm (ci|run|install)\b|\bnpx\b|\bnode [^ ]+\.(ts|mjs|js)\b")
SCRIPT = re.compile(r"\.(sh|py|ps1|cpp|h)$")
BINARY = re.compile(r"\.(glb|gltf|png|jpe?g|webp|ogg|mp3|wav|ttf|otf|woff2?|uasset|umap|xz|gz|zip|ico|pdf|bin|npz|npy"
                    r"|blend|fbx|obj|exr|hdr|ktx2?|psd|tga)$", re.I)
COUNTS = ("references", "node-calls")


def git(*args):
    return subprocess.run(["git", *args], capture_output=True, check=True).stdout


def blobs(listing, column):
    """(path, blob id) pairs from `git ls-files -s -z` (id in column 1) or `git ls-tree -r -z` (column 2); submodules
    are left out."""
    out = []
    for entry in listing.decode().split("\0"):
        if not entry:
            continue
        info, path = entry.split("\t", 1)
        fields = info.split()
        if fields[0] != "160000":
            out.append((path, fields[column]))
    return out


def read_blobs(pairs, wanted):
    """Contents of the blobs whose path `wanted` accepts, read through one `git cat-file --batch`."""
    pairs = [(p, b) for p, b in pairs if wanted(p)]
    proc = subprocess.run(["git", "cat-file", "--batch"], input="".join(b + "\n" for _, b in pairs).encode(),
                          capture_output=True, check=True)
    data, at, out = proc.stdout, 0, {}
    for path, _ in pairs:
        end = data.index(b"\n", at)
        size = int(data[at:end].split()[2])
        out[path] = data[end + 1:end + 1 + size]
        at = end + 1 + size + 1
    return out


def snapshot(mode, rev, paths):
    """The checked files as {path: content}, and whether the ratchet applies."""
    def wanted(p):
        return LEGACY.search(p) or not BINARY.search(p)
    if mode == "staged":
        return read_blobs(blobs(git("ls-files", "-s", "-z"), 1), wanted), True
    if mode == "tree":
        return read_blobs(blobs(git("ls-tree", "-r", "-z", rev), 2), wanted), True
    files, whole, expanded = {}, not paths, []
    for p in paths:  # a folder stands for every file below it
        if os.path.isdir(p):
            expanded += [os.path.join(d, f).replace(os.sep, "/") for d, _, names in os.walk(p)
                         if ".git" not in d.split(os.sep) for f in names]
        else:
            expanded.append(p)
    for p in expanded or [p for p in git("ls-files", "-z").decode().split("\0") if p]:
        if whole and not wanted(p):
            continue
        try:
            with open(p, "rb") as f:
                files[p] = f.read()
        except (IsADirectoryError, FileNotFoundError):
            pass  # deleted in the working tree, or a submodule
    for p in (FROZEN, RATCHET, ALLOW):  # the configuration comes from the working tree, tracked or not
        if p not in files and os.path.isfile(p):
            with open(p, "rb") as f:
                files[p] = f.read()
    return files, whole


def frozen_hashes(text):
    out = {}
    for line in text.splitlines():
        if line.strip():
            out[line[66:]] = line[:64]
    return out


def allowances(text, findings):
    out = set()
    for number, line in enumerate(text.splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        fields = line.split("\t")
        if len(fields) != 3 or not re.fullmatch(r"[0-9a-f]{64}", fields[1]) or not fields[2].strip():
            findings.append(f"{ALLOW}:{number}: [allow] needs <path><TAB><sha256><TAB><reason>: {line[:160]}")
            continue
        out.add((fields[0], fields[1]))
    return out


def count(files):
    """Lines naming the legacy and lines calling Node, per top-level folder, over the text files of a whole tree."""
    counts = {name: {} for name in COUNTS}
    for path, data in files.items():
        if LEGACY.search(path) or path.startswith(HOME) or b"\0" in data[:8192]:
            continue
        folder = path.split("/", 1)[0] if "/" in path else "(root)"
        text = data.decode("utf-8", errors="replace")
        for name, rx in (("references", REFERENCE), ("node-calls", NODE_CALL if SCRIPT.search(path) else None)):
            if rx and rx.search(text):  # most files name nothing; only those are read line by line
                n = sum(1 for line in text.split("\n") if rx.search(line))
                counts[name][folder] = counts[name].get(folder, 0) + n
    return counts


def main():
    args = sys.argv[1:]
    lower = "--lower-ratchet" in args
    args = [a for a in args if a != "--lower-ratchet"]
    mode, rev, paths = "work", None, []
    if args[:1] == ["--staged"]:
        mode = "staged"
    elif args[:1] == ["--tree"]:
        mode, rev = "tree", args[1]
    else:
        paths = args
    if lower and (mode != "work" or paths):
        print("legacy-check: --lower-ratchet works on the whole working tree only", file=sys.stderr)
        return 2
    root = git("rev-parse", "--show-toplevel").decode().strip()
    paths = [os.path.relpath(os.path.abspath(p), root).replace(os.sep, "/") for p in paths]
    os.chdir(root)

    files, whole = snapshot(mode, rev, paths)
    if FROZEN not in files:
        if mode == "tree":
            return 0  # a commit from before this check
        print(f"legacy-check: {FROZEN} is missing", file=sys.stderr)
        return 1
    frozen = frozen_hashes(files[FROZEN].decode())
    findings = []
    allowed = allowances(files.get(ALLOW, b"").decode(), findings)

    for path in sorted(files):
        if not LEGACY.search(path):
            continue
        digest = hashlib.sha256(files[path]).hexdigest()
        if frozen.get(path) == digest or (path, digest) in allowed:
            continue
        if path in frozen:
            findings.append(f"{path}: [frozen] changed; the legacy may only be deleted (sha256 {digest})")
        else:
            findings.append(f"{path}: [new-legacy] not part of the frozen legacy (sha256 {digest})")

    if whole:
        stored = json.loads(files[RATCHET]) if RATCHET in files else {}
        now = count(files)
        lowered, fell = {name: dict(stored.get(name, {})) for name in COUNTS}, False
        for name in COUNTS:
            for folder in sorted(set(stored.get(name, {})) | set(now[name])):
                before, after = stored.get(name, {}).get(folder, 0), now[name].get(folder, 0)
                if after > before:
                    findings.append(f"{folder}: [ratchet] {name}: {after} lines, {before} allowed")
                elif after < before:
                    print(f"legacy-check: {name} in {folder} fell from {before} to {after}"
                          + ("" if lower else "; --lower-ratchet records it"))
                    lowered[name][folder], fell = after, True
                    if not after:
                        del lowered[name][folder]
        if lower and fell:
            with open(RATCHET, "w", encoding="utf-8") as f:
                f.write(json.dumps(lowered, indent=2, sort_keys=True) + "\n")
            print(f"legacy-check: {RATCHET} lowered")

    for f in findings:
        print(f)
    if findings:
        print(f"legacy-check: {len(findings)} finding(s). The TypeScript legacy only shrinks: delete instead of "
              "changing it, and keep new code away from it (tools/legacy-check/README.md).", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

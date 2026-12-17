#!/usr/bin/env python3
"""Fails when something that belongs to the private workshop is about to enter this public repository.

    tools/public-check/check.py              every tracked file of the working tree (what CI and the pre-push hook run)
    tools/public-check/check.py --staged     what is staged for the next commit (the pre-commit hook)
    tools/public-check/check.py --tree <rev> every file of a commit (the pre-push hook, for each pushed commit)
    tools/public-check/check.py <path>...    the given files

Two lists are applied to every path and to every line:
  * the general list below: folders and files of the workshop (session proofs, needs notes, cost books, agent
    instructions), private network addresses, home directories, mail addresses, names of coding agents;
  * a private list, if there is one: one regular expression per line in `public-check.local` in the repository's git
    directory (shared by all worktrees) or in the file CYBERLANE_PUBLIC_CHECK_LOCAL names. It holds what cannot be
    written here without publishing it: the names of the maintainers' machines, people and accounts.
    `local.example` shows the form. The hooks say so when it is missing; CI runs the general list alone.

`allow.txt` lists the exceptions: `<path glob><TAB><regular expression>`; text the expression matches in a file the
glob matches is not judged. Exit code 0: clean. 1: findings, one per line as `path:line: [rule] text`.
"""
import fnmatch, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))

# Mirror the standalone artwork exclusions in .gitignore, even for forced additions and case variants.
STANDALONE_LOGO = re.compile(r"^art/models/operatives/volty/brand/|(?:^|/)higgsfield_(?:glyph|icon|logo)", re.I)

# Paths that never belong here.
PATH_RULES = [
    ("workshop-folder", r"(^|/)(trials|needs|proofs)/"),
    ("workshop-folder", r"^docs/(notes|review|look|research|balance)/|^docs/(decisions|production)\.md$"),
    ("workshop-folder", r"^port/(needs|status|prompts|unreal)/|^tmp/|(^|/)tmp/review/|^tools/(art|models|audio|ops|audit)/"),
    ("workshop-folder", r"^packages/client/shots/|^art/(brands|concepts|style-exploration)/|^art/world/(meshy7|concepts)/"),
    ("cost-book", r"(^|/)(credits|costs?)[^/]*\.jsonl$|kostenbuch|(^|/)provenance[^/]*\.jsonl$"),
    ("agent-instructions", r"(^|/)(CLAUDE|AGENTS|GEMINI)\.md$|(^|/)\.(claude|codex|cursor)/|\.brief\.md$|(^|/)briefs?/"),
    ("log", r"\.log$"),
    ("local-config", r"(^|/)machines\.env$|(^|/)public-check\.local$"),
]

# Lines that never belong here: (rule, expression, the plain bytes that are looked for in binary files or None).
# In a binary file the plain bytes are found first (fast) and the expression then judges the place.
LINE_RULES = [
    ("private-address", r"\b192\.168\.\d{1,3}\.\d{1,3}\b|\b192\.168\.\*", b"192.168."),
    ("home-directory", r"/home/(?!user\b|you\b|<)[A-Za-z0-9_.-]+/|C:\\Users\\(?!user\b|you\b|<|Public\b)[A-Za-z0-9_.-]+\\", b"/home/"),
    ("mail-address", r"\b[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,}\b", None),
    ("workshop-path", r"docs/unreal/modules/trials|\btrials/[a-z0-9]+-|port/(needs|status|prompts|unreal)\b|tmp/review"
                      r"|docs/(decisions|production)\.md|docs/(notes|review|look|research|balance)/|\bproofs/[a-z]", None),
    ("cost-book", r"credits[A-Za-z0-9_-]*\.jsonl|kostenbuch|costs\.jsonl", None),
    ("coding-agent", r"(?i)\bclaude\b|\bcodex\b|\banthropic\b|\bopenai\b|\bgemini\b|\bGPT[- ]?\d|\bAGENTS\.md\b", None),
    ("session", r"(?i)\b(session|agent)('s|s'|s)? (brief|briefing|prompt)\b|\bintegrator\b|\bworktree of the session\b", None),
    ("quote-of-a-person", r"(?i)\bowner\b[^\n\"]{0,40}\b20\d\d-\d\d-\d\d\b[^\n\"]{0,12}[\"\u201c\u201e]|\((the )?owner: [\"\u201c\u201e]"
                          r"|^\W*the owner: [\"\u201c\u201e]", None),
]

# Mail addresses that are fine: placeholders and the ones the licences of third-party code carry.
MAIL_OK = re.compile(r"@(example\.(com|org|net)|localhost|users\.noreply\.github\.com)\b|\b(git|ship|noreply|user|you|name)@", re.I)

BINARY = re.compile(r"\.(glb|png|jpe?g|webp|ogg|mp3|wav|ttf|otf|woff2?|uasset|umap|xz|gz|zip|ico|pdf|bin|npz|npy|blend)$", re.I)


def git(*args):
    return subprocess.run(["git", *args], capture_output=True, check=True).stdout


def private_rules():
    path = os.environ.get("CYBERLANE_PUBLIC_CHECK_LOCAL")
    if not path:
        try:
            common = git("rev-parse", "--git-common-dir").decode().strip()
            path = os.path.join(common, "public-check.local")
        except Exception:
            return [], None
    if not os.path.isfile(path):
        return [], path
    rules = []
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if line.startswith("="):  # a plain word, any case; these are also searched in binary files
            rules.append(("private", "(?i)" + re.escape(line[1:]), line[1:].lower().encode()))
        elif line.strip() and not line.startswith("#"):
            rules.append(("private", line, None))
    return rules, path


def allowances():
    out = []
    path = os.path.join(HERE, "allow.txt")
    if os.path.isfile(path):
        for line in open(path, encoding="utf-8"):
            line = line.rstrip("\n")
            if not line.strip() or line.startswith("#"):
                continue
            glob, _, expression = line.partition("\t")
            out.append((glob.strip(), re.compile(expression.strip())))
    return out


def main():
    args = sys.argv[1:]
    quiet_local = "--no-local-warning" in args
    args = [a for a in args if a != "--no-local-warning"]
    if args[:1] == ["--staged"]:
        paths = [p for p in git("diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z").decode().split("\0") if p]
        read = lambda p: git("show", ":" + p)
    elif args[:1] == ["--tree"]:
        rev = args[1]
        paths = [p for p in git("ls-tree", "-r", "--name-only", "-z", rev).decode().split("\0") if p]
        read = lambda p: git("show", rev + ":" + p)
    else:
        paths = []
        for a in args:  # a folder stands for every file below it
            if os.path.isdir(a):
                paths += [os.path.join(d, f) for d, dirs, files in os.walk(a) if ".git" not in d.split(os.sep) for f in files]
            else:
                paths.append(a)
        paths = [os.path.normpath(p) for p in paths] or [p for p in git("ls-files", "-z").decode().split("\0") if p]
        def read(p):
            with open(p, "rb") as f:
                return f.read()

    private, local_path = private_rules()
    if not private and not quiet_local:
        print(f"public-check: no private list ({local_path}); only the general rules are applied. "
              "Maintainers: tools/public-check/install.sh says where it comes from.", file=sys.stderr)
    line_rules = [(name, re.compile(expression), needle) for name, expression, needle in LINE_RULES + private]
    binary_rules = [(name, rx, needle) for name, rx, needle in line_rules if needle]
    path_rules = [(name, re.compile(expression)) for name, expression in PATH_RULES]
    path_rules += [(name, rx) for name, rx, _ in line_rules if name == "private"]
    allow = allowances()

    findings = []
    for p in paths:
        # Check the unfiltered path, including in directories with content exceptions.
        if STANDALONE_LOGO.search(os.path.relpath(p) if os.path.isabs(p) else p):
            findings.append(f"{p}: [standalone-logo] reserved for official builds")
        allowed_here = [rx for glob, rx in allow if fnmatch.fnmatchcase(p, glob)]
        cleaned_path = p
        for rx in allowed_here:
            cleaned_path = rx.sub("", cleaned_path)
        for name, rx in path_rules:
            if rx.search(cleaned_path):
                findings.append(f"{p}: [{name}] the path itself")
                break
        try:
            data = read(p)
        except (OSError, subprocess.CalledProcessError):
            continue  # deleted in the working tree, or a submodule
        if BINARY.search(p) or b"\0" in data[:8192]:
            lowered = data.lower()
            for name, rx, needle in binary_rules:
                at = lowered.find(needle)
                while at >= 0:
                    around = data[max(0, at - 40):at + 120].decode("latin-1")
                    for allowed in allowed_here:
                        around = allowed.sub("", around)
                    if rx.search(around):
                        findings.append(f"{p}: [{name}] in the binary: {around[30:110]!r}")
                        break
                    at = lowered.find(needle, at + 1)
            continue
        text = data.decode("utf-8", errors="replace")
        for number, line in enumerate(text.split("\n"), 1):
            judged = line
            for rx in allowed_here:
                judged = rx.sub("", judged)
            for name, rx, _ in line_rules:
                m = rx.search(judged)
                if not m:
                    continue
                if name == "mail-address" and all(MAIL_OK.search(x.group(0)) for x in rx.finditer(judged)):
                    continue
                findings.append(f"{p}:{number}: [{name}] {line.strip()[:160]}")
                break
    for f in findings:
        print(f)
    if findings:
        print(f"public-check: {len(findings)} finding(s). This repository is public: session proofs, needs notes, costs, "
              "machine and personal details belong to the private workshop repository.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

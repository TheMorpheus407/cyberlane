# public-check: this repository holds the game and nothing else

Cyberlane is developed in a private workshop: work sessions leave proofs, logs, notes on what they need, decisions,
cost records, and they know the machines they run on. None of that belongs in this repository. `check.py` refuses it
before it is committed or pushed.

    tools/public-check/install.sh          # once per clone: the pre-commit and the pre-push hook, both also run legacy-check
    tools/public-check/check.py            # every tracked file (what the pre-push hook and CI run)
    tools/public-check/check.py --staged   # what is staged (the pre-commit hook)
    tools/public-check/check.py <path>...  # single files or folders

## What it refuses

- **Folders and files of the workshop:** session proofs (`trials/`), needs notes (`needs/`), `proofs/`, the private
  document folders, cost and credit books, provenance ledgers, logs, instruction files and folders of coding
  agents, briefs, the local `machines.env`.
- **In any line:** private network addresses (192.168.x.y), home directories of real users, mail addresses other
  than placeholders, pointers into the workshop's folders, names of coding agents, session vocabulary, quotes of a
  person with a date.
- **The private list**, where it is installed: names of the maintainers' machines, people and accounts. It cannot be
  written here without publishing it, so it lives outside the tree, in the repository's git directory
  (`public-check.local`, shared by all worktrees; `local.example` shows the form). The hooks say so when it is
  missing. CI has only the general list.

## Exceptions

`allow.txt`: one line per exception, `<path glob><TAB><regular expression>`; what the expression matches in a file
the glob matches is not judged. Keep it short and say why in a comment above the line.

## When it stops you

Move the material where it belongs (the workshop's private repository), or rewrite the line so that it says what the
code does without the story around it: no person, no machine, no session. If the finding is wrong, add an exception
and say why.

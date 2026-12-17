#!/usr/bin/env python3
"""Part of port/check.sh: every record of a file must name all its fields, in order, in the CL_FIELDS that follows it.

usage: python3 port/check-fields.py <file below native/>
Prints one line per problem and exits with 1 if there is any; prints nothing and exits with 0 otherwise.

Why a script and not the compiler: reading from JSON, writing to JSON, comparison by contents and deep copies all walk
the list of CL_FIELDS. A field that the list leaves out is silently not read, not written and not compared, and
nothing fails to compile. A record is a `struct` whose members are all data (no methods); classes are not looked at.
The file is expected in the format of native/.clang-format (one member per line).
"""
import re
import sys

STRUCT = re.compile(r"^(\s*)struct\s+(\w+)(?:\s*:\s*(?:public\s+)?([\w:]+))?\s*\{\n(.*?)^\1\};", re.M | re.S)
MEMBER = re.compile(r"^\s+(?!using\b|static\b|friend\b|typedef\b)[\w:<>,\s\*&]+?[\s>&\*](\w+)(?:\s*=\s*[^;]+)?;\s*(?://.*)?$")
FIELDS = re.compile(r"\bCL_FIELDS(_EXTENDS)?\(\s*([^)]*)\)", re.S)


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def main(path):
    text = strip_comments(open(path, encoding="utf-8").read())
    declared = {}
    for match in FIELDS.finditer(text):
        names = [name.strip() for name in match.group(2).split(",") if name.strip()]
        if match.group(1):
            declared[names[0]] = (names[1], names[2:])
        else:
            declared[names[0]] = (None, names[1:])
    problems = []
    for match in STRUCT.finditer(text):
        name, base, body = match.group(2), match.group(3), match.group(4)
        if "(" in re.sub(r"=\s*[^;]*;", ";", body):
            continue  # has methods: a class written with `struct`, not a record
        if re.search(r"template\s*<[^;{}]*>\s*$", text[:match.start()]):
            continue  # a generic value written by hand: it has no JSON form and no field list
        members = [m.group(1) for line in body.split("\n") if (m := MEMBER.match(line))]
        line = text.count("\n", 0, match.start()) + 1
        if name not in declared:
            problems.append(f"{path}:{line}: record {name} has no CL_FIELDS({name}, ...) after it (guide: Types)")
            continue
        declared_base, listed = declared[name]
        if (base or "").split("::")[-1] != (declared_base or "").split("::")[-1]:
            problems.append(f"{path}:{line}: record {name} extends {base or 'nothing'}, but its field list says {declared_base or 'nothing'}"
                            f" (CL_FIELDS_EXTENDS({name}, <base>, ...) for a record with a base, CL_FIELDS otherwise)")
        if listed != members:
            missing = [m for m in members if m not in listed]
            extra = [m for m in listed if m not in members]
            detail = "; ".join(part for part in (f"missing: {', '.join(missing)}" if missing else "",
                                                 f"not a field: {', '.join(extra)}" if extra else "",
                                                 "" if missing or extra else "the order differs from the declaration") if part)
            problems.append(f"{path}:{line}: CL_FIELDS of {name} does not name its fields in order ({detail})")
    for problem in problems:
        print(problem)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))

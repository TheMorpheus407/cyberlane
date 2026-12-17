#!/usr/bin/env python3
"""Writes the frozen headers of the league's commands: native/league/cli/<name>.h declares `double <name>Main(argv)`.
usage: python3 port/league/clihead.py   (from the repository root). The header of cli/scripts.ts is written by hand
(it also declares runScripts, which search and yardstick call) and is left alone."""
import os

SRC = "packages/league/src/cli"
for name in sorted(f[:-3] for f in os.listdir(SRC) if f.endswith(".ts")):
    if name == "scripts": continue
    if os.path.exists(f"native/league/cli/{name}.h"): continue  # frozen; dose.h also declares what dose.ts exports
    path = f"native/league/cli/{name}.h"
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "w").write(
        f"// The command `{name}` of the league (packages/league/src/cli/{name}.ts): its `main`, started by native/league/cli/main.cpp\n"
        f"// with the arguments after the command's name.\n"
        f"#pragma once\n\n#include <string>\n\n#include \"base/base.h\"\n\nnamespace cl::league {{\n\n"
        f"/** Runs the command; the result is the exit code of the program. */\n"
        f"double {name}Main(base::Array<std::string> argv);\n\n}}  // namespace cl::league\n")
    print(path)

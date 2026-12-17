#!/usr/bin/env python3
"""Stage and verify the notices for the native game on both platforms."""

import argparse
from pathlib import Path
from zipfile import BadZipFile, ZipFile


# Keep the paths used in THIRD_PARTY_NOTICES.md. The shader notices are in that
# document itself. The browser's WebAssembly runtime is absent from both builds.
FILES = (
    "LICENSE",
    "LICENSING.md",
    "THIRD_PARTY_NOTICES.md",
    "native/third_party/lua/LICENSE",
    "native/third_party/fdlibm/LICENSE",
    "native/third_party/musl-math/COPYRIGHT",
    "art/ui/fonts/inter/LICENSE.txt",
    "art/ui/fonts/jetbrains-mono/OFL.txt",
    "art/ui/fonts/jetbrains-mono/AUTHORS.txt",
)


def read(path):
    if path.is_symlink() or not path.is_file() or not path.stat().st_size:
        raise SystemExit(f"Missing or invalid licence file: {path}")
    return path.read_bytes()


def verify(expected, actual, name):
    if actual != expected:
        raise SystemExit(f"Licence differs from source: {name}")
    print(f"Verified {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("files", "copy", "check", "check-zip"))
    parser.add_argument("tree", type=Path)
    parser.add_argument("package", type=Path, nargs="?")
    args = parser.parse_args()
    if args.action == "files" and args.package is not None:
        parser.error("files takes only the source tree")
    if args.action != "files" and args.package is None:
        parser.error(f"{args.action} requires a package path")

    sources = {name: read(args.tree / name) for name in FILES}
    if args.action == "files":
        print(*sources, sep="\n")
        return
    if args.action == "check-zip":
        with ZipFile(args.package) as archive:
            members = archive.namelist()
            for name, data in sources.items():
                member = f"Windows/Licenses/{name}"
                if members.count(member) != 1:
                    raise SystemExit(f"Missing or duplicate licence in ZIP: {member}")
                verify(data, archive.read(member), member)
        return

    # A link into the checkout would pass a byte comparison but break on delivery.
    dest = args.package / "Licenses"
    for name in sources:
        path = dest / name
        while path != args.package:
            if path.is_symlink():
                raise SystemExit(f"Unexpected link in licence path: {dest / name}")
            path = path.parent
    if args.action == "copy":
        for name, data in sources.items():
            path = dest / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    for name, data in sources.items():
        path = dest / name
        verify(data, read(path), path)


if __name__ == "__main__":
    try:
        main()
    except (OSError, BadZipFile) as error:
        raise SystemExit(f"Licence packaging failed: {error}") from error

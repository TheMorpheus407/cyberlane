# Translated tests

The tests of the TypeScript game are `node:test` files with `node:assert/strict`. Each is translated to one C++ file
at the path `port/manifest.json` gives it (`packages/sim/test/grid.test.ts` -> `native/tests/sim/grid.test.cpp`),
test support such as `helpers.ts` to a header and a body beside them. A translated test file keeps its tests, their
names, their order and every assertion one to one.

- How a test is written: `port/guide.md`, "Tests". The support is `native/base/test.h` (`CL_TEST`, `CL_TESTS` with
  `test::add` for tests made by statements at the top level, `test::equal` and the other assertions) and
  `native/base/testMain.cpp`; no test framework is used. The pattern is `sim/pathfind.test.cpp`.
- One program per test file: `<program>` runs all tests, `<program> <text>` or `--filter <text>` those whose name
  contains the text, `<program> --list` prints the names in the order they run. A crash names its test.
- That a file still is its original is held by machine in two places: `port/complete.py` (each kind of assertion as
  often as in the source, every test name character for character, as many places that make a test) and
  `port/check.sh` (the tests the program runs are those Node runs from the original, by name and in order:
  `port/oracle/testnames/`, written by `node port/oracle/testnames.ts <file.test.ts>...`). Whether an assertion
  compares the right things is a reader's part.
- Tests run from the repository root with `CL_CONTENT` set (CMake and `port/check.sh` do both).

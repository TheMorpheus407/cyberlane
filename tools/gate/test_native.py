"""python3 -m unittest discover -s tools/gate -p 'test_*.py'      (needs cmake, ninja and a C++ compiler)

native.sh against a build of three small tests, configured, compiled and run by the real CMake and CTest, so that what
the wrapper reads is what they print.
"""
import os, re, subprocess, tempfile, unittest

GATE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "native.sh")
BUILD = """#!/usr/bin/env bash
# stands in for native/build.sh: the same steps on the small project beside it
set -euo pipefail
cd "$(dirname "$0")"
echo "$*" >> arguments
[ ! -f lost ] || { echo "ssh: connection lost"; exit 255; }
cmake -S . -B out -G Ninja >configure.log 2>&1 || { cat configure.log; exit 1; }
BRC=0; cmake --build out -- -k 0 || BRC=$?
[ ! -f cut ] || { ctest --test-dir out -j 1 | sed '/2\\/3 Test/q' || true; echo "client_loop: send disconnect: Broken pipe"; exit 255; }
TRC=0; ctest --test-dir out --output-on-failure -j 3 || TRC=$?
[ $BRC -eq 0 ] && exit $TRC; exit $BRC
"""
PROJECT = """cmake_minimum_required(VERSION 3.24)
project(small LANGUAGES CXX)
enable_testing()
add_library(small small.cpp)
foreach(name base.one base.two sim.three)
  add_executable(t.${name} ${name}.cpp)
  set_target_properties(t.${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
  add_test(NAME ${name} COMMAND t.${name})
endforeach()
target_link_libraries(t.sim.three PRIVATE small)
"""
GOOD, BAD, BROKEN = "int main() { return 0; }\n", "int main() { return 1; }\n", "int main() { return nothing; }\n"


class NativeGate(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = self.tmp.name
        self.write("build.sh", BUILD)
        os.chmod(os.path.join(self.root, "build.sh"), 0o755)
        self.write("CMakeLists.txt", PROJECT)
        for name in ("base.one", "base.two", "sim.three"):
            self.write(name + ".cpp", GOOD)
        self.write("small.cpp", "int small() { return 0; }\n")

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, name, text):
        with open(os.path.join(self.root, name), "w") as f:
            f.write(text)

    def gate(self, *arguments):
        env = dict(os.environ, CYBERLANE_NATIVE_BUILD=os.path.join(self.root, "build.sh"))
        r = subprocess.run([GATE, "--logs", os.path.join(self.root, "logs"), *arguments], capture_output=True, text=True, env=env)
        points = [line for line in r.stdout.splitlines() if re.match(r"(not )?ok ", line)]
        if r.returncode != 2:
            self.assertEqual(r.stdout.splitlines()[0], "TAP version 13")
            self.assertEqual(r.stdout.splitlines()[-1], f"1..{len(points)}")
        return r.returncode, points, r

    def test_green_run_names_every_test(self):
        code, points, r = self.gate("--compiler", "clang", "--jobs", "2")
        self.assertEqual(code, 0, r.stdout)
        self.assertEqual(points, ["ok 1 - clang: build", "ok 2 - clang: base.one", "ok 3 - clang: base.two", "ok 4 - clang: sim.three"])
        self.assertIn("# clang: 3 tests, 0 failed", r.stdout)
        with open(os.path.join(self.root, "arguments")) as f:
            self.assertEqual(f.read(), "--compiler clang --jobs 2 all\n")

    def test_two_failures_are_both_named(self):
        self.write("base.one.cpp", BAD)
        self.write("sim.three.cpp", BAD)
        code, points, r = self.gate("--compiler", "gcc")
        self.assertEqual(code, 1)
        self.assertEqual(points, ["ok 1 - gcc: build", "not ok 2 - gcc: base.one", "ok 3 - gcc: base.two", "not ok 4 - gcc: sim.three"])

    def test_compiler_failure_is_the_builds(self):
        self.write("base.two.cpp", BROKEN)
        code, points, r = self.gate("--compiler", "clang")
        self.assertEqual(code, 1)
        self.assertEqual(points[0], "not ok 1 - clang: build")
        self.assertIn("ok 2 - clang: base.one", points)
        self.assertIn("not ok 3 - clang: base.two", points)
        self.assertRegex(r.stdout, r"#   .*error: .*nothing")
        with open(os.path.join(self.root, "logs", "clang.log")) as f:
            self.assertIn("nothing", f.read())

    def test_program_of_an_earlier_build_does_not_pass(self):
        self.assertEqual(self.gate("--compiler", "clang")[0], 0)
        self.write("base.two.cpp", BROKEN)
        code, points, r = self.gate("--compiler", "clang")
        self.assertEqual(code, 1)
        self.assertEqual(points, ["not ok 1 - clang: build", "ok 2 - clang: base.one", "not ok 3 - clang: base.two", "ok 4 - clang: sim.three"])

    def test_library_that_fails_leaves_no_test_to_trust(self):
        self.assertEqual(self.gate("--compiler", "clang")[0], 0)
        self.write("small.cpp", BROKEN)
        code, points, r = self.gate("--compiler", "clang")
        self.assertEqual(code, 1)
        self.assertEqual([p.startswith("not ok") for p in points], [True] * 4, r.stdout)

    def test_disabled_and_skipped_tests_do_not_fail_the_run(self):
        self.write("CMakeLists.txt", PROJECT + "set_tests_properties(base.two PROPERTIES DISABLED TRUE)\n"
                                               "set_tests_properties(sim.three PROPERTIES SKIP_RETURN_CODE 1)\n")
        self.write("sim.three.cpp", BAD)
        code, points, r = self.gate("--compiler", "clang")
        self.assertEqual(points, ["ok 1 - clang: build", "ok 2 - clang: base.one", "ok 3 - clang: base.two # SKIP", "ok 4 - clang: sim.three # SKIP"])
        self.assertEqual(code, 0, r.stdout)

    def test_run_cut_off_in_the_tests_is_not_the_builds_failure(self):
        self.write("cut", "")
        code, points, r = self.gate("--compiler", "clang")
        self.assertEqual(code, 1)
        self.assertEqual([p.split(" - ")[1] for p in points if p.startswith("ok")][0], "clang: build")
        self.assertEqual(len(points), 4, r.stdout)
        self.assertEqual(points[-1], "not ok 4 - clang: test run")
        self.assertIn("2 of 3 tests reported, exit code 255", r.stdout)

    def test_run_without_a_result_is_a_failure(self):
        self.write("lost", "")
        code, points, r = self.gate("--compiler", "clang", "--remote", "far")
        self.assertEqual((code, points), (1, ["not ok 1 - clang: build"]))
        with open(os.path.join(self.root, "arguments")) as f:
            self.assertEqual(f.read(), "--compiler clang --remote far all\n")

    def test_both_compilers_one_plan(self):
        code, points, r = self.gate()
        self.assertEqual(code, 0)
        self.assertEqual(len(points), 8)
        self.assertEqual(points[4], "ok 5 - gcc: build")

    def test_bad_arguments(self):
        for arguments in (["--compiler", "msvc"], ["--jobs", "0"], ["--remote", "-oProxyCommand=x"], ["--jobs"], ["--what", "x"]):
            code, points, r = self.gate(*arguments)
            self.assertEqual((code, points), (2, []), arguments)
            self.assertIn("usage: tools/gate/native.sh", r.stderr)


if __name__ == "__main__":
    unittest.main()

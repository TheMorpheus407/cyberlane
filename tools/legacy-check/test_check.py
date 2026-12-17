"""python3 -m unittest discover -s tools/legacy-check -p 'test_*.py'"""
import hashlib, json, os, subprocess, sys, tempfile, unittest

CHECK = os.path.join(os.path.dirname(os.path.abspath(__file__)), "check.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
FILES = {
    "packages/sim/src/index.ts": "export const speed = 3;\n",
    "port/oracle/shop.ts": "export {};\n",
    "package.json": "{}\n",
    "native/sim/speed.cpp": "// mirrors packages/sim/src/index.ts\nint speed = 3;\n",
    "docs/sim.md": "The speed comes from packages/sim.\nIt is three.\n",
    "README.md": "Cyberlane\n",
}


def sha(text):
    return hashlib.sha256(text.encode()).hexdigest()


class LegacyCheck(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = self.tmp.name
        self.git("init", "-q")
        for path, text in FILES.items():
            self.write(path, text)
        legacy = sorted(p for p in FILES if p.startswith(("packages/", "port/")) or p == "package.json")
        self.write("tools/legacy-check/frozen.txt", "".join(f"{sha(FILES[p])}  {p}\n" for p in legacy))
        self.write("tools/legacy-check/ratchet.json",
                   json.dumps({"references": {"docs": 1, "native": 1}, "node-calls": {}}))
        self.write("tools/legacy-check/allow.txt", "")
        self.commit()

    def tearDown(self):
        self.tmp.cleanup()

    def git(self, *args):
        return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", *args], cwd=self.root,
                              env=ENV, capture_output=True, text=True, check=True).stdout

    def write(self, path, text):
        os.makedirs(os.path.dirname(os.path.join(self.root, path)) or self.root, exist_ok=True)
        with open(os.path.join(self.root, path), "w", encoding="utf-8") as f:
            f.write(text)

    def commit(self):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "state")
        return self.git("rev-parse", "HEAD").strip()

    def check(self, *args):
        run = subprocess.run([sys.executable, CHECK, *args], cwd=self.root, env=ENV, capture_output=True, text=True)
        return run.returncode, run.stdout

    def test_clean_tree_passes_in_every_mode(self):
        self.assertEqual(self.check()[0], 0)
        self.assertEqual(self.check("--staged")[0], 0)
        self.assertEqual(self.check("--tree", "HEAD")[0], 0)

    def test_changed_legacy_file_fails_and_is_named(self):
        self.write("packages/sim/src/index.ts", "export const speed = 4;\n")
        code, out = self.check()
        self.assertEqual(code, 1)
        self.assertIn("packages/sim/src/index.ts: [frozen]", out)
        self.assertEqual(self.check("packages/sim")[0], 1)

    def test_deleted_legacy_file_passes(self):
        os.remove(os.path.join(self.root, "packages/sim/src/index.ts"))
        self.assertEqual(self.check()[0], 0)
        self.git("rm", "-q", "--cached", "packages/sim/src/index.ts")
        self.assertEqual(self.check("--staged")[0], 0)
        self.assertEqual(self.check("--tree", self.commit())[0], 0)

    def test_new_ts_file_outside_packages_fails(self):
        self.write("native/tool/run.ts", "console.log(1);\n")
        self.git("add", "native/tool/run.ts")
        code, out = self.check("--staged")
        self.assertEqual(code, 1)
        self.assertIn("native/tool/run.ts: [new-legacy]", out)

    def test_allowed_hash_passes(self):
        changed = "export const speed = 4;\n"
        self.write("packages/sim/src/index.ts", changed)
        self.write("tools/legacy-check/allow.txt", f"packages/sim/src/index.ts\t{sha(changed)}\tthe speed fix the scene build needs\n")
        self.assertEqual(self.check()[0], 0)
        self.write("packages/sim/src/index.ts", "export const speed = 5;\n")
        self.assertEqual(self.check()[0], 1)

    def test_allow_line_without_reason_fails(self):
        changed = "export const speed = 4;\n"
        self.write("packages/sim/src/index.ts", changed)
        self.write("tools/legacy-check/allow.txt", f"packages/sim/src/index.ts\t{sha(changed)}\t\n")
        code, out = self.check()
        self.assertEqual(code, 1)
        self.assertIn("[allow]", out)

    def test_ratchet_increase_fails(self):
        self.write("docs/more.md", "Run npm in packages/client.\n")
        self.git("add", "docs/more.md")
        code, out = self.check()
        self.assertEqual(code, 1)
        self.assertIn("docs: [ratchet] references: 2 lines, 1 allowed", out)
        self.write("docs/more.md", "")
        self.write("native/build.sh", "npx tsx run.ts\n")
        self.git("add", "native/build.sh")
        code, out = self.check()
        self.assertEqual(code, 1)
        self.assertIn("native: [ratchet] node-calls: 1 lines, 0 allowed", out)

    def test_ratchet_decrease_passes_and_lower_ratchet_lowers(self):
        self.write("docs/sim.md", "It is three.\n")
        self.write("README.md", "See packages/.\n")  # a rise elsewhere is never written down
        code, out = self.check()
        self.assertEqual(code, 1)
        self.assertIn("references in docs fell from 1 to 0", out)
        self.assertEqual(self.check("--lower-ratchet")[0], 1)
        with open(os.path.join(self.root, "tools/legacy-check/ratchet.json"), encoding="utf-8") as f:
            self.assertEqual(json.load(f), {"references": {"native": 1}, "node-calls": {}})
        self.write("README.md", "Cyberlane\n")
        self.assertEqual(self.check()[0], 0)

    def test_tree_reads_its_own_configuration(self):
        self.write("packages/sim/src/index.ts", "export const speed = 4;\n")
        changed = self.commit()
        self.git("rm", "-q", "-r", "tools/legacy-check")
        before_the_guard = self.commit()
        self.assertEqual(self.check("--tree", changed)[0], 1)
        self.assertEqual(self.check("--tree", before_the_guard)[0], 0)


if __name__ == "__main__":
    unittest.main()

// Writes down which tests Node runs from a TypeScript test file, by name and in order, so that the translated test
// program can be held against it (`<program> --list`, compared by port/check.sh). This is the check that sees tests
// made in loops; the counts of assertions and the names in the source are compared by port/complete.py.
//
//   node port/oracle/testnames.ts <file.test.ts>...     writes port/oracle/testnames/<module>/<path>.test.txt each
//                                                        (<module> as in native/: sim, protocol, script, bots, ...)
//
// One name per line; a test in a `describe` group is `group > name`. The files are committed: they change only when
// a test file of the TypeScript game changes.
import { spawnSync } from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { dirname } from "node:path";

const MODULE: Record<string, string> = { "script-host": "script", botclient: "bots" };
let failed = 0;
for (const tsFile of process.argv.slice(2)) {
  const m = /^packages\/([^/]+)\/test\/(.+)\.ts$/.exec(tsFile);
  if (!m) {
    process.stderr.write(`${tsFile}: not a file below packages/<package>/test\n`);
    failed++;
    continue;
  }
  const node = spawnSync(process.execPath, ["--test", "--test-reporter=tap", tsFile], { encoding: "utf8", maxBuffer: 1 << 28 });
  const names: string[] = [];
  const stack: string[] = [];
  const lines = node.stdout.split("\n");
  for (let i = 0; i < lines.length; i++) {
    const sub = /^( *)# Subtest: (.*)$/.exec(lines[i]);
    if (sub) {
      stack.length = sub[1].length / 4;
      stack.push(sub[2]);
      continue;
    }
    const done = /^( *)(?:not )?ok \d+ - /.exec(lines[i]);
    if (!done) continue;
    const depth = done[1].length / 4;
    let suite = false;
    for (let j = i + 1; j < lines.length && j < i + 8 && !/^ *(?:not )?ok \d+ - |# Subtest/.test(lines[j]); j++) if (/type: 'suite'/.test(lines[j])) suite = true;
    // The file itself is a subtest when node runs a file; a line at depth 0 with children is that wrapper.
    if (!suite && stack.length === depth + 1) names.push(stack.slice(0, depth + 1).join(" > "));
    stack.length = depth;
  }
  if (names.length === 0 || node.status !== 0) {
    process.stderr.write(`${tsFile}: node ran ${names.length} tests and ended with ${node.status}; nothing written\n`);
    failed++;
    continue;
  }
  const out = `port/oracle/testnames/${MODULE[m[1]] ?? m[1]}/${m[2]}.txt`;
  mkdirSync(dirname(out), { recursive: true });
  writeFileSync(out, names.join("\n") + "\n");
  process.stdout.write(`${out}: ${names.length} tests\n`);
}
process.exit(failed > 0 ? 1 : 0);

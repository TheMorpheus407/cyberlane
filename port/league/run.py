#!/usr/bin/env python3
"""Runs the cases of port/league/cases.json, with the TypeScript game or with the C++ program, and compares.

  python3 port/league/run.py record [case ...]        the TypeScript commands, into tmp/league/recorded/<case>/
  python3 port/league/run.py native <cl-league> [case ...]   the C++ program, into tmp/league/native/<case>/
  python3 port/league/run.py compare [case ...]       recorded against native; exit 1 if a case differs

Run from the repository root, on the build machine (a recording of all cases takes minutes there). A case's
directory holds `stdout.txt`, `code.txt` (the exit code) and whatever the command wrote into `{out}`.

record sets NODE_OPTIONS=--import=port/league/preload.ts: the math functions of the recording are V8's reference
forms on every Node (jsmath.ts), which is what native/third_party/fdlibm computes.

compare holds everything to the letter except what measures time or the machine, which it blanks on both sides:
  in JSON   the values of wallSeconds, cpuSeconds, packSeconds, luaSeconds, memoryPeakBytes, elapsedSeconds, elapsedSec,
            gameMinutesPerSecond, worstBuildDesc, worstBuildPrice (the hunt's slowest build), startedAt, finishedAt, maxTickMs, meanTickMs, worstMsPerCredit, workers
  in text   the speed of a match (`speed ... game minutes per second`, the column before `replay` of batch), a number in front of ` s`, ` ms`, ` min (`, `MB`, `game min/s`, the hunt's `elapsed=...m` and
            `in ... min`, and the lines of the hunt's report that carry dates, the duration and the tick cost
A JSON file that differs only in the order of keys inside its objects counts as same and is named (a record here
writes its fields in declared order, a JavaScript object in the order they were set). `commandHash` is blanked too: it hashes the text of the command log, and a script's command has its keys in the
order Lua set them there and in declared order here; the case `match-scripts` holds the commands themselves equal.
Journals (`*journal*`) are not compared: their lines are in the order the matches finished.
"""
import json, os, re, shutil, subprocess, sys

ROOT = os.getcwd()
CASES = json.load(open("port/league/cases.json"))["cases"]
BLANK_KEYS = "commandHash|gameMinutesPerSecond|worstBuildDesc|worstBuildPrice|wallSeconds|cpuSeconds|packSeconds|luaSeconds|memoryPeakBytes|elapsedSeconds|elapsedSec|startedAt|finishedAt|maxTickMs|meanTickMs|worstMsPerCredit|workers"


def chosen(names):
    known = {c["name"]: c for c in CASES}
    for n in names:
        if n not in known: sys.exit(f"unknown case {n}; cases: " + ", ".join(known))
    return [known[n] for n in names] if names else CASES


def run(case, side, program):
    out = os.path.join(ROOT, "tmp/league", side, case["name"])
    shutil.rmtree(out, ignore_errors=True); os.makedirs(out)
    args = [a.replace("{out}", out) for a in case["args"]]
    env = dict(os.environ, **case.get("env", {}))
    if side == "recorded":
        env["NODE_OPTIONS"] = "--import=" + os.path.join(ROOT, "port/league/preload.ts")
        cmd = ["node", os.path.join("packages/league/src", case["ts"])] + args
    else:
        env["CL_CONTENT"] = os.path.join(ROOT, "content")
        cmd = [program, case["command"]] + args
    done = subprocess.run(cmd, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    open(os.path.join(out, "stdout.txt"), "w").write(done.stdout)
    open(os.path.join(out, "stderr.txt"), "w").write(done.stderr)
    open(os.path.join(out, "code.txt"), "w").write(f"{done.returncode}\n")
    print(f"{side} {case['name']}: exit {done.returncode}, {len(done.stdout)} characters" + (f"; {done.stderr.strip().splitlines()[-1][:160]}" if done.returncode == 1 and done.stderr.strip() else ""), flush=True)


def blank(text, path):
    text = text.replace(os.path.join(ROOT, "tmp/league/recorded"), "<out>").replace(os.path.join(ROOT, "tmp/league/native"), "<out>")
    text = re.sub(r'"(' + BLANK_KEYS + r')":\s*("[^"]*"|-?[0-9.eE+-]+)', r'"\1":_', text)
    text = re.sub(r"-?\d+(\.\d+)?(e-?\d+)?( ?)(s|ms|MB|game min/s)\b", r"_\3\4", text)
    text = re.sub(r"\d+(\.\d+)? min \(", "_ min (", text)
    text = re.sub(r"elapsed=\d+(\.\d+)?m\b", "elapsed=_m", text)
    text = re.sub(r"\d+(\.\d+)? game minutes per second", "_ game minutes per second", text)
    text = re.sub(r"\(\d+ times real time\)", "(_ times real time)", text)
    text = re.sub(r"\d+\.\d( +replay (identical|DIVERGED))", r"_\1", text)
    text = re.sub(r"\bin \d+(\.\d+)? min\b", "in _ min", text)
    if path.endswith(".md"):
        text = "\n".join(line for line in text.split("\n") if not re.search(r"\*\*(Started|Finished|Duration|Max single tick|Mean tick|Worst ms/tick per Credit)\*\*", line))
    return text


def ordered(text):
    """The JSON of a file (or of each of its lines) with its keys sorted, as text; None if it is no JSON."""
    try: return json.dumps(json.loads(text.replace('":_', '":0')), sort_keys=True)
    except ValueError: pass
    try: return "\n".join(json.dumps(json.loads(line.replace('":_', '":0')), sort_keys=True) for line in text.split("\n") if line)
    except ValueError: return None


notes = []


def compare(case):
    a, b = (os.path.join(ROOT, "tmp/league", side, case["name"]) for side in ("recorded", "native"))
    if not os.path.isdir(a): return [f"not recorded (python3 port/league/run.py record {case['name']})"]
    if not os.path.isdir(b): return ["not run with the C++ program"]
    problems = []
    names = sorted({os.path.relpath(os.path.join(d, f), a) for d, _, fs in os.walk(a) for f in fs} | {os.path.relpath(os.path.join(d, f), b) for d, _, fs in os.walk(b) for f in fs})
    for name in names:
        if "journal" in name or name == "stderr.txt": continue
        pa, pb = os.path.join(a, name), os.path.join(b, name)
        if not os.path.isfile(pa) or not os.path.isfile(pb):
            problems.append(f"{name}: only in the {'recording' if os.path.isfile(pa) else 'C++ run'}"); continue
        ta, tb = blank(open(pa, errors="replace").read(), name), blank(open(pb, errors="replace").read(), name)
        if ta != tb and name.endswith((".json", ".jsonl")) and ordered(ta) is not None and ordered(ta) == ordered(tb):
            notes.append(f"{name}: same but for the order of keys"); continue
        if ta != tb:
            la, lb = ta.split("\n"), tb.split("\n")
            at = next((i for i in range(min(len(la), len(lb))) if la[i] != lb[i]), min(len(la), len(lb)))
            col = next((i for i in range(min(len(la[at]), len(lb[at]))) if la[at][i] != lb[at][i]), 0) if at < min(len(la), len(lb)) else 0
            problems.append(f"{name}: differs at line {at + 1}, column {col + 1}\n    TypeScript: {la[at][max(0, col - 60):col + 100] if at < len(la) else '(end)'}\n    C++:        {lb[at][max(0, col - 60):col + 100] if at < len(lb) else '(end)'}")
    return problems


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("record", "native", "compare"): sys.exit(__doc__)
    mode = sys.argv[1]
    if mode == "record":
        for c in chosen(sys.argv[2:]): run(c, "recorded", None)
    elif mode == "native":
        for c in chosen(sys.argv[3:]): run(c, "native", os.path.abspath(sys.argv[2]))
    else:
        bad = 0
        for c in chosen(sys.argv[2:]):
            notes.clear(); problems = compare(c)
            print(f"{c['name']}: " + ("same" if not problems else "DIFFERS") + (" (" + "; ".join(notes) + ")" if notes else ""))
            for p in problems: print("  " + p)
            bad += bool(problems)
        print(f"{bad} of {len(chosen(sys.argv[2:]))} cases differ")
        sys.exit(1 if bad else 0)


main()

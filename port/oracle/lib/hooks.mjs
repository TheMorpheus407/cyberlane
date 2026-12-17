// Module hooks of the oracle. They change nothing on disk: while a recorder or the explainer runs, the state hash of
// the rules core (packages/sim/src/systems/hashState.ts) is loaded with a tap, so that the same function that gives
// the hash can also give the list of the fields it fed, each with the expression it was read from.
//
// The tap is off unless globalThis.__oracleTap.on is set; off, the hash is computed exactly as without the hooks.

const TARGET = "/packages/sim/src/systems/hashState.ts";

const PRELUDE =
  "const __tap = (globalThis.__oracleTap ??= { on: false, out: [] });" +
  "function __wrap(h) { return {" +
  " num(v, l) { if (__tap.on) __tap.out.push(l, 'num', v); h.num(v); }," +
  " int(v, l) { if (__tap.on) __tap.out.push(l, 'int', v); h.int(v); }," +
  " bool(v, l) { if (__tap.on) __tap.out.push(l, 'bool', v); h.bool(v); }," +
  " str(v, l) { if (__tap.on) __tap.out.push(l, 'str', v); h.str(v); }," +
  " digest() { return h.digest(); } }; } ";

/** Adds the source text of the argument as a second argument to every `h.int(...)`, `h.num(...)`, `h.bool(...)`, `h.str(...)`. */
export function labelHashCalls(source) {
  let out = "";
  let at = 0;
  let calls = 0;
  const re = /\bh\.(int|num|bool|str)\(/g;
  for (let m = re.exec(source); m !== null; m = re.exec(source)) {
    const open = m.index + m[0].length;
    let depth = 1;
    let i = open;
    for (; i < source.length && depth > 0; i++) {
      const ch = source[i];
      if (ch === "(") depth++;
      else if (ch === ")") depth--;
      else if (ch === '"' || ch === "'" || ch === "`") {
        for (i++; i < source.length && source[i] !== ch; i++) if (source[i] === "\\") i++;
      }
    }
    if (depth !== 0) throw new Error("oracle hooks: unbalanced call in hashState.ts");
    const arg = source.slice(open, i - 1);
    if (arg.includes("\n")) throw new Error("oracle hooks: a hash call spans lines; the tap keeps line numbers and cannot label it");
    out += source.slice(at, open) + arg + ", " + JSON.stringify(arg.trim()) + ")";
    at = i;
    re.lastIndex = i;
    calls++;
  }
  return { source: out + source.slice(at), calls };
}

export async function load(url, context, nextLoad) {
  const result = await nextLoad(url, context);
  if (!url.endsWith(TARGET)) return result;
  const text = typeof result.source === "string" ? result.source : Buffer.from(result.source).toString("utf8");
  const made = "const h = createHasher();";
  if (text.split(made).length !== 2) throw new Error("oracle hooks: hashState.ts no longer creates its hasher in one place; adapt port/oracle/lib/hooks.mjs");
  const labelled = labelHashCalls(text.replace(made, "const h = __wrap(createHasher());"));
  if (labelled.calls < 100) throw new Error("oracle hooks: found only " + labelled.calls + " hash calls in hashState.ts");
  // The prelude goes in front of the first line without a line break, so that line numbers stay what they are.
  return { ...result, source: PRELUDE + labelled.source };
}

// Minimal command line parsing: --name value pairs and bare flags.

export interface Args {
  options: Record<string, string>;
  positional: string[];
}

// Options that never take a value.
const FLAGS = new Set(["no-log", "verify", "markdown", "check", "verbose", "district", "augments", "dodging", "help", "no-confirm", "alone", "off", "write", "script-play", "table-only"]);

export function parseArgs(argv: string[]): Args {
  const options: Record<string, string> = {};
  const positional: string[] = [];
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a.startsWith("--")) {
      const eq = a.indexOf("=");
      if (eq > 0) {
        options[a.slice(2, eq)] = a.slice(eq + 1);
      } else if (!FLAGS.has(a.slice(2)) && i + 1 < argv.length && !argv[i + 1].startsWith("--")) {
        options[a.slice(2)] = argv[++i];
      } else {
        options[a.slice(2)] = "true";
      }
    } else {
      positional.push(a);
    }
  }
  return { options, positional };
}

export function intOption(args: Args, name: string, fallback: number): number {
  const raw = args.options[name];
  if (raw === undefined) return fallback;
  const n = Number(raw);
  if (!Number.isInteger(n)) throw new Error(`--${name} must be an integer, got "${raw}"`);
  return n;
}

/** "1-10", "3", or "1,4,9" to a list of seeds. */
export function seedList(spec: string): number[] {
  const out: number[] = [];
  for (const part of spec.split(",")) {
    const range = part.split("-");
    const from = Number(range[0]);
    const to = range.length > 1 ? Number(range[1]) : from;
    if (!Number.isInteger(from) || !Number.isInteger(to) || to < from) throw new Error(`invalid seed list "${spec}"`);
    for (let s = from; s <= to; s++) out.push(s);
  }
  return out;
}

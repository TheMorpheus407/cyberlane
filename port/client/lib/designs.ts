// Which files of the browser client each design of the Unreal modules (docs/unreal/modules/**.md) and each header of
// the seam (native/client/view/) names. A design names its references as `G/luxFx/castFx.ts:120`, as a list that
// carries its directory on (`W/plates/brushPlan.ts`, `curb.ts`, `commercial.ts`), as a directory (`C/shop/*`), or as
// a bare `castFx.ts` inside a sheet whose reference directory is said at its top; all of these are understood here.
// A file named by itself counts as covered; a file only inside a named directory is reported apart.

import type { Source } from "./analyse.ts";

/** The prefixes the designs define at their top (docs/unreal/modules/*.md, line 3 and the like). */
const PREFIX: Record<string, string> = {
  C: "packages/client/src/",
  G: "packages/client/src/game/",
  W: "packages/client/src/game/world/",
  A: "packages/client/src/audio/",
  L: "packages/client/src/", // the same path in a variant of the client that is not in this tree
  Q: "packages/client/src/", // the same path in a variant of the client that is not in this tree
};

const FILE = /(?:\b([CGAWLQ])\/)?((?:[\w.-]+\/)*[\w.-]+\.(?:ts|css|json))\b/g;
const DIR = /\b([CGAWLQ])\/((?:[\w-]+\/)+)(?:\*[\w.*]*)?/g;

export interface Mentions {
  /** client file -> the documents that name it by itself. */
  named: Map<string, Set<string>>;
  /** client file -> the documents that name a directory it is in (and not the file). */
  inDir: Map<string, Set<string>>;
  docs: string[];
}

export function designMentions(src: Source, clientFiles: string[]): Mentions {
  const docs = [...src.list("docs/unreal/modules/"), ...src.list("native/client/view/")].filter((p) => p.endsWith(".md") || p.endsWith(".h"));
  const named = new Map<string, Set<string>>();
  const inDir = new Map<string, Set<string>>();
  const bySuffix = (tail: string) => clientFiles.filter((f) => f === tail || f.endsWith("/" + tail));
  const mark = (into: Map<string, Set<string>>, file: string, doc: string) => {
    let s = into.get(file);
    if (!s) into.set(file, (s = new Set()));
    s.add(doc);
  };
  for (const doc of docs) {
    const text = src.read(doc);
    // A sheet of one kit refers to its kit's directory with bare names (docs/unreal/modules/fx/lux.md: G/luxFx/).
    const kit = /\/fx\/(\w+)\.md$/.exec(doc);
    const home = kit && kit[1] !== "shared" ? `packages/client/src/game/${kit[1]}Fx/` : null;
    for (const line of text.split("\n")) {
      // The directory a list on this line is in: `W/buildings/layout.ts`, `dimensions.ts`, ... carry it on.
      let carried: string | null = null;
      for (const m of line.matchAll(FILE)) {
        const [, prefix, tail] = m;
        let hits: string[] = [];
        if (prefix) {
          const p = PREFIX[prefix] + tail;
          if (clientFiles.includes(p)) hits = [p];
          carried = p.slice(0, p.lastIndexOf("/") + 1);
        } else if (tail.startsWith("packages/client/")) {
          if (clientFiles.includes(tail)) hits = [tail];
          carried = tail.slice(0, tail.lastIndexOf("/") + 1);
        } else if (tail.startsWith("packages/") || tail.startsWith("content/") || tail.startsWith("art/") || tail.startsWith("native/") || tail.startsWith("unreal/")) {
          carried = null;
          continue;
        } else {
          const before = line.slice(Math.max(0, (m.index ?? 0) - 4), m.index ?? 0);
          const inList = carried !== null && /,\s*`?$|and `?$/.test(before);
          if (inList && clientFiles.includes(carried + tail)) hits = [carried + tail];
          else {
            hits = bySuffix(tail);
            if (hits.length > 1 && home) {
              const inHome = hits.filter((h) => h.startsWith(home));
              if (inHome.length > 0) hits = inHome;
            }
            if (hits.length > 1) {
              // A bare name that several directories have: the one in game/ or src/ directly is meant, if there is one.
              const top = hits.filter((h) => h === `packages/client/src/game/${tail}` || h === `packages/client/src/${tail}`);
              if (top.length === 1) hits = top;
            }
            if (hits.length === 1 && tail.includes("/")) carried = hits[0].slice(0, hits[0].lastIndexOf("/") + 1);
          }
        }
        for (const h of hits) mark(named, h, doc);
      }
      for (const m of line.matchAll(DIR)) {
        const dir = PREFIX[m[1]] + m[2];
        if (dir === "packages/client/src/game/" || dir === "packages/client/src/") continue; // a prefix spelt out, not a reference
        for (const f of clientFiles) if (f.startsWith(dir)) mark(inDir, f, doc);
      }
    }
  }
  for (const [f, docsOf] of inDir) {
    const own = named.get(f);
    if (own) for (const d of own) docsOf.delete(d);
    if (docsOf.size === 0) inDir.delete(f);
  }
  return { named, inDir, docs };
}

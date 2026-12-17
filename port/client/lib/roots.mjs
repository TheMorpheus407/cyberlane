// Module hooks of the client's oracle: where the TypeScript game is read from. Nothing on disk changes.
//
// `@cyberlane/<package>` is the package of the tree this tool runs on, not the one node_modules happens to link
// (a worktree's node_modules is the main checkout's, whose packages are another branch's). `@client/<path>` is
// packages/client/src/<path>. The tree is the repository root, or CL_TS_ROOT: a directory that holds `packages/`
// of another branch (`git archive next packages content | tar -x -C tmp/ref/next`), so that the client of `next`
// can be recorded while `port` still carries the older one.
import { readFileSync } from "node:fs";
import { dirname, join, resolve as resolvePath } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const REPO = resolvePath(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");
const ROOT = process.env.CL_TS_ROOT ? resolvePath(process.env.CL_TS_ROOT) : REPO;
const exportsOf = new Map();

function packageFile(pkg, sub) {
  let map = exportsOf.get(pkg);
  if (!map) {
    map = JSON.parse(readFileSync(join(ROOT, "packages", pkg, "package.json"), "utf8")).exports ?? { ".": "./src/index.ts" };
    exportsOf.set(pkg, map);
  }
  const target = map[sub ? `./${sub}` : "."];
  if (!target) throw new Error(`@cyberlane/${pkg} exports no "${sub}"`);
  return join(ROOT, "packages", pkg, target);
}

export async function resolve(specifier, context, next) {
  if (specifier.startsWith("@cyberlane/")) {
    const [, pkg, ...rest] = specifier.split("/");
    return { url: pathToFileURL(packageFile(pkg, rest.join("/"))).href, shortCircuit: true };
  }
  if (specifier.startsWith("@client/")) {
    return { url: pathToFileURL(join(ROOT, "packages", "client", "src", specifier.slice("@client/".length))).href, shortCircuit: true };
  }
  if (specifier.startsWith("@tree/")) {
    return { url: pathToFileURL(join(ROOT, specifier.slice("@tree/".length))).href, shortCircuit: true };
  }
  return next(specifier, context);
}

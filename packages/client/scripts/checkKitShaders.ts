// Compiles the fragment shaders of every effects kit's own pools (`heroFx/registry.ts`) with glslangValidator,
// so a shader error shows in seconds instead of as a shape that is silently missing from a capture.
//   node packages/client/scripts/checkKitShaders.ts [out dir]      exit code 1 when a shader does not compile
import { spawnSync } from "node:child_process";
import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { HERO_FX_KITS } from "../src/game/heroFx/registry.ts";

/** What three.js puts in front of a ShaderMaterial's fragment shader under WebGL 2. */
const PREFIX = `#version 300 es
precision highp float;
precision highp int;
#define varying in
layout(location = 0) out highp vec4 pc_fragColor;
#define gl_FragColor pc_fragColor
#define texture2D texture
`;

const out = process.argv[2] ?? "tmp/remote-out/kit-shaders";
mkdirSync(out, { recursive: true });
let failed = 0;
for (const [figure, kit] of Object.entries(HERO_FX_KITS)) {
  for (const [pool, spec] of Object.entries(kit.pools)) {
    const file = join(out, `${figure}_${pool.replace(/[^a-z0-9]+/gi, "_")}.frag`);
    writeFileSync(file, PREFIX + spec.fragment.replace(/#include <[a-z_]+>/g, ""));
    const run = spawnSync("glslangValidator", [file], { encoding: "utf8" });
    const ok = run.status === 0;
    if (!ok) failed++;
    console.log(`${ok ? "ok  " : "FAIL"} ${figure} ${pool}`);
    if (!ok) console.log(run.stdout.trim() || run.stderr.trim() || String(run.error));
  }
}
process.exit(failed ? 1 : 0);

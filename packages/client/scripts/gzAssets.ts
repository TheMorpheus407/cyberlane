// Compatibility for the source's existing ?gz imports. These now produce ordinary GLB URLs.
// delivery.ts creates the same negotiated HTTP sidecars for world assets and all other files.
import { readFileSync } from "node:fs";
import { basename } from "node:path";
import type { Plugin } from "vite";

const SUFFIX = "?gz";

export function gzAssetsPlugin(): Plugin {
  let build = false;
  return {
    name: "cyberlane-gz-assets",
    enforce: "pre",
    configResolved(config) {
      build = config.command === "build";
    },
    async resolveId(source, importer) {
      if (!source.endsWith(SUFFIX)) return null;
      const r = await this.resolve(source.slice(0, -SUFFIX.length), importer, { skipSelf: true });
      return r ? `${r.id}${SUFFIX}` : null;
    },
    load(id) {
      if (!id.endsWith(SUFFIX)) return null;
      const file = id.slice(0, -SUFFIX.length);
      if (!build) return `export default ${JSON.stringify(`/@fs${file}`)};`;
      const ref = this.emitFile({ type: "asset", name: basename(file), source: readFileSync(file) });
      return `export default import.meta.ROLLUP_FILE_URL_${ref};`;
    },
  };
}

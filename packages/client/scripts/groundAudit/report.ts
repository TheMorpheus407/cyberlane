// The ground audit as a table: every placed object of a map that breaks a tolerance, or with --counts the number of
// findings per piece and rule (the form of the open list in test/groundAudit.test.ts).
//
//   node packages/client/scripts/groundAudit/report.ts [district|backstreet] [--counts | --boxes]
import { auditMap, findingCounts } from "./audit.ts";
import { violations } from "../../src/game/world/groundAudit/tolerances.ts";

const maps = process.argv.slice(2).filter(a => !a.startsWith("--")) as ("district" | "backstreet")[];
for (const id of maps.length ? maps : (["district", "backstreet"] as const)) {
  const measures = auditMap(id);
  if (process.argv.includes("--counts")) {
    console.log(`${id}: ${JSON.stringify(findingCounts(measures), null, 2)},`);
    continue;
  }
  // The drawn boxes of the architecture, for the wash-out measurement on the stills (worldSurvey/washout.py).
  if (process.argv.includes("--boxes")) {
    console.log(JSON.stringify(measures.filter(m => m.family === "building" || m.family === "lower").map(m => ({ name: m.name, model: m.model, ...m.box }))));
    continue;
  }
  console.log(`## ${id}: ${measures.length} placed objects`);
  for (const m of measures) {
    const found = violations(m);
    if (found.length) console.log(`${m.label} | ${m.model} | ${found.map(v => v.text).join("; ")}`);
  }
}

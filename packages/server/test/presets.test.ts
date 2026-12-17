// Build-order presets over the account interface: only the signed-in account's own, checked before stored.
import assert from "node:assert/strict";
import { test } from "node:test";
import { PRESET_FORMAT, PRESET_LIMITS } from "@cyberlane/protocol";
import { Browser, startAccountServer } from "./accountHelpers.ts";

/** As the build of 2026-11-23 afternoon posted it: no format number (format 1). */
const LIBRARY = {
  presets: [{ id: "p1", name: "Carry", figure: null, steps: ["stat:weapon:up", "add:needle", "prog:needle:proc:up"] }],
  chosen: { sudo: "p1" },
};
const STORED = { version: 1, ...LIBRARY };
const EMPTY = { version: PRESET_FORMAT, presets: [], chosen: {} };

test("http presets: guests are refused, an account reads and replaces its own library", async () => {
  const { server } = await startAccountServer();
  try {
    const a = new Browser(server);
    const b = new Browser(server);
    assert.equal((await a.get("/api/account/presets")).status, 401);
    assert.equal((await a.post("/api/account/presets", { library: LIBRARY })).status, 401);
    await a.register();
    await b.register();
    assert.deepEqual((await a.get("/api/account/presets")).body, EMPTY);
    const saved = await a.post("/api/account/presets", { library: LIBRARY });
    assert.equal(saved.status, 200);
    assert.deepEqual(saved.body, STORED, "an old client's library is kept and read back as format 1, for the client to migrate");
    assert.deepEqual((await a.get("/api/account/presets")).body, STORED);
    assert.deepEqual((await b.get("/api/account/presets")).body, EMPTY, "another account's library is its own");
    assert.equal((await a.post("/api/account/presets", { library: LIBRARY }, { origin: "https://evil.test" })).status, 403);
    assert.deepEqual(((await a.get("/api/account/export")).body.buildPresets), STORED);
    // The migrated library a current client sends back is stored as it is; a format this server does not know is refused.
    const migrated = { version: PRESET_FORMAT, presets: [{ ...LIBRARY.presets[0], steps: ["stat:weapon:up", "add:needle:needle", "prog:needle:proc:up"] }], chosen: { sudo: "p1" } };
    assert.deepEqual((await a.post("/api/account/presets", { library: migrated })).body, migrated);
    assert.equal((await a.post("/api/account/presets", { library: { ...migrated, version: PRESET_FORMAT + 1 } })).status, 400);
    assert.deepEqual((await a.get("/api/account/presets")).body, migrated);
  } finally {
    await server.close();
  }
});

test("http presets: a library out of shape or over a limit is refused and the stored one stays", async () => {
  const { server } = await startAccountServer();
  try {
    const a = new Browser(server);
    await a.register();
    assert.equal((await a.post("/api/account/presets", { library: LIBRARY })).status, 200);
    const tooMany = { presets: Array.from({ length: PRESET_LIMITS.presets + 1 }, (_, i) => ({ id: `p${i}`, name: "x", figure: null, steps: [] })), chosen: {} };
    const tooLong = { presets: [{ id: "p1", name: "x", figure: null, steps: Array.from({ length: PRESET_LIMITS.steps + 1 }, () => "stat:weapon:up") }], chosen: {} };
    for (const library of [undefined, "x", tooMany, tooLong, { presets: [{ id: "p1", name: "<b>", figure: "nobody", steps: [] }] }, { presets: [{ id: "p1", name: "x", figure: null, steps: ["drop table"] }] }]) {
      const r = await a.post("/api/account/presets", { library });
      assert.equal(r.status, 400);
      assert.equal(r.body.error, "badRequest");
    }
    assert.deepEqual((await a.get("/api/account/presets")).body, STORED);
  } finally {
    await server.close();
  }
});

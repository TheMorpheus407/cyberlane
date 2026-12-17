// The Uplink every Operative holds without buying it (content/balance.json, `innateUplink`), as a script meets
// it: it is in no build, the helper library finds it through the balance data, knows when it is ready, and takes
// the script home with it.
import assert from "node:assert/strict";
import { test } from "node:test";
import { buildPlayerView, submitCommand } from "@cyberlane/sim";
import { operative, place, run, scene } from "../../sim/test/helpers.ts";
import { hostFor } from "./helpers.ts";

const HARNESS = `local function T(name, fn) local ok, err = pcall(fn) print((ok and "ok " or "FAIL ") .. name .. (ok and "" or (" :: " .. tostring(err)))) end`;

test("innate Uplink in a script: found through the balance data, ready when charged, and the way home", async () => {
  const s = scene({ uplink: true });
  const me = operative(s, 0);
  place(s, me, 37.5, 20);
  place(s, operative(s, 1), 8, 24);
  place(s, operative(s, 2), 74, 16);
  place(s, operative(s, 3), 74, 24);
  // Forty seconds for its first charge.
  run(s, 40 * 30 + 3);
  const log: string[] = [];
  const host = await hostFor(
    s,
    0,
    `
    local retreat = require("cyberlane.retreat")
    local resources = require("cyberlane.resources")
    local track = require("cyberlane.track")
    local cl = require("cyberlane")
    ${HARNESS}
    local tracker = track.new(cl.init)
    local n = 0
    local states = {}
    function on_window(view)
      n = n + 1
      tracker:update(view)
      if n == 1 then
        T("retreat.innate_uplink", function()
          assert(retreat.innate_uplink() == "uplink")
          assert(#view.self.build.programs == 0, "it is in nobody's build")
          assert(cl.program("uplink") == nil, "so the build has no definition of it")
          assert(retreat.uplink(view) == "uplink", "and retreat.uplink finds it all the same")
          assert(resources.state(view, "uplink").charges == 1)
          assert(resources.affordable(view, "uplink") and resources.ready(view, "uplink"), "its cost is read from the balance data")
          assert(retreat.can_uplink(view, tracker) == true)
        end)
      end
      states[#states + 1] = retreat.go_home(view, tracker)
    end
  `,
    { log },
  );
  let channelled = 0;
  for (let w = 0; w < 70; w++) {
    const view = buildPlayerView(s.ctx, s.world, 0);
    if (view.self.casting?.kind === "channel") channelled++;
    for (const cmd of host.onWindow(view).commands) submitCommand(s.ctx, s.world, 0, cmd);
    run(s, 3);
  }
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  assert.deepEqual(log.filter((l) => !l.startsWith("ok ")), []);
  assert.equal(log.length, 1);
  // Four seconds of channel are forty windows of three ticks.
  assert.ok(channelled >= 36 && channelled <= 42, `windows spent channelling: ${channelled}`);
  assert.ok(Math.abs(me.x - 37.5) > 20, `at its base after the channel: x = ${me.x}`);
});

test("innate Uplink in a script: where the switch is off there is none, and an Uplink has to be in the build", async () => {
  const s = scene();
  const log: string[] = [];
  const host = await hostFor(
    s,
    0,
    `
    local retreat = require("cyberlane.retreat")
    ${HARNESS}
    function on_window(view)
      T("no innate Uplink", function()
        assert(retreat.innate_uplink() == nil)
        assert(retreat.uplink(view) == nil)
        assert(#view.self.programs == 0)
      end)
    end
  `,
    { log },
  );
  host.onWindow(buildPlayerView(s.ctx, s.world, 0));
  assert.equal(host.haltReason, null, host.haltReason?.detail);
  assert.deepEqual(log, ["ok no innate Uplink"]);
});

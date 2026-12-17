// Keep the server's Node and WebSocket types out of the league's TypeScript project.
import assert from "node:assert/strict";
import { laneLine } from "@cyberlane/botclient";
import { ContentCatalog } from "../../server/src/catalog.ts";
import { Room } from "../../server/src/room.ts";
import { Session } from "../../server/src/session.ts";

const catalog = new ContentCatalog();

export function startDistrictRoom({ style, seed, humanSeat, active, onBoundary, onError }) {
  const room = new Room("TEST", {
    catalog, speed: 1, logDir: null, maxMembers: 8, nextSeed: () => seed, loading: { stallMs: 60_000, capMs: 600_000, countdownMs: 0 },
    clock: { now: () => 0, setTimeout: () => null, clearTimeout: () => {} },
    log: (line) => { if (line.includes("failed") || line.includes("internal error")) onError(line); },
    onBoundary: (_room, match) => onBoundary?.(match),
  }, "4v4", "district");
  const human = new Session("human", "Human");
  room.add(human);
  assert.equal(room.takeSeat(human, humanSeat), null);
  assert.equal(room.configure(human, "4v4", "district", style), null);
  if (active) {
    const { lane, team } = room.info(human).seats[humanSeat];
    const { pts } = laneLine(catalog.load("4v4", "district").map, lane, team);
    human.sendView = ({ self }) => {
      // The start's view comes before the clock runs, when no order is taken yet.
      if (!room.match.running || !self.alive || self.order !== "none") return;
      // Walk out through the lane entrance, then attack-move to the middle of the lane.
      const goal = self.inBase ? pts[2] : pts[Math.floor(pts.length / 2)];
      assert.ok(room.match.submit(humanSeat, { type: "attackMove", x: goal.x, y: goal.y }).ok);
    };
  }
  assert.equal(room.start(human), null);
  assert.equal(room.loaded(human, null), null);
  return room.match;
}

// LUX's cone Program: a studio key light swept over her head. Wind-up: the wedge is marked on the road in
// hairlines and a lamp glints above her raised hand. Release: blades of light fall from the lamp one after the
// other across the wedge, the road lights behind the sweep, glints run along the arc.
import { GROUND } from "./groundShader.ts";
import { LIGHT } from "./lightShader.ts";
import type { LuxCast, LuxKit } from "./draw.ts";
import { glitter, pipFlash, pipShutterAhead, sparkle } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_PEARL } from "./palette.ts";
import { RIBBON } from "./ribbonShader.ts";

const BLADES = 7;
/** Seconds the sweep takes from one edge of the wedge to the other. */
const SWEEP = 0.13;
/** Height of the lamp above the road, metres: above her raised hand, inside the frame at the match camera. */
const LAMP_HEIGHT = 3.2;

function halfAngle(c: LuxCast): number {
  return (Math.max(20, Math.min(170, c.angleDeg)) * Math.PI) / 360;
}

export function coneAnticipation(kit: LuxKit, now: number, c: LuxCast): void {
  const reach = Math.max(2, c.radius);
  kit.emit("ground", now, c.windup + 0.06, c.ox, 0.09, c.oy, c.teamHex, LUX_CHAMPAGNE, {
    sx0: reach,
    sy0: 1,
    sz0: reach,
    ry: c.yaw,
    p1: GROUND.sector,
    p2: 1.2,
    ex0: halfAngle(c),
  });
  kit.trail(now, { unitId: c.unitId, socket: "applicator", variant: RIBBON.gloss, halfWidth: 0.09, record: c.windup + 0.16, fade: 0.26, window: 0.4, teamHex: c.teamHex, accentHex: LUX_CHAMPAGNE, intensity: 1.25 });
  kit.sparks.starFlare(now, c.ox, LAMP_HEIGHT, c.oy, LUX_PEARL, 0.5, c.windup + 0.05, 2.0);
  pipShutterAhead(kit, now, c.unitId, c.px, c.ph, c.pz, c.teamHex, c.windup);
  // She leans into the sweep and arrives with it.
  kit.motion.push(c.unitId, now, { dirX: c.ux, dirZ: c.uy, slide: 0.14, tilt: 0.1, life: c.windup + 0.25, attack: 0.6 });
}

export function coneRelease(kit: LuxKit, now: number, c: LuxCast): void {
  const reach = Math.max(2, c.radius);
  const half = halfAngle(c);
  kit.kick(c.unitId, c.ux, c.uy, 4.0, 110);
  kit.emit("ground", now, 0.6, c.ox, 0.09, c.oy, c.teamHex, LUX_CHAMPAGNE, {
    sx0: reach,
    sy0: 1,
    sz0: reach,
    ry: c.yaw,
    p1: GROUND.sector,
    p2: 1.3,
    ex0: half,
    ex1: SWEEP / 0.6,
    ex2: 1,
  });

  const lampX = c.ox - c.ux * 0.2;
  const lampZ = c.oy - c.uy * 0.2;
  for (let i = 0; i < BLADES; i++) {
    const t = i / (BLADES - 1);
    const angle = (t * 2 - 1) * half;
    const at = now + t * SWEEP;
    kit.emit("blades", at, 0.34, lampX, 0.02, lampZ, c.teamHex, LUX_CHAMPAGNE, {
      sx0: ((reach * half * 2) / BLADES) * 1.5,
      sy0: LAMP_HEIGHT,
      sz0: reach * 0.98,
      ry: c.yaw + angle,
      p1: LIGHT.blade,
      p2: 1.5,
    });
    if (i % 2 === 0) {
      const gx = c.ox + Math.sin(c.yaw + angle) * reach * 0.97;
      const gz = c.oy + Math.cos(c.yaw + angle) * reach * 0.97;
      kit.schedule(at, (due) => {
        sparkle(kit, due, gx, 0.25, gz, 0.55, 0.12);
        glitter(kit, due, gx, 0.3, gz, 0, 1, 0, 3, 3.5, 0.8);
      });
    }
  }
  sparkle(kit, now, lampX, LAMP_HEIGHT, lampZ, 1.0, 0.16);
  pipFlash(kit, now, c.unitId, c.px, c.ph, c.pz, c.teamHex, true);
  kit.lights.burst(now, c.ox + c.ux * reach * 0.6, 1.0, c.oy + c.uy * reach * 0.6, LUX_PEARL, reach * 0.9, 1.14, 0.4, 0.03, 4);
  kit.lights.burst(now, c.ox + c.ux * reach * 0.3, 0.6, c.oy + c.uy * reach * 0.3, LUX_PEARL, reach * 0.6, 0.66, 0.5, 0.03, 3);
}

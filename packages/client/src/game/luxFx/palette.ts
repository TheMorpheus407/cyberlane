// LUX's colours (`docs/characters/lux.md`): pearl white and champagne gold with black. The team colour appears
// only where her sheet puts a team LED: the ring light and the fibre of her ponytail.
import { SUDO_PALETTE_GLSL } from "../sudoFx/shaders.ts";

export const LUX_PEARL = 0xfff4e4;
export const LUX_CHAMPAGNE = 0xf2d39b;
/** The deeper gold of piping and blade heels, for lines that have to hold against pearl. */
export const LUX_GOLD = 0xd9a441;
/** The record dot on PIP. */
export const LUX_REC_RED = 0xff2a3c;
/** A cut feed: her death and a broken Uplink. */
export const LUX_CUT_RED = 0xff3b5c;

/**
 * Shared by her fragment shaders, in linear light. `ledColor` keeps a team colour saturated under tone mapping
 * (the same purification SUDO's shaders use, so both teams' LEDs match across kits).
 */
export const LUX_PALETTE_GLSL = /* glsl */ `
  ${SUDO_PALETTE_GLSL}
  const vec3 LUX_PEARL_L = vec3(1.0, 0.905, 0.775);
  const vec3 LUX_WHITE_L = vec3(1.0, 0.97, 0.93);
  const vec3 LUX_INK_L = vec3(0.010, 0.008, 0.014);
  vec3 ledColor(vec3 team) { return electricTeam(team); }
  /** Champagne gold from the accent uniform, kept from washing out to cream. */
  vec3 goldOf(vec3 accent) { return accent * vec3(1.0, 0.86, 0.62); }
`;

// Placeholder palette. Magenta rose and lime yellow are reserved for the teams (spec v3, section 9); neutrals are
// white; the map stays dark and quiet so that only gameplay stands out.
export const TEAM_COLOR = { A: 0xff4f9a, B: 0xd8f53a, N: 0xe9edf4 } as const;
/** Darker team shades for Drones, so Operatives stand out in a wave. */
export const DRONE_COLOR = { A: 0xb8396f, B: 0x9db52a, N: 0xc8ccd4 } as const;
export const CSS_TEAM = { A: "#ff4f9a", B: "#d8f53a", N: "#e9edf4" } as const;

export const BACKGROUND = 0x06080d;
export const GROUND = {
  lane: "#252c3e",
  alley: "#1d2332",
  pocket: "#1e2434",
  link: "#1e2434",
  trench: "#212839",
  pit: "#232a3c",
  base: "#283045",
};
export const COVER = { fill: "#173a37", stripe: "#22524c" };
export const WALL_TOP = 0x394157;
export const WALL_RIM = 0x56617f;
export const WALL_SIDE = 0x161b27;
export const MARKER_MOVE = 0x7af7e0;
export const MARKER_ATTACK = 0xff4040;
export const MARKER_AMOVE = 0xff9a3c;
/** A figure hidden from the enemy: its shimmer and outline (`--c-conceal` in ui/tokens.css). */
export const CONCEAL_TINT = 0xa9bcff;
export const TOWER_RANGE = 0xff3b3b;
export const GOLD = "#ffd34d";

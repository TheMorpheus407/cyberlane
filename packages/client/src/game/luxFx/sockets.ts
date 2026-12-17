// The points of LUX's skeleton her effects hang on. One table, so a renamed socket changes here only.
// Each point lists its names in order of preference: the new match figure's socket first, then what the build's
// current figure has, so the kit works on both. Pure data and lookup (no three.js).

export const LUX_SOCKETS = {
  /** Tip of the Applicator, the muzzle. `socket_hand_r` is the grip on the new figure and the muzzle on the old. */
  applicator: ["socket_applicator_tip", "socket_hand_r"],
  /** Centre of PIP's ring light on her left shoulder. */
  pip: ["socket_pip_lens", "socket_shoulder_l"],
  /** End of the fibre-optic third of her ponytail. */
  ponytail: ["spring_pony_end", "spring_hair_end", "socket_head_top"],
  handLeft: ["socket_hand_l"],
  headTop: ["socket_head_top", "head"],
  /** The compact mirror on her wrist. */
  compact: ["socket_compact", "socket_hand_l"],
} as const satisfies Record<string, readonly string[]>;

export type LuxSocket = keyof typeof LUX_SOCKETS;

/** Where a point is taken to be when the skeleton has none of its names: metres above the unit's ground position. */
export const LUX_SOCKET_HEIGHT: Readonly<Record<LuxSocket, number>> = {
  applicator: 1.3,
  pip: 1.55,
  ponytail: 1.2,
  handLeft: 1.0,
  headTop: 1.82,
  compact: 1.0,
};

/** Bone lookup that fills `out` and reports success, as the game's skeletons offer it. */
export type BoneLookup<V> = (unitId: number, bone: string, out: V) => boolean;

/** Resolves a point through its names in order; false when the unit has none of them (or is not drawn). */
export function resolveLuxSocket<V>(lookup: BoneLookup<V>, unitId: number, socket: LuxSocket, out: V): boolean {
  for (const name of LUX_SOCKETS[socket]) {
    if (lookup(unitId, name, out)) return true;
  }
  return false;
}

export function isLuxSocket(key: string): key is LuxSocket {
  return Object.hasOwn(LUX_SOCKETS, key);
}

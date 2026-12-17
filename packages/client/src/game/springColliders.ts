// Which collider spheres a spring chain is tested against.
// A figure lists its spheres once (operatives_table.json `colliders`); most chains must not see all of them: hair
// would be flipped up by the head and chest spheres it rests against, and a skirt panel hangs inside the hip sphere
// and only has to clear the thighs.

/** One collider sphere of the figure table: bone name, offset in bone space, radius. */
export type ColliderSpec = readonly [bone: string, offset: readonly number[], radius: number];

/**
 * The spheres for one chain: the bones the chain names (`colliderBones`, possibly none), else none for hair chains
 * (their names start with "hair"), else every sphere of the figure.
 */
export function chainColliderSpecs<T extends ColliderSpec>(
  chainName: string,
  colliderBones: readonly string[] | undefined,
  colliders: readonly T[],
): T[] {
  if (colliderBones) return colliders.filter((c) => colliderBones.includes(c[0]));
  if (chainName.startsWith("hair")) return [];
  return [...colliders];
}

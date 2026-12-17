/**
 * How far from the camera a piece that repeats along a street or its roofs (kerbs, wall and rail segments, fences,
 * bollards, roof boxes) is still drawn at the generator's full mesh; beyond it the reduced mesh draws.
 *
 * The match camera stands 19 to 33 m from its focus, 52 degrees down: at its closest it is 15 m above the ground,
 * and the nearest ground in its picture is about 16 m away. With 14 m the switch never happens at the match camera,
 * so none can be seen there, and every such piece in its picture is the reduced mesh (several triangles per pixel
 * at that distance). A camera that comes closer than
 * the match camera gets the full mesh.
 */
const NEAR_FIELD = 14;

/** The near field in metres; `?kitNear=<metres>` sets another one for the comparison stills. */
export function kitNearField(): number {
  const asked = Number(new URLSearchParams(globalThis.location?.search ?? "").get("kitNear") ?? NaN);
  return Number.isFinite(asked) && asked >= 0 ? asked : NEAR_FIELD;
}

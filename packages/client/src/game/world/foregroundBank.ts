import { sampleField, type Field } from "./fields.ts";

/** A storefront can hide a figure several metres before its feet reach the curb. */
export function foregroundBank(walk: Field, x: number, z: number, eyeX: number, eyeZ: number, reach: number): boolean {
  const dx = eyeX-x, dz = eyeZ-z;
  const distance = Math.hypot(dx,dz);
  if (distance < .001 || sampleField(walk,x,z)>0) return false;
  const ux = dx/distance, uz = dz/distance;
  for (let step=.65; step<=reach; step+=.65) {
    if (sampleField(walk,x+ux*step,z+uz*step)>-.48) return true;
  }
  return false;
}

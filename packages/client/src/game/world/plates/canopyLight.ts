import * as THREE from "three";
import { worldUniforms } from "../shaderCommon.ts";
import type { Bed } from "./brushPlan.ts";
import {canopyCells,exposeLeaves} from "./canopyExposure.ts";

/** The vision grid can jump when a snapshot resumes. Garden light acclimates separately
 * so an entire bed cannot change pigment in a single frame when someone enters cover. */
export function canopyLight(beds: readonly Bed[],width: number,height: number) {
  const pixels = new Uint8Array(width*height);
  const affected=canopyCells(beds,width,height);
  const field = new THREE.DataTexture(pixels,width,height,THREE.RedFormat);
  field.minFilter=field.magFilter=THREE.LinearFilter;
  field.needsUpdate=true;
  let last=-1;
  return { field:{value:field}, dispose(){field.dispose();}, update(now:number){
    const source=worldUniforms.fogMap.value;
    if (!(source instanceof THREE.DataTexture) || now-last<30) return;
    const image=source.image;
    if (!(image.data instanceof Uint8Array) || image.width!==width || image.height!==height) return;
    const changed=exposeLeaves(pixels,image.data,affected,last<0 ? -1 : now-last);
    last=now;
    if (changed) field.needsUpdate=true;
  } };
}

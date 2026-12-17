import * as THREE from "three";
import { motifs, type RoadPrint } from "./enamelPlan.ts";
import { startLoad } from "../loading/inFlight.ts";
import { canvasBrush } from "./paint.ts";

/** The wet-floor shader reflects light above every pigment in a single cached imprint. */
export function markings(width: number, height: number, marks: readonly RoadPrint[]) {
  const density = 16;
  const g = canvasBrush(width*density,height*density);
  g.scale(density,density);
  const surface = new THREE.CanvasTexture(g.canvas);
  surface.flipY = false;
  surface.colorSpace = THREE.SRGBColorSpace;
  surface.anisotropy = 4;
  const image = new Image();
  image.decoding = "async";
  const loaded = startLoad();
  image.addEventListener("load", loaded);
  image.addEventListener("error", loaded);
  image.onload = () => {
    for (const mark of marks) {
      if (mark.motif==="exchange") continue;
      const cell = motifs.indexOf(mark.motif);
      g.save();
      g.translate(mark.x,mark.y);
      g.rotate(mark.angle);
      g.globalAlpha=mark.opacity;
      g.drawImage(image,(cell%3)*512+2,Math.floor(cell/3)*512+2,508,508,-mark.width/2,-mark.depth/2,mark.width,mark.depth);
      g.restore();
    }
    surface.needsUpdate=true;
  };
  surface.addEventListener("dispose",()=>{ image.onload=null; });
  image.src=new URL("../../../../../art/world/gen/enamel/paint.webp",import.meta.url).href;
  return surface;
}

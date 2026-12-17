import * as THREE from "three";
import { streamTexture } from "../streamTexture.ts";

export function surfaceFinish(low: boolean) {
  function material(url: string) {
    const texture = streamTexture(url, "#29354a");
    texture.wrapS = texture.wrapT = THREE.RepeatWrapping;
    texture.anisotropy = low ? 1 : 4;
    return texture;
  }
  const coat = (url: URL) => ({ value: material(url.href) });
  const uniforms = {
    courtyardFinish: coat(new URL("../../../../../../art/world/gen/finishes/pavement-grain.webp", import.meta.url)),
    footwayFinish: coat(new URL("../../../../../../art/world/gen/finishes/footway.webp", import.meta.url)),
  };
  return {
    uniforms,
    dispose() { for (const { value } of Object.values(uniforms)) value.dispose(); },
  };
}

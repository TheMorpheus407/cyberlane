// The picker's portraits as renderings of the figures themselves: a bust of the model in its idle pose, with the
// match's toon shading, ink outline and its light element in cool white (a portrait belongs to no team), on a
// transparent ground. Used only by scripts/renderPortraits.ts, which writes the PNGs into packages/client/portraits;
// the page loads this module on demand, a match never does.
import * as THREE from "three";
import type { FigureLibrary } from "./figures.ts";
import { outlineUniforms } from "./toon.ts";

/** Renders the bust of a figure and returns it as a PNG data URL (`size` pixels square), or null if the figure cannot be loaded. */
export async function renderPortrait(lib: FigureLibrary, id: string, size = 256): Promise<string | null> {
  const tpl = await lib.request(id);
  const spec = lib.table.figures[id];
  if (!tpl || !spec) return null;
  const fig = lib.create(id, 0xdcefff);
  if (!fig) return null;
  const SS = 3;
  const canvas = document.createElement("canvas");
  canvas.width = size * SS;
  canvas.height = size * SS;
  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: true, preserveDrawingBuffer: true });
  renderer.setPixelRatio(1);
  renderer.setSize(size * SS, size * SS, false);
  renderer.setClearColor(0x000000, 0);
  const scene = new THREE.Scene();
  scene.add(fig.object);
  fig.setDetail(true);
  fig.setOutline(true);
  // The idle pose, a moment in (springs settled).
  for (let i = 0; i < 40; i++) fig.update(1 + i / 30, 1 / 30, { alive: true, speed: 0, stunned: false, channel: null, victory: false });
  scene.updateMatrixWorld(true);

  // The frame: from above the hair to below the shoulders, measured in head sizes so that the mascot's large head
  // and the tall figures fill their tiles alike. The head bone gives the place as posed.
  let head: THREE.Vector3 | null = null;
  fig.object.traverse((o) => {
    if (!head && (o as THREE.Bone).isBone && /head/i.test(o.name) && !/top|end/i.test(o.name)) head = o.getWorldPosition(new THREE.Vector3());
  });
  const restHeadY = spec.head[1] ?? spec.height * 0.85;
  const anchor: THREE.Vector3 = head ?? new THREE.Vector3(spec.head[0] ?? 0, restHeadY, spec.head[2] ?? 0);
  // The head bone sits at the base of the skull. Head size from the table, held between a slim head and the mascot's.
  const headSize = Math.max(0.24, Math.min(0.5, spec.skullTop - restHeadY));
  const top = anchor.y + Math.max(headSize * 1.55, spec.height - restHeadY + 0.05);
  const bottom = anchor.y - headSize * 1.2;
  const frame = top - bottom;
  const fov = 18;
  const camera = new THREE.PerspectiveCamera(fov, 1, 0.1, 50);
  const dist = frame / 2 / Math.tan((fov * Math.PI) / 360);
  const yaw = (-18 * Math.PI) / 180;
  const target = new THREE.Vector3(anchor.x, (top + bottom) / 2, anchor.z);
  camera.position.set(target.x + Math.sin(yaw) * dist, target.y - frame * 0.02, target.z + Math.cos(yaw) * dist);
  camera.lookAt(target);

  const res = outlineUniforms.resolution.value.clone();
  const width = outlineUniforms.widthPx.value;
  outlineUniforms.resolution.value.set(size * SS, size * SS);
  outlineUniforms.widthPx.value = 2.2 * SS;
  renderer.render(scene, camera);
  outlineUniforms.resolution.value.copy(res);
  outlineUniforms.widthPx.value = width;

  const out = document.createElement("canvas");
  out.width = size;
  out.height = size;
  const ctx = out.getContext("2d") as CanvasRenderingContext2D;
  ctx.imageSmoothingEnabled = true;
  ctx.imageSmoothingQuality = "high";
  // Two halvings read better than one large step down.
  const mid = document.createElement("canvas");
  mid.width = Math.round((size * SS) / 2);
  mid.height = mid.width;
  const mctx = mid.getContext("2d") as CanvasRenderingContext2D;
  mctx.imageSmoothingQuality = "high";
  mctx.drawImage(canvas, 0, 0, mid.width, mid.height);
  ctx.drawImage(mid, 0, 0, size, size);
  const url = out.toDataURL("image/png");
  fig.dispose();
  renderer.dispose();
  renderer.forceContextLoss();
  return url;
}

// Headless WebGL real-game-shader inspector for HALO (zero PIL dependency on the build machine!).
// Renders any HALO GLB using the exact production `figureShader.ts` + `toon.ts` + outlines:
//   - `still_front.png`, `still_right.png`, `still_back.png`, `still_left.png`, `still_3q.png`, `still_match_angle.png`, `still_front_team_b_lime.png`
//   - `expr_smirk.png`, `expr_focus.png`, `expr_happy.png`, `expr_startled.png`
//   - `--clips`: 4-side orthographic stills across key animation clips (`clip_<name>_<dir>.png`)
//   - `--compare <glbA> <glbB>`: renders match-camera + front + 3/4 + back PNGs for both GLBs (`cmp_0_*.png`, `cmp_1_*.png`)
import type { ChildProcess } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { createServer } from "vite";
import { launchChrome, Tab } from "./cdp.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const OUT = process.env.HALO_SHADER_OUT ?? join(repo, "tmp", "remote-out", "halo-shader");
const ANGLE = process.env.HALO_ANGLE ?? "gl-egl";

const args = process.argv.slice(2);
const COMPARE_IDX = args.indexOf("--compare");
const DO_CLIPS = args.includes("--clips");
const ASSET_PATH = COMPARE_IDX >= 0
  ? resolve(repo, args[COMPARE_IDX + 1])
  : resolve(repo, args.find((a) => !a.startsWith("-")) ?? "art/models/operatives/halo/halo.glb");
const ASSET_PATH_B = COMPARE_IDX >= 0 ? resolve(repo, args[COMPARE_IDX + 2]) : "";

const STUDIO_HTML = `<!doctype html>
<html><head><meta charset="utf-8"/><style>
html,body{margin:0;padding:0;overflow:hidden;background:#26344e;}
canvas{display:block;width:100vw;height:100vh;}
</style></head><body><canvas id="c"></canvas>
<script type="module" src="/@halo-shader-entry.ts"></script>
</body></html>`;

const STUDIO_ENTRY = `
import * as THREE from "three";
import { GLTFLoader } from "three/examples/jsm/loaders/GLTFLoader.js";
import { clone as cloneSkinned } from "three/examples/jsm/utils/SkeletonUtils.js";
import table from "/@fs/${join(repo, "art/models/operatives/operatives_table.json")}";
import {
  createFigureMaterial,
  createFigureOutlineMaterial,
  FACE_EXPR_UV_OFFSET,
  inferMaterialKind,
  NEUTRAL_ORM_TEX,
  ZERO_LED_TEX,
} from "/src/game/figureShader.ts";
import { blendHeadNormals, ledMaskTexture, smoothedNormals } from "/src/game/toon.ts";

const canvas = document.getElementById("c") as HTMLCanvasElement;
const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: false, preserveDrawingBuffer: true, powerPreference: "high-performance" });
renderer.setPixelRatio(1);
renderer.setSize(1024, 1024, false);

const scene = new THREE.Scene();
scene.background = new THREE.Color("#26344e");

const floorMesh = new THREE.Mesh(
  new THREE.CircleGeometry(1.5, 64).rotateX(-Math.PI / 2),
  new THREE.MeshBasicMaterial({ color: 0x1a253a, transparent: true, opacity: 0.85 }),
);
floorMesh.position.y = -0.002;
scene.add(floorMesh);

const shadowDisc = new THREE.Mesh(
  new THREE.PlaneGeometry(1.16, 1.16).rotateX(-Math.PI / 2),
  new THREE.ShaderMaterial({
    vertexShader: "varying vec2 vUv; void main(){ vUv=uv; gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0); }",
    fragmentShader: "varying vec2 vUv; void main(){ float d=length((vUv-0.5)*2.0); float a=smoothstep(1.0,0.12,d); gl_FragColor=vec4(0.01,0.015,0.03,a*a*0.72); }",
    transparent: true,
    depthWrite: false,
  }),
);
shadowDisc.position.y = 0.001;
scene.add(shadowDisc);

const perspCam = new THREE.PerspectiveCamera(28, 1, 0.05, 80);
const orthoCam = new THREE.OrthographicCamera(-1.3, 1.3, 1.3, -1.3, 0.05, 40);
let activeCam: THREE.Camera = perspCam;

const outlineUniforms = {
  widthPx: { value: 1.55 },
  resolution: { value: new THREE.Vector2(1024, 1024) },
  inkColor: { value: new THREE.Color("#14111e") },
};

const spec = (table as any).figures.halo;
const loader = new GLTFLoader();
const root = new THREE.Group();
scene.add(root);

async function loadStyled(url: string, stageMode = false) {
  const gltf = await loader.loadAsync(url);
  const srcScene = gltf.scene;
  srcScene.updateMatrixWorld(true);
  let body: THREE.SkinnedMesh | null = null;
  srcScene.traverse((o) => {
    const m = o as THREE.SkinnedMesh;
    if (m.isSkinnedMesh && (!body || m.geometry.getAttribute("position").count > body.geometry.getAttribute("position").count)) body = m;
  });
  const srcMeshes: THREE.Mesh[] = [];
  srcScene.traverse((o) => { if ((o as THREE.Mesh).isMesh) srcMeshes.push(o as THREE.Mesh); });
  const slotsMap = new Map<THREE.Mesh, any[]>();
  for (const m of srcMeshes) {
    const rawMats = Array.isArray(m.material) ? m.material : [m.material];
    const geo = m.geometry as THREE.BufferGeometry;
    const isBody = m === body;
    const hasHeadSkin = isBody || rawMats.some((rm) => {
      const k = inferMaterialKind(m.name, (rm as THREE.MeshStandardMaterial).name ?? "", false);
      return k === "face" || k === "skin";
    });
    if (!geo.getAttribute("normal")) geo.computeVertexNormals();
    const isCloth = /(jacket|hoodie|skirt|trouser)/i.test(m.name);
    const toonN = smoothedNormals(geo, hasHeadSkin ? 4 : isCloth ? 3 : 0);
    if (hasHeadSkin) {
      const hc = new THREE.Vector3().fromArray(spec.head).add(new THREE.Vector3().fromArray(spec.headTop)).multiplyScalar(0.5);
      const hr = (spec.headTop[1] - spec.head[1]) * 0.5;
      blendHeadNormals(m, toonN, { center: hc, radii: new THREE.Vector3(hr * 0.78, hr * 1.05, hr * 0.85), neckY: spec.neck[1] });
    }
    geo.setAttribute("toonNormal", new THREE.BufferAttribute(toonN, 3));
    geo.setAttribute("outlineNormal", new THREE.BufferAttribute(smoothedNormals(geo, hasHeadSkin ? 2 : 3), 3));
    const slotSpecs = [];
    for (const rawMat of rawMats) {
      const mat = rawMat as THREE.MeshStandardMaterial;
      const kind = inferMaterialKind(m.name, mat.name ?? "", isBody);
      const base = (mat.map as THREE.Texture | null) ?? ZERO_LED_TEX;
      base.colorSpace = THREE.SRGBColorSpace;
      base.anisotropy = 4;
      let led = ZERO_LED_TEX;
      if (mat.emissiveMap) {
        const img = mat.emissiveMap.image;
        if (img && img.width > 128) led = ledMaskTexture(img, 1024);
        else { led = mat.emissiveMap; led.colorSpace = THREE.NoColorSpace; }
      }
      let orm = NEUTRAL_ORM_TEX;
      const ormSrc = mat.roughnessMap ?? mat.metalnessMap ?? mat.aoMap;
      if (ormSrc) { orm = ormSrc; orm.colorSpace = THREE.NoColorSpace; }
      let normal: THREE.Texture | null = null;
      if (mat.normalMap) { normal = mat.normalMap; normal.colorSpace = THREE.NoColorSpace; }
      slotSpecs.push({ base, led, orm, normal, kind });
    }
    slotsMap.set(m, slotSpecs);
  }
  const model = cloneSkinned(srcScene);
  const dstMeshes: THREE.Mesh[] = [];
  model.traverse((o) => { if ((o as THREE.Mesh).isMesh) dstMeshes.push(o as THREE.Mesh); });
  const teamColor = new THREE.Color(0xff4fd8);
  const faceY = spec.head[1] ?? 1.56;
  const faceMats: THREE.ShaderMaterial[] = [];
  const baseMats: THREE.ShaderMaterial[] = [];
  dstMeshes.forEach((m, i) => {
    m.frustumCulled = false;
    const sps = slotsMap.get(srcMeshes[i]) ?? [];
    const mats: THREE.ShaderMaterial[] = [];
    const ols: THREE.ShaderMaterial[] = [];
    for (const sp of sps) {
      const sm = createFigureMaterial({
        baseMap: sp.base, ledMap: sp.led, ormMap: sp.orm, normalMap: sp.normal,
        kind: sp.kind, teamColor, stageMode, faceY, ledCore: 0.24, laneRim: 0,
      });
      baseMats.push(sm);
      mats.push(sm);
      const om = createFigureOutlineMaterial(sp.base, sp.kind, outlineUniforms);
      if (sp.kind !== "face") {
        const nm = m.name.toLowerCase();
        const isSmallProp = nm.includes("headset") || nm.includes("mic") || nm.includes("wrist");
        const isHair = sp.kind === "hair" || nm.includes("hair") || nm.includes("coif");
        om.uniforms.widthScale.value = isSmallProp || isHair ? 0.72 : 1.08;
        om.uniforms.tintMix.value = isHair ? 0.28 : 0.14;
      }
      ols.push(om);
      if (sp.kind === "face") faceMats.push(sm, om);
    }
    m.material = mats.length === 1 ? mats[0] : mats;
    if (sps.length === 1 && sps[0].kind === "face") return;
    const olMat = ols.length === 1 ? ols[0] : ols;
    let olGeo = m.geometry;
    if (/coif/i.test(m.name) && m.geometry.index) {
      const g0 = m.geometry;
      if (!g0.boundingBox) g0.computeBoundingBox();
      const bb = g0.boundingBox!;
      const cx = (bb.min.x + bb.max.x) * 0.5;
      const cy = bb.min.y + (bb.max.y - bb.min.y) * 0.30;
      const cz = (bb.min.z + bb.max.z) * 0.5;
      const pos = g0.getAttribute("position") as THREE.BufferAttribute;
      const src = g0.index.array;
      const kept: number[] = [];
      for (let k = 0; k + 2 < src.length; k += 3) {
        const a = src[k], b = src[k + 1], c = src[k + 2];
        const ax = pos.getX(a), ay = pos.getY(a), az = pos.getZ(a);
        const bx = pos.getX(b), by = pos.getY(b), bz = pos.getZ(b);
        const ex = pos.getX(c), ey = pos.getY(c), ez = pos.getZ(c);
        const abx = bx - ax, aby = by - ay, abz = bz - az;
        const acx = ex - ax, acy = ey - ay, acz = ez - az;
        const nx = aby * acz - abz * acy, ny = abz * acx - abx * acz, nz = abx * acy - aby * acx;
        const nLen = Math.hypot(nx, ny, nz);
        if (nLen < 1e-10) continue;
        const rx = (ax + bx + ex) / 3 - cx, ry = (ay + by + ey) / 3 - cy, rz = (az + bz + ez) / 3 - cz;
        const rLen = Math.hypot(rx, ry, rz);
        if (rLen > 1e-6 && (nx * rx + ny * ry + nz * rz) / (nLen * rLen) >= 0.22) kept.push(a, b, c);
      }
      if (kept.length > 0) {
        olGeo = new THREE.BufferGeometry();
        for (const [k, attr] of Object.entries(g0.attributes)) olGeo.setAttribute(k, attr);
        olGeo.setIndex(new THREE.BufferAttribute(pos.count > 65535 ? new Uint32Array(kept) : new Uint16Array(kept), 1));
      }
    }
    const skinned = m as THREE.SkinnedMesh;
    const ol = skinned.isSkinnedMesh ? new THREE.SkinnedMesh(olGeo, olMat) : new THREE.Mesh(olGeo, olMat);
    if (skinned.isSkinnedMesh) (ol as THREE.SkinnedMesh).bind(skinned.skeleton, skinned.bindMatrix);
    ol.frustumCulled = false;
    m.add(ol);
  });
  const boneMap = new Map<string, THREE.Object3D>();
  model.traverse((o) => { if ((o as THREE.Bone).isBone) boneMap.set(o.name, o); });
  const helpers: [THREE.Object3D, THREE.Object3D][] = [];
  for (const hb of spec.helpers ?? []) {
    const h = boneMap.get(hb);
    const j = boneMap.get(hb.slice(0, -4));
    if (h && j) helpers.push([h, j]);
  }
  const mixer = new THREE.AnimationMixer(model);
  const clips = new Map<string, THREE.AnimationClip>();
  for (const c of gltf.animations) clips.set(c.name, c);
  return { model, mixer, clips, helpers, faceMats, baseMats };
}

let current: Awaited<ReturnType<typeof loadStyled>> | null = null;
let activeAction: THREE.AnimationAction | null = null;

(window as any).__haloStudio = {
  async load(url: string, stageMode = false) {
    if (current) root.remove(current.model);
    activeAction = null;
    current = await loadStyled(url, stageMode);
    root.add(current.model);
    root.updateMatrixWorld(true);
    return { clips: [...current.clips.keys()], hasFaceMats: current.faceMats.length > 0 };
  },
  setBg(hex: string, showFloor = true) {
    scene.background = new THREE.Color(hex);
    floorMesh.visible = showFloor;
    shadowDisc.visible = showFloor;
  },
  setTeam(hex: number) {
    if (!current) return;
    for (const m of current.baseMats) (m.uniforms.teamColor.value as THREE.Color).setHex(hex);
  },
  setExpr(expr: "smirk" | "focus" | "happy" | "startled") {
    if (!current) return;
    const [ox, oy] = FACE_EXPR_UV_OFFSET[expr];
    for (const fm of current.faceMats) (fm.uniforms.exprOffset.value as THREE.Vector2).set(ox, oy);
  },
  play(name: string, timeSec: number) {
    if (!current) return false;
    const cl = current.clips.get(name);
    if (!cl) return false;
    if (!activeAction || activeAction.getClip() !== cl) {
      current.mixer.stopAllAction();
      activeAction = current.mixer.clipAction(cl);
      activeAction.reset();
      activeAction.play();
    }
    current.mixer.setTime(timeSec);
    for (const [h, j] of current.helpers) h.quaternion.identity().slerp(j.quaternion, 0.5);
    root.updateMatrixWorld(true);
    return true;
  },
  restPose() {
    if (!current) return;
    current.mixer.stopAllAction();
    activeAction = null;
    root.updateMatrixWorld(true);
  },
  renderPersp(w: number, h: number, fov: number, camPos: [number, number, number], lookAt: [number, number, number], outlineW = 1.45) {
    renderer.setSize(w, h, false);
    outlineUniforms.resolution.value.set(w, h);
    outlineUniforms.widthPx.value = outlineW;
    perspCam.fov = fov;
    perspCam.aspect = w / h;
    perspCam.position.set(...camPos);
    perspCam.lookAt(...lookAt);
    perspCam.updateProjectionMatrix();
    activeCam = perspCam;
    renderer.render(scene, activeCam);
    return canvas.toDataURL("image/png");
  },
  renderOrtho(w: number, h: number, halfH: number, camPos: [number, number, number], lookAt: [number, number, number], outlineW = 1.05) {
    renderer.setSize(w, h, false);
    outlineUniforms.resolution.value.set(w, h);
    outlineUniforms.widthPx.value = outlineW;
    const aspect = w / h;
    orthoCam.left = -halfH * aspect;
    orthoCam.right = halfH * aspect;
    orthoCam.top = halfH;
    orthoCam.bottom = -halfH;
    orthoCam.position.set(...camPos);
    orthoCam.lookAt(...lookAt);
    orthoCam.updateProjectionMatrix();
    activeCam = orthoCam;
    renderer.render(scene, activeCam);
    return canvas.toDataURL("image/png");
  },
};
(window as any).__haloStudioReady = true;
`;

function saveDataUrl(dataUrl: string, path: string): void {
  const b64 = dataUrl.replace(/^data:image\/png;base64,/, "");
  writeFileSync(path, Buffer.from(b64, "base64"));
}

async function main() {
  mkdirSync(OUT, { recursive: true });
  const tmpDir = mkdtempSync(join(tmpdir(), "halo-shader-"));
  const vite = await createServer({
    root: clientDir,
    server: { port: 0, strictPort: false, fs: { allow: [repo] } },
    logLevel: "error",
    plugins: [{
      name: "halo-shader-studio",
      configureServer(srv) {
        srv.middlewares.use((req, res, next) => {
          if (req.url === "/@halo-shader.html") {
            res.setHeader("Content-Type", "text/html");
            res.end(STUDIO_HTML);
            return;
          }
          next();
        });
      },
      resolveId(id) {
        if (id === "/@halo-shader-entry.ts") return id;
        return null;
      },
      load(id) {
        if (id === "/@halo-shader-entry.ts") return STUDIO_ENTRY;
        return null;
      },
    }],
  });
  await vite.listen();
  const addr = vite.httpServer?.address();
  const port = typeof addr === "object" && addr ? addr.port : 5173;
  const gpuArgs = ANGLE === "swiftshader"
    ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
    : ANGLE === "vulkan"
      ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
      : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];

  let chrome: ChildProcess | null = null;
  try {
    const launched = await launchChrome(join(tmpDir, "profile"), "1024,1024", ["--hide-scrollbars", ...gpuArgs]);
    chrome = launched.chrome;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Page.navigate", { url: `http://127.0.0.1:${port}/@halo-shader.html` });
    await tab.waitFor("window.__haloStudioReady === true", "studio ready", 30000);

    const loadUrl = (p: string) => `/@fs/${p}`;

    if (COMPARE_IDX >= 0) {
      for (const [idx, p] of [ASSET_PATH, ASSET_PATH_B].entries()) {
        await tab.eval(`window.__haloStudio.load(${JSON.stringify(loadUrl(p))}, false)`);
        await tab.eval(`window.__haloStudio.setBg("#1f2839", true)`);
        const sMatchF = await tab.eval<string>(`window.__haloStudio.renderPersp(480, 480, 32, [0, 15.2, 16.5], [0, 0.95, 0], 1.15)`);
        const sMatchB = await tab.eval<string>(`window.__haloStudio.renderPersp(480, 480, 32, [0, 15.2, -16.5], [0, 0.95, 0], 1.15)`);
        const sFront = await tab.eval<string>(`window.__haloStudio.renderPersp(480, 640, 26, [0, 1.00, 4.7], [0, 0.96, 0], 1.45)`);
        const sBack = await tab.eval<string>(`window.__haloStudio.renderPersp(480, 640, 26, [0, 1.00, -4.7], [0, 0.96, 0], 1.45)`);
        const sSide = await tab.eval<string>(`window.__haloStudio.renderPersp(480, 640, 26, [4.2, 1.00, 2.0], [0, 0.96, 0], 1.45)`);
        saveDataUrl(sMatchF, join(OUT, `cmp_${idx}_match_f.png`));
        saveDataUrl(sMatchB, join(OUT, `cmp_${idx}_match_b.png`));
        saveDataUrl(sFront, join(OUT, `cmp_${idx}_front.png`));
        saveDataUrl(sBack, join(OUT, `cmp_${idx}_back.png`));
        saveDataUrl(sSide, join(OUT, `cmp_${idx}_side.png`));
      }
      console.log("Saved raw comparison PNGs to", OUT);
      return;
    }

    const info = await tab.eval<{ clips: string[]; hasFaceMats: boolean }>(`window.__haloStudio.load(${JSON.stringify(loadUrl(ASSET_PATH))}, false)`);
    console.log("Loaded HALO shader view:", JSON.stringify(info));
    await tab.eval(`window.__haloStudio.setBg("#293750", true)`);
    if (info.clips.includes("idle")) await tab.eval(`window.__haloStudio.play("idle", 0.0)`);

    const views: [string, [number, number, number]][] = [
      ["still_front", [0, 0.98, 4.85]],
      ["still_right", [-4.85, 0.98, 0]],
      ["still_back", [0, 0.98, -4.85]],
      ["still_left", [4.85, 0.98, 0]],
      ["still_3q", [2.6, 1.04, 4.15]],
      ["still_match_angle", [1.8, 3.6, 3.6]],
    ];
    for (const [name, pos] of views) {
      const url = await tab.eval<string>(`window.__haloStudio.renderPersp(512, 768, 26, ${JSON.stringify(pos)}, [0, 0.95, 0], 1.45)`);
      saveDataUrl(url, join(OUT, `${name}.png`));
    }

    // Team B lime verification still!
    await tab.eval(`window.__haloStudio.setTeam(0xc8ff2e)`);
    const limeUrl = await tab.eval<string>(`window.__haloStudio.renderPersp(512, 768, 26, [2.2, 1.04, 4.35], [0, 0.95, 0], 1.45)`);
    saveDataUrl(limeUrl, join(OUT, "still_team_b_lime.png"));
    await tab.eval(`window.__haloStudio.setTeam(0xff4fd8)`);

    // 4 facial expressions bust
    for (const ex of ["smirk", "focus", "happy", "startled"] as const) {
      await tab.eval(`window.__haloStudio.setExpr(${JSON.stringify(ex)})`);
      const url = await tab.eval<string>(`window.__haloStudio.renderPersp(440, 440, 24, [0.22, 1.62, 1.40], [0, 1.58, 0], 1.10)`);
      saveDataUrl(url, join(OUT, `expr_${ex}.png`));
    }
    await tab.eval(`window.__haloStudio.setExpr("smirk")`);

    if (DO_CLIPS) {
      await tab.eval(`window.__haloStudio.setBg("#31425f", false)`);
      const clipDir = join(OUT, "clips");
      mkdirSync(clipDir, { recursive: true });
      const clipSamples: [string, number][] = [
        ["idle", 0.30],
        ["run", 0.18],
        ["run", 0.52],
        ["attack_ranged", 0.20],
        ["attack_ranged_2", 0.20],
        ["attack_ranged_3", 0.20],
        ["attack_melee", 0.25],
        ["attack_melee_2", 0.25],
        ["cast_line", 0.32],
        ["cast_cone", 0.30],
        ["cast_point", 0.34],
        ["cast_target", 0.28],
        ["cast_self", 0.72],
        ["dash", 0.18],
        ["hit", 0.30],
        ["uplink", 0.50],
        ["uplink_depart", 0.22],
        ["uplink_arrive", 0.14],
      ];
      const orthoDirs: [string, [number, number, number]][] = [
        ["F", [0, 1.00, 5.0]],
        ["R", [-5.0, 1.00, 0]],
        ["B", [0, 1.00, -5.0]],
        ["L", [5.0, 1.00, 0]],
      ];
      const manifest: { label: string; files: string[] }[] = [];
      for (const [cn, ts] of clipSamples) {
        if (!info.clips.includes(cn)) continue;
        const expr = cn === "hit" ? "startled" : cn.startsWith("attack") || cn.startsWith("cast") ? "focus" : "smirk";
        await tab.eval(`window.__haloStudio.setExpr(${JSON.stringify(expr)})`);
        await tab.eval(`window.__haloStudio.play(${JSON.stringify(cn)}, ${ts})`);
        const rf: string[] = [];
        for (const [dl, dp] of orthoDirs) {
          const url = await tab.eval<string>(`window.__haloStudio.renderOrtho(260, 260, 1.25, ${JSON.stringify(dp)}, [0, 0.98, 0], 0.95)`);
          const fname = `clip_${cn}_${Math.round(ts * 100)}_${dl}.png`;
          saveDataUrl(url, join(clipDir, fname));
          rf.push(fname);
        }
        manifest.push({ label: `${cn} @ ${ts.toFixed(2)}s`, files: rf });
      }
      writeFileSync(join(clipDir, "manifest.json"), JSON.stringify(manifest, null, 2));
      console.log(`Saved ${manifest.length} clip rows to ${clipDir}`);
    }
    console.log("Saved HALO shader stills to", OUT);
  } finally {
    if (chrome && chrome.exitCode === null) {
      try { process.kill(-chrome.pid!, "SIGKILL"); } catch {}
    }
    await vite.close();
    rmSync(tmpDir, { recursive: true, force: true });
  }
}

main().catch((e) => { console.error(e); process.exit(1); });

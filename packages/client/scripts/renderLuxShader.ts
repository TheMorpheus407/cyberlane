// Headless WebGL real-game-shader inspector for LUX.
// Renders any LUX GLB using the exact production `figureShader.ts` + `toon.ts` + outlines:
//   - `lux_four_sides.png`: 4-side full-body turnaround (Front / Right / Back / Left)
//   - `lux_four_sides_lime.png`: Team B lime front/back check (verifies PIP ring light, back Lux eye & fibre-optic tips!)
//   - `lux_bust_exprs.png`: 4 facial expressions (`smirk`, `focus`, `happy`, `startled`)
//   - `--clips`: 4-side ortho contact sheets across ALL key animation clips
//   - `--compare <glbA> <glbB> <labelA> <labelB> <outPng>`: match-camera + close comparison of two GLBs!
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
const OUT = process.env.LUX_SHADER_OUT ?? join(repo, "tmp", "remote-out", "lux-shader");
const ANGLE = process.env.LUX_ANGLE ?? "gl";

const args = process.argv.slice(2);
const COMPARE_IDX = args.indexOf("--compare");
const DO_CLIPS = args.includes("--clips");
const ASSET_PATH = COMPARE_IDX >= 0
  ? resolve(repo, args[COMPARE_IDX + 1])
  : resolve(repo, args.find((a) => !a.startsWith("-")) ?? "art/models/operatives/lux/lux.glb");
const ASSET_PATH_B = COMPARE_IDX >= 0 ? resolve(repo, args[COMPARE_IDX + 2]) : "";
const COMPARE_OUT = COMPARE_IDX >= 0 ? resolve(repo, args[COMPARE_IDX + 5] ?? join(OUT, "compare.png")) : "";

const STUDIO_HTML = `<!doctype html>
<html><head><meta charset="utf-8"/><style>
html,body{margin:0;padding:0;overflow:hidden;background:#26344e;}
canvas{display:block;width:100vw;height:100vh;}
</style></head><body><canvas id="c"></canvas>
<script type="module" src="/@lux-shader-entry.ts"></script>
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
import { blendHeadNormals, smoothedNormals } from "/src/game/toon.ts";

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
  inkColor: { value: new THREE.Color("#14111a") },
};

const spec = (table as any).figures.lux;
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
      const mname = (rm as THREE.MeshStandardMaterial).name ?? "";
      const k = inferMaterialKind(m.name, mname, false);
      return k === "face" || k === "skin" || mname.toLowerCase().includes("skin");
    });
    if (!geo.getAttribute("normal")) geo.computeVertexNormals();
    const toonN = smoothedNormals(geo, hasHeadSkin ? 4 : 3);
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
      const rawK = inferMaterialKind(m.name, mat.name ?? "", isBody);
      const kind = (mat.name ?? "").toLowerCase().includes("skin") ? "skin" : rawK;
      const base = (mat.map as THREE.Texture | null) ?? ZERO_LED_TEX;
      base.colorSpace = THREE.SRGBColorSpace;
      base.anisotropy = 4;
      let led = ZERO_LED_TEX;
      if (mat.emissiveMap) {
        led = mat.emissiveMap;
        led.colorSpace = THREE.NoColorSpace;
        led.generateMipmaps = true;
        led.minFilter = THREE.LinearMipmapLinearFilter;
        led.magFilter = THREE.LinearFilter;
        led.anisotropy = 4;
        led.needsUpdate = true;
      }
      let orm = NEUTRAL_ORM_TEX;
      const ormSrc = mat.roughnessMap ?? mat.metalnessMap ?? mat.aoMap;
      if (ormSrc) { orm = ormSrc; orm.colorSpace = THREE.NoColorSpace; }
      let normal: THREE.Texture | null = null;
      if (mat.normalMap) { normal = mat.normalMap; normal.colorSpace = THREE.NoColorSpace; }
      slotSpecs.push({ base, led, orm, normal, kind, matName: mat.name ?? "" });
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
  const allMats: THREE.ShaderMaterial[] = [];
  dstMeshes.forEach((m, i) => {
    m.frustumCulled = false;
    const sps = slotsMap.get(srcMeshes[i]) ?? [];
    const mats: THREE.ShaderMaterial[] = [];
    const ols: THREE.ShaderMaterial[] = [];
    for (const sp of sps) {
      const sm = createFigureMaterial({
        baseMap: sp.base, ledMap: sp.led, ormMap: sp.orm, normalMap: sp.normal,
        kind: sp.kind, teamColor, stageMode, faceY, ledCore: 0.26, laneRim: stageMode ? 0 : 0.78,
      });
      baseMats.push(sm);
      allMats.push(sm);
      mats.push(sm);
      const om = createFigureOutlineMaterial(sp.base, sp.kind, outlineUniforms);
      if (sp.kind !== "face") {
        const nm = (m.name + " " + (sp.matName ?? "")).toLowerCase();
        const isHand = nm.includes("hand");
        const isThinProp = nm.includes("applicator") || nm.includes("compact");
        const isPip = nm.includes("pip");
        const isBoot = nm.includes("boot");
        om.uniforms.widthScale.value =
          isHand ? 0.52
            : isThinProp ? 0.72
              : isPip ? 0.78
                : sp.kind === "hair" ? 0.82
                  : isBoot ? 0.96
                    : sp.kind === "skin" ? 0.88
                      : 0.92;
        om.uniforms.tintMix.value = isHand ? 0.36 : sp.kind === "skin" ? 0.28 : sp.kind === "hair" ? 0.24 : 0.18;
      }
      allMats.push(om);
      ols.push(om);
      if (sp.kind === "face") faceMats.push(sm, om);
    }
    m.material = mats.length === 1 ? mats[0] : mats;
    if (sps.length === 1 && sps[0].kind === "face") return;
    const olMat = ols.length === 1 ? ols[0] : ols;
    const skinned = m as THREE.SkinnedMesh;
    const ol = skinned.isSkinnedMesh ? new THREE.SkinnedMesh(m.geometry, olMat) : new THREE.Mesh(m.geometry, olMat);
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
  return { model, mixer, clips, helpers, faceMats, baseMats, allMats };
}

let current: Awaited<ReturnType<typeof loadStyled>> | null = null;
let activeAction: THREE.AnimationAction | null = null;

(window as any).__luxStudio = {
  async load(url: string, stageMode = false) {
    if (current) root.remove(current.model);
    activeAction = null;
    current = await loadStyled(url, stageMode);
    root.add(current.model);
    root.updateMatrixWorld(true);
    return { clips: [...current.clips.keys()], hasFaceMats: current.faceMats.length > 0 };
  },
  setTeam(hex: number) {
    if (!current) return;
    for (const m of current.baseMats) (m.uniforms.teamColor.value as THREE.Color).setHex(hex);
  },
  setBg(hex: string, showFloor = true) {
    scene.background = new THREE.Color(hex);
    floorMesh.visible = showFloor;
    shadowDisc.visible = showFloor;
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
(window as any).__luxStudioReady = true;
`;

function saveDataUrl(dataUrl: string, path: string): void {
  const b64 = dataUrl.replace(/^data:image\/png;base64,/, "");
  writeFileSync(path, Buffer.from(b64, "base64"));
}

async function main() {
  mkdirSync(OUT, { recursive: true });
  const tmpDir = mkdtempSync(join(tmpdir(), "lux-shader-"));
  const vite = await createServer({
    root: clientDir,
    server: { port: 0, strictPort: false, fs: { allow: [repo] } },
    logLevel: "error",
    plugins: [{
      name: "lux-shader-studio",
      configureServer(srv) {
        srv.middlewares.use((req, res, next) => {
          if (req.url === "/@lux-shader.html") {
            res.setHeader("Content-Type", "text/html");
            res.end(STUDIO_HTML);
            return;
          }
          next();
        });
      },
      resolveId(id) {
        if (id === "/@lux-shader-entry.ts") return id;
        return null;
      },
      load(id) {
        if (id === "/@lux-shader-entry.ts") return STUDIO_ENTRY;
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
    await tab.send("Page.navigate", { url: `http://127.0.0.1:${port}/@lux-shader.html` });
    await tab.waitFor("window.__luxStudioReady === true", "studio ready", 30000);

    const loadUrl = (p: string) => `/@fs/${p}`;

    if (COMPARE_IDX >= 0) {
      for (const [idx, p] of [ASSET_PATH, ASSET_PATH_B].entries()) {
        await tab.eval(`window.__luxStudio.load(${JSON.stringify(loadUrl(p))}, false)`);
        await tab.eval(`window.__luxStudio.setBg("#1f2839", true)`);
        const sMatch = await tab.eval<string>(`window.__luxStudio.renderPersp(480, 480, 32, [0, 15.2, 16.5], [0, 0.95, 0], 1.15)`);
        const sFront = await tab.eval<string>(`window.__luxStudio.renderPersp(480, 640, 26, [0, 1.02, 4.7], [0, 0.98, 0], 1.45)`);
        const sBack = await tab.eval<string>(`window.__luxStudio.renderPersp(480, 640, 26, [0, 1.02, -4.7], [0, 0.98, 0], 1.45)`);
        const stem = COMPARE_OUT.replace(/\.png$/i, "");
        saveDataUrl(sMatch, `${stem}_${idx}_match.png`);
        saveDataUrl(sFront, `${stem}_${idx}_front.png`);
        saveDataUrl(sBack, `${stem}_${idx}_back.png`);
      }
      console.log("Saved comparison frames for:", COMPARE_OUT);
      return;
    }

    const info = await tab.eval<{ clips: string[]; hasFaceMats: boolean }>(`window.__luxStudio.load(${JSON.stringify(loadUrl(ASSET_PATH))}, false)`);
    console.log("Loaded LUX shader view:", JSON.stringify(info));
    await tab.eval(`window.__luxStudio.setBg("#293750", true)`);
    if (info.clips.includes("idle")) await tab.eval(`window.__luxStudio.play("idle", 0.0)`);

    // 1. Four-side full-body turnaround in the game's shader (Team A Magenta)
    const views: [string, [number, number, number]][] = [
      ["FRONT", [0, 1.02, 5.10]],
      ["RIGHT", [-5.10, 1.02, 0]],
      ["BACK", [0, 1.02, -5.10]],
      ["LEFT", [5.10, 1.02, 0]],
    ];
    for (const [lbl, pos] of views) {
      const url = await tab.eval<string>(`window.__luxStudio.renderPersp(512, 768, 26, ${JSON.stringify(pos)}, [0, 1.00, 0], 1.45)`);
      saveDataUrl(url, join(OUT, `lux_side_${lbl.toLowerCase()}.png`));
    }

    // Team B lime verification (Front & Back)
    await tab.eval(`window.__luxStudio.setTeam(0xc8ff2e)`);
    saveDataUrl(await tab.eval<string>(`window.__luxStudio.renderPersp(512, 768, 26, [0, 1.02, 5.10], [0, 1.00, 0], 1.45)`), join(OUT, "lux_lime_front.png"));
    saveDataUrl(await tab.eval<string>(`window.__luxStudio.renderPersp(512, 768, 26, [0, 1.02, -5.10], [0, 1.00, 0], 1.45)`), join(OUT, "lux_lime_back.png"));
    await tab.eval(`window.__luxStudio.setTeam(0xff4fd8)`);

    // 2. Bust & 4 facial expressions
    const exprs = ["smirk", "focus", "happy", "startled"] as const;
    for (const ex of exprs) {
      await tab.eval(`window.__luxStudio.setExpr(${JSON.stringify(ex)})`);
      const url = await tab.eval<string>(`window.__luxStudio.renderPersp(440, 440, 24, [0.22, 1.66, 1.45], [0, 1.64, 0], 1.15)`);
      saveDataUrl(url, join(OUT, `lux_expr_${ex}.png`));
    }
    await tab.eval(`window.__luxStudio.setExpr("smirk")`);

    // 3. Four-side ortho frames across ALL key animation clips
    if (DO_CLIPS) {
      const clipDir = join(OUT, "clip_frames");
      mkdirSync(clipDir, { recursive: true });
      await tab.eval(`window.__luxStudio.setBg("#31425f", false)`);
      const clipSamples: [string, number][] = [
        ["idle", 0.30],
        ["run", 0.00],
        ["run", 0.35],
        ["attack_ranged", 0.20],
        ["attack_ranged_2", 0.20],
        ["attack_ranged_3", 0.20],
        ["attack_melee", 0.25],
        ["attack_melee_2", 0.25],
        ["cast_line", 0.32],
        ["cast_cone", 0.30],
        ["cast_point", 0.34],
        ["cast_target", 0.28],
        ["cast_self", 0.50],
        ["dash", 0.18],
        ["hit", 0.30],
        ["uplink", 0.60],
        ["uplink_depart", 0.22],
        ["uplink_arrive", 0.14],
      ];
      const orthoDirs: [string, [number, number, number]][] = [
        ["F", [0, 1.02, 5.2]],
        ["R", [-5.2, 1.02, 0]],
        ["B", [0, 1.02, -5.2]],
        ["L", [5.2, 1.02, 0]],
      ];
      const manifest: { label: string; files: string[] }[] = [];
      for (const [cn, ts] of clipSamples) {
        if (!info.clips.includes(cn)) continue;
        const expr = cn === "hit" ? "startled" : cn.startsWith("attack") || cn.startsWith("cast") ? "focus" : "smirk";
        await tab.eval(`window.__luxStudio.setExpr(${JSON.stringify(expr)})`);
        await tab.eval(`window.__luxStudio.play(${JSON.stringify(cn)}, ${ts})`);
        const rf: string[] = [];
        for (const [dl, dp] of orthoDirs) {
          const url = await tab.eval<string>(`window.__luxStudio.renderOrtho(260, 260, 1.32, ${JSON.stringify(dp)}, [0, 1.02, 0], 0.95)`);
          const fname = `clip_${cn}_${Math.round(ts * 100)}_${dl}.png`;
          saveDataUrl(url, join(clipDir, fname));
          rf.push(fname);
        }
        manifest.push({ label: `${cn} @ ${ts.toFixed(2)}s`, files: rf });
      }
      writeFileSync(join(clipDir, "manifest.json"), JSON.stringify(manifest, null, 2) + "\n");
      console.log("Saved four-side clip frames to", clipDir);
    }
  } finally {
    if (chrome && chrome.exitCode === null) {
      try { process.kill(-chrome.pid!, "SIGKILL"); } catch {}
    }
    await vite.close();
    rmSync(tmpDir, { recursive: true, force: true });
  }
}

main().catch((e) => { console.error(e); process.exit(1); });

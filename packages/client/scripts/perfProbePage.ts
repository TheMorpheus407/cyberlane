// The page side of perfProbe.ts: plain JavaScript run in the page, the same in Chromium and Firefox. It changes no
// behaviour of the game: it only wraps functions to time them.

/**
 * Runs before the page's own scripts: times every animation-frame, timer and WebSocket-message callback, and keeps
 * the bytes of every texture and renderbuffer the page allocates on the GPU (deleted ones leave the sum).
 */
export const PRELOAD = `(() => {
  const P = window.__perf = { raf: 0, rafMs: 0, timer: 0, timerMs: 0, ws: 0, wsMs: 0, gpuBytes: 0 };
  const wrap = (fn, k) => function (...a) { const t = performance.now(); try { return fn.apply(this, a); } finally { P[k]++; P[k + "Ms"] += performance.now() - t; } };
  const raf = window.requestAnimationFrame.bind(window);
  window.requestAnimationFrame = (cb) => raf(wrap(cb, "raf"));
  for (const name of ["setTimeout", "setInterval"]) {
    const orig = window[name].bind(window);
    window[name] = (cb, ms, ...a) => orig(typeof cb === "function" ? wrap(cb, "timer") : cb, ms, ...a);
  }
  const add = WebSocket.prototype.addEventListener;
  WebSocket.prototype.addEventListener = function (type, cb, o) { return add.call(this, type, type === "message" && typeof cb === "function" ? wrap(cb, "ws") : cb, o); };
  const on = Object.getOwnPropertyDescriptor(WebSocket.prototype, "onmessage");
  Object.defineProperty(WebSocket.prototype, "onmessage", { configurable: true, get() { return on.get.call(this); }, set(cb) { on.set.call(this, typeof cb === "function" ? wrap(cb, "ws") : cb); } });
  const G = window.WebGL2RenderingContext && WebGL2RenderingContext.prototype;
  if (!G) return;
  const BPP = { 0x8229: 1, 0x822b: 2, 0x822d: 2, 0x822f: 4, 0x822e: 4, 0x881a: 8, 0x8814: 16, 0x81a5: 2, 0x81a6: 4, 0x8cac: 4, 0x88f0: 4, 0x8cad: 8, 0x8c3a: 4 };
  const bpp = (fmt, type) => BPP[fmt] ?? (type === 0x140b ? 8 : type === 0x1406 ? 16 : 4);
  const sizes = new Map(), bound = new Map(), units = new Map();
  let unit = 0x84c0, rb = null;
  const put = (obj, key, bytes) => { if (!obj) return; let m = sizes.get(obj); if (!m) sizes.set(obj, (m = new Map())); P.gpuBytes += bytes - (m.get(key) ?? 0); m.set(key, bytes); };
  const tex = (target) => bound.get(unit + ":" + (target >= 0x8515 && target <= 0x851a ? 0x8513 : target));
  const free = (obj) => { const m = sizes.get(obj); if (m) for (const b of m.values()) P.gpuBytes -= b; sizes.delete(obj); };
  const hook = (name, fn) => { const orig = G[name]; G[name] = function (...a) { fn.apply(this, a); return orig.apply(this, a); }; };
  hook("activeTexture", (u) => { unit = u; });
  hook("bindTexture", (target, t) => { bound.set(unit + ":" + target, t); });
  hook("deleteTexture", free);
  hook("deleteRenderbuffer", free);
  hook("bindRenderbuffer", (_t, r) => { rb = r; });
  hook("texStorage2D", (target, levels, fmt, w, h) => { let s = 0; for (let l = 0; l < levels; l++) s += Math.max(1, w >> l) * Math.max(1, h >> l) * bpp(fmt); put(tex(target), "s" + target, s * (target === 0x8513 ? 6 : 1)); });
  hook("texStorage3D", (target, levels, fmt, w, h, d) => { let s = 0; for (let l = 0; l < levels; l++) s += Math.max(1, w >> l) * Math.max(1, h >> l) * (target === 0x8c1a ? d : Math.max(1, d >> l)) * bpp(fmt); put(tex(target), "s", s); });
  hook("texImage2D", (target, level, fmt, ...r) => { const src = r.length >= 6 ? null : r[2]; const w = src ? (src.videoWidth || src.width) : r[0], h = src ? (src.videoHeight || src.height) : r[1]; put(tex(target), target + ":" + level, w * h * bpp(fmt, src ? r[1] : r[4])); });
  hook("texImage3D", (target, level, fmt, w, h, d, _b, _f, type) => { put(tex(target), "l" + level, w * h * d * bpp(fmt, type)); });
  hook("compressedTexImage2D", (target, level, _fmt, _w, _h, _b, data) => { put(tex(target), target + ":" + level, data?.byteLength ?? 0); });
  hook("renderbufferStorage", (_t, fmt, w, h) => { put(rb, "rb", w * h * bpp(fmt)); });
  hook("renderbufferStorageMultisample", (_t, n, fmt, w, h) => { put(rb, "rb", w * h * bpp(fmt) * Math.max(1, n)); });
})()`;

/**
 * Wraps the match's per-frame work by kind. Only the outermost wrapped call counts, so a render pass that calls
 * renderer.render is counted once; what the frame does outside all of them is the frame's own glue ("frame").
 */
export const BUCKETS = `(() => {
  const g = window.__cyber.game();
  const kinds = {
    predict: ["predictor.update", "attackPred.update", "timeline.at", "contactViews.advance", ".updateQueuedCast", ".flushHeld"],
    scene: ["units.sync", "structures.update", "kitView.update", "scene.updateMatrixWorld", "fog.ease", ".updateObjectives", ".syncUplinks", "rig.update", ".updateHoles", ".updateWorld"],
    effects: ["fx.draw", "castPred.draw", "holo.begin", "holo.end", "figureFx.update", "figureFxRenderer.update", "uplinkFxRenderer.update", "sudoFx.update", "vfx.update", "effects.update", ".processEvents", ".drawDirectStrikes", "attackPred.draw"],
    ui: ["hud.update", "bar.update", "bar.assign", "shop.update", "recap.update", "minimap.draw", ".updateNames", "combat.numbers.draw", "bars.begin", "bars.end", "units.bars", "input.sync", "input.drawCaptureHint", "hud.transients.sync", "plateSmoother.apply"],
    audio: ["matchAudio.onFrame"],
    render: ["streetOptics.draw", "heroDepth.draw", "coreOcclusion.draw", "actorRim.draw", "bloom.draw", "renderer.render", "bars.render"],
  };
  const S = window.__frames = { frames: 0, ms: 0, gaps: [], last: 0, kinds: {}, calls: {}, missing: [] };
  let depth = 0;
  const info = g.renderer.info.render;
  for (const [kind, paths] of Object.entries(kinds)) {
    S.kinds[kind] = 0;
    for (const path of paths) {
      const parts = path.split(".");
      const method = parts.pop();
      const owner = parts.filter(Boolean).reduce((o, k) => (o == null ? o : o[k]), g);
      const orig = owner?.[method];
      if (typeof orig !== "function") { S.missing.push(path); continue; }
      owner[method] = function (...a) {
        if (depth > 0) return orig.apply(this, a);
        depth++;
        const t = performance.now(), c = info.calls;
        try { return orig.apply(this, a); } finally {
          depth--;
          S.kinds[kind] += performance.now() - t;
          if (kind === "render") S.calls[path] = (S.calls[path] ?? 0) + info.calls - c;
        }
      };
    }
  }
  const frame = g.frame;
  g.frame = (now) => {
    const t = performance.now();
    frame(now);
    S.ms += performance.now() - t;
    S.frames++;
    if (S.last) S.gaps.push(now - S.last);
    S.last = now;
  };
  window.__framesReset = () => { S.frames = 0; S.ms = 0; S.gaps = []; S.last = 0; for (const k in S.kinds) S.kinds[k] = 0; S.calls = {}; };
  return S.missing;
})()`;

/**
 * Which materials make three look up their program again (it asks the material for its cache key each time), per
 * frame over one second, with what their meshes are (skinned, instanced, plain) and whether they use lights.
 */
export const PROGRAM_CHURN = `new Promise((done) => {
  const g = window.__cyber.game();
  const seen = new Map();
  g.scene.traverse((o) => {
    for (const mat of [o.material].flat()) {
      if (!mat) continue;
      let s = seen.get(mat);
      if (!s) {
        const key = mat.customProgramCacheKey;
        s = { calls: 0, name: mat.type + ":" + (mat.name || "") + (mat.lights ? " lights" : ""), kinds: new Set(), key, own: Object.hasOwn(mat, "customProgramCacheKey") };
        seen.set(mat, s);
        mat.customProgramCacheKey = function () { s.calls++; return key.call(this); };
      }
      s.kinds.add(o.isSkinnedMesh ? "skinned" : o.isInstancedMesh ? "instanced" : o.type);
    }
  });
  const f0 = g.perf.frames;
  setTimeout(() => {
    const frames = Math.max(1, g.perf.frames - f0);
    for (const [mat, s] of seen) { if (s.own) mat.customProgramCacheKey = s.key; else delete mat.customProgramCacheKey; }
    const rows = [...seen.values()].filter((s) => s.calls > 0).map((s) => [s.name + " [" + [...s.kinds].join(",") + "]", +(s.calls / frames).toFixed(2)]);
    done({ materials: seen.size, perFrame: rows.reduce((a, r) => a + r[1], 0), top: rows.sort((a, b) => b[1] - a[1]).slice(0, 25) });
  }, 1000);
})`;

/**
 * Work per frame that does not depend on how busy the machine is: WebGL calls by kind (what the GPU process or
 * Firefox's compositor has to carry out) and three.js's matrix and skeleton updates, counted over one second.
 */
export const WORK_COUNTS = `new Promise((done) => {
  const g = window.__cyber.game();
  let skinned = null;
  g.scene.traverse((o) => { if (o.isSkinnedMesh && !skinned) skinned = o; });
  const object3d = Object.getPrototypeOf(Object.getPrototypeOf(g.scene));
  const groups = [
    [WebGL2RenderingContext.prototype, { draw: ["drawElements", "drawArrays", "drawElementsInstanced", "drawArraysInstanced"], textureUpload: ["texSubImage2D", "texImage2D", "texSubImage3D"], bufferUpload: ["bufferSubData", "bufferData"], useProgram: ["useProgram"], bindTexture: ["bindTexture"] }],
    [WebGL2RenderingContext.prototype, { uniform: Object.getOwnPropertyNames(WebGL2RenderingContext.prototype).filter((n) => /^uniform(Matrix)?[1-4]/.test(n)) }],
    [object3d, { matrixCompose: ["updateMatrix"], worldMatrixWalk: ["updateWorldMatrix"] }],
    [Object.getPrototypeOf(g.scene.matrix), { matrixMultiply: ["multiplyMatrices"] }],
    ...(skinned ? [[Object.getPrototypeOf(skinned.skeleton), { skeletonUpdate: ["update"] }]] : []),
  ];
  const counts = {}, restore = [];
  for (const [proto, kinds] of groups) for (const [kind, names] of Object.entries(kinds)) {
    counts[kind] = 0;
    for (const name of names) {
      const orig = proto[name];
      if (typeof orig !== "function") continue;
      proto[name] = function (...a) { counts[kind]++; return orig.apply(this, a); };
      restore.push(() => { proto[name] = orig; });
    }
  }
  const f0 = g.perf.frames;
  setTimeout(() => {
    for (const r of restore) r();
    const frames = Math.max(1, g.perf.frames - f0);
    done(Object.fromEntries(Object.entries(counts).map(([k, v]) => [k, +(v / frames).toFixed(1)])));
  }, 1000);
})`;

/**
 * Before every render call of the scene for one second: does every object that call can draw (shown, with all its
 * ancestors), and every bone of a shown skinned mesh, carry the world matrix a full recomputation by three's rule
 * gives? Counts the objects and bones checked and those that differ (bit for bit).
 */
export const MATRIX_AUDIT = `new Promise((done) => {
  const g = window.__cyber.game();
  const M = g.scene.matrix.constructor;
  const out = { renderCalls: 0, objects: 0, bones: 0, differing: 0, examples: [] };
  let memo = new Map();
  const local = (o) => {
    if (!o.matrixAutoUpdate) return o.matrix;
    const m = new M().compose(o.position, o.quaternion, o.scale);
    if (o.pivot) { const p = o.pivot, e = m.elements; e[12] += p.x - e[0] * p.x - e[4] * p.y - e[8] * p.z; e[13] += p.y - e[1] * p.x - e[5] * p.y - e[9] * p.z; e[14] += p.z - e[2] * p.x - e[6] * p.y - e[10] * p.z; }
    return m;
  };
  const world = (o) => {
    let m = memo.get(o);
    if (m) return m;
    m = !o.matrixWorldAutoUpdate ? o.matrixWorld : o.parent === null ? local(o) : new M().multiplyMatrices(world(o.parent), local(o));
    memo.set(o, m);
    return m;
  };
  const check = (o, kind) => {
    out[kind]++;
    if (!world(o).equals(o.matrixWorld)) { out.differing++; if (out.examples.length < 8) out.examples.push(kind + ":" + o.type + ":" + (o.name || o.parent?.name || "")); }
  };
  const render = g.renderer.render;
  g.renderer.render = function (scene, camera) {
    if (scene === g.scene) {
      out.renderCalls++;
      memo = new Map();
      const bones = new Set();
      const walk = (o) => { if (!o.visible) return; if (o !== g.scene) check(o, "objects"); if (o.isSkinnedMesh) for (const b of o.skeleton.bones) bones.add(b); for (const c of o.children) walk(c); };
      walk(g.scene);
      for (const b of bones) check(b, "bones");
    }
    return render.call(this, scene, camera);
  };
  setTimeout(() => { g.renderer.render = render; done(out); }, 1000);
})`;

/**
 * One moment drawn several times within one task (the frame callbacks held, the clock and Math.random frozen):
 * as it is, after `apply` put the page in the other state, and after `revert` (the control: the drawings as it is
 * must agree among themselves). Returns how many pixels differ and the drawings as PNGs.
 */
export const sameFrame = (apply: string, revert: string): string => `new Promise((done) => {
  const g = window.__cyber.game();
  const gl = g.renderer.getContext();
  const raf = window.requestAnimationFrame, now = performance.now, random = Math.random;
  const held = [];
  window.requestAnimationFrame = (cb) => { held.push(cb); return 0; };
  setTimeout(() => {
    const at = now.call(performance);
    performance.now = () => at;
    const w = gl.drawingBufferWidth, h = gl.drawingBufferHeight;
    const draw = (keep) => {
      let seed = 7;
      Math.random = () => ((seed = (seed * 16807) % 2147483647) - 1) / 2147483646;
      for (const cb of held.splice(0)) cb(at);
      if (!keep) return null;
      const px = new Uint8Array(w * h * 4);
      gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, px);
      return { px, png: g.renderer.domElement.toDataURL("image/png") };
    };
    // The own figure stands where the prediction eases it to, and that easing goes on with every drawing even at a
    // frozen clock: differences are also counted outside a box around it.
    const dbg = g.debug(), own = dbg.toScreen(dbg.predicted.x, dbg.predicted.y), k = w / g.renderer.domElement.clientWidth;
    const box = { x0: (own.x - 140) * k, x1: (own.x + 140) * k, y0: h - (own.y + 90) * k, y1: h - (own.y - 280) * k };
    const diff = (a, b) => { let n = 0, max = 0, outside = 0; for (let i = 0; i < a.length; i += 4) { const d = Math.max(Math.abs(a[i] - b[i]), Math.abs(a[i + 1] - b[i + 1]), Math.abs(a[i + 2] - b[i + 2])); if (!d) continue; n++; if (d > max) max = d; const x = (i / 4) % w, y = Math.floor(i / 4 / w); if (x < box.x0 || x > box.x1 || y < box.y0 || y > box.y1) outside++; } return { pixels: n, max, outsideOwnFigure: outside }; };
    // Settle what eases towards its target, then compare only drawings two frames apart: the road's mirror and its
    // shadow take turns from frame to frame.
    for (let i = 0; i < 6; i++) draw(false);
    const a = draw(true);
    draw(false);
    const a2 = draw(true);
    { ${apply} }
    draw(false);
    const b = draw(true);
    { ${revert} }
    draw(false);
    const c = draw(true);
    performance.now = now;
    Math.random = random;
    window.requestAnimationFrame = raf;
    for (const cb of held.splice(0)) raf(cb);
    // Pixels the other state changed that differ in neither drawing of the control: what is not noise.
    let changeOnly = 0;
    for (let i = 0; i < a2.px.length; i += 4) {
      const same = (p, q) => p[i] === q[i] && p[i + 1] === q[i + 1] && p[i + 2] === q[i + 2];
      if (!same(a2.px, b.px) && same(a.px, a2.px) && same(a2.px, c.px)) changeOnly++;
    }
    done({ size: [w, h], control: [diff(a.px, a2.px), diff(a2.px, c.px)], change: diff(a2.px, b.px), changeOnly, asIs: a2.png, trial: b.png });
  }, 120);
})`;

/** The old state of the figures' skeletons: every skinned part (and the outline on it) with a skeleton of its own. */
export const SKELETON_PER_PART = [
  `const saved = window.__abSaved = [];
    for (const vis of g.units.visuals.values()) if (vis.figure) vis.figure.object.traverse((m) => {
      if (!m.isSkinnedMesh || m.parent?.isSkinnedMesh) return;
      const own = m.skeleton.clone();
      for (const part of [m, ...m.children.filter((c) => c.isSkinnedMesh)]) { saved.push([part, part.skeleton]); part.bind(own, part.bindMatrix); }
    })`,
  "for (const [part, skeleton] of window.__abSaved) part.bind(skeleton, part.bindMatrix)",
] as const;

/**
 * The old lights: seen only by passes on the default layer, so the passes on other layers saw none and three looked
 * up the lit materials' programs again every frame. (Their darkening in the mirror then has no light to darken.)
 */
export const LIGHTS_ON_DEFAULT_LAYER = [
  `const lights = window.__abLights = g.scene.children.filter((o) => o.isLight).map((l) => [l, l.layers.mask]);
    for (const [l] of lights) l.layers.set(0)`,
  "for (const [l, mask] of window.__abLights) l.layers.mask = mask",
] as const;

/** The old occlusion pass: three walked a body's matrices again for each body it drew there. */
export const OCCLUSION_WALKS_BODIES = [
  `const render = window.__abRender = g.renderer.render;
    g.renderer.render = function (scene, camera) { if (!scene.isScene) scene.updateMatrixWorld(); return render.call(this, scene, camera); }`,
  "g.renderer.render = window.__abRender",
] as const;

/** The old scene update: three's full walk over every object, hidden ones too, right after the frame's own. */
export const FULL_MATRIX_WALK = [
  `const kit = g.kitView, update = window.__abKit = kit.update;
    const full = Object.getPrototypeOf(Object.getPrototypeOf(g.scene)).updateMatrixWorld;
    kit.update = function (...a) { full.call(g.scene); return update.apply(this, a); }`,
  "g.kitView.update = window.__abKit",
] as const;

/** What the renderer holds and draws, read after a sample. */
export const RENDER_STATS = `(() => {
  const g = window.__cyber.game();
  const m = g.renderer.info.memory;
  const tris = { figures: 0, figureMeshes: 0, figureSkeletons: 0 };
  const skeletons = new Set();
  for (const vis of g.units.visuals.values()) {
    if (!vis.figure || !vis.group.visible) continue;
    vis.group.traverse((o) => {
      if (!o.isMesh || !o.visible) return;
      if (o.skeleton) skeletons.add(o.skeleton);
      tris.figureSkeletons = skeletons.size;
      tris.figureMeshes++;
      const geo = o.geometry;
      tris.figures += (geo.index ? geo.index.count : geo.attributes.position.count) / 3;
    });
  }
  // Materials whose program depends on the lights in the scene (three recomputes their program key whenever the
  // number of lights a render call sees changes).
  // What scene.updateMatrixWorld walks every frame: every object, drawn or not, and those whose matrix it recomposes.
  const graph = { objects: 0, worldUpdated: 0, worldUpdatedHidden: 0 };
  g.scene.traverse(() => graph.objects++);
  const walk = (o, force, hidden) => {
    const off = hidden || !o.visible;
    const update = force || o.matrixAutoUpdate || o.matrixWorldNeedsUpdate;
    if (update) { graph.worldUpdated++; if (off) graph.worldUpdatedHidden++; }
    for (const c of o.children) if (c.matrixWorldAutoUpdate || update) walk(c, update, off);
  };
  walk(g.scene, false, false);
  const lit = new Set();
  g.scene.traverseVisible((o) => { for (const mat of [o.material].flat()) if (mat && g.renderer.properties.get(mat).needsLights) lit.add(mat.type + ":" + (mat.name || mat.uuid.slice(0, 4))); });
  return { geometries: m.geometries, textures: m.textures, programs: g.renderer.info.programs?.length ?? 0, gpuMB: window.__perf.gpuBytes / 1048576, ...tris, graph, litMaterials: [...lit], perf: { ...g.perf } };
})()`;

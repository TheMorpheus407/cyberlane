#!/usr/bin/env python3
"""Repairs the faulty animation clips directly in the delivered GLB files.

    repair_clips.py --src-root <art_dir> --dst-root <art_dir> [--only=a,b,...]

Every mesh, skin, inverseBindMatrix, node hierarchy, socket, material and texture (including WebP) is copied
bit-for-bit untouched from the source GLB. Only the repaired animation tracks are rewritten (normalized,
hemisphere-continuous quaternions and float32 translations). Untouched clips and channels are preserved verbatim.

Fixes implemented:
  - node.glb:           adds missing fall + tumble + settle track for c_mast_01 in `destroyed`.
  - vending_mimic.glb:  grounds `death` (+35 cm hover -> 0 cm) and `move` (-6 cm dip -> 0 cm, 0.0 cm seam).
  - afk.glb:            lifts standing height (+5 cm across all 22 clips); fixes `death` (-64 cm leg plunge),
                        `respawn` (-37 cm crouch) and synthesizes in-character `victory` (mount-locked arms).
  - oma.glb:            lifts standing height (+3 cm across standing clips); fixes `death` (-50 cm left-leg
                        plunge) and synthesizes in-character `victory` (cane plant + proud salute).
  - magpie.glb:         fixes `death` (-45 cm left-leg plunge).
  - hush.glb:           grounds `death` (-29 cm), `respawn`, `uplink`, `uplink_depart`, `run` (-8..-9 cm).
  - mvp.glb:            replaces 0.4 s frozen T-pose in `cast_cone` with continuous balletic cone bloom;
                        grounds `death` (-26 cm), `respawn` (-21 cm), and minor attack dips.
  - lux.glb:            grounds `death` (-20 cm ponytail + -7 cm body) via smooth hip lift + gentle head level.
  - halo.glb:           replaces broken 110 deg fold / T-pose in `uplink_depart`, `respawn`, `victory` with a
                        clean theatrical stage bow while keeping existing wave and 360 spin + point; grounds `death`.
  - opal.glb:           replaces 5-frame hip-to-overhead left-arm tear in `attack_ranged`, `attack_ranged_2`,
                        `attack_ranged_3` with smooth distinct counterweight arcs; authors full athletic runway
                        `run` (planted ~3.3 m/s, 0.0 cm seam); synthesizes in-character `victory`; grounds `death`.
  - volty.glb:          grounds `death` (-18 cm) and `respawn` (-9 cm).
  - sudo.glb:           grounds `death` (-14 cm rear skirt plunge -> flat on pavement).
"""
from __future__ import annotations

import argparse
import json
import math
import os
import struct
from pathlib import Path

import numpy as np

LOOPS = ("idle", "run", "move", "channel", "stun", "uplink")
TYPES = {5126: "<f4", 5123: "<u2", 5121: "u1", 5125: "<u4", 5120: "i1", 5122: "<i2"}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

MODEL_PATHS = {
    "node": "world/gen/holdfast/node.glb",
    "vending_mimic": "models/field/units/vending_mimic.glb",
    "afk": "models/operatives/afk/afk.glb",
    "oma": "models/operatives/oma/oma.glb",
    "magpie": "models/operatives/magpie/magpie.glb",
    "hush": "models/operatives/hush/hush.glb",
    "mvp": "models/operatives/mvp/mvp.glb",
    "lux": "models/operatives/lux/lux.glb",
    "halo": "models/operatives/halo/halo.glb",
    "opal": "models/operatives/opal/opal.glb",
    "volty": "models/operatives/volty/volty.glb",
    "sudo": "models/operatives/sudo/sudo.glb",
}


# ---- Quaternion & Math Utilities -------------------------------------------------------------------------------

def qnorm(q: np.ndarray) -> np.ndarray:
    q = np.asarray(q, dtype=np.float64)
    n = np.linalg.norm(q, axis=-1, keepdims=True)
    return q / np.maximum(n, 1e-12)


def qconj(q: np.ndarray) -> np.ndarray:
    q = np.asarray(q, dtype=np.float64)
    out = q.copy()
    out[..., :3] = -out[..., :3]
    return out


def qmul(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    a = np.asarray(a, dtype=np.float64)
    b = np.asarray(b, dtype=np.float64)
    ax, ay, az, aw = a[..., 0], a[..., 1], a[..., 2], a[..., 3]
    bx, by, bz, bw = b[..., 0], b[..., 1], b[..., 2], b[..., 3]
    return np.stack([
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    ], axis=-1)


def qrot(q: np.ndarray, v: np.ndarray) -> np.ndarray:
    q = qnorm(q)
    v = np.asarray(v, dtype=np.float64)
    u = q[..., :3]
    w = q[..., 3:4]
    t = 2.0 * np.cross(u, v)
    return v + w * t + np.cross(u, t)


def qaxis(axis, rad) -> np.ndarray:
    ax = np.asarray(axis, dtype=np.float64)
    ax = ax / np.maximum(np.linalg.norm(ax, axis=-1, keepdims=True), 1e-12)
    half = 0.5 * np.asarray(rad, dtype=np.float64)
    s = np.sin(half)
    c = np.cos(half)
    if half.ndim == 0 and ax.ndim == 1:
        return np.array([ax[0] * s, ax[1] * s, ax[2] * s, c], dtype=np.float64)
    if ax.ndim == 1:
        ax = np.broadcast_to(ax, half.shape + (3,))
    return np.concatenate([ax * s[..., None], c[..., None]], axis=-1)


def qeuler_xyz(rx_deg, ry_deg, rz_deg) -> np.ndarray:
    """Intrinsic Z*Y*X = extrinsic X then Y then Z (matches q_to_euler_xyz)."""
    qx = qaxis([1.0, 0.0, 0.0], np.radians(rx_deg))
    qy = qaxis([0.0, 1.0, 0.0], np.radians(ry_deg))
    qz = qaxis([0.0, 0.0, 1.0], np.radians(rz_deg))
    return qnorm(qmul(qz, qmul(qy, qx)))


def qfrom_to(u: np.ndarray, v: np.ndarray) -> np.ndarray:
    u = np.asarray(u, dtype=np.float64)
    v = np.asarray(v, dtype=np.float64)
    u = u / np.maximum(np.linalg.norm(u, axis=-1, keepdims=True), 1e-12)
    v = v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)
    dot = np.sum(u * v, axis=-1)
    if u.ndim == 1:
        if dot < -0.999999:
            ortho = np.array([1.0, 0.0, 0.0]) if abs(u[0]) < 0.9 else np.array([0.0, 1.0, 0.0])
            ax = np.cross(u, ortho)
            ax /= np.linalg.norm(ax)
            return np.array([ax[0], ax[1], ax[2], 0.0])
        c = np.cross(u, v)
        return qnorm(np.array([c[0], c[1], c[2], 1.0 + dot]))
    out = np.empty(u.shape[:-1] + (4,), dtype=np.float64)
    for k in range(len(u)):
        out[k] = qfrom_to(u[k], v[k])
    return out


def qslerp_single(a: np.ndarray, b: np.ndarray, f: float) -> np.ndarray:
    a = qnorm(a)
    b = qnorm(b)
    d = float(np.dot(a, b))
    if d < 0.0:
        b, d = -b, -d
    if d > 0.9995:
        return qnorm(a + (b - a) * f)
    th = math.acos(min(1.0, d))
    return qnorm((math.sin((1.0 - f) * th) * a + math.sin(f * th) * b) / math.sin(th))


def qslerp_arr(a: np.ndarray, b: np.ndarray, f: np.ndarray) -> np.ndarray:
    a = qnorm(np.broadcast_to(a, (len(f), 4)).copy())
    b = qnorm(np.broadcast_to(b, (len(f), 4)).copy())
    d = np.sum(a * b, axis=-1)
    b = np.where(d[:, None] < 0.0, -b, b)
    d = np.abs(d)
    f = np.asarray(f, dtype=np.float64)
    out = np.empty_like(a)
    lin = d > 0.9995
    if np.any(lin):
        out[lin] = qnorm(a[lin] + (b[lin] - a[lin]) * f[lin, None])
    if np.any(~lin):
        th = np.arccos(np.clip(d[~lin], -1.0, 1.0))
        st = np.sin(th)
        wa = np.sin((1.0 - f[~lin]) * th) / st
        wb = np.sin(f[~lin] * th) / st
        out[~lin] = qnorm(a[~lin] * wa[:, None] + b[~lin] * wb[:, None])
    return out


def qhemi(q: np.ndarray) -> np.ndarray:
    q = qnorm(q.copy())
    for k in range(1, len(q)):
        if float(np.dot(q[k - 1], q[k])) < 0.0:
            q[k] = -q[k]
    return q


def qmat_batch(q: np.ndarray) -> np.ndarray:
    q = qnorm(q)
    x, y, z, w = q[..., 0], q[..., 1], q[..., 2], q[..., 3]
    m = np.empty(q.shape[:-1] + (3, 3), dtype=np.float64)
    m[..., 0, 0] = 1 - 2 * (y * y + z * z)
    m[..., 0, 1] = 2 * (x * y - z * w)
    m[..., 0, 2] = 2 * (x * z + y * w)
    m[..., 1, 0] = 2 * (x * y + z * w)
    m[..., 1, 1] = 1 - 2 * (x * x + z * z)
    m[..., 1, 2] = 2 * (y * z - x * w)
    m[..., 2, 0] = 2 * (x * z - y * w)
    m[..., 2, 1] = 2 * (y * z + x * w)
    m[..., 2, 2] = 1 - 2 * (x * x + y * y)
    return m


def q_angle_deg(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    d = np.clip(np.abs(np.sum(qnorm(a) * qnorm(b), axis=-1)), 0.0, 1.0)
    return np.degrees(2.0 * np.arccos(d))


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    u = np.clip((x - edge0) / max(edge1 - edge0, 1e-9), 0.0, 1.0)
    return u * u * (3.0 - 2.0 * u)


def smootherstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    u = np.clip((x - edge0) / max(edge1 - edge0, 1e-9), 0.0, 1.0)
    return u * u * u * (u * (u * 6.0 - 15.0) + 10.0)


EASE = {
    "lin": lambda u: u,
    "io": lambda u: u * u * (3.0 - 2.0 * u),
    "io5": lambda u: u * u * u * (u * (u * 6.0 - 15.0) + 10.0),
    "in": lambda u: u * u,
    "out": lambda u: 1.0 - (1.0 - u) ** 2,
    "snap": lambda u: 1.0 - (1.0 - u) ** 4,
    "back": lambda u: 1.0 + 2.2 * (u - 1.0) ** 3 + 1.2 * (u - 1.0) ** 2,
}


def key_curve(keys: list[tuple], t: np.ndarray) -> np.ndarray:
    """Evaluate piecewise eased scalar or vector keys: [(time, val[, ease]), ...]."""
    first = np.asarray(keys[0][1], dtype=np.float64)
    shape = (len(t),) + first.shape
    out = np.broadcast_to(first, shape).copy()
    for a, b in zip(keys, keys[1:]):
        t0, v0 = float(a[0]), np.asarray(a[1], dtype=np.float64)
        t1, v1 = float(b[0]), np.asarray(b[1], dtype=np.float64)
        ease = b[2] if len(b) > 2 else "io"
        if t1 <= t0:
            out[t >= t1] = v1
            continue
        seg = (t > t0) & (t <= t1)
        u = (t[seg] - t0) / (t1 - t0)
        w = EASE[ease](u)
        while w.ndim < out.ndim:
            w = w[..., None]
        out[seg] = v0 + (v1 - v0) * w
        out[t > t1] = v1
    return out


# ---- Lossless GLB Model Representation -------------------------------------------------------------------------

class GLBModel:
    """Loads a GLB, allows exact LBS skinning & track editing, and writes back losslessly."""

    def __init__(self, path: str | Path):
        self.path = Path(path)
        with open(self.path, "rb") as f:
            f.read(12)
            n, _ = struct.unpack("<I4s", f.read(8))
            self.doc = json.loads(f.read(n))
            n, _ = struct.unpack("<I4s", f.read(8))
            self.blob = f.read(n)

        self.nodes = self.doc["nodes"]
        self.name_to_node = {n.get("name"): i for i, n in enumerate(self.nodes) if n.get("name")}
        self.parent: dict[int, int] = {}
        for i, n in enumerate(self.nodes):
            for c in n.get("children", []):
                self.parent[c] = i
        self.order: list[int] = []
        stack = list(self.doc["scenes"][self.doc.get("scene", 0)]["nodes"])
        while stack:
            i = stack.pop()
            self.order.append(i)
            stack.extend(self.nodes[i].get("children", []))

        # Rest local & world transforms
        self.rest_t = np.array([n.get("translation", [0.0, 0.0, 0.0]) for n in self.nodes], dtype=np.float64)
        self.rest_q = np.array([n.get("rotation", [0.0, 0.0, 0.0, 1.0]) for n in self.nodes], dtype=np.float64)
        self.rest_s = np.array([n.get("scale", [1.0, 1.0, 1.0]) for n in self.nodes], dtype=np.float64)
        self.rest_world = self._compute_rest_world()

        # Preload skinned mesh pieces for fast exact LBS evaluation
        self.pieces = []
        for node in self.nodes:
            if "skin" not in node or "mesh" not in node:
                continue
            skin = self.doc["skins"][node["skin"]]
            inv = self.accessor(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
            for prim in self.doc["meshes"][node["mesh"]]["primitives"]:
                at = prim["attributes"]
                if "JOINTS_0" not in at:
                    continue
                pos = self.accessor(at["POSITION"])
                pos4 = np.concatenate([pos, np.ones((len(pos), 1))], axis=1)
                jidx = self.accessor(at["JOINTS_0"]).astype(int)
                wts = self.accessor(at["WEIGHTS_0"])
                self.pieces.append((skin["joints"], inv, pos4, jidx, wts))

        # Parse all animations into editable dicts: name -> {(node, path): (times, values, interp)}
        self.clips: list[tuple[str, dict[tuple[int, str], tuple[np.ndarray, np.ndarray, str]]]] = []
        self.clip_map: dict[str, dict[tuple[int, str], tuple[np.ndarray, np.ndarray, str]]] = {}
        for anim in self.doc.get("animations", []):
            name = anim.get("name", f"clip{len(self.clips)}")
            tracks: dict[tuple[int, str], tuple[np.ndarray, np.ndarray, str]] = {}
            for ch in anim["channels"]:
                s = anim["samplers"][ch["sampler"]]
                ts = self.accessor(s["input"])[:, 0]
                vs = self.accessor(s["output"])
                interp = s.get("interpolation", "LINEAR")
                if interp == "CUBICSPLINE":
                    vs = vs[1::3]
                    interp = "LINEAR"
                vs = vs[:len(ts)]
                tracks[(ch["target"]["node"], ch["target"]["path"])] = (ts.copy(), vs.copy(), interp)
            self.clips.append((name, tracks))
            self.clip_map[name] = tracks

    def accessor(self, index: int) -> np.ndarray:
        a = self.doc["accessors"][index]
        view = self.doc["bufferViews"][a["bufferView"]]
        width, dtype = WIDTH[a["type"]], np.dtype(TYPES[a["componentType"]])
        offset = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        item = dtype.itemsize * width
        stride = view.get("byteStride", 0) or item
        raw = np.frombuffer(self.blob, dtype="u1", count=stride * (a["count"] - 1) + item, offset=offset)
        idx = (np.arange(a["count"])[:, None] * stride + np.arange(item)[None, :]).ravel()
        vals = np.frombuffer(raw[idx].tobytes(), dtype=dtype).reshape(a["count"], width).astype(np.float64)
        if a.get("normalized"):
            vals /= np.iinfo(dtype).max
        return vals

    def _compute_rest_world(self) -> dict[int, np.ndarray]:
        w: dict[int, np.ndarray] = {}
        for i in self.order:
            n = self.nodes[i]
            if "matrix" in n:
                loc = np.array(n["matrix"], dtype=np.float64).reshape(4, 4).T
            else:
                loc = np.eye(4)
                loc[:3, :3] = qmat_batch(self.rest_q[i]) * self.rest_s[i]
                loc[:3, 3] = self.rest_t[i]
            w[i] = w[self.parent[i]] @ loc if i in self.parent else loc
        return w

    def rest_pos(self, name: str) -> np.ndarray:
        return self.rest_world[self.name_to_node[name]][:3, 3].copy()

    def clip_times(self, clip_name: str, fps: int | None = None) -> np.ndarray:
        tracks = self.clip_map[clip_name]
        end = max(float(ts[-1]) for ts, _, _ in tracks.values())
        if fps is not None:
            n = int(round(end * fps)) + 1
            return np.linspace(0.0, end, n)
        best = max(tracks.values(), key=lambda x: len(x[0]))[0]
        if len(best) > 2:
            return best.copy()
        return np.linspace(0.0, end, int(round(end * 60)) + 1)

    @staticmethod
    def sample_track(times: np.ndarray, values: np.ndarray, at: np.ndarray, is_rot: bool, interp: str = "LINEAR") -> np.ndarray:
        if len(times) == 1:
            return np.repeat(values[:1], len(at), axis=0)
        k = np.clip(np.searchsorted(times, at, side="right") - 1, 0, len(times) - 2)
        if interp == "STEP":
            return values[k].copy()
        f = np.clip((at - times[k]) / np.maximum(times[k + 1] - times[k], 1e-9), 0.0, 1.0)
        a, b = values[k], values[k + 1]
        if is_rot:
            return qslerp_arr(a, b, f)
        return a + (b - a) * f[:, None]

    def sample_clip_node(self, clip_name: str, node_name: str, path: str, at: np.ndarray) -> np.ndarray:
        ni = self.name_to_node[node_name]
        tr = self.clip_map[clip_name].get((ni, path))
        if tr is None:
            base = self.rest_t[ni] if path == "translation" else (self.rest_q[ni] if path == "rotation" else self.rest_s[ni])
            return np.tile(base, (len(at), 1))
        return self.sample_track(tr[0], tr[1], at, path == "rotation", tr[2])

    def set_track(self, clip_name: str, node_name: str, path: str, times: np.ndarray, values: np.ndarray, interp: str = "LINEAR"):
        ni = self.name_to_node[node_name]
        v = qhemi(values) if path == "rotation" else np.asarray(values, dtype=np.float64)
        self.clip_map[clip_name][(ni, path)] = (np.asarray(times, dtype=np.float64), v, interp)

    def eval_world(self, clip_name: str, at: np.ndarray) -> tuple[dict[int, np.ndarray], dict[int, np.ndarray]]:
        """Evaluate world 4x4 matrices and world quaternions for every node at `at`."""
        tracks = self.clip_map[clip_name]
        world: dict[int, np.ndarray] = {}
        world_q: dict[int, np.ndarray] = {}
        n_at = len(at)
        for i in self.order:
            node = self.nodes[i]
            local = np.tile(np.eye(4), (n_at, 1, 1))
            if "matrix" in node:
                local[:] = np.array(node["matrix"], dtype=np.float64).reshape(4, 4).T
                q = np.tile([0.0, 0.0, 0.0, 1.0], (n_at, 1))
            else:
                tt = tracks.get((i, "translation"))
                qt = tracks.get((i, "rotation"))
                st = tracks.get((i, "scale"))
                t = self.sample_track(tt[0], tt[1], at, False, tt[2]) if tt else np.tile(self.rest_t[i], (n_at, 1))
                q = self.sample_track(qt[0], qt[1], at, True, qt[2]) if qt else np.tile(self.rest_q[i], (n_at, 1))
                s = self.sample_track(st[0], st[1], at, False, st[2]) if st else np.tile(self.rest_s[i], (n_at, 1))
                local[:, :3, :3] = qmat_batch(q) * s[:, None, :]
                local[:, :3, 3] = t
            if i in self.parent:
                p = self.parent[i]
                world[i] = world[p] @ local
                world_q[i] = qnorm(qmul(world_q[p], q))
            else:
                world[i] = local
                world_q[i] = qnorm(q)
        return world, world_q

    def eval_lowest_y(self, clip_name: str, at: np.ndarray) -> tuple[np.ndarray, float]:
        """Exact LBS lowest vertex Y per sample time, plus first-to-last vertex seam distance."""
        world, _ = self.eval_world(clip_name, at)
        lowest = np.full(len(at), np.inf, dtype=np.float64)
        seam = 0.0
        n_at = len(at)
        for joints, inv, pos4, jidx, wts in self.pieces:
            skinning = np.stack([world[j] for j in joints], axis=1) @ inv[None]  # [T, J, 4, 4]
            # Fast Y-only LBS for all frames (row 1 of 4x4 matrix)
            sy = skinning[:, :, 1, :]  # [T, J, 4]
            for k in range(n_at):
                my = (sy[k][jidx] * wts[:, :, None]).sum(axis=1)  # [V, 4]
                y = np.einsum("vj,vj->v", my, pos4)
                lowest[k] = min(lowest[k], float(y.min()))
            # Exact 3D seam between first and last frame
            m0 = (skinning[0][jidx] * wts[:, :, None, None]).sum(axis=1)
            m1 = (skinning[-1][jidx] * wts[:, :, None, None]).sum(axis=1)
            p0 = np.einsum("vij,vj->vi", m0, pos4)[:, :3]
            p1 = np.einsum("vij,vj->vi", m1, pos4)[:, :3]
            seam = max(seam, float(np.linalg.norm(p1 - p0, axis=1).max()))
        return lowest, seam

    def write(self, out_path: str | Path) -> int:
        """Write lossless GLB keeping all non-animation buffers bit-for-bit identical."""
        out_path = Path(out_path)
        gltf = json.loads(json.dumps(self.doc))
        old_bvs = gltf.get("bufferViews", [])
        old_accs = gltf.get("accessors", [])

        # Collect non-animation references
        acc_used: set[int] = set()
        bv_used: set[int] = set()
        for m in gltf.get("meshes", []):
            for prim in m.get("primitives", []):
                for idx in prim.get("attributes", {}).values():
                    acc_used.add(idx)
                if "indices" in prim:
                    acc_used.add(prim["indices"])
                for tgt in prim.get("targets", []):
                    for idx in tgt.values():
                        acc_used.add(idx)
        for sk in gltf.get("skins", []):
            if "inverseBindMatrices" in sk:
                acc_used.add(sk["inverseBindMatrices"])
        for img in gltf.get("images", []):
            if "bufferView" in img:
                bv_used.add(img["bufferView"])
        for ai in acc_used:
            a = old_accs[ai]
            if "bufferView" in a:
                bv_used.add(a["bufferView"])
            if "sparse" in a:
                sp = a["sparse"]
                if "indices" in sp and "bufferView" in sp["indices"]:
                    bv_used.add(sp["indices"]["bufferView"])
                if "values" in sp and "bufferView" in sp["values"]:
                    bv_used.add(sp["values"]["bufferView"])

        buf = bytearray()
        new_bvs: list[dict] = []
        bv_map: dict[int, int] = {}
        for old_i in sorted(bv_used):
            bv = dict(old_bvs[old_i])
            off = bv.get("byteOffset", 0)
            length = bv["byteLength"]
            while len(buf) % 4:
                buf.append(0)
            bv["byteOffset"] = len(buf)
            buf.extend(self.blob[off:off + length])
            bv_map[old_i] = len(new_bvs)
            new_bvs.append(bv)

        new_accs: list[dict] = []
        acc_map: dict[int, int] = {}
        for old_i in sorted(acc_used):
            a = dict(old_accs[old_i])
            if "bufferView" in a:
                a["bufferView"] = bv_map[a["bufferView"]]
            if "sparse" in a:
                sp = json.loads(json.dumps(a["sparse"]))
                if "indices" in sp and "bufferView" in sp["indices"]:
                    sp["indices"]["bufferView"] = bv_map[sp["indices"]["bufferView"]]
                if "values" in sp and "bufferView" in sp["values"]:
                    sp["values"]["bufferView"] = bv_map[sp["values"]["bufferView"]]
                a["sparse"] = sp
            acc_map[old_i] = len(new_accs)
            new_accs.append(a)

        # Remap non-animation indices
        for m in gltf.get("meshes", []):
            for prim in m.get("primitives", []):
                prim["attributes"] = {k: acc_map[v] for k, v in prim.get("attributes", {}).items()}
                if "indices" in prim:
                    prim["indices"] = acc_map[prim["indices"]]
                for tgt in prim.get("targets", []):
                    for k in list(tgt.keys()):
                        tgt[k] = acc_map[tgt[k]]
        for sk in gltf.get("skins", []):
            if "inverseBindMatrices" in sk:
                sk["inverseBindMatrices"] = acc_map[sk["inverseBindMatrices"]]
        for img in gltf.get("images", []):
            if "bufferView" in img:
                img["bufferView"] = bv_map[img["bufferView"]]

        def push_acc(arr: np.ndarray, acc_type: str, minmax: bool = False) -> int:
            raw = np.ascontiguousarray(arr, dtype=np.float32)
            while len(buf) % 4:
                buf.append(0)
            byte_off = len(buf)
            rb = raw.tobytes()
            buf.extend(rb)
            bv_i = len(new_bvs)
            new_bvs.append({"buffer": 0, "byteLength": len(rb), "byteOffset": byte_off})
            acc = {"bufferView": bv_i, "componentType": 5126, "count": int(raw.shape[0]), "type": acc_type}
            if minmax:
                if acc_type == "SCALAR":
                    acc["min"] = [float(raw.min())]
                    acc["max"] = [float(raw.max())]
                else:
                    acc["min"] = [float(x) for x in raw.min(axis=0)]
                    acc["max"] = [float(x) for x in raw.max(axis=0)]
            acc_i = len(new_accs)
            new_accs.append(acc)
            return acc_i

        time_cache: dict[bytes, int] = {}
        animations = []
        for cname, tracks in self.clips:
            channels = []
            samplers = []
            for (ni, path), (ts, vs, interp) in sorted(tracks.items()):
                t_arr = np.ascontiguousarray(ts, dtype=np.float32)
                t_key = t_arr.tobytes()
                if t_key not in time_cache:
                    time_cache[t_key] = push_acc(t_arr, "SCALAR", minmax=True)
                t_acc = time_cache[t_key]
                acc_type = "VEC4" if path == "rotation" else "VEC3"
                v_arr = qhemi(vs) if path == "rotation" else vs
                v_acc = push_acc(v_arr, acc_type, minmax=False)
                s_i = len(samplers)
                samplers.append({"input": t_acc, "interpolation": interp, "output": v_acc})
                channels.append({"sampler": s_i, "target": {"node": ni, "path": path}})
            animations.append({"name": cname, "channels": channels, "samplers": samplers})

        while len(buf) % 4:
            buf.append(0)
        gltf["bufferViews"] = new_bvs
        gltf["accessors"] = new_accs
        gltf["buffers"] = [{"byteLength": len(buf)}]
        gltf["animations"] = animations

        json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
        while len(json_bytes) % 4:
            json_bytes += b" "
        total_len = 12 + 8 + len(json_bytes) + 8 + len(buf)
        header = struct.pack("<4sII", b"glTF", 2, total_len)
        chunk0 = struct.pack("<II", len(json_bytes), 0x4E4F534A) + json_bytes
        chunk1 = struct.pack("<II", len(buf), 0x004E4942) + bytes(buf)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_bytes(header + chunk0 + chunk1)
        return total_len


# ---- Analytical 2-Bone IK & Smooth Grounding -------------------------------------------------------------------

def solve_2bone_ik(
    model: GLBModel,
    clip_name: str,
    at: np.ndarray,
    upper_name: str,
    lower_name: str,
    end_name: str,
    target_world: np.ndarray,
    pole_world: np.ndarray,
    max_stretch: float = 0.992,
) -> tuple[np.ndarray, np.ndarray]:
    """Solve exact local rotations for (upper, lower) so `end` reaches `target_world` with hinge toward `pole_world`.

    Assumes identity rest rotations on joints (true for all Cyberlane Operative GLBs).
    Reads the current world transform of upper's parent from `clip_name`.
    """
    world, world_q = model.eval_world(clip_name, at)
    u_i = model.name_to_node[upper_name]
    l_i = model.name_to_node[lower_name]
    e_i = model.name_to_node[end_name]
    p_i = model.parent[u_i]

    rest_u = model.rest_pos(upper_name)
    rest_l = model.rest_pos(lower_name)
    rest_e = model.rest_pos(end_name)
    v1_rest = rest_l - rest_u
    v2_rest = rest_e - rest_l
    L1 = float(np.linalg.norm(v1_rest))
    L2 = float(np.linalg.norm(v2_rest))
    u1_rest = v1_rest / L1
    u2_rest = v2_rest / L2

    p_world = world[p_i]
    pq_world = world_q[p_i]
    # Root position of upper joint in world space (depends only on parent transform)
    u_local_t = model.rest_t[u_i]
    u_pos = np.einsum("tij,j->ti", p_world[:, :3, :3], u_local_t) + p_world[:, :3, 3]

    pole_arr = np.broadcast_to(np.asarray(pole_world, dtype=np.float64), (len(at), 3))
    q_upper_loc = np.empty((len(at), 4), dtype=np.float64)
    q_lower_loc = np.empty((len(at), 4), dtype=np.float64)

    for k in range(len(at)):
        dvec = target_world[k] - u_pos[k]
        dist = float(np.linalg.norm(dvec))
        min_d = abs(L1 - L2) + 0.02
        max_d = (L1 + L2) * max_stretch
        dist_c = max(min_d, min(max_d, dist))
        dir_t = dvec / max(dist, 1e-9)

        # Law of cosines: angle between upper->target and upper->lower
        cos_a = np.clip((L1 * L1 + dist_c * dist_c - L2 * L2) / (2.0 * L1 * dist_c), -1.0, 1.0)
        sin_a = math.sqrt(max(0.0, 1.0 - cos_a * cos_a))

        # Pole orthogonal to dir_t
        pole = pole_arr[k]
        bend_dir = pole - dir_t * float(np.dot(pole, dir_t))
        bn = float(np.linalg.norm(bend_dir))
        if bn < 1e-6:
            ortho = np.array([0.0, 0.0, 1.0]) if abs(dir_t[2]) < 0.9 else np.array([1.0, 0.0, 0.0])
            bend_dir = np.cross(dir_t, ortho)
            bn = float(np.linalg.norm(bend_dir))
        bend_dir /= bn

        # Desired world unit vectors for upper->lower and lower->end
        w1 = dir_t * cos_a + bend_dir * sin_a
        mid_pos = u_pos[k] + w1 * L1
        w2 = (u_pos[k] + dir_t * dist_c) - mid_pos
        w2 /= max(float(np.linalg.norm(w2)), 1e-9)

        # Upper world rotation: align u1_rest -> w1, then twist around w1 to keep rest bend plane aligned
        q1_swing = qfrom_to(u1_rest, w1)
        # Choose a stable reference perpendicular to u1_rest (pole direction in rest, or +Z for legs / -Z for arms)
        ref_rest = np.array([0.0, 0.0, 1.0]) if abs(u1_rest[2]) < 0.9 else np.array([1.0, 0.0, 0.0])
        ref_rest = ref_rest - u1_rest * float(np.dot(ref_rest, u1_rest))
        ref_rest /= np.linalg.norm(ref_rest)
        ref_cur = qrot(q1_swing, ref_rest)
        ref_cur = ref_cur - w1 * float(np.dot(ref_cur, w1))
        ref_cur /= max(float(np.linalg.norm(ref_cur)), 1e-9)
        ref_want = bend_dir - w1 * float(np.dot(bend_dir, w1))
        if float(np.linalg.norm(ref_want)) > 1e-6:
            ref_want /= float(np.linalg.norm(ref_want))
            sin_tw = float(np.dot(w1, np.cross(ref_cur, ref_want)))
            cos_tw = float(np.clip(np.dot(ref_cur, ref_want), -1.0, 1.0))
            q1_world = qnorm(qmul(qaxis(w1, math.atan2(sin_tw, cos_tw)), q1_swing))
        else:
            q1_world = q1_swing

        # Lower world rotation: swing rotated u2_rest onto w2 cleanly (minimum twist)
        u2_after_q1 = qrot(q1_world, u2_rest)
        q2_world = qnorm(qmul(qfrom_to(u2_after_q1, w2), q1_world))

        q_upper_loc[k] = qnorm(qmul(qconj(pq_world[k]), q1_world))
        q_lower_loc[k] = qnorm(qmul(qconj(q1_world), q2_world))

    return qhemi(q_upper_loc), qhemi(q_lower_loc)


def lock_feet_ik(
    model: GLBModel,
    clip_name: str,
    at: np.ndarray,
    left_target: np.ndarray,
    right_target: np.ndarray,
    left_foot_world_q: np.ndarray | None = None,
    right_foot_world_q: np.ndarray | None = None,
):
    """Solve both legs onto world foot positions and keep feet level/matched."""
    # Knee pole faces forward in character's hips frame
    _, wq = model.eval_world(clip_name, at)
    hips_q = wq[model.name_to_node["hips"]]
    pole_l = qrot(hips_q, np.tile([0.12, 0.0, 1.0], (len(at), 1)))
    pole_r = qrot(hips_q, np.tile([-0.12, 0.0, 1.0], (len(at), 1)))

    q_lu, q_ll = solve_2bone_ik(model, clip_name, at, "leftUpperLeg", "leftLowerLeg", "leftFoot", left_target, pole_l)
    q_ru, q_rl = solve_2bone_ik(model, clip_name, at, "rightUpperLeg", "rightLowerLeg", "rightFoot", right_target, pole_r)
    model.set_track(clip_name, "leftUpperLeg", "rotation", at, q_lu)
    model.set_track(clip_name, "leftLowerLeg", "rotation", at, q_ll)
    model.set_track(clip_name, "rightUpperLeg", "rotation", at, q_ru)
    model.set_track(clip_name, "rightLowerLeg", "rotation", at, q_rl)

    # Re-evaluate lower-leg world rotations to keep feet flat on ground
    _, wq2 = model.eval_world(clip_name, at)
    for side, fq_want in (("left", left_foot_world_q), ("right", right_foot_world_q)):
        if fq_want is not None:
            ll_wq = wq2[model.name_to_node[f"{side}LowerLeg"]]
            qf_loc = qnorm(qmul(qconj(ll_wq), fq_want))
            model.set_track(clip_name, f"{side}Foot", "rotation", at, qf_loc)


def gaussian_smooth(arr: np.ndarray, sigma: float, circular: bool = False) -> np.ndarray:
    if sigma <= 0.0 or len(arr) < 3:
        return arr.copy()
    r = max(1, int(math.ceil(3.0 * sigma)))
    x = np.arange(-r, r + 1, dtype=np.float64)
    ker = np.exp(-0.5 * (x / sigma) ** 2)
    ker /= ker.sum()
    if circular:
        # Exclude duplicate last frame for seamless periodic convolution
        core = arr[:-1]
        pad = np.concatenate([core[-r:], core, core[:r]])
        sm = np.convolve(pad, ker, mode="valid")
        return np.concatenate([sm, sm[:1]])
    pad = np.pad(arr, (r, r), mode="edge")
    return np.convolve(pad, ker, mode="valid")


def smooth_upper_envelope(need: np.ndarray, sigma: float = 3.0, circular: bool = False, pin_start: bool = False) -> np.ndarray:
    """Return a smooth C1 curve >= need everywhere, with minimal excess above need."""
    env = need.copy()
    for _ in range(6):
        sm = gaussian_smooth(env, sigma, circular=circular)
        env = np.maximum(need, sm)
    env = gaussian_smooth(env, sigma * 0.5, circular=circular)
    env = np.maximum(need, env)
    if pin_start and not circular and need[0] <= 1e-4:
        # Smooth ramp from exact 0 at t=0 over first few frames if start wasn't underground
        ramp = smoothstep(0.0, min(6.0, float(len(env) - 1)), np.arange(len(env), dtype=np.float64))
        env = np.maximum(need, env * ramp)
    if circular:
        avg = 0.5 * (env[0] + env[-1])
        env[0] = env[-1] = max(avg, need[0], need[-1])
    return env


def smooth_floor_clamp(
    model: GLBModel,
    clip_name: str,
    target_y: float = 0.0,
    sigma: float = 3.0,
    pin_start: bool = True,
    root_nodes: tuple[str, ...] = ("hips",),
    min_trigger: float = -0.008,
    fps: int | None = None,
) -> float:
    """Lift `root_nodes` smoothly in Y so lowest skinned vertex stays >= target_y everywhere."""
    at = model.clip_times(clip_name, fps=fps)
    lowest, _ = model.eval_lowest_y(clip_name, at)
    if lowest.min() >= target_y + min_trigger:
        return 0.0
    loops = clip_name in LOOPS
    need = np.maximum(0.0, target_y - lowest)
    lift = smooth_upper_envelope(need, sigma=sigma, circular=loops, pin_start=pin_start and not loops)
    for rn in root_nodes:
        t_cur = model.sample_clip_node(clip_name, rn, "translation", at)
        t_new = t_cur.copy()
        t_new[:, 1] += lift
        model.set_track(clip_name, rn, "translation", at, t_new)
    return float(lift.max())


def add_hips_y_offset(model: GLBModel, clip_name: str, dy: float):
    """Uniformly shift hips.y in a clip without resampling its existing timestamps."""
    ni = model.name_to_node["hips"]
    tr = model.clip_map[clip_name].get((ni, "translation"))
    if tr is not None:
        ts, vs, interp = tr
        v2 = vs.copy()
        v2[:, 1] += dy
        model.clip_map[clip_name][(ni, "translation")] = (ts, v2, interp)
    else:
        at = model.clip_times(clip_name)
        v2 = np.tile(model.rest_t[ni], (len(at), 1))
        v2[:, 1] += dy
        model.clip_map[clip_name][(ni, "translation")] = (at, v2, "LINEAR")


def baseline_idle_lift(model: GLBModel) -> float:
    """Measure how far below y=0 the model stands in `idle` (median lowest vertex)."""
    at = model.clip_times("idle")
    low, _ = model.eval_lowest_y("idle", at)
    med = float(np.median(low))
    return max(0.0, -med)


# ---- Per-Model Repairs -----------------------------------------------------------------------------------------

def repair_node(model: GLBModel):
    """Add fall + tumble + rubble settle for c_mast_01 in `destroyed`."""
    cname = "destroyed"
    at = model.clip_times(cname)  # 79 frames, 0..2.60 s, 30 fps
    ni = model.name_to_node["c_mast_01"]
    rest_p = model.rest_t[ni].copy()  # [-0.012, 3.535, 0.010]

    # Measure exact c_mast_01 vertices in its local space to guarantee exact y=0.000 ground contact!
    skin = model.doc["skins"][0]
    jslot = skin["joints"].index(ni)
    ibm = model.accessor(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)[jslot]
    prim = model.doc["meshes"][0]["primitives"][0]
    P = model.accessor(prim["attributes"]["POSITION"])
    J = model.accessor(prim["attributes"]["JOINTS_0"]).astype(int)
    W = model.accessor(prim["attributes"]["WEIGHTS_0"])
    mask = np.any((J == jslot) & (W > 0.5), axis=1)
    local_pts = (np.hstack([P[mask], np.ones((int(mask.sum()), 1))]) @ ibm.T)[:, :3]

    # Final resting orientation on pavement: tipped cleanly onto its wider side
    q_rest = np.array([0.0, 0.0, 0.0, 1.0])
    q_land = qeuler_xyz(86.0, 22.0, -18.0)
    rot_pts = qrot(q_land, local_pts)
    land_y = -float(rot_pts[:, 1].min()) + 0.005  # sits cleanly ON y=0.005 m!

    # Open rubble spot in front-left (+Z, -X), clear of c_mast_08/09/03/13/15 & in_mast_1
    t_detach = 0.08
    t_hit = 0.98
    t_bounce_peak = 1.12
    t_settle = 1.28

    p_hit = np.array([-1.05, land_y, 1.22], dtype=np.float64)
    p_end = np.array([-1.26, land_y, 1.48], dtype=np.float64)

    pos = np.empty((len(at), 3), dtype=np.float64)
    rot = np.empty((len(at), 4), dtype=np.float64)

    # Tumble angular velocity so it rolls cleanly ~1.1 turns and lands near q_land
    axis_tumble = np.array([0.82, 0.28, -0.50])
    axis_tumble /= np.linalg.norm(axis_tumble)

    for k, tv in enumerate(at):
        if tv <= t_detach:
            pos[k] = rest_p
            rot[k] = q_rest
        elif tv <= t_hit:
            u = (tv - t_detach) / (t_hit - t_detach)
            dt = tv - t_detach
            T = t_hit - t_detach
            # Exact ballistic parabola matching rest_p[1] at u=0 and land_y at u=1 with upward blast pop v0=1.2 m/s
            v0 = 1.2
            g = 2.0 * (rest_p[1] + v0 * T - land_y) / (T * T)
            y = rest_p[1] + v0 * dt - 0.5 * g * dt * dt
            # Slight deceleration horizontally due to air/blast drag
            horiz = u * (1.10 - 0.10 * u)
            x = rest_p[0] + (p_hit[0] - rest_p[0]) * horiz
            z = rest_p[2] + (p_hit[2] - rest_p[2]) * horiz
            pos[k] = [x, max(land_y, y), z]
            # Blend from continuous tumble into exact q_land
            q_spin = qaxis(axis_tumble, u * 4.4)
            rot[k] = qslerp_single(q_spin, q_land, smootherstep(0.55, 1.0, np.array([u]))[0])
        elif tv <= t_settle:
            u = (tv - t_hit) / (t_settle - t_hit)
            # Single heavy metallic rubble bounce + skid to rest
            bounce = math.sin(math.pi * u) * 0.14 * (1.0 - 0.35 * u)
            skid = 1.0 - (1.0 - u) ** 2
            pos[k] = p_hit + (p_end - p_hit) * skid
            pos[k, 1] = land_y + bounce
            # Slight rock on bounce then settle flat at q_land
            rock = math.sin(math.pi * u) * math.radians(11.0)
            rot[k] = qnorm(qmul(qaxis([0.6, 0.2, -0.7], rock), q_land))
        else:
            pos[k] = p_end
            rot[k] = q_land

    # Exact floor check on every bounce/fall frame so c_mast_01 never penetrates y<0
    for k in range(len(at)):
        pts_w = qrot(rot[k], local_pts) + pos[k]
        my = float(pts_w[:, 1].min())
        if my < 0.0:
            pos[k, 1] += -my

    model.set_track(cname, "c_mast_01", "translation", at, pos)
    model.set_track(cname, "c_mast_01", "rotation", at, rot)


def repair_vending_mimic(model: GLBModel):
    """Ground Vending Mimic `death` (+35 cm hover -> 0.00 m) and `move` (-6.4 cm dip -> 0.00 m)."""
    roots = ("body", "foot_L", "foot_R")
    # 1. `death`: lower body, foot_L, foot_R equally and smoothly so lowest vertex stays grounded through fall & end
    at = model.clip_times("death")
    low, _ = model.eval_lowest_y("death", at)
    # Only pull down when above ground during tip-over; keep smooth with zero overshoot into floor
    dy_raw = -low
    dy_sm = gaussian_smooth(dy_raw, sigma=1.6, circular=False)
    # Pin t=0 to exact 0, and clamp so lowest vertex never goes underground
    ramp = smoothstep(0.0, 4.0, np.arange(len(at), dtype=np.float64))
    dy = dy_sm * ramp
    # Guarantee no frame dips below y=0.000
    after_low = low + dy
    dy += np.maximum(0.0, -after_low)
    # Smoothly refine end settle to exact 0.000
    for rn in roots:
        t_cur = model.sample_clip_node("death", rn, "translation", at)
        t_new = t_cur.copy()
        t_new[:, 1] += dy
        model.set_track("death", rn, "translation", at, t_new)

    # 2. `move`: ground -6.4 cm dip while preserving exact 0.0 cm loop seam
    smooth_floor_clamp(model, "move", target_y=0.0, sigma=2.5, pin_start=False, root_nodes=roots, min_trigger=-0.01)


def _afk_arm_tracks(
    model: GLBModel,
    clip_name: str,
    at: np.ndarray,
    gun_ch: dict[str, np.ndarray],
    scr_ch: dict[str, np.ndarray],
):
    """Compute mount-locked local rotation & translation for AFK's head_end (gun) & headfront (screen)."""
    # Exact mounts computed from afk.glb vertex weights (band 0.05 < w < 0.95)
    mounts = {
        "gun": np.array([-0.19487, 1.56012, -0.25549], dtype=np.float64),
        "screen": np.array([0.28788, 1.51625, -0.17035], dtype=np.float64),
    }
    side = {"gun": -1.0, "screen": 1.0}
    jname = {"gun": "head_end", "screen": "headfront"}
    rest_chest = model.rest_pos("upperChest")

    world, world_q = model.eval_world(clip_name, at)
    uc_i = model.name_to_node["upperChest"]
    hd_i = model.name_to_node["head"]
    chest_p = world[uc_i][:, :3, 3]
    chest_q = world_q[uc_i]
    head_p = world[hd_i][:, :3, 3]
    head_q = world_q[hd_i]
    head_inv = qconj(head_q)

    for arm, ch in (("gun", gun_ch), ("screen", scr_ch)):
        s = side[arm]
        swing = qmul(
            qmul(qaxis([0, 1, 0], np.radians(-s * ch["yaw"])),
                 qaxis([0, 0, 1], np.radians(-s * ch["splay"]))),
            qaxis([1, 0, 0], np.radians(ch["p0"])),
        )
        q_world = qnorm(qmul(chest_q, swing))
        mount_rel = np.tile(mounts[arm] - rest_chest, (len(at), 1))
        mount_world = chest_p + qrot(chest_q, mount_rel)
        joint_rel = np.tile(model.rest_pos(jname[arm]) - mounts[arm], (len(at), 1))
        joint_world = mount_world + qrot(q_world, joint_rel)
        q_loc = qnorm(qmul(head_inv, q_world))
        t_loc = qrot(head_inv, joint_world - head_p)
        model.set_track(clip_name, jname[arm], "rotation", at, q_loc)
        model.set_track(clip_name, jname[arm], "translation", at, t_loc)


def repair_afk(model: GLBModel):
    """Lift AFK +5 cm in all 22 clips; fix `death` legs + height; fix `respawn`; animate `victory`."""
    lift = baseline_idle_lift(model)  # ~+0.051 m
    for cname, _ in model.clips:
        add_hips_y_offset(model, cname, lift)

    # 1. `death`: flatten legs onto pavement instead of plunging 62 cm underground, then smooth floor-clamp
    at = model.clip_times("death", fps=60)
    w = smoothstep(0.32, 1.02, at)
    leg_targets = {
        "leftUpperLeg": qeuler_xyz(-15.0, 5.0, 10.0),
        "leftLowerLeg": qeuler_xyz(14.0, 0.0, 0.0),
        "leftFoot": qeuler_xyz(-8.0, 2.0, -3.0),
        "rightUpperLeg": qeuler_xyz(-13.0, -7.0, -12.0),
        "rightLowerLeg": qeuler_xyz(18.0, 0.0, 0.0),
        "rightFoot": qeuler_xyz(-10.0, 6.0, 3.0),
    }
    for b, q_end in leg_targets.items():
        q_orig = model.sample_clip_node("death", b, "rotation", at)
        q_new = qslerp_arr(q_orig, q_end, w)
        model.set_track("death", b, "rotation", at, q_new)
    smooth_floor_clamp(model, "death", target_y=0.0, sigma=3.5, pin_start=True, min_trigger=-0.003)

    # 2. `respawn`: smooth floor-clamp grounded crouch rise
    smooth_floor_clamp(model, "respawn", target_y=0.0, sigma=3.5, pin_start=False, min_trigger=-0.003)

    # 3. `victory`: cool gamer lean-back + cup toast while twin mount-locked backpack arms flare & clap!
    at = model.clip_times("victory", fps=60)  # 127 frames, 2.100 s
    # Capture lifted frame-0 stance & foot world positions
    w0, wq0 = model.eval_world("victory", at[:1])
    lf_pos0 = w0[model.name_to_node["leftFoot"]][0, :3, 3].copy()
    rf_pos0 = w0[model.name_to_node["rightFoot"]][0, :3, 3].copy()
    lf_q0 = wq0[model.name_to_node["leftFoot"]][0].copy()
    rf_q0 = wq0[model.name_to_node["rightFoot"]][0].copy()

    # Copy base pose across all frames first
    base_q = {n: model.sample_clip_node("victory", n, "rotation", at[:1])[0] for n in model.name_to_node if n in model.name_to_node}
    hips_t0 = model.sample_clip_node("victory", "hips", "translation", at[:1])[0]

    # Hips: lazy gamer weight shift onto right leg, subtle bounce on arm claps, settled cool lean
    hip_dx = key_curve([(0.0, 0.0), (0.38, -0.032, "io"), (1.35, -0.036, "io"), (2.10, -0.030, "io")], at)
    hip_dy = key_curve([
        (0.0, 0.0), (0.28, -0.024, "io"), (0.50, 0.006, "out"),
        (0.68, -0.014, "io"), (0.86, 0.008, "out"),
        (1.04, -0.014, "io"), (1.24, 0.012, "out"),
        (1.55, -0.004, "io"), (2.10, 0.0, "io"),
    ], at)
    hip_dz = key_curve([(0.0, 0.0), (0.45, -0.018, "io"), (1.50, -0.022, "io"), (2.10, -0.018, "io")], at)
    hips_t = hips_t0[None, :] + np.stack([hip_dx, hip_dy, hip_dz], axis=1)
    model.set_track("victory", "hips", "translation", at, hips_t)

    # Torso & head: lean back coolly, two satisfied gamer nods synced to backpack claps
    h_yaw = key_curve([(0.0, 0.0), (0.40, 8.0, "io"), (1.35, 10.0, "io"), (2.10, 8.0, "io")], at)
    h_roll = key_curve([(0.0, 0.0), (0.40, -3.5, "io"), (2.10, -3.0, "io")], at)
    model.set_track("victory", "hips", "rotation", at, qmul(base_q["hips"], qeuler_xyz(0.0, h_yaw, h_roll)))

    sp_p = key_curve([(0.0, 0.0), (0.42, -5.5, "io"), (0.68, -3.5, "io"), (0.86, -6.5, "out"), (1.04, -3.5, "io"), (1.24, -7.5, "out"), (1.60, -5.5, "io"), (2.10, -5.0, "io")], at)
    sp_y = key_curve([(0.0, 0.0), (0.42, -6.0, "io"), (1.35, -8.0, "io"), (2.10, -6.5, "io")], at)
    for b, frac in (("spine", 0.35), ("chest", 0.35), ("upperChest", 0.30)):
        model.set_track("victory", b, "rotation", at, qmul(base_q[b], qeuler_xyz(sp_p * frac, sp_y * frac, np.zeros_like(at))))

    hd_p = key_curve([
        (0.0, 0.0), (0.25, 7.0, "io"), (0.48, -10.0, "out"),
        (0.68, 4.0, "io"), (0.86, -8.0, "out"),
        (1.04, 5.0, "io"), (1.24, -10.0, "out"),
        (1.58, -5.0, "io"), (2.10, -4.0, "io"),
    ], at)
    hd_y = key_curve([(0.0, 0.0), (0.25, 10.0, "io"), (0.55, -5.0, "io"), (1.30, -3.0, "io"), (2.10, -2.0, "io")], at)
    hd_r = key_curve([(0.0, 0.0), (0.48, 5.0, "io"), (1.30, 7.0, "io"), (2.10, 5.5, "io")], at)
    model.set_track("victory", "head", "rotation", at, qmul(base_q["head"], qeuler_xyz(hd_p, hd_y, hd_r)))

    # Human arms: right hand (noodle cup) lifts in casual cool toast; left hand (phone) checks & lowers smoothly
    r_ua_p = key_curve([(0.0, 0.0), (0.45, -24.0, "io"), (0.86, -32.0, "out"), (1.24, -34.0, "out"), (1.60, -22.0, "io"), (2.10, -20.0, "io")], at)
    r_ua_z = key_curve([(0.0, 0.0), (0.45, -14.0, "io"), (1.24, -18.0, "out"), (2.10, -12.0, "io")], at)
    r_la_p = key_curve([(0.0, 0.0), (0.45, -22.0, "io"), (1.24, -26.0, "io"), (2.10, -18.0, "io")], at)
    model.set_track("victory", "rightUpperArm", "rotation", at, qmul(base_q["rightUpperArm"], qeuler_xyz(r_ua_p, np.zeros_like(at), r_ua_z)))
    model.set_track("victory", "rightLowerArm", "rotation", at, qmul(base_q["rightLowerArm"], qeuler_xyz(r_la_p, np.zeros_like(at), np.zeros_like(at))))

    l_ua_p = key_curve([(0.0, 0.0), (0.28, -14.0, "io"), (0.65, 8.0, "io"), (1.50, 10.0, "io"), (2.10, 8.0, "io")], at)
    l_ua_z = key_curve([(0.0, 0.0), (0.65, 10.0, "io"), (2.10, 8.0, "io")], at)
    model.set_track("victory", "leftUpperArm", "rotation", at, qmul(base_q["leftUpperArm"], qeuler_xyz(l_ua_p, np.zeros_like(at), l_ua_z)))

    # Lock both feet solidly on ground via 2-bone leg IK
    lock_feet_ik(
        model, "victory", at,
        np.tile(lf_pos0, (len(at), 1)),
        np.tile(rf_pos0, (len(at), 1)),
        np.tile(lf_q0, (len(at), 1)),
        np.tile(rf_q0, (len(at), 1)),
    )

    # Twin robotic backpack arms: big triumphant flare + 2 rhythmic high claps + proud flared wing hold!
    splay = key_curve([
        (0.00, 0.0),
        (0.32, 34.0, "back"),
        (0.50, 42.0, "io"),
        (0.66, -14.0, "snap"),
        (0.84, 46.0, "back"),
        (1.02, -14.0, "snap"),
        (1.22, 50.0, "back"),
        (1.52, 32.0, "io"),
        (2.10, 30.0, "io"),
    ], at)
    p0 = key_curve([
        (0.00, 0.0),
        (0.32, -24.0, "out"),
        (0.66, -32.0, "snap"),
        (0.84, -22.0, "out"),
        (1.02, -32.0, "snap"),
        (1.22, -26.0, "back"),
        (1.52, -14.0, "io"),
        (2.10, -12.0, "io"),
    ], at)
    yaw_g = key_curve([(0.0, 0.0), (0.32, -8.0, "out"), (0.66, 20.0, "snap"), (0.84, -8.0, "out"), (1.02, 20.0, "snap"), (1.22, -6.0, "back"), (1.55, 10.0, "io"), (2.10, 12.0, "io")], at)
    # Subtle servo breath at end
    breath = np.sin(2.0 * math.pi * np.maximum(0.0, at - 1.50) / 0.60) * smoothstep(1.50, 1.70, at) * 2.5
    gun_ch = {"yaw": yaw_g, "splay": splay + breath, "p0": p0}
    scr_ch = {"yaw": yaw_g, "splay": splay + breath, "p0": p0 * 0.92}
    _afk_arm_tracks(model, "victory", at, gun_ch, scr_ch)

    # Check minor dips in remaining AFK clips (dash, uplink_arrive, etc.)
    for cname, _ in model.clips:
        if cname not in ("death", "respawn"):
            smooth_floor_clamp(model, cname, target_y=0.0, sigma=2.5, pin_start=True, min_trigger=-0.015)


def _ground_collapsed_left_leg(model: GLBModel, clip_name: str, foot_end_offset: np.ndarray, knee_pole: np.ndarray, t0: float = 0.35, t1: float = 1.05):
    """Smoothly lay a plunging left leg horizontally ON the pavement via world-space 2-bone IK.

    Keeps the body collapsed low on the floor instead of propping the torso up on a vertical shin.
    """
    at = model.clip_times(clip_name, fps=60)
    w = smoothstep(t0, t1, at)
    world, _ = model.eval_world(clip_name, at)
    hip_p = world[model.name_to_node["leftUpperLeg"]][:, :3, 3]
    orig_foot = world[model.name_to_node["leftFoot"]][:, :3, 3]

    # Target foot resting horizontally ON pavement (y ~ 0.11 m above floor so sole/ankle lie flat on y=0)
    tgt = orig_foot.copy()
    want_end = np.stack([
        hip_p[:, 0] + foot_end_offset[0],
        np.full(len(at), foot_end_offset[1]),
        hip_p[:, 2] + foot_end_offset[2],
    ], axis=1)
    tgt = orig_foot * (1.0 - w[:, None]) + want_end * w[:, None]
    tgt[:, 1] = np.maximum(tgt[:, 1], 0.09)

    q_lu_ik, q_ll_ik = solve_2bone_ik(model, clip_name, at, "leftUpperLeg", "leftLowerLeg", "leftFoot", tgt, knee_pole, max_stretch=0.95)
    q_lu_orig = model.sample_clip_node(clip_name, "leftUpperLeg", "rotation", at)
    q_ll_orig = model.sample_clip_node(clip_name, "leftLowerLeg", "rotation", at)
    q_lf_orig = model.sample_clip_node(clip_name, "leftFoot", "rotation", at)
    model.set_track(clip_name, "leftUpperLeg", "rotation", at, qslerp_arr(q_lu_orig, q_lu_ik, w))
    model.set_track(clip_name, "leftLowerLeg", "rotation", at, qslerp_arr(q_ll_orig, q_ll_ik, w))
    model.set_track(clip_name, "leftFoot", "rotation", at, qslerp_arr(q_lf_orig, qeuler_xyz(14.0, 0.0, 0.0), w))


def repair_oma(model: GLBModel):
    """Lift OMA +3.2 cm; fix `death` left-leg plunge; animate charismatic `victory` with cane plant + wave."""
    lift = baseline_idle_lift(model)  # ~+0.032 m
    for cname, _ in model.clips:
        add_hips_y_offset(model, cname, lift)

    # 1. `death`: lay plunging left leg horizontally ON the pavement beside/behind her collapsed torso
    _ground_collapsed_left_leg(
        model, "death",
        foot_end_offset=np.array([0.48, 0.12, -0.44]),
        knee_pole=np.array([0.75, 0.65, 0.25]),
        t0=0.32, t1=1.02,
    )
    smooth_floor_clamp(model, "death", target_y=0.0, sigma=3.5, pin_start=True, min_trigger=-0.003)

    # 2. `victory`: decisive cane plant -> tall proud posture -> warm two-beat left-arm salute -> poised rest!
    at = model.clip_times("victory", fps=60)  # 127 frames, 2.100 s
    w0, wq0 = model.eval_world("victory", at[:1])
    lf_pos0 = w0[model.name_to_node["leftFoot"]][0, :3, 3].copy()
    rf_pos0 = w0[model.name_to_node["rightFoot"]][0, :3, 3].copy()
    lf_q0 = wq0[model.name_to_node["leftFoot"]][0].copy()
    rf_q0 = wq0[model.name_to_node["rightFoot"]][0].copy()
    rhand_pos0 = w0[model.name_to_node["rightHand"]][0, :3, 3].copy()
    lhand_pos0 = w0[model.name_to_node["leftHand"]][0, :3, 3].copy()
    rhand_q0 = wq0[model.name_to_node["rightHand"]][0].copy()
    hips_t0 = model.sample_clip_node("victory", "hips", "translation", at[:1])[0]
    base_q = {n: model.sample_clip_node("victory", n, "rotation", at[:1])[0] for n in model.name_to_node}

    # Hips: subtle dip before cane plant, then tall proud posture
    hip_dx = key_curve([(0.0, 0.0), (0.35, -0.015, "io"), (0.52, -0.028, "out"), (1.50, -0.025, "io"), (2.10, -0.022, "io")], at)
    hip_dy = key_curve([(0.0, 0.0), (0.30, -0.018, "io"), (0.48, 0.018, "snap"), (0.62, 0.012, "io"), (1.50, 0.016, "io"), (2.10, 0.012, "io")], at)
    hip_dz = key_curve([(0.0, 0.0), (0.50, 0.010, "io"), (2.10, 0.008, "io")], at)
    model.set_track("victory", "hips", "translation", at, hips_t0[None, :] + np.stack([hip_dx, hip_dy, hip_dz], axis=1))

    h_y = key_curve([(0.0, 0.0), (0.36, -6.0, "io"), (0.55, 6.0, "out"), (1.45, 8.0, "io"), (2.10, 5.0, "io")], at)
    h_r = key_curve([(0.0, 0.0), (0.55, -2.5, "io"), (2.10, -2.0, "io")], at)
    model.set_track("victory", "hips", "rotation", at, qmul(base_q["hips"], qeuler_xyz(0.0, h_y, h_r)))

    # Torso straightens proudly on cane plant, gentle chest lift during salute
    sp_p = key_curve([(0.0, 0.0), (0.32, 4.0, "io"), (0.52, -9.0, "snap"), (1.35, -10.0, "io"), (2.10, -8.0, "io")], at)
    sp_y = key_curve([(0.0, 0.0), (0.32, 5.0, "io"), (0.60, -8.0, "out"), (1.40, -10.0, "io"), (2.10, -6.0, "io")], at)
    for b, frac in (("spine", 0.35), ("chest", 0.35), ("upperChest", 0.30)):
        model.set_track("victory", b, "rotation", at, qmul(base_q[b], qeuler_xyz(sp_p * frac, sp_y * frac, np.zeros_like(at))))

    # Head: proud lift on cane plant + warm double nod during salute
    hd_p = key_curve([
        (0.0, 0.0), (0.32, 4.0, "io"), (0.52, -8.0, "out"),
        (0.84, 5.0, "io"), (1.02, -7.0, "out"),
        (1.22, 4.0, "io"), (1.42, -7.0, "out"),
        (1.70, -5.0, "io"), (2.10, -4.0, "io"),
    ], at)
    hd_y = key_curve([(0.0, 0.0), (0.55, 6.0, "io"), (1.10, -6.0, "io"), (1.65, 2.0, "io"), (2.10, 0.0, "io")], at)
    hd_r = key_curve([(0.0, 0.0), (0.85, -6.0, "io"), (1.35, 5.0, "io"), (1.75, -3.0, "io"), (2.10, -2.0, "io")], at)
    model.set_track("victory", "head", "rotation", at, qmul(base_q["head"], qeuler_xyz(hd_p, hd_y, hd_r)))

    # Lock feet solidly on y=0
    lock_feet_ik(
        model, "victory", at,
        np.tile(lf_pos0, (len(at), 1)),
        np.tile(rf_pos0, (len(at), 1)),
        np.tile(lf_q0, (len(at), 1)),
        np.tile(rf_q0, (len(at), 1)),
    )

    # Right arm (cane): brisk 14 cm lift -> firm authoritative cane plant at t=0.46 s -> planted steady!
    r_tgt = key_curve([
        (0.00, rhand_pos0),
        (0.28, rhand_pos0 + np.array([-0.04, 0.14, 0.05]), "out"),
        (0.36, rhand_pos0 + np.array([-0.04, 0.15, 0.05]), "io"),
        (0.47, rhand_pos0 + np.array([-0.03, 0.01, 0.04]), "snap"),
        (0.55, rhand_pos0 + np.array([-0.03, 0.01, 0.04]), "io"),
        (2.10, rhand_pos0 + np.array([-0.03, 0.01, 0.04]), "io"),
    ], at)
    q_ru, q_rl = solve_2bone_ik(model, "victory", at, "rightUpperArm", "rightLowerArm", "rightHand", r_tgt, np.array([-0.6, -0.4, -0.7]))
    model.set_track("victory", "rightUpperArm", "rotation", at, q_ru)
    model.set_track("victory", "rightLowerArm", "rotation", at, q_rl)
    # Keep rightHand & cane vertical/stable in world space so cane plants straight down
    _, wq_r = model.eval_world("victory", at)
    rl_wq = wq_r[model.name_to_node["rightLowerArm"]]
    model.set_track("victory", "rightHand", "rotation", at, qnorm(qmul(qconj(rl_wq), np.tile(rhand_q0, (len(at), 1)))))

    # Left arm: raises high into proud two-beat wave/salute (0.55..1.35 s) -> relaxes cleanly outside left hip (zero sleeve clip!)
    w_now, _ = model.eval_world("victory", at)
    sh_l = w_now[model.name_to_node["leftUpperArm"]][:, :3, 3]
    hip_l = w_now[model.name_to_node["hips"]][:, :3, 3] + np.array([0.27, -0.02, 0.06])
    wave_a = sh_l + np.array([0.22, 0.24, 0.18])
    wave_b = sh_l + np.array([0.34, 0.20, 0.14])
    l_tgt = np.empty((len(at), 3), dtype=np.float64)
    for k, tv in enumerate(at):
        pts = [
            (0.00, lhand_pos0, "io"),
            (0.42, lhand_pos0 + np.array([0.05, 0.04, 0.02]), "io"),
            (0.72, wave_a[k], "out"),
            (0.92, wave_b[k], "io"),
            (1.12, wave_a[k], "io"),
            (1.30, wave_b[k], "io"),
            (1.68, hip_l[k], "io"),
            (2.10, hip_l[k], "io"),
        ]
        val = pts[0][1]
        for (t0, v0, _), (t1, v1, e) in zip(pts, pts[1:]):
            if tv <= t0:
                break
            if tv <= t1:
                u = (tv - t0) / max(t1 - t0, 1e-9)
                val = v0 + (v1 - v0) * EASE[e](u)
                break
            val = v1
        l_tgt[k] = val
    lsh_z = key_curve([(0.0, 0.0), (0.42, 0.0), (0.72, 16.0, "out"), (1.30, 14.0, "io"), (1.68, 2.0, "io"), (2.10, 2.0)], at)
    model.set_track("victory", "leftShoulder", "rotation", at, qmul(base_q["leftShoulder"], qeuler_xyz(0.0, 0.0, lsh_z)))
    # Consistent downward-outward elbow pole: zero elbow flip or jacket sleeve crinkle!
    l_pole = np.tile(np.array([0.52, -0.75, -0.42]), (len(at), 1))
    q_lu, q_ll = solve_2bone_ik(model, "victory", at, "leftUpperArm", "leftLowerArm", "leftHand", l_tgt, l_pole, max_stretch=0.92)
    model.set_track("victory", "leftUpperArm", "rotation", at, q_lu)
    model.set_track("victory", "leftLowerArm", "rotation", at, q_ll)

    smooth_floor_clamp(model, "victory", target_y=0.0, sigma=2.5, pin_start=True, min_trigger=-0.005)
    for cname, _ in model.clips:
        if cname not in ("death", "victory"):
            smooth_floor_clamp(model, cname, target_y=0.0, sigma=2.5, pin_start=True, min_trigger=-0.015)


def repair_magpie(model: GLBModel):
    """Fix MAGPIE `death` (-45 cm left-leg plunge) while keeping torso & right leg grounded."""
    _ground_collapsed_left_leg(
        model, "death",
        foot_end_offset=np.array([0.55, 0.13, -0.50]),
        knee_pole=np.array([0.75, 0.65, 0.25]),
        t0=0.34, t1=1.06,
    )
    smooth_floor_clamp(model, "death", target_y=0.0, sigma=3.5, pin_start=True, min_trigger=-0.003)


def repair_hush(model: GLBModel):
    """Ground HUSH `death` (-29 cm: spread arms flat on pavement so chest rests on ground!), `respawn`, `uplink`, `run`."""
    # In `death`, HUSH falls prone with arms aimed slightly downward (-29 cm at hands while torso is only ~14 cm down).
    # Spread both arms forward-out flat on the pavement via 2-bone IK so his whole body rests naturally prone!
    at = model.clip_times("death", fps=60)
    w = smoothstep(0.64, 1.18, at)
    world, _ = model.eval_world("death", at)
    sh_l = world[model.name_to_node["leftUpperArm"]][:, :3, 3]
    sh_r = world[model.name_to_node["rightUpperArm"]][:, :3, 3]
    lh_orig = world[model.name_to_node["leftHand"]][:, :3, 3]
    rh_orig = world[model.name_to_node["rightHand"]][:, :3, 3]
    # Hands splayed out wide-forward at shoulder height (will land flat on pavement once hips lift!)
    lh_flat = np.stack([sh_l[:, 0] + 0.36, sh_l[:, 1] - 0.04, sh_l[:, 2] + 0.42], axis=1)
    rh_flat = np.stack([sh_r[:, 0] - 0.36, sh_r[:, 1] - 0.04, sh_r[:, 2] + 0.42], axis=1)
    lh_tgt = lh_orig * (1.0 - w[:, None]) + lh_flat * w[:, None]
    rh_tgt = rh_orig * (1.0 - w[:, None]) + rh_flat * w[:, None]
    q_lu_ik, q_ll_ik = solve_2bone_ik(model, "death", at, "leftUpperArm", "leftLowerArm", "leftHand", lh_tgt, np.array([0.75, 0.60, -0.20]), max_stretch=0.92)
    q_ru_ik, q_rl_ik = solve_2bone_ik(model, "death", at, "rightUpperArm", "rightLowerArm", "rightHand", rh_tgt, np.array([-0.75, 0.60, -0.20]), max_stretch=0.92)
    for b, qik in (("leftUpperArm", q_lu_ik), ("leftLowerArm", q_ll_ik), ("rightUpperArm", q_ru_ik), ("rightLowerArm", q_rl_ik)):
        qo = model.sample_clip_node("death", b, "rotation", at)
        model.set_track("death", b, "rotation", at, qslerp_arr(qo, qik, w))

    for cname in ("death", "respawn", "uplink", "uplink_depart", "run"):
        smooth_floor_clamp(model, cname, target_y=0.0, sigma=3.5, pin_start=(cname == "death"), min_trigger=-0.005)
    for cname, _ in model.clips:
        if cname not in ("death", "respawn", "uplink", "uplink_depart", "run"):
            smooth_floor_clamp(model, cname, target_y=0.0, sigma=2.5, pin_start=True, min_trigger=-0.02)


def repair_mvp(model: GLBModel):
    """Replace MVP `cast_cone` 0.4 s frozen T-pose with continuous balletic cone sweep; ground `death`/`respawn`."""
    # 1. `cast_cone`: 0.8333 s, 51 frames, cast marker = 0.30 s
    cname = "cast_cone"
    at = model.clip_times(cname, fps=60)  # 51 frames
    w0, wq0 = model.eval_world(cname, at[:1])
    lf_pos0 = w0[model.name_to_node["leftFoot"]][0, :3, 3].copy()
    rf_pos0 = w0[model.name_to_node["rightFoot"]][0, :3, 3].copy()
    lf_q0 = wq0[model.name_to_node["leftFoot"]][0].copy()
    rf_q0 = wq0[model.name_to_node["rightFoot"]][0].copy()
    lh_pos0 = w0[model.name_to_node["leftHand"]][0, :3, 3].copy()
    rh_pos0 = w0[model.name_to_node["rightHand"]][0, :3, 3].copy()
    hips_t0 = model.sample_clip_node(cname, "hips", "translation", at[:1])[0]
    base_q = {n: model.sample_clip_node(cname, n, "rotation", at[:1])[0] for n in model.name_to_node}

    # Hips: graceful demi-plié coil (0.14 s) -> rising relevé bloom (0.30 s) -> flowing settle (0.56 s) -> home (0.833 s)
    hip_dx = key_curve([(0.0, 0.0), (0.14, -0.022, "io"), (0.30, 0.020, "out"), (0.54, 0.012, "io"), (0.8333, 0.0, "io")], at)
    hip_dy = key_curve([(0.0, 0.0), (0.14, -0.075, "io"), (0.30, 0.022, "out"), (0.48, -0.022, "io"), (0.64, -0.008, "io"), (0.8333, 0.0, "io")], at)
    hip_dz = key_curve([(0.0, 0.0), (0.14, -0.032, "io"), (0.30, 0.055, "out"), (0.54, 0.024, "io"), (0.8333, 0.0, "io")], at)
    model.set_track(cname, "hips", "translation", at, hips_t0[None, :] + np.stack([hip_dx, hip_dy, hip_dz], axis=1))

    h_p = key_curve([(0.0, 0.0), (0.14, 5.0, "io"), (0.30, -4.0, "out"), (0.55, 2.0, "io"), (0.8333, 0.0, "io")], at)
    h_y = key_curve([(0.0, 0.0), (0.14, -12.0, "io"), (0.30, 8.0, "out"), (0.55, 12.0, "io"), (0.8333, 0.0, "io")], at)
    model.set_track(cname, "hips", "rotation", at, qmul(base_q["hips"], qeuler_xyz(h_p, h_y, np.zeros_like(at))))

    # Spine/chest/upperChest: coil forward & right, bloom proudly open at cast=0.30, continuous arc through 0.58
    sp_p = key_curve([(0.0, 0.0), (0.14, 14.0, "io"), (0.30, -14.0, "out"), (0.46, -6.0, "io"), (0.62, 3.0, "io"), (0.8333, 0.0, "io")], at)
    sp_y = key_curve([(0.0, 0.0), (0.14, -16.0, "io"), (0.30, 12.0, "out"), (0.52, 18.0, "io"), (0.68, 6.0, "io"), (0.8333, 0.0, "io")], at)
    sp_r = key_curve([(0.0, 0.0), (0.14, 5.0, "io"), (0.30, -5.0, "out"), (0.52, -7.0, "io"), (0.8333, 0.0, "io")], at)
    for b, frac in (("spine", 0.34), ("chest", 0.34), ("upperChest", 0.32)):
        model.set_track(cname, b, "rotation", at, qmul(base_q[b], qeuler_xyz(sp_p * frac, sp_y * frac, sp_r * frac)))

    hd_p = key_curve([(0.0, 0.0), (0.14, -6.0, "io"), (0.30, -4.0, "out"), (0.50, 5.0, "io"), (0.8333, 0.0, "io")], at)
    hd_y = key_curve([(0.0, 0.0), (0.14, 14.0, "io"), (0.30, -10.0, "out"), (0.52, -12.0, "io"), (0.8333, 0.0, "io")], at)
    hd_r = key_curve([(0.0, 0.0), (0.30, -7.0, "io"), (0.54, 6.0, "io"), (0.8333, 0.0, "io")], at)
    model.set_track(cname, "head", "rotation", at, qmul(base_q["head"], qeuler_xyz(hd_p, hd_y, hd_r)))

    # Shoulders lift gracefully on bloom & crest
    lsh_z = key_curve([(0.0, 0.0), (0.14, -4.0, "io"), (0.30, 12.0, "out"), (0.48, 16.0, "io"), (0.64, 4.0, "io"), (0.8333, 0.0, "io")], at)
    rsh_z = key_curve([(0.0, 0.0), (0.14, 4.0, "io"), (0.30, -10.0, "out"), (0.48, -14.0, "io"), (0.64, -3.0, "io"), (0.8333, 0.0, "io")], at)
    model.set_track(cname, "leftShoulder", "rotation", at, qmul(base_q["leftShoulder"], qeuler_xyz(0.0, 0.0, lsh_z)))
    model.set_track(cname, "rightShoulder", "rotation", at, qmul(base_q["rightShoulder"], qeuler_xyz(0.0, 0.0, rsh_z)))

    # Lock feet cleanly to ground
    lock_feet_ik(
        model, cname, at,
        np.tile(lf_pos0, (len(at), 1)),
        np.tile(rf_pos0, (len(at), 1)),
        np.tile(lf_q0, (len(at), 1)),
        np.tile(rf_q0, (len(at), 1)),
    )

    # Balletic port-de-bras cone sweep (ZERO frozen T-pose, continuously arcing through 0.00 -> 0.833 s!):
    # 0.14 s: gather curved in front of chest -> 0.30 s (cast): sweeping curved forward-wide cone bloom ->
    # 0.48 s: graceful rising crescent follow-through -> 0.64 s: descending arc -> 0.833 s: exact stance!
    w_now, _ = model.eval_world(cname, at)
    sh_l = w_now[model.name_to_node["leftUpperArm"]][:, :3, 3]
    sh_r = w_now[model.name_to_node["rightUpperArm"]][:, :3, 3]
    # Measure exact arm reach so targets stay curved (<= 0.88 * reach, never stiff locked elbows!)
    l_reach = float(np.linalg.norm(model.rest_pos("leftLowerArm") - model.rest_pos("leftUpperArm")) +
                    np.linalg.norm(model.rest_pos("leftHand") - model.rest_pos("leftLowerArm")))
    r_reach = float(np.linalg.norm(model.rest_pos("rightLowerArm") - model.rest_pos("rightUpperArm")) +
                    np.linalg.norm(model.rest_pos("rightHand") - model.rest_pos("rightLowerArm")))

    def build_arm_path(sh_arr, rest_h, reach, sgn):
        # sgn = +1 for left (+x), -1 for right (-x); slight graceful asymmetry (left slightly higher on follow-through)
        hi = 0.06 if sgn > 0 else -0.02
        out = np.empty((len(at), 3), dtype=np.float64)
        for k, tv in enumerate(at):
            pts = [
                (0.00, rest_h, "io"),
                (0.14, sh_arr[k] + np.array([sgn * 0.12, -0.18, 0.32]) * (reach / 0.56), "io"),         # curved gather
                (0.30, sh_arr[k] + np.array([sgn * 0.34, 0.02 + hi, 0.36]) * (reach / 0.56), "out"),    # forward cone bloom!
                (0.46, sh_arr[k] + np.array([sgn * 0.40, 0.18 + hi, 0.14]) * (reach / 0.56), "io"),     # graceful high crescent
                (0.64, sh_arr[k] + np.array([sgn * 0.28, -0.16, 0.16]) * (reach / 0.56), "io"),         # soft descending arc
                (0.8333, rest_h, "io"),
            ]
            val = pts[0][1]
            for (t0, v0, _), (t1, v1, e) in zip(pts, pts[1:]):
                if tv <= t0:
                    break
                if tv <= t1:
                    u = (tv - t0) / max(t1 - t0, 1e-9)
                    val = v0 + (v1 - v0) * EASE[e](u)
                    break
                val = v1
            out[k] = val
        return out

    l_tgt = build_arm_path(sh_l, lh_pos0, l_reach, +1.0)
    r_tgt = build_arm_path(sh_r, rh_pos0, r_reach, -1.0)
    q_lu, q_ll = solve_2bone_ik(model, cname, at, "leftUpperArm", "leftLowerArm", "leftHand", l_tgt, np.array([0.6, -0.65, -0.45]), max_stretch=0.92)
    q_ru, q_rl = solve_2bone_ik(model, cname, at, "rightUpperArm", "rightLowerArm", "rightHand", r_tgt, np.array([-0.6, -0.65, -0.45]), max_stretch=0.92)
    model.set_track(cname, "leftUpperArm", "rotation", at, q_lu)
    model.set_track(cname, "leftLowerArm", "rotation", at, q_ll)
    model.set_track(cname, "rightUpperArm", "rotation", at, q_ru)
    model.set_track(cname, "rightLowerArm", "rotation", at, q_rl)

    # Energetic windup_key spin during the cast (returns cleanly to 0 mod 360)
    key_deg = key_curve([(0.0, 0.0), (0.14, -45.0, "io"), (0.58, 360.0, "out"), (0.8333, 360.0, "io")], at)
    model.set_track(cname, "windup_key", "rotation", at, qaxis([0.0, 0.0, 1.0], np.radians(key_deg)))

    # 2. Ground `death`, `respawn`, `cast_cone`, and minor attack dips
    smooth_floor_clamp(model, "death", target_y=0.0, sigma=3.5, pin_start=True, min_trigger=-0.003)
    smooth_floor_clamp(model, "respawn", target_y=0.0, sigma=3.5, pin_start=False, min_trigger=-0.003)
    for cname, _ in model.clips:
        if cname not in ("death", "respawn"):
            smooth_floor_clamp(model, cname, target_y=0.0, sigma=2.5, pin_start=True, min_trigger=-0.015)


def repair_lux(model: GLBModel):
    """Ground LUX `death` (-20 cm ponytail + -7 cm body): gently level neck/head on pavement + lift hips ~7.5 cm."""
    at = model.clip_times("death", fps=60)
    w = smoothstep(0.45, 1.15, at)
    # LUX lies on her right side (+86 deg Z on hips); her head had -14 deg Z dipping the rigid ponytail to -20 cm.
    # Rolling neck/head gently +Z (upward away from asphalt) drapes her ponytail cleanly along the pavement!
    q_nk = model.sample_clip_node("death", "neck", "rotation", at)
    q_hd = model.sample_clip_node("death", "head", "rotation", at)
    model.set_track("death", "neck", "rotation", at, qnorm(qmul(q_nk, qeuler_xyz(0.0, 0.0, 14.0 * w))))
    model.set_track("death", "head", "rotation", at, qnorm(qmul(q_hd, qeuler_xyz(-8.0 * w, 8.0 * w, 24.0 * w))))
    smooth_floor_clamp(model, "death", target_y=0.0, sigma=3.5, pin_start=True, min_trigger=-0.003)


def _halo_clean_bow_pose(model: GLBModel, ref_clip: str, ref_time: float = 0.0) -> dict:
    """Compute HALO's clean ~36 deg theatrical stage bow pose (local rotations + hips translation).

    Replaces the broken 110 deg spine fold where his head hung between his knees.
    """
    t1 = np.array([ref_time], dtype=np.float64)
    w0, wq0 = model.eval_world(ref_clip, t1)
    hips_t0 = model.sample_clip_node(ref_clip, "hips", "translation", t1)[0]
    lf_pos0 = w0[model.name_to_node["leftFoot"]][0, :3, 3].copy()
    rf_pos0 = w0[model.name_to_node["rightFoot"]][0, :3, 3].copy()
    lf_q0 = wq0[model.name_to_node["leftFoot"]][0].copy()
    rf_q0 = wq0[model.name_to_node["rightFoot"]][0].copy()
    mic_q0 = model.sample_clip_node(ref_clip, "mic", "rotation", t1)[0]

    # Build temporary single-frame clip entry to solve exact 2-bone IK cleanly
    tmp = "__halo_bow_tmp__"
    orig_tracks = {k: (t1.copy(), model.sample_track(v[0], v[1], t1, k[1] == "rotation", v[2]), "LINEAR")
                   for k, v in model.clip_map[ref_clip].items()}
    model.clip_map[tmp] = orig_tracks

    # Clean ~36 deg theatrical bow: hips +16, spine +7, chest +7, upperChest +6 = 36 deg total!
    bow_hips_t = hips_t0 + np.array([0.0, -0.068, -0.035])
    model.set_track(tmp, "hips", "translation", t1, bow_hips_t[None])
    model.set_track(tmp, "hips", "rotation", t1, qeuler_xyz(16.0, -4.0, 0.0)[None])
    model.set_track(tmp, "spine", "rotation", t1, qeuler_xyz(7.0, 2.0, 0.0)[None])
    model.set_track(tmp, "chest", "rotation", t1, qeuler_xyz(7.0, 2.0, 0.0)[None])
    model.set_track(tmp, "upperChest", "rotation", t1, qeuler_xyz(6.0, 2.0, 0.0)[None])
    model.set_track(tmp, "neck", "rotation", t1, qeuler_xyz(-3.0, 0.0, 0.0)[None])
    model.set_track(tmp, "head", "rotation", t1, qeuler_xyz(-7.0, 4.0, -3.0)[None])
    model.set_track(tmp, "leftShoulder", "rotation", t1, qeuler_xyz(0.0, -6.0, 8.0)[None])
    model.set_track(tmp, "rightShoulder", "rotation", t1, qeuler_xyz(0.0, 10.0, -4.0)[None])

    # Staggered stage-bow footing cleanly planted on y=0
    rf_bow = rf_pos0 + np.array([0.0, 0.0, 0.05])
    lf_bow = lf_pos0 + np.array([0.0, 0.0, -0.04])
    lock_feet_ik(model, tmp, t1, lf_bow[None], rf_bow[None], lf_q0[None], rf_q0[None])

    # Arms: right hand (mic) sweeps gracefully to sternum/heart; left arm sweeps out-back in cavalier flourish!
    wb, _ = model.eval_world(tmp, t1)
    chest_p = wb[model.name_to_node["chest"]][0, :3, 3]
    sh_l = wb[model.name_to_node["leftUpperArm"]][0, :3, 3]
    r_tgt = (chest_p + np.array([0.04, 0.02, 0.22]))[None]     # mic hand gracefully near heart/chest, zero clip!
    l_tgt = (sh_l + np.array([0.42, -0.20, -0.22]))[None]      # cavalier curved left-arm flourish out-back!
    q_ru, q_rl = solve_2bone_ik(model, tmp, t1, "rightUpperArm", "rightLowerArm", "rightHand", r_tgt, np.array([-0.8, -0.4, -0.4]), max_stretch=0.92)
    q_lu, q_ll = solve_2bone_ik(model, tmp, t1, "leftUpperArm", "leftLowerArm", "leftHand", l_tgt, np.array([0.5, -0.6, -0.6]), max_stretch=0.92)
    model.set_track(tmp, "rightUpperArm", "rotation", t1, q_ru)
    model.set_track(tmp, "rightLowerArm", "rotation", t1, q_rl)
    model.set_track(tmp, "leftUpperArm", "rotation", t1, q_lu)
    model.set_track(tmp, "leftLowerArm", "rotation", t1, q_ll)
    model.set_track(tmp, "mic", "rotation", t1, mic_q0[None])

    # Extract full pose dict and remove temp clip
    pose = {}
    for (ni, path), (_, vs, _) in model.clip_map[tmp].items():
        pose[(model.nodes[ni]["name"], path)] = vs[0].copy()
    del model.clip_map[tmp]
    return pose


def _halo_flourish_pose(model: GLBModel, ref_clip: str) -> dict:
    """Curved open-chest showman flourish (replaces stiff horizontal T-pose in uplink_depart)."""
    t1 = np.array([0.0], dtype=np.float64)
    w0, wq0 = model.eval_world(ref_clip, t1)
    hips_t0 = model.sample_clip_node(ref_clip, "hips", "translation", t1)[0]
    lf_pos0 = w0[model.name_to_node["leftFoot"]][0, :3, 3].copy()
    rf_pos0 = w0[model.name_to_node["rightFoot"]][0, :3, 3].copy()
    lf_q0 = wq0[model.name_to_node["leftFoot"]][0].copy()
    rf_q0 = wq0[model.name_to_node["rightFoot"]][0].copy()

    tmp = "__halo_fl_tmp__"
    model.clip_map[tmp] = {k: (t1.copy(), model.sample_track(v[0], v[1], t1, k[1] == "rotation", v[2]), "LINEAR")
                           for k, v in model.clip_map[ref_clip].items()}

    model.set_track(tmp, "hips", "translation", t1, (hips_t0 + np.array([0.0, 0.015, 0.01]))[None])
    model.set_track(tmp, "hips", "rotation", t1, qeuler_xyz(-4.0, -5.0, 0.0)[None])
    model.set_track(tmp, "spine", "rotation", t1, qeuler_xyz(-4.0, 2.0, 0.0)[None])
    model.set_track(tmp, "chest", "rotation", t1, qeuler_xyz(-5.0, 2.0, 0.0)[None])
    model.set_track(tmp, "upperChest", "rotation", t1, qeuler_xyz(-5.0, 2.0, 0.0)[None])
    model.set_track(tmp, "head", "rotation", t1, qeuler_xyz(-10.0, 3.0, 0.0)[None])
    model.set_track(tmp, "leftShoulder", "rotation", t1, qeuler_xyz(0.0, 0.0, 12.0)[None])
    model.set_track(tmp, "rightShoulder", "rotation", t1, qeuler_xyz(0.0, 0.0, -14.0)[None])
    lock_feet_ik(model, tmp, t1, lf_pos0[None], rf_pos0[None], lf_q0[None], rf_q0[None])

    wf, _ = model.eval_world(tmp, t1)
    sh_l = wf[model.name_to_node["leftUpperArm"]][0, :3, 3]
    sh_r = wf[model.name_to_node["rightUpperArm"]][0, :3, 3]
    # Curved showman arms (raised forward-out-up with natural elbow bend, NOT a stiff T-pose!)
    r_tgt = (sh_r + np.array([-0.34, 0.24, 0.22]))[None]
    l_tgt = (sh_l + np.array([0.36, 0.16, 0.16]))[None]
    q_ru, q_rl = solve_2bone_ik(model, tmp, t1, "rightUpperArm", "rightLowerArm", "rightHand", r_tgt, np.array([-0.6, -0.6, -0.5]), max_stretch=0.88)
    q_lu, q_ll = solve_2bone_ik(model, tmp, t1, "leftUpperArm", "leftLowerArm", "leftHand", l_tgt, np.array([0.6, -0.6, -0.5]), max_stretch=0.88)
    model.set_track(tmp, "rightUpperArm", "rotation", t1, q_ru)
    model.set_track(tmp, "rightLowerArm", "rotation", t1, q_rl)
    model.set_track(tmp, "leftUpperArm", "rotation", t1, q_lu)
    model.set_track(tmp, "leftLowerArm", "rotation", t1, q_ll)

    pose = {}
    for (ni, path), (_, vs, _) in model.clip_map[tmp].items():
        pose[(model.nodes[ni]["name"], path)] = vs[0].copy()
    del model.clip_map[tmp]
    return pose


def _blend_poses_keyed(model: GLBModel, cname: str, at: np.ndarray, key_poses: list[tuple[float, dict, str]]):
    """Write every bone track of `cname` by smoothly blending between full pose dicts at given key times."""
    all_keys = sorted(set().union(*(p.keys() for _, p, _ in key_poses)))
    for bname, path in all_keys:
        is_rot = (path == "rotation")
        vals = np.empty((len(at), 4 if is_rot else 3), dtype=np.float64)
        for k, tv in enumerate(at):
            v = key_poses[0][1][(bname, path)]
            for (t0, p0, _), (t1, p1, ease) in zip(key_poses, key_poses[1:]):
                if tv <= t0:
                    break
                if tv <= t1:
                    u = EASE[ease]((tv - t0) / max(t1 - t0, 1e-9))
                    a, b = p0[(bname, path)], p1[(bname, path)]
                    v = qslerp_single(a, b, float(u)) if is_rot else a + (b - a) * float(u)
                    break
                v = p1[(bname, path)]
            vals[k] = v
        model.set_track(cname, bname, path, at, vals)


def _extract_pose_at(model: GLBModel, cname: str, tv: float) -> dict:
    t1 = np.array([tv], dtype=np.float64)
    pose = {}
    for (ni, path), (ts, vs, interp) in model.clip_map[cname].items():
        pose[(model.nodes[ni]["name"], path)] = model.sample_track(ts, vs, t1, path == "rotation", interp)[0]
    return pose


def repair_halo(model: GLBModel):
    """Fix HALO `uplink_depart`, `respawn`, `victory` (clean stage bow, no T-pose/110 deg fold) and `death`."""
    bow = _halo_clean_bow_pose(model, "uplink_depart", 0.0)
    bow_deep = dict(bow)
    # Slight graceful 2 deg settle in hold
    bow_deep[("spine", "rotation")] = qnorm(qmul(bow[("spine", "rotation")], qeuler_xyz(2.0, 0.0, 0.0)))
    flourish = _halo_flourish_pose(model, "uplink_depart")
    stance = _extract_pose_at(model, "uplink_depart", 0.0)

    # 1. `uplink_depart` (0.4667 s, 29 frames, snap = 0.18 s): curved flourish -> smooth theatrical bow crossing snap!
    at = model.clip_times("uplink_depart", fps=60)
    _blend_poses_keyed(model, "uplink_depart", at, [
        (0.00, stance, "io"),
        (0.10, flourish, "out"),
        (0.24, bow, "io"),
        (0.36, bow_deep, "io"),
        (0.4667, bow, "io"),
    ])
    smooth_floor_clamp(model, "uplink_depart", target_y=0.0, sigma=2.5, pin_start=True, min_trigger=-0.004)

    # 2. `respawn` (1.8333 s, 111 frames): keep 0.62..1.833 s (his great wave!) verbatim; replace 0.00..0.62 s with rise from clean bow
    at = model.clip_times("respawn", fps=60)
    t_cut = 0.62
    pose_cut = _extract_pose_at(model, "respawn", t_cut)
    # Mid-rise passing pose at 0.44 s for crisp springy upward arc
    bow_ready = dict(bow)
    bow_ready[("hips", "translation")] = bow[("hips", "translation")] + np.array([0.0, -0.015, 0.0])

    # Snapshot original 0.62..1.833 tracks before overwriting
    orig_resp = {
        (model.nodes[ni]["name"], path): model.sample_track(ts, vs, at, path == "rotation", interp)
        for (ni, path), (ts, vs, interp) in model.clip_map["respawn"].items()
    }
    pre_mask = at < t_cut - 1e-6
    at_pre = at[pre_mask]
    # Generate pre-cut segment cleanly
    for (bname, path), full_orig in orig_resp.items():
        if (bname, path) not in bow:
            continue
        is_rot = (path == "rotation")
        out = full_orig.copy()
        for k, tv in enumerate(at_pre):
            if tv <= 0.22:
                u = EASE["io"](tv / 0.22)
                a, b = bow[(bname, path)], bow_ready[(bname, path)]
            else:
                u = EASE["io5"]((tv - 0.22) / (t_cut - 0.22))
                a, b = bow_ready[(bname, path)], pose_cut[(bname, path)]
            out[k] = qslerp_single(a, b, float(u)) if is_rot else a + (b - a) * float(u)
        model.set_track("respawn", bname, path, at, out)
    smooth_floor_clamp(model, "respawn", target_y=0.0, sigma=3.0, pin_start=False, min_trigger=-0.004)

    # 3. `victory` (2.100 s, 127 frames): keep 0.00..1.20 s (360 spin + point to rafters!) verbatim;
    #    replace 1.20..2.10 s with clean bow (1.20..1.52 -> hold 1.70) -> smooth proud rise to stance (2.10)!
    at = model.clip_times("victory", fps=60)
    t_cut = 1.20
    pose_point = _extract_pose_at(model, "victory", t_cut)
    pose_end = _extract_pose_at(model, "victory", at[-1])
    orig_vic = {
        (model.nodes[ni]["name"], path): model.sample_track(ts, vs, at, path == "rotation", interp)
        for (ni, path), (ts, vs, interp) in model.clip_map["victory"].items()
    }
    post_mask = at > t_cut + 1e-6
    for (bname, path), full_orig in orig_vic.items():
        if (bname, path) not in bow:
            continue
        is_rot = (path == "rotation")
        out = full_orig.copy()
        p_pts = [
            (1.20, pose_point[(bname, path)], "io"),
            (1.52, bow[(bname, path)], "io"),
            (1.72, bow_deep[(bname, path)], "io"),
            (2.10, pose_end[(bname, path)], "io"),
        ]
        for k in np.where(post_mask)[0]:
            tv = float(at[k])
            v = p_pts[0][1]
            for (t0, v0, _), (t1, v1, ease) in zip(p_pts, p_pts[1:]):
                if tv <= t0:
                    break
                if tv <= t1:
                    u = EASE[ease]((tv - t0) / max(t1 - t0, 1e-9))
                    v = qslerp_single(v0, v1, float(u)) if is_rot else v0 + (v1 - v0) * float(u)
                    break
                v = v1
            out[k] = v
        model.set_track("victory", bname, path, at, out)
    smooth_floor_clamp(model, "victory", target_y=0.0, sigma=3.0, pin_start=True, min_trigger=-0.004)

    # 4. `death`: ground -9 cm mid-fall dip & -4 cm end
    smooth_floor_clamp(model, "death", target_y=0.0, sigma=3.5, pin_start=True, min_trigger=-0.003)


def repair_opal(model: GLBModel):
    """Fix OPAL ranged attacks (no 5-frame hip-to-head arm tear), athletic runway `run`, animated `victory`, `death`."""
    l_reach = float(np.linalg.norm(model.rest_pos("leftLowerArm") - model.rest_pos("leftUpperArm")) +
                    np.linalg.norm(model.rest_pos("leftHand") - model.rest_pos("leftLowerArm")))
    r_reach = float(np.linalg.norm(model.rest_pos("rightLowerArm") - model.rest_pos("rightUpperArm")) +
                    np.linalg.norm(model.rest_pos("rightHand") - model.rest_pos("rightLowerArm")))

    # 1. Ranged attacks (`attack_ranged`, `attack_ranged_2`, `attack_ranged_3`):
    #    Keep exact right arm & fire=0.20 release, legs, hips, head; replace free left arm with smooth
    #    distinct haute-couture counterweight diagonals starting cleanly at t=0 (NO hip latch, NO overhead tear!).
    #    Pole pointing strongly downward/inward avoids any colinearity with horizontal/back arm diagonals (<10 deg/f!).
    ranged_specs = {
        # (target unit dir in world space from left shoulder, reach fraction, pole dir, shoulder lift deg)
        "attack_ranged":   (np.array([0.48, -0.58, -0.66]), 0.88, np.array([0.10, -0.95, -0.28]), -2.0),
        "attack_ranged_2": (np.array([0.66, -0.14, -0.74]), 0.88, np.array([0.10, -0.97, -0.22]),  2.0),
        "attack_ranged_3": (np.array([0.78,  0.22, -0.58]), 0.86, np.array([0.10, -0.96, -0.26]),  7.0),
    }
    for cname, (dir_v, rfrac, pole_v, sh_z) in ranged_specs.items():
        at = model.clip_times(cname, fps=60)  # 41 frames, 0.6667 s
        dir_u = dir_v / np.linalg.norm(dir_v)
        w_cur, _ = model.eval_world(cname, at)
        sh_l = w_cur[model.name_to_node["leftUpperArm"]][:, :3, 3]
        rest_lh = w_cur[model.name_to_node["leftHand"]][0, :3, 3].copy()
        base_lsh = model.sample_clip_node(cname, "leftShoulder", "rotation", at[:1])[0]

        # Smooth blend weight: 0 at t=0 -> 1 at t=0.175 (before fire=0.20) -> hold to 0.43 -> 0 at 0.63
        gate = key_curve([(0.0, 0.0), (0.175, 1.0, "io"), (0.43, 1.0, "lin"), (0.63, 0.0, "io"), (at[-1], 0.0)], at)
        model.set_track(cname, "leftShoulder", "rotation", at, qmul(base_lsh, qeuler_xyz(0.0, 0.0, sh_z * gate)))

        # Re-read left shoulder pos after gentle shoulder lift
        w_cur2, _ = model.eval_world(cname, at)
        sh_l2 = w_cur2[model.name_to_node["leftUpperArm"]][:, :3, 3]
        tgt_hold = sh_l2 + dir_u[None, :] * (l_reach * rfrac)

        # Arc smoothly along a spherical shoulder-centered curve so the hand never cuts through her torso
        v_rest = rest_lh - sh_l2[0]
        r_rest = float(np.linalg.norm(v_rest))
        u_rest = v_rest / max(r_rest, 1e-9)
        r_hold = l_reach * rfrac
        tgt = np.empty((len(at), 3), dtype=np.float64)
        for k in range(len(at)):
            g = float(gate[k])
            # Slerp direction vector around shoulder
            dot = float(np.clip(np.dot(u_rest, dir_u), -1.0, 1.0))
            th = math.acos(dot)
            if th < 1e-4:
                u_k = dir_u
            else:
                u_k = (math.sin((1.0 - g) * th) * u_rest + math.sin(g * th) * dir_u) / math.sin(th)
            r_k = r_rest * (1.0 - g) + r_hold * g
            tgt[k] = sh_l2[k] + u_k * r_k

        q_lu, q_ll = solve_2bone_ik(model, cname, at, "leftUpperArm", "leftLowerArm", "leftHand", tgt, pole_v, max_stretch=0.95)
        model.set_track(cname, "leftUpperArm", "rotation", at, q_lu)
        model.set_track(cname, "leftLowerArm", "rotation", at, q_ll)

    # 2. `run` (0.700 s, 43 frames, 60 fps, LOOP):
    #    Athletic poised runway-sprint: planted ~3.3 m/s (up from 1.14 m/s), reach >= 1.30, 0.0 cm seam, grounded!
    cname = "run"
    at = model.clip_times(cname, fps=60)  # 43 frames, 0.00..0.70 s
    dur = float(at[-1])
    ph = 2.0 * math.pi * at / dur

    # Reference idle atomiser/hand local alignment
    w_idle, wq_idle = model.eval_world("idle", np.array([0.0]))
    rh_idle_q = wq_idle[model.name_to_node["rightHand"]][0].copy()
    atom_idle_q = model.sample_clip_node("idle", "atomiser", "rotation", np.array([0.0]))[0]
    lf_rest_y = float(model.rest_pos("leftFoot")[1])
    rf_rest_y = float(model.rest_pos("rightFoot")[1])

    # Athletic hip trajectory: poised upright runway carriage (~7 cm below rest + crisp 3.4 cm bounce)
    hips_rest = model.rest_pos("hips")
    hip_x = -0.022 * np.sin(ph)
    hip_y = (hips_rest[1] - 0.082) + 0.034 * np.sin(2.0 * ph - 0.55)
    hip_z = 0.008 * np.cos(2.0 * ph)
    model.set_track(cname, "hips", "translation", at, np.stack([hip_x, hip_y, hip_z], axis=1))
    model.set_track(cname, "hips", "rotation", at, qeuler_xyz(
        6.0 + 1.5 * np.cos(2.0 * ph),
        12.0 * np.sin(ph),
        -4.2 * np.sin(ph),
    ))

    # Poised runway torso counter-twist + stable head looking straight ahead
    sp_p = 3.0 - 1.4 * np.cos(2.0 * ph)
    sp_y = -16.0 * np.sin(ph)
    sp_r = 3.2 * np.sin(ph)
    for b, f in (("spine", 0.34), ("chest", 0.34), ("upperChest", 0.32)):
        model.set_track(cname, b, "rotation", at, qeuler_xyz(sp_p * f, sp_y * f, sp_r * f))
    model.set_track(cname, "neck", "rotation", at, qeuler_xyz(-3.5, 2.0 * np.sin(ph), 0.0))
    model.set_track(cname, "head", "rotation", at, qeuler_xyz(-5.5, 4.0 * np.sin(ph), 0.5 * np.sin(ph)))

    # Shoulders counter-swing smoothly
    model.set_track(cname, "leftShoulder", "rotation", at, qeuler_xyz(0.0, -5.0 * np.sin(ph), 3.0))
    model.set_track(cname, "rightShoulder", "rotation", at, qeuler_xyz(0.0, -3.0 * np.sin(ph), -3.0))

    # Exact cyclic foot trajectories:
    # Stance spans u in [0, S] (S = 0.36 -> 0.252 s) at CONSTANT backward speed from +0.40 to -0.42 -> planted ~3.25 m/s!
    Z_FWD = 0.40
    Z_BACK = -0.42
    S_SHARE = 0.36  # 36% athletic running duty factor -> tall poised stride + high reach!

    def foot_cycle(phase_offset: float, foot_x: float, foot_y0: float):
        pos = np.empty((len(at), 3), dtype=np.float64)
        fpitch = np.empty(len(at), dtype=np.float64)
        tpitch = np.empty(len(at), dtype=np.float64)
        for k in range(len(at)):
            u = ((at[k] / dur) + phase_offset) % 1.0
            if u < S_SHARE:
                # Stance: linear constant-speed ground contact (+Z_FWD -> Z_BACK)
                s = u / S_SHARE
                z = Z_FWD + (Z_BACK - Z_FWD) * s
                # Subtle rolling contact: heel lands at s=0, flat mid-stance, ball push-off at s=1
                y = foot_y0 + 0.004 * (1.0 - math.sin(math.pi * s))
                # Foot pitch: -12 deg heel strike -> 0 flat -> +22 deg push-off
                fp = -12.0 * (1.0 - smoothstep(0.0, 0.25, np.array([s]))[0]) + 22.0 * smoothstep(0.72, 1.0, np.array([s]))[0]
                tp = -fp * 0.75 if fp > 0 else 0.0
            else:
                # Swing: C1 Hermite return from Z_BACK (vel = -(Z_FWD-Z_BACK)/S) to Z_FWD (vel = -(Z_FWD-Z_BACK)/S)
                s = (u - S_SHARE) / (1.0 - S_SHARE)
                # Velocity matching in normalized swing parameter s
                v_stance = -(Z_FWD - Z_BACK) * ((1.0 - S_SHARE) / S_SHARE)
                h00 = 2 * s**3 - 3 * s**2 + 1
                h10 = s**3 - 2 * s**2 + s
                h01 = -2 * s**3 + 3 * s**2
                h11 = s**3 - s**2
                z = h00 * Z_BACK + h10 * v_stance + h01 * Z_FWD + h11 * v_stance
                # High crisp knee-drive lift peaking slightly past mid-swing
                y = foot_y0 + 0.24 * (math.sin(math.pi * s) ** 1.35)
                fp = 22.0 * (1.0 - smoothstep(0.0, 0.45, np.array([s]))[0]) + 10.0 * math.sin(math.pi * s) - 12.0 * smoothstep(0.75, 1.0, np.array([s]))[0]
                tp = -8.0 * (1.0 - s)
            pos[k] = [foot_x, y, z]
            fpitch[k] = fp
            tpitch[k] = tp
        return pos, fpitch, tpitch

    # Left foot hits at phase 0.25 (matching sin(ph) peaks!), right foot at 0.75 (exact 180 deg opposition!)
    lf_pos, lf_fp, lf_tp = foot_cycle(0.25, 0.088, lf_rest_y)
    rf_pos, rf_fp, rf_tp = foot_cycle(0.75, -0.088, rf_rest_y)
    lf_wq = qeuler_xyz(lf_fp, np.full(len(at), 4.0), np.zeros(len(at)))
    rf_wq = qeuler_xyz(rf_fp, np.full(len(at), -4.0), np.zeros(len(at)))
    lock_feet_ik(model, cname, at, lf_pos, rf_pos, lf_wq, rf_wq)
    model.set_track(cname, "leftToes", "rotation", at, qeuler_xyz(lf_tp, np.zeros(len(at)), np.zeros(len(at))))
    model.set_track(cname, "rightToes", "rotation", at, qeuler_xyz(rf_tp, np.zeros(len(at)), np.zeros(len(at))))

    # Arms: right arm carries atomiser poised forward-right with smooth counter-bob; left arm athletic counterweight swing!
    w_run, _ = model.eval_world(cname, at)
    sh_l = w_run[model.name_to_node["leftUpperArm"]][:, :3, 3]
    sh_r = w_run[model.name_to_node["rightUpperArm"]][:, :3, 3]

    # Left hand swings opposite left leg (forward when right leg is forward, i.e. -sin(ph))
    l_tgt = sh_l + np.stack([
        0.09 + 0.03 * np.cos(2.0 * ph),
        -0.31 + 0.07 * (-np.sin(ph)) + 0.02 * np.cos(2.0 * ph),
        0.03 + 0.27 * (-np.sin(ph)),
    ], axis=1)
    # Right hand carries crystal atomiser poised forward-right at chest height
    r_tgt = sh_r + np.stack([
        -0.13 - 0.02 * np.sin(ph),
        -0.16 + 0.03 * np.sin(2.0 * ph),
        0.26 + 0.08 * np.sin(ph),
    ], axis=1)
    q_lu, q_ll = solve_2bone_ik(model, cname, at, "leftUpperArm", "leftLowerArm", "leftHand", l_tgt, np.array([0.45, -0.55, -0.70]), max_stretch=0.92)
    q_ru, q_rl = solve_2bone_ik(model, cname, at, "rightUpperArm", "rightLowerArm", "rightHand", r_tgt, np.array([-0.55, -0.55, -0.62]), max_stretch=0.92)
    model.set_track(cname, "leftUpperArm", "rotation", at, q_lu)
    model.set_track(cname, "leftLowerArm", "rotation", at, q_ll)
    model.set_track(cname, "rightUpperArm", "rotation", at, q_ru)
    model.set_track(cname, "rightLowerArm", "rotation", at, q_rl)

    # Keep rightHand & atomiser poised cleanly upright
    _, wq_r = model.eval_world(cname, at)
    rl_wq = wq_r[model.name_to_node["rightLowerArm"]]
    rh_target_wq = qnorm(qmul(qeuler_xyz(-8.0 + 4.0 * np.sin(ph), 0.0, 0.0), np.tile(rh_idle_q, (len(at), 1))))
    model.set_track(cname, "rightHand", "rotation", at, qnorm(qmul(qconj(rl_wq), rh_target_wq)))
    model.set_track(cname, "atomiser", "rotation", at, np.tile(atom_idle_q, (len(at), 1)))
    model.set_track(cname, "leftHand", "rotation", at, np.tile([0.0, 0.0, 0.0, 1.0], (len(at), 1)))

    # Enforce exact loop seam (frame[-1] == frame[0]) on all tracks of `run`, then circular floor-clamp!
    for (ni, path), (ts, vs, interp) in list(model.clip_map[cname].items()):
        v2 = vs.copy()
        v2[-1] = v2[0]
        model.clip_map[cname][(ni, path)] = (ts, qhemi(v2) if path == "rotation" else v2, interp)
    smooth_floor_clamp(model, cname, target_y=0.0, sigma=2.5, pin_start=False, min_trigger=-0.003)

    # 3. `victory` (2.100 s, 127 frames): couture runway contrapposto -> diagonal atomiser flourish -> editorial hold!
    cname = "victory"
    at = model.clip_times(cname, fps=60)
    w0, wq0 = model.eval_world(cname, at[:1])
    lf_pos0 = w0[model.name_to_node["leftFoot"]][0, :3, 3].copy()
    rf_pos0 = w0[model.name_to_node["rightFoot"]][0, :3, 3].copy()
    lf_q0 = wq0[model.name_to_node["leftFoot"]][0].copy()
    rf_q0 = wq0[model.name_to_node["rightFoot"]][0].copy()
    lh_pos0 = w0[model.name_to_node["leftHand"]][0, :3, 3].copy()
    rh_pos0 = w0[model.name_to_node["rightHand"]][0, :3, 3].copy()
    rh_q0 = wq0[model.name_to_node["rightHand"]][0].copy()
    hips_t0 = model.sample_clip_node(cname, "hips", "translation", at[:1])[0]
    base_q = {n: model.sample_clip_node(cname, n, "rotation", at[:1])[0] for n in model.name_to_node}

    # Contrapposto hip shift onto left leg + subtle editorial breathing
    breath = np.sin(2.0 * math.pi * np.maximum(0.0, at - 1.30) / 0.80) * smoothstep(1.30, 1.55, at)
    hip_dx = key_curve([(0.0, 0.0), (0.48, 0.048, "io"), (1.20, 0.052, "io"), (2.10, 0.046, "io")], at)
    hip_dy = key_curve([(0.0, 0.0), (0.42, -0.022, "io"), (0.98, 0.012, "out"), (1.42, 0.004, "io"), (2.10, 0.002, "io")], at) + 0.004 * breath
    hip_dz = key_curve([(0.0, 0.0), (0.48, -0.012, "io"), (1.05, 0.014, "io"), (2.10, 0.010, "io")], at)
    model.set_track(cname, "hips", "translation", at, hips_t0[None, :] + np.stack([hip_dx, hip_dy, hip_dz], axis=1))

    h_y = key_curve([(0.0, 0.0), (0.48, 18.0, "io"), (1.15, 22.0, "io"), (2.10, 20.0, "io")], at)
    h_r = key_curve([(0.0, 0.0), (0.48, -5.5, "io"), (2.10, -5.0, "io")], at)
    model.set_track(cname, "hips", "rotation", at, qmul(base_q["hips"], qeuler_xyz(0.0, h_y, h_r)))

    # Torso counter-turns serenely toward camera; opens gracefully during diagonal flourish
    sp_p = key_curve([(0.0, 0.0), (0.42, 4.0, "io"), (1.02, -9.0, "out"), (1.45, -6.0, "io"), (2.10, -5.5, "io")], at) - 1.0 * breath
    sp_y = key_curve([(0.0, 0.0), (0.48, -14.0, "io"), (1.05, -22.0, "out"), (1.48, -18.0, "io"), (2.10, -17.0, "io")], at)
    sp_r = key_curve([(0.0, 0.0), (0.48, 5.0, "io"), (1.05, 7.0, "io"), (2.10, 6.0, "io")], at)
    for b, f in (("spine", 0.34), ("chest", 0.34), ("upperChest", 0.32)):
        model.set_track(cname, b, "rotation", at, qmul(base_q[b], qeuler_xyz(sp_p * f, sp_y * f, sp_r * f)))

    # Chin lifts serenely with iconic fashion-idol head tilt
    hd_p = key_curve([(0.0, 0.0), (0.42, 4.0, "io"), (1.02, -9.0, "out"), (1.45, -6.0, "io"), (2.10, -5.5, "io")], at)
    hd_y = key_curve([(0.0, 0.0), (0.48, -4.0, "io"), (1.05, 4.0, "io"), (2.10, 2.0, "io")], at)
    hd_r = key_curve([(0.0, 0.0), (0.48, -4.0, "io"), (1.05, -8.0, "io"), (2.10, -6.5, "io")], at)
    model.set_track(cname, "head", "rotation", at, qmul(base_q["head"], qeuler_xyz(hd_p, hd_y, hd_r)))

    rsh_z = key_curve([(0.0, 0.0), (0.42, -4.0, "io"), (1.02, -16.0, "out"), (1.45, -10.0, "io"), (2.10, -9.0, "io")], at)
    lsh_z = key_curve([(0.0, 0.0), (0.48, 4.0, "io"), (1.05, 6.0, "io"), (2.10, 5.0, "io")], at)
    model.set_track(cname, "rightShoulder", "rotation", at, qmul(base_q["rightShoulder"], qeuler_xyz(0.0, 0.0, rsh_z)))
    model.set_track(cname, "leftShoulder", "rotation", at, qmul(base_q["leftShoulder"], qeuler_xyz(0.0, 0.0, lsh_z)))

    # Grounded runway feet (right foot steps subtly forward into contrapposto stance)
    rf_step = key_curve([(0.0, rf_pos0), (0.42, rf_pos0 + np.array([-0.02, 0.0, 0.08]), "io"), (2.10, rf_pos0 + np.array([-0.02, 0.0, 0.08]))], at)
    lock_feet_ik(model, cname, at, np.tile(lf_pos0, (len(at), 1)), rf_step, np.tile(lf_q0, (len(at), 1)), np.tile(rf_q0, (len(at), 1)))

    # Right arm (atomiser): draws gracefully to collarbone (0.44 s) -> razor-clean rising diagonal presentation (1.02 s) -> poised hold!
    w_v, _ = model.eval_world(cname, at)
    sh_r = w_v[model.name_to_node["rightUpperArm"]][:, :3, 3]
    sh_l = w_v[model.name_to_node["leftUpperArm"]][:, :3, 3]
    hip_p = w_v[model.name_to_node["hips"]][:, :3, 3]

    r_tgt = np.empty((len(at), 3), dtype=np.float64)
    l_tgt = np.empty((len(at), 3), dtype=np.float64)
    for k, tv in enumerate(at):
        r_pts = [
            (0.00, rh_pos0, "io"),
            (0.44, sh_r[k] + np.array([0.08, -0.06, 0.22]), "io"),                      # poised draw-in near collarbone
            (1.02, sh_r[k] + np.array([-0.24, 0.28, 0.34]) * (r_reach / 0.50), "out"),  # regal rising diagonal presentation!
            (1.42, sh_r[k] + np.array([-0.22, 0.20, 0.36]) * (r_reach / 0.50), "io"),   # soft editorial settle
            (2.10, sh_r[k] + np.array([-0.22, 0.20, 0.36]) * (r_reach / 0.50), "io"),
        ]
        l_pts = [
            (0.00, lh_pos0, "io"),
            (0.44, hip_p[k] + np.array([0.22, 0.01, -0.02]), "io"),                     # smooth glide toward hip
            (0.96, hip_p[k] + np.array([0.16, 0.04, 0.02]), "io"),                      # crisp runway hand-on-hip!
            (2.10, hip_p[k] + np.array([0.16, 0.04, 0.02]), "io"),
        ]
        for dst, pts in ((r_tgt, r_pts), (l_tgt, l_pts)):
            val = pts[0][1]
            for (t0, v0, _), (t1, v1, e) in zip(pts, pts[1:]):
                if tv <= t0:
                    break
                if tv <= t1:
                    u = (tv - t0) / max(t1 - t0, 1e-9)
                    val = v0 + (v1 - v0) * EASE[e](u)
                    break
                val = v1
            dst[k] = val

    l_pole = key_curve([(0.0, [0.75, -0.45, -0.48]), (0.44, [0.85, -0.30, -0.42]), (0.96, [0.92, -0.18, -0.34]), (2.10, [0.92, -0.18, -0.34])], at)
    q_ru, q_rl = solve_2bone_ik(model, cname, at, "rightUpperArm", "rightLowerArm", "rightHand", r_tgt, np.array([-0.55, -0.60, -0.58]), max_stretch=0.92)
    q_lu, q_ll = solve_2bone_ik(model, cname, at, "leftUpperArm", "leftLowerArm", "leftHand", l_tgt, l_pole, max_stretch=0.92)
    model.set_track(cname, "rightUpperArm", "rotation", at, q_ru)
    model.set_track(cname, "rightLowerArm", "rotation", at, q_rl)
    model.set_track(cname, "leftUpperArm", "rotation", at, q_lu)
    model.set_track(cname, "leftLowerArm", "rotation", at, q_ll)

    # Keep crystal atomiser gracefully angled along presentation line
    _, wq_v = model.eval_world(cname, at)
    rl_wq = wq_v[model.name_to_node["rightLowerArm"]]
    pitch_w = key_curve([(0.0, 0.0), (0.44, 10.0, "io"), (1.02, -26.0, "out"), (1.42, -18.0, "io"), (2.10, -18.0)], at)
    rh_wq_want = qnorm(qmul(qeuler_xyz(pitch_w, np.zeros(len(at)), np.zeros(len(at))), np.tile(rh_q0, (len(at), 1))))
    model.set_track(cname, "rightHand", "rotation", at, qnorm(qmul(qconj(rl_wq), rh_wq_want)))
    smooth_floor_clamp(model, cname, target_y=0.0, sigma=2.5, pin_start=True, min_trigger=-0.004)

    # 4. `death`: smoothly align legs flat as mannequin tips backward + ground hips.y
    at = model.clip_times("death", fps=60)
    w = smoothstep(0.35, 1.10, at)
    for b in ("rightUpperLeg", "rightLowerLeg", "leftUpperLeg", "leftLowerLeg"):
        q_o = model.sample_clip_node("death", b, "rotation", at)
        model.set_track("death", b, "rotation", at, qslerp_arr(q_o, np.array([0.0, 0.0, 0.0, 1.0]), 0.85 * w))
    smooth_floor_clamp(model, "death", target_y=0.0, sigma=3.5, pin_start=True, min_trigger=-0.003)


def repair_volty(model: GLBModel):
    """Ground VOLTY `death` (-18 cm) and `respawn` (-9 cm)."""
    smooth_floor_clamp(model, "death", target_y=0.0, sigma=3.5, pin_start=True, min_trigger=-0.003)
    smooth_floor_clamp(model, "respawn", target_y=0.0, sigma=3.5, pin_start=False, min_trigger=-0.003)
    for cname, _ in model.clips:
        if cname not in ("death", "respawn"):
            smooth_floor_clamp(model, cname, target_y=0.0, sigma=2.5, pin_start=True, min_trigger=-0.02)


def repair_sudo(model: GLBModel):
    """Ground SUDO `death` (-14 cm rear skirt plunge into asphalt -> draped flat on pavement)."""
    at = model.clip_times("death", fps=60)
    w = smoothstep(0.50, 1.15, at)
    for b, tgt in (
        ("skirt_b", qeuler_xyz(-10.0, 0.0, 0.0)),
        ("skirt_bl", qeuler_xyz(-8.0, 4.0, 12.0)),
        ("skirt_br", qeuler_xyz(-8.0, -4.0, -12.0)),
    ):
        if b in model.name_to_node:
            q_o = model.sample_clip_node("death", b, "rotation", at)
            model.set_track("death", b, "rotation", at, qslerp_arr(q_o, tgt, w))
    smooth_floor_clamp(model, "death", target_y=0.0, sigma=3.5, pin_start=True, min_trigger=-0.003)


REPAIRS = {
    "node": repair_node,
    "vending_mimic": repair_vending_mimic,
    "afk": repair_afk,
    "oma": repair_oma,
    "magpie": repair_magpie,
    "hush": repair_hush,
    "mvp": repair_mvp,
    "lux": repair_lux,
    "halo": repair_halo,
    "opal": repair_opal,
    "volty": repair_volty,
    "sudo": repair_sudo,
}


def report_model(mid: str, model: GLBModel, focus_clips: set[str] | None = None):
    print(f"=== {mid} ===")
    for cname, _ in model.clips:
        if focus_clips and cname not in focus_clips:
            continue
        at = model.clip_times(cname)
        low, seam = model.eval_lowest_y(cname, at)
        loops = cname in LOOPS
        flags = []
        if low.min() < -0.025:
            flags.append(f"FLOOR {low.min()*100:.1f}cm")
        if low[-1] > 0.05:
            flags.append(f"END_HIGH +{low[-1]*100:.1f}cm")
        if loops and seam > 0.005:
            flags.append(f"SEAM {seam*100:.1f}cm")
        # Check max per-frame rotation jump on arms for opal ranged
        extra = ""
        if mid == "opal" and cname.startswith("attack_ranged"):
            q_u = model.sample_clip_node(cname, "leftUpperArm", "rotation", at)
            q_l = model.sample_clip_node(cname, "leftLowerArm", "rotation", at)
            du = float(q_angle_deg(q_u[:-1], q_u[1:]).max())
            dl = float(q_angle_deg(q_l[:-1], q_l[1:]).max())
            extra = f"  lArm_max={du:.1f}/{dl:.1f} deg/f"
        flag_s = "  <-- " + "; ".join(flags) if flags else ""
        seam_s = f"  seam={seam*100:.1f}cm" if loops else ""
        print(f"  {cname:16s} low={low.min():+.3f}..{low.max():+.3f} (end={low[-1]:+.3f}){seam_s}{extra}{flag_s}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--src-root", type=Path, required=True, help="Directory holding original untouched art/ tree")
    ap.add_argument("--dst-root", type=Path, required=True, help="Directory to write repaired art/ GLBs into")
    ap.add_argument("--only", type=str, default="", help="Comma-separated list of model ids to repair")
    ap.add_argument("--all-clips", action="store_true", help="Print floor/seam summary for every clip")
    args = ap.parse_args()

    wanted = [x.strip() for x in args.only.split(",") if x.strip()] if args.only else list(REPAIRS.keys())
    focus = {
        "node": {"destroyed", "damaged"},
        "vending_mimic": {"death", "move"},
        "afk": {"idle", "run", "death", "respawn", "victory", "dash", "uplink_arrive"},
        "oma": {"idle", "run", "death", "victory"},
        "magpie": {"death"},
        "hush": {"death", "respawn", "uplink", "uplink_depart", "run"},
        "mvp": {"cast_cone", "death", "respawn", "attack_ranged", "attack_melee"},
        "lux": {"death"},
        "halo": {"uplink_depart", "respawn", "victory", "death"},
        "opal": {"attack_ranged", "attack_ranged_2", "attack_ranged_3", "run", "victory", "death"},
        "volty": {"death", "respawn"},
        "sudo": {"death"},
    }
    for mid in wanted:
        rel = MODEL_PATHS[mid]
        src = args.src_root / rel
        dst = args.dst_root / rel
        m = GLBModel(src)
        REPAIRS[mid](m)
        nbytes = m.write(dst)
        print(f"WROTE {mid}: {dst} ({nbytes:,} bytes)")
        report_model(mid, m, None if args.all_clips else focus.get(mid))


if __name__ == "__main__":
    main()

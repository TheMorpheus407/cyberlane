"""Runs inside the Unreal editor (headless): imports every rigged GLB of a directory as /Game/Figures/<id>/ and
proves each clip against the delivered file.

    UnrealEditor-Cmd Cyberlane.uproject -ExecutePythonScript="import_figures.py <dir> [--force] [--only=<id>] [--tables=<dir>]"

<dir> holds the models as Build/glb_for_unreal.py repacked them (the ten Operatives, the units, the Holdfast
structures); <id> is the file's base name. Each arrives as delivered: skeletal mesh, skeleton and one animation
sequence per clip. Nothing is edited after the import except the material instances' parent (the project's copies
of the glTF materials, flagged for skeletal meshes) and the markers of the tables, which become notifies.

The proof, per figure and clip: every joint's pose in the model's space is computed from the GLB by this script
(key times at ten per second, parents multiplied down from the scene root) and compared with the pose Unreal
plays for the imported sequence, compressed as the game plays it. Tolerance 2 mm and 0.5 degrees. A clip that
differs is reported by name with its worst joint, and the run ends with CYBERLANE_FIGURES_FAILED.

Output: one line "CYBERLANE_FIGURE {json}" per figure and <dir>/catalogue.json (mesh, skeleton, clip -> sequence).
"""
import glob
import hashlib
import json
import math
import os
import struct
import sys

import unreal

args = sys.argv[1:]
src = args[0]
force = "--force" in args
only = [a.split("=", 1)[1] for a in args if a.startswith("--only=")]
tables_dir = ([a.split("=", 1)[1] for a in args if a.startswith("--tables=")] or [src])[0]

TOLERANCE_CM = 0.2
TOLERANCE_DEG = 0.5
SAMPLES_PER_SECOND = 10
MARKERS = ("fire", "hit", "cast", "go", "land", "peak", "down", "snap")

tools = unreal.AssetToolsHelpers.get_asset_tools()
registry = unreal.AssetRegistryHelpers.get_asset_registry()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
poses = unreal.AnimPoseExtensions
anims = unreal.AnimationLibrary


# ---- the delivered file, read by this script -------------------------------------------------------------------

def read_glb(path):
    with open(path, "rb") as f:
        f.read(12)
        n, _ = struct.unpack("<I4s", f.read(8))
        doc = json.loads(f.read(n))
        n, _ = struct.unpack("<I4s", f.read(8))
        return doc, f.read(n)


def accessor(doc, blob, index):
    a = doc["accessors"][index]
    view = doc["bufferViews"][a["bufferView"]]
    width = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[a["type"]]
    offset = view.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = view.get("byteStride", 0) or width * 4
    return [struct.unpack_from("<%df" % width, blob, offset + k * stride) for k in range(a["count"])]


def quat_matrix(q):
    x, y, z, w = q
    n = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    x, y, z, w = x / n, y / n, z / n, w / n
    return [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]


def trs(t, q, s):
    """Rows of the upper 3x4 of T * R * S."""
    r = quat_matrix(q)
    return [[r[i][0] * s[0], r[i][1] * s[1], r[i][2] * s[2], t[i]] for i in range(3)]


def mul(a, b):
    out = []
    for i in range(3):
        row = [a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] for j in range(4)]
        row[3] += a[i][3]
        out.append(row)
    return out


def lerp(a, b, f):
    return tuple(x + (y - x) * f for x, y in zip(a, b))


def slerp(a, b, f):
    dot = sum(x * y for x, y in zip(a, b))
    if dot < 0:
        b, dot = tuple(-x for x in b), -dot
    if dot > 0.9995:
        return lerp(a, b, f)
    theta = math.acos(min(1.0, dot))
    wa, wb = math.sin((1 - f) * theta) / math.sin(theta), math.sin(f * theta) / math.sin(theta)
    return tuple(x * wa + y * wb for x, y in zip(a, b))


class Delivered:
    """Node tree and clips of a GLB; pose(clip, time) gives every node's matrix in the model's space (metres)."""

    def __init__(self, path):
        self.doc, blob = read_glb(path)
        doc = self.doc
        self.nodes = doc["nodes"]
        self.parent = {}
        for i, node in enumerate(self.nodes):
            for child in node.get("children", []):
                self.parent[child] = i
        self.joints = sorted({j for skin in doc.get("skins", []) for j in skin["joints"]})
        self.order = []
        stack = list(doc["scenes"][doc.get("scene", 0)]["nodes"])
        while stack:
            i = stack.pop()
            self.order.append(i)
            stack.extend(self.nodes[i].get("children", []))
        self.clips = {}
        cache = {}
        for animation in doc.get("animations", []):
            tracks, end = {}, 0.0
            for channel in animation["channels"]:
                sampler = animation["samplers"][channel["sampler"]]
                for key in (sampler["input"], sampler["output"]):
                    if key not in cache:
                        cache[key] = accessor(doc, blob, key)
                times = [t[0] for t in cache[sampler["input"]]]
                values = cache[sampler["output"]]
                kind = sampler.get("interpolation", "LINEAR")
                if kind == "CUBICSPLINE":
                    values = values[1::3]
                end = max(end, times[-1])
                tracks[(channel["target"]["node"], channel["target"]["path"])] = (times, values, kind)
            self.clips[animation.get("name", "clip%d" % len(self.clips))] = (tracks, end)

    @staticmethod
    def sample(track, time, rotation):
        times, values, kind = track
        if time <= times[0]:
            return values[0]
        if time >= times[-1]:
            return values[len(times) - 1]
        lo, hi = 0, len(times) - 1
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if times[mid] <= time:
                lo = mid
            else:
                hi = mid
        if kind == "STEP":
            return values[lo]
        f = (time - times[lo]) / (times[hi] - times[lo])
        return slerp(values[lo], values[hi], f) if rotation else lerp(values[lo], values[hi], f)

    def pose(self, clip, time):
        tracks = self.clips[clip][0] if clip else {}
        world = {}
        for i in self.order:
            node = self.nodes[i]
            if "matrix" in node:
                m = node["matrix"]
                local = [[m[0], m[4], m[8], m[12]], [m[1], m[5], m[9], m[13]], [m[2], m[6], m[10], m[14]]]
            else:
                t = tracks.get((i, "translation"))
                q = tracks.get((i, "rotation"))
                s = tracks.get((i, "scale"))
                local = trs(self.sample(t, time, False) if t else node.get("translation", (0, 0, 0)),
                            self.sample(q, time, True) if q else node.get("rotation", (0, 0, 0, 1)),
                            self.sample(s, time, False) if s else node.get("scale", (1, 1, 1)))
            world[i] = mul(world[self.parent[i]], local) if i in self.parent else local
        return world


# ---- comparison ------------------------------------------------------------------------------------------------

# How the importer may have turned glTF's axes (x right, y up, z front; metres) into Unreal's (centimetres). The
# one that fits the rest pose is found once per figure and then holds for every clip; it is reported.
AXES = {
    "x,z,y": ((1, 0, 0), (0, 0, 1), (0, 1, 0)),
    "-x,z,y": ((-1, 0, 0), (0, 0, 1), (0, 1, 0)),
    "x,-z,y": ((1, 0, 0), (0, 0, -1), (0, 1, 0)),
    "-x,-z,y": ((-1, 0, 0), (0, 0, -1), (0, 1, 0)),
    "z,x,y": ((0, 0, 1), (1, 0, 0), (0, 1, 0)),
    "-z,x,y": ((0, 0, -1), (1, 0, 0), (0, 1, 0)),
    "z,-x,y": ((0, 0, 1), (-1, 0, 0), (0, 1, 0)),
    "-z,-x,y": ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),
}


def unit_columns(m):
    cols = []
    for j in range(3):
        c = [m[0][j], m[1][j], m[2][j]]
        n = math.sqrt(sum(v * v for v in c)) or 1.0
        cols.append([v / n for v in c])
    return cols


def expected(m, axes):
    """Position (cm) and rotation columns of a glTF model-space matrix in Unreal's axes."""
    c = AXES[axes]
    position = [100.0 * sum(c[i][k] * m[k][3] for k in range(3)) for i in range(3)]
    if min(sum(m[i][j] ** 2 for i in range(3)) for j in range(3)) < 1e-10:
        return position, None
    columns = [[sum(c[i][k] * col[k] for k in range(3)) for i in range(3)] for col in unit_columns(m)]
    # C * R * C^T: the columns above are C * R; apply C^T on the right.
    rotation = [[sum(columns[k][i] * c[j][k] for k in range(3)) for j in range(3)] for i in range(3)]
    return position, rotation


def played(transform):
    t, q = transform.translation, transform.rotation
    return [t.x, t.y, t.z], quat_matrix((q.x, q.y, q.z, q.w))


def difference(want, got):
    (wp, wr), (gp, gr) = want, got
    distance = math.sqrt(sum((a - b) ** 2 for a, b in zip(wp, gp)))
    if wr is None:  # a joint scaled to nothing (a prop put away) has no orientation to compare
        return distance, 0.0
    trace = sum(wr[i][j] * gr[i][j] for i in range(3) for j in range(3))
    return distance, math.degrees(math.acos(max(-1.0, min(1.0, (trace - 1) / 2))))


def options(kind):
    o = unreal.AnimPoseEvaluationOptions()
    o.set_editor_property("evaluation_type", kind)
    o.set_editor_property("extract_root_motion", False)
    o.set_editor_property("should_retarget", False)
    return o


COMPRESSED = options(unreal.AnimDataEvalType.COMPRESSED)
RAW = options(unreal.AnimDataEvalType.RAW)


def bone_of(name, bones):
    for candidate in (name, name.replace(":", "_").replace(" ", "_").replace(".", "_")):
        if candidate in bones:
            return candidate
    return None


def check(delivered, sequences, mesh):
    """Compare every clip; returns (report, failures)."""
    rest = poses.get_reference_pose(mesh.skeleton) if hasattr(poses, "get_reference_pose") else None
    first = next(iter(sequences.values()))
    probe = poses.get_anim_pose_at_time(first, 0.0, RAW)
    bones = {str(b) for b in poses.get_bone_names(probe)}
    pairs = [(j, bone_of(delivered.nodes[j].get("name", ""), bones)) for j in delivered.joints]
    missing = [delivered.nodes[j].get("name") for j, b in pairs if b is None]
    pairs = [(j, b) for j, b in pairs if b is not None]

    clip0 = next(iter(sequences))
    world = delivered.pose(clip0, 0.0)
    fit = {}
    for axes in AXES:
        worst = 0.0
        for j, b in pairs:
            d, a = difference(expected(world[j], axes), played(poses.get_bone_pose(probe, b, unreal.AnimPoseSpaces.WORLD)))
            worst = max(worst, d + a)
        fit[axes] = worst
    axes = min(fit, key=fit.get)

    report, failures = {"axes": axes, "joints": len(pairs), "missing": missing, "clips": {}}, []
    for clip, sequence in sequences.items():
        end = delivered.clips[clip][1]
        length = sequence.get_play_length()
        # A joint the clip scales to nothing must arrive at nothing too (its position alone would not show it).
        vanish = 0.0
        worst = {"cm": 0.0, "deg": 0.0, "raw_cm": 0.0, "raw_deg": 0.0, "joint": None, "at": 0.0}
        steps = int(round(end * SAMPLES_PER_SECOND))
        for k in range(steps + 1):
            time = min(k / SAMPLES_PER_SECOND, end)
            world = delivered.pose(clip, time)
            for kind, tag in ((COMPRESSED, ""), (RAW, "raw_")):
                pose = poses.get_anim_pose_at_time(sequence, min(time, length), kind)
                for j, b in pairs:
                    d, a = difference(expected(world[j], axes), played(poses.get_bone_pose(pose, b, unreal.AnimPoseSpaces.WORLD)))
                    if not tag and (d / TOLERANCE_CM > worst["cm"] / TOLERANCE_CM and d > worst["cm"] or a > worst["deg"]) and (d > TOLERANCE_CM or a > TOLERANCE_DEG):
                        worst["joint"], worst["at"] = b, round(time, 3)
                    if not tag:
                        size = poses.get_bone_pose(pose, b, unreal.AnimPoseSpaces.WORLD).scale3d
                        want = math.sqrt(max(sum(world[j][i][c] ** 2 for i in range(3)) for c in range(3)))
                        vanish = max(vanish, abs(max(abs(size.x), abs(size.y), abs(size.z)) - want))
                    worst[tag + "cm"] = max(worst[tag + "cm"], d)
                    worst[tag + "deg"] = max(worst[tag + "deg"], a)
        ok = worst["cm"] <= TOLERANCE_CM and worst["deg"] <= TOLERANCE_DEG and abs(length - end) <= 1e-3 and vanish <= 0.01
        entry = {"ok": ok, "seconds": round(end, 3), "imported_seconds": round(length, 3),
                 "cm": round(worst["cm"], 4), "deg": round(worst["deg"], 4), "raw_cm": round(worst["raw_cm"], 4), "raw_deg": round(worst["raw_deg"], 4), "scale": round(vanish, 4)}
        if not ok:
            entry["joint"], entry["at"] = worst["joint"], worst["at"]
            failures.append(clip)
        report["clips"][clip] = entry
    return report, failures


# ---- materials -------------------------------------------------------------------------------------------------

copies = {}
materials_dirty = False
FIGURE_PARENTS = {
    "MI_Default_Opaque": "/Game/Materials/MI_Figure_Opaque",
    "MI_Default_Opaque_DS": "/Game/Materials/MI_Figure_Opaque_DS",
    "M_Default": "/Game/Materials/M_Figure",
}


def project_copy(asset):
    """The /Game/Materials copy of an engine material or material instance, flagged for what the project draws."""
    global materials_dirty
    name = asset.get_name()
    if name in copies:
        return copies[name]
    figure_path = FIGURE_PARENTS.get(name)
    if figure_path and eal.does_asset_exist(figure_path):
        copy = eal.load_asset(figure_path)
        copies[name] = copy
        return copy
    path = "/Game/Materials/" + name
    created = not eal.does_asset_exist(path)
    copy = eal.duplicate_loaded_asset(asset, path) if created else eal.load_asset(path)
    changed = created
    if isinstance(copy, unreal.Material):
        mat_changed = False
        for flag in ("used_with_nanite", "used_with_instanced_static_meshes", "used_with_skeletal_mesh"):
            try:
                if not copy.get_editor_property(flag):
                    copy.set_editor_property(flag, True)
                    mat_changed = True
            except Exception as error:  # a flag this engine version does not have
                unreal.log_warning("CYBERLANE_MATERIAL flag %s: %s" % (flag, error))
        if mat_changed:
            mel.recompile_material(copy)
            changed = True
    elif isinstance(copy, unreal.MaterialInstanceConstant) and copy.parent and not copy.parent.get_path_name().startswith("/Game/"):
        mel.set_material_instance_parent(copy, project_copy(copy.parent))
        mel.update_material_instance(copy)
        changed = True
    if changed:
        eal.save_loaded_asset(copy)
        materials_dirty = True
    copies[name] = copy
    return copy


def file_sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


# ---- markers ---------------------------------------------------------------------------------------------------

def load_table(name):
    path = os.path.join(tables_dir, name)
    return json.load(open(path)) if os.path.exists(path) else {}


operatives = load_table("operatives_table.json")
units = load_table("units_table.json")
structures = load_table("structures_table.json")


def markers_of(figure, clip):
    """{marker: seconds} of a clip from the tables (the Operatives share their clips' markers)."""
    if figure in operatives.get("figures", {}):
        entry = operatives.get("clips", {}).get(clip, {}).get("markers", {})
    else:
        entry = (structures.get(figure) or units.get(figure) or {}).get("clips", {}).get(clip, {})
    return {k: float(v) for k, v in entry.items() if k in MARKERS and isinstance(v, (int, float))}


def write_markers(figure, sequences):
    marker_class = getattr(unreal, "CyberlaneMarkerNotify", None)
    count = 0
    for clip, sequence in sequences.items():
        wanted = markers_of(figure, clip)
        if not wanted or marker_class is None:
            continue
        anims.remove_all_animation_notify_tracks(sequence)
        anims.add_animation_notify_track(sequence, "Markers")
        for name, seconds in wanted.items():
            notify = anims.add_animation_notify_event(sequence, "Markers", min(seconds, sequence.get_play_length()), marker_class)
            notify.set_editor_property("marker", name)
            count += 1
        eal.save_loaded_asset(sequence)
    return count


# ---- the import's settings -------------------------------------------------------------------------------------

BAKE_RATE = 60
manager = unreal.InterchangeManager.get_interchange_manager_scripted()


def pipelines():
    """The engine's own glTF pipelines with one change: bone tracks are baked at 60 per second.

    The importer's default is 30. HUSH's clips are keyed at 60 and two of them last 0.75 s, which is 22.5 frames
    at 30: the importer stretched them onto whole frames and the pose ran up to 11 cm beside the delivered one.
    Every delivered clip is keyed at 30 or 60 per second, so at 60 each key lands on a frame and nothing is resampled.
    """
    path = "/Game/Figures/_Import/GLTFAssetsPipeline"
    if not eal.does_asset_exist(path):
        eal.duplicate_asset("/Interchange/Pipelines/DefaultGLTFAssetsPipeline", path)
    pipeline = eal.load_asset(path)
    animation = pipeline.get_editor_property("animation_pipeline")
    animation.set_editor_property("use30_hz_to_bake_bone_animation", False)
    animation.set_editor_property("custom_bone_animation_sample_rate", BAKE_RATE)
    eal.save_loaded_asset(pipeline)
    return [unreal.SoftObjectPath(path), unreal.SoftObjectPath("/Interchange/Pipelines/DefaultGLTFPipeline")]


# ---- the run ---------------------------------------------------------------------------------------------------

catalogue_path = os.path.join(src, "catalogue.json")
catalogue = json.load(open(catalogue_path)) if os.path.exists(catalogue_path) else {}
failed = {}
files = sorted(glob.glob(os.path.join(src, "*.glb")))
for path in files:
    figure = os.path.splitext(os.path.basename(path))[0]
    if only and figure not in only:
        continue
    dest = "/Game/Figures/" + figure
    digest = file_sha256(path)
    stale = catalogue.get(figure, {}).get("sha256") != digest
    if force or stale or not registry.get_assets_by_path(dest, recursive=True):
        if eal.does_directory_exist(dest):
            eal.delete_directory(dest)
        parameters = unreal.ImportAssetParameters()
        parameters.is_automated = True
        parameters.replace_existing = True
        parameters.override_pipelines = pipelines()
        manager.import_asset(dest, unreal.InterchangeManager.create_source_data(path), parameters)
        eal.save_directory(dest, only_if_is_dirty=False, recursive=True)
    meshes, found = [], {}
    for data in registry.get_assets_by_path(dest, recursive=True):
        asset = data.get_asset()
        if asset is None:
            continue
        if isinstance(asset, unreal.SkeletalMesh):
            meshes.append(asset)
        elif isinstance(asset, unreal.AnimSequence):
            found[str(asset.get_name())] = asset
        elif isinstance(asset, unreal.MaterialInstanceConstant) and asset.parent and not asset.parent.get_path_name().startswith("/Game/"):
            switches = {n: mel.get_material_instance_static_switch_parameter_value(asset, n) for n in mel.get_static_switch_parameter_names(asset)}
            mel.set_material_instance_parent(asset, project_copy(asset.parent))
            for n, value in switches.items():
                mel.set_material_instance_static_switch_parameter_value(asset, n, value)
            mel.update_material_instance(asset)
            eal.save_loaded_asset(asset)
    delivered = Delivered(path)
    out = {"figure": figure, "meshes": [m.get_path_name() for m in meshes], "delivered_clips": len(delivered.clips)}
    if not meshes:
        out["error"] = "no skeletal mesh arrived"
        failed[figure] = ["(import)"]
        unreal.log("CYBERLANE_FIGURE " + json.dumps(out))
        continue
    # A figure delivered in several skinned pieces arrives as several meshes on one skeleton; the body leads.
    meshes.sort(key=lambda m: (str(m.get_name()) != "body", str(m.get_name())))
    mesh = meshes[0]
    out["skeletons"] = sorted({m.skeleton.get_path_name() for m in meshes if m.skeleton})
    sequences, lost = {}, []
    for clip in delivered.clips:
        match = found.get(clip) or found.get(figure + clip) or found.get(figure + "_" + clip)
        if match is None:
            lost.append(clip)
        else:
            sequences[clip] = match
    report, failures = check(delivered, sequences, mesh) if sequences else ({}, [])
    failures = ["%s (no sequence)" % c for c in lost] + failures
    out.update(report)
    out["markers"] = write_markers(figure, sequences)
    out["sequence_names"] = sorted(found)[:4]
    clips = out.pop("clips", {})
    out["checked"] = len(clips)
    out["worst_cm"] = max([c["cm"] for c in clips.values()] or [0])
    out["worst_deg"] = max([c["deg"] for c in clips.values()] or [0])
    out["worst_raw_cm"] = max([c["raw_cm"] for c in clips.values()] or [0])
    out["worst_raw_deg"] = max([c["raw_deg"] for c in clips.values()] or [0])
    out["failed"] = {c: clips.get(c, {}) for c in failures}
    if failures:
        failed[figure] = failures
    catalogue[figure] = {"mesh": mesh.get_path_name(), "parts": [m.get_path_name() for m in meshes[1:]], "skeleton": mesh.skeleton.get_path_name() if mesh.skeleton else None,
                         "clips": {c: s.get_path_name() for c, s in sequences.items()}, "proof": clips, "sha256": digest}
    unreal.log("CYBERLANE_FIGURE " + json.dumps(out))

with open(catalogue_path, "w") as f:
    json.dump(catalogue, f, indent=1, sort_keys=True)
eal.save_directory("/Game/Figures", only_if_is_dirty=True, recursive=True)
if materials_dirty:
    eal.save_directory("/Game/Materials", only_if_is_dirty=True, recursive=True)
if failed:
    unreal.log_error("CYBERLANE_FIGURES_FAILED " + json.dumps(failed))
else:
    unreal.log("CYBERLANE_FIGURES_DONE %d figures, every clip within %.1f mm and %.1f degrees" % (len(catalogue), TOLERANCE_CM * 10, TOLERANCE_DEG))

"""Runs in Blender (-b --factory-startup -P): the delivered file's own poses, one small picture per clip time.

    blender -b --factory-startup -P clip_reference.py -- <model.glb> <job.json> <out dir>

The job (clip_sheet.py plan, manifest "reference") names the model's clips and the times of each; the view is the
clip sheet's (the same angle, the same metres per cell), so that a row of these pictures stands under the engine's
row of the same clip. Blender's own glTF importer reads the file and Blender skins it: nothing of Unreal and
nothing of this repository's importers takes part.
"""
import json
import math
import os
import sys

import bpy
from mathutils import Vector

glb, job_path, out = sys.argv[sys.argv.index("--") + 1:][:3]
job = json.load(open(job_path))
VIEWS = {"close": (25.0, 1.55, 2.4, 0.12), "large": (40.0, 6.4, 6.6, 0.3)}   # pitch, metres per cell, height of the box, its share below the floor line
pitch, dx, tall, below = VIEWS[job["view"]]
pitch = math.radians(pitch)
os.makedirs(out, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = 60
bpy.ops.import_scene.gltf(filepath=glb)
roots = [o for o in scene.objects if o.parent is None]
for o in roots:
    o.scale = [s * job["scale"] for s in o.scale]
    o.location.z += job.get("lift", 0.0)
armatures = [o for o in scene.objects if o.type == "ARMATURE"]

# The floor the feet stand on.
bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, 0))
floor = bpy.context.object
floor.color = (0.16, 0.17, 0.2, 1)

width = 266
height = round(width / dx * math.cos(pitch) * tall * (1 + below))
camera_data = bpy.data.cameras.new("view")
camera_data.type = "ORTHO"
camera_data.ortho_scale = max(dx, dx * height / width)
camera_data.clip_end = 400
camera = bpy.data.objects.new("view", camera_data)
scene.collection.objects.link(camera)
target = Vector((0, 0, (1 - below) / 2 * tall))
camera.location = target + 120 * Vector((0, -math.cos(pitch), math.sin(pitch)))
camera.rotation_euler = (target - camera.location).to_track_quat("-Z", "Y").to_euler()
scene.camera = camera
scene.render.engine = "BLENDER_WORKBENCH"
scene.render.resolution_x, scene.render.resolution_y, scene.render.resolution_percentage = width, height, 100
scene.render.image_settings.file_format = "PNG"
scene.display.shading.light = "STUDIO"
scene.display.shading.color_type = "TEXTURE"
scene.display.shading.show_shadows = True
scene.display.shading.show_object_outline = False
world = bpy.data.worlds.new("w")
world.color = (0.2, 0.21, 0.24)
scene.world = world
for o in scene.objects:
    if o.type == "MESH" and o is not floor:
        o.color = (0.8, 0.8, 0.8, 1)
floor_material = bpy.data.materials.new("floor")
floor_material.diffuse_color = (0.16, 0.17, 0.2, 1)
floor.data.materials.append(floor_material)
scene.display.shading.color_type = "TEXTURE"


def play(name):
    """Makes the clip the only animation of every animated object of the file."""
    found = False
    for o in scene.objects:
        if o.type == "ARMATURE":
            # A joint the clip does not key rests (glTF); Blender would leave it where the last clip put it.
            for bone in o.pose.bones:
                bone.location, bone.rotation_quaternion, bone.scale = (0, 0, 0), (1, 0, 0, 0), (1, 1, 1)
        data = o.animation_data
        if data is None:
            continue
        for track in data.nla_tracks:
            track.mute = True
        action = None
        for track in data.nla_tracks:
            for strip in track.strips:
                if strip.action and (strip.action.name == name or track.name == name or strip.name == name):
                    action = strip.action
        if action is None and o.type == "ARMATURE":
            action = bpy.data.actions.get(name)
        data.action = action
        if action is not None:
            found = True
            if hasattr(data, "action_slot") and data.action_slot is None and len(getattr(action, "slots", [])):
                suitable = getattr(data, "action_suitable_slots", None)
                data.action_slot = (suitable[0] if suitable else action.slots[0])
    return found


missing = []
for clip, times in job["clips"].items():
    if not play(clip):
        missing.append(clip)
        continue
    for k, t in enumerate(times):
        frame = t * 60.0
        scene.frame_set(int(math.floor(frame)), subframe=frame - math.floor(frame))
        scene.render.filepath = os.path.join(out, "%s-%02d.png" % (clip, k))
        bpy.ops.render.render(write_still=True)
print("CLIP_REFERENCE %s: %d clips, missing %s, actions %s" % (job["model"], len(job["clips"]), missing, [a.name for a in bpy.data.actions][:30]))

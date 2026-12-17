"""Runs inside the Unreal editor (headless): imports every GLB of a directory as /Game/World/<key>.

    UnrealEditor-Cmd Cyberlane.uproject -ExecutePythonScript="import_world.py <dir> [--force]" -RenderOffscreen -unattended

<key> is the file's base name with '-' and '.' as '_'. Static meshes get Nanite, so that the delivered triangle
counts are drawn as they are. One line "CYBERLANE_IMPORT {json}" per file reports what arrived (bounds in
centimetres, fallback triangles, materials and their parent): the scene builder and the checks read these lines.
"""
import glob
import json
import os
import sys

import unreal

args = sys.argv[1:]
src = args[0]
force = "--force" in args
only = [a.split("=", 1)[1] for a in args if a.startswith("--only=")]

tools = unreal.AssetToolsHelpers.get_asset_tools()
registry = unreal.AssetRegistryHelpers.get_asset_registry()
mesh_subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def key_of(path):
    return os.path.splitext(os.path.basename(path))[0].replace("-", "_").replace(".", "_")


def report(key):
    out = {"key": key, "meshes": []}
    for data in registry.get_assets_by_path("/Game/World/" + key, recursive=True):
        asset = data.get_asset()
        if isinstance(asset, unreal.StaticMesh):
            box = asset.get_bounding_box()
            materials = []
            for slot in asset.static_materials:
                m = slot.material_interface
                entry = {"name": str(m.get_name()) if m else None}
                if isinstance(m, unreal.MaterialInstance) and m.parent:
                    entry["parent"] = str(m.parent.get_name())
                materials.append(entry)
            out["meshes"].append({
                "path": str(data.package_name),
                "min": [box.min.x, box.min.y, box.min.z], "max": [box.max.x, box.max.y, box.max.z],
                "triangles": asset.get_num_triangles(0),
                "nanite": bool(asset.get_editor_property("nanite_settings").enabled),
                "materials": materials,
            })
    unreal.log("CYBERLANE_IMPORT " + json.dumps(out))


files = sorted(glob.glob(os.path.join(src, "*.glb")))
for path in files:
    key = key_of(path)
    if only and key not in only:
        continue
    dest = "/Game/World/" + key
    # The ground (ground_*) is not a delivered model: Build/dump_scene.ts cuts it from the layout at every dump, so it
    # changes with the layout code and is imported anew every time (a few seconds); every other model is kept.
    if registry.get_assets_by_path(dest, recursive=True) and not force and not key.startswith("ground_"):
        report(key)
        continue
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = dest
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    for data in registry.get_assets_by_path(dest, recursive=True):
        asset = data.get_asset()
        if isinstance(asset, unreal.StaticMesh):
            settings = asset.get_editor_property("nanite_settings")
            settings.enabled = True
            mesh_subsystem.set_nanite_settings(asset, settings, apply_changes=True)
            unreal.EditorAssetLibrary.save_loaded_asset(asset)
    report(key)


# The engine's glTF parent materials are not flagged for Nanite or instanced meshes, and a game (unlike the editor)
# cannot add the flag: it would draw the grey default material. The project keeps its own copies with the flags
# set (/Game/Materials) and every imported material instance hangs below them, parameters and textures untouched.
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
copies = {}


def project_copy(asset):
    """The /Game/Materials copy of an engine material or material instance (made on first use)."""
    name = asset.get_name()
    if name in copies:
        return copies[name]
    path = "/Game/Materials/" + name
    copy = eal.load_asset(path) if eal.does_asset_exist(path) else eal.duplicate_loaded_asset(asset, path)
    if isinstance(copy, unreal.Material):
        for flag in ("used_with_nanite", "used_with_instanced_static_meshes", "used_with_static_lighting"):
            try:
                copy.set_editor_property(flag, flag != "used_with_static_lighting")
            except Exception as error:  # a flag this engine version does not have
                unreal.log_warning("CYBERLANE_MATERIAL flag %s: %s" % (flag, error))
        mel.recompile_material(copy)
    elif isinstance(copy, unreal.MaterialInstanceConstant) and copy.parent and not copy.parent.get_path_name().startswith("/Game/"):
        mel.set_material_instance_parent(copy, project_copy(copy.parent))
        mel.update_material_instance(copy)
    eal.save_loaded_asset(copy)
    copies[name] = copy
    return copy


moved = 0
for data in registry.get_assets_by_path("/Game/World", recursive=True):
    asset = data.get_asset()
    if isinstance(asset, unreal.MaterialInstanceConstant) and asset.parent and not asset.parent.get_path_name().startswith("/Game/"):
        mel.set_material_instance_parent(asset, project_copy(asset.parent))
        mel.update_material_instance(asset)
        eal.save_loaded_asset(asset)
        moved += 1
unreal.log("CYBERLANE_MATERIALS %d instances moved below %s" % (moved, sorted(copies)))
unreal.EditorAssetLibrary.save_directory("/Game/World", only_if_is_dirty=True, recursive=True)
unreal.EditorAssetLibrary.save_directory("/Game/Materials", only_if_is_dirty=True, recursive=True)
unreal.log("CYBERLANE_IMPORT_DONE %d files" % len(files))

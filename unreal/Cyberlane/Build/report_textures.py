"""Runs inside the Unreal editor (headless): how every texture below a content path is imported.

    remote.sh py report_textures.py [/Game/World]

One line "CYBERLANE_TEXTURE {json}" per texture: size, compression, group, mip generation, streaming, sRGB and the
size the platform will hold. The texture audit (Build/audit_textures.py) says what the models deliver; this says
what the engine makes of it.
"""
import json
import sys

import unreal

root = sys.argv[1] if len(sys.argv) > 1 else "/Game/World"
registry = unreal.AssetRegistryHelpers.get_asset_registry()
count = 0
for data in registry.get_assets_by_path(root, recursive=True):
    asset = data.get_asset()
    if not isinstance(asset, unreal.Texture2D):
        continue
    entry = {"path": str(data.package_name), "size": [asset.blueprint_get_size_x(), asset.blueprint_get_size_y()]}
    for key in ("compression_settings", "lod_group", "mip_gen_settings", "never_stream", "srgb", "lod_bias", "max_texture_size",
                "filter", "compression_quality", "virtual_texture_streaming", "mip_load_options", "power_of_two_mode",
                "lossy_compression_amount", "compression_no_alpha"):
        try:
            entry[key] = str(asset.get_editor_property(key)).replace("TextureCompressionSettings.", "").replace("TextureGroup.", "").replace("TextureMipGenSettings.", "")
        except Exception as error:
            entry[key] = "?"
    unreal.log("CYBERLANE_TEXTURE " + json.dumps(entry))
    count += 1
unreal.log("CYBERLANE_TEXTURES_DONE %d below %s" % (count, root))

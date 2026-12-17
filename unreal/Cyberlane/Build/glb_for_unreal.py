#!/usr/bin/env python3
"""Repack a GLB so that Unreal's glTF importer reads it: WebP images (EXT_texture_webp) become PNG, and an
animation sampler with more values than key times is cut to its key times (trim_samplers).

Geometry, UVs, normals, material factors and every other byte of the delivered model stay as they are; only the
container of the images changes (WebP -> PNG is lossless from the decoded pixels on). Usage:
    glb_for_unreal.py <in.glb> <out.glb> [--max-size N]
"""
import io
import json
import os
import struct
import sys

from PIL import Image


def read_glb(path):
    with open(path, "rb") as f:
        magic, version, _length = struct.unpack("<4sII", f.read(12))
        assert magic == b"glTF" and version == 2, path
        n, kind = struct.unpack("<I4s", f.read(8))
        assert kind == b"JSON"
        doc = json.loads(f.read(n))
        n, kind = struct.unpack("<I4s", f.read(8))
        assert kind == b"BIN\0"
        return doc, f.read(n)


def write_glb(path, doc, chunks):
    blob = b"".join(chunks)
    blob += b"\0" * (-len(blob) % 4)
    doc["buffers"] = [{"byteLength": len(blob)}]
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    # Written beside the target and renamed: remote.sh repacks only what is older than its source, so a repack killed
    # while writing (the build machine's memory was full) must not leave a cut file that looks done.
    part = path + ".part"
    with open(part, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(text) + 8 + len(blob)))
        f.write(struct.pack("<I4s", len(text), b"JSON") + text)
        f.write(struct.pack("<I4s", len(blob), b"BIN\0") + blob)
    os.replace(part, path)


def trim_samplers(doc):
    """Give every animation sampler exactly one value per key time.

    The Holdfast core's clip `destroyed` arrived with 38 samplers whose value accessor holds twice as many values as
    there are key times (194 for 97); all of them repeat one value, so the joint rests in the browser. Unreal's
    importer rejects such a curve and leaves the joint in its bind pose instead. The values stay in the file as delivered; the sampler
    gets its own accessor entry over the same bytes whose count is the number of key times.
    """
    accessors, trimmed = doc.get("accessors", []), 0
    for animation in doc.get("animations", []):
        for sampler in animation["samplers"]:
            per_key = 3 if sampler.get("interpolation") == "CUBICSPLINE" else 1
            want = accessors[sampler["input"]]["count"] * per_key
            output = accessors[sampler["output"]]
            if output["count"] > want:
                accessors.append(dict(output, count=want))
                sampler["output"] = len(accessors) - 1
                trimmed += 1
    return trimmed


def main():
    src, dst = sys.argv[1], sys.argv[2]
    max_size = int(sys.argv[sys.argv.index("--max-size") + 1]) if "--max-size" in sys.argv else 0
    doc, data = read_glb(src)
    views = doc["bufferViews"]
    image_views = {im["bufferView"]: im for im in doc.get("images", []) if "bufferView" in im}
    chunks, offset = [], 0
    for i, view in enumerate(views):
        raw = data[view.get("byteOffset", 0):view.get("byteOffset", 0) + view["byteLength"]]
        im = image_views.get(i)
        if im is not None and (im.get("mimeType") == "image/webp" or max_size):
            picture = Image.open(io.BytesIO(raw))
            if max_size and max(picture.size) > max_size:
                picture.thumbnail((max_size, max_size), Image.LANCZOS)
            if picture.mode not in ("RGB", "RGBA", "L"):
                picture = picture.convert("RGBA")
            out = io.BytesIO()
            picture.save(out, "PNG", compress_level=3)
            raw = out.getvalue()
            im["mimeType"] = "image/png"
        raw += b"\0" * (-len(raw) % 4)
        view["byteOffset"] = offset
        view["byteLength"] = len(raw) if im is not None else view["byteLength"]
        chunks.append(raw)
        offset += len(raw)
    for tex in doc.get("textures", []):
        ext = tex.get("extensions", {}).pop("EXT_texture_webp", None)
        if ext is not None:
            tex["source"] = ext["source"]
        if "extensions" in tex and not tex["extensions"]:
            del tex["extensions"]
    for key in ("extensionsUsed", "extensionsRequired"):
        if key in doc:
            doc[key] = [e for e in doc[key] if e != "EXT_texture_webp"]
            if not doc[key]:
                del doc[key]
    trimmed = trim_samplers(doc)
    if trimmed:
        print("%s: %d animation samplers had more values than key times; the surplus is left out" % (src, trimmed))
    write_glb(dst, doc, chunks)


if __name__ == "__main__":
    main()

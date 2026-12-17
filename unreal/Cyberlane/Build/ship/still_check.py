#!/usr/bin/env python3
"""Checks a still the packaged game wrote and the game's log of that run; writes a small view of the still.

    still_check.py <still.png> <game log> <expected width> <expected height> [<view.jpg>]

Fails (exit 1) when the still is missing, has another size, is black or nearly one colour, or when the log names a
missing asset, a fatal error or an unreadable scene. Prints one line per finding and the frame times the game logged.
"""
import re
import sys

from PIL import Image, ImageStat

still, log, want_w, want_h = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
view = sys.argv[5] if len(sys.argv) > 5 else None
bad = []

text = open(log, errors="replace").read() if log else ""
for pattern, what in ((r"CYBERLANE asset missing[^\n]*", "missing asset"),
                      (r"CYBERLANE scene unreadable[^\n]*", "scene unreadable"),
                      (r"CYBERLANE replay unreadable[^\n]*", "replay unreadable"),
                      (r"Fatal error[^\n]*|LogWindows: Error: [^\n]*|Assertion failed[^\n]*", "fatal")):
    hits = re.findall(pattern, text)
    if hits:
        bad.append("%s: %d, first: %s" % (what, len(hits), hits[0][:200]))
frames = re.findall(r"CYBERLANE frame time ms: [^\n]*", text)
if frames:
    print(frames[-1])
rhi = re.findall(r"LogVulkanRHI: Display: Vulkan RHI ShaderPlatform[^\n]*|LogInit: Using SDL video driver[^\n]*|LogRHI: Display: RHI Adapter Info:[^\n]*", text)
for line in rhi[:3]:
    print(line.strip())

try:
    image = Image.open(still).convert("RGB")
except OSError as e:
    bad.append("no still: %s" % e)
    image = None
if image is not None:
    w, h = image.size
    if (w, h) != (want_w, want_h):
        bad.append("still is %dx%d, expected %dx%d" % (w, h, want_w, want_h))
    small = image.resize((max(1, w // 8), max(1, h // 8)))
    stat = ImageStat.Stat(small.convert("L"))
    mean, spread = stat.mean[0], stat.stddev[0]
    dark = sum(small.convert("L").histogram()[:8]) / float(small.width * small.height)
    print("still %dx%d: mean brightness %.1f of 255, spread %.1f, %.0f %% nearly black" % (w, h, mean, spread, 100 * dark))
    if mean < 3 or spread < 4 or dark > 0.97:
        bad.append("the still is black or one colour")
    if view:
        image.resize((w * 960 // w, h * 960 // w), Image.LANCZOS).save(view, quality=85)

for b in bad:
    print("FAIL " + b)
sys.exit(1 if bad else 0)

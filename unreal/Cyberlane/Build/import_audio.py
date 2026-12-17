"""Runs inside the Unreal editor (headless): imports the delivered sound as /Game/Audio/... and writes the catalogue
the audio module reads (docs/unreal/modules/Audio.md, section 2).

    UnrealEditor-Cmd Cyberlane.uproject -ExecutePythonScript="import_audio.py <dir> [--force] [--only=<set id>]"

<dir> is a copy of art/audio/ (the whole directory may be given: this script takes only what ships). Shipped are
sfx/<group>/<id>.ogg, music/<id>.ogg, voices/<figure>/<line>.mp3 and announcer/<voice>/<file>.mp3; never a file
directly in sfx/, voices/ or announcer/, never anything below previous/, raw/, round1/, designs/, dialogues/, and
never a *_sample.mp3 or *_dry.mp3 (the browser's rule, packages/client/src/assets.ts).

Every file is decoded by ffmpeg to 16-bit WAV at 48 kHz beside <dir> (<dir>.wav/, kept between runs) and imported
from there; the engine then compresses all of them alike, at its highest quality. An asset is /Game/Audio/<path below art/audio without extension>.
A sound's id is the file's name for sfx/ and music/, the path below art/audio/ for voices/ and announcer/.

Output: Content/Audio/catalogue.json {"sounds": [{"id", "path", "seconds", "peak", "leadSilence"}]} sorted by id,
one line "CYBERLANE_AUDIO {json}" with the counts, and CYBERLANE_AUDIO_DONE or CYBERLANE_AUDIO_FAILED.
leadSilence is the browser's measure (A/engine.ts speechOnsetSec): the first sample of the first channel, taken every
2 ms within the first 0.35 s, at or above 4.5 % of the largest sample taken that way; 0 if that is below 0.0001.
"""
import array
import glob
import json
import os
import subprocess
import sys
import wave

import unreal

args = sys.argv[1:]
src = os.path.abspath(args[0])
force = "--force" in args
only = [a.split("=", 1)[1] for a in args if a.startswith("--only=")]
wav_root = src.rstrip("/") + ".wav"

# What the logic's catalogue holds (audio/sheet.md 9.1): the import fails when a group has another count.
EXPECTED = {"sfx": 163, "music": 6, "voices": 37, "announcer": 342}
SFX_GROUPS = ("lane", "combat", "structures", "jungle", "programs", "ui", "ambience")
# The delivered files are 44.1 kHz and the engine mixes at 48 kHz. Converted here once, with a good resampler: the
# engine's own conversion while playing took 2 dB at 12 kHz and 6 dB at 16 kHz from every sound (measured).
ENGINE_RATE = 48000
# The engine's codec at its highest quality: at its default the music lost 5 to 10 dB above 11 kHz.
COMPRESSION_QUALITY = 100
ONSET_STEP_SECONDS = 0.002
ONSET_WINDOW_SECONDS = 0.35
ONSET_SHARE = 0.045
SILENT_PEAK = 1e-4

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary


def shipped():
    """(set id, file) of every delivered file that ships, sorted."""
    found = []
    for group in SFX_GROUPS:
        found += [("sfx/" + group, f) for f in glob.glob(os.path.join(src, "sfx", group, "*.ogg"))]
    found += [("music", f) for f in glob.glob(os.path.join(src, "music", "*.ogg"))]
    for kind in ("voices", "announcer"):
        for f in glob.glob(os.path.join(src, kind, "*", "*.mp3")):
            name = os.path.basename(f)
            subject = os.path.basename(os.path.dirname(f))
            if name.endswith("_sample.mp3") or name.endswith("_dry.mp3") or subject in ("round1", "designs", "dialogues"):
                continue
            found.append((kind + "/" + subject, f))
    return sorted(found)


def decode(set_id, source):
    """The file as 16-bit WAV at the engine's rate with its own channel count; decoded again only when the source is newer."""
    target = os.path.join(wav_root, set_id, os.path.splitext(os.path.basename(source))[0] + ".wav")
    if force or not os.path.exists(target) or os.path.getmtime(target) < os.path.getmtime(source):
        os.makedirs(os.path.dirname(target), exist_ok=True)
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", source, "-af", "aresample=resampler=soxr:precision=28", "-ar", str(ENGINE_RATE),
                        "-c:a", "pcm_s16le", target], check=True)
    return target


def measure(wav_file):
    """seconds, peak (largest absolute sample of any channel, 0..1) and the leading silence of the first channel."""
    with wave.open(wav_file, "rb") as w:
        channels, rate, frames = w.getnchannels(), w.getframerate(), w.getnframes()
        samples = array.array("h")
        samples.frombytes(w.readframes(frames))
    if sys.byteorder == "big":
        samples.byteswap()
    if not frames:
        return 0.0, 0.0, 0.0
    peak = max(max(samples), -min(samples)) / 32768.0
    first = samples[::channels]
    step = max(1, int(rate * ONSET_STEP_SECONDS))
    taken = first[::step]
    onset_peak = max(max(taken), -min(taken)) / 32768.0
    lead = 0.0
    if onset_peak >= SILENT_PEAK:
        threshold = onset_peak * ONSET_SHARE * 32768.0
        for index in range(0, min(len(first), int(rate * ONSET_WINDOW_SECONDS)), step):
            if abs(first[index]) >= threshold:
                lead = index / rate
                break
    return frames / rate, min(peak, 1.0), lead


def sound_id(set_id, name):
    return name if set_id.startswith("sfx/") or set_id == "music" else set_id + "/" + name


def main():
    files = [(s, f) for s, f in shipped() if not only or s in only]
    counts = {}
    for set_id, _ in files:
        counts[set_id.split("/")[0]] = counts.get(set_id.split("/")[0], 0) + 1
    if not only and counts != EXPECTED:
        unreal.log_error("CYBERLANE_AUDIO_FAILED the delivered files %s are not the catalogue's %s" % (json.dumps(counts), json.dumps(EXPECTED)))
        return False

    tasks, rows, seen = [], [], {}
    for set_id, source in files:
        name = os.path.splitext(os.path.basename(source))[0]
        key = sound_id(set_id, name)
        if key in seen:
            unreal.log_error("CYBERLANE_AUDIO_FAILED the id %s names two files: %s and %s" % (key, seen[key], source))
            return False
        seen[key] = source
        wav_file = decode(set_id, source)
        seconds, peak, lead = measure(wav_file)
        path = "/Game/Audio/%s/%s" % (set_id, name)
        rows.append({"id": key, "path": path, "seconds": round(seconds, 4), "peak": round(peak, 4), "leadSilence": round(lead, 4)})
        if force or not eal.does_asset_exist(path):
            task = unreal.AssetImportTask()
            task.filename = wav_file
            task.destination_path = "/Game/Audio/" + set_id
            task.destination_name = name
            task.automated = True
            task.replace_existing = True
            task.save = False
            tasks.append(task)
    if tasks:
        tools.import_asset_tasks(tasks)

    missing = []
    for row in rows:
        asset = unreal.load_asset(row["path"])
        if not isinstance(asset, unreal.SoundWave):
            missing.append(row["id"])
            continue
        # A stem or a theme streams from its first chunk; every other sound is whole in memory once it is loaded, so
        # that it starts in the frame it is asked for.
        behaviour = unreal.SoundWaveLoadingBehavior.PRIME_ON_LOAD if row["path"].startswith("/Game/Audio/music/") else unreal.SoundWaveLoadingBehavior.FORCE_INLINE
        if asset.get_editor_property("loading_behavior") != behaviour:
            asset.set_editor_property("loading_behavior", behaviour)
        if asset.get_editor_property("compression_quality") != COMPRESSION_QUALITY:
            asset.set_editor_property("compression_quality", COMPRESSION_QUALITY)
    if missing:
        unreal.log_error("CYBERLANE_AUDIO_FAILED not imported: %s" % ", ".join(missing[:20]))
        return False
    eal.save_directory("/Game/Audio", only_if_is_dirty=True, recursive=True)

    if not only:
        out = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()), "Audio", "catalogue.json")
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, "w") as f:
            json.dump({"sounds": sorted(rows, key=lambda r: r["id"])}, f, indent=0)
            f.write("\n")
    unreal.log("CYBERLANE_AUDIO %s" % json.dumps({"sounds": len(rows), "imported": len(tasks), "groups": counts}))
    return True


if main():
    unreal.log("CYBERLANE_AUDIO_DONE")

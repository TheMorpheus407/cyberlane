# Measurements of the graphics presets (Settings.md section 5)

Measured on 2026-11-25: the played
District match at 62 s, the match camera on the seat's own Operative, each preset by `-CyberlanePreset=`, the
card's time per frame over 240 frames from the engine's CSV profiler. The editor binary run as the
game, Vulkan, RTX 5090 (32 GB), driver as installed on the build machine; the least of two or three tries, each
while other load on the card was at most a few percent.

| Preset | 3840 x 2560 | 3440 x 1440 | Card memory at 3840 x 2560 | Largest passes at 3840 x 2560 |
|---|---|---|---|---|
| Ultra | 22.9 ms | 13.0 ms | 9.2 GB | Lumen reflections 6.3, lights 5.2, TSR 2.2, shadow depths 1.6 ms |
| High | 18.2 ms | 10.9 ms | 7.6 GB | lights 4.4, Lumen reflections 3.5, TSR 2.2, volumetric fog 1.3 ms |
| Medium | 8.6 ms | 5.3 ms | 5.5 GB | Nanite base pass 1.5, lights 1.2, volumetric fog 1.1 ms |
| Low | 4.9 ms | 3.7 ms | 3.1 GB | lights 0.8, Nanite base pass 0.7, SSAO 0.5, volumetric fog 0.5 ms |

The hardware's choice on this card: Ultra (the engine's graphics index 83,220, 109,923, 77,792 and 84,761 in four first starts, the
processor's 316 to 329, ray tracing supported). The benchmark takes 2.1 s, once.

Not measured: a weaker machine (Settings.md section 6). The thresholds from the engine's index to a preset are
the engine's own mapping of its global illumination group until one is on the bench.

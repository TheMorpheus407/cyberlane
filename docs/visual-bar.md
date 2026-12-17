# The visual bar for Cyberlane

The bar is the finish of the best anime-styled action games of the last years. Those games are named for their
**level of craft**; nothing of theirs is copied: no characters, no designs, no assets, no names, no interface. Cyberlane
keeps its own world, figures and brands (`docs/characters/`, `docs/world/brands.md`).

The older target frames are a floor, not the goal.

## What that level consists of, translated to this game

**Figures.** Clean, deliberate anime rendering: shading from ramp textures per material (skin, cloth, metal, hair) with
controlled shadow colours instead of plain darkening; a face that is always lit flatteringly (a face-shadow threshold
map, so the shadow line on the face moves cleanly with the light, no dirty normals on cheeks and nose); hair with a
specular band; eyes with highlights that stay readable; a screen-space rim light that separates the figure from any
background; an outline whose width and colour are controlled per part (thin on the face, tinted, none inside hair);
material-true specular on metal and glossy parts; emissive accents that pulse with actions; soft contact shadow. Detailed,
readable costume textures. Motion with anticipation, weight, follow-through, secondary motion of hair, cloth and tails.
A figure seen close must hold up beside its illustration.

**Abilities.** Every ability is a small show: layered effects (core shape, glow, sparks, trails, ground decal, light
cast onto the ground and onto figures), a clear anticipation, a flash on impact, hit-stop and a camera response,
lingering embers; ultimates announce themselves (a cut-in or a camera move). Effects are designed per figure, in its
colours and shapes, and stay readable for play.

**World.** A place with depth and life, not a board: layered depth below and beyond the playfield with parallax, lit
architecture with interiors, animated signs and holograms, traffic or drones in the distance, steam, rain with ripples
and wet reflections that come from the real light sources, volumetric light and fog, dust in light cones, dynamic lights
from abilities on the ground, grounded shadows. A deliberate colour script per map; deep blacks, clean highlights.

**Image.** Tone mapping and colour grading with intent, bloom that is tight, anti-aliasing that keeps lines clean,
optional depth of field in presentation shots, no banding, no shimmer.

**Presentation.** The game shows its figures large where it can: a 3D stage in the shop and in figure selection, an
entrance at match start, a moment for the most valuable player at the end, cut-ins. The interface moves with the same
care as the rest.

## Conditions
- Playability is a condition, not the goal: figures, health bars, team colours, telegraphs and hits read at least as
  clearly as before; 60 FPS at 1600×900 with ten figures on the high tier; lower tiers may drop features and stay
  clean.
- The asset rule holds: models, textures and illustrations come from Higgsfield generation and may then be edited;
  shaders, lighting, effects built from code and vector graphics are code. Highest quality settings.

## Figures are real-time 3D
Generated video of figures warps, so there is no image-to-video generation for figures. Order of choice for any moment
that shows a figure: real-time 3D; where that cannot carry it, the 3D model rendered offline into a clip; never
generated video. The distance between a 3D figure and its illustration is closed on the model, its textures, its rig
and its shader.

## How 3D figures are made
The model comes from Meshy 7 Ultra and is then refined in Blender (small fixes, skeleton, rig and animation).

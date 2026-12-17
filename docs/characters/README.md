# Characters

Every Operative plays identically. What differs is who they are. A character is finished when nothing on the
sheet could belong to anyone else: silhouette, colours, emblem, props, sponsors, voice.

## World frame

The Lane is the most watched sport of the corporate age: two teams, one district sealed off for the night, live
on every screen. To keep the betting honest, the League prescribes the **regulation frame**, a certified body
baseline that makes every Operative exactly as strong as the next at the opening horn. Everything beyond that is
bought during the match with Credits from the prize purse and loaded at the base terminal: Programs and Augments.
Winning is a matter of what you build and how you run it.

Operatives live off sponsors. Sponsor marks are invented brands and appear as decals, patches and props.

## Design rules

- One shape language, one material idea and two own colours per character, plus black or white.
- Magenta rose and lime yellow are team colours and never part of a character's own palette.
- One LED element per character carries the team colour and is large enough to read from the game camera.
  The ground ring and the health bar carry the rest.
- One emblem per character, simple enough to stamp on a weapon, a jacket and a sticker.
- One signature prop that explains the person without words.
- Planned for 3D from the start: solid shapes, no transparency, no loose strands, nothing floating free of the
  body, no long coat over the legs.
- No text on the character. Sponsor marks are pictograms.

## Cast

| Handle | One line | File |
|---|---|---|
| LUX | Former face of a cosmetics empire, replaced by her own scan, now streams every match | `lux.md` |
| HUSH | Looks like an executioner, used to sit with the dying, apologises before he hits | `hush.md` |
| MAGPIE | Scrapyard mechanic built from stolen parts, laughs at everything | `magpie.md` |
| HALO | Pop idol on a contract he cannot leave, fights for ratings, writes scripts in secret | `halo.md` |
| AFK | The scripter. His rig plays, he eats noodles | `afk.md` |
| OMA | Retired engineer who designed the Gate and now takes her own towers apart | `oma.md` |
| SUDO | The league's night-shift helpdesk admin, cat-ear headset and a cybernetic tail, knows every bug | `sudo.md` |
| OPAL | The synthetic model built from Lux's scans, sent to replace her | `opal.md` |
| VOLTY | The mascot of Higgsfield, the generator that rendered the cast, with a very tired employee inside | `volty.md` |
| MVP | An antique theatre ballerina automaton rebuilt by a garage startup, its only product | `mvp.md` |

## Rivalries and bonds

Lore only, no effect on play: special lines when two of them meet, on the same team or on opposite sides.

| Pair | What is between them |
|---|---|
| LUX and OPAL | The original and the copy. |
| LUX and HALO | Rivals for camera time in public, the only two who understand each other in private. |
| OMA and MVP | The engineer cannot stop fixing the startup's welds. |
| OMA and HOLDFAST structures | She built them. She has lines for every Node she destroys. |
| MAGPIE and MVP | She would very much like some of those gears. |
| AFK and VOLTY | The one who is paid to do nothing and the one who is paid to never stop. |
| AFK and HALO | Halo wants to learn scripting. AFK has not noticed he is being asked. |
| AFK and SUDO | He writes the scripts, she has the admin rights. They bicker like an old couple. |
| LUX and SUDO | Sue has reset Lux's streaming password three times and will not let her forget it. |
| MVP and SUDO | MVP has more open tickets than everyone else together. |

## Character images and the title image

Painted images of the cast for the menus, in `art/characters/`. The 3D models stay what the match shows.

| File | Use |
|---|---|
| `splash/<id>.png` (ids as in `art/models/operatives/`) | one splash image per character, 1536 x 2048 (3:4): figure-select cards (about 300 x 400), the large view (up to 900 high), and the HUD portrait as a crop of the face |
| `splash/faces.json` | face box of every splash in pixels (square, for the HUD crop) |
| `keyart.png` | 3440 x 1440 header of the start menu; the left half is a calm area for title and button |
| `splash/contact_sheet.jpg` | all eleven at a glance |
| `splash_choice.json` | how they were chosen: the attempts, the chosen one and the crop per file |

Identity reference of each splash is the character's costume sheet, the style reference an early splash of LUX.
The images carry no team colour: whatever lights up in team colour in the
game (LUX's ring light, HUSH's lens bar, OMA's lenses, VOLTY's eyes and so on) is drawn in pale white.

**VOLTY.** His splash, his place in the key image and his stage painting (`art/ui/gen/stages/volty.webp`) show
Higgsfield's mascot (black, white, acid lime). The recipe keeps lime out of every splash because lime is a team colour;
for him the rule is narrowed, not dropped: lime is his costume's dye (crest, bands, lanyard, patch, boots, can), flat and
unlit, and nothing else in the picture is lime; his team light, the eyes, is pale white like the other nine's. The
mark on his chest is Higgsfield's published file laid onto a patch the generator left empty (`mark` in
`splash_choice.json`); it is never generated. In the key image only his area was repainted (an edit of the chosen key
image, `patch`); every other pixel is the earlier picture.

## Kept for later

LEDGER (the bank's debt collector), and the test designs NINE and MAW. MAW waits until non-humanoid bodies can be
animated well.

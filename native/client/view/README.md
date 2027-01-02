# native/client/view: the seam between the game's logic and what shows it

One immutable view of the game per drawn frame out, a stream of beats out, intents in. Plain C++20 headers,
standard library only, no engine types. The Unreal modules include this directory and nothing else of `native/`.
These files are the foundation of every Unreal module: a change here reaches all of them.

| Header | What it holds |
|---|---|
| `types.h` | ids, seconds and ticks, team and relation, `Vec2`, `Meter`, the conventions of this directory |
| `entities.h` | `Entity` (with its `Action`, statuses, `Bar`, `Ring`), `Structure`, `Zone`, `Objective` |
| `self.h` | the own Operative: resources, stats, order and route, the action bar's `ProgramSlot`s, the `AimIndicator` |
| `events.h` | `Event` with its `Beat` (attack wind-up, release, damage, cast, death, Uplink, objective, ...) |
| `hud.h` | the HUD's models: own panel, team strips, scoreboard, kill feed, banner, toast, minimap, recap, combat numbers, guides, threat badges, subtitles, script overlay |
| `shop.h` | the shop's sheet as three panels of rows (`ShopRow` by `RowKind`), the hero, checkout state, build orders and their editor |
| `editor.h` | the advanced Program editor: the list, the draft as cards with their settings and slots |
| `screens.h` | home, room, figure choice, loading, settings, which screen is up |
| `audio.h` | sounds to start, loops, announcer and voice lines, music state, bus gains |
| `world.h` | `World`: the laid-out map (placed models, lamps, markings, brush, vents, the walkable grid and its outlines), computed once per map by `native/client/world` |
| `frame.h` | `Frame`: all of the above for one frame, plus map, players, `ProgramLook`s, fog |
| `intents.h` | `Intent`: everything the player can do |
| `words.h` | `Words`: the interface's texts in the player's language and which languages there are; one object for the client and the widgets |
| `client.h` | `Client`: `advance(seconds)` returns the frame, `send(intent)` takes an intent |

## The rules of the seam
1. **The view is drawn as it is.** Positions are already interpolated or predicted, times are on one display clock
   (`Frame::now`), colours are decided by `Relation`, texts are worded. A drawing side that computes a game fact
   (a cooldown, a price, who is visible, whether a cast is valid) is wrong; the fact belongs in the view.
2. **State is in the frame, moments are beats.** What lasts (a wind-up in progress, a zone, a channel) is readable
   from the frame alone at any time, so that a drawing side that starts late shows the right picture. What happens
   at a moment (a hit, a death, a purchase) is a beat, delivered once.
3. **Prediction is invisible.** What the client predicts for the own Operative is in the same lists as everything
   else, flagged `predicted`; a prediction that the server refuses ends with a `PredictionRetracted` beat.
4. **Lifetime.** Everything a frame hands out lives until the next `Client::advance()`.
5. **Clip markers are not here.** The moment a fist lands in a clip is known to the Figures module, which lines its
   clip up with `Action::releaseAt`; the logic only says when the rules release the attack.

## What the browser client's files become
The seam is cut where the browser client's pure logic ends and its drawing begins. On the logic side
(`native/client`, written from these references): `timeline.ts`, `predict.ts`, `attackPredict.ts`, `castPredict.ts`,
`castAim.ts`, `castQueue.ts`, `actionGate.ts`, `orderGate.ts`, `concealModel.ts`, `uplinkState.ts`, `drawnSpeed.ts`,
`contactViews.ts`, `fog.ts`, `objectives.ts`, `combatNumbersModel.ts`, `hitFeedbackModel.ts`, every `hud/*Model.ts`,
`shop/*`, `presets/*`, `programs/model.ts`, `menu/*Model.ts`, `settings.ts`, `keybindings.ts`, the decision side of
`audio/` (`soundMap.ts`, `mixModel.ts`, `announcerModel.ts`, `voiceDirector.ts`, `cuesModel.ts`). On the drawing side
(the Unreal modules): everything that touched three.js or the DOM.

## Open
- The scripts library of the menu has no model here yet; it is designed with the script host's port.
- Audio reports nothing back yet (a line's real start and end, a dropped voice): `docs/unreal/modules/Audio.md`, section 4.
- `Frame` is one struct of spans; if a profile shows the copy of the HUD's texts per frame to matter, the HUD
  models get revision counters like `Fog::revision`.
- Every header compiles on its own with `-std=c++20 -Wall -Wextra -Wpedantic -Werror` (g++) and
  inside the Unreal modules (clang 20, Unreal 5.8.3). No implementation of `Client` exists yet.

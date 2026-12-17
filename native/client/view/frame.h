// One immutable view of the game for one drawn frame. Everything a drawing side needs is reachable from here and
// nothing else is: the world's state as drawn, the beats that became due, the interface's models, the sound.
#pragma once

#include "client/view/audio.h"
#include "client/view/editor.h"
#include "client/view/entities.h"
#include "client/view/events.h"
#include "client/view/hud.h"
#include "client/view/screens.h"
#include "client/view/self.h"
#include "client/view/shop.h"
#include "client/view/types.h"
#include "client/view/world.h"

namespace cl::view {

/** What a Program looks like, for effects and aim (programs/model.ts ProgramInfo; sudoFx/castShape.ts CastShape). */
struct ProgramLook {
  Text id;
  Seat owner = kNoSeat;
  Text name;
  Text icon;
  AimShape shape = AimShape::None;
  float range = 0.f;
  float length = 0.f;
  float width = 0.f;
  float angle = 0.f;  // radians, full angle
  float radius = 0.f;
  DamageType look = DamageType::Kinetic;
  bool harmless = false;  // no damage type to show (pattern "none")
  bool ultimate = false;
  bool blink = false;
  bool hasShield = false;
  bool hasHeal = false;
  int stages = 1;
  Seconds castSeconds = 0;
};

/** One seat of the match: who plays what (the roster of MatchStart plus the public PlayerInfo). */
struct Player {
  Seat seat = kNoSeat;
  Team team = Team::A;
  Relation relation = Relation::Neutral;
  Text name;
  Text figure;
  bool bot = false;
  EntityId entity = kNoEntity;
};

/** The map as far as a drawing side needs to know it by name; its geometry is content (content/maps/<id>.json). */
struct MapInfo {
  Text id;
  Text mode;
  float width = 0.f;
  float height = 0.f;
  /** The viewer's team plays from the east: the layout mirrors nothing, only the HUD's sides follow. */
  bool viewerIsB = false;
};

/**
 * What the viewer's team sees (fog.ts FogField): one value per 1 m cell, 0 = unseen, 1 = seen, eased over time so
 * that it can be drawn as it is. Row-major from the north-west corner.
 */
struct Fog {
  int cols = 0;
  int rows = 0;
  float cell = 1.f;
  List<float> value;
  /** Counts up whenever `value` changed, so that a texture is uploaded only then. */
  std::uint32_t revision = 0;
};

struct Frame {
  Screen screen = Screen::Boot;

  // ---- Clocks.
  /** Display clock: the time everything in this frame is drawn at (match seconds; 0 outside a match). */
  Seconds now = 0;
  /** Real seconds since the previous frame. */
  double delta = 0;
  /** The rules' tick the display clock stands in, and the estimate of the server's tick now. */
  Tick tick = 0;
  Tick serverTick = 0;
  /** Milliseconds of round trip to the server, smoothed. */
  float ping = 0.f;
  bool connected = false;

  // ---- The match (valid while screen is Loading, Match or Result).
  MapInfo map;
  /** The laid-out map (world.h); null until a map is known. The same object until World::revision changes. */
  const World* world = nullptr;
  List<Player> players;
  List<ProgramLook> programs;  // every Program of every public build, for effects and aim
  Self self;
  /**
   * Everything that is not a structure or a zone, the own Operative included, sorted by id. What the client
   * predicted for the own Operative (its body's position, its shots in flight, the zones of its casts) is in these
   * lists like everything else, with ids from the client's own range (>= 1,000,000,000) until the server's replace them.
   */
  List<Entity> entities;
  List<Structure> structures;
  List<Zone> zones;
  List<Objective> objectives;
  List<Camp> camps;
  Fog fog;

  /** The beats that became due since the previous frame, in time order. */
  List<Event> events;

  // ---- The interface and the sound.
  Hud hud;
  Shop shop;
  Editor editor;
  BuildOrders orders;
  OrderEditor orderEditor;
  Result result;
  Account account;
  Queue queue;
  ScriptsTile scripts;
  Home home;
  Lan lan;
  Room room;
  Loading loading;
  Settings settings;
  Audio audio;

  /** The entity with this id, or nullptr (binary search over `entities`). */
  const Entity* find(EntityId id) const {
    std::size_t lo = 0, hi = entities.size();
    while (lo < hi) {
      const std::size_t mid = (lo + hi) / 2;
      if (entities[mid].id < id)
        lo = mid + 1;
      else
        hi = mid;
    }
    return lo < entities.size() && entities[lo].id == id ? &entities[lo] : nullptr;
  }
};

}  // namespace cl::view

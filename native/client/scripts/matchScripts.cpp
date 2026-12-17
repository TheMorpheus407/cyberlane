// The script side of one match in the native client (matchScripts.h): packages/client/src/scripts/session.ts with
// the host answering at once.
#include "client/scripts/matchScripts.h"

#include <random>

#include "client/game/hud/scriptChipModel.h"

namespace cl::client {

namespace {

/** "#rrggbb" as a number; white for anything else. */
double rgbOf(const std::string& color) {
  if (base::length(color) != 7 || base::charAt(color, 0) != "#") return 0xffffff;
  const double value = base::parseInt(base::slice(color, 1), 16);
  return base::isNaN(value) ? 0xffffff : value;
}

base::Json point(double x, double y) {
  return base::JsonObject{{"x", x}, {"y", y}};
}

/** A ground shape of the overlay in the seam's ScriptShape: a range and a target are circles, a line runs from its start. */
base::Json shapeJson(base::Ref<OverlayFrameGround> g) {
  if (const auto range = g->shape.tryAs<GroundShapeRange>())
    return base::JsonObject{
        {"shape", "Circle"}, {"from", point(range->x, range->y)}, {"to", point(range->x, range->y)}, {"radius", range->radius}, {"width", 0},
        {"rgb", g->color}};
  if (const auto target = g->shape.tryAs<GroundShapeTarget>())
    return base::JsonObject{
        {"shape", "Target"}, {"from", point(target->x, target->y)}, {"to", point(target->x, target->y)}, {"radius", target->radius}, {"width", 0},
        {"rgb", g->color}};
  const auto line = g->shape.as<GroundShapeLine>();
  return base::JsonObject{{"shape", "Line"},
                          {"from", point(line->x, line->y)},
                          {"to", point(line->x + line->dx * line->length, line->y + line->dy * line->length)},
                          {"radius", 0},
                          {"width", line->width},
                          {"rgb", g->color}};
}

std::string anchorOf(base::Null<script::ScreenAnchor> screen) {
  if (!screen.has()) return "Map";
  switch (*screen) {
    case script::ScreenAnchor::top:
      return "Top";
    case script::ScreenAnchor::center:
      return "Centre";
    case script::ScreenAnchor::bottom:
      return "Bottom";
  }
  return "Map";
}

}  // namespace

protocol::AutomationLevelName matchLevel(base::Ref<protocol::MatchStart> match) {
  return match->automation;
}

MatchScripts::MatchScripts(base::Ref<protocol::MatchStart> match, protocol::AutomationLevelName roomLevel,
                           base::Null<base::Ref<LockedSelection>> selection, base::Null<std::string> problem, base::Null<base::Ref<ScriptKeys>> keys,
                           base::Ref<ScriptGameHooks> hooks, std::string pauseKey)
    : roomLevel(roomLevel), selection(selection), problem(problem), keys(keys), match(match), hooks(hooks), pauseKey(pauseKey) {
  if (!selection) return;
  const auto sel = *selection;
  const auto m = match;
  const auto init = base::make<script::ScriptInit>({.seat = m->seat,
                                                    .team = m->team,
                                                    .slot = base::mod(m->seat, m->mode->teamSize),
                                                    .teamSize = m->mode->teamSize,
                                                    .tickRate = m->tickRate,
                                                    .windowTicks = m->windowTicks,
                                                    .map = m->map,
                                                    .balance = m->balance,
                                                    .mode = m->mode,
                                                    .pricing = m->pricing});
  // The match seed is the server's secret; the script's random numbers start somewhere else every match.
  std::random_device entropy;
  const double seed = static_cast<double>(entropy() & 0x7fffffffU);

  // The sink and the drawing reach this object through a plain pointer: the runtime is this object's and ends with it.
  class Sink : public ScriptSink {
   public:
    explicit Sink(MatchScripts* owner) : owner(owner) {}
    base::Null<double> submit(sim::Command command) override {
      const auto n = owner->hooks->submit(command);
      if (n.has() && owner->handOrder) (*owner->handOrder)->script(command, owner->latest ? (*owner->latest)->tick : 0);
      return n;
    }

   private:
    MatchScripts* owner;
  };
  MatchScripts* self = this;
  const auto options =
      base::make<RuntimeOptions>({.package = sel->package,
                                  .params = sel->params.isUndefined() ? base::Opt<base::Json>(base::none) : base::Opt<base::Json>(sel->params),
                                  .hash = sel->hash,
                                  .level = sel->level,
                                  .roomLevel = roomLevel,
                                  .init = init,
                                  .seed = seed,
                                  .sink = base::create<Sink>(self)});
  options->onDraw = base::Fn<void(base::Array<script::DrawOp>)>([self](base::Array<script::DrawOp> ops) { self->overlay.apply(ops); });
  const auto made = base::create<ScriptRuntime>(options);
  runtime = made;
  const auto state = made->start();
  if (state == RuntimeState::running || state == RuntimeState::paused)
    handOrder = base::create<HandOrder>(m->tickRate, sel->level == PackageLevel::noMovement);
}

void MatchScripts::afterView(base::Ref<sim::PlayerView> view) {
  const auto rt = runtime;
  if (!rt || (*rt)->state() != RuntimeState::running || view->winner != base::none) overlay.clear();
  if (view->winner != base::none) {
    // The match is decided: the script has nothing left to do. Its package stays locked until the player leaves.
    if (!over) {
      over = true;
      if (rt) (*rt)->dispose();
    }
    return;
  }
  const auto again = handOrder ? (*handOrder)->onView(view) : base::Null<sim::Command>(base::none);
  if (again && rt && !(*rt)->isPaused() && (*rt)->state() == RuntimeState::running) hooks->resume(*again);
}

void MatchScripts::window(base::Ref<sim::PlayerView> view) {
  latest = view;
  if (disposed || over) return;
  if (runtime) (*runtime)->onView(view);
}

void MatchScripts::manual(sim::Command command) {
  if (handOrder) (*handOrder)->hand(command);
  if (!runtime) return;
  const auto asHand = base::make<script::HandCommand>({.type = base::str(CL_GET(command, type))});
  if (const auto cast = command.tryAs<sim::CommandCast>()) asHand->program = cast->program;
  (*runtime)->noteManual(asHand);
}

void MatchScripts::escaped() {
  if (handOrder) (*handOrder)->escaped();
}

void MatchScripts::onAck(double n, double w) {
  if (runtime) (*runtime)->onAck(n, w);
}

void MatchScripts::onRefused(double n) {
  if (runtime) (*runtime)->onRefused(n);
}

void MatchScripts::key(std::string action, bool down) {
  if (!runtime) return;
  // session.ts keyDown: what the script does next is what the player asked for.
  if (down && (*runtime)->state() == RuntimeState::running && handOrder) (*handOrder)->handOver();
  (*runtime)->key(action, down);
}

void MatchScripts::togglePause() {
  const auto rt = runtime;
  if (over || !rt || ((*rt)->state() != RuntimeState::running && (*rt)->state() != RuntimeState::paused)) return;
  hooks->toast((*rt)->togglePause() ? "Script paused" : "Script resumed");
}

void MatchScripts::setSwitch(script::SwitchDomain domain, bool on) {
  if (runtime) (*runtime)->setSwitch(domain, on);
}

base::Json MatchScripts::hud(double tick, base::Fn<base::Null<base::Ref<OverlayBody>>(double handle)> body) {
  const auto rt = runtime;
  const auto model = scriptChipModel(rt ? base::Null<base::Ref<RuntimeView>>((*rt)->view()) : base::none, over, haltReported, pauseKey);
  if (model->message.has() && !haltReported) {
    haltReported = true;
    hooks->halted(*model->message);
  }
  const base::JsonObject out{};
  if (!model->panel) {
    out.set("overlay",
            base::JsonObject{{"running", false}, {"paused", false}, {"chip", ""}, {"ground", base::JsonArray{}}, {"texts", base::JsonArray{}}});
    out.set("panel", base::JsonObject{});
    return out;
  }
  const auto p = *model->panel;
  const bool running = p->state == RuntimeState::running;
  const auto drawn = running ? overlay.frame(tick, body) : base::make<OverlayFrame>({.ground = {}, .texts = {}});
  const base::JsonArray ground{};
  for (const auto& g : drawn->ground) ground.push(shapeJson(g));
  const base::JsonArray texts{};
  for (const auto& t : drawn->texts)
    texts.push(base::JsonObject{{"anchor", anchorOf(t->screen)}, {"pos", point(t->x, t->y)}, {"text", t->text}, {"rgb", rgbOf(t->color)}});
  out.set("overlay", base::JsonObject{{"running", running},
                                      {"paused", p->state == RuntimeState::paused},
                                      {"chip", base::cat(p->name, " · ", base::str(p->state))},
                                      {"ground", ground},
                                      {"texts", texts}});
  const base::JsonObject panel{{"name", p->name},
                               {"state", base::str(p->state)},
                               {"mood", p->state == RuntimeState::running  ? "Running"
                                        : p->state == RuntimeState::paused ? "Paused"
                                                                           : "Halted"},
                               {"info", base::cat(p->access, " · ", base::slice(p->hash, 0, 12))},
                               {"error", p->error},
                               {"hash", p->hash},
                               {"pauseLabel", p->pause.orElse("")},
                               {"lastWindow", p->load},
                               {"instructions", p->budget},
                               {"timing", p->timing},
                               {"priority", p->hand},
                               {"log", base::toJson(p->log)}};
  bool canSwitch = false;
  for (const auto& s : p->switches) {
    panel.set(base::str(s->domain), s->checked);
    canSwitch = canSwitch || !s->disabled;
  }
  panel.set("canSwitch", canSwitch);
  out.set("panel", panel);
  return out;
}

void MatchScripts::dispose() {
  if (disposed) return;
  disposed = true;
  if (runtime) (*runtime)->dispose();
  overlay.clear();
}

}  // namespace cl::client

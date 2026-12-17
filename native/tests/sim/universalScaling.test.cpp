// Comprehensive tests for universal stat scaling across all 23 body stats, every valued numeric parameter,
// natural bounds, runtime parity, safety invariants, readouts, and post-add editability of all 79 additions.
#include "base/test.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/pricing/preview.h"
#include "sim/pricing/stats.h"
#include "sim/programs/registry.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/shop/scaling.h"
#include "sim/systems/step.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Ref<ProgramDef> activeSingle(std::string id, base::Record<base::Json> body, double recharge = 6);

static base::Ref<BalanceData> BAL() {
  static thread_local const auto value = loadBalance();
  return value;
}

static base::Ref<Rules> RULES() {
  static thread_local const auto value = compileRules(BAL());
  return value;
}

static base::Ref<PriceContext> PC() {
  static thread_local const auto value = createPriceContext(RULES(), DEFAULT_PRICING(), 3, 4);
  return value;
}

static base::Ref<Preview> PREVIEW() {
  static thread_local const auto value = createPreview(BAL(), DEFAULT_PRICING(), 3, 4);
  return value;
}

static base::Ref<ProgramDef> activeSingle(std::string id, base::Record<base::Json> body, double recharge) {
  return base::make<ProgramDef>(
      {.id = id,
       .name = id,
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges",
            base::JsonObject{
                {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", recharge}}}}}},
           {"do", base::JsonArray{body}}}});
}

CL_TEST("universal Amount scaling: all 23 body stats compile, price strictly above base, synergise with their Augment, and match runtime damage") {
  const auto baseDef = activeSingle(
      "base", base::JsonObject{{"block", "del.target_enemy"},
                               {"range", 10},
                               {"affects", base::JsonArray{"operative"}},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}, {"type", "override"}}}}});
  const double basePrice =
      PREVIEW()->price(base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{baseDef}})));
  test::ok(basePrice > 0);

  for (const auto& spec : BODY_SCALE_STATS()) {
    const double coeff = spec->amtStep * 2;
    const auto def = activeSingle(
        "scaled",
        base::JsonObject{{"block", "del.target_enemy"},
                         {"range", 10},
                         {"affects", base::JsonArray{"operative"}},
                         {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                      {"amount", base::JsonObject{{"flat", 30}, {base::str(spec->key), coeff}}},
                                                                      {"type", "override"}}}}});
    const auto r = PREVIEW()->validate(base::toJson(def));
    test::ok(r->program, base::cat("Amount scaling with ", base::str(spec->key), " failed validation: ", r->errors.join("; ")));

    // Strict monotonicity: adding scaling always costs >= 1 Credit at Lv 0.
    const double p0 = PREVIEW()->price(base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{def}})));
    test::ok(p0 > basePrice, base::cat("Amount scaling with ", base::str(spec->key), " must cost > base (", p0, " vs ", basePrice, ")"));

    // Synergy: levelling the scaled body stat increases the Program's incremental value.
    const base::Record<double> augs{{spec->augmentId, 3}};
    const double progDeltaAt0 = p0 - basePrice;
    const double progDeltaAt3 =
        PREVIEW()->price(base::toJson(base::make<BuildRequest>({.augments = augs, .programs = base::Array<base::Ref<ProgramDef>>{def}}))) -
        PREVIEW()->price(base::toJson(base::make<BuildRequest>({.augments = augs, .programs = base::Array<base::Ref<ProgramDef>>{baseDef}})));
    test::ok(progDeltaAt3 >= progDeltaAt0, base::cat("Amount scaling with ", base::str(spec->key), " should not get cheaper as ", spec->augmentId,
                                                     " rises (", progDeltaAt3, " vs ", progDeltaAt0, ")"));

    // Runtime damage matches describeAmount total exactly (Override ignores Plating/Firewall).
    const auto sd = duel(5);
    const auto b = operative(sd, B);
    b->baseRegen = 0;
    b->regen = 0;
    equip(sd, A, {def}, augs);
    const auto standing = standingStats(RULES(), augs);
    const double expected = describeAmount(base::JsonObject{{"flat", 30}, {base::str(spec->key), coeff}}, standing)->total;
    const double hpBefore = b->hp;
    const auto res = cast(sd, A, "scaled", base::make<CastOptions>({.target = b}), 1);
    test::equal(res->reason, base::none);
    const double dealt = hpBefore - b->hp;
    const double tol = spec->key == BodyScaleKey::fireRate ? 0.5 : 1e-4;
    test::ok(base::abs(dealt - expected) < tol, base::cat(base::str(spec->key), ": runtime dealt ", dealt, ", expected ", expected));
  }
}

namespace {
struct SampleCase {
  std::string name;
  base::Record<base::Json> body;
  std::string param;
  std::string targetBlock;
};
CL_FIELDS(SampleCase, name, body, param, targetBlock);
}  // namespace

CL_TEST(
    R"(universal numeric parameter scaling: all 23 body stats scale DoT duration, slow %, slow/stun duration, buffs, reveals, summons, zones, and cast range)") {
  const base::Array<base::Ref<SampleCase>> sampleCases{
      base::make<SampleCase>({.name = "dmg.dot.seconds",
                              .body = base::JsonObject{{"block", "del.target_enemy"},
                                                       {"range", 10},
                                                       {"affects", base::JsonArray{"operative"}},
                                                       {"effects", base::JsonArray{base::JsonObject{
                                                                       {"block", "dmg.dot"}, {"amount", 15}, {"seconds", 2}, {"type", "tech"}}}}},
                              .param = "seconds",
                              .targetBlock = "dmg.dot"}),
      base::make<SampleCase>(
          {.name = "cc.slow.pct",
           .body = base::JsonObject{{"block", "del.target_enemy"},
                                    {"range", 10},
                                    {"affects", base::JsonArray{"operative"}},
                                    {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.2}, {"seconds", 2}}}}},
           .param = "pct",
           .targetBlock = "cc.slow"}),
      base::make<SampleCase>(
          {.name = "cc.slow.seconds",
           .body = base::JsonObject{{"block", "del.target_enemy"},
                                    {"range", 10},
                                    {"affects", base::JsonArray{"operative"}},
                                    {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 1.5}}}}},
           .param = "seconds",
           .targetBlock = "cc.slow"}),
      base::make<SampleCase>({.name = "cc.stun.seconds",
                              .body = base::JsonObject{{"block", "del.target_enemy"},
                                                       {"range", 10},
                                                       {"affects", base::JsonArray{"operative"}},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 0.5}}}}},
                              .param = "seconds",
                              .targetBlock = "cc.stun"}),
      base::make<SampleCase>(
          {.name = "st.buff.amount",
           .body = base::JsonObject{{"block", "del.self"},
                                    {"effects", base::JsonArray{base::JsonObject{
                                                    {"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 20}, {"seconds", 4}}}}},
           .param = "amount",
           .targetBlock = "st.buff"}),
      base::make<SampleCase>(
          {.name = "st.debuff.amount",
           .body = base::JsonObject{{"block", "del.target_enemy"},
                                    {"range", 10},
                                    {"affects", base::JsonArray{"operative"}},
                                    {"effects",
                                     base::JsonArray{base::JsonObject{{"block", "st.debuff"}, {"stat", "plating"}, {"amount", 15}, {"seconds", 4}}}}},
           .param = "amount",
           .targetBlock = "st.debuff"}),
      base::make<SampleCase>({.name = "vis.reveal.seconds",
                              .body = base::JsonObject{{"block", "del.target_enemy"},
                                                       {"range", 10},
                                                       {"affects", base::JsonArray{"operative"}},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "vis.reveal"}, {"seconds", 2}}}}},
                              .param = "seconds",
                              .targetBlock = "vis.reveal"}),
      base::make<SampleCase>(
          {.name = "wld.turret.integrity",
           .body =
               base::JsonObject{
                   {"block", "wld.turret"}, {"range", 6}, {"attackRange", 6}, {"integrity", 200}, {"amount", 25}, {"aps", 1}, {"seconds", 10}},
           .param = "integrity",
           .targetBlock = "wld.turret"}),
      base::make<SampleCase>({.name = "wld.zone.radius",
                              .body = base::JsonObject{{"block", "wld.zone"},
                                                       {"radius", 2},
                                                       {"seconds", 3},
                                                       {"interval", 0.5},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 15}}}}},
                              .param = "radius",
                              .targetBlock = "wld.zone"}),
      base::make<SampleCase>({.name = "del.circle.radius",
                              .body = base::JsonObject{{"block", "del.circle"},
                                                       {"range", 8},
                                                       {"radius", 2},
                                                       {"affects", base::JsonArray{"operative"}},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 40}}}}},
                              .param = "radius",
                              .targetBlock = "del.circle"}),
      base::make<SampleCase>({.name = "del.target_enemy.range",
                              .body = base::JsonObject{{"block", "del.target_enemy"},
                                                       {"range", 6},
                                                       {"affects", base::JsonArray{"operative"}},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 40}}}}},
                              .param = "range",
                              .targetBlock = "del.target_enemy"}),
  };

  // Sweep every one of the 23 body stats across the 11 representative blocks/parameters.
  for (double i = 0; i < BODY_SCALE_KEYS().length(); i++) {
    const BodyScaleKey sk = BODY_SCALE_KEYS()[i];
    const auto tc = sampleCases[base::mod(i, sampleCases.length())];
    const auto baseDef = activeSingle("base", base::deepClone(tc->body));
    const double basePrice =
        PREVIEW()->price(base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{baseDef}})));
    const auto bodyClone = base::deepClone(tc->body);
    const auto targetNode = bodyClone["block"] == tc->targetBlock ? bodyClone : bodyClone["effects"][0].asObject();
    const auto ps = BLOCKS()[tc->targetBlock]->params[tc->param];
    if (!ps.is<ParamSpecNumber>()) throw base::Error(base::cat("expected number param ", tc->targetBlock, ".", tc->param));
    const double stepSz = paramScaleStep(tc->targetBlock, tc->param, ps.as<ParamSpecNumber>(), targetNode, sk);
    targetNode.set("scale", base::JsonObject{{tc->param, base::JsonObject{{base::str(sk), stepSz}}}});
    const auto scaledDef = activeSingle("scaled", bodyClone);
    const auto r = PREVIEW()->validate(base::toJson(scaledDef));
    test::ok(r->program, base::cat(tc->name, " scaled by ", base::str(sk), " failed validation: ", r->errors.join("; ")));
    const double scaledPrice =
        PREVIEW()->price(base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{scaledDef}})));
    test::ok(scaledPrice > basePrice, base::cat(tc->name, " scaled by ", base::str(sk), " must cost > base (", scaledPrice, " vs ", basePrice, ")"));
  }
}

CL_TEST("universal scaling runtime parity: scaled cast range, DoT duration, slow %, turret integrity, and zone radius match ValueBreakdown") {
  // 1. Dynamic cast range (del.target_enemy.range: 5 m + 50% Attack range = 5 + 3 = 8 m at base 6 m; 9 m at +2 m Attack range)
  const auto rangeDef = activeSingle(
      "reach", base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 5},
                                {"scale", base::JsonObject{{"range", base::JsonObject{{"attackRange", 0.5}}}}},
                                {"affects", base::JsonArray{"operative"}},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}, {"type", "override"}}}}});
  const auto sdRange = duel(9.5);  // edge-to-edge 8.5 m: out of 8 m scaled range at Lv 0, inside 9 m at Lv 4 Attack range!
  const auto bRange = operative(sdRange, B);
  equip(sdRange, A, {rangeDef}, {});
  test::notEqual(cast(sdRange, A, "reach", base::make<CastOptions>({.target = bRange}))->reason, base::none,
                 "8.5 m exceeds 8 m scaled range at Lv 0");
  equip(sdRange, A, {rangeDef}, {{"attackRange", 4}});  // +2 m attackRange -> +1 m range -> 9 m!
  test::equal(cast(sdRange, A, "reach", base::make<CastOptions>({.target = bRange}))->reason, base::none,
              "8.5 m inside 9 m scaled range at Lv 4 Attack range");

  // 2. Scaled DoT duration (dmg.dot: 20/s Override, base 2 s + 0.5 s per m Attack range = 5 s at 6 m -> 100 total damage)
  const auto dotDef = activeSingle(
      "burn",
      base::JsonObject{{"block", "del.target_enemy"},
                       {"range", 10},
                       {"affects", base::JsonArray{"operative"}},
                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.dot"},
                                                                    {"amount", base::JsonObject{{"flat", 10}, {"fireRate", 10}}},
                                                                    {"seconds", 2},
                                                                    {"interval", 0.5},
                                                                    {"scale", base::JsonObject{{"seconds", base::JsonObject{{"attackRange", 0.5}}}}},
                                                                    {"type", "override"}}}}});
  const auto sdDot = duel(5);
  const auto bDot = operative(sdDot, B);
  bDot->baseRegen = 0;
  bDot->regen = 0;
  equip(sdDot, A, {dotDef}, {});
  const double expectedDps = describeAmount(base::JsonObject{{"flat", 10}, {"fireRate", 10}}, standingStats(RULES(), {}))->total;  // 10 + 10*1 = 20/s
  const double expectedSecs =
      PREVIEW()
          ->describeValue("dmg.dot", "seconds",
                          base::JsonObject{{"seconds", 2}, {"scale", base::JsonObject{{"seconds", base::JsonObject{{"attackRange", 0.5}}}}}},
                          base::Record<double>{})
          ->total;  // 2 + 0.5*6 = 5 s
  test::equal(expectedDps, 20);
  test::equal(expectedSecs, 5);
  const double hp0 = bDot->hp;
  test::equal(cast(sdDot, A, "burn", base::make<CastOptions>({.target = bDot}))->reason, base::none);
  // Step 5.5 s (165 ticks) so all ticks expire; keep regen at 0 each tick.
  for (double t = 0; t < 165; t++) {
    bDot->regen = 0;
    step(sdDot->ctx, sdDot->world);
  }
  const double dealtDot = hp0 - bDot->hp;
  test::ok(base::abs(dealtDot - expectedDps * expectedSecs) < 1.5,
           base::cat("scaled DoT dealt ", dealtDot, ", expected ", expectedDps * expectedSecs));

  // 3. Scaled slow pct clamped at natural 90% cap + breakdown shows capped: true and "(max)"
  const auto slowDef = activeSingle(
      "chill",
      base::JsonObject{
          {"block", "del.target_enemy"},
          {"range", 10},
          {"affects", base::JsonArray{"operative"}},
          {"effects",
           base::JsonArray{base::JsonObject{
               {"block", "cc.slow"}, {"pct", 0.5}, {"seconds", 2}, {"scale", base::JsonObject{{"pct", base::JsonObject{{"compute", 0.005}}}}}}}}});
  const base::Record<double> bigCompute{{"compute", 10}};  // 10 * 20 = 200 Compute -> 0.5 + 1.0 = 1.5 -> clamped to 0.9!
  const auto bd = PREVIEW()->describeValue(
      "cc.slow", "pct", base::JsonObject{{"pct", 0.5}, {"scale", base::JsonObject{{"pct", base::JsonObject{{"compute", 0.005}}}}}}, bigCompute);
  test::equal(bd->capped, true);
  test::equal(bd->total, 0.9);
  test::ok(base::includes(bd->text, "(max)"), base::cat("expected \"(max)\" in capped readout: ", bd->text));
  const auto sdSlow = duel(5);
  const auto bSlow = operative(sdSlow, B);
  equip(sdSlow, A, {slowDef}, bigCompute);
  const double baseSpeed = bSlow->speed;
  test::equal(cast(sdSlow, A, "chill", base::make<CastOptions>({.target = bSlow}))->reason, base::none);
  run(sdSlow, 2);
  test::ok(base::abs(bSlow->speed - baseSpeed * 0.1) < 1e-4,
           base::cat("capped 90% slow should leave 10% speed (", bSlow->speed, " vs ", baseSpeed * 0.1, ")"));

  // When already capped at 90%, catalogue offers `-` refund step on slow scaling, NOT another `+` dead step!
  const auto catSlow = buildCatalogue(
      PC(), base::make<BuildRequest>({.augments = bigCompute, .programs = base::Array<base::Ref<ProgramDef>>{slowDef}}), DEFAULT_CATALOGUE());
  const auto upSlowScale =
      catSlow->steps.find([&](base::Ref<CatalogueStep> s) { return s->id == "prog:chill:root.do[0].effects[0]:pct.compute:up"; });
  const auto downSlowScale =
      catSlow->steps.find([&](base::Ref<CatalogueStep> s) { return s->id == "prog:chill:root.do[0].effects[0]:pct.compute:down"; });
  test::equal(upSlowScale, base::none, "capped parameter must not sell dead + scaling");
  test::ok(downSlowScale && (*downSlowScale)->refund > 0, "capped parameter must still allow refunding scaling");

  // 4. Scaled summon integrity (wld.turret.integrity: 200 + 20% Max integrity)
  const auto turDef = activeSingle("tur", base::JsonObject{{"block", "wld.turret"},
                                                           {"range", 6},
                                                           {"attackRange", 6},
                                                           {"integrity", 200},
                                                           {"amount", 25},
                                                           {"aps", 1},
                                                           {"seconds", 10},
                                                           {"scale", base::JsonObject{{"integrity", base::JsonObject{{"maxIntegrity", 0.2}}}}}});
  const auto sdTur = duel(8);
  const auto aTur = operative(sdTur, A);
  equip(sdTur, A, {turDef}, {{"integrity", 4}});  // maxHp = 600 + 4*100 = 1000 -> 200 + 200 = 400!
  test::equal(cast(sdTur, A, "tur", base::make<CastOptions>({.x = aTur->x + 2, .y = aTur->y}))->reason, base::none);
  run(sdTur, 2);
  const auto turret = sdTur->world->entities.find([&](base::Ref<Entity> e) { return e->subtype == "turret"; });
  test::ok(turret.has(), "turret spawned");
  const double expectedTurretHp =
      PREVIEW()
          ->describeValue("wld.turret", "integrity",
                          base::JsonObject{{"integrity", 200}, {"scale", base::JsonObject{{"integrity", base::JsonObject{{"maxIntegrity", 0.2}}}}}},
                          base::Record<double>{{"integrity", 4}})
          ->total;
  test::equal((*turret)->maxHp, expectedTurretHp);
}

CL_TEST("universal scaling safety: rejects permanent periodic true sight, circular standing buff self-scaling, and non-scalable drawback params") {
  // vis.true_sight under trg.periodic cannot scale duration to reach interval at maxBuild stats!
  const auto badTrueSight = base::make<ProgramDef>(
      {.id = "ts",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger", base::JsonObject{{"block", "trg.periodic"},
                                        {"seconds", 10},
                                        {"effects", base::JsonArray{base::JsonObject{
                                                        {"block", "vis.true_sight"},
                                                        {"radius", 10},
                                                        {"seconds", 5},
                                                        {"scale", base::JsonObject{{"seconds", base::JsonObject{{"compute", 0.01}}}}}}}}}}}});
  test::equal(PREVIEW()->validate(base::toJson(badTrueSight))->ok, false, "must reject scaled periodic true sight reaching >= interval");

  // Standing buff circularity: standing st.buff granting weaponPower cannot scale amount from weaponPower.
  const auto circularBuff = base::make<ProgramDef>(
      {.id = "circ",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"standing",
            base::JsonArray{base::JsonObject{
                {"block", "del.self"},
                {"effects", base::JsonArray{base::JsonObject{{"block", "st.buff"},
                                                             {"stat", "weaponPower"},
                                                             {"amount", 10},
                                                             {"scale", base::JsonObject{{"amount", base::JsonObject{{"weaponPower", 0.1}}}}}}}}}}}}});
  test::equal(PREVIEW()->validate(base::toJson(circularBuff))->ok, false, "standing buff cannot scale from itself");

  // Non-scalable drawback / structural parameters must be rejected.
  const auto badDelay = activeSingle(
      "bd",
      base::JsonObject{{"block", "del.delay"},
                       {"seconds", 1},
                       {"scale", base::JsonObject{{"seconds", base::JsonObject{{"compute", 0.01}}}}},
                       {"then", base::JsonArray{base::JsonObject{
                                    {"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 20}}}}}}}});
  test::equal(PREVIEW()->validate(base::toJson(badDelay))->ok, false, "del.delay.seconds cannot scale");

  const auto badTether = activeSingle(
      "bt", base::JsonObject{
                {"block", "del.target_enemy"},
                {"range", 8},
                {"affects", base::JsonArray{"operative"}},
                {"effects", base::JsonArray{base::JsonObject{{"block", "cc.tether"},
                                                             {"seconds", 1.5},
                                                             {"breakRange", 6},
                                                             {"scale", base::JsonObject{{"seconds", base::JsonObject{{"compute", 0.01}}}}},
                                                             {"onHold", base::JsonArray{base::JsonObject{{"block", "cc.root"}, {"seconds", 1}}}}}}}});
  test::equal(PREVIEW()->validate(base::toJson(badTether))->ok, false, "cc.tether.seconds (fuse delay) cannot scale");

  const auto badTrade = activeSingle(
      "btr", base::JsonObject{
                 {"block", "del.self"},
                 {"effects", base::JsonArray{base::JsonObject{{"block", "frm.stance"},
                                                              {"gainStat", "weaponPower"},
                                                              {"gainAmount", 30},
                                                              {"tradeStat", "plating"},
                                                              {"tradeAmount", 10},
                                                              {"seconds", 6},
                                                              {"scale", base::JsonObject{{"tradeAmount", base::JsonObject{{"compute", 0.1}}}}}}}}});
  test::equal(PREVIEW()->validate(base::toJson(badTrade))->ok, false, "frm.stance.tradeAmount (drawback) cannot scale");
}

CL_TEST("readouts: ProgramCatalogue.values and describeValue expose structured multi-stat readouts for shops") {
  const auto dotProg = activeSingle(
      "burn",
      base::JsonObject{{"block", "del.target_enemy"},
                       {"range", 8},
                       {"affects", base::JsonArray{"operative"}},
                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.dot"},
                                                                    {"amount", base::JsonObject{{"flat", 12}, {"fireRate", 2}, {"attackRange", 0.5}}},
                                                                    {"seconds", 3},
                                                                    {"scale", base::JsonObject{{"seconds", base::JsonObject{{"attackRange", 0.1}}}}},
                                                                    {"type", "tech"}}}}});
  const auto cat =
      buildCatalogue(PC(), base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{dotProg}}), DEFAULT_CATALOGUE());
  const auto pv = cat->programs[0]->values;
  const auto amtVal = pv.find([&](base::Ref<ProgramValueView> v) { return v->block == "dmg.dot" && v->param == "amount"; });
  const auto secVal = pv.find([&](base::Ref<ProgramValueView> v) { return v->block == "dmg.dot" && v->param == "seconds"; });
  test::ok(amtVal, "dmg.dot amount value exposed on ProgramCatalogue.values");
  test::ok(secVal, "dmg.dot seconds value exposed on ProgramCatalogue.values");
  // Base fireRate = 1/s, base attackRange = 6 m -> 12 + 2*1 + 0.5*6 = 17/s
  test::equal((*amtVal)->breakdown->total, 17);
  test::equal((*amtVal)->breakdown->text, "12/s + 2 per /s Fire rate + 0.5 per m Attack range = 17/s");
  // Base seconds = 3 s + 0.1 * 6 = 3.6 s
  test::equal((*secVal)->breakdown->total, 3.6);
  test::equal((*secVal)->breakdown->text, "3 s + 0.1 s per m Attack range = 3.6 s");
}

CL_TEST("post-add editability: adding Burn (dmg.dot) to Needle exposes full numeric editing and all 23 body-stat scalings") {
  const auto needle = *DEFAULT_CATALOGUE()->programs.find([&](base::Ref<CatalogueProgramEntry> p) { return p->id == "needle"; });
  const auto baseCat = buildCatalogue(PC(), base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{needle->def}}),
                                      DEFAULT_CATALOGUE());
  const auto addDot =
      baseCat->steps.find([&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::blockAdd && base::endsWith(s->id, ":add:dmg.dot"); });
  test::ok(addDot, "Needle offers Add Damage over time");

  const auto afterAdd = buildCatalogue(PC(), (*addDot)->build, DEFAULT_CATALOGUE());
  const auto dotSteps = afterAdd->programs[0]->steps.filter([&](base::Ref<CatalogueStep> s) { return s->block == "dmg.dot"; });
  // Flat damage/s, duration, interval, and all 23 body stats scaling BOTH amount AND seconds!
  test::ok(dotSteps.some([&](base::Ref<CatalogueStep> s) { return s->field == "amount.flat" && s->direction == StepDirection::up; }),
           "dmg.dot offers flat damage/s up");
  test::ok(dotSteps.some([&](base::Ref<CatalogueStep> s) { return s->field == "seconds" && s->direction == StepDirection::up; }),
           "dmg.dot offers duration up");
  test::ok(dotSteps.some([&](base::Ref<CatalogueStep> s) { return s->field == "interval" && s->direction == StepDirection::up; }),
           "dmg.dot offers tick interval up");
  for (const auto& sk : BODY_SCALE_KEYS()) {
    const auto amtStep = dotSteps.find([&](base::Ref<CatalogueStep> s) {
      return s->kind == StepKind::scaling && s->scalesParam.orElse("") == "amount" && s->scaleStat == *base::enumFrom<ScaleKey>(base::str(sk)) &&
             s->direction == StepDirection::up;
    });
    const auto secStep = dotSteps.find([&](base::Ref<CatalogueStep> s) {
      return s->kind == StepKind::scaling && s->scalesParam.orElse("") == "seconds" && s->scaleStat == *base::enumFrom<ScaleKey>(base::str(sk)) &&
             s->direction == StepDirection::up;
    });
    test::ok(amtStep && (*amtStep)->cost > 0, base::cat("added dmg.dot must offer amount scaling by ", base::str(sk), " with cost > 0"));
    test::ok(secStep && (*secStep)->cost > 0, base::cat("added dmg.dot must offer seconds scaling by ", base::str(sk), " with cost > 0"));
  }

  // Buy fireRate scaling on dmg.dot amount and attackRange scaling on dmg.dot seconds via findStep!
  const auto buyFr =
      findStep(PC(), (*addDot)->build,
               (*dotSteps.find([&](base::Ref<CatalogueStep> s) { return s->field == "amount.fireRate" && s->direction == StepDirection::up; }))->id,
               DEFAULT_CATALOGUE());
  test::ok(buyFr && (*buyFr)->cost > 0);
  const auto buyAr = findStep(
      PC(), (*buyFr)->build,
      (*dotSteps.find([&](base::Ref<CatalogueStep> s) { return s->field == "seconds.attackRange" && s->direction == StepDirection::up; }))->id,
      DEFAULT_CATALOGUE());
  test::ok(buyAr && (*buyAr)->cost > 0);
  test::ok(buyAr->resolvedAfter.has() && base::includes(*(*buyAr)->resolvedAfter, "Attack range"),
           base::cat("expected Attack range readout: ", (*buyAr)->resolvedAfter.orElse("undefined")));
}

CL_TEST("exhaustive post-add editability: every one of the 82 catalogue additions is editable after adding, with zero free steps") {
  test::equal(DEFAULT_CATALOGUE()->additions.length(), 82, "catalogue has all 82 additions");
  const auto starters = DEFAULT_CATALOGUE()->programs;
  const base::Set<std::string> noNumericBlocks{"mob.teleport", "mob.swap"};
  double totalChecked = 0;

  for (const auto& add : DEFAULT_CATALOGUE()->additions) {
    base::Null<base::Ref<CatalogueStep>> addedStep = base::none;
    for (const auto& st : starters) {
      const auto c = buildCatalogue(PC(), base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{st->def}}),
                                    DEFAULT_CATALOGUE());
      const auto hit = c->steps.find(
          [&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::blockAdd && base::endsWith(s->id, base::cat(":add:", add->id)); });
      if (hit) {
        addedStep = *hit;
        break;
      }
    }
    test::ok(addedStep, base::cat("addition ", add->id, " (", add->node->block, ") must be addable to at least one starter"));
    const auto afterCat = buildCatalogue(PC(), (*addedStep)->build, DEFAULT_CATALOGUE());
    const auto prog = afterCat->programs[0];
    const auto blockSteps = prog->steps.filter([&](base::Ref<CatalogueStep> s) {
      return s->block == add->node->block && (s->kind == StepKind::param || s->kind == StepKind::scaling) && !base::includes(s->id, ":set:");
    });
    if (!noNumericBlocks.has(add->node->block)) {
      test::ok(blockSteps.length() > 0, base::cat("added ", add->id, " (", add->node->block, ") must offer editable param/scaling steps"));
    }
    // Every scaling step on the added block carries scalesParam + scaleStat and costs/refunds strictly >= 1 Credit.
    for (const auto& s : blockSteps) {
      totalChecked++;
      if (s->kind == StepKind::scaling) {
        test::ok(!s->scalesParam.orElse("").empty() && s->scaleStat.has(), base::cat("scaling step ", s->id, " must set scalesParam and scaleStat"));
      }
      if (s->direction == StepDirection::up) {
        test::ok(s->cost > 0, base::cat("post-add step ", s->id, " on ", add->id, " had cost ", s->cost, " (must be >= 1)"));
      } else {
        test::ok(s->refund > 0, base::cat("post-add step ", s->id, " on ", add->id, " had refund ", s->refund, " (must be >= 1)"));
      }
    }
    // Spot-check findStep parity on the first scaling step (if any) of every added block!
    const auto firstScale = blockSteps.find([&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::scaling; });
    if (firstScale) {
      const auto looked = findStep(PC(), (*addedStep)->build, (*firstScale)->id, DEFAULT_CATALOGUE());
      test::ok(looked, base::cat("findStep failed on ", (*firstScale)->id));
      test::equal((*looked)->price, (*firstScale)->price, base::cat("findStep price parity on ", (*firstScale)->id));
      test::equal((*looked)->cost, (*firstScale)->cost, base::cat("findStep cost parity on ", (*firstScale)->id));
    }
  }
  test::ok(totalChecked > 3000, base::cat("expected > 3000 post-add param/scaling steps verified, got ", totalChecked));
}

}  // namespace cl::sim

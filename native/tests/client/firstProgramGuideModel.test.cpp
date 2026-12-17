#include "client/game/guide/firstProgramGuideModel.h"
#include "base/test.h"
#include "client/shop/starters.h"
#include "sim/view/types.h"

namespace cl::client {

static base::Ref<Shopper> atBase() {
  static thread_local const auto value = base::make<Shopper>({
      .inBase = true,
      .build = base::make<sim::BuildView>({.augments = {}, .programs = {}}),
  });
  return value;
}

CL_TEST("first Program guidance is available in base before a move or purchase") {
  test::equal(firstProgramGuideState(FirstProgramGuideState::waiting, atBase()), FirstProgramGuideState::available);
  const auto upgraded = base::make<Shopper>(*atBase());
  upgraded->build = base::make<sim::BuildView>({.augments = {{"weapon", 1}}, .programs = {}});
  test::equal(firstProgramGuideState(FirstProgramGuideState::available, upgraded), FirstProgramGuideState::available);
}

CL_TEST("the first Program ends guidance even if the player removes it later") {
  const auto bought = base::make<Shopper>(*atBase());
  bought->build = base::make<sim::BuildView>({.augments = {}, .programs = {STARTERS()[0]}});
  const auto state = firstProgramGuideState(FirstProgramGuideState::available, bought);
  test::equal(state, FirstProgramGuideState::finished);
  test::equal(firstProgramGuideState(state, atBase()), FirstProgramGuideState::finished);
  test::equal(firstProgramGuideState(FirstProgramGuideState::waiting, bought), FirstProgramGuideState::finished);
}

CL_TEST("leaving the base ends guidance for the match") {
  const auto shopper = base::make<Shopper>(*atBase());
  shopper->inBase = false;
  const auto state = firstProgramGuideState(FirstProgramGuideState::available, shopper);
  test::equal(state, FirstProgramGuideState::finished);
  test::equal(firstProgramGuideState(state, atBase()), FirstProgramGuideState::finished);
}

}  // namespace cl::client

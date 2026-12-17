#include "base/test.h"
#include "client/game/hud/transientLayoutModel.h"

namespace cl::client {

static base::Array<TransientItem> visible(base::Array<TransientItem> items, TransientSurface surface = TransientSurface::match);

static base::Array<TransientItem> visible(base::Array<TransientItem> items, TransientSurface surface) {
  return base::Array<TransientItem>::from(layoutTransients(base::Set<TransientItem>::from(items), surface));
}

CL_TEST("transient slots stack from the permanent HUD toward the field") {
  test::deepEqual(visible({
                      TransientItem::killFeed,
                      TransientItem::captions,
                      TransientItem::relay,
                      TransientItem::toast,
                      TransientItem::upperCues,
                      TransientItem::lowerCues,
                      TransientItem::firstProgram,
                      TransientItem::threats,
                      TransientItem::move,
                      TransientItem::banner,
                  }),
                  base::Array<TransientItem>{
                      TransientItem::threats,
                      TransientItem::banner,
                      TransientItem::upperCues,
                      TransientItem::move,
                      TransientItem::toast,
                      TransientItem::lowerCues,
                      TransientItem::captions,
                      TransientItem::killFeed,
                  });
}

CL_TEST("instructions yield to the current action and upgrade details wait behind captions") {
  test::deepEqual(
      visible({TransientItem::firstCast, TransientItem::move, TransientItem::firstProgram, TransientItem::followLane, TransientItem::programTip}),
      base::Array<TransientItem>{TransientItem::firstCast});
  test::deepEqual(
      visible({TransientItem::move, TransientItem::firstProgram, TransientItem::followLane, TransientItem::programTip, TransientItem::captions}),
      base::Array<TransientItem>{TransientItem::move, TransientItem::captions});
  test::deepEqual(visible({TransientItem::firstProgram, TransientItem::followLane, TransientItem::programTip}),
                  base::Array<TransientItem>{TransientItem::firstProgram, TransientItem::programTip});
  test::deepEqual(visible({TransientItem::followLane, TransientItem::relay, TransientItem::programTip}),
                  base::Array<TransientItem>{TransientItem::relay, TransientItem::followLane, TransientItem::programTip});
}

CL_TEST("modal surfaces suppress match text and the result retains active speech") {
  const base::Array<TransientItem> active{
      TransientItem::captions, TransientItem::move,   TransientItem::threats,  TransientItem::toast,
      TransientItem::killFeed, TransientItem::banner, TransientItem::leftCues,
  };
  test::deepEqual(visible(active, TransientSurface::modal), base::Array<TransientItem>{});
  test::deepEqual(visible(active, TransientSurface::result), base::Array<TransientItem>{TransientItem::captions});
  test::deepEqual(visible({TransientItem::banner, TransientItem::rightCues}, TransientSurface::result), base::Array<TransientItem>{});
  test::deepEqual(visible({TransientItem::captions, TransientItem::rightCues}),
                  base::Array<TransientItem>{TransientItem::captions, TransientItem::rightCues});
}

CL_TEST("ground hints keep their anchor only when their label clears occupied slots") {
  const base::Array<base::Ref<ScreenBounds>> taken{
      base::make<ScreenBounds>({.left = 100, .top = 100, .right = 200, .bottom = 140}),
  };
  test::ok(clearOfTransients(base::make<ScreenBounds>({.left = 120, .top = 140, .right = 160, .bottom = 160}), taken));
  test::ok(clearOfTransients(base::make<ScreenBounds>({.left = 200, .top = 110, .right = 230, .bottom = 125}), taken));
  test::ok(!clearOfTransients(base::make<ScreenBounds>({.left = 140, .top = 138, .right = 180, .bottom = 160}), taken));
  test::ok(!clearOfTransients(base::make<ScreenBounds>({.left = 80, .top = 80, .right = 220, .bottom = 160}), taken));
}

}  // namespace cl::client

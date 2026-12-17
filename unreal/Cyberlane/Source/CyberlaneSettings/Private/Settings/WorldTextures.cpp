// `world.textures`, "Texture quality" (settings/sheet.md section 4.5; the browser's `textures`, its `anisotropy`
// folded in). Unreal's texture group sets the streaming pool and its behaviour; the largest side kept is set here as
// the mip bias against delivered textures of 4096 px (two mips down at Low, one at Medium, none above), because the
// group's own Low drops sixteen mips, far below what the label promises. Ultra is the group's Epic level, the
// textures as delivered, with the sharpest filtering at a slant.
// The streaming pool is set here too: the group's own 1,000 MB is the engine's default for any game, and District at
// the match camera needs up to 0.95 GB of it before the nine buildings drawn from their 4096 px deliveries are
// counted. A pool that is too small does not fail: the streamer quietly drops the finest
// mips of whatever it ranks last, which is how a few objects at the edge turn soft. High and Ultra keep every
// delivered texel, so they get 3,000 MB, limited to what the card has (r.Streaming.LimitPoolSizeToVRAM).
#include "CyberlaneSettingRegistry.h"
#include "EngineSwitches.h"

CYBERLANE_REGISTER(Setting, WorldTextures) {
  using namespace EngineSwitches;
  Registry.Add(TEXT("world.textures"),
               {.Category = Graphics,
                .Label = FText::FromString(TEXT("Texture quality")),
                .Cost = FText::FromString(TEXT("Graphics memory: each step up keeps four times the texels of the one below.")),
                .Options = {Option(TEXT("low"), TEXT("Low (up to 1024 px)")), Option(TEXT("medium"), TEXT("Medium (up to 2048 px)")),
                            Option(TEXT("high"), TEXT("High (up to 4096 px)")), Option(TEXT("ultra"), TEXT("Ultra (as delivered)"))},
                .Default = TEXT("high"),
                .When = ECyberlaneApply::Now,
                .Apply = [](int32 Level) {
                  static constexpr int32 MipBias[] = {2, 1, 0, 0};
                  static constexpr int32 Anisotropy[] = {1, 4, 16, 16};
                  static constexpr int32 PoolMb[] = {400, 600, 3000, 3000};  // Low and Medium: the engine's own
                  const int32 At = FMath::Clamp(Level, 0, 3);
                  SetGroup(EGroup::Texture, At);
                  SetVariable(TEXT("r.Streaming.MipBias"), MipBias[At]);
                  SetVariable(TEXT("r.MaxAnisotropy"), Anisotropy[At]);
                  SetVariable(TEXT("r.Streaming.LimitPoolSizeToVRAM"), 1);
                  SetVariable(TEXT("r.Streaming.PoolSize"), PoolMb[At]);
                }});
}

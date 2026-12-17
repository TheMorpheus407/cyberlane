// Positional gain and stereo pan from Audio.md §3.1 and audio/sheet.md §4.
// Browser reference: packages/client/src/audio/mixModel.ts, lines 209–240.
#include "Voices/Spatial.h"

// Callers use FCyberlaneSpatial{} for sounds without a position.
// CyberlaneGame supplies the camera distance / 24 m as Listener.Zoom and aspect / (16/9) (at least 1) as Listener.Width.
FCyberlaneSpatial CyberlaneSpatialize(const FCyberlaneListener& Listener, const FVector2D& Position, bool bMono) {
  using namespace CyberlaneSpatialNumbers;
  const double Zoom = FMath::Clamp(Listener.Zoom, ZoomMin, ZoomMax);
  const double Width = FMath::Clamp(Listener.Width, WidthMin, WidthMax);
  const double Dx = (Position.X - Listener.Focus.X) / Zoom / Width;
  const double Dy = (Position.Y - Listener.Focus.Y) * DepthScale / Zoom;
  const double Distance = FVector2D(Dx, Dy).Size();

  FCyberlaneSpatial Result;
  if (Distance >= FarMetres) {
    Result.Gain = 0.f;
  } else if (Distance > NearMetres) {
    const double Fraction = (Distance - NearMetres) / (FarMetres - NearMetres);
    Result.Gain = static_cast<float>(FMath::Pow(1.0 - Fraction, double(FallPower)));
  }

  if (!bMono) {
    Result.Pan = static_cast<float>(FMath::Clamp(Dx / PanMetres * MaxPan, -double(MaxPan), double(MaxPan)));
  }
  return Result;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSpatialTest, "Cyberlane.Audio.Spatial",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyberlaneSpatialTest::RunTest(const FString& Parameters) {
  struct FSample {
    float Zoom;
    double East;
    double South;
    float Gain;
    float Pan;
    float Width = 1.f;
  };
  constexpr FSample Samples[] = {
      {0.65f, 0, 0, 1.f, 0.f},
      {0.65f, 11, 0, 0.5885f, 0.85f},
      {0.65f, 20, 0, 0.0107f, 0.85f},
      {0.65f, 32, 0, 0.f, 0.85f},
      {0.65f, 40, 0, 0.f, 0.85f},
      {1.f, 0, 0, 1.f, 0.f},
      {1.f, 11, 0, 1.f, 0.6926f},
      {1.f, 20, 0, 0.4085f, 0.85f},
      {1.f, 32, 0, 0.f, 0.85f},
      {1.f, 40, 0, 0.f, 0.85f},
      {1.65f, 0, 0, 1.f, 0.f},
      {1.65f, 11, 0, 1.f, 0.4198f},
      {1.65f, 20, 0, 0.9160f, 0.7632f},
      {1.65f, 32, 0, 0.4420f, 0.85f},
      {1.65f, 40, 0, 0.2032f, 0.85f},
      {1.f, -5, 0, 1.f, -0.3148f},
      {1.f, 0, -20, 0.2135f, 0.f},
      {3.f, 5, 0, 1.f, 0.1908f},
      // A zoom below the minimum still reaches the pan limit at its screen edge.
      // Expected gain and pan are the sheet formula rounded at 13 and 13.5 adjusted metres.
      {0.f, 13 * 0.65, 0, 0.8520f, 0.8185f},
      {0.f, 13.5 * 0.65, 0, 0.8164f, 0.85f},
      // A view wider than 16:9 (3440 x 1440: width 2.3889 / 1.7778 = 1.34375) hears its edge, 18.08 m beside the
      // focus at the default distance, as a 16:9 view hears its edge 13.45 m out; the depth is not stretched.
      {1.f, 18.0771, 0, 0.8198f, 0.8470f, 1.34375f},
      {1.f, -18.0771, 0, 0.8198f, -0.8470f, 1.34375f},
      {1.f, 0, -20, 0.2135f, 0.f, 1.34375f},
      {1.375f, 25, 0, 0.8143f, 0.85f, 1.34375f},
      // Narrower than 16:9 counts as 1 (the browser's numbers), and the width is held at 3 at most.
      {1.f, 11, 0, 1.f, 0.6926f, 0.5f},
      {1.f, 30, 0, 1.f, 0.6296f, 5.f},
  };
  using namespace CyberlaneSpatialNumbers;
  static_assert(FarMetres - NearMetres == 21.f);
  static_assert(FallPower == 1.6f && DepthScale == 1.2f);
  constexpr float Tolerance = 0.001f;
  // Exercise translation on both axes with a listener away from the origin.
  const FVector2D Focus(24, 4);
  for (const FSample& Sample : Samples) {
    const FCyberlaneListener Listener{Focus, Sample.Zoom, Sample.Width};
    const FVector2D Position = Focus + FVector2D(Sample.East, Sample.South);
    for (const bool bMono : {false, true}) {
      const FCyberlaneSpatial Result = CyberlaneSpatialize(Listener, Position, bMono);
      const FString Label = FString::Printf(TEXT("Zoom %g, width %g, offset (%g, %g), mono %d"), Sample.Zoom, Sample.Width, Sample.East, Sample.South, int32(bMono));
      TestEqual(Label + TEXT(" gain"), Result.Gain, Sample.Gain, Tolerance);
      TestEqual(Label + TEXT(" pan"), Result.Pan, bMono ? 0.f : Sample.Pan, Tolerance);
    }
  }
  return true;
}
#endif

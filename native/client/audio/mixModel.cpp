// Pure mix model: bus gains by preset, loudness calibration, sidechain ducking and zoom-invariant spatial panning.
#include "client/audio/mixModel.h"

#include "base/inexact.h"

namespace cl::client {

namespace {
struct PresetProfile;
}

static base::Record<base::Ref<PresetProfile>, MixPreset> PROFILES();

namespace {

struct PresetProfile {
  double master;
  double protected_;
  double sfx;
  double bed;
  double musicMatch;
  double musicMenu;
  double announcer;
  double voice;
  double limiterThresholdDb;
  double limiterRatio;
};
CL_FIELDS(PresetProfile, master, protected_, sfx, bed, musicMatch, musicMenu, announcer, voice, limiterThresholdDb, limiterRatio);

}  // namespace

/**
 * Calibrated linear multipliers so standard gameplay averages ~-24 LUFS integrated (TP <= -1.0 dBTP),
 * menu themes sit around -25 LUFS (previously -38.3 LUFS), and announcer/threats cut cleanly through fights.
 */
static base::Record<base::Ref<PresetProfile>, MixPreset> PROFILES() {
  static thread_local const base::Record<base::Ref<PresetProfile>, MixPreset> value = {
      {MixPreset::standard, base::make<PresetProfile>({
                                .master = 0.80,
                                .protected_ = 1.05,
                                .sfx = 0.68,
                                .bed = 0.52,
                                .musicMatch = 0.86,
                                .musicMenu = 1.32,
                                .announcer = 1.02,
                                .voice = 0.88,
                                .limiterThresholdDb = -6,
                                .limiterRatio = 12,
                            })},
      {MixPreset::focused, base::make<PresetProfile>({
                               .master = 0.80,
                               .protected_ = 1.18,
                               .sfx = 0.78,
                               .bed = 0.20,
                               .musicMatch = 0.46,
                               .musicMenu = 0.96,
                               .announcer = 1.10,
                               .voice = 0.70,
                               .limiterThresholdDb = -6,
                               .limiterRatio = 12,
                           })},
      {MixPreset::broadcast, base::make<PresetProfile>({
                                 .master = 0.82,
                                 .protected_ = 1.02,
                                 .sfx = 0.64,
                                 .bed = 0.44,
                                 .musicMatch = 1.12,
                                 .musicMenu = 1.42,
                                 .announcer = 1.16,
                                 .voice = 0.92,
                                 .limiterThresholdDb = -5,
                                 .limiterRatio = 10,
                             })},
      {MixPreset::night, base::make<PresetProfile>({
                             .master = 0.56,
                             .protected_ = 0.96,
                             .sfx = 0.62,
                             .bed = 0.22,
                             .musicMatch = 0.68,
                             .musicMenu = 0.95,
                             .announcer = 0.94,
                             .voice = 0.82,
                             .limiterThresholdDb = -16,
                             .limiterRatio = 16,
                         })},
  };
  return value;
}

double dbToGain(double db) {
  return base::inexact::pow(10, db / 20);
}

/** Per-bus linear ducking multipliers (max attenuation wins per bus; protectedBus is never ducked). */
base::Record<double, AudioBus> duckMultipliers(base::Ref<DuckState> active) {
  double sfxDb = 0;
  double bedDb = 0;
  double musicDb = 0;
  double voiceDb = 0;
  if (active->threat) {
    sfxDb = base::min(sfxDb, -5.0);
    bedDb = base::min(bedDb, -6.5);
    musicDb = base::min(musicDb, -4.5);
  }
  if (active->announcer) {
    sfxDb = base::min(sfxDb, -4.0);
    bedDb = base::min(bedDb, -5.5);
    musicDb = base::min(musicDb, -5.5);
  }
  if (active->voice) {
    // A line of an Operative has to be understood over a fight: hits step back by more than a just noticeable step.
    sfxDb = base::min(sfxDb, -4.0);
    bedDb = base::min(bedDb, -3.5);
    musicDb = base::min(musicDb, -4.5);
  }
  if (active->personalImpact.orElse(false)) {
    sfxDb = base::min(sfxDb, -2.5);
    musicDb = base::min(musicDb, -3.2);
    voiceDb = base::min(voiceDb, -2.8);
  }
  if (active->heavyImpact.orElse(false)) {
    sfxDb = base::min(sfxDb, -4.0);
    bedDb = base::min(bedDb, -5.0);
    musicDb = base::min(musicDb, -5.0);
    voiceDb = base::min(voiceDb, -4.2);
  }
  if (active->programImpact.orElse(false)) {
    sfxDb = base::min(sfxDb, -4.5);
    bedDb = base::min(bedDb, -5.0);
    musicDb = base::min(musicDb, -4.5);
  }
  if (active->uplinkChannel.orElse(false)) {
    bedDb = base::min(bedDb, -4.0);
    musicDb = base::min(musicDb, -5.2);
  }
  if (active->safeBase.orElse(false)) {
    musicDb = base::min(musicDb, -2.0);
  }
  if (active->dead.orElse(false)) {
    musicDb = base::min(musicDb, -7.5);
  }
  return {
      {AudioBus::protected_, 1}, {AudioBus::sfx, dbToGain(sfxDb)},     {AudioBus::bed, dbToGain(bedDb)}, {AudioBus::music, dbToGain(musicDb)},
      {AudioBus::announcer, 1},  {AudioBus::voice, dbToGain(voiceDb)},
  };
}

/** Ducks local incoming-damage transients cleanly underneath announcer callouts, Operative speech, and interrupt alerts (e.g. Uplink break). */
double incomingDuckGain(base::Ref<IncomingDuckGainActive> active) {
  double db = 0;
  if (active->interrupt) db = base::min(db, -10.0);
  if (active->announcer) db = base::min(db, -7.0);
  if (active->voice) db = base::min(db, -5.0);
  return dbToGain(db);
}

/** Threat-ranked attenuation for non-player crowd hits and ambient drone waves as fight density rises (0..1). */
base::Ref<CrowdTrimGainsResult> crowdTrimGains(double density) {
  const double d = base::max(0, base::min(1, density));
  return base::make<CrowdTrimGainsResult>({
      .crowd = dbToGain(-2.5 - 3.5 * d),
      .ambient = dbToGain(-4.5 - 5.0 * d),
  });
}

/** Computes target Web Audio bus gains from user settings, preset, menu/match context, and active ducking. */
base::Ref<BusGains> computeBusGains(base::Ref<AudioSettings> settings, base::Ref<DuckState> duck, bool inMenu) {
  const auto p = PROFILES().get(settings->mixPreset).orElse(PROFILES()[MixPreset::standard]);
  const auto d = duckMultipliers(duck);
  const double master = settings->muted ? 0 : settings->masterVolume * p->master;
  const double musicScale = inMenu ? p->musicMenu : p->musicMatch;
  return base::make<BusGains>({
      .master = master,
      // Protected alerts follow SFX volume with a minimum floor (0.35) when SFX > 0 so warnings stay audible.
      .protected_ = (settings->sfxVolume > 0 ? base::max(0.35, settings->sfxVolume) : 0) * p->protected_ * d[AudioBus::protected_],
      .sfx = settings->sfxVolume * p->sfx * d[AudioBus::sfx],
      .bed = settings->sfxVolume * p->bed * d[AudioBus::bed],
      .music = settings->musicVolume * musicScale * d[AudioBus::music],
      .announcer = settings->announcerVolume * p->announcer * d[AudioBus::announcer],
      .voice = settings->voiceVolume * p->voice * d[AudioBus::voice],
      .limiterThresholdDb = p->limiterThresholdDb,
      .limiterRatio = p->limiterRatio,
  });
}

/**
 * Zoom-invariant top-down screen-space spatializer.
 * `zoomScale` = current camera visible span / reference span (1.0 at default zoom), keeping screen-edge
 * sounds consistent when zooming in or out. Mono mode forces pan = 0 while preserving distance rolloff.
 */
base::Ref<SpatialResult> spatialize(base::Opt<double> x, base::Opt<double> y, double listenX, double listenY, double zoomScale, bool mono,
                                    double widthScale) {
  if (!x.has() || !y.has()) return base::make<SpatialResult>({.gain = 1, .pan = 0});
  const double invZoom = 1 / base::max(0.65, base::min(1.65, zoomScale));
  const double dx = (*x - listenX) * invZoom / base::max(1, base::min(3, widthScale));
  const double dy = (*y - listenY) * 1.2 * invZoom;
  const double d = base::inexact::hypot(dx, dy);
  const double gain = d <= SPATIAL_NEAR ? 1 : d >= SPATIAL_FAR ? 0 : base::inexact::pow(1 - (d - SPATIAL_NEAR) / (SPATIAL_FAR - SPATIAL_NEAR), 1.6);
  const double pan = mono ? 0 : base::max(-MAX_PAN, base::min(MAX_PAN, (dx / PAN_EDGE) * MAX_PAN));
  return base::make<SpatialResult>({.gain = gain, .pan = pan});
}

}  // namespace cl::client

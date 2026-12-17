// Pure mix model: bus gains by preset, loudness calibration, sidechain ducking and zoom-invariant spatial panning.
#pragma once

#include "base/base.h"
#include "client/audio/settingsModel.h"

namespace cl::client {

CL_ENUM(AudioBus, protected_, sfx, bed, music, announcer, voice);

struct DuckState {
  bool threat;
  bool announcer;
  bool voice;
  /** Local player landed a hit or took incoming damage (brief duck on voice, music, and crowd sfx). */
  base::Opt<bool> personalImpact = base::none;
  /** Heavy hit (>=15% maxIntegrity), high-impact Program, or critical incoming hit. */
  base::Opt<bool> heavyImpact = base::none;
  /** Major Program cast/area/impact: ducks ambient basic clutter & music percussion by ~3 dB. */
  base::Opt<bool> programImpact = base::none;
  /** Local player actively channeling Uplink (ducks music so coil rise commands attention). */
  base::Opt<bool> uplinkChannel = base::none;
  /** Local player resting safely inside home base / Charging Depot (gentle calm base trim). */
  base::Opt<bool> safeBase = base::none;
  /** Local player is dead: immediately pulls back combat music until respawn. */
  base::Opt<bool> dead = base::none;
};
CL_FIELDS(DuckState, threat, announcer, voice, personalImpact, heavyImpact, programImpact, uplinkChannel, safeBase, dead);

struct BusGains {
  double master;
  double protected_;
  double sfx;
  double bed;
  double music;
  double announcer;
  double voice;
  double limiterThresholdDb;
  double limiterRatio;
};
CL_FIELDS(BusGains, master, protected_, sfx, bed, music, announcer, voice, limiterThresholdDb, limiterRatio);

double dbToGain(double db);

/** Per-bus linear ducking multipliers (max attenuation wins per bus; protectedBus is never ducked). */
base::Record<double, AudioBus> duckMultipliers(base::Ref<DuckState> active);

struct IncomingDuckGainActive {
  bool announcer;
  bool voice;
  bool interrupt;
};
CL_FIELDS(IncomingDuckGainActive, announcer, voice, interrupt);

/** Ducks local incoming-damage transients cleanly underneath announcer callouts, Operative speech, and interrupt alerts (e.g. Uplink break). */
double incomingDuckGain(base::Ref<IncomingDuckGainActive> active);

struct CrowdTrimGainsResult {
  double crowd;
  double ambient;
};
CL_FIELDS(CrowdTrimGainsResult, crowd, ambient);

/** Threat-ranked attenuation for non-player crowd hits and ambient drone waves as fight density rises (0..1). */
base::Ref<CrowdTrimGainsResult> crowdTrimGains(double density);

/** Computes target Web Audio bus gains from user settings, preset, menu/match context, and active ducking. */
base::Ref<BusGains> computeBusGains(base::Ref<AudioSettings> settings, base::Ref<DuckState> duck, bool inMenu);

/**
 * Full volume within NEAR screen-equivalent metres, silent beyond FAR. The stereo pan reaches MAX_PAN at the edge of
 * the screen (PAN_EDGE metres to the side of the camera's focus at the default zoom): what happens on the left of the
 * picture is heard on the left.
 */
inline constexpr double SPATIAL_NEAR = 11;
inline constexpr double SPATIAL_FAR = 32;
inline constexpr double MAX_PAN = 0.85;
inline constexpr double PAN_EDGE = 13.5;

struct SpatialResult {
  double gain;
  double pan;
};
CL_FIELDS(SpatialResult, gain, pan);

/**
 * Zoom-invariant top-down screen-space spatializer.
 * `zoomScale` = current camera visible span / reference span (1.0 at default zoom), keeping screen-edge
 * sounds consistent when zooming in or out. Mono mode forces pan = 0 while preserving distance rolloff.
 * `widthScale` = how much wider than 16:9 the view is (aspect / (16/9), held between 1 and 3): the side distance is
 * divided by it, so that a wider screen's edge is heard as a 16:9 screen's edge is (full pan, the same gain). A view
 * of 16:9 or narrower passes 1 and gets the browser's numbers unchanged (the browser had no such parameter).
 */
base::Ref<SpatialResult> spatialize(base::Opt<double> x, base::Opt<double> y, double listenX, double listenY, double zoomScale = 1, bool mono = false,
                                    double widthScale = 1);

}  // namespace cl::client

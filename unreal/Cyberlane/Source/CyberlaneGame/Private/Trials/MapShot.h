#pragma once
#include "CoreMinimal.h"
#include "client/view/frame.h"

class ACyberlaneCameraRig;

/**
 * The whole map as pictures (Trials/MapShot.cpp, started with -CyberlaneMapShot=<plan>; a trial's tool, never part of a
 * played game). While it holds the match, the frame (UCyberlaneMatchSubsystem::Tick) draws its held frame in place of
 * advancing the client and lets it pose the camera in place of the camera driver.
 */
namespace CyberlaneMapShot {
/** The frame the map shot holds the match at, without its beats; null while nothing is held (advance as always). */
const cl::view::Frame* Held();
/** Poses the match camera for the picture being taken. Called only while Held() is set, before the view is drawn. */
void Pose(ACyberlaneCameraRig& Rig);
}  // namespace CyberlaneMapShot

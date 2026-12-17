#pragma once
#include "CoreMinimal.h"
#include "Anim/ClipDirector.h"
#include "Subsystems/WorldSubsystem.h"
#include "ClipSheet.generated.h"

class FCyberlaneBody;
class FJsonObject;

/**
 * The check of the clips by eye: stands bodies of the live path (FCyberlaneBody, the clip director, the figure anim
 * instance, exactly what a match draws with) in rows, each at a time of a clip, and writes one still per page.
 * Exists only with -CyberlaneClipSheet=<file> on the command line (Build/clip_sheet.py writes the file and reads
 * the stills); a game without it never creates this subsystem.
 *
 * The file: { "out": directory, "settle": seconds before the first page, "hold": frames a page stands before its
 * still, "pages": [ { "name", "cells": [ { "kind": "operative" | "unit" | "structure", "model": figure id, unit
 * subtype or structure kind, "x", "y" (map metres), "facing" (degrees, 0 = towards map +y), "scale" (structures),
 * "clip", "time" } ], and for motion "burst": { "stills": n, "every": frames, "fps": fixed frame rate }, with
 * cells that carry "script": [ { "from": seconds, "clip", "timed": bool, "at": the clip's time at `from`, "rate", "serial", or "dead": true for a death at `from` as the live path chooses its clip } ] instead of "clip" and "time":
 * the director then blends from clip to clip as in a match } ] }.
 *
 * -CyberlaneClipBurst=<seconds after the start>,<stills>,<every n frames>,<frames per second>,<file prefix> takes a
 * row of stills of whatever the game draws (a played-back match) at a fixed step.
 */
UCLASS()
class UCyberlaneClipSheetSubsystem : public UTickableWorldSubsystem {
  GENERATED_BODY()
public:
  virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
  virtual void Tick(float DeltaSeconds) override;
  virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UCyberlaneClipSheetSubsystem, STATGROUP_Tickables); }
  virtual void Deinitialize() override;

private:
  struct FStep {
    double From = 0.0, At = 0.0;
    int32 Serial = 1;
    FName Clip;
    bool bTimed = true, bDead = false;
    float Rate = 1.f;
  };
  struct FCell {
    TSharedPtr<FCyberlaneBody> Body;
    const struct FCyberlaneModelInfo* Model = nullptr;
    FVector Ground = FVector::ZeroVector;
    FVector2D Facing = FVector2D(0, 1);
    TArray<FStep> Script;
  };
  bool Load();
  void BuildPage(const FJsonObject& Page);
  void PlayCells(float DeltaSeconds);
  void WritePixels() const;

  TSharedPtr<FJsonObject> Sheet;
  FString OutDir;
  TArray<FCell> Cells;
  FString PageName;
  int32 PageIndex = -1, PageFrames = 0, Hold = 24, BurstStills = 0, BurstEvery = 1, BurstDone = 0, AfterShot = -1;
  double Elapsed = 0.0, Settle = 4.0, PageClock = 0.0;
  bool bLoaded = false, bFailed = false, bClockRuns = false, bLive = false;
};

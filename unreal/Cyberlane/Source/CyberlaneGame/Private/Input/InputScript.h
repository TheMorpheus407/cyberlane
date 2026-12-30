#pragma once
#include "CoreMinimal.h"
#include "client/view/frame.h"
#include "client/view/intents.h"

class ACyberlaneCameraRig;
class FCyberlaneMatchInput;
class UCyberlaneFiguresSubsystem;

/**
 * A script of inputs for checks without a hand on the mouse (-CyberlaneInput=<file>): it feeds the same raw input
 * the player controller feeds. One command per line, `<seconds> <command>`; the seconds count from the start, and
 * from zero again after each `wait`:
 *
 *   wait home | room | loading | match | result   go on when the frame shows that screen; when the result shows while
 *                                             lines before the next `wait result` still wait for their time, they
 *                                             are left out (a match ends when it ends)
 *   wait countdown                            go on while the loading counts down to the match clock
 *   wait clock <seconds>                      go on when the frame's clock (the match's seconds) has reached that time
 *   wait humans <n>                           go on when the room shows at least that many seated humans
 *   wait lan off | starting | hosting | joining | joined | notice | error
 *                                             go on when the game in the local network is in that state, or the menu
 *                                             shows a notice or an error about it (the log names them)
 *   wait connected                            go on when the connection to the server is open (after a still that stalled)
 *   wait games <n>                            go on when the menu lists that many games heard in the local network
 *   lan host | join <address> | leave         the intents of a game in the local network, without the menu's controls
 *   seat <id>                                 take that seat of the room (-1: stand up)
 *   field <hint>                              a click into the shown text field with that hint
 *   type <text> | type clear                  characters into the field that has the focus; `clear` empties it
 *   key <Key> down | up | tap                 an engine key name: Q, One, SpaceBar, LeftShift, RightMouseButton, Enter
 *   ground <x> <y>                            the pointer over a map point
 *   pixel <x> <y>                             the pointer at a pixel (negative: from the right or bottom edge)
 *   over enemy | ally | structure | self      the pointer over the nearest such body to the view's middle
 *   over <subtype>                            the pointer over the nearest body of that subtype (vendor, hounds, melee, hush)
 *   beside <east> <south>                     the pointer over the ground that many metres beside the own Operative (nearer
 *                                             where the view does not reach that far)
 *   wheel <notches>                           positive: away from the ground
 *   look <x> <y>                              the camera's focus on that map point (the camera is free by default)
 *   look fight <east> <south> [<x> <y>]       from now on the camera keeps the nearest fight (the middle of the bodies
 *                                             attacking within 18 m of the last, first of <x> <y> or of the view)
 *                                             that many metres east and south of its focus; the log names the fight
 *                                             and the focus every second
 *   look off                                  the camera stays where it is
 *   click <x> <y>                             a left click at a pixel through the engine's input path (negative: from the edge)
 *   press <label>                             a click on the measured middle of the shown button or tile with that label
 *   shot <name>                               a still, `<shot file>-<name>.png`
 *   burst <name> <seconds> <interval>         async PPM frames `<shot file>-<name>-NNNN.ppm` without stalling
 *   figure <id>                               choose an Operative before starting (RoomFigure intent)
 *   walk <x> <y>                              a walk order to a map point (MoveTo intent), also where the view does not show it
 *   shop click <row> [-]                      a click on the shown + (or −) of that row of the open shop (slot:0,
 *                                             starter:0:needle, stat:weapon), wherever the layout put it
 *   shop toggle | up | down <row>             the intents of a shop row, without the shop's controls
 *   say <text>                                a line in the log
 *   exec <console command>                    a console command of the engine (a proof switches a pass between two stills)
 *   unload                                    take the world down (the next loading builds it again)
 *   quit
 */
class FCyberlaneInputScript {
public:
  ~FCyberlaneInputScript();
  bool Load(const FString& File);
  bool IsActive() const { return Lines.Num() > 0; }
  /** Runs what is due. Returns false once `quit` ran. */
  bool Run(double DeltaSeconds, const cl::view::Frame& Frame, FCyberlaneMatchInput& Input, ACyberlaneCameraRig& Rig,
           const UCyberlaneFiguresSubsystem& Figures, const FVector2D& ViewSize, const FString& ShotFile,
           TFunctionRef<void(const cl::view::Intent&)> Send);

private:
  struct FLine { double At = 0; TArray<FString> Words; };
  TArray<FLine> Lines;
  int32 Next = 0;
  double Clock = 0.0;
  FVector2D Pixel = FVector2D(-1, -1);
  bool bInside = false;
  FString BurstPrefix;
  double BurstEnd = -1.0;
  double BurstInterval = 0.05;
  double BurstNext = 0.0;
  int32 BurstIndex = 0;
  FString PendingBurstFile;
  FDelegateHandle CaptureHandle;
  TSharedPtr<TAtomic<int32>> PendingSaves;
  /** `look fight`: the fight's middle as followed, and the focus's offset from it. */
  bool bLookFight = false;
  FVector2D Fight = FVector2D::ZeroVector;
  FVector2D FightOffset = FVector2D::ZeroVector;
  double FightLogAt = 0.0;
  /** Since the last `compare`: frames drawn, their time, the longest one, and how many took over 100 ms. */
  int32 SpanFrames = 0, SpanSlow = 0;
  double SpanSeconds = 0.0, SpanWorst = 0.0;
  /** Follows the fight one frame and puts the camera beside it. */
  void LookAtFight(double DeltaSeconds, const cl::view::Frame& Frame, ACyberlaneCameraRig& Rig);
};

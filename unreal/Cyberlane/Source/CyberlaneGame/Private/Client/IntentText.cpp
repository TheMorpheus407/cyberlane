// An intent in words, with what the client sends for it (the rules' commands of packages/sim/src/systems/commands.ts
// and the protocol's client messages). For the log that checks the input path; the client's logic decides the rest.
#include "IntentText.h"

using namespace cl::view;

namespace {
FString T(Text Value) { return FString(UTF8_TO_TCHAR(std::string(Value).c_str())); }
FString S(const std::string& Value) { return FString(UTF8_TO_TCHAR(Value.c_str())); }
FString P(Vec2 V) { return FString::Printf(TEXT("%.1f/%.1f"), V.x, V.y); }

template <typename... Fs> struct TOverload : Fs... { using Fs::operator()...; };
template <typename... Fs> TOverload(Fs...) -> TOverload<Fs...>;
}  // namespace

FString CyberlaneIntentText(const Intent& Value) {
  return std::visit(TOverload{
    [](const MoveTo& I) { return FString::Printf(TEXT("MoveTo %s%s -> cmd move{x,y}%s"), *P(I.pos), I.held ? TEXT(" held") : TEXT(""), I.held ? TEXT(" (at most every 110 ms, past 0.4 m)") : TEXT("")); },
    [](const AttackUnit& I) { return FString::Printf(TEXT("AttackUnit %d at %s -> cmd attack{target,keep} (invulnerable structure: cmd move to the point)"), I.target, *P(I.pos)); },
    [](const AttackMoveTo& I) { return FString::Printf(TEXT("AttackMoveTo %s target %d -> cmd attackMove{x,y,target?}"), *P(I.pos), I.target); },
    [](const Stop&) { return FString(TEXT("Stop -> cmd stop")); },
    [](const AttackMoveMode& I) { return FString::Printf(TEXT("AttackMoveMode %s -> nothing sent (the next left click is an attack-move)"), I.on ? TEXT("on") : TEXT("off")); },
    [](const ProgramDown& I) { return FString::Printf(TEXT("ProgramDown slot %d -> nothing sent (aiming starts)"), I.slot); },
    [](const ProgramUp& I) { return FString::Printf(TEXT("ProgramUp slot %d -> cmd cast{program,target?,x?,y?} as aimed (out of range: walk, then cast)"), I.slot); },
    [](const CancelAim&) { return FString(TEXT("CancelAim -> nothing sent")); },
    [](const UplinkKey&) { return FString(TEXT("UplinkKey -> cmd cast{program: uplink}")); },
    [](const Pointer& I) { return FString::Printf(TEXT("Pointer %s hovered %d%s -> nothing sent"), *P(I.ground), I.hovered, I.onMap ? TEXT("") : TEXT(" off map")); },
    [](const ShiftLayer& I) { return FString::Printf(TEXT("ShiftLayer %s -> nothing sent"), I.held ? TEXT("held") : TEXT("released")); },
    [](const ScoreboardHeld& I) { return FString::Printf(TEXT("ScoreboardHeld %s -> nothing sent"), I.held ? TEXT("held") : TEXT("released")); },
    [](const ScriptsPause&) { return FString(TEXT("ScriptsPause -> nothing sent (the script host pauses)")); },
    [](const MinimapMove& I) { return FString::Printf(TEXT("MinimapMove %s -> cmd move{x,y}"), *P(I.pos)); },
    [](const CameraFocus& I) { return FString::Printf(TEXT("CameraFocus %s zoom %.2f width %.2f -> nothing sent (the match is heard there)"), *P(I.focus), I.zoom, I.width); },
    [](const RecapClose&) { return FString(TEXT("RecapClose -> nothing sent")); },
    [](const LeaveMatch&) { return FString(TEXT("LeaveMatch -> msg leave")); },
    [](const ShopToggle& I) { return FString::Printf(TEXT("ShopToggle %s -> nothing sent (buying: cmd quote, then cmd commit)"), I.open ? TEXT("open") : TEXT("close")); },
    [](const ShopStep& I) { return FString::Printf(TEXT("ShopStep %s %s -> cmd quote{build}, cmd commit{build,quote}"), *S(I.row), I.up ? TEXT("+") : TEXT("-")); },
    [](const ShopRowToggle& I) { return FString::Printf(TEXT("ShopRowToggle %s -> nothing sent (the row opens or closes)"), *S(I.row)); },
    [](const ShopRowChoice& I) { return FString::Printf(TEXT("ShopRowChoice %s %s -> nothing sent; a sale or removal: cmd quote{build}, cmd commit{build,quote}"), *S(I.row), *S(I.id)); },
    [](const ShopRowQuery& I) { return FString::Printf(TEXT("ShopRowQuery %s \"%s\" -> nothing sent (the list is filtered)"), *S(I.row), *S(I.text)); },
    [](const AutoBuyToggle&) { return FString(TEXT("AutoBuyToggle -> nothing sent (the build order buys or rests)")); },
    [](const EditorOpen& I) { return FString::Printf(TEXT("EditorOpen %s -> nothing sent"), I.open ? TEXT("open") : TEXT("close")); },
    [](const EditorInstall&) { return FString(TEXT("EditorInstall -> cmd quote{build}, cmd commit{build,quote}")); },
    [](const OrderChoose& I) { return FString::Printf(TEXT("OrderChoose %s %s -> nothing sent (stored)"), *S(I.figure), *S(I.id)); },
    [](const QuickPlay&) { return FString(TEXT("QuickPlay -> msg create{1v1, bots}, then msg start")); },
    [](const CreateRoom&) { return FString(TEXT("CreateRoom -> msg create{mode,map,bots}")); },
    [](const JoinRoom&) { return FString(TEXT("JoinRoom -> msg join{code}")); },
    [](const QueueSearch& I) { return FString::Printf(TEXT("QueueSearch %s -> msg %s"), I.search ? TEXT("on") : TEXT("off"), I.search ? TEXT("queue") : TEXT("unqueue")); },
    [](const RoomStart&) { return FString(TEXT("RoomStart -> msg start")); },
    [](const RoomLeave&) { return FString(TEXT("RoomLeave -> msg leave")); },
    [](const LanHost&) { return FString(TEXT("LanHost (the match server for the local network starts)")); },
    [](const LanAddress& I) { return FString::Printf(TEXT("LanAddress %s"), UTF8_TO_TCHAR(I.text.c_str())); },
    [](const LanJoin& I) { return FString::Printf(TEXT("LanJoin %s"), UTF8_TO_TCHAR(I.address.c_str())); },
    [](const LanLeave&) { return FString(TEXT("LanLeave (back to the own server)")); },
    [](const RoomFigure& I) { return FString::Printf(TEXT("RoomFigure %s -> msg figure"), *S(I.id)); },
    [](const LoadingProgress& I) { return FString::Printf(TEXT("LoadingProgress models %d/%d sounds %d/%d built %.2f warm %.2f%s share %.3f '%s' -> msg loading{progress}%s"), I.modelsDone, I.modelsTotal, I.soundsDone, I.soundsTotal, I.built, I.warm, I.settled ? TEXT(" settled") : TEXT(""), I.share, *S(I.detail), I.ready ? TEXT(", msg ready") : TEXT("")); },
    [](const SettingSet& I) { return FString::Printf(TEXT("SettingSet %s on=%d value=%.2f -> nothing sent (stored)"), *S(I.id), I.on ? 1 : 0, I.value); },
    [](const KeyBind& I) { return FString::Printf(TEXT("KeyBind %s = %s%s -> nothing sent (stored; the old holder swaps)"), *S(I.action), I.shift ? TEXT("Shift+") : TEXT(""), *S(I.key)); },
    [&Value](const auto&) { return FString::Printf(TEXT("intent #%d of the interface -> its own screen's logic"), static_cast<int32>(Value.index())); },
  }, Value);
}

bool CyberlaneIntentIsQuiet(const Intent& Value) {
  return std::holds_alternative<Pointer>(Value) || std::holds_alternative<LoadingProgress>(Value);
}

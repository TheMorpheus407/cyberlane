#include "Client/IntentText.h"
#include "Client/LocalServer.h"
#include "HAL/FileManager.h"
#include "CyberlaneClientSubsystem.h"
#include "CyberlaneWords.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Replay/CyberlaneFlowClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneClient, Log, All);

namespace CyberlaneClientStart {
/** Where the game's content lies as plain files (the package stages the folder beside the pak). */
static FString ContentDir() {
  return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Data/content"));
}

/**
 * The words of the interface, read once before the first screen is built, for a recorded match as well. The language is
 * the player's choice (kept by the client), else the system's; -CyberlaneLanguage=<code> asks for one ("pseudo" marks
 * every text that goes through the lookup). An input script presses the controls by their English words and a check
 * compares pictures: with one the game speaks English whatever the computer does, unless a language is asked for.
 */
static std::shared_ptr<cl::view::Words> MakeWords(const TCHAR* Args) {
#if CYBERLANE_NATIVE_CLIENT
  cl::view::WordsConfig Config;
  Config.contentDir = TCHAR_TO_UTF8(*ContentDir());
  FString Asked, Script;
  if (FParse::Value(Args, TEXT("CyberlaneLanguage="), Asked)) Config.forced = TCHAR_TO_UTF8(*Asked);
  else if (FParse::Value(Args, TEXT("CyberlaneInput="), Script)) Config.forced = "en";
  Config.system = TCHAR_TO_UTF8(*FPlatformMisc::GetDefaultLanguage());
  std::shared_ptr<cl::view::Words> Words = cl::view::Words::create(Config);
  UE_LOG(LogCyberlaneClient, Display, TEXT("CYBERLANE words: %s (system %s, %d languages)"), UTF8_TO_TCHAR(Words->active().c_str()), UTF8_TO_TCHAR(Config.system.c_str()),
         static_cast<int32>(Words->languages().size()));
  return Words;
#else
  return nullptr;
#endif
}
}  // namespace CyberlaneClientStart

void UCyberlaneClientSubsystem::Initialize(FSubsystemCollectionBase& Collection) {
  Super::Initialize(Collection);
  const TCHAR* Args = FCommandLine::Get();
  bLog = FParse::Param(Args, TEXT("CyberlaneLogIntents"));
  FString ReplayFile, Server;
  const bool bReplay = FParse::Value(Args, TEXT("CyberlaneReplay="), ReplayFile);
  // A still of a staged scene has no client: the game mode builds the scene and takes the picture.
  if (!bReplay && FParse::Param(Args, TEXT("CyberlaneStill"))) return;
  FString Unused;
  if (!bReplay && FParse::Value(Args, TEXT("CyberlaneShot="), Unused) && !FParse::Value(Args, TEXT("CyberlaneInput="), Unused)) return;

  const std::shared_ptr<cl::view::Words> Words = CyberlaneClientStart::MakeWords(Args);
  CyberlaneWords::Use(Words);

#if CYBERLANE_NATIVE_CLIENT
  if (!bReplay) {
    // The real client: rules, protocol, network, prediction and the interface's logic (native/client).
    cl::view::ClientConfig Config;
    Config.contentDir = TCHAR_TO_UTF8(*CyberlaneClientStart::ContentDir());
    Config.words = Words;
    Config.userDir = TCHAR_TO_UTF8(*FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("User")));
    if (FParse::Value(Args, TEXT("CyberlaneServer="), Server)) Config.serverUrl = TCHAR_TO_UTF8(*Server);
    // A Windows package starts its own server (Client/LocalServer.h); on Linux the launcher gave the address above.
    else if (!(Server = CyberlaneLocalServer::Start(UTF8_TO_TCHAR(Config.contentDir.c_str()))).IsEmpty()) Config.serverUrl = TCHAR_TO_UTF8(*Server);
    // A game in the local network: the match server's program the client starts when its player hosts
    // (-CyberlaneLanServer=<program>, the launcher names the delivered one), where that server writes
    // (-CyberlaneLanLog=<directory>) and, for checks, another port than the usual one (-CyberlaneLanPort=<n>).
    FString LanServer, LanLog;
    int32 LanPort = 0;
    if (FParse::Value(Args, TEXT("CyberlaneLanServer="), LanServer)) Config.lanServer = TCHAR_TO_UTF8(*LanServer);
    if (FParse::Value(Args, TEXT("CyberlaneLanLog="), LanLog)) Config.lanLogDir = TCHAR_TO_UTF8(*LanLog);
    if (FParse::Value(Args, TEXT("CyberlaneLanPort="), LanPort)) Config.lanPort = LanPort;
    // A Windows package, started without a launcher, hosts with the server beside the game; that server writes to
    // the game's logs (lan-server.log, lan-matches/).
    if (LanServer.IsEmpty() && !(LanServer = CyberlaneLocalServer::Program(UTF8_TO_TCHAR(Config.contentDir.c_str()))).IsEmpty()) {
      Config.lanServer = TCHAR_TO_UTF8(*LanServer);
      if (LanLog.IsEmpty()) {
        LanLog = FPaths::ConvertRelativePathToFull(FPaths::ProjectLogDir());
        Config.lanLogDir = TCHAR_TO_UTF8(*LanLog);
      }
    }
    if (!LanLog.IsEmpty()) IFileManager::Get().MakeDirectory(*LanLog, true);
    // For checks with two games of one installation on one machine: each needs its own session tokens
    // (-CyberlaneUserDir=<directory>), or the second would take over the first one's seat.
    FString UserDir;
    if (FParse::Value(Args, TEXT("CyberlaneUserDir="), UserDir)) {
      IFileManager::Get().MakeDirectory(*UserDir, true);
      Config.userDir = TCHAR_TO_UTF8(*UserDir);
    }
    // The client writes <userDir>/client.json (settings, keys) and does not make the folder itself.
    IFileManager::Get().MakeDirectory(*(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("User"))), true);
    Client = cl::view::Client::create(Config);
    UE_LOG(LogCyberlaneClient, Display, TEXT("CYBERLANE client: native/client, server %s"), Server.IsEmpty() ? TEXT("(none yet)") : *Server);
    return;
  }
#endif
  // Until the game links native/client, and for a recorded match: the stand-in that walks the same screens.
  std::unique_ptr<FCyberlaneStreamClient> Stream;
  if (bReplay) {
    FString Error;
    Stream = FCyberlaneStreamClient::Load(ReplayFile, Error);
    if (!Stream) {
      UE_LOG(LogCyberlaneClient, Error, TEXT("CYBERLANE replay unreadable: %s"), *Error);
      FPlatformMisc::RequestExitWithStatus(false, 4);
      return;
    }
  }
  // Stills of fixed moments start in the match; everything else starts at the menu.
  const bool bInMatch = FParse::Value(Args, TEXT("CyberlaneMoments="), Unused, false) || FParse::Value(Args, TEXT("CyberlaneReplayAt="), Unused) || FParse::Param(Args, TEXT("CyberlaneInMatch"));
  if (FParse::Value(Args, TEXT("CyberlaneServer="), Server))
    UE_LOG(LogCyberlaneClient, Warning, TEXT("CYBERLANE client: -CyberlaneServer=%s is ignored, this build does not link native/client"), *Server);
  UE_LOG(LogCyberlaneClient, Display, TEXT("CYBERLANE client: the flow stand-in%s%s"), bReplay ? TEXT(" with the recorded match ") : TEXT(" without a match"), bReplay ? *ReplayFile : TEXT(""));
  RecordedMatch = Stream.get();
  Client = std::make_unique<FCyberlaneFlowClient>(std::move(Stream), bInMatch);
}

void UCyberlaneClientSubsystem::Deinitialize() {
  RecordedMatch = nullptr;
  Client.reset();
  CyberlaneWords::Use(nullptr);
  CyberlaneLocalServer::Stop();
  Super::Deinitialize();
}

void UCyberlaneClientSubsystem::UseClient(std::unique_ptr<cl::view::Client> InClient) {
  RecordedMatch = nullptr;
  Client = std::move(InClient);
}

void UCyberlaneClientSubsystem::Send(const cl::view::Intent& Intent) {
  ++Sent;
  // The camera goes to the client with every move (CameraFocus, the listener of the match's sound): not logged.
  if (bLog && !std::holds_alternative<cl::view::CameraFocus>(Intent)) {
    const FString Text = CyberlaneIntentText(Intent);
    // The pointer and the loading progress come many times a second: one line per change of what they say.
    const bool bQuiet = CyberlaneIntentIsQuiet(Intent);
    const FString Key = bQuiet ? (std::holds_alternative<cl::view::Pointer>(Intent)
      ? FString::Printf(TEXT("P%d%d"), std::get<cl::view::Pointer>(Intent).hovered, std::get<cl::view::Pointer>(Intent).onMap ? 1 : 0)
      : Text) : FString();
    if (!bQuiet || Key != LastQuiet) UE_LOG(LogCyberlaneClient, Display, TEXT("CYBERLANE intent %s"), *Text);
    if (bQuiet) LastQuiet = Key;
  }
  if (Client) Client->send(Intent);
}

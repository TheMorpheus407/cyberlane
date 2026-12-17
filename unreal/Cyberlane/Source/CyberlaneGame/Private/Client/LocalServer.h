#pragma once
#include "CoreMinimal.h"

/**
 * The match server of a Windows package, started by the game itself (docs/unreal/shipping.md, section 8).
 *
 * On Linux the launcher (Build/ship/launcher/cyberlane) starts the C++ server and hands the game -CyberlaneServer. On
 * Windows the game is started by its own executable (a shortcut, Explorer, a store), so the game does it: it starts
 * <package>/Server/cyberlane-server.exe bound to 127.0.0.1 on a port the system chooses, without a window and inside
 * a job object that ends the server with the game, also when the game crashes.
 * The server writes to Saved/Logs/cyberlane-server.log and its matches to Saved/Matches. Elsewhere, and when the
 * package carries no server, Start returns an empty address and nothing changes.
 */
namespace CyberlaneLocalServer {
/**
 * The server's program beside the game, or "" (none, or not Windows). It is also the program a game in the local
 * network is hosted with (native/client/session/lan.h), which the Linux launcher names with -CyberlaneLanServer.
 * With a program found, every server this game starts reads the game's content in `ContentDir` (CL_CONTENT).
 */
FString Program(const FString& ContentDir);
/** Starts the server; returns its address (ws://127.0.0.1:<port>/ws) once it listens, or "" (none, or it failed). */
FString Start(const FString& ContentDir);
/** Ends the server now; the job would end it with the game anyway. */
void Stop();
}  // namespace CyberlaneLocalServer

#include "Client/LocalServer.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneServer, Log, All);

namespace {
HANDLE Job = nullptr;
HANDLE Process = nullptr;
FString Address;

/** The server beside the game: <package>/Server/. */
FString ServerExecutable() {
  const FString Candidate = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../Server/cyberlane-server.exe"));
  return FPaths::FileExists(Candidate) ? Candidate : FString();
}

/** The text the server wrote so far (its log is open for writing by the server: read with full sharing). */
FString ReadShared(const FString& File) {
  HANDLE H = CreateFileW(*File, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (H == INVALID_HANDLE_VALUE) return FString();
  TArray<ANSICHAR> Bytes;
  ANSICHAR Buffer[4096];
  DWORD Read = 0;
  while (ReadFile(H, Buffer, sizeof(Buffer), &Read, nullptr) && Read > 0) Bytes.Append(Buffer, static_cast<int32>(Read));
  CloseHandle(H);
  Bytes.Add('\0');
  return FString(UTF8_TO_TCHAR(Bytes.GetData()));
}
}  // namespace

FString CyberlaneLocalServer::Program(const FString& ContentDir) {
  const FString Exe = ServerExecutable();
  // The server reads the game's content where the game's own client reads it (as the Linux launcher sets it); a
  // program this game starts inherits the game's environment.
  if (!Exe.IsEmpty()) SetEnvironmentVariableW(L"CL_CONTENT", *ContentDir);
  return Exe;
}

FString CyberlaneLocalServer::Start(const FString& ContentDir) {
  if (Process) return Address;
  const FString Exe = Program(ContentDir);
  if (Exe.IsEmpty()) {
    UE_LOG(LogCyberlaneServer, Display, TEXT("CYBERLANE server: none beside the game (Server/cyberlane-server.exe); the client waits for -CyberlaneServer"));
    return FString();
  }
  const FString LogFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectLogDir() / TEXT("cyberlane-server.log"));
  const FString MatchDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Matches"));
  IFileManager::Get().MakeDirectory(*FPaths::GetPath(LogFile), true);
  IFileManager::Get().MakeDirectory(*MatchDir, true);
  SECURITY_ATTRIBUTES Inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
  HANDLE Log = CreateFileW(*LogFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &Inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (Log == INVALID_HANDLE_VALUE) {
    UE_LOG(LogCyberlaneServer, Error, TEXT("CYBERLANE server: cannot write its log %s (%u)"), *LogFile, GetLastError());
    return FString();
  }
  // Only the log is handed to the server, no other handle of the game.
  SIZE_T ListSize = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &ListSize);
  TArray<uint8> ListMemory;
  ListMemory.SetNumZeroed(static_cast<int32>(ListSize));
  LPPROC_THREAD_ATTRIBUTE_LIST List = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(ListMemory.GetData());
  InitializeProcThreadAttributeList(List, 1, 0, &ListSize);
  UpdateProcThreadAttribute(List, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &Log, sizeof(HANDLE), nullptr, nullptr);
  STARTUPINFOEXW Startup{};
  Startup.StartupInfo.cb = sizeof(Startup);
  Startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  Startup.StartupInfo.hStdOutput = Log;
  Startup.StartupInfo.hStdError = Log;
  Startup.lpAttributeList = List;
  // Port 0: the system chooses a free one, and the server names it in its first line.
  FString CommandLine = FString::Printf(TEXT("\"%s\" --port 0 --host 127.0.0.1 --log-dir \"%s\""), *Exe, *MatchDir);
  PROCESS_INFORMATION Info{};
  const FString WorkingDir = FPaths::GetPath(Exe);
  const BOOL bStarted = CreateProcessW(nullptr, CommandLine.GetCharArray().GetData(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
                                       nullptr, *WorkingDir, &Startup.StartupInfo, &Info);
  const DWORD StartError = GetLastError();
  DeleteProcThreadAttributeList(List);
  CloseHandle(Log);
  if (!bStarted) {
    UE_LOG(LogCyberlaneServer, Error, TEXT("CYBERLANE server: cannot start %s (%u)"), *Exe, StartError);
    return FString();
  }
  // The job ends the server when the game's last handle to it goes: when the game ends, however it ends.
  Job = CreateJobObjectW(nullptr, nullptr);
  if (Job) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION Limits{};
    Limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(Job, JobObjectExtendedLimitInformation, &Limits, sizeof(Limits));
    if (!AssignProcessToJobObject(Job, Info.hProcess)) UE_LOG(LogCyberlaneServer, Warning, TEXT("CYBERLANE server: not in a job (%u); it is ended at the game's end"), GetLastError());
  }
  ResumeThread(Info.hThread);
  CloseHandle(Info.hThread);
  Process = Info.hProcess;

  // Its first line names the address: "Cyberlane match server on ws://127.0.0.1:<port>/ws".
  const double Until = FPlatformTime::Seconds() + 20.0;
  while (FPlatformTime::Seconds() < Until) {
    const FString Text = ReadShared(LogFile);
    const int32 At = Text.Find(TEXT("match server on "));
    if (At != INDEX_NONE) {
      FString Line = Text.Mid(At + 16);
      int32 End = INDEX_NONE;
      if (Line.FindChar(TEXT('\n'), End)) Line.LeftInline(End);
      Address = Line.TrimStartAndEnd();
      UE_LOG(LogCyberlaneServer, Display, TEXT("CYBERLANE server: %s (process %u, log %s)"), *Address, GetProcessId(Process), *LogFile);
      return Address;
    }
    if (WaitForSingleObject(Process, 0) == WAIT_OBJECT_0) {
      DWORD Code = 0;
      GetExitCodeProcess(Process, &Code);
      UE_LOG(LogCyberlaneServer, Error, TEXT("CYBERLANE server: ended at its start (%u): %s"), Code, *Text.Left(600));
      Stop();
      return FString();
    }
    FPlatformProcess::Sleep(0.05f);
  }
  UE_LOG(LogCyberlaneServer, Error, TEXT("CYBERLANE server: named no address within 20 s (log %s)"), *LogFile);
  Stop();
  return FString();
}

void CyberlaneLocalServer::Stop() {
  if (Job) {
    TerminateJobObject(Job, 0);
    CloseHandle(Job);
    Job = nullptr;
  } else if (Process) {
    TerminateProcess(Process, 0);
  }
  if (Process) {
    CloseHandle(Process);
    Process = nullptr;
    UE_LOG(LogCyberlaneServer, Display, TEXT("CYBERLANE server: stopped"));
  }
  Address.Reset();
}

#include "Windows/HideWindowsPlatformTypes.h"

#else

FString CyberlaneLocalServer::Program(const FString&) {
  return FString();
}

FString CyberlaneLocalServer::Start(const FString&) {
  return FString();
}

void CyberlaneLocalServer::Stop() {}

#endif

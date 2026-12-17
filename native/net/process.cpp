// A child program (process.h). POSIX: fork and exec, with every inherited file closed in the child, because the game
// that starts a server holds its graphics device, its sounds and its sockets open. Windows: CreateProcess with the
// output file as the only inherited handle, without a window, inside a job that ends the child with this program.
#include "net/process.h"

#include <fstream>
#include <sstream>
#include <vector>

#include "base/fspath.h"
#include "base/host.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <tlhelp32.h>
#else
#include <cerrno>
#include <csignal>
#include <cstring>

#include <fcntl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace cl::net {

#ifndef _WIN32

namespace {

class Child : public ChildProcess {
 public:
  Child(pid_t pid, std::string outputFile) : pid_(pid), outputFile_(std::move(outputFile)) {}
  ~Child() override {
    if (!running()) return;
    kill(pid_, SIGTERM);
    // Half a second to end by itself; then it is ended.
    for (int i = 0; i < 50 && running(); i++) usleep(10000);
    if (running()) {
      kill(pid_, SIGKILL);
      int status = 0;
      waitpid(pid_, &status, 0);
      ended_ = true;
    }
  }
  Child(const Child&) = delete;
  Child& operator=(const Child&) = delete;

  bool running() override {
    if (ended_) return false;
    int status = 0;
    const pid_t r = waitpid(pid_, &status, WNOHANG);
    if (r == pid_ || (r < 0 && errno == ECHILD)) ended_ = true;
    return !ended_;
  }

  void stop() override {
    if (running()) kill(pid_, SIGTERM);
  }

  std::string output() override {
    std::ifstream in(outputFile_);
    if (!in) return "";
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
  }

 private:
  pid_t pid_;
  std::string outputFile_;
  bool ended_ = false;
};

}  // namespace

base::Ref<ChildProcess> startProcess(const std::string& program, base::Array<std::string> args, const std::string& outputFile) {
  if (access(program.c_str(), X_OK) != 0) base::fail("cannot start " + program + ": " + std::strerror(errno));
  // Everything the child needs is made before the fork: between fork and exec only calls that are safe there.
  std::vector<std::string> words;
  words.push_back(program);
  for (const auto& a : args) words.push_back(a);
  std::vector<char*> argv;
  for (auto& w : words) argv.push_back(w.data());
  argv.push_back(nullptr);
  const int out = open(outputFile.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  if (out < 0) base::fail("cannot write " + outputFile + ": " + std::strerror(errno));
  const int in = open("/dev/null", O_RDONLY | O_CLOEXEC);
  rlimit limit{};
  long highest = 65536;
  if (getrlimit(RLIMIT_NOFILE, &limit) == 0 && limit.rlim_cur != RLIM_INFINITY && static_cast<long>(limit.rlim_cur) < highest)
    highest = static_cast<long>(limit.rlim_cur);

  const pid_t pid = fork();
  if (pid < 0) {
    const std::string why = std::strerror(errno);
    close(out);
    if (in >= 0) close(in);
    base::fail("cannot start " + program + ": " + why);
  }
  if (pid == 0) {
    if (in >= 0) dup2(in, 0);
    dup2(out, 1);
    dup2(out, 2);
#ifdef SYS_close_range
    if (syscall(SYS_close_range, 3U, ~0U, 0U) != 0)
#endif
    {
      for (long fd = 3; fd < highest; fd++) close(static_cast<int>(fd));
    }
    // The parent may have blocked or ignored signals; the child starts with the defaults.
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, nullptr);
    signal(SIGTERM, SIG_DFL);
    signal(SIGINT, SIG_DFL);
    signal(SIGPIPE, SIG_DFL);
    execv(words[0].c_str(), argv.data());
    _exit(127);
  }
  close(out);
  if (in >= 0) close(in);
  return base::create<Child>(pid, outputFile);
}

double parentProcess() {
  return static_cast<double>(getppid());
}

#else

namespace {

std::wstring wide(const std::string& utf8) {
  return base::fsPath(utf8).wstring();
}

/** One word of a command line as CreateProcess and the C runtime's argv read it (quotes, and backslashes before them). */
std::wstring quoted(const std::wstring& word) {
  if (!word.empty() && word.find_first_of(L" \t\"") == std::wstring::npos) return word;
  std::wstring out = L"\"";
  std::size_t slashes = 0;
  for (const wchar_t c : word) {
    if (c == L'\\') {
      slashes++;
      out.push_back(c);
    } else if (c == L'"') {
      // The backslashes before a quote are doubled, and the quote takes one of its own.
      out.append(slashes + 1, L'\\');
      out.push_back(c);
      slashes = 0;
    } else {
      out.push_back(c);
      slashes = 0;
    }
  }
  // So are the backslashes before the closing quote.
  out.append(slashes, L'\\');
  out.push_back(L'"');
  return out;
}

class Child : public ChildProcess {
 public:
  Child(HANDLE process, HANDLE job, std::string outputFile) : process_(process), job_(job), outputFile_(std::move(outputFile)) {}
  ~Child() override {
    // Asked first, with half a second to end by itself; then it is ended.
    stop();
    WaitForSingleObject(process_, 500);
    end();
    // Closing the job ends whatever of it still runs (JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE).
    if (job_ != nullptr) CloseHandle(job_);
    CloseHandle(process_);
  }
  Child(const Child&) = delete;
  Child& operator=(const Child&) = delete;

  bool running() override { return WaitForSingleObject(process_, 0) == WAIT_TIMEOUT; }

  // A program without a console takes no signal on Windows. A program of ours waits for an event named after its
  // process (net/loop.cpp, onInterrupt) and stops as it does on SIGTERM: a match server tells its guests that the
  // host ended the game. A program without that event is ended.
  void stop() override {
    if (!running()) return;
    const std::wstring name = L"Local\\cyberlane-stop-" + std::to_wstring(GetProcessId(process_));
    const HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name.c_str());
    if (event == nullptr) {
      end();
      return;
    }
    SetEvent(event);
    CloseHandle(event);
  }

  std::string output() override {
    // The child holds the file open for writing: read with full sharing.
    const HANDLE in = CreateFileW(wide(outputFile_).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (in == INVALID_HANDLE_VALUE) return "";
    std::string text;
    char buffer[4096];
    DWORD read = 0;
    while (ReadFile(in, buffer, sizeof buffer, &read, nullptr) != 0 && read > 0) text.append(buffer, read);
    CloseHandle(in);
    return text;
  }

 private:
  void end() {
    if (!running()) return;
    if (job_ != nullptr) {
      TerminateJobObject(job_, 0);
    } else {
      TerminateProcess(process_, 0);
    }
    WaitForSingleObject(process_, 2000);
  }

  HANDLE process_;
  HANDLE job_;
  std::string outputFile_;
};

}  // namespace

base::Ref<ChildProcess> startProcess(const std::string& program, base::Array<std::string> args, const std::string& outputFile) {
  const std::wstring exe = wide(program);
  if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) base::fail("cannot start " + program + ": no such program");
  std::wstring command = quoted(exe);
  for (const auto& a : args) command += L" " + quoted(wide(a));

  SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
  const HANDLE out = CreateFileW(wide(outputFile).c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &inherit,
                                 CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (out == INVALID_HANDLE_VALUE) base::fail("cannot write " + outputFile + " (error " + std::to_string(GetLastError()) + ")");
  // Only the output file is handed to the child, no other handle of this program.
  SIZE_T listSize = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &listSize);
  std::vector<unsigned char> listMemory(listSize);
  const auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(listMemory.data());
  InitializeProcThreadAttributeList(list, 1, 0, &listSize);
  HANDLE handles[1] = {out};
  UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof handles, nullptr, nullptr);
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof startup;
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdOutput = out;
  startup.StartupInfo.hStdError = out;
  startup.lpAttributeList = list;
  PROCESS_INFORMATION info{};
  // Suspended until it is in its job, so that nothing of it runs outside.
  const BOOL started =
      CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr,
                     nullptr, &startup.StartupInfo, &info);
  const DWORD why = GetLastError();
  DeleteProcThreadAttributeList(list);
  CloseHandle(out);
  if (started == 0) base::fail("cannot start " + program + " (error " + std::to_string(why) + ")");
  // The job ends the child when this program's handle to it goes: when this program ends, however it ends.
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  if (job != nullptr) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
    if (AssignProcessToJobObject(job, info.hProcess) == 0) {
      CloseHandle(job);
      job = nullptr;
    }
  }
  ResumeThread(info.hThread);
  CloseHandle(info.hThread);
  return base::create<Child>(info.hProcess, job, outputFile);
}

double parentProcess() {
  // Windows hands an orphan to nobody and may give the parent's number to a new process: the parent is found once
  // and held open, and the answer turns to 0 when it has ended.
  static const DWORD parentId = [] {
    DWORD found = 0;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return found;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof entry;
    const DWORD self = GetCurrentProcessId();
    if (Process32FirstW(snapshot, &entry) != 0) {
      do {
        if (entry.th32ProcessID == self) {
          found = entry.th32ParentProcessID;
          break;
        }
      } while (Process32NextW(snapshot, &entry) != 0);
    }
    CloseHandle(snapshot);
    return found;
  }();
  static const HANDLE parent = parentId != 0 ? OpenProcess(SYNCHRONIZE, FALSE, parentId) : nullptr;
  if (parent == nullptr) return 0;
  return WaitForSingleObject(parent, 0) == WAIT_TIMEOUT ? static_cast<double>(parentId) : 0;
}

#endif

}  // namespace cl::net

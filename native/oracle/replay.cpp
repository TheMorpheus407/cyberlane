// The replayer: feeds a recording to a core and stops at the first thing that differs.
//
// It walks the recording line by line in the order the recorder wrote it (README.md, "The recording"), does to the
// core what the recorder did to the TypeScript game, and compares after every step: the state hash after every tick,
// the hash of every view at every window boundary, the hash of the window's events, the end. With --players the
// seats' players are made from the header and their answers are compared with the recorded commands.
//
// At the first difference it says what differs and where, writes what the core produced to the dump folder, and
// hands both to the explainer (port/oracle/explain.ts), which plays the TypeScript game to the same point and names
// the first field that differs and the code that wrote it.
//
// Exit codes: 0 identical, 3 diverged, 1 usage or a broken recording, 2 the core threw.
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

#include "core.h"

namespace cl::oracle {
namespace {

struct Options {
  std::string recording;
  bool players = false;
  bool stream = false;
  bool explain = true;
  bool quiet = false;
  int64_t until = -1;
  std::string dump;
  std::string repo;
};

/** Lines of a recording from a file, from standard input ("-"), or through xz for a name that ends in ".xz". */
class Lines {
 public:
  explicit Lines(const std::string& path) {
    if (path == "-") {
      in_ = stdin;
    } else if (path.size() > 3 && path.compare(path.size() - 3, 3, ".xz") == 0) {
#ifdef _WIN32
      // cmd.exe: double quotes; xz is Git for Windows' (usr\\bin on PATH); binary, so that no byte is translated.
      in_ = _popen(("xz -dc \"" + path + "\"").c_str(), "rb");
#else
      std::string quoted = "'";
      for (const char c : path) quoted += c == '\'' ? std::string("'\\''") : std::string(1, c);
      quoted += "'";
      in_ = popen(("xz -dc " + quoted).c_str(), "r");
#endif
      pipe_ = true;
    } else {
      in_ = std::fopen(path.c_str(), "rb");
    }
    if (in_ == nullptr) throw std::runtime_error("cannot open " + path);
  }
  ~Lines() {
#ifdef _WIN32
    if (pipe_) _pclose(in_);
#else
    if (pipe_) pclose(in_);
#endif
    else if (in_ != stdin)
      std::fclose(in_);
    std::free(buf_);
  }
  Lines(const Lines&) = delete;
  Lines& operator=(const Lines&) = delete;

  bool next(std::string_view& line) {
#ifdef _WIN32
    // No getline in the C library of Windows: the line is read in pieces into the buffer.
    size_t len = 0;
    for (;;) {
      if (cap_ - len < 2) {
        cap_ = cap_ == 0 ? 65536 : cap_ * 2;
        buf_ = static_cast<char*>(std::realloc(buf_, cap_));
        if (buf_ == nullptr) throw std::runtime_error("out of memory reading a line");
      }
      if (std::fgets(buf_ + len, static_cast<int>(cap_ - len), in_) == nullptr) break;
      len += std::strlen(buf_ + len);
      if (len > 0 && buf_[len - 1] == '\n') break;
    }
    if (len == 0) return false;
    if (len > 0 && buf_[len - 1] == '\n') len--;
    if (len > 0 && buf_[len - 1] == '\r') len--;
#else
    const ssize_t n = getline(&buf_, &cap_, in_);
    if (n < 0) return false;
    size_t len = static_cast<size_t>(n);
    if (len > 0 && buf_[len - 1] == '\n') len--;
#endif
    number_++;
    line = std::string_view(buf_, len);
    return true;
  }
  int64_t number() const { return number_; }

 private:
  FILE* in_ = nullptr;
  bool pipe_ = false;
  char* buf_ = nullptr;
  size_t cap_ = 0;
  int64_t number_ = 0;
};

/** The recording itself is wrong (not what the core did). */
struct BadRecording : std::runtime_error {
  using std::runtime_error::runtime_error;
};

/** The next word of a line (up to a space), removed from it. */
std::string_view word(std::string_view& rest) {
  const size_t sp = rest.find(' ');
  const std::string_view w = rest.substr(0, sp);
  rest = sp == std::string_view::npos ? std::string_view() : rest.substr(sp + 1);
  return w;
}

int64_t integer(std::string_view text) {
  if (text.empty() || text.find_first_not_of("-0123456789") != std::string_view::npos)
    throw BadRecording("a number is missing or malformed: \"" + std::string(text) + "\"");
  return std::stoll(std::string(text));
}

std::string clock(int64_t tick, double tickRate) {
  const double s = static_cast<double>(tick) / tickRate;
  char buf[40];
  std::snprintf(buf, sizeof buf, "%d:%04.1f", static_cast<int>(s) / 60, s - 60 * (static_cast<int>(s) / 60));
  return buf;
}

std::string findRepo(const std::string& given) {
  namespace fs = std::filesystem;
  if (!given.empty()) return given;
  if (const char* env = std::getenv("CYBERLANE_REPO")) return env;
  std::error_code ec;
  for (fs::path dir = fs::current_path(ec); !dir.empty(); dir = dir.parent_path()) {
    if (fs::exists(dir / "port" / "oracle" / "explain.ts", ec)) return dir.string();
    if (dir == dir.root_path()) break;
  }
  return "";
}

std::string shellQuote(const std::string& s) {
#ifdef _WIN32
  return "\"" + s + "\"";
#else
  std::string out = "'";
  for (const char c : s) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
  return out + "'";
#endif
}

class Replay {
 public:
  Replay(const Options& options, const char* coreName, CoreFactory factory) : options_(options), coreName_(coreName), factory_(factory) {}

  int run() {
    Lines lines(options_.recording);
    std::string_view line;
    if (!lines.next(line) || line != "cyberlane-recording 1") return broken(lines, "the first line is not \"cyberlane-recording 1\"");
    if (!lines.next(line) || line.substr(0, 2) != "H ") return broken(lines, "the header is missing");
    const Value header = parseJson(line.substr(2));
    name_ = header.stringAt("name", "?");
    tickRate_ = header.numberAt("tickRate", 30);
    if (header.stringAt("core", "") != coreName_) {
      std::cerr << "this replayer checks the core \"" << coreName_ << "\"; the recording is of \"" << header.stringAt("core", "") << "\"\n";
      return 1;
    }
    core_ = factory_(header);
    if (options_.players) {
      const Value* specs = header.find("players");
      for (int seat = 0; seat < core_->seats(); seat++) {
        const bool have = specs != nullptr && static_cast<size_t>(seat) < specs->items().size();
        players_.push_back(have ? core_->player(seat, specs->items()[static_cast<size_t>(seat)]) : nullptr);
        if (players_.back() != nullptr) made_++;
      }
    }
    answers_.resize(static_cast<size_t>(core_->seats()));
    answered_.assign(static_cast<size_t>(core_->seats()), 0);
    has_.assign(static_cast<size_t>(core_->seats()), false);
    late_.assign(static_cast<size_t>(core_->seats()), false);
    if (const Value* specs = header.find("players")) {
      for (size_t s = 0; s < specs->items().size() && s < late_.size(); s++) late_[s] = specs->items()[s].numberAt("late", 0) > 0;
    }

    bool ended = false;
    while (!ended && lines.next(line)) {
      if (line.empty()) continue;
      const char tag = line[0];
      std::string_view rest = line.size() > 2 ? line.substr(2) : std::string_view();
      int result = 0;
      switch (tag) {
        case 'I':
          result = initial(rest);
          break;
        case 'W':
          result = boundary(rest);
          break;
        case 'E':
          result = events(rest);
          break;
        case 'V':
          result = view(rest);
          break;
        case 'S':
          result = submit(rest);
          break;
        case 'T':
          result = tick(rest);
          break;
        case 'X':
          result = end(rest);
          ended = true;
          break;
        default:
          return broken(lines, "unknown line");
      }
      if (result != 0) return result;
      lineNumber_ = lines.number();
      if (options_.until >= 0 && core_->tick() >= options_.until) {
        if (!options_.quiet) std::cout << name_ << ": identical up to tick " << core_->tick() << " (stopped there as asked)\n";
        return 0;
      }
    }
    if (!ended) return broken(lines, "the recording has no end (X) line: it was cut off");
    if (!options_.quiet) {
      std::cout << name_ << ": identical. " << ticks_ << " ticks, " << views_ << " views, " << boundaries_ << " windows of events";
      if (options_.players) std::cout << ", " << compared_ << " answers of " << made_ << " players";
      std::cout << ", final hash " << core_->hash() << "\n";
    }
    return 0;
  }

 private:
  const Options& options_;
  const char* coreName_;
  CoreFactory factory_;
  std::unique_ptr<Core> core_;
  std::vector<std::unique_ptr<Player>> players_;
  /** Per seat: what its player answered at this boundary, how many of them the recording has confirmed, and whether it was asked. */
  std::vector<std::vector<Value>> answers_;
  std::vector<size_t> answered_;
  std::vector<bool> has_;
  /** Seats whose commands arrive inside the window (the header's "late"). */
  std::vector<bool> late_;
  std::string name_;
  double tickRate_ = 30;
  int64_t window_ = 0;
  int64_t boundaryTick_ = 0;
  int64_t ticks_ = 0;
  int64_t views_ = 0;
  int64_t boundaries_ = 0;
  int64_t compared_ = 0;
  int made_ = 0;
  int64_t lineNumber_ = 2;

 public:
  /** The last line of the recording that was replayed without a complaint. */
  int64_t lineNumber() const { return lineNumber_; }

 private:
  int broken(const Lines& lines, const std::string& what) const {
    std::cerr << options_.recording << ":" << lines.number() << ": " << what << "\n";
    return 1;
  }

  std::string dumpFile(const std::string& name, const std::string& content) const {
    namespace fs = std::filesystem;
    fs::path dir = options_.dump.empty() ? fs::temp_directory_path() / ("cyberlane-oracle-" + std::to_string(getpid())) : fs::path(options_.dump);
    fs::create_directories(dir);
    const fs::path file = dir / name;
    std::ofstream out(file, std::ios::binary);
    out << content;
    return file.string();
  }

  /** Prints where the match stands and runs the explainer on what was dumped. Always returns 3. */
  int diverged(const std::string& what, const std::string& detail, const std::string& explainArgs) const {
    std::cout << name_ << ": DIVERGED at tick " << core_->tick() << " (" << clock(core_->tick(), tickRate_) << ", window " << window_ << "): " << what
              << "\n"
              << detail;
    std::cout.flush();
    if (!options_.explain) return 3;
    const std::string repo = findRepo(options_.repo);
    if (repo.empty()) {
      std::cout << "  (no explanation: port/oracle/explain.ts was not found above the working directory; give --repo)\n";
      return 3;
    }
    if (options_.recording == "-") {
      std::cout << "  (no explanation: the recording came from standard input, the explainer needs its file)\n";
      return 3;
    }
    const std::string cmd =
        "node " + shellQuote(repo + "/port/oracle/explain.ts") + " --recording " + shellQuote(options_.recording) + " " + explainArgs;
    const int rc = std::system(cmd.c_str());
    if (rc != 0) std::cout << "  (the explainer failed; run it by hand: " << cmd << ")\n";
    return 3;
  }

  int initial(std::string_view rest) {
    const std::string expected(word(rest));
    const std::string actual = core_->hash();
    if (actual == expected) return 0;
    return stateDiverged("the world as it was created (before the first tick)", expected, actual);
  }

  int stateDiverged(const std::string& what, const std::string& expected, const std::string& actual) {
    std::string words;
    for (const uint32_t w : core_->hashWords()) {
      char buf[12];
      std::snprintf(buf, sizeof buf, "%08x\n", w);
      words += buf;
    }
    const std::string file = dumpFile("tick-" + std::to_string(core_->tick()) + ".words", words);
    return diverged(what, "  state hash expected " + expected + ", got " + actual + "\n  the words of the hash as this core fed them: " + file + "\n",
                    "--tick " + std::to_string(core_->tick()) + " --words " + shellQuote(file));
  }

  int boundary(std::string_view rest) {
    const int unanswered = checkAnswersComplete();
    if (unanswered != 0) return unanswered;
    window_ = integer(word(rest));
    boundaryTick_ = integer(word(rest));
    for (size_t i = 0; i < has_.size(); i++) has_[i] = false;
    if (core_->tick() != boundaryTick_) {
      return diverged("the tick counter",
                      "  the recording is at tick " + std::to_string(boundaryTick_) + ", the core at " + std::to_string(core_->tick()) + "\n",
                      "--tick " + std::to_string(core_->tick()));
    }
    return 0;
  }

  int events(std::string_view rest) {
    const int64_t count = integer(word(rest));
    const std::string expected(word(rest));
    const std::string text = core_->events();
    const Value actual = parseJson(text);
    boundaries_++;
    if (actual.type() == Value::Type::Array && static_cast<int64_t>(actual.items().size()) == count && valueHash(actual) == expected) return 0;
    const std::string file = dumpFile("events-" + std::to_string(boundaryTick_) + ".json", text);
    return diverged("the events of the window that ended here",
                    "  expected " + std::to_string(count) + " events with hash " + expected + ", got " + std::to_string(actual.items().size()) +
                        " with hash " + valueHash(actual) + "\n  the events of this core: " + file + "\n",
                    "--boundary " + std::to_string(boundaryTick_) + " --events " + shellQuote(file));
  }

  int view(std::string_view rest) {
    const int seat = static_cast<int>(integer(word(rest)));
    const std::string expected(word(rest));
    if (seat < 0 || seat >= core_->seats()) throw BadRecording("the recording names seat " + std::to_string(seat));
    const std::string text = core_->view(seat);
    const Value actual = parseJson(text);
    views_++;
    const std::string got = valueHash(actual);
    if (got != expected) {
      const std::string file = dumpFile("view-" + std::to_string(boundaryTick_) + "-seat" + std::to_string(seat) + ".json", text);
      return diverged("the view of seat " + std::to_string(seat),
                      "  view hash expected " + expected + ", got " + got + "\n  the view of this core: " + file + "\n",
                      "--boundary " + std::to_string(boundaryTick_) + " --seat " + std::to_string(seat) + " --view " + shellQuote(file));
    }
    const auto s = static_cast<size_t>(seat);
    if (options_.players && players_[s] != nullptr) {
      const Value answer = parseJson(players_[s]->onWindow(text));
      if (answer.type() != Value::Type::Array) throw std::runtime_error("a player answered with something that is not a list");
      answers_[s] = answer.items();
      answered_[s] = 0;
      has_[s] = true;
    }
    return 0;
  }

  int answersDiverged(int seat, const std::string& what) {
    const auto s = static_cast<size_t>(seat);
    const std::string text = writeJson(Value::array(answers_[s]));
    const std::string file = dumpFile("commands-" + std::to_string(boundaryTick_) + "-seat" + std::to_string(seat) + ".json", text);
    return diverged("the commands of the player on seat " + std::to_string(seat),
                    "  " + what + "\n  what this player answered: " + text.substr(0, 400) + "\n",
                    "--boundary " + std::to_string(boundaryTick_) + " --seat " + std::to_string(seat) + " --commands " + shellQuote(file));
  }

  /** Before the match moves on: a player that answered more than the recording holds is wrong too. */
  int checkAnswersComplete(bool alsoLate = true) {
    for (size_t s = 0; s < has_.size(); s++) {
      if (late_[s] && !alsoLate) continue;
      if (has_[s] && answered_[s] < answers_[s].size()) {
        has_[s] = false;
        return answersDiverged(static_cast<int>(s), "the recording has " + std::to_string(answered_[s]) + " commands here, the player answered " +
                                                        std::to_string(answers_[s].size()));
      }
    }
    return 0;
  }

  int submit(std::string_view rest) {
    const int seat = static_cast<int>(integer(word(rest)));
    if (seat < 0 || seat >= core_->seats()) throw BadRecording("the recording names seat " + std::to_string(seat));
    const auto s = static_cast<size_t>(seat);
    if (has_[s]) {
      const Value expected = parseJson(rest);
      if (answered_[s] >= answers_[s].size()) {
        return answersDiverged(seat, "the recording has more commands here than the player answered (" + std::to_string(answers_[s].size()) +
                                         "); the next recorded one is " + std::string(rest.substr(0, 300)));
      }
      const Difference d = firstDifference(expected, answers_[s][answered_[s]]);
      if (d.differs)
        return answersDiverged(
            seat, "command " + std::to_string(answered_[s]) + " differs at " + d.path + ": expected " + d.expected + ", got " + d.actual);
      answered_[s]++;
      compared_++;
    }
    core_->submit(seat, rest);
    return 0;
  }

  int tick(std::string_view rest) {
    // A seat whose commands arrive late has its S lines after the window's T lines; its answers are closed at the
    // next boundary. Every other seat has answered in full before the first tick of the window.
    const int unanswered = checkAnswersComplete(false);
    if (unanswered != 0) return unanswered;
    for (size_t i = 0; i < has_.size(); i++) has_[i] = has_[i] && late_[i];
    core_->step();
    ticks_++;
    const std::string expected(word(rest));
    const std::string actual = core_->hash();
    if (actual == expected) return 0;
    return stateDiverged("the state after this tick", expected, actual);
  }

  int end(std::string_view rest) {
    const int64_t tick = integer(word(rest));
    const std::string hash(word(rest));
    const std::string winner(word(rest));
    const int unanswered = checkAnswersComplete();
    if (unanswered != 0) return unanswered;
    const std::string got = core_->winner().empty() ? "-" : core_->winner();
    if (core_->tick() != tick || got != winner) {
      return diverged("the end of the match",
                      "  expected the end at tick " + std::to_string(tick) + " with winner " + winner + ", the core is at tick " +
                          std::to_string(core_->tick()) + " with winner " + got + "\n",
                      "--tick " + std::to_string(core_->tick()));
    }
    const std::string actual = core_->hash();
    if (actual != hash) return stateDiverged("the final state", hash, actual);
    return 0;
  }
};

/**
 * A stream: one seat's whole views and what its player did with them (README.md, "Streams"). The player is made
 * from the stream's header and fed view after view; its answers must be the recorded commands. This checks a bot or
 * a script package without the rules core having to be right first: the views come from the file.
 */
int replayStream(const Options& options, const char* coreName, CoreFactory factory) {
  Lines lines(options.recording);
  std::string_view line;
  if (!lines.next(line)) throw BadRecording("the stream is empty");
  const Value head = parseJson(line);
  const Value* header = head.find("header");
  if (head.numberAt("stream", 0) != 1 || header == nullptr) throw BadRecording("the first line is not the header of a stream");
  if (header->stringAt("core", "") != coreName) {
    std::cerr << "this replayer checks the core \"" << coreName << "\"; the stream is of \"" << header->stringAt("core", "") << "\"\n";
    return 1;
  }
  const int seat = static_cast<int>(head.numberAt("seat", -1));
  const Value* specs = header->find("players");
  if (specs == nullptr || seat < 0 || static_cast<size_t>(seat) >= specs->items().size())
    throw BadRecording("the stream's header does not describe its seat");
  const Value& spec = specs->items()[static_cast<size_t>(seat)];
  const std::unique_ptr<Core> core = factory(*header);
  const std::unique_ptr<Player> player = core->player(seat, spec);
  const std::string who = head.stringAt("recording", "?") + " seat " + std::to_string(seat) + " (" + spec.stringAt("type", "?") + ")";
  if (player == nullptr) {
    std::cerr << who << ": this core cannot make that player\n";
    return 1;
  }
  int64_t windows = 0;
  int64_t commands = 0;
  while (lines.next(line)) {
    if (line.empty()) continue;
    const Value entry = parseJson(line);
    const Value* view = entry.find("view");
    const Value* expected = entry.find("commands");
    if (view == nullptr || expected == nullptr) throw BadRecording("a line of the stream has no view or no commands");
    if (const Value* delivered = entry.find("delivered")) {
      for (const Value& event : delivered->items()) player->deliver(writeJson(event));
    }
    const Value actual = parseJson(player->onWindow(writeJson(*view)));
    const Difference d = firstDifference(*expected, actual);
    if (d.differs) {
      const auto w = static_cast<int64_t>(entry.numberAt("w", 0));
      const auto tick = static_cast<int64_t>(entry.numberAt("tick", 0));
      std::cout << who << ": DIVERGED at window " << w << " (tick " << tick << ", " << clock(tick, header->numberAt("tickRate", 30))
                << "): the player's commands\n"
                << "  first difference at " << d.path << ": expected " << d.expected << ", got " << d.actual << "\n"
                << "  recorded: " << writeJson(*expected).substr(0, 600) << "\n"
                << "  answered: " << writeJson(actual).substr(0, 600) << "\n"
                << "  the view it answered is line " << lines.number() << " of " << options.recording << "\n";
      return 3;
    }
    windows++;
    commands += static_cast<int64_t>(expected->items().size());
  }
  if (!options.quiet) std::cout << who << ": identical. " << windows << " windows, " << commands << " commands\n";
  return 0;
}

void usage() {
  std::cerr << "usage: replay <recording | recording.xz | -> [--players] [--until TICK] [--dump DIR] [--repo DIR] [--no-explain] [--quiet]\n"
               "       replay --stream <stream.jsonl | stream.jsonl.xz>\n"
               "  --stream      replay one seat's stream: its recorded views in, its player's commands compared\n"
               "  --players     also make the seats' players from the header and compare their answers with the recorded commands\n"
               "  --until TICK  stop after this tick (identical so far counts as success)\n"
               "  --dump DIR    where to write what the core produced at a divergence (default: a folder under the temp folder)\n"
               "  --repo DIR    the repository, to find port/oracle/explain.ts (default: CYBERLANE_REPO, else searched upwards)\n"
               "  --no-explain  only report the divergence, do not run the explainer\n"
               "exit codes: 0 identical, 3 diverged, 1 usage or a broken recording, 2 the core threw\n";
}

}  // namespace

int replayMain(int argc, char** argv, const char* coreName, CoreFactory factory) {
  Options options;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    const auto value = [&]() -> std::string {
      if (i + 1 >= argc) {
        usage();
        std::exit(1);
      }
      return argv[++i];
    };
    if (a == "--players")
      options.players = true;
    else if (a == "--stream")
      options.stream = true;
    else if (a == "--no-explain")
      options.explain = false;
    else if (a == "--quiet")
      options.quiet = true;
    else if (a == "--until")
      options.until = std::stoll(value());
    else if (a == "--dump")
      options.dump = value();
    else if (a == "--repo")
      options.repo = value();
    else if (a.size() > 1 && a[0] == '-') {
      usage();
      return 1;
    } else if (options.recording.empty())
      options.recording = a;
    else {
      usage();
      return 1;
    }
  }
  if (options.recording.empty()) {
    usage();
    return 1;
  }
  Replay replay(options, coreName, factory);
  try {
    if (options.stream) return replayStream(options, coreName, factory);
    return replay.run();
  } catch (const BadRecording& e) {
    std::cerr << options.recording << ": after line " << replay.lineNumber() << ": " << e.what() << "\n";
    return 1;
  } catch (const std::exception& e) {
    std::cerr << options.recording << ": " << e.what() << "\n";
    return 2;
  }
}

}  // namespace cl::oracle

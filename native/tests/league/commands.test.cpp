// The league's program: every command says how it is used, with a command line that can be copied, and a match without
// a destination lands in the build folder.
#include <filesystem>

#include "base/host.h"
#include "base/test.h"
#include "league/cli/commands.h"

namespace cl::league {

/** What the league was started with before it was this program. */
static void namesNoOldRunner(const std::string& command, const std::string& text) {
  for (const auto& old : base::Array<std::string>{"npm ", "node ", "packages", ".ts"})
    test::ok(!base::includes(text, old), base::cat(command, " still names \"", old, "\": ", text));
}

CL_TEST("cl-league: --help of every command prints its usage and starts nothing") {
  for (const auto& command : leagueCommands()) {
    for (const auto& flag : base::Array<std::string>{"--help", "-h"}) {
      const double started = base::nowMs();
      test::equal(runLeague({command, flag}), 0, base::cat(command, " ", flag));
      test::ok(base::nowMs() - started < test::timeLimit(5000), base::cat(command, " ", flag, " only prints"));
    }
    // These two print a longer usage of their own.
    if (command == "scripts" || command == "hunt") continue;
    const auto usage = leagueUsage(command);
    test::ok(base::startsWith(usage, base::cat("usage: cl-league ", command)), base::cat(command, ": ", usage));
    namesNoOldRunner(command, usage);
  }
}

CL_TEST("cl-league: no command or an unknown one is an error, help is not") {
  test::equal(runLeague({}), 1);
  test::equal(runLeague({"no-such-command"}), 1);
  test::equal(runLeague({"--help"}), 0);
  test::equal(leagueUsage("no-such-command"), "");
}

CL_TEST("cl-league: arguments that are missing or wrong are an error of every command that has some") {
  const base::Array<base::Array<std::string>> wrong = {
      {"match", "--seed", "x"},
      {"match", "--map", "no-such-map"},
      {"replay"},
      {"batch", "--seeds", "x"},
      {"compare", "--seeds", "3-1"},
      {"scripts", "no-such-task"},
      {"scripts", "duel"},
      {"objectives"},
      {"dose"},
      {"dose", "--objective", "nothing"},
      {"yardstick"},
      {"anatomy"},
      {"search"},
      {"hunt", "--blocks", "no.such.block"},
      {"orders"},
      {"meta"},
      {"fit"},
      {"feel"},
      {"calibrate"},
      {"evaluate"},
      {"explain", "--build", "no-such-build"},
      {"genomes", "--count", "x"},
      {"rates", "--seeds", "x"},
  };
  for (const auto& arguments : wrong) test::equal(runLeague(arguments), 1, arguments.join(" "));
}

CL_TEST("cl-league match: without --out the log lands in the build folder") {
  const std::string stem = base::repoPath("native/out/league/matches/backstreet-1v1-seed987654");
  const auto files = base::Array<std::string>{stem + ".log.jsonl", stem + ".summary.json"};
  const auto clean = [&] {
    for (const auto& file : files) {
      std::error_code ignored;
      std::filesystem::remove(file, ignored);
    }
  };
  clean();
  // One minute ends no match: exit code 2, and the log is written all the same.
  test::equal(runLeague({"match", "--map", "backstreet", "--mode", "1v1", "--seed", "987654", "--max-minutes", "1"}), 2);
  for (const auto& file : files) test::ok(base::fileExists(file), file);
  test::equal(runLeague({"replay", files[0]}), 0, "and can be replayed from there");
  clean();
}

}  // namespace cl::league

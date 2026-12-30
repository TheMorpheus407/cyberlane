// The league's program: `cl-league <command> [arguments]`. Written for the port. In TypeScript every command was a
// file started with node (`node packages/league/src/cli/search.ts ...`, `npm run search -- ...`); here they are one
// program, and what each file's last statement did (start `main`, print an error, set the exit code) is done once.
// The command names are those of package.json, plus the files of cli/ that had no script there.
#include "league/cli/commands.h"

// The one place the program meets the C runtime (exempt from the pattern rules).
int main(int argc, char** argv) {
  const cl::base::Array<std::string> arguments{};
  for (int i = 1; i < argc; i++) arguments.push(std::string(argv[i]));
  return static_cast<int>(cl::league::runLeague(arguments));
}

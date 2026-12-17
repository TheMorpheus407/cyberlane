// Minimal command line parsing: --name value pairs and bare flags.

#include "league/args.h"

namespace cl::league {

static base::Set<std::string> FLAGS();

// Options that never take a value.
static base::Set<std::string> FLAGS() {
  static thread_local const auto value =
      base::Set<std::string>::from(base::Array<std::string>{"no-log", "verify", "markdown", "check", "verbose", "district", "augments", "dodging",
                                                            "help", "no-confirm", "alone", "off", "write", "script-play", "table-only"});
  return value;
}

base::Ref<Args> parseArgs(base::Array<std::string> argv) {
  const base::Record<std::string> options{};
  const base::Array<std::string> positional{};
  for (double i = 0; i < argv.length(); i++) {
    const std::string a = argv[i];
    if (base::startsWith(a, "--")) {
      const double eq = base::indexOf(a, "=");
      if (eq > 0) {
        options.set(base::slice(a, 2, eq), base::slice(a, eq + 1));
      } else if (!FLAGS().has(base::slice(a, 2)) && i + 1 < argv.length() && !base::startsWith(argv[i + 1], "--")) {
        options.set(base::slice(a, 2), argv[++i]);
      } else {
        options.set(base::slice(a, 2), "true");
      }
    } else {
      positional.push(a);
    }
  }
  return base::make<Args>({.options = options, .positional = positional});
}

double intOption(base::Ref<Args> args, std::string name, double fallback) {
  const auto raw = args->options.get(name);
  if (!raw.has()) return fallback;
  const double n = base::toNumber(*raw);
  if (!base::isInteger(n)) throw base::Error(base::cat("--", name, " must be an integer, got \"", *raw, "\""));
  return n;
}

/** "1-10", "3", or "1,4,9" to a list of seeds. */
base::Array<double> seedList(std::string spec) {
  const base::Array<double> out{};
  for (const auto& part : base::split(spec, ",")) {
    const auto range = base::split(part, "-");
    const double from = base::toNumber(range[0]);
    const double to = range.length() > 1 ? base::toNumber(range[1]) : from;
    if (!base::isInteger(from) || !base::isInteger(to) || to < from) throw base::Error(base::cat("invalid seed list \"", spec, "\""));
    for (double s = from; s <= to; s++) out.push(s);
  }
  return out;
}

}  // namespace cl::league

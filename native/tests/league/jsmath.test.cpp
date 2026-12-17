// The math functions of JavaScript the league uses, held to V8's bits. Written for the port (no TypeScript original).
//
// native/tests/league/vectors/jsmath.txt is written by `node port/league/vectors.ts` from the JavaScript form of the
// same algorithms (port/league/jsmath.ts), which agrees with a standard build of Node on every argument tried
// (`node port/league/vectors.ts --check`). A line is `<function> <argument> <result>`, numbers as JavaScript writes
// them, so that reading them back gives the same bits.
#include "base/test.h"

#include "base/inexact.h"
#include "third_party/fdlibm/fdlibm.h"

namespace cl::league {

static bool same(double a, double b);
static double call(std::string name, double x);

/** Equal to the bit: NaN equals NaN, and a zero keeps its sign. */
static bool same(double a, double b) {
  if (base::isNaN(a) || base::isNaN(b)) return base::isNaN(a) && base::isNaN(b);
  if (a != b) return false;
  return a != 0 || 1 / a == 1 / b;
}

static double call(std::string name, double x) {
  if (name == "exp") return fdlibm::exp(x);
  if (name == "log") return fdlibm::log(x);
  if (name == "log10") return fdlibm::log10(x);
  if (name == "sin") return fdlibm::sin(x);
  if (name == "cos") return fdlibm::cos(x);
  throw base::Error(base::cat("unknown function ", name));
}

CL_TEST("fdlibm: exp, log, log10, sin and cos give V8's bits on the table of port/league/vectors.ts") {
  const auto lines = base::split(base::readTextFile(base::repoPath("native/tests/league/vectors/jsmath.txt")), "\n").filter([](std::string line) {
    return !line.empty();
  });
  test::ok(lines.length() > 1500, base::cat("the table has ", lines.length(), " lines"));
  double differ = 0;
  for (const auto& line : lines) {
    const auto parts = base::split(line, " ");
    const double x = base::toNumber(parts[1]);
    const double expected = base::toNumber(parts[2]);
    const double got = call(parts[0], x);
    if (!same(got, expected)) {
      differ++;
      if (differ <= 5) test::ok(false, base::cat(parts[0], "(", parts[1], ") = ", got, " here, ", parts[2], " in V8"));
    }
  }
  test::equal(differ, 0.0, "arguments whose result differs from V8's");
}

CL_TEST("fdlibm: the angles at which runtimeProbes.ts places eight Operatives") {
  for (double seat = 0; seat < 8; seat++) {
    const double angle = (seat / 8) * base::inexact::PI * 2;
    test::ok(base::isFinite(fdlibm::cos(angle)) && base::isFinite(fdlibm::sin(angle)), base::cat("seat ", seat));
  }
  test::equal(fdlibm::sin(base::inexact::PI), 1.2246467991473532e-16);
  test::equal(fdlibm::cos((6.0 / 8) * base::inexact::PI * 2), -1.8369701987210297e-16);
}

CL_TEST("base::inexact: what translated code calls gives the same bits as fdlibm") {
  for (const double x : base::Array<double>{-700.5, -1, -0.25, 0, 1e-9, 0.5, 1, 2, 10.682935882359743, 709})
    test::ok(same(base::inexact::exp(x), fdlibm::exp(x)), base::cat("exp ", x));
  for (const double x : base::Array<double>{1e-300, 0.35502881674564635, 1, 1.3136147233412991, 5.6862342945055495, 1e6}) {
    test::ok(same(base::inexact::log(x), fdlibm::log(x)), base::cat("log ", x));
    test::ok(same(base::inexact::log10(x), fdlibm::log10(x)), base::cat("log10 ", x));
  }
  for (const double x : base::Array<double>{-3, 0, 0.7154009009419332, 2.58516155536109, 4.1447552270861507, 900}) {
    test::ok(same(base::inexact::sin(x), fdlibm::sin(x)), base::cat("sin ", x));
    test::ok(same(base::inexact::cos(x), fdlibm::cos(x)), base::cat("cos ", x));
  }
}

CL_TEST("pow: a whole power of ten is the correctly rounded decimal, as meta/fit.ts (tidy) needs it") {
  for (double k = -12; k <= 12; k++) test::equal(base::inexact::pow(10, k), base::toNumber(base::cat("1e", k)), base::cat("10^", k));
}

}  // namespace cl::league

// Markdown and JSON report formatter for standing exploit hunt runs.
#include "league/hunt/report.h"

#include "league/hunt/blockCoverage.h"

namespace cl::league {

static std::string pct(double v);

static std::string pct(double v) {
  return base::cat(base::toFixed(v * 100, 1), "%");
}

std::string formatHuntMarkdown(base::Ref<HuntRunReport> r) {
  const base::Array<std::string> lines;
  lines.push(base::cat("# Exploit Hunt Report — ", r->runId));
  lines.push("");
  lines.push(base::cat("- **Verdict**: **", r->clean ? "CLEAN (0 breaches across all 5 objectives)" : "BREACHES FOUND", "**"));
  lines.push(base::cat("- **Commit**: `", r->commit, "`"));
  lines.push(base::cat("- **Started**: ", r->startedAt));
  lines.push(base::cat("- **Finished**: ", r->finishedAt));
  lines.push(base::cat("- **Duration**: ", base::toFixed(r->elapsedSeconds / 60, 1), " min (", base::toFixed(r->elapsedSeconds, 0), " s) on **",
                       r->workers, " threads**"));
  lines.push(base::cat("- **Seed**: `", r->seed, "` | **Win-rate ceiling**: `", pct(r->winRateCeiling), "` (Wilson lower CI `> ",
                       pct(r->confirmLowerBound), "`)"));
  lines.push(base::cat("- **Combat volume**: ", r->combat->generations, " generations, ", r->combat->candidatesEvaluated, " candidates, ",
                       r->combat->confirmedEvaluations, " confirmed, **", r->combat->matchesPlayed, " matches**"));
  lines.push("");

  // Objectives (a) & (b): Price bands & top builds
  lines.push("## Objectives (a) & (b): Price-Band Dominance & Highest Win Rate Under Price Cap");
  lines.push("");
  lines.push("| Price band | Evaluated | Confirmed | Best win rate | Best build (opening Cr) | Breaches | Cheapest breach |");
  lines.push("| --- | ---: | ---: | ---: | --- | ---: | --- |");
  for (const auto& b : r->combat->bands) {
    const std::string cheap = b->cheapestBreach.has() ? base::cat(b->cheapestBreach->id, " (", b->cheapestBreach->openingPrice, " Cr, ",
                                                                  pct(b->cheapestBreach->confirm->rate), ")")
                                                      : "—";
    lines.push(base::cat("| ", b->label, " | ", b->evaluated, " | ", b->confirmedCount, " | ", pct(b->bestRate), " | `", b->bestId, "` (",
                         b->bestPrice, " Cr) | ", b->breaches.length(), " | ", cheap, " |"));
  }
  lines.push("");

  if (r->combat->topOverall.length() > 0) {
    lines.push("### Top Confirmed Builds");
    lines.push("");
    lines.push("| Rank | Id | Origin | Opening Cr | Confirmed W/G | Win rate | Wilson 90% CI | Build summary |");
    lines.push("| ---: | --- | --- | ---: | ---: | ---: | --- | --- |");
    r->combat->topOverall.forEach([&](base::Ref<HuntCandidateRecord> c, double idx) {
      const auto ev = *c->confirm;
      const std::string sum = base::slice(base::RegExp(R"(\|)", "g").replace(c->summary, "/"), 0, 110);
      lines.push(base::cat("| ", idx + 1, " | `", c->id, "` | ", c->origin, " | ", c->openingPrice, " | ", ev->wins, "/", ev->games, " | ",
                           pct(ev->rate), " | ", pct(ev->interval->low), "–", pct(ev->interval->high), " | ", sum, " |"));
    });
    lines.push("");
  }

  if (r->combat->breaches.length() > 0) {
    lines.push("### Confirmed Combat Breaches");
    lines.push("");
    for (const auto& b : r->combat->breaches) {
      const auto ev = *b->confirm;
      lines.push(base::cat("- **`", b->id, "`** (", b->origin, ", opening `", b->openingPrice, " Cr`): **", pct(ev->rate), "** (", ev->wins, "/",
                           ev->games, ", CI ", pct(ev->interval->low), "–", pct(ev->interval->high), ") — ", b->summary));
    }
    lines.push("");
  }

  if (r->combat->coverage.length() > 0) {
    for (const auto& line : formatBlockCoverage(r->combat->coverage)) lines.push(line);
  }

  // Objective (c): Protected status uptime
  lines.push("## Objective (c): Cheapest Max Uptime of Protected Statuses");
  lines.push("");
  lines.push("| Bucket | Window | Ceiling | Trials | Max observed | Cheapest near-ceiling build | Status |");
  lines.push("| --- | ---: | ---: | ---: | ---: | --- | --- |");
  for (const auto& u : r->uptime) {
    const std::string cheap = u->cheapestHighUptimePrice >= 0 ? base::cat(u->cheapestHighUptimePrice, " Cr (", u->cheapestHighUptimeDesc, ")") : "—";
    lines.push(base::cat("| `", base::str(u->bucket), "` | ", u->windowSeconds, " s | ", pct(u->ceilingShare), " | ", u->trials, " | ",
                         pct(u->maxObservedShare), " | ", cheap, " | ", u->breached ? "**BREACH**" : "ok", " |"));
  }
  lines.push("");

  // Objective (d): Refund-to-cost & sell-lock fuzz
  lines.push("## Objective (d): Buy/Use/Sell Refund Ratio & Sell-Lock Fuzzer");
  lines.push("");
  lines.push(base::cat("- **Sequences tested**: ", r->refund->sequences));
  lines.push(base::cat("- **Max refund-to-cost ratio**: `", base::toFixed(r->refund->maxRefundToCostRatio, 4), "` (ceiling `1.0000`)"));
  lines.push(base::cat("- **Max Credit excess**: `", r->refund->maxCreditExcess, " Cr` (ceiling `0 Cr`)"));
  lines.push(base::cat("- **Sell-lock / morph / dependent-Augment bypasses**: `", r->refund->lockBypasses, "` (ceiling `0`)"));
  lines.push(base::cat("- **Status**: ", r->refund->breached ? "**BREACH**" : "ok"));
  if (r->refund->breachDetails.length() > 0) {
    for (const auto& d : r->refund->breachDetails) lines.push(base::cat("  - ", d));
  }
  lines.push("");

  // Objective (e): Slowest tick per Credit
  lines.push("## Objective (e): Slowest Tick per Credit (8-Operative District 4v4 Stress)");
  lines.push("");
  lines.push(base::cat("- **Adversarial kits tested**: ", r->tickCost->buildsTested));
  lines.push(
      base::cat("- **Max single tick**: `", base::toFixed(r->tickCost->maxTickMs, 2), " ms` (ceiling `< ", r->tickCost->ceilingTickMs, " ms`)"));
  lines.push(
      base::cat("- **Mean tick**: `", base::toFixed(r->tickCost->meanTickMs, 2), " ms` | **Peak entities**: `", r->tickCost->peakEntities, "`"));
  const auto toExponential = [](double value, double places) {
    if (!base::isFinite(value)) return base::str(value);

    double whole = base::abs(value);
    double binaryShift = 0;
    while (!base::isInteger(whole)) {
      whole *= 2;
      --binaryShift;
    }
    while (whole > base::MAX_SAFE_INTEGER) {
      whole /= 2;
      ++binaryShift;
    }

    const double radix = 1000000;
    const base::Array<double> chunks = {base::mod(whole, radix), base::floor(whole / radix)};
    const double factor = binaryShift < 0 ? 5 : 2;
    for (double step = 0; step < base::abs(binaryShift); ++step) {
      double carry = 0;
      for (double i = 0; i < chunks.length(); ++i) {
        const double product = chunks[i] * factor + carry;
        chunks.set(i, base::mod(product, radix));
        carry = base::floor(product / radix);
      }
      if (carry > 0) chunks.push(carry);
    }

    std::string digits;
    for (double i = chunks.length() - 1; i >= 0; --i) {
      if (!digits.empty()) {
        digits += base::padStart(base::str(chunks[i]), 6, "0");
      } else if (chunks[i] > 0 || i == 0) {
        digits = base::str(chunks[i]);
      }
    }
    double exponent = base::length(digits) - 1 + base::min(binaryShift, 0);
    digits = base::padEnd(digits, places + 2, "0");
    double leading = base::toNumber(base::slice(digits, 0, places + 1));
    if (base::charAt(digits, places + 1) >= "5") ++leading;
    digits = base::padStart(base::str(leading), places + 1, "0");
    if (base::length(digits) > places + 1) ++exponent;
    return base::cat(value < 0 ? "-" : "", base::charAt(digits, 0), ".", base::slice(digits, 1, places + 1), "e", exponent >= 0 ? "+" : "", exponent);
  };
  lines.push(base::cat("- **Worst ms/tick per Credit**: `", toExponential(r->tickCost->worstMsPerCredit, 2), "` (`", r->tickCost->worstBuildDesc,
                       "`, ", r->tickCost->worstBuildPrice, " Cr)"));
  lines.push(base::cat("- **Status**: ", r->tickCost->breached ? "**BREACH**" : "ok"));
  lines.push("");

  return lines.join("\n");
}

}  // namespace cl::league

// Headless match runner: one match with bots, its command log, and the replay check.
export type { MatchContent } from "./content.ts";
export { CONTENT_DIR, loadContent } from "./content.ts";
export type { LogEnd, LogHeader, LogWindow, MatchLog } from "./log.ts";
export { LOG_FORMAT, parseLog, serialiseLog } from "./log.ts";
export type { BotSpec, MatchOptions, MatchResult, MatchSummary, PlayerSummary, StructureEvent } from "./match.ts";
export { formatSummary, formatTime, runMatch } from "./match.ts";
export type { ReplayResult } from "./replay.ts";
export { replayMatch } from "./replay.ts";
export type { BuildResult, CompareOptions, CompareResult, PairResult } from "./compare.ts";
export { compareBuilds, formatComparison, outliers } from "./compare.ts";

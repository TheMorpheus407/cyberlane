// Loaded before a league command of the TypeScript game runs for a recording (NODE_OPTIONS=--import=..., so that
// worker threads and child processes load it too): Math's exp, log, log10, sin, cos and pow are V8's reference
// forms from here on, whatever build of Node this is (jsmath.ts says why).
import { install } from "./jsmath.ts";

install();

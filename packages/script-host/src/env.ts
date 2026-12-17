// The few platform objects the host needs, taken from `globalThis` with local types. The repository type-checks
// without DOM or Node typings (packages/node-min.d.ts), and the same source has to run in Node, in a browser and
// in a Web Worker, so nothing here is imported from a platform module.

interface Encoder {
  encode(text: string): Uint8Array;
  encodeInto(text: string, into: Uint8Array): { read: number; written: number };
}
interface Decoder {
  decode(bytes: Uint8Array): string;
}

const g = globalThis as unknown as {
  TextEncoder: new () => Encoder;
  TextDecoder: new (label?: string, options?: { fatal?: boolean }) => Decoder;
  performance?: { now(): number };
};

export const utf8Encoder: Encoder = new g.TextEncoder();
/** Lossy on purpose: a script may hand over bytes that are not UTF-8; they become replacement characters. */
export const utf8Decoder: Decoder = new g.TextDecoder("utf-8");

/** Milliseconds from a monotonic clock, for measurements only. Never used for a decision that shapes play. */
export function nowMs(): number {
  return g.performance ? g.performance.now() : 0;
}

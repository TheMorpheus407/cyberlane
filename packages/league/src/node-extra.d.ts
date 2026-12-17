// Ambient declarations for the Node APIs only the league's parallel runs use (worker threads, the journal file,
// the processor count). They sit next to packages/node-min.d.ts and merge with it.

declare module "node:worker_threads" {
  export class Worker {
    constructor(file: string | URL, options?: { workerData?: unknown });
    postMessage(value: unknown): void;
    on(event: "message", listener: (value: unknown) => void): this;
    on(event: "error", listener: (err: Error) => void): this;
    on(event: "exit", listener: (code: number) => void): this;
    terminate(): Promise<number>;
  }
  export const parentPort: null | {
    postMessage(value: unknown): void;
    on(event: "message", listener: (value: unknown) => void): void;
  };
  export const isMainThread: boolean;
}

declare class URL {
  constructor(input: string, base?: string);
  href: string;
}

// Node APIs the league's script commands use beyond packages/node-min.d.ts: child processes, to spread a list
// of matches over several cores.

declare module "node:child_process" {
  interface Readable {
    on(event: "data", listener: (chunk: { toString(): string }) => void): void;
  }
  interface ChildProcess {
    stdout: Readable;
    stderr: Readable;
    on(event: "close", listener: (code: number | null) => void): void;
    on(event: "error", listener: (err: Error) => void): void;
    // With a message channel to its parent (meta/luaPool.ts).
    on(event: "message", listener: (value: unknown) => void): void;
    on(event: "exit", listener: (code: number | null) => void): void;
    send(value: unknown): boolean;
    kill(signal?: string): boolean;
  }
  export function spawn(command: string, args: string[], options?: { stdio?: string[] }): ChildProcess;
  export function fork(file: string, args?: string[], options?: { stdio?: string[] }): ChildProcess;
}

declare module "node:os" {
  export function availableParallelism(): number;
}

// Timers, for the safety net around a command line run in the tests.
declare function setTimeout(fn: () => void, ms: number): unknown;
declare function clearTimeout(handle: unknown): void;

declare module "node:fs" {
  export function appendFileSync(path: string, data: string): void;
  export function readdirSync(path: string): string[];
  export function renameSync(from: string, to: string): void;
}

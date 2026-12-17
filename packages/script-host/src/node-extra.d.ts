// Node APIs this package uses beyond packages/node-min.d.ts. Only the Node-side files (node.ts, the scripts and
// the tests) touch them; the host itself runs without Node.

declare module "node:fs" {
  export function readFileSync(path: string): Uint8Array;
  export function writeFileSync(path: string, data: Uint8Array): void;
  export function readdirSync(path: string): string[];
  export function statSync(path: string): { isDirectory(): boolean; isFile(): boolean };
}

declare module "node:worker_threads" {
  export interface MessagePort {
    postMessage(value: unknown): void;
    on(event: "message", listener: (value: unknown) => void): void;
  }
  export const parentPort: MessagePort | null;
  export const workerData: unknown;
  export class Worker {
    constructor(file: string | URL, options?: { workerData?: unknown });
    postMessage(value: unknown): void;
    on(event: "message", listener: (value: unknown) => void): void;
    on(event: "error", listener: (err: Error) => void): void;
    on(event: "exit", listener: (code: number) => void): void;
    terminate(): Promise<number>;
  }
}

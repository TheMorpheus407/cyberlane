// The script host's runtime loader has a branch for Node (it reads the WebAssembly file from disk there). The
// browser never takes it; these two declarations only let the browser project type-check that file.
declare module "node:fs" {
  export function readFileSync(path: string): Uint8Array;
}

declare module "node:url" {
  export function fileURLToPath(url: string): string;
}

// Loads wasmoon's pinned Lua runtime with the public C API schema reader appended. Node uses the checked
// build artifact; workers transform the glue.wasm URL the embedder already supplies, without another fetch.
import { compileView } from './view-wasm.ts';
export interface NativeRuntime { uri: string; entry: number; keys: Uint8Array; }
const cache = new Map<string, Promise<NativeRuntime>>();
const globals = globalThis as unknown as {
 process?: { versions?: { node?: string } };
 fetch(uri: string): Promise<{ ok: boolean; arrayBuffer(): Promise<ArrayBuffer> }>;
 btoa(binary: string): string;
};
export function nativeRuntime(uri?: string): Promise<NativeRuntime> {
 const key = uri ?? '';
 let pending = cache.get(key);
 if (!pending) { pending = prepare(uri); cache.set(key, pending); }
 return pending;
}
async function prepare(uri?: string): Promise<NativeRuntime> {
 if (typeof globals.process?.versions?.node === 'string') {
  const [{readFileSync},{fileURLToPath}] = await Promise.all([import('node:fs'),import('node:url')]);
  const resolve = (import.meta as unknown as { resolve(name: string): string }).resolve;
  const original = uri ? (uri.startsWith('file:') ? fileURLToPath(uri) : uri) : fileURLToPath(resolve('wasmoon')).replace(/index\.js$/, 'glue.wasm');
  const native = compileView(readFileSync(original));
  const artifact = fileURLToPath(import.meta.url).replace(/native-runtime\.(ts|js)$/, 'view.generated.wasm');
  const checked = readFileSync(artifact);
  if (checked.length !== native.bytes.length || checked.some((byte, i) => byte !== native.bytes[i])) throw new Error('view.generated.wasm is stale; run node packages/script-host/scripts/embed-wasm.ts');
  return {uri:artifact,entry:native.entry,keys:native.keys};
 }
 // Preserve LuaFactory's existing default when an embedder omits the optional browser URI.
 const response = await globals.fetch(uri ?? 'https://unpkg.com/wasmoon@1.16.0/dist/glue.wasm');
 if (!response.ok) throw new Error('could not load the script host WebAssembly runtime');
 const native = compileView(new Uint8Array(await response.arrayBuffer()));
 let binary = '';
 for (let i=0;i<native.bytes.length;i+=4096) binary += String.fromCharCode(...native.bytes.subarray(i,i+4096));
 return {uri:'data:application/octet-stream;base64,'+globals.btoa(binary),entry:native.entry,keys:native.keys};
}

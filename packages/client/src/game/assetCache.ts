// What is downloaded once is kept in the browser's cache storage, so that the second start loads the models from
// disk: at Ultra a building weighs tens of megabytes, more than the browser's HTTP cache keeps for long. A file the
// server marks immutable (the build's hashed names) is taken as kept; any other (the dev server's) is asked for
// again with its tag and taken from the store when unchanged. A new build's copy of a file replaces the old one.
import { countedFetch } from "./loading/downloads.ts";

const STORE = "cyberlane-assets-v1";
const stemsOf = new WeakMap<Cache, Promise<Map<string, string>>>();

export interface Fetched {
  bytes: ArrayBuffer;
  /** True when the bytes came from the store and not over the network. */
  kept: boolean;
}

/** `…/assets/name-<hash>.ext` (a build's file) as `…/assets/name.ext`; null for an unhashed URL. */
export function hashedStem(url: string): string | null {
  const m = /^(.*\/assets\/.+)-[\w-]{8}(\.\w+)$/.exec(url);
  return m ? m[1] + m[2] : null;
}

async function openStore(): Promise<Cache | null> {
  if (typeof caches === "undefined") return null;
  try {
    return await caches.open(STORE);
  } catch {
    // Outside a secure context or with storage blocked there is no store: every start downloads.
    return null;
  }
}

async function keep(store: Cache, key: string, bytes: ArrayBuffer, headers: Headers): Promise<void> {
  const kept = new Headers();
  for (const name of ["cache-control", "content-type", "etag"]) {
    const value = headers.get(name);
    if (value) kept.set(name, value);
  }
  try {
    const stem = hashedStem(key);
    if (stem) {
      let stems = stemsOf.get(store);
      if (!stems) {
        stems = store.keys().then((reqs) => new Map(reqs.flatMap((r) => (hashedStem(r.url) ? [[hashedStem(r.url) as string, r.url]] : []))));
        stemsOf.set(store, stems);
      }
      const known = await stems;
      const old = known.get(stem);
      if (old && old !== key) await store.delete(old);
      known.set(stem, key);
    }
    await store.put(key, new Response(bytes, { headers: kept }));
  } catch {
    // A full store keeps what it has; this file is downloaded again next time.
  }
}

export async function fetchKept(url: string): Promise<Fetched> {
  const store = await openStore();
  const key = new URL(url, globalThis.location?.href).href;
  const hit = store ? await store.match(key) : undefined;
  if (hit && /\bimmutable\b/.test(hit.headers.get("cache-control") ?? "")) return { bytes: await hit.arrayBuffer(), kept: true };
  const tag = hit?.headers.get("etag");
  const res = await countedFetch(url, tag ? { headers: { "if-none-match": tag } } : undefined);
  if (res.status === 304 && hit) return { bytes: await hit.arrayBuffer(), kept: true };
  if (!res.ok) throw new Error(`HTTP ${res.status}`);
  const bytes = await res.arrayBuffer();
  // Kept on the side: the store copies the bytes, and the model is parsed meanwhile.
  if (store) void keep(store, key, bytes, res.headers);
  return { bytes, kept: false };
}

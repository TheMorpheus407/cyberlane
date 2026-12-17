// The bytes of the match's models as they come in, for the loading screen's real download progress: what has
// arrived over the network, what the started downloads announced, and what came from the copies kept on this
// computer (assetCache.ts). Page-wide counters; the loader reads them against its own start.

export interface DownloadCount {
  /** Bytes arrived over the network. */
  received: number;
  /** Bytes the started downloads announced (or more, where a file was longer than announced). */
  expected: number;
  /** Bytes taken from the kept copies instead of the network. */
  kept: number;
}

const count: DownloadCount = { received: 0, expected: 0, kept: 0 };

export function downloadCount(): DownloadCount {
  return { ...count };
}

/** A copy that was kept on this computer: no download, but part of what the match needed. */
export function countKept(bytes: number): void {
  count.kept += bytes;
}

/** `fetch`, with the body counted as it arrives. */
export async function countedFetch(url: string, init?: RequestInit): Promise<Response> {
  const res = await fetch(url, init);
  if (!res.ok || !res.body) return res;
  const announced = Number(res.headers.get("content-length")) || 0;
  count.expected += announced;
  let seen = 0;
  const counter = new TransformStream<Uint8Array, Uint8Array>({
    transform(chunk, out) {
      seen += chunk.byteLength;
      count.received += chunk.byteLength;
      // A compressed or unannounced body is longer than its header said: what is expected grows with it.
      if (seen > announced) count.expected += Math.min(chunk.byteLength, seen - announced);
      out.enqueue(chunk);
    },
  });
  return new Response(res.body.pipeThrough(counter), { status: res.status, statusText: res.statusText, headers: res.headers });
}

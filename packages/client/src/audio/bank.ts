// Loads sound files once and keeps them: fetched as bytes, decoded once an AudioContext exists.
// Supports prioritized tier preloading so horn, UI confirms and player voice lines decode immediately.

export interface BankStats {
  /** Bytes fetched per group (sfx, music, voice, announcer). */
  bytes: Record<string, number>;
  files: number;
  failed: string[];
  /** Milliseconds from the first request to the last file fetched. */
  fetchMs: number;
}

export class SoundBank<T> {
  private readonly urls: Record<string, string>;
  private readonly group: (id: string) => string;
  private readonly fetchBytes: (url: string) => Promise<ArrayBuffer>;
  private readonly warn: (line: string) => void;
  private decoder: ((bytes: ArrayBuffer) => Promise<T>) | null = null;
  private readonly raw = new Map<string, Promise<ArrayBuffer | null>>();
  private readonly decoded = new Map<string, Promise<T | null>>();
  private readonly ready = new Map<string, T | null>();
  private firstAt = 0;
  readonly stats: BankStats = { bytes: {}, files: 0, failed: [], fetchMs: 0 };

  constructor(opts: {
    urls: Record<string, string>;
    group: (id: string) => string;
    fetchBytes: (url: string) => Promise<ArrayBuffer>;
    warn?: (line: string) => void;
  }) {
    this.urls = opts.urls;
    this.group = opts.group;
    this.fetchBytes = opts.fetchBytes;
    this.warn = opts.warn ?? ((l) => console.warn(l));
  }

  has(id: string): boolean {
    return id in this.urls;
  }

  private fail(id: string, reason: string): null {
    if (!this.stats.failed.includes(id)) {
      this.stats.failed.push(id);
      this.warn(`sound "${id}" unavailable (${reason}); playing without it`);
    }
    this.ready.set(id, null);
    return null;
  }

  /** Fetches the bytes (once). */
  fetch(id: string): Promise<ArrayBuffer | null> {
    let p = this.raw.get(id);
    if (p) return p;
    const url = this.urls[id];
    if (this.firstAt === 0) this.firstAt = performance.now();
    p = url
      ? this.fetchBytes(url).then(
          (b) => {
            const g = this.group(id);
            this.stats.bytes[g] = (this.stats.bytes[g] ?? 0) + b.byteLength;
            this.stats.files++;
            this.stats.fetchMs = performance.now() - this.firstAt;
            return b;
          },
          (err: unknown) => this.fail(id, err instanceof Error ? err.message : String(err)),
        )
      : Promise.resolve(this.fail(id, "no file"));
    this.raw.set(id, p);
    return p;
  }

  /** From now on files are decoded (the audio context exists). */
  setDecoder(decode: (bytes: ArrayBuffer) => Promise<T>): void {
    this.decoder = decode;
  }

  /** Fetches and decodes (once); null if missing or broken, or while no decoder is set. */
  load(id: string): Promise<T | null> {
    const d = this.decoded.get(id);
    if (d) return d;
    const decode = this.decoder;
    if (!decode) {
      void this.fetch(id);
      return Promise.resolve(null);
    }
    const p = this.fetch(id).then(async (bytes) => {
      if (!bytes) return null;
      try {
        const out = await decode(bytes);
        this.ready.set(id, out);
        return out;
      } catch (err) {
        return this.fail(id, `cannot decode: ${err instanceof Error ? err.message : String(err)}`);
      }
    });
    this.decoded.set(id, p);
    return p;
  }

  /** Preloads tiers sequentially so urgent assets finish decoding before lower-priority batches start. */
  async preloadTiers(tiers: readonly (readonly string[])[]): Promise<void> {
    for (const tier of tiers) {
      const valid = tier.filter((id) => this.has(id) && !this.ready.has(id));
      if (valid.length > 0) await Promise.all(valid.map((id) => this.load(id)));
    }
  }

  /** The decoded sound if ready (undefined while loading, null if failed). */
  get(id: string): T | null | undefined {
    return this.ready.get(id);
  }
}

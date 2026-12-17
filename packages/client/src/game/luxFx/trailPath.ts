// The path a point of LUX's body has travelled (the Applicator's tip through a flourish, the end of her
// ponytail), kept as a short run of samples and turned into a ribbon that faces the viewer. This is what makes a
// stroke sit on her limb: its shape is the limb's own motion. Pure logic (no three.js), tested in
// `packages/client/test/luxFx.test.ts`.

export class TrailPath {
  private readonly xs: Float32Array;
  private readonly ys: Float32Array;
  private readonly zs: Float32Array;
  private readonly ts: Float64Array;
  private start = 0;
  private length = 0;
  readonly capacity: number;
  private readonly minStep: number;

  /** `minStep`: a sample nearer than this to the newest one moves it instead of adding a point, metres. */
  constructor(capacity: number, minStep = 0.03) {
    this.capacity = capacity;
    this.minStep = minStep;
    this.xs = new Float32Array(capacity);
    this.ys = new Float32Array(capacity);
    this.zs = new Float32Array(capacity);
    this.ts = new Float64Array(capacity);
  }

  get count(): number {
    return this.length;
  }

  clear(): void {
    this.start = 0;
    this.length = 0;
  }

  private slot(i: number): number {
    return (this.start + i) % this.capacity;
  }

  /** Adds where the point is at time `t`; the oldest sample makes room when the path is full. */
  push(x: number, y: number, z: number, t: number): void {
    if (this.length > 0) {
      const newest = this.slot(this.length - 1);
      const step = Math.hypot(x - this.xs[newest], y - this.ys[newest], z - this.zs[newest]);
      if (step < this.minStep && this.length > 1) {
        this.xs[newest] = x;
        this.ys[newest] = y;
        this.zs[newest] = z;
        this.ts[newest] = t;
        return;
      }
    }
    if (this.length === this.capacity) {
      this.start = (this.start + 1) % this.capacity;
      this.length--;
    }
    const at = this.slot(this.length++);
    this.xs[at] = x;
    this.ys[at] = y;
    this.zs[at] = z;
    this.ts[at] = t;
  }

  /** Replaces this path by the samples `other` took at or after `since`: a stroke takes up a path already travelled. */
  copyFrom(other: TrailPath, since: number): void {
    this.clear();
    for (let i = 0; i < other.length; i++) {
      const at = other.slot(i);
      if (other.ts[at] >= since) this.push(other.xs[at], other.ys[at], other.zs[at], other.ts[at]);
    }
  }

  /** Forgets samples taken before `t`. */
  dropBefore(t: number): void {
    while (this.length > 0 && this.ts[this.start] < t) {
      this.start = (this.start + 1) % this.capacity;
      this.length--;
    }
  }

  /** Length of the path, metres. */
  travelled(): number {
    let sum = 0;
    for (let i = 1; i < this.length; i++) {
      const a = this.slot(i - 1);
      const b = this.slot(i);
      sum += Math.hypot(this.xs[b] - this.xs[a], this.ys[b] - this.ys[a], this.zs[b] - this.zs[a]);
    }
    return sum;
  }

  /**
   * Writes the ribbon over the path: two vertices per sample, offset by `halfWidth` across the path as seen
   * along the view direction (`vx`, `vy`, `vz`, from the viewer into the scene). UV.x runs from the oldest
   * sample (0) to the newest (1). Returns the number of vertices written; fewer than four draw nothing.
   */
  writeRibbon(positions: Float32Array, uvs: Float32Array, halfWidth: number, vx: number, vy: number, vz: number): number {
    const n = this.length;
    if (n < 2) return 0;
    let px = 0;
    let py = 0;
    let pz = 0;
    for (let i = 0; i < n; i++) {
      const here = this.slot(i);
      const before = this.slot(Math.max(0, i - 1));
      const after = this.slot(Math.min(n - 1, i + 1));
      const tx = this.xs[after] - this.xs[before];
      const ty = this.ys[after] - this.ys[before];
      const tz = this.zs[after] - this.zs[before];
      let ax = ty * vz - tz * vy;
      let ay = tz * vx - tx * vz;
      let az = tx * vy - ty * vx;
      const len = Math.hypot(ax, ay, az);
      if (len > 1e-6) {
        ax /= len;
        ay /= len;
        az /= len;
        // The side must not flip from one sample to the next where the path turns back on itself.
        if (i > 0 && ax * px + ay * py + az * pz < 0) {
          ax = -ax;
          ay = -ay;
          az = -az;
        }
        px = ax;
        py = ay;
        pz = az;
      } else {
        ax = px;
        ay = py;
        az = pz;
      }
      const o = i * 6;
      positions[o] = this.xs[here] - ax * halfWidth;
      positions[o + 1] = this.ys[here] - ay * halfWidth;
      positions[o + 2] = this.zs[here] - az * halfWidth;
      positions[o + 3] = this.xs[here] + ax * halfWidth;
      positions[o + 4] = this.ys[here] + ay * halfWidth;
      positions[o + 5] = this.zs[here] + az * halfWidth;
      const u = i / (n - 1);
      uvs[i * 4] = u;
      uvs[i * 4 + 1] = 0;
      uvs[i * 4 + 2] = u;
      uvs[i * 4 + 3] = 1;
    }
    return n * 2;
  }
}

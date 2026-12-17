// The statistics the league needs: a confidence interval for a win rate, a one-parameter logistic fit of wins
// against price, and a small ridge regression for "which price term goes with winning more than expected".

export interface Interval {
  low: number;
  high: number;
}

/** Wilson score interval for `wins` out of `n` (draws count as half a win each before they come here). */
export function wilson(wins: number, n: number, z = 1.96): Interval {
  if (n <= 0) return { low: 0, high: 1 };
  const p = wins / n;
  const z2 = z * z;
  const centre = (p + z2 / (2 * n)) / (1 + z2 / n);
  const half = (z * Math.sqrt((p * (1 - p)) / n + z2 / (4 * n * n))) / (1 + z2 / n);
  return { low: Math.max(0, centre - half), high: Math.min(1, centre + half) };
}

export function sigmoid(x: number): number {
  return 1 / (1 + Math.exp(-x));
}

/**
 * Fits P(win) = sigmoid(beta * x) to matches, where x is the logarithm of the price ratio of the two sides: with
 * equal prices the expectation is one half, and beta says how strongly spending more goes with winning. Newton's
 * method with a small ridge so that few matches cannot produce a wild slope.
 */
export function fitPriceSlope(x: number[], y: number[], ridge = 1): number {
  let beta = 0;
  for (let iter = 0; iter < 25; iter++) {
    let g = -ridge * beta;
    let h = -ridge;
    for (let i = 0; i < x.length; i++) {
      const p = sigmoid(beta * x[i]);
      g += (y[i] - p) * x[i];
      h -= p * (1 - p) * x[i] * x[i];
    }
    if (h === 0) break;
    const step = g / h;
    beta -= step;
    if (Math.abs(step) < 1e-9) break;
  }
  return beta;
}

/**
 * Weighted ridge regression y ~ X b without an intercept. Returns one coefficient per column. Solved by
 * Gaussian elimination with partial pivoting; the ridge keeps it regular when columns are rare or collinear.
 */
export function ridge(X: number[][], y: number[], w: number[], lambda: number): number[] {
  const m = X.length > 0 ? X[0].length : 0;
  const A: number[][] = [];
  for (let i = 0; i < m; i++) {
    A.push(new Array<number>(m + 1).fill(0));
    A[i][i] = lambda;
  }
  for (let r = 0; r < X.length; r++) {
    const row = X[r];
    for (let i = 0; i < m; i++) {
      if (row[i] === 0) continue;
      const wi = w[r] * row[i];
      for (let j = 0; j < m; j++) A[i][j] += wi * row[j];
      A[i][m] += wi * y[r];
    }
  }
  for (let c = 0; c < m; c++) {
    let pivot = c;
    for (let r = c + 1; r < m; r++) if (Math.abs(A[r][c]) > Math.abs(A[pivot][c])) pivot = r;
    if (Math.abs(A[pivot][c]) < 1e-12) continue;
    const tmp = A[c];
    A[c] = A[pivot];
    A[pivot] = tmp;
    for (let r = 0; r < m; r++) {
      if (r === c) continue;
      const f = A[r][c] / A[c][c];
      if (f === 0) continue;
      for (let j = c; j <= m; j++) A[r][j] -= f * A[c][j];
    }
  }
  const b: number[] = [];
  for (let i = 0; i < m; i++) b.push(Math.abs(A[i][i]) < 1e-12 ? 0 : A[i][m] / A[i][i]);
  return b;
}

export function mean(v: number[]): number {
  if (v.length === 0) return 0;
  let s = 0;
  for (const x of v) s += x;
  return s / v.length;
}

/** The q-quantile (0 to 1) of a list, by linear interpolation. */
export function quantile(v: number[], q: number): number {
  if (v.length === 0) return 0;
  const s = v.slice().sort((a, b) => a - b);
  const at = (s.length - 1) * q;
  const lo = Math.floor(at);
  const hi = Math.min(s.length - 1, lo + 1);
  return s[lo] + (s[hi] - s[lo]) * (at - lo);
}

// The eye pass and the cropped depth pass must agree on integer pixel centres, even at fractional render scale.
export interface ProjectedBody {
  x: number;
  y: number;
  radius: number;
}

export function coreDepthWindow(bodies: readonly ProjectedBody[], width: number, height: number) {
  let left = width, bottom = height, right = 0, top = 0;
  for (const { x, y, radius } of bodies) {
    // Allow extended weapon poses and the outer stroke beyond the old circle at chest height.
    const extent = Math.ceil(2 * radius + 4);
    if (x + extent <= 0 || x - extent >= width || y + extent <= 0 || y - extent >= height) continue;
    left = Math.min(left, Math.max(0, Math.floor(x - extent)));
    bottom = Math.min(bottom, Math.max(0, Math.floor(y - extent)));
    right = Math.max(right, Math.min(width, Math.ceil(x + extent)));
    top = Math.max(top, Math.min(height, Math.ceil(y + extent)));
  }
  if (left >= right || bottom >= top) return null;
  // Bucket sizes prevent reallocating the attachment as the camera follows a moving figure.
  return { left, bottom, width: Math.ceil((right - left) / 64) * 64, height: Math.ceil((top - bottom) / 64) * 64 };
}

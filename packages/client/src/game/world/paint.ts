export type Brush = CanvasRenderingContext2D;

export function canvasBrush(width: number, height: number): Brush {
  const canvas = document.createElement("canvas");
  canvas.width = width;
  canvas.height = height;
  const brush = canvas.getContext("2d");
  if (!brush) throw new Error("World textures require a 2D canvas");
  return brush;
}

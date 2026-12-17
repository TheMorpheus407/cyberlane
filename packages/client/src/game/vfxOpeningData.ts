/** Positions are stored in millimetres. Each palette run stores a length and an 8-bit colour index. */
export interface OpeningData {
  cornerUv: boolean;
  models: Record<string, PackedMesh[]>;
  textures: Record<string, PaletteImage>;
}

interface PackedMesh {
  position: string;
  mapping: string;
  normal: string;
  indices: string;
  base: string;
  led: string;
}

interface PaletteImage {
  width: number;
  height: number;
  palette: string;
  runs: string;
}

function bytes(encoded: string): Uint8Array<ArrayBuffer> {
  return Uint8Array.from(atob(encoded), c => c.charCodeAt(0));
}

/** The paint is projected onto each face with a one-texel gutter for bilinear filtering. */
function atlasCoordinates(rectangles: Uint8Array, image: PaletteImage): Float32Array {
  const uv = new Float32Array(rectangles.length / 4 * 6);
  for (let i = 0, out = 0; i < rectangles.length; i += 4) {
    const x = rectangles[i] + 1.5;
    const y = rectangles[i + 1] + 256 * rectangles[i + 2] + 1.5;
    const edge = rectangles[i + 3];
    uv[out++] = x / image.width;
    uv[out++] = y / image.height;
    uv[out++] = (x + edge) / image.width;
    uv[out++] = y / image.height;
    uv[out++] = x / image.width;
    uv[out++] = (y + edge) / image.height;
  }
  return uv;
}

export function unpackMesh(part: PackedMesh, atlas?: PaletteImage) {
  const mapping = bytes(part.mapping);
  return {
    position: Float32Array.from(new Int16Array(bytes(part.position).buffer), n => n / 1000),
    uv: atlas ? atlasCoordinates(mapping, atlas) : Float32Array.from(new Uint16Array(mapping.buffer), n => n / 65535),
    normal: Float32Array.from(new Int8Array(bytes(part.normal).buffer), n => n / 127),
    index: new Uint16Array(bytes(part.indices).buffer),
  };
}

export function unpackPalette(image: PaletteImage): Uint8Array<ArrayBuffer> {
  const palette = bytes(image.palette);
  const runs = bytes(image.runs);
  const rgba = new Uint8Array(image.width * image.height * 4);
  let offset = 0;
  for (let i = 0; i < runs.length; i += 2) {
    const color = runs[i + 1] * 3;
    for (let left = runs[i]; left > 0; left--) {
      rgba[offset++] = palette[color];
      rgba[offset++] = palette[color + 1];
      rgba[offset++] = palette[color + 2];
      rgba[offset++] = 255;
    }
  }
  return rgba;
}

// Types for the mesh simplifier that ships with three.js (three/examples/jsm/libs, meshoptimizer compiled to
// WebAssembly); @types/three has none. Only what figures.ts uses.
declare module "three/examples/jsm/libs/meshopt_simplifier.module.js" {
  export const MeshoptSimplifier: {
    ready: Promise<void>;
    supported: boolean;
    /** A smaller index buffer over the same vertices; returns it and the relative error reached. */
    simplify(indices: Uint32Array, positions: Float32Array, stride: number, targetIndexCount: number, targetError: number, flags?: string[]): [Uint32Array, number];
  };
}

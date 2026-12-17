import { type BlockSpec, type SlotSpec } from "@cyberlane/sim";

export type Blocks = Record<string, BlockSpec>;
export type Category = BlockSpec["category"];
export type SlotTarget = SlotSpec["target"];

/** One node of a definition as players write it. */
export interface PlainNode {
  block: string;
  [key: string]: unknown;
}

/** The numeric side of a parameter, also used for the parts of an amount and for the proc coefficient. */
export interface NumberDomain {
  min: number;
  max: number;
  integer?: boolean;
  /** Overrides the step derived from the range. */
  step?: number;
}


export function isObject(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

export function isNode(v: unknown): v is PlainNode {
  return isObject(v) && typeof v.block === "string";
}

export function own(o: Record<string, unknown>, key: string): boolean {
  return Object.prototype.hasOwnProperty.call(o, key);
}

/** Deep copy of plain JSON. */
export function clone<T>(v: T): T {
  return v === undefined ? v : (JSON.parse(JSON.stringify(v)) as T);
}

export function isFiniteNumber(v: unknown): v is number {
  return typeof v === "number" && Number.isFinite(v);
}

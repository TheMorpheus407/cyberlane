// Builds fresh Lua tables through exported public C API functions only.
// Memory loads read only the host packet; no interpreter-owned layout is accessed.
import { STRUCTS, EVENTS, VIEW } from './schema.ts';
import { utf8Encoder } from './env.ts';
// WebAssembly LEB128 encodings, independent of Lua.
function uint(n: number): number[] {
    const b: number[] = [];
    do {
        const c = n & 127;
        n >>>= 7;
        b.push(c | (n ? 128 : 0));
    } while (n);
    return b;
}
function sint(n: number): number[] {
    const b: number[] = [];
    for (;;) {
        const c = n & 127;
        n >>= 7;
        const done = (n === 0 && !(c & 64)) || (n === -1 && !!(c & 64));
        b.push(c | (done ? 0 : 128));
        if (done) return b;
    }
}
class Reader {
    p = 0;
    bytes: Uint8Array;
    constructor(bytes: Uint8Array) { this.bytes = bytes; }
    u(): number {
        let n = 0, shift = 0, c;
        do {
            c = this.bytes[this.p++];
            n |= (c & 127) << shift;
            shift += 7;
        } while (c & 128);
        return n >>> 0;
    }
    name(): string {
        const n = this.u(), b = this.bytes.subarray(this.p, this.p + n);
        this.p += n;
        return String.fromCharCode(...b);
    }
}
// Tiny assembler: g = local.get, s = local.set, k = i32.const.
// Internal readers: locals 0=L, 1=packet pointer, 2=packet offset, 3=field-name buffer.
// All linear-memory loads are relative to local 1, never to a Lua table/string object pointer.
const g = (n: number) => [0x20, ...uint(n)], s = (n: number) => [0x21, ...uint(n)], k = (n: number) => [0x41, ...sint(n)];
const add = (a: number[], b: number[]) => [...a, ...b, 0x6a];
const load = (at: number[], kind = 0x28) => [...g(1), ...at, 0x6a, kind, 0, 0];
const iff = (cond: number[], yes: number[], no?: number[]) => [...cond, 0x04, 0x40, ...yes, ...(no ? [0x05, ...no] : []), 0x0b];
const loop = (body: number[]) => [0x02, 0x40, 0x03, 0x40, ...body, 0x0b, 0x0b];
export function compileView(bytes: Uint8Array): {
    bytes: Uint8Array;
    entry: number;
    keys: Uint8Array;
} {
    // Read standard WASM sections; locate existing C API functions by export name.
    const sections = new Map<number, Uint8Array>(), order: number[] = [];
    const r = new Reader(bytes);
    r.p = 8;
    while (r.p < bytes.length) {
        const id = bytes[r.p++], n = r.u();
        if (id === 0) {
            r.p += n;
            continue;
        }
        sections.set(id, bytes.slice(r.p, r.p + n));
        order.push(id);
        r.p += n;
    }
    const exports = new Map<string, number>(), e = new Reader(sections.get(7)!);
    const ne = e.u();
    for (let i = 0; i < ne; i++) {
        const name = e.name(), kind = e.bytes[e.p++], index = e.u();
        if (kind === 0)
            exports.set(name, index);
    }
    const native = (name: string) => {
        const i = exports.get(name);
        if (i === undefined) throw new Error(`wasmoon lacks ${name}`);
        return i;
    };
    const im = new Reader(sections.get(2)!);
    let imported = 0;
    const ni = im.u();
    for (let i = 0; i < ni; i++) {
        im.name();
        im.name();
        if (im.bytes[im.p++] !== 0)
            throw new Error('unexpected wasmoon import');
        im.u();
        imported++;
    }
    const funcs = new Reader(sections.get(3)!), nf = funcs.u(), first = imported + nf;
    const types = new Reader(sections.get(1)!), nt = types.u();
    // Append (L, packet, offset, names) -> offset and lua_CFunction (L) -> result count.
    sections.set(1, new Uint8Array([...uint(nt + 2), ...types.bytes.subarray(types.p),
        0x60, 4, 0x7f, 0x7f, 0x7f, 0x7f, 1, 0x7f, 0x60, 1, 0x7f, 1, 0x7f]));
    const symbols = new Map<string, number>();
    for (const name of ['any', 'event', ...STRUCTS.map(s => s.name), 'entry'])
        symbols.set(name, first + symbols.size);
    const call = (index: number, ...args: number[][]) => [...args.flat(), 0x10, ...uint(index)];
    const c = (name: string, ...args: number[][]) => call(native(name), g(0), ...args);
    const sub = (name: string) => [...call(symbols.get(name)!, g(0), g(1), g(2), g(3)), ...s(2)];
    const keyData: number[] = [], keys = new Map<string, number>();
    function text(name: string): number {
        let ptr = keys.get(name);
        if (ptr === undefined) {
            ptr = keyData.length;
            keys.set(name, ptr);
            for (const b of utf8Encoder.encode(name)) keyData.push(b);
            keyData.push(0);
        }
        return ptr;
    }
    const key = (name: string) => add(g(3), k(text(name)));
    const field = (name: string) => c('lua_setfield', k(-2), key(name));
    const nil = () => c('lua_pushnil');
    const integer = (expr: number[]) => c('lua_pushinteger', [...expr, 0xac]);
    const number = (expr: number[]) => c('lua_pushnumber', expr);
    const str = (expr: number[]) => [...c('lua_rawgeti', k(3), [...expr, 0xad]), 0x1a];
    const make = (array: number[], hash: number[]) => c('lua_createtable', array, hash);
    const index = () => c('lua_rawseti', k(-2), [...g(5), ...k(1), 0x6a, 0xad]);
    const next = (n: number) => [...add(g(2), k(n)), ...s(2)];
    const repeat = (count: number[], body: number[]) => [
        ...count, ...s(6), ...k(0), ...s(5),
        ...loop([...g(5), ...g(6), 0x4f, 0x0d, 1, ...body, ...g(5), ...k(1), 0x6a, ...s(5), 0x0c, 0])
    ];
    const emptyMap = () => [...c('lua_pushvalue', k(-1)), ...c('lua_pushboolean', k(1)), ...c('lua_rawset', k(4))];
    const bodies: number[][] = [];
    // Locals 4: temporary, 5: list index, 6: count, 7: packed-header base. Recursive calls have their own locals.
    const body = (instructions: number[]) => {
        const b = [1, 4, 0x7f, ...instructions, 0x0b];
        bodies.push([...uint(b.length), ...b]);
    };
    const at = (offset: number) => add(g(2), k(offset));
    // These are packet tags from codec.ts, not Lua value tags.
    const anyBranches: [number, number[]][] = [
        [0, [...nil(), ...next(1)]], [1, [...c('lua_pushboolean', k(0)), ...next(1)]], [2, [...c('lua_pushboolean', k(1)), ...next(1)]],
        [3, [...number(load(at(1), 0x2b)), ...next(9)]], [4, [...integer(load(at(1))), ...next(5)]],
        [5, [...str(load(at(1), 0x2f)), ...next(3)]],
        [6, [...load(at(1)), ...s(4), ...c('lua_pushlstring', add(g(1), at(5)), g(4)), 0x1a, ...add(at(5), g(4)), ...s(2)]],
        // Generic lists may contain nil holes. Start empty like the Lua oracle so rawlen/# choose
        // the same border after sequential inserts; reserving n array slots can change that border.
        [7, [...load(at(1)), ...s(6), ...next(5), ...make(k(0), k(0)), ...repeat(g(6), [...sub('any'), ...index()])]],
        [8, [...load(at(1)), ...s(6), ...next(5), ...make(k(0), g(6)), ...iff([...g(6), 0x45], emptyMap()), ...repeat(g(6), [...str(load(g(2), 0x2f)), ...next(2), ...sub('any'), ...c('lua_rawset', k(-3))])]],
    ];
    let anyCode = [...nil(), ...next(1)];
    for (const [tag, b] of anyBranches.reverse())
        anyCode = iff([...load(g(2), 0x2d), ...k(tag), 0x46], b, anyCode);
    body([...anyCode, ...g(2)]);
    // A known event has a schema, a future event is the old generic wire value.
    let eventCode = sub('any');
    for (let i = EVENTS.length - 1; i >= 0; i--)
        eventCode = iff([...g(4), ...k(i + 1), 0x46], sub(EVENTS[i].name), eventCode);
    body([...load(g(2), 0x2d), ...s(4), ...next(1), ...eventCode, ...g(2)]);
    // Read scalars from each record's packed header, then consume its nested payloads in schema order.
    for (const shape of STRUCTS) {
        const fields = shape.fields.filter(f => f.kind !== 'skip');
        const scalar: number[] = [], nested: number[] = [];
        let offset = 0;
        const event = EVENTS.includes(shape);
        for (const f of fields) {
            const here = offset;
            const h = () => add(g(7), k(here));
            let b: number[] = [];
            switch (f.kind) {
                case 'int':
                    b = integer(load(h()));
                    offset += 4;
                    break;
                case 'oint':
                    b = iff([...load(h()), ...k(-2147483648), 0x47], integer(load(h())), nil());
                    offset += 4;
                    break;
                case 'num':
                    b = number(load(h(), 0x2b));
                    offset += 8;
                    break;
                case 'onum':
                    b = iff([...load(h(), 0x2b), ...load(h(), 0x2b), 0x61], number(load(h(), 0x2b)), nil());
                    offset += 8;
                    break;
                case 'str':
                case 'ostr':
                    b = str(load(h(), 0x2f));
                    offset += 2;
                    break;
                case 'bool':
                    b = c('lua_pushboolean', load(h(), 0x2d));
                    offset++;
                    break;
                case 'obool':
                    b = iff([...load(h(), 0x2d), ...k(2), 0x49], c('lua_pushboolean', load(h(), 0x2d)), nil());
                    offset++;
                    break;
                case 'struct':
                    nested.push(...sub(f.of!.name), ...field(f.name));
                    break;
                case 'ostruct':
                    nested.push(...iff(load(h(), 0x2d), sub(f.of!.name), nil()), ...field(f.name));
                    offset++;
                    break;
                case 'list':
                case 'olist':
                case 'nums':
                case 'events': {
                    let item: number[];
                    if (f.kind === 'nums')
                        item = [...number(load(g(2), 0x2b)), ...next(8)];
                    else
                        item = sub(f.kind === 'events' ? 'event' : f.of!.name);
                    const list = [...make(load(h()), k(0)), ...repeat(load(h()), [...item, ...index()])];
                    nested.push(...(f.kind === 'olist' ? iff([...load(h()), ...k(0), 0x4e], list, nil()) : list), ...field(f.name));
                    offset += 4;
                    break;
                }
                case 'any':
                    nested.push(...sub('any'), ...field(f.name));
                    break;
            }
            if (b.length)
                scalar.push(...b, ...field(f.name));
        }
        body([...g(2), ...s(7), ...make(k(0), k(fields.length + (event ? 1 : 0))),
            ...(event ? [...c('lua_pushstring', key(shape.name)), 0x1a, ...field('type')] : []),
            ...scalar, ...next(offset), ...nested, ...g(2)]);
    }
    // The packet and its string pool are Lua arguments, so GC keeps both alive during all allocations.
    const entry = [1, 3, 0x7f,
        ...c('lua_tointegerx', k(-1001001), k(0)), 0xa7, ...s(3),
        ...iff([...c('lua_checkstack', k(256)), 0x45], [
            ...c('lua_pushstring', key('not enough memory for the view stack')), 0x1a, ...c('lua_error'), 0x0f]),
        ...c('lua_tolstring', k(1), k(0)), ...s(1),
        ...c('lua_tointegerx', k(2), k(0)), 0xa7, ...k(1), 0x6b, ...s(2),
        ...sub(VIEW.name), ...integer([...g(2), ...k(1), 0x6a]), ...k(2), 0x0b
    ];
    bodies.push([...uint(entry.length), ...entry]);
    // Append functions/code and one function-table slot; keep every existing index and segment intact.
    const functionTypes = [...symbols.keys()].map(name => name === 'entry' ? nt + 1 : nt).flatMap(uint);
    sections.set(3, new Uint8Array([...uint(nf + symbols.size), ...funcs.bytes.subarray(funcs.p), ...functionTypes]));
    const table = new Reader(sections.get(4)!);
    if (table.u() !== 1 || table.bytes[table.p++] !== 0x70 || table.u() !== 0)
        throw new Error('unexpected wasmoon table');
    const slot = table.u();
    sections.set(4, new Uint8Array([1, 0x70, 0, ...uint(slot + 1)]));
    const elem = new Reader(sections.get(9)!), ns = elem.u();
    sections.set(9, new Uint8Array([...uint(ns + 1), ...elem.bytes.subarray(elem.p), 0, ...k(slot), 0x0b, 1, ...uint(symbols.get('entry')!)]));
    const code = new Reader(sections.get(10)!), nc = code.u();
    sections.set(10, new Uint8Array([...uint(nc + bodies.length), ...code.bytes.subarray(code.p), ...bodies.flat()]));
    const result: number[] = [0, 97, 115, 109, 1, 0, 0, 0];
    for (const id of order) {
        const b = sections.get(id)!;
        result.push(id, ...uint(b.length));
        for (const v of b)
            result.push(v);
    }
    return { bytes: new Uint8Array(result), entry: slot, keys: new Uint8Array(keyData) };
}

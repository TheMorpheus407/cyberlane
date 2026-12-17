# How TypeScript is written in C++ here

For whoever translates one file of `packages/` into `native/`. The translation is faithful: same names, same
structure, same order of statements, same numbers, same comments. Nothing is restructured, renamed for taste,
optimised or left out. Every rule below exists in code that is compiled and tested (`native/tests/base/guide.test.cpp`
and the worked example in section 3); when in doubt, copy the form used there.

The idea in one paragraph: `native/base` gives C++ the semantics of JavaScript where they differ. A number is a
`double`. Objects, lists, maps and functions are references to shared things, as in JavaScript: assigning or passing
one never copies it, `==` compares identity, and it lives as long as someone holds it. You never write a C++
reference, a pointer, an integer type, a standard container or a `<cmath>` call. `port/check.sh <your file>` fails on
each of these and prints what to write instead; run it until it prints `ok`.

## 1. Files

| TypeScript | here |
|---|---|
| `packages/sim/src/world/grid.ts` | `native/sim/world/grid.h` and `native/sim/world/grid.cpp` (names exactly as in TypeScript) |
| `packages/sim/test/pathfind.test.ts` | `native/tests/sim/pathfind.test.cpp`; test support such as `helpers.ts`: `.h` and `.cpp` |
| packages `sim`, `protocol`, `script-host`, `botclient`, `server`, `league`, `client` | namespaces `cl::sim`, `cl::protocol`, `cl::script`, `cl::bots`, `cl::server`, `cl::league`, `cl::client`; a test is in its package's namespace. A file of `packages/client` is written to its target path in `port/manifest.json` (it does not always mirror the source's path) and is included by that path below `native/` |
| `import { a } from "./x.ts"` | `#include "sim/world/x.h"`: the header of the file that declares the name. An import from a file that only passes names on (`index.ts`) is followed to the declaring file |
| `import ... from "@cyberlane/sim"` | the declaring headers of `native/sim`, the names written `sim::Entity` |
| `export` | declared in the header. Without `export`: only in the `.cpp`. One exception: a type that is not exported but is the type of a field, a parameter or a result of something exported is declared in the header too, at its place (other files reach its fields) |
| `import x from "../../content/pricing.json"` | a module-level value (below) read with `base::readJsonFile(base::contentPath("pricing.json"))` |

**A header** has `#pragma once`, `#include "base/base.h"` and the headers of the files whose types it names, then
inside the namespace, in source order: the exported types, constants and function declarations with their doc
comments. Includes stand in this order: standard headers, `base/base.h`, the project's headers. No function bodies (templates for generic functions excepted). Allowed standard headers: `<string>`,
`<tuple>`, `<utility>`, `<variant>`. **A body file** starts with the file's leading comment, includes its own header
and the headers of what only the body uses, and holds, inside the namespace: first the prototypes of all functions
that are not exported (`static`), with the parameter names of the source as the definitions have them, then
everything in the order of the TypeScript, with every comment. The doc comment of an exported constant or type stands
in the header only; a body file carries doc comments only above what it defines. A function, type, alias, `using` or
module-level value without a counterpart of the same name in the source is not added, also not to cache a conversion:
convert at each place of use. Functions that
are not exported are `static`; types that are not exported sit in a `namespace { }` at their place. A file with only
types still has its `.cpp` (the leading comment and the include). **A test file** includes `"base/test.h"` and the
headers it uses.

**Headers in a circle.** Where files name each other's types (`types.ts` names `Status` of
`programs/runtimeTypes.ts`, which names `Entity` of `types.ts`), their headers cannot all include each other. The
manifest names the headers that are in a circle with yours (`circle`). Your header does not include those. What it names of them it
declares in front, after the includes and inside the namespace, in one block: a record `struct Entity;`, a class of
methods `class Prng;`, an enum `CL_ENUM_DECLARED(SourceKind);`. That is enough for everything that holds, takes or
returns the type (`base::Ref<Entity>`, `base::Array<base::Ref<Status>>`, a field of the enum). If your header needs
the other one whole (it extends a record of it, names a union or another alias declared with `using`, or uses a
constant of it), include it for that one and note which header and why: the headers of a circle have to be put in
an order by hand. A body that fails with `no matching function for call to 'str'` or `'enumFrom'` (or `incomplete type`) for a
type of the circle includes the header that defines it. Names your file only passes on from a header of the circle (`export { a } from`) need no include. The body
file includes the headers of all types it uses, as always.

## 2. The constructs

### Types
| TypeScript | here |
|---|---|
| `number` | `double`. Always: counters, indices, ids, ticks, flags. Literals as written (`0x6d2b79f5`, `1e-9`) |
| `boolean`, `string`, `void` | `bool`, `std::string`, `void` |
| a value that comes from outside and is not checked yet: a field or variable assigned from `unknown`/`any` after a type guard (`cmd is Command`) or a cast (`x as T`) that checks less than the whole type | `base::Json`, whatever the TypeScript declaration says: what is only tested with `typeof x === "object"` and later given to a function that takes `unknown` stays `base::Json` up to the place where the source has validated it. Never a strict `base::fromJson<T>` where the source accepts the value as it is: it throws where the source goes on. Such a place gets a comment |
| `x as T` (or a type guard `x is T`) on a value from outside, where the source goes on with it as a `T` (`cmd: cmd` after `isWellFormed(cmd)`) | `base::castJson<T>(x)`: reads the declared fields and passes over keys the type does not declare, as they stay unseen on the object in TypeScript. `base::fromJson<T>` refuses such a key and is for content files |
| `unknown`, `any`, `object`, a value from `JSON.parse` | `base::Json` (`isNumber()`, `asNumber()`, `isArray()`, `asArray()`, `isObject()`, `asObject()`, `x["key"]`, `typeOf()`, `truthy()`) |
| an `object` (or `unknown`) that is only passed on, compared or used as a key, where the code shows which record or union it is | that record or union itself (`base::Opt<Piece>`), never `base::toJson` of it: a new value has a new identity |
| a field whose type is the literal `null` (`info: null` in one alternative of a union) | `base::Null<T>` with the `T` of the other alternative, always `base::none`; a field is never `base::None` |
| a union of plain values, also one that names another union (`ParamValue | ParamValue[] | Range`) | one flat `std::variant` of all alternatives, never a variant inside a variant (reading picks the first alternative whose JSON kind fits) |
| a parameter `Pick<T, 'a' | 'b'>` | a record of those fields, named `<Function><Parameter>`; never the whole `T` |
| `T[]`, `readonly T[]` | `base::Array<T>` |
| `[number, number]` as a field | `base::Array<double>`; a tuple that is returned or taken apart at once: `std::tuple<A, B>` |
| `Uint8Array`, `Int32Array`, `Float64Array`, ... | `base::Uint8Array`, `base::Int32Array`, `base::Float64Array`, ... |
| `Map<K, V>`, `Set<T>`, `WeakMap<K, V>` | `base::Map<K, V>`, `base::Set<T>`, `base::WeakMap<K, V>` |
| `Record<string, V>`, `{ [k: string]: V }` | `base::Record<V>`; `Record<DamageType, V>`: `base::Record<V, DamageType>`; `Record<number, V>`: `base::Record<V, double>` |
| `interface P { x: number }`, `type P = { ... }` | `struct P { double x; };` followed by `CL_FIELDS(P, x);` naming every field in order. A record is always held as `base::Ref<P>` |
| field `x?: T`, parameter `x?: T`, `T \| undefined` | `base::Opt<T> x = base::none;` |
| `T \| null` | `base::Null<T>` (as a field without a default: a literal has to say `base::none`) |
| an interface with an index signature: `interface PlainNode { block: string; [key: string]: unknown }` | `struct PlainNode : base::Record<base::Json> { std::string block; };` with `CL_FIELDS(PlainNode, block);`: the declared fields as fields (`node->block`), every other key through the record (`node->get("sources")`, `node->set("cost", v)`, `node->has(k)`, `node->del(k)`). It becomes a `base::Json` only through `base::toJson(node)` (never `base::Json(*node)`, which is the record part alone and loses `block`); JSON keeps all keys in their order, a declared field that was set only as a field first |
| `interface B extends A`, `A & { y: number }` | `struct B : A { ... };` with `CL_FIELDS_EXTENDS(B, A, y);` |
| an object type written in place (field, return, parameter) | a named struct declared just before: `<Owner><Field>`, `<Function>Result`, `<Function><Parameter>`, first letters upper case (`BalanceDataMitigation`, `NavMaskForResult`) |
| `"a" \| "b"` | `CL_ENUM(Name, a, b);` values `Name::a`, text `base::str(v)`, from text `base::enumFrom<Name>(s)`. Without a name in TypeScript: `<Owner><Field>`. A literal that is no identifier: `CL_ENUM_NAMED(Mode, (_4v4, "4v4"), (not_ready, "not-ready"));` |
| `0 \| 1 \| 2` | `double` |
| `string \| number` | `std::variant<std::string, double>` |
| `A \| B` of object types | `using U = base::Union<A, B>;`. Alternatives written in place become structs `<U><Tag>` (`SimEventCredits`). The doc comment of the union stands above its `using`, a comment inside the union above the alternative it precedes. The field that tells them apart is `CL_ENUM(<U>Tag, ...)`, declared in each alternative with its value as default (`SimEventTag type = SimEventTag::credits;`) and named by `CL_TAG(SimEventCredits, type);` |
| `(x: number) => boolean` | `base::Fn<bool(double)>` |
| an interface of methods | a class of pure virtual methods with `virtual ~Name() = default;` |
| generic function or type | a template, with its body in the header |

A name that is a C++ keyword, or one of `base`, `test`, `cl`, `std`, gets one trailing underscore (`int_`, `default_`,
`base_`); JSON and enum texts drop it again. A package is one namespace, so a name that two files of a package export
is written with a prefix in one of them; the manifest says which (`SearchEvaluation` for `Evaluation` of
`league/search/evaluate.ts`). Nothing else is renamed.

### Values that are shared
| TypeScript | here |
|---|---|
| `{ x: 1, y: 2 }` | `base::make<Point>({.x = 1, .y = 2})`: every field, in declaration order (a missing one does not compile; optional ones may be left out). With a base: `base::make<B>({{.x = 1}, 2})`, the base's fields in the inner braces |
| `{ ...p }`, `{ ...p, x: 5 }` | `base::make<Point>(*p)`; then `copy->x = 5;` as its own statement. Of a Record: `r.clone()`, then `assign(other)` or `set` |
| `p.x`, `p.x = 1` | `p->x`, `p->x = 1` |
| `a = b`, passing, returning an object or list | the same; it is the same object afterwards, as in TypeScript. Parameters take records and containers by value (`base::Ref<Grid> g`, `base::Array<double> path`) |
| `a === b` on objects | `a == b` (identity). Equal contents: `base::deepEqual(a, b)` |
| `x === null`, `x === undefined`, `if (x)` on an object | `x == base::none` or `!x`; `if (x)` |
| `x!`, `x as T` on something optional | `*x` |
| `x?.y ?? d` | `x ? x->y : d` |
| a key of a parameter bag `n.p` (`Record<string, any>`) | read for a comparison, `??` or truthiness (`n.p.side === "enemy"`, `n.p.k ?? 0`, `!== undefined`): `n->p.get("side").orElse(base::Json{})` compared as a `Json` (`== "enemy"`, `.isNumber() && .asNumber() > 0`). `n.p.key as number` used in arithmetic: `n->p["key"].asNumber()`. `asNumber()`/`asString()` stand only where the source has `as T` or behind an `isNumber()`/`isString()` test |
| `a ?? b ?? c` over lookups | each lookup named once (`const auto specific = TABLE().get(k);`), then `a.has() ? *a : b.has() ? *b : c` |
| `x ?? d`, `x ??= v` | `x.orElse(d)` (when `d` is costly or has effects: `x.has() ? *x : d`); `if (!x.has()) x = v;` |
| narrowing `if (s.shape === "disc") { ... s.x ... }` | `if (const auto sDisc = s.tryAs<DiscShape>()) { ... sDisc->x ... }`; where only one alternative is left: `const auto sCapsule = s.as<CapsuleShape>();`. `"key" in s`: `s.is<Alt>()` |
| a field every alternative has (`ev.tick`), `switch (ev.type)` | `CL_GET(ev, tick)`, `switch (CL_GET(ev, type)) { case SimEventTag::death: ... }` |
| `obj[key]` on a record with a computed key | `base::field<double>(obj, key)`, `base::setField(obj, key, v)` |
| `Object.keys(o)`, `Object.values(o)`, `Object.entries(o)`, `key in o`, `delete o[k]` | Record: `o.keys()`, `o.values()`, `o.entries()`, `o.has(k)`, `o.del(k)`. Of a record: `base::toJson(x).asObject()` first. `delete x.field`: `x->field = base::none;` |
| a list or value of a string union where TypeScript accepts it as `string` (`values: STOPS_VALUES` for a `string[]` field) | convert at that place: `STOPS_VALUES().map([](Stops v) { return base::str(v); })`, `base::str(kind)`; the other way `base::enumFrom<Stops>(s)`. The declarations stay as they are |
| an object that is written as JSON for somebody else (a message on the wire, a command that is hashed, a log line): `const out = { id: def.id, root: null }; out.name = n; out.root = root;`, `{ ...roundDeep(state), self, players }`, `d.add ??= []` | its keys stand in the order in which the source made the object: a spread first, then the keys named after it; a key assigned later comes last; a key made by `??=` comes when it is first made. A record writes its fields in declaration order. Where the two differ, the value is a `base::JsonObject` built in the source's order: `const base::JsonObject out{{"id", def->id}, {"root", nullptr}}; out.set("name", n); out.set("root", root);`, `if (!d.has("add")) d.set("add", base::JsonArray{});`. Never a round trip through a record (`base::toJson(record)`, `base::castJson<T>(json)`) on the way to the wire: it reorders the keys. A record that itself goes on the wire and whose literal in the source names the keys in another order than the interface declares them gets `CL_JSON_ORDER(Type, first, second, ...);` after its `CL_FIELDS` (the keys in the order of the literal that makes it) |
| `obj[key as "a" \| "b"]` on a record | `base::field<T>(obj, key)` with the text as it is; a cast to a union of literals declares no enum |
| a literal of a string union: `walk(0, 1, "owner", 0)` | the enum value, `WalkSide::owner`; `base::enumFrom<WalkSide>(s)` is for text that arrives at run time |
| structural typing (an object passed as a type with fewer fields) | build the smaller record: `base::make<Point>({.x = c->x, .y = c->y})`, unless the types are related by `extends` |
| `structuredClone(x)`, `JSON.parse(JSON.stringify(x))` | `base::deepClone(x)` |
| `Object.freeze(x)`, a function that freezes deeply | the value itself: nothing is frozen here. The function keeps its name and its walk over the value and leaves out only the call of `Object.freeze` |
| `JSON.parse(t) as T`, `JSON.stringify(x)`, `JSON.stringify(x, null, 2)` | `base::parse<base::Ref<T>>(t)` (untyped: `base::Json::parse(t)`), `base::stringify(x)`, `base::stringify(x, 2)` |

### Lists, maps, sets
| TypeScript | here |
|---|---|
| `[]`, `[a, b]`, `new Array(n).fill(v)`, `Array.from(it)`, `[...a]`, `[...a, b]` | `base::Array<T>{}`, `base::Array<T>{a, b}`, `base::Array<T>::filled(n, v)`, `base::Array<T>::from(it)`, `a.slice()`, `a.concat(base::Array<T>{b})` |
| `a[i]`, `a.length` | `a[i]`, `a.length()`. Reading outside the list fails loudly; where the TypeScript relies on `undefined` there: `a.get(i)` (an `Opt`) |
| `a[i] = v`, `a[i] += d`, `a[i]++`, `a.length = n` | `a.set(i, v)`, `a.set(i, a[i] + d)`, `a.set(i, a[i] + 1)`, `a.setLength(n)`. `a[i].x = 1` stays `a[i]->x = 1` |
| `push pop shift unshift slice splice concat reverse fill indexOf lastIndexOf includes join map filter find findIndex some every forEach reduce flatMap at` | the same names. `pop`, `shift`, `find`, `at` give an `Opt`: `*a.pop()`. `splice(i, n, ...other)`: `a.splice(i, n, other)`. `f(...args)` otherwise: a loop |
| `a.sort((x, y) => x.id - y.id)`, `a.sort()` | `a.sort([](base::Ref<E> x, base::Ref<E> y) { return x->id - y->id; })`, `a.sort()`: the comparator answers a number, the order is Node's also for comparators that never answer 0 |
| `new Uint8Array(n)`, `new Uint8Array(other)`, `t[i]`, `t[i] = v`, `t.fill(v)` | `base::Uint8Array(n)`, `base::Uint8Array::from(other)`, `t[i]`, `t.set(i, v)`, `t.fill(v)` |
| `new Map()`, `m.get(k)`, `m.set(k, v)`, `m.has(k)`, `m.delete(k)`, `m.size`, `m.keys()`, `[...m.values()]` | `base::Map<K, V>{}`, `m.get(k)` (an `Opt`), `m.set(k, v)`, `m.has(k)`, `m.del(k)`, `m.size()`, `m.keys()`, `m.values().toArray()`. Sets alike: `add`, `has`, `del`, `base::Set<T>::from(list)` |
| `for (const x of list)`, `for (const [k, v] of map)`, `for (const k in o)` | `for (const auto& x : list)`, `for (const auto& [k, v] : map)`, `for (const auto& k : o.keys())`. Order and behaviour while the container changes are JavaScript's |
| `const [a, b] = f()` (tuple), `const { nav, region } = f()` | `const auto [a, b] = f();`; `const auto fResult = f();` and one line per name: `const base::Uint8Array nav = fResult->nav;` |

### Numbers and text
| TypeScript | here |
|---|---|
| `+ - * /`, comparisons | as written, on doubles |
| `a % b` | `base::mod(a, b)` |
| `Math.floor ceil round trunc abs sqrt sign min max imul`, `Math.max(...list)` | `base::floor` ... `base::imul`, `base::max(list)`. Never `std::` or `<cmath>` (`Math.round` rounds halves up; `std::round` does not) |
| `a & b`, `a \| b`, `a ^ b`, `~a`, `a << n`, `a >> n`, `a >>> n`, `x \| 0`, `a \|= b` | `base::bitAnd(a, b)`, `bitOr`, `bitXor`, `bitNot(a)`, `shl`, `shr`, `ushr`, `base::bitOr(x, 0)`, `a = base::bitOr(a, b)` |
| `if (n)`, `!n`, `a - b \|\| c - d`, `if (s)` on a string | `base::truthy(n)`, `!base::truthy(n)`, `base::truthyOr(a - b, c - d)`, `!s.empty()` |
| `Number.isInteger isFinite isNaN`, `Infinity`, `NaN` | `base::isInteger isFinite isNaN`, `base::Infinity`, `base::NaN` |
| `Math.log log10 exp sin cos tan atan atan2 pow hypot fround`, `**`, `Math.PI` | `base::inexact::log` ... (`"base/inexact.h"`); not in `native/sim`, whose angles come from its own table. Allowed in `native/client`, `native/league` and in tests |
| `` `leg ${i} of ${n}` ``, `String(x)`, `x.toString()`, `a + b` on text | `base::cat("leg ", i, " of ", n)`, `base::str(x)`, `a + b` or `base::cat` |
| `Math.fround(x)` | `static_cast<double>(static_cast<float>(x))` (the nearest float, ties to even, as `Math.fround`); only in files that fill `float` fields of the client's seam |
| `n.toExponential(2)` | `base::toExponential(n, 2)` |
| `n.toFixed(2)`, `n.toString(16)`, `Number(s)`, `parseInt(s, 10)`, `parseFloat(s)` | `base::toFixed(n, 2)`, `base::toString(n, 16)`, `base::toNumber(s)`, `base::parseInt(s, 10)`, `base::parseFloat(s)` |
| `s.length`, `s[i]`, `s.charCodeAt(i)`, `slice substring indexOf includes startsWith endsWith padStart padEnd repeat trim toLowerCase toUpperCase replace replaceAll split` | `base::length(s)`, `base::charAt(s, i)`, `base::charCodeAt(s, i)`, `base::slice(s, a, b)` and so on: the method's name as a function with the string first |
| `a < b` on strings, `a.localeCompare(b)` | `base::less(a, b)` (`base::compare` for the number), `base::localeCompare(a, b)` |
| `/^[a-z]+$/.test(s)`, `s.replace(/_/g, " ")`, `re.exec(s)` | `base::RegExp("^[a-z]+$").test(s)`, `base::RegExp("_", "g").replace(s, " ")`, `.exec(s)`. It matches UTF-16 code units as JavaScript does without the `u` flag (`\uXXXX`, `\s`, `.` as JavaScript defines them). Not there: the flags `u`, `m`, `s`, `y`, look-behind, named groups, `\p{...}`, and `i` beyond ASCII; a pattern that needs one of these is written as a loop over `base::toUtf16(text)`, with a comment that says why |
| `s.toUpperCase()`, `s.toLowerCase()` | `base::toUpperCase(s)`, `base::toLowerCase(s)`: ASCII letters only (a deliberate difference: `ß` stays `ß`); text that must be mapped beyond ASCII is named in a comment |

### Functions, classes, control flow
| TypeScript | here |
|---|---|
| `function f(a: number, r = 0.5): T` | `T f(double a, double r = 0.5);` the default in the header only. A default that names another parameter (`mask = g.nav`): `base::Opt<base::Uint8Array> maskArg = base::none` and as the first line `const base::Uint8Array mask = maskArg.has() ? *maskArg : g->nav;` |
| `const n = a * 2` (a number), `const s = x.name` (a string, a boolean) | the type written out: `const double n = a * 2;`, `const std::string s = x->name;`. `const auto` only for records, containers, narrowed alternatives and what a call of `base::` returns |
| the order in which the parts of an expression are evaluated (`f(a(), b())`, `{ x: next(), y: next() }`) | JavaScript evaluates left to right; C++ does not promise it for the arguments of a call. Where two parts both have an effect (they draw from a generator, change state, may throw), give each its own statement in the source's order: `const double x = next(); const double y = next();` and then the call. Fields of a braced record literal are evaluated in order and may stay |
| `const`, `let` | `const`, not `const`. `const` on a list or record still lets you change what it refers to, as in TypeScript |
| `for (let i = 0; i < n; i++)` | `for (double i = 0; i < n; i++)` |
| a function used before its definition | fine: the prototypes at the top of the body file |
| `(x) => x * 2` given to `map`, `sort`, `find`, ... | `[&](double x) { return x * 2; }` with the parameter types written out |
| a function inside a function | `const auto visit = [&](double c) { ... };` placed before its first use and after the variables it uses. Calling itself: `base::Fn<double(double)> depth;` then `depth = [&](double n) { ... };` |
| a closure that is returned or stored | captures by value: `[=]`. A local number or string it shares with others or changes: `const base::Cell<double> count(0);`, `count.get()`, `count.set(v)` |
| a function that returns an object of functions over its locals (`createPrng`) | the interface as a class of pure virtual methods in the header, and in the body file, in `namespace { }`, `class <Function>Object : public <Interface>`: the locals as private members with their names, the first statements as constructor. The function is `return base::create<CreatePrngObject>(seed);` |
| `class X implements I { private n = 0; constructor(private r: number) {} get sum() {...} }`, `new X(2)`, `this` as a value | `class X : public I` with `public:` and `private:`, members with their names, the getter a method `sum()`; `base::create<X>(2)`; `base::self(this)` with `public base::Self` among the bases |
| a module-level value that is not a plain number, boolean or text; module-level state | a function of that name with the value inside: `static base::Array<double> TABLE() { static thread_local const base::Array<double> value = {...}; return value; }`, used as `TABLE()[i]`. A changing number: `base::Cell<double>` the same way. Exported: declared in the header, without `static` |
| `export const CELL = 0.5;`, `const LIMIT = 8;` | header: `inline constexpr double CELL = 0.5;`; body file: `constexpr double LIMIT = 8;`. Text: `inline const std::string NAME = "x";` |
| `switch` on a string union | `switch` on the enum |
| `continue outer;` | the inner loop in a lambda that returns whether to continue: `const bool skip = [&] { ... return true; ... return false; }(); if (skip) continue;` |
| `throw new Error(m)`, `try { } catch (e) { e.message }`, `class E extends Error` | `throw base::Error(m);`, `try { } catch (const base::Error& e) { e.message() }`, `class E : public base::Error` |
| `console.log(x)`, `readFileSync(p, "utf8")`, `performance.now()` | `base::consoleLog(base::cat(x))`, `base::readTextFile(p)`, `base::nowMs()` (`native/base/host.h` has the rest) |
| a parameter that is not used (`_e`) | the parameter without a name: `double /*e*/` |

### Tests
A test file keeps its tests, their names, their order and every assertion one to one: no assertion is merged with
another, weakened (`test::ok(a == b)` for `assert.equal(a, b)` loses the values and compares differently) or dropped,
and arguments stay in their order (actual, expected, message). `port/complete.py` counts each kind of assertion and
the check compares the names of the tests the program runs with those Node runs.

| TypeScript | here |
|---|---|
| `test("name", () => { ... })` | `CL_TEST("name") { ... }`, the name character for character |
| tests made by statements at the top level: `for (const mode of ["4v4", "2v2"]) { test(`first wave (${mode}): ...`, () => { ... }); }` | `CL_TESTS() { for (const auto& mode : base::Array<std::string>{"4v4", "2v2"}) { test::add(base::cat("first wave (", mode, "): ..."), [=] { ... }); } }`: the same statements inside one `CL_TESTS()` block at the same place in the file, each test's body a lambda that captures by value; lambdas inside a test body capture by reference |
| `test("name", async () => { ... await f() ... })` | `CL_TEST("name") { ... f() ... }`: what a test calls is synchronous here |
| `assert.equal(a, b, m)`, `assert.notEqual`, `assert.ok(x, m)` | `test::equal(a, b, m)`, `test::notEqual`, `test::ok(x, m)` |
| `assert.deepEqual(path, [44, 22])`, `assert.notDeepEqual` | `test::deepEqual(path, base::Array<double>{44, 22})`, `test::notDeepEqual` |
| `assert.throws(() => f(), /text/)`, `assert.match(s, /re/)`, `assert.fail(m)` | `test::throws([&] { f(); }, "text")`, `test::match(s, "re")` (the pattern as a raw string where it has backslashes: `R"(\d+ effect)"`), `test::fail(m)` |
| an assertion that an object is frozen: `assert.ok(Object.isFrozen(p.def), m)`, `assert.throws(() => { p.def.id = "x"; })` on a frozen object | `test::frozen(m);` in its place, one for each such assertion (nothing is frozen here; the check counts them) |
| `assert.equal(x, null)`, `assert.equal(x, undefined)` | `test::equal(x, base::none)` |
| a function or constant the test file declares for itself | above the tests, `static`, with its name and comment |
| `import { scene } from "./helpers.ts"` | `#include "tests/sim/helpers.h"`: test support is translated once and never copied into a test |
| `join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..", "content", "x.json")`, a path into `content/` | `base::contentPath("x.json")` |
| a test that reads files of the repository: `readdirSync(dir)`, `readdirSync(dir, { recursive: true })`, `statSync(p).isDirectory()`, `join(ROOT, "docs", "x.md")` | `base::readDir(dir)`, `base::readDirRecursive(dir)`, `base::isDirectory(p)`, `base::repoPath("docs/x.md")`; `base::repoPath("packages/sim/src")` for the TypeScript sources a test inspects |
| `Math.hypot(a, b)`, `Math.sin`, `Math.cos`, `Math.PI` in a test | `base::inexact::hypot(a, b)` ... (`"base/inexact.h"`; tests may include it, the rules core may not) |

## 3. The worked example

Read these pairs side by side before you write; they are in the tree and pass every check.

| TypeScript | C++ | shows |
|---|---|---|
| `packages/sim/src/math/prng.ts` (27 lines) | `native/sim/math/prng.h`, `prng.cpp` | a small file: an interface of methods, a function that returns an object of closures, bit operations |
| `packages/sim/src/world/grid.ts` (303 lines) | `native/sim/world/grid.h`, `grid.cpp` | a larger file: records, typed arrays, a union narrowed, a tuple returned, a function inside a function, a default that names another parameter, prototypes, file-local constants |
| `packages/sim/src/world/pathfind.ts` | `native/sim/world/pathfind.h`, `pathfind.cpp` | lists changed in place, a result that may be `null` |
| `packages/sim/src/content/data.ts` | `native/sim/content/data.h`, `data.cpp` | a file of types: enums, a union with its tag, `extends`, optional and nullable fields, object types written in place, `unknown` |
| `packages/sim/test/pathfind.test.ts` | `native/tests/sim/pathfind.test.cpp` | a test file |

The small one, complete. TypeScript:
```ts
export interface Prng {
  /** Uniform in [0, 1). */
  next(): number;
  /** Uniform integer in [0, n). */
  int(n: number): number;
}

export function createPrng(seed: number): Prng {
  let a = seed >>> 0;
  function next(): number {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  }
  return {
    next,
    int(n: number): number {
      return Math.floor(next() * n);
    },
  };
}
```
`native/sim/math/prng.h` (after the leading comment, `#pragma once` and `#include "base/base.h"`):
```cpp
namespace cl::sim {

class Prng {
 public:
  virtual ~Prng() = default;
  /** Uniform in [0, 1). */
  virtual double next() = 0;
  /** Uniform integer in [0, n). */
  virtual double int_(double n) = 0;
};

base::Ref<Prng> createPrng(double seed);

}  // namespace cl::sim
```
`native/sim/math/prng.cpp` (after the leading comment and `#include "sim/math/prng.h"`):
```cpp
namespace cl::sim {

namespace {

class CreatePrngObject : public Prng {
 public:
  explicit CreatePrngObject(double seed) : a(base::ushr(seed, 0)) {}

  double next() override {
    a = base::ushr(a + 0x6d2b79f5, 0);
    double t = a;
    t = base::imul(base::bitXor(t, base::ushr(t, 15)), base::bitOr(t, 1));
    t = base::bitXor(t, t + base::imul(base::bitXor(t, base::ushr(t, 7)), base::bitOr(t, 61)));
    return base::ushr(base::bitXor(t, base::ushr(t, 14)), 0) / 4294967296;
  }

  double int_(double n) override { return base::floor(next() * n); }

 private:
  double a;
};

}  // namespace

base::Ref<Prng> createPrng(double seed) {
  return base::create<CreatePrngObject>(seed);
}

}  // namespace cl::sim
```
From the larger one, the places where the forms differ most (`grid.ts` on the left of each arrow):
```cpp
// export interface Grid { cell: number; ... open: Uint8Array; ... }   ->   grid.h
struct Grid {
  double cell;
  ...
  /** 1 = ground. Walls (0) block movement and line of sight. */
  base::Uint8Array open;
  ...
};
CL_FIELDS(Grid, cell, cols, rows, width, height, open, free, nav, region, regionCount, navMid, regionMid, navLarge, regionLarge, cover);

// function insideShape(s: WalkShape, x: number, y: number): boolean { if (s.shape === "disc") { const dx = x - s.x; ...
static bool insideShape(WalkShape s, double x, double y) {
  if (const auto sDisc = s.tryAs<DiscShape>()) {
    const double dx = x - sDisc->x;
    const double dy = y - sDisc->y;
    return dx * dx + dy * dy <= sDisc->r * sDisc->r;
  }
  const auto sCapsule = s.as<CapsuleShape>();
  ...

// const free = new Uint8Array(open);  for (const f of footprints) { ... free[cy * cols + cx] = 0; }
  const base::Uint8Array free = base::Uint8Array::from(open);
  for (const auto& f : footprints) {
    ...
        if (dx * dx + dy * dy <= f->r * f->r) free.set(cy * cols + cx, 0);

// const { region, regionCount } = labelRegions(nav, cols, rows);
  const auto labelRegionsResult = labelRegions(nav, cols, rows);
  const base::Int32Array region = labelRegionsResult->region;
  const double regionCount = labelRegionsResult->regionCount;

// function visit(c: number): void { ... }   declared after the loop that calls it, changing `count` and `stack`
  const auto visit = [&](double c) {
    if (nav[c] == 1 && region[c] == -1) {
      region.set(c, count);
      stack.push(c);
    }
  };

// const c = stack.pop() as number;  const cx = c % cols;  const cy = (c - cx) / cols;
      const double c = *stack.pop();
      const double cx = base::mod(c, cols);
      const double cy = (c - cx) / cols;
```

## 4. Files outside the rules

No rule here covers `async`, `await`, `Promise`, timers, workers, sockets, HTTP, child processes, `process`, or a
JavaScript library (`ws`, `wasmoon`). A file that needs them is not translated by these rules: it gets a design. That
is every file of `packages/server/src` except `index.ts`; in `packages/script-host/src` `vm`, `host`, `worker`,
`worker-entry`, `native-runtime`, `node`, `env`, `performance`; in `packages/league/src` the files of `cli/` and
those that start processes, workers or asynchronous runs. A file that turns out to need one of these and has no
design waits for one; none is invented on the way.

## 4a. The league (`packages/league`): what section 4 excludes is ruled here

For a file of `packages/league/src` or `packages/league/test` this section goes before section 4: the league's files
are translated by rule. Nothing waits here: the pools (`search/pool.h`, `meta/luaPool.h`) and the script host
(`native/script`) answer when the work is done, so an `async` function is a plain function. What the league took from
Node is in `native/league/host.h` (`#include "league/host.h"`) and `native/base/host.h`. Worked example:
`packages/league/src/rates.ts` and `native/league/rates.h`, `rates.cpp`.

| TypeScript | here |
|---|---|
| `async function f(): Promise<T>`, `async (x) => { ... }` | `T f()`, `[&](X x) { ... }`: the same function without `async` |
| `Promise<T>` as a type (result, field, parameter) | `T`; `Promise<void>` is `void` |
| `await x` | `x` |
| `await Promise.all(list.map(async (x) => f(x)))` | `list.map([&](X x) { return f(x); })`, one after the other in the list's order; without a result: a loop |
| `p.then((v) => g(v))` | `g(p)` as the next statement |
| a module-level promise that keeps a result (`let kitsPromise: Promise<Kits> \| null = null`) | a module-level `base::Cell<base::Null<Kits>>` by the rule for module-level state, under the same name; the function that fills it computes on the first call |
| `pool.run(jobs)`, `pool.stats.played`, `pool.workers`, `await pool.close()` | `pool->run(jobs)`, `pool->stats->played`, `pool->workers`, `pool->close()` (`Pool` and `LuaPool` are classes with the methods `run` and `close` and the fields `stats`, `workers`/`processes`) |
| an object literal given where a `Pool` or `LuaPool` is expected (a made-up pool in a test: `{ workers: 0, stats, async run(jobs) {...}, async close() {} }`) | in a `namespace { }` before its use, a class `<Name>Object : public Pool` (`<Name>` the function or variable it is made for, first letter upper case) that overrides `run` and `close`, takes what the literal's functions use of their surroundings through its constructor, and sets `workers` and `stats` there; made with `base::create<...>(...)` |
| `process.env.X`, `process.env.X ?? d` | `getEnv("X")` (a `base::Opt<std::string>`), `getEnv("X").orElse(d)` |
| `process.env.X = v`, `delete process.env.X` | `setEnv("X", v)`, `deleteEnv("X")` |
| `process.hrtime.bigint()`, `Number(process.hrtime.bigint() - started) / 1e9`, `Number(process.hrtime.bigint()) / 1e9` | `base::nowMs()`, `(base::nowMs() - started) / 1000`, `base::nowMs() / 1000` |
| `Date.now()`, `new Date().toISOString()` | `dateNow()`, `isoDate(dateNow())` |
| `process.stdout.write(t)`, `process.stderr.write(t)`, `console.error(t)` | `writeStdout(t)`, `writeStderr(t)`, `base::consoleError(t)` |
| `appendFileSync(p, t)`, `mkdirSync(p, { recursive: true })`, `existsSync`, `writeFileSync`, `readdirSync(p)` | `appendTextFile(p, t)`, `makeDirectory(p)`, `base::fileExists`, `base::writeTextFile`, `base::readDir(p)` (already sorted; a `.sort()` after it stays) |
| `join(a, b)`, `dirname(p)`, `resolve(p)` of `node:path` | `joinPath(a, b)`, `dirname(p)`, `resolvePath(p)` |
| `availableParallelism()` | `availableParallelism()` |
| a path built from `import.meta.url` (`join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..", "content")`, `packagesDir`) | in `content.ts`, `CONTENT_DIR` is the function `CONTENT_DIR()` (already declared); a file that imports `CONTENT_DIR` uses `CONTENT_DIR()` as written (`join(CONTENT_DIR, "scripts")` is `joinPath(CONTENT_DIR(), "scripts")`). Built anew from `import.meta.url` into `content/`: `base::contentPath(...)`; anywhere else in the repository: `base::repoPath(...)` |
| `Math.log`, `Math.exp`, `Math.log10`, `Math.sin`, `Math.cos`, `Math.pow` | `base::inexact::log` ... (`"base/inexact.h"`): they give V8's bits |
| `JSON.stringify(values, keys)` with a list of keys | a new `base::Record` filled in the order of `keys` with those keys of `values`, then `base::stringify` of it |
| `err instanceof Error ? (err.stack ?? err.message) : String(err)` in a `catch (err)` | `catch (const base::Error& err)` and `err.message()` |
| `import("../src/x.ts")` (a dynamic import in a test) | the include at the top, the names used directly |

**A command (`cli/<name>.ts`, `hunt/calibrate.ts`).** Its header is given and frozen: `double <name>Main(base::Array<std::string> argv);`
(`huntCalibrateMain` for `hunt/calibrate.ts`). The body file translates everything above `main` by the rules; `main`
itself becomes that function, with `process.argv.slice(2)` read as `argv` and the number it returns (or sets as
`process.exitCode`) as its result; a `main` that returns nothing returns 0. The last statement of the file, which
starts `main` and turns an error into exit code 1 (`main().then(...)`, `try { process.exitCode = main(); } catch ...`,
`if (process.argv[1]?.endsWith(...)) await main();`), is left out: `native/league/cli/main.cpp` does that for every
command. Texts stay as they are, also where they name `node packages/league/src/cli/...`.

**Single files.**
- `content.ts`: `mergeBalance(balance, JSON.parse(balancePatch) as unknown)` takes the patch as `base::Json::parse(balancePatch)`.
- `scriptLeague.ts`, `codeFingerprint`: the code that decides a match is the C++ code here. `packagesDir` is
  `base::repoPath("native")`; the directories are `native/sim`, `native/bots`, `native/script`, and
  `content/scripts` (`joinPath(CONTENT_DIR(), "scripts")`); the pattern is `\.(h|cpp|lua|json)$`; the four files are
  `league/match.cpp`, `league/scripts.cpp`, `league/log.cpp`, `league/replay.cpp`. Everything else as written.
- `scripts.ts`: `createRuntime()`, `startScriptHost`, `createScriptHost`, `loadScript` are those of `native/script`
  (`script/host.h`, `script/node.h`), synchronous.
- `hunt/combatSearch.ts`: the deadline compares `dateNow()`.
- Tests: `test("name", async () => ...)` is a plain `CL_TEST`; a test that changes `process.env` uses `setEnv` and
  `deleteEnv` as written (the environment is the thread's own, so the tests of one program do not meet).

## 5. When a file is done

1. Every exported name of the TypeScript file exists here, every function has its whole body, every comment is there.
2. `port/check.sh <file>` prints `ok`. For a test file it also links and runs the tests; `blocked: ...` means
   the file passed and what it links with is not written yet.
3. Only the file itself changed. If a declaration of another file cannot work (a type that does not fit, a missing
   field), that is noted with the reason; the other file is not edited along the way.

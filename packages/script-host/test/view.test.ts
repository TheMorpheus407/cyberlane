import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { test } from 'node:test';
import { Interner, Writer } from '../src/codec.ts';
import { decoderLua, encodeView, EVENTS, VIEW } from '../src/schema.ts';
import type { Struct } from '../src/schema.ts';
import { PRELUDE_SOURCE } from '../src/stdlib.generated.ts';
import { LuaVm } from '../src/vm.ts';
import { generateWasm } from '../scripts/embed-wasm.ts';
import { generateEncoder } from '../scripts/embed-encoder.ts';
import { encodeViewFast } from '../src/encoder.generated.ts';
import { sha256Hex } from '../src/sha256.ts';
import { NATIVE_RUNTIME_HASH } from '../src/native-fingerprint.generated.ts';
import { preludeForVariant } from '../src/performance.ts';

// The original Lua builder stays in schema.ts as the oracle. Its generic decoder is unchanged in the prelude.
const ANY = PRELUDE_SOURCE.slice(PRELUDE_SOURCE.indexOf('local function any(b, p)'), PRELUDE_SOURCE.indexOf('-- The header of a packet'));
const COMPARE = `
local source = ...
local s_byte, s_unpack = string.byte, string.unpack
local S = {}
local EMPTY_MAP = setmetatable({}, { __mode = 'k' })
${ANY}
local old = assert(load(source, '=old.view', 't', {}))(s_unpack, S, any, s_byte)
local function equal(a, b)
  assert(type(a) == type(b), 'value type differs')
  if type(a) == 'table' then
    assert(getmetatable(a) == nil and getmetatable(b) == nil, 'plain tables')
    assert(not rawequal(a, b), 'independent tables')
    assert(#a == #b and rawlen(a) == rawlen(b), 'length differs')
    local na, nb = 0, 0
    for key, value in next, a do na=na+1; equal(value, rawget(b,key)) end
    for _ in next, b do nb=nb+1 end
    assert(na == nb, 'next/pairs keys differ')
  elseif type(a) == 'number' then
    assert(math.type(a) == math.type(b), 'integer/float subtype differs')
    assert(string.pack('d', a) == string.pack('d', b), 'number bits differ')
  else assert(a == b, 'scalar differs') end
end
local previous, snapshot
local function absent(value, id, seen)
  if type(value) ~= 'table' or seen[value] then return end
  seen[value] = true
  assert(rawget(value, 'id') ~= id, 'departed entity reachable from current view')
  assert(rawget(value, 'poison') == nil, 'previous record leaked into current view')
  for key, child in next, value do absent(key, id, seen); absent(child, id, seen) end
  absent(getmetatable(value), id, seen)
end
return function(native, packet)
  local reset, n, p = s_unpack('<BI2', packet)
  if reset ~= 0 then for key in pairs(S) do S[key] = nil end end
  local at = #S
  for i=1,n do S[at+i], p = s_unpack('<s2', packet, p) end
  local fresh, old_end = old(packet, p)
  local current, new_end = native(packet, p, S, EMPTY_MAP)
  collectgarbage('collect')
  assert(old_end == #packet+1 and old_end == new_end, 'reader position differs')
  equal(fresh, current)
  if current.window == 3 then absent(current, 43, {}) end
  if previous then
    equal(snapshot, previous)
    assert(not rawequal(current, previous) and not rawequal(current.self, previous.self))
    for _, a in ipairs(current.entities) do for _, b in ipairs(previous.entities) do assert(not rawequal(a,b)) end end
  end
  fresh.self.x, current.self.x = 123456, 123456
  if fresh.entities[1] then fresh.entities[1].poison, current.entities[1].poison = true, true end
  previous, snapshot = current, fresh
  return 'ok'
end`;

function fixture(shape: Struct): Record<string, unknown> {
  const value: Record<string, unknown> = {};
  for (const field of shape.fields) {
    switch(field.kind) {
      case 'int': case 'oint': value[field.name]=42;break;
      case 'num': case 'onum': value[field.name]=-0;break;
      case 'str': case 'ostr': value[field.name]='A\0B🙂'.repeat(20);break;
      case 'bool': value[field.name]=true;break;
      case 'obool': value[field.name]=false;break;
      case 'struct': case 'ostruct': value[field.name]=fixture(field.of!);break;
      case 'list': case 'olist': value[field.name]=[fixture(field.of!),fixture(field.of!)];break;
      case 'nums': value[field.name]=[0,1,-0,Math.PI];break;
      case 'any': value[field.name]={empty:{},list:[],holes:[1,null,3,null],leadingHoles:[null,1,null,2,null],nested:[false,0,-0,'🙂\0'.repeat(1000)],'key\0after':7};break;
      case 'events': value[field.name]=[...EVENTS.map(event=>({type:event.name,...fixture(event)})),{type:'future',tick:42,nested:{empty:{},'key\0after':9},list:[false,1,-0]}];break;
    }
  }
  return value;
}

test('native view: appearing, changing and disappearing units match the fresh Lua builder bit for bit', async()=>{
  const vm=await LuaVm.create({memoryBytes:64*1024*1024});
  vm.beginBudget(20_000_000);
  const boot=vm.call(vm.compile(COMPARE,'=compare.views'),[decoderLua()],true);
  assert.ok(boot.ok,boot.ok?'':boot.message);
  if(!boot.ok)return;
  const compare=Number(boot.value), native=vm.viewDecoder();
  const strings=new Interner(),body=new Writer(65536), fastStrings=new Interner(),fastBody=new Writer(65536);
  const view=fixture(VIEW), entity=(view.entities as Record<string,unknown>[])[0];
  const sequence=[[],[entity,{...entity,id:43}],[{...entity,x:19,casting:null,targetId:undefined,sourceId:null,effects:[]}],[],[{...entity,x:2,program:undefined,lane:null}]];
  for(let window=0;window<sequence.length;window++){
    const snapshot={...view,tick:window*3,window,entities:sequence[window],winner:window===4?'A':undefined};
    strings.begin();body.reset();fastStrings.begin();fastBody.reset();
    encodeView(body,strings,snapshot);encodeViewFast(fastBody,fastStrings,snapshot);
    assert.deepEqual(body.done(),fastBody.done());assert.deepEqual(strings.finish(),fastStrings.finish());
    vm.beginBudget(20_000_000);
    const result=vm.call(compare,[{ref:native},[strings.finish(),body.done()]]);
    assert.deepEqual(result,{ok:true,value:'ok'},`window ${window}`);
  }
});

test('public reader runtime: the original allocator still halts caught allocation failures within the cap',async()=>{
  const vm=await LuaVm.create({memoryBytes:64*1024*1024});
  vm.beginBudget(1_000_000);
  const fn=vm.compile(`local ok = pcall(function() local t={} for i=1,100000 do t[i]=string.rep('x',256) end end) while true do end`,'=memory');
  vm.memoryLimit=vm.memoryUsed+65536;
  const result=vm.call(fn,[]);
  assert.ok(!result.ok);
  if(!result.ok)assert.equal(result.kind,'memory',result.message);
  assert.ok(vm.memoryPeak<=vm.memoryLimit);
});

test('generated: native WASM matches the pinned runtime and current view schema',()=>{
  const current=readFileSync(fileURLToPath(new URL('../src/view.generated.wasm',import.meta.url).href));
  assert.deepEqual(new Uint8Array(current),generateWasm(),'run node packages/script-host/scripts/embed-wasm.ts');
  assert.equal(sha256Hex(current), NATIVE_RUNTIME_HASH, 'native package fingerprint matches the artifact');
  assert.equal(readFileSync(fileURLToPath(new URL('../src/encoder.generated.ts',import.meta.url).href),'utf8'),generateEncoder());
});

test('baseline prelude removes only GC tuning and early host-reference release', () => {
  const source = preludeForVariant(PRELUDE_SOURCE, 'baseline');
  assert.ok(!source.includes('collectgarbage("generational"'));
  assert.ok(!source.includes('H.view, H.index = nil, nil'));
  assert.ok(source.includes('local decode_view = assert(load(decoder_source'));
  assert.equal(preludeForVariant(PRELUDE_SOURCE, 'pure'), PRELUDE_SOURCE);
});


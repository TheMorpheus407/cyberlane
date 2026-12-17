-- Host prelude. Trusted code: it runs once per Lua state with the real global table, before any script code,
-- and builds the world a script lives in.
--
--   * the sandbox: a new global table that holds only the functions listed below;
--   * `require` for the modules of the locked package and for the helper library, and for nothing else;
--   * the decoders that turn a packet from the host into tables;
--   * the entry points the host calls: add a module, start, window.
--
-- Everything the prelude needs from the standard library is taken into locals here, so that nothing a script
-- does to its own `string` or `table` can change what the prelude does.
local decoder_source, host_call = ...

local type, tostring, tonumber, select, error, pcall, xpcall = type, tostring, tonumber, select, error, pcall, xpcall
local pairs, ipairs, next, rawget, rawset, rawequal, rawlen = pairs, ipairs, next, rawget, rawset, rawequal, rawlen
local setmetatable, getmetatable, assert, load = setmetatable, getmetatable, assert, load
local collectgarbage = collectgarbage
collectgarbage("generational", 240, 1000)
local s_unpack, s_byte, s_format, s_sub, s_rep, s_find, s_gsub, s_len = string.unpack, string.byte, string.format, string.sub, string.rep, string.find, string.gsub, string.len
local t_concat, t_sort, t_move, t_unpack, t_pack = table.concat, table.sort, table.move, table.unpack, table.pack
local m_type, m_huge, m_random, m_randomseed = math.type, math.huge, math.random, math.randomseed
local traceback = debug.traceback

-- ---- the sandbox ---------------------------------------------------------------------------------------------

local LIMIT_TEXT = 1024 * 1024 -- bytes a single string.rep may produce
local LIMIT_SORT = 100000 -- elements table.sort accepts
local LIMIT_MOVE = 1000000 -- elements table.move accepts

local function copy_fields(from, names)
  local out = {}
  for i = 1, #names do out[names[i]] = from[names[i]] end
  return out
end

local env = {}
env._G = env
env._VERSION = _VERSION

for _, name in ipairs({
  "assert", "error", "getmetatable", "ipairs", "next", "pairs", "pcall", "rawequal", "rawget", "rawlen", "rawset",
  "select", "tonumber", "tostring", "type",
}) do
  env[name] = _G[name]
end

-- Two places where Lua runs code with the count hook switched off, which would put that code beyond the
-- instruction budget. Both are closed here.
--
-- Finalizers: the collector calls __gc with hooks disabled. A metatable that carries __gc is refused. (Lua
-- looks for __gc at the moment the metatable is set, so adding the field later has no effect.)
env.setmetatable = function(t, mt)
  if type(mt) == "table" and rawget(mt, "__gc") ~= nil then
    error("setmetatable: __gc is not available to scripts (finalizers run outside the instruction budget)", 2)
  end
  return setmetatable(t, mt)
end
-- Message handlers: when the budget runs out, the error is raised from inside the hook, and a handler given to
-- the real xpcall would run right there, inside the hook. This xpcall calls the handler after the protected
-- call has returned. The handler still receives the error value; it no longer runs at the place of the error.
env.xpcall = function(f, handler, ...)
  if type(handler) ~= "function" then error("xpcall needs a message handler", 2) end
  local results = t_pack(pcall(f, ...))
  if results[1] then return t_unpack(results, 1, results.n) end
  return false, handler(results[2])
end

-- Left out on purpose: dofile, loadfile, load, loadstring (no code that is not in the locked package),
-- require and package (replaced below), io, os, debug, string.dump, collectgarbage (except "count").

env.math = copy_fields(math, {
  "abs", "acos", "asin", "atan", "ceil", "cos", "deg", "exp", "floor", "fmod", "huge", "log", "max", "maxinteger",
  "min", "mininteger", "modf", "pi", "rad", "random", "sin", "sqrt", "tan", "tointeger", "type", "ult",
})
-- Without an argument Lua would seed from the clock; a script's random stream is a function of its seed.
env.math.randomseed = function(seed)
  if m_type(seed) ~= "integer" then error("math.randomseed needs a whole number", 2) end
  m_randomseed(seed)
end

-- Pattern matching is left out: a pattern can take exponential time inside one library call, where no
-- instruction budget reaches. `find` searches for plain text.
env.string = copy_fields(string, { "byte", "char", "format", "len", "lower", "pack", "packsize", "reverse", "sub", "unpack", "upper" })
env.string.rep = function(s, n, sep)
  if type(s) == "number" then s = tostring(s) end
  if type(s) ~= "string" or type(n) ~= "number" then error("string.rep needs a text and a count", 2) end
  if n > 0 and (#s + (sep and #sep or 0)) * n > LIMIT_TEXT then error("string.rep: the result would be larger than 1 MB", 2) end
  return s_rep(s, n, sep)
end
env.string.find = function(s, sub, init)
  return s_find(s, sub, init, true)
end

env.table = copy_fields(table, { "concat", "insert", "pack", "remove", "unpack" })
env.table.sort = function(t, cmp)
  if #t > LIMIT_SORT then error("table.sort: more than " .. LIMIT_SORT .. " elements", 2) end
  return t_sort(t, cmp)
end
env.table.move = function(a1, f, e, t, a2)
  if type(f) ~= "number" or type(e) ~= "number" then error("table.move needs numbers", 2) end
  if e - f > LIMIT_MOVE then error("table.move: more than " .. LIMIT_MOVE .. " elements", 2) end
  if a2 ~= nil then return t_move(a1, f, e, t, a2) end
  return t_move(a1, f, e, t)
end

env.utf8 = copy_fields(utf8, { "char", "charpattern", "codepoint", "codes", "len", "offset" })
env.coroutine = copy_fields(coroutine, { "close", "create", "isyieldable", "resume", "running", "status", "wrap", "yield" })

env.collectgarbage = function(what)
  if what == nil or what == "count" then return collectgarbage("count") end
  error('collectgarbage: only "count" is available to scripts', 2)
end

-- Methods on texts ("abc"):upper() go through the metatable of the string type. It gets the sandbox's table,
-- and it is locked so that a script can neither read nor replace it.
do
  local smt = getmetatable("")
  smt.__index = env.string
  smt.__metatable = false
end

-- ---- output of a window ----------------------------------------------------------------------------------------

local H = {} -- shared with the API module (api.lua); never reachable from script code
H.env = env
H.queue = {} -- commands of this window
H.pings = {}
H.says = {}
H.draws = {}
H.logs = {}

local LOG_LINES = 200 -- per window
local LOG_CHARS = 500 -- per line

local function log(...)
  local logs = H.logs
  if #logs >= LOG_LINES then return end
  local n = select("#", ...)
  local parts = {}
  for i = 1, n do parts[i] = tostring((select(i, ...))) end
  local line = t_concat(parts, "\t")
  if #line > LOG_CHARS then line = s_sub(line, 1, LOG_CHARS) .. "..." end
  logs[#logs + 1] = line
end
env.print = log
H.log = log

-- ---- tables to text (what the host reads back) ----------------------------------------------------------------

local JSON_DEPTH = 40
local JSON_BYTES = 512 * 1024

-- A Lua table without entries does not say whether it is a list or a table of named fields, and the host has
-- to know when the table comes back in a command (an amount without parts in a Program definition is the
-- case that matters). Tables that arrived from the host as empty tables of named fields are remembered here,
-- and so are their copies and their read-only wrappers.
local EMPTY_MAP = setmetatable({}, { __mode = "k" })

local escapes = { ['"'] = '\\"', ["\\"] = "\\\\", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t" }
local function escape(c)
  return escapes[c] or s_format("\\u%04x", s_byte(c))
end

local function json_into(out, v, depth)
  local tv = type(v)
  if tv == "number" then
    if m_type(v) == "integer" then
      out[#out + 1] = s_format("%d", v)
    else
      if v ~= v or v == m_huge or v == -m_huge then error("a command contains a number that is not finite", 0) end
      out[#out + 1] = s_format("%.17g", v)
    end
  elseif tv == "string" then
    out[#out + 1] = '"' .. s_gsub(v, '[%c"\\]', escape) .. '"'
  elseif tv == "boolean" then
    out[#out + 1] = v and "true" or "false"
  elseif tv == "table" then
    if depth > JSON_DEPTH then error("a command is nested deeper than " .. JSON_DEPTH .. " tables", 0) end
    local n = #v
    local count = 0
    for _ in pairs(v) do count = count + 1 end
    if count == 0 and EMPTY_MAP[v] then
      -- Came from the host as a table without fields, and goes back as one.
      out[#out + 1] = "{}"
    elseif count == n then
      -- A list; an empty table a script made counts as an empty list.
      out[#out + 1] = "["
      for i = 1, n do
        if i > 1 then out[#out + 1] = "," end
        json_into(out, v[i], depth + 1)
      end
      out[#out + 1] = "]"
    else
      out[#out + 1] = "{"
      local first = true
      for k, x in pairs(v) do
        if type(k) ~= "string" then error("a command has a table that mixes list entries and named fields", 0) end
        local tx = type(x)
        if tx == "number" or tx == "string" or tx == "boolean" or tx == "table" then
          if not first then out[#out + 1] = "," end
          first = false
          out[#out + 1] = '"' .. s_gsub(k, '[%c"\\]', escape) .. '":'
          json_into(out, x, depth + 1)
        end
      end
      out[#out + 1] = "}"
    end
  else
    out[#out + 1] = "null"
  end
end

local function to_json(v)
  local out = {}
  json_into(out, v, 0)
  local text = t_concat(out)
  if #text > JSON_BYTES then error("the commands of one window are larger than " .. JSON_BYTES .. " bytes", 0) end
  return text
end
H.to_json = to_json

local function flush()
  local q, pings, says, draws, logs = H.queue, H.pings, H.says, H.draws, H.logs
  if #q == 0 and #pings == 0 and #says == 0 and #draws == 0 and #logs == 0 then return "" end
  local text = to_json({ c = q, p = pings, s = says, d = draws, l = logs })
  H.queue, H.pings, H.says, H.draws, H.logs = {}, {}, {}, {}, {}
  return text
end

-- ---- packets from the host -------------------------------------------------------------------------------------

local S = {} -- interned texts by number

local function any(b, p)
  local tag = s_byte(b, p)
  if tag == 4 then
    return s_unpack("<i4", b, p + 1)
  elseif tag == 3 then
    return s_unpack("<d", b, p + 1)
  elseif tag == 5 then
    local i, q = s_unpack("<I2", b, p + 1)
    return S[i], q
  elseif tag == 8 then
    local n, q = s_unpack("<I4", b, p + 1)
    local t = {}
    if n == 0 then EMPTY_MAP[t] = true end
    for _ = 1, n do
      local k, v
      k, q = s_unpack("<I2", b, q)
      v, q = any(b, q)
      t[S[k]] = v
    end
    return t, q
  elseif tag == 7 then
    local n, q = s_unpack("<I4", b, p + 1)
    local t = {}
    for i = 1, n do t[i], q = any(b, q) end
    return t, q
  elseif tag == 6 then
    return s_unpack("<s4", b, p + 1)
  elseif tag == 2 then
    return true, p + 1
  elseif tag == 1 then
    return false, p + 1
  end
  return nil, p + 1
end

-- The header of a packet: a reset flag and the texts this packet introduces.
local function header(b)
  local reset, n, p = s_unpack("<BI2", b, 1)
  if reset ~= 0 then
    for k in pairs(S) do S[k] = nil end
  end
  local at = #S
  for i = 1, n do
    S[at + i], p = s_unpack("<s2", b, p)
  end
  return p
end

local decode_view = assert(load(decoder_source, "=host.decoders", "t", {}))(s_unpack, S, any, s_byte)

local function unpack_packet(b)
  local v = any(b, header(b))
  return v
end
H.unpack_packet = unpack_packet
H.host_call = host_call

-- ---- read-only tables ------------------------------------------------------------------------------------------
-- Builds are sent only when they change, and the same tables are handed out window after window. A script that
-- changed one would see its own change next window, so they are wrapped: reading works as usual (fields, #,
-- pairs, ipairs), writing raises an error that says what to do instead.

local function read_only_error()
  error("this table belongs to the view and is read-only; make a copy with cyberlane.copy(t) and change that", 2)
end

local function read_only(t)
  for k, v in next, t do
    if type(v) == "table" then t[k] = read_only(v) end
  end
  local wrapper = setmetatable({}, {
    __index = t,
    __newindex = read_only_error,
    __len = function() return #t end,
    __pairs = function() return next, t, nil end,
    __metatable = false,
  })
  if EMPTY_MAP[t] then EMPTY_MAP[wrapper] = true end
  return wrapper
end

local function copy(v)
  if type(v) ~= "table" then return v end
  local out = {}
  if EMPTY_MAP[v] then EMPTY_MAP[out] = true end
  for k, x in pairs(v) do out[k] = copy(x) end
  return out
end
H.copy = copy

-- ---- modules ---------------------------------------------------------------------------------------------------

local sources = {} -- module name -> source text; filled by the host before the start, then closed
local loaded = {}
local loading = {}
local closed = false

local function require(name)
  if type(name) ~= "string" then error("require needs a module name", 2) end
  local m = loaded[name]
  if m ~= nil then return m end
  local source = sources[name]
  if source == nil then
    error('module "' .. name .. '" is not part of this script package (declare it under "modules" in the manifest)', 2)
  end
  if loading[name] then error('modules require each other in a circle: "' .. name .. '"', 2) end
  loading[name] = true
  -- Text only ("t"): a precompiled chunk is refused by the loader.
  local chunk, why = load(source, "@" .. name, "t", env)
  if not chunk then
    loading[name] = nil
    error(why, 0)
  end
  local result = chunk(name)
  loading[name] = nil
  if result == nil then result = true end
  loaded[name] = result
  return result
end
env.require = require

-- ---- entry points ----------------------------------------------------------------------------------------------

local builds = {} -- seat -> read-only build
local callbacks = env
local main_name = "main"

local function add_module(name, source)
  if closed then error("the script package is locked; nothing can be added", 0) end
  sources[name] = source
end

local function callback(name)
  local f = rawget(callbacks, name)
  if f == nil and callbacks ~= env then f = rawget(env, name) end
  if f ~= nil and type(f) ~= "function" then error(name .. " is not a function", 0) end
  return f
end

local function start(packet)
  local config = unpack_packet(packet)
  closed = true
  m_randomseed(config.seed)
  H.init = config.init
  H.control = config.control
  main_name = config.main
  -- The API module is ordinary sandboxed Lua that was handed the host's internals as an argument.
  local api_source = sources["cyberlane"]
  sources["cyberlane"] = nil
  local api = assert(load(api_source, "@cyberlane", "t", env))(H)
  loaded["cyberlane"] = api
  local main_source = sources[main_name]
  sources[main_name] = nil
  local chunk, why = load(main_source, "@" .. main_name, "t", env)
  if not chunk then error(why, 0) end
  local result = chunk()
  if type(result) == "table" then callbacks = result end
  local on_start = callback("on_start")
  if on_start then on_start(H.init) end
  return flush()
end

local function window(packet)
  local p = header(packet)
  if s_byte(packet, p) == 1 then
    H.control, p = any(packet, p + 1)
  else
    p = p + 1
  end
  -- Release host references before allocating the next independent snapshot.
  H.view, H.index = nil, nil
  local view
  view, p = decode_view(packet, p)
  local n = s_byte(packet, p)
  p = p + 1
  for _ = 1, n do
    local seat, build
    seat, p = s_unpack("<i4", packet, p)
    build, p = any(packet, p)
    builds[seat] = read_only(build)
  end
  local players = view.players
  for i = 1, #players do
    local pl = players[i]
    pl.build = builds[pl.seat]
  end
  view.self.build = builds[view.seat]
  H.view = view
  H.index = nil
  local on_event = callback("on_event")
  if on_event then
    local events = view.events
    for i = 1, #events do on_event(events[i]) end
  end
  local on_window = callback("on_window")
  if on_window then
    local returned = on_window(view)
    if type(returned) == "table" then
      local q = H.queue
      for i = 1, #returned do q[#q + 1] = returned[i] end
    end
  end
  return flush()
end

-- After a call that failed: the lines the script printed before it failed. Whatever else it queued is dropped.
local function last_words()
  local logs = H.logs
  H.queue, H.pings, H.says, H.draws, H.logs = {}, {}, {}, {}, {}
  if #logs == 0 then return "" end
  return to_json({ l = logs })
end

local function dispatch(op, a, b)
  if op == 3 then return window(a) end
  if op == 1 then return add_module(a, b) end
  if op == 2 then return start(a) end
  if op == 4 then return last_words() end
  error("unknown host call", 0)
end

-- An error with the place it happened. Error values that are not texts are not converted: converting could run
-- script code (a __tostring metamethod) in the middle of error handling.
local function with_traceback(e)
  if type(e) ~= "string" then e = "error value of type " .. type(e) end
  return traceback(e, 2)
end

local entries = { dispatch, with_traceback }
return function(i) return entries[i] end

// The view reader (reader.h): packages/script-host/src/view-wasm.ts, which assembled these functions into the
// WebAssembly runtime, written in C++ with the same calls of the Lua C API in the same order. Platform code: it reads
// a byte packet and works with the Lua stack. A Lua error raised by an API call (memory) unwinds through these frames,
// so they hold nothing that needs a destructor.
#include "script/reader.h"

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "lua.h"

namespace cl::script::reader {

namespace {

/** The field kinds as view-wasm.ts handles them. */
enum class Kind : std::uint8_t { Int, OInt, Num, ONum, Str, OStr, Bool, OBool, Struct, OStruct, List, OList, Nums, Any, Events };

struct FieldPlan {
  Kind kind;
  std::string name;
  /** The plan of `of`, or -1. */
  int of;
  /** Position in the packed part. */
  int at;
};

struct Plan {
  std::string name;
  bool event = false;
  std::vector<FieldPlan> fields;
  int packed = 0;
};

Kind kindOf(FieldKind k) {
  switch (k) {
    case FieldKind::int_:
      return Kind::Int;
    case FieldKind::oint:
      return Kind::OInt;
    case FieldKind::num:
      return Kind::Num;
    case FieldKind::onum:
      return Kind::ONum;
    case FieldKind::str:
      return Kind::Str;
    case FieldKind::ostr:
      return Kind::OStr;
    case FieldKind::bool_:
      return Kind::Bool;
    case FieldKind::obool:
      return Kind::OBool;
    case FieldKind::struct_:
      return Kind::Struct;
    case FieldKind::ostruct:
      return Kind::OStruct;
    case FieldKind::list:
      return Kind::List;
    case FieldKind::olist:
      return Kind::OList;
    case FieldKind::nums:
      return Kind::Nums;
    case FieldKind::any:
      return Kind::Any;
    case FieldKind::events:
      return Kind::Events;
    case FieldKind::skip:
      break;
  }
  return Kind::Any;
}

}  // namespace

class Plans {
 public:
  std::vector<Plan> plans;
  std::vector<int> events;
  int view = -1;
  std::map<const void*, int> index;

  int add(base::Ref<Struct> s, bool event) {
    const auto known = index.find(s.identity());
    if (known != index.end()) return known->second;
    const int id = static_cast<int>(plans.size());
    index.emplace(s.identity(), id);
    plans.emplace_back();
    plans[static_cast<std::size_t>(id)].name = s->name;
    plans[static_cast<std::size_t>(id)].event = event;
    int offset = 0;
    std::vector<FieldPlan> fields;
    for (const auto& f : s->fields) {
      if (f->kind == FieldKind::skip) continue;
      const Kind kind = kindOf(f->kind);
      const int of = f->of.has() ? add(*f->of, false) : -1;
      fields.push_back(FieldPlan{kind, f->name, of, offset});
      switch (kind) {
        case Kind::Int:
        case Kind::OInt:
        case Kind::List:
        case Kind::OList:
        case Kind::Nums:
        case Kind::Events:
          offset += 4;
          break;
        case Kind::Num:
        case Kind::ONum:
          offset += 8;
          break;
        case Kind::Str:
        case Kind::OStr:
          offset += 2;
          break;
        case Kind::Bool:
        case Kind::OBool:
        case Kind::OStruct:
          offset += 1;
          break;
        case Kind::Struct:
        case Kind::Any:
          break;
      }
    }
    plans[static_cast<std::size_t>(id)].fields = std::move(fields);
    plans[static_cast<std::size_t>(id)].packed = offset;
    return id;
  }
};

namespace {

std::int32_t i32(const unsigned char* p) {
  std::int32_t v = 0;
  std::memcpy(&v, p, 4);
  return v;
}
lua_Integer u16(const unsigned char* p) {
  return static_cast<lua_Integer>(p[0] | (p[1] << 8));
}
double f64(const unsigned char* p) {
  double v = 0;
  std::memcpy(&v, p, 8);
  return v;
}

int readStruct(lua_State* L, const unsigned char* p, int off, const Plans* plans, int plan);

/** A value of unknown shape (codec.ts, writeAny). */
int readAny(lua_State* L, const unsigned char* p, int off, const Plans* plans) {
  switch (p[off]) {
    case 0:
      lua_pushnil(L);
      return off + 1;
    case 1:
      lua_pushboolean(L, 0);
      return off + 1;
    case 2:
      lua_pushboolean(L, 1);
      return off + 1;
    case 3:
      lua_pushnumber(L, f64(p + off + 1));
      return off + 9;
    case 4:
      lua_pushinteger(L, static_cast<lua_Integer>(i32(p + off + 1)));
      return off + 5;
    case 5:
      lua_rawgeti(L, 3, u16(p + off + 1));
      return off + 3;
    case 6: {
      const std::int32_t length = i32(p + off + 1);
      lua_pushlstring(L, reinterpret_cast<const char*>(p + off + 5), static_cast<std::uint32_t>(length));
      return off + 5 + length;
    }
    case 7: {
      // Generic lists may contain nil holes. Start empty like the Lua decoder so that rawlen and # choose the same
      // border after sequential inserts; reserving n array slots could change that border.
      const auto count = static_cast<std::uint32_t>(i32(p + off + 1));
      off += 5;
      lua_createtable(L, 0, 0);
      for (std::uint32_t i = 0; i < count; i++) {
        off = readAny(L, p, off, plans);
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
      }
      return off;
    }
    case 8: {
      const std::int32_t count = i32(p + off + 1);
      off += 5;
      lua_createtable(L, 0, count);
      if (count == 0) {
        // An empty map is marked, so that it goes back to TypeScript as {} and not as [].
        lua_pushvalue(L, -1);
        lua_pushboolean(L, 1);
        lua_rawset(L, 4);
      }
      for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(count); i++) {
        lua_rawgeti(L, 3, u16(p + off));
        off += 2;
        off = readAny(L, p, off, plans);
        lua_rawset(L, -3);
      }
      return off;
    }
    default:
      lua_pushnil(L);
      return off + 1;
  }
}

/** A known event has a schema; a future event is the old generic wire value. */
int readEvent(lua_State* L, const unsigned char* p, int off, const Plans* plans) {
  const int tag = p[off];
  off += 1;
  if (tag >= 1 && static_cast<std::size_t>(tag) <= plans->events.size())
    return readStruct(L, p, off, plans, plans->events[static_cast<std::size_t>(tag) - 1]);
  return readAny(L, p, off, plans);
}

/** Reads scalars from the record's packed header, then its nested payloads in schema order. */
int readStruct(lua_State* L, const unsigned char* p, int off, const Plans* plans, int plan) {
  const Plan& s = plans->plans[static_cast<std::size_t>(plan)];
  const int base = off;
  lua_createtable(L, 0, static_cast<int>(s.fields.size()) + (s.event ? 1 : 0));
  if (s.event) {
    lua_pushstring(L, s.name.c_str());
    lua_setfield(L, -2, "type");
  }
  for (const FieldPlan& f : s.fields) {
    const unsigned char* h = p + base + f.at;
    switch (f.kind) {
      case Kind::Int:
        lua_pushinteger(L, static_cast<lua_Integer>(i32(h)));
        break;
      case Kind::OInt:
        if (i32(h) != INT32_MIN) {
          lua_pushinteger(L, static_cast<lua_Integer>(i32(h)));
        } else {
          lua_pushnil(L);
        }
        break;
      case Kind::Num:
        lua_pushnumber(L, f64(h));
        break;
      case Kind::ONum: {
        const double v = f64(h);
        if (v == v) {
          lua_pushnumber(L, v);
        } else {
          lua_pushnil(L);
        }
        break;
      }
      case Kind::Str:
      case Kind::OStr:
        lua_rawgeti(L, 3, u16(h));
        break;
      case Kind::Bool:
        lua_pushboolean(L, h[0]);
        break;
      case Kind::OBool:
        if (h[0] < 2) {
          lua_pushboolean(L, h[0]);
        } else {
          lua_pushnil(L);
        }
        break;
      default:
        continue;
    }
    lua_setfield(L, -2, f.name.c_str());
  }
  off = base + s.packed;
  for (const FieldPlan& f : s.fields) {
    const unsigned char* h = p + base + f.at;
    switch (f.kind) {
      case Kind::Struct:
        off = readStruct(L, p, off, plans, f.of);
        break;
      case Kind::OStruct:
        if (h[0] != 0) {
          off = readStruct(L, p, off, plans, f.of);
        } else {
          lua_pushnil(L);
        }
        break;
      case Kind::List:
      case Kind::OList:
      case Kind::Nums:
      case Kind::Events: {
        const std::int32_t count = i32(h);
        if (f.kind == Kind::OList && count < 0) {
          lua_pushnil(L);
          break;
        }
        lua_createtable(L, count, 0);
        for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(count); i++) {
          if (f.kind == Kind::Nums) {
            lua_pushnumber(L, f64(p + off));
            off += 8;
          } else if (f.kind == Kind::Events) {
            off = readEvent(L, p, off, plans);
          } else {
            off = readStruct(L, p, off, plans, f.of);
          }
          lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        break;
      }
      case Kind::Any:
        off = readAny(L, p, off, plans);
        break;
      default:
        continue;
    }
    lua_setfield(L, -2, f.name.c_str());
  }
  return off;
}

/** (packet, one-based position, string pool, table of empty maps) -> view, next position. */
int entry(lua_State* L) {
  const auto* plans = static_cast<const Plans*>(lua_touserdata(L, lua_upvalueindex(1)));
  if (!lua_checkstack(L, 256)) {
    lua_pushstring(L, "not enough memory for the view stack");
    return lua_error(L);
  }
  // The packet and its string pool are Lua arguments, so the collector keeps both alive during all allocations.
  const auto* p = reinterpret_cast<const unsigned char*>(lua_tolstring(L, 1, nullptr));
  const int off = static_cast<int>(lua_tointegerx(L, 2, nullptr)) - 1;
  const int next = readStruct(L, p, off, plans, plans->view);
  lua_pushinteger(L, static_cast<lua_Integer>(next) + 1);
  return 2;
}

}  // namespace

std::shared_ptr<Plans> compile(base::Ref<Struct> view, base::Array<base::Ref<Struct>> events) {
  auto plans = std::make_shared<Plans>();
  // Events first, so that their plans know they are events even where another struct names them.
  for (const auto& e : events) plans->events.push_back(plans->add(e, true));
  plans->view = plans->add(view, false);
  return plans;
}

void push(lua_State* L, Plans* plans) {
  lua_pushlightuserdata(L, plans);
  lua_pushcclosure(L, entry, 1);
}

}  // namespace cl::script::reader

// The shape of everything a script reads: the view of a window and the events in it, field by field.
//
// This table is the single description of the read side of the scripting API. Three things are made from it:
// the encoder that packs a view for the Lua state, the Lua source of the decoders that unpack it into tables,
// and the reference in docs/scripting/api.md. Field names are those of the rules core's view (packages/sim,
// view/view.ts), unchanged, so a script, the browser client and the protocol speak about the same things.
//
// A field the rules core adds later is not lost silently: test/schema.test.ts walks real views and fails on any
// field this table does not know. Adding it is one line here; nothing else changes, and scripts that do not
// read the new field keep working. Events of a type this table does not know are passed through as plain
// tables without a line here.
//
// (Declarations frozen, written by the guide's rules for packages/script-host/src/schema.ts; the body is
// translated.)
#pragma once

#include <string>

#include "base/base.h"
#include "script/codec.h"

namespace cl::script {

/**
 * How a field travels and what a script finds in the table.
 * int, num, str, bool: always there. The "o" variants may be nil. struct, list: nested tables.
 * nums: a list of numbers. any: plain data of any shape. events: a list of event tables.
 * skip: known to the host, not part of the packed table (builds are sent separately, and only when they change).
 */
CL_ENUM(FieldKind, int_, oint, num, onum, str, ostr, bool_, obool, struct_, ostruct, list, olist, nums, any, events, skip);

struct Struct;

struct Field {
  std::string name;
  FieldKind kind;
  /** struct, ostruct, list, olist: the shape of the nested table(s). */
  base::Opt<base::Ref<Struct>> of = base::none;
  std::string doc;
};
CL_FIELDS(Field, name, kind, of, doc);

struct Struct {
  std::string name;
  std::string doc;
  base::Array<base::Ref<Field>> fields;
};
CL_FIELDS(Struct, name, doc, fields);

base::Ref<Struct> EFFECT();
base::Ref<Struct> CASTING();
base::Ref<Struct> PROGRAM_STATE();
base::Ref<Struct> POINT();
base::Ref<Struct> BUFF();
base::Ref<Struct> OBJECTIVE();
base::Ref<Struct> ENTITY();
base::Ref<Struct> ZONE();
base::Ref<Struct> STRUCTURE();
base::Ref<Struct> PLAYER();
base::Ref<Struct> SELF();

/**
 * Events by their `type`. Every event table also carries `type`. The last four are made by the host from what
 * the view shows or from its own state; they are marked, and the first of them goes away when the rules core
 * sends status events itself.
 */
base::Array<base::Ref<Struct>> EVENTS();

base::Ref<Struct> VIEW();

/** Every struct, nested ones before the structs that contain them. */
base::Array<base::Ref<Struct>> STRUCTS();

void encodeView(base::Ref<Writer> w, base::Ref<Interner> strings, base::Json view);

std::string decoderLua();

base::Array<std::string> unknownFields(base::Json view);

}  // namespace cl::script

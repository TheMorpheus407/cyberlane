// Validation of untrusted client input. Every accepted message is rebuilt from scratch out of checked fields, so
// nothing the client sent (extra keys, prototypes, odd number values) travels further than this file.
#pragma once

#include <string>

#include "base/base.h"
#include "protocol/messages.h"
#include "sim/systems/commands.h"

namespace cl::protocol {

// export type Checked<T> = { ok: true; value: T } | { ok: false; code: ErrorCode; detail: string };
// Written by hand: a generic union told apart by a boolean has no form in the guide. It is one plain value
// with the fields of both alternatives; `value` is there when `ok`, `code` and `detail` when not:
//   return { ok: true, value: v };                   return Checked<T>{.ok = true, .value = v};
//   return { ok: false, code: "bad", detail: "x" };   return Checked<T>{.ok = false, .code = ErrorCode::bad, .detail = "x"};
//   if (!r.ok) return r;  r.value                     if (!r.ok) return Checked<U>{.ok = false, .code = r.code, .detail = r.detail};  *r.value
template <class T>
struct Checked {
  bool ok;
  base::Opt<T> value = base::none;
  base::Opt<ErrorCode> code = base::none;
  base::Opt<std::string> detail = base::none;
};

/** Largest coordinate a move may name. The core clamps to the map anyway; this keeps logs and hashes sane. */
inline constexpr double MAX_COORDINATE = 100000;
/** Handles are positive 31-bit integers. */
inline constexpr double MAX_HANDLE = 2147483647;
inline constexpr double MAX_AUGMENT_LEVEL = 999;
inline constexpr double MAX_AUGMENT_KEYS = 32;
/** Programs a build message may carry. The core's own limit (balance.programs) is lower; this only bounds the message. */
inline constexpr double MAX_BUILD_PROGRAMS = 32;
/** Nesting depth of a Program definition (objects and lists) and number of values in one build message. */
inline constexpr double MAX_DEFINITION_DEPTH = 32;
inline constexpr double MAX_DEFINITION_VALUES = 8000;
/** Longest text inside a Program definition (names, block ids, keys, enum values). */
inline constexpr double MAX_DEFINITION_TEXT = 48;

/** Commands that carry a whole build and may therefore use the larger message limit. */
base::Set<std::string> BUILD_COMMANDS();

/** An object as JSON.parse makes it: not null, not an array, plain prototype. */
bool isPlainObject(base::Json v);

/** Checks a command and returns a fresh, canonical copy of it. Rule checks happen later, in the core. */
Checked<sim::Command> validateCommand(base::Json raw);

/**
 * Checks a build (`{ augments, programs? }`) and returns a fresh copy. Program definitions are untrusted JSON trees:
 * this keeps their shape (the rules core checks their meaning and answers with readable reasons) but rebuilds them
 * from plain values only: objects with simple keys, lists, finite numbers, short printable texts and booleans,
 * bounded in depth and size.
 */
// The build is the JSON object itself, its keys in the order in which it is put together here: it goes into the
// command as it is, and a command is written on the wire, into the match log and into the hash of the world.
Checked<base::Json> validateBuild(base::Json raw);

/**
 * Parses and checks one text frame from a client. Unknown types, unknown fields and values of the wrong type are
 * refused; the error detail is fixed text and never echoes client input. Messages are limited to
 * MAX_CLIENT_MESSAGE_BYTES, except a command that carries a build (quote, commit), which may use
 * MAX_BUILD_MESSAGE_BYTES.
 */
Checked<ClientMessage> parseClientMessage(std::string text);

/**
 * Display names: control, formatting and blank characters removed, whitespace collapsed, at most `max` characters
 * (code points). Empty names become `fallback`.
 */
std::string sanitizeName(std::string raw, double max, std::string fallback);

}  // namespace cl::protocol

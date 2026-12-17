#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/types.h"

namespace cl::client {

CL_ENUM(ParsedErrorField, name, proc);

struct ParsedError {
  /** Node path the message names, or null. */
  base::Null<std::string> path;
  /** Block id the message names next to the path. */
  base::Null<std::string> block;
  /** Program-level fields of the header. */
  base::Null<ParsedErrorField> field;
  /** The message without the "Program "x": path (block): " prefix. */
  std::string text;
};
CL_FIELDS(ParsedError, path, block, field, text);

base::Ref<ParsedError> parseError(std::string message);

/** Parameter or slot that a message (without its prefix) is about, if it names one of the block's. */
base::Null<std::string> errorField(std::string text, base::Opt<base::Ref<sim::BlockSpec>> spec = base::none);

/** Rewords one compiler message (prefix already removed) in the editor's words. */
std::string humanizeError(std::string text, base::Null<std::string> blockId, Blocks blocks);

struct PlacedError {
  std::string path;
  /** Parameter or slot of the node the message is about. */
  base::Null<std::string> field;
  std::string text;
};
CL_FIELDS(PlacedError, path, field, text);

CL_ENUM(PlacementHeaderField, name, proc);

struct PlacementHeader {
  PlacementHeaderField field;
  std::string text;
};
CL_FIELDS(PlacementHeader, field, text);

struct EditorErrorsPlacement {
  base::Array<base::Ref<PlacedError>> nodes;
  base::Array<base::Ref<PlacementHeader>> header;
  /** Messages without a node of the current tree: shown at the top. */
  base::Array<std::string> top;
};
CL_FIELDS(EditorErrorsPlacement, nodes, header, top);

/**
 * Sorts messages of compileProgram or checkBuild to the nodes they name. A path that no longer exists in `def` (or
 * names another block now) goes to the top, with the block's name in front.
 */
base::Ref<EditorErrorsPlacement> placeErrors(base::Ref<sim::ProgramDef> def, base::Array<std::string> errors, Blocks blocks);

}  // namespace cl::client

#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::client {

/**
 * Undo and redo for the editor: snapshots of the whole definition after each edit. Edits of one field in quick
 * succession merge into one step, so that a slider drag is undone at once.
 */
class EditHistory {
 private:
  base::Array<std::string> past = {};
  base::Array<std::string> future = {};
  std::string current;
  base::Null<std::string> lastKey = base::none;
  double lastAt = -base::Infinity;

 public:
  explicit EditHistory(base::Ref<sim::ProgramDef> def);

  /** Starts over with `def` (a Program was opened). */
  void reset(base::Ref<sim::ProgramDef> def);

  /** The definition after an edit; `key` names the field (null for structural edits, which never merge). */
  void record(base::Ref<sim::ProgramDef> def, base::Null<std::string> key, double nowMs);

  bool canUndo();

  bool canRedo();

  /** The definition before the last step, or null. */
  base::Null<base::Ref<sim::ProgramDef>> undo();

  base::Null<base::Ref<sim::ProgramDef>> redo();
};

}  // namespace cl::client

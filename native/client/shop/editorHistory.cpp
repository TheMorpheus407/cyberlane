#include "client/shop/editorHistory.h"

namespace cl::client {

/** Edits of the same field within this time count as one step (a slider drag, typing a number). */
constexpr double MERGE_MS = 800;
constexpr double HISTORY_LIMIT = 100;

EditHistory::EditHistory(base::Ref<sim::ProgramDef> def) {
  current = base::stringify(def);
}

/** Starts over with `def` (a Program was opened). */
void EditHistory::reset(base::Ref<sim::ProgramDef> def) {
  past = base::Array<std::string>{};
  future = base::Array<std::string>{};
  current = base::stringify(def);
  lastKey = base::none;
}

/** The definition after an edit; `key` names the field (null for structural edits, which never merge). */
void EditHistory::record(base::Ref<sim::ProgramDef> def, base::Null<std::string> key, double nowMs) {
  const std::string text = base::stringify(def);
  if (text == current) return;
  const bool merge = key.has() && lastKey.has() && *key == *lastKey && nowMs - lastAt < MERGE_MS && past.length() > 0;
  if (!merge) {
    past.push(current);
    if (past.length() > HISTORY_LIMIT) past.shift();
  }
  current = text;
  future = base::Array<std::string>{};
  lastKey = key;
  lastAt = nowMs;
}

bool EditHistory::canUndo() {
  return past.length() > 0;
}

bool EditHistory::canRedo() {
  return future.length() > 0;
}

/** The definition before the last step, or null. */
base::Null<base::Ref<sim::ProgramDef>> EditHistory::undo() {
  const auto prev = past.pop();
  if (!prev.has()) return base::none;
  future.push(current);
  current = *prev;
  lastKey = base::none;
  return base::parse<base::Ref<sim::ProgramDef>>(*prev);
}

base::Null<base::Ref<sim::ProgramDef>> EditHistory::redo() {
  const auto next = future.pop();
  if (!next.has()) return base::none;
  past.push(current);
  current = *next;
  lastKey = base::none;
  return base::parse<base::Ref<sim::ProgramDef>>(*next);
}

}  // namespace cl::client

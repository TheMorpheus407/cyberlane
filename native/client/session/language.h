// The player's choice of the interface's language: the row "language" among the settings, its intent, and the choice
// kept in the client's store under a key of its own (the settings' record stays as it is). The choice belongs to the
// seam's door and not to the settings desk: the recorded client the tapes hold knows no such row, and it is there only
// for a client that was given words (ClientConfig::words). It is not offered during a match, where the widgets that
// stand on the screen would have to be built anew under the player's hands.
#pragma once

#include <memory>
#include <string>

#include "base/base.h"
#include "client/session/connection.h"
#include "client/view/intents.h"
#include "client/view/words.h"

namespace cl::client {

inline const std::string LANGUAGE_STORAGE_KEY = "cyberlane.language.v1";

class LanguageChoice {
 public:
  /** Takes the choice of an earlier run from the store. `words` may be null: then there is no row and no intent. */
  LanguageChoice(base::Ref<Store> store, std::shared_ptr<view::Words> words);

  /** Takes the row's intent (SettingSet of "language"); false for every other. */
  bool intent(const view::Intent& intent);

  /** Lays the row into the settings of a frame the client's logic built (view::Setting, category "language"). */
  void frame(const base::Record<base::Json>& frame, bool inMatch) const;

 private:
  base::Ref<Store> store_;
  std::shared_ptr<view::Words> words_;
};

}  // namespace cl::client

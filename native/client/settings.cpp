// Settings, DEFAULT_SETTINGS of packages/client/src/settings.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
#include "client/settings.h"

namespace cl::client {

base::Ref<Settings> DEFAULT_SETTINGS() {
  static thread_local const base::Ref<Settings> value = base::make<Settings>({
      *DEFAULT_AUDIO_SETTINGS(),
      QualityPreference::auto_,
      true,
      true,
      36,
      false,
      true,
      true,
      true,
      false,
      true,
      true,
      true,
      true,
      true,
      false,
  });
  return value;
}

}  // namespace cl::client

// What the menu's build-order tile shows. Pure.
#include "client/presets/menuModel.h"

#include "client/presets/library.h"

namespace cl::client {

static base::Record<std::string, SyncState> STORAGE();

static base::Record<std::string, SyncState> STORAGE() {
  static thread_local const base::Record<std::string, SyncState> value = {
      // The native game keeps them in its user folder; a server without accounts offers no sign-in.
      {SyncState::local, "Stored on this computer."},
      {SyncState::account, "Stored with your account."},
      {SyncState::unsaved, "Not saved to your account yet (the server did not answer); kept on this computer."},
  };
  return value;
}

/**
 * `check`: the order checked against the shop (entries.ts); null until the shop's catalogue is loaded, then every
 * row says what of its order does not fit, before a match uses it.
 */
base::Ref<PresetMenuModel> presetMenuModel(base::Ref<protocol::PresetLibrary> library, base::Null<std::string> figure,
                                           base::Fn<std::string(std::string figure)> label, SyncState state,
                                           base::Null<base::Fn<base::Array<base::Ref<OrderProblem>>(base::Array<std::string> steps)>> check) {
  const auto chosen = chosenFor(library, figure);
  const auto rows = library->presets.map([&](base::Ref<protocol::BuildPreset> p) {
    return base::make<PresetRow>({
        .id = p->id,
        .name = p->name,
        .scope = p->figure == base::none ? "Any Operative" : label(*p->figure),
        .entries = p->steps.length() == 1 ? "1 entry" : base::cat(p->steps.length(), " entries"),
        .active = chosen && chosen->id == p->id,
        .warning = check ? problemNote((*check)(p->steps)) : "",
    });
  });
  const auto choice = figure == base::none ? base::Null<base::Ref<PresetMenuModelChoice>>{base::none}
                                           : base::make<PresetMenuModelChoice>({
                                                 .label = base::cat("Auto-buy for ", label(*figure)),
                                                 .options =
                                                     base::Array<base::Ref<PresetMenuModelChoiceOptions>>{
                                                         base::make<PresetMenuModelChoiceOptions>({.value = "", .label = "Off: buy by hand"}),
                                                     }
                                                         .concat(presetsFor(library, figure).map([&](base::Ref<protocol::BuildPreset> p) {
                                                           return base::make<PresetMenuModelChoiceOptions>({.value = p->id, .label = p->name});
                                                         })),
                                                 .selected = chosen ? chosen->id : "",
                                             });
  const auto note = figure == base::none            ? base::cat(library->presets.length(), " saved")
                    : chosen                        ? base::cat(label(*figure), ": ", chosen->name)
                    : library->presets.length() > 0 ? base::cat(label(*figure), ": auto-buy off")
                                                    : "";
  return base::make<PresetMenuModel>({.note = note, .choice = choice, .rows = rows, .canAdd = canAdd(library), .storage = STORAGE()[state]});
}

}  // namespace cl::client

// The Scripts tile of the menu and of a room, without pictures: what packages/client/src/scripts/lobbyPanel.ts shows
// and does. Choose one of the packages that ship with the game, load a package from disk, or write one in the
// editor; see manifest, level and hash of the chosen package and whether the room permits it. While a match runs the
// tile is locked and shows what was locked. The drawing side shows `frame()` (the seam's ScriptsTile) and sends the
// Script* intents; everything the browser's panel kept between two renders (the open editor, what was typed, the
// last note) is kept here.
//
// Two things differ from the browser because a game is not a page. The browser's two file pickers ("Load files...",
// "Load a folder...") are one path on this computer (a package folder, its manifest.json or a single .lua file).
// The packages of the player's own are kept in the game's user folder instead of the browser's storage.
#pragma once

#include <cstdint>
#include <string>

#include "base/base.h"
#include "client/scripts/center.h"
#include "client/session/session.h"

namespace cl::client {

/** What "New script" starts with: ten lines that do something visible and stay inside "No movement". */
extern const std::string SCRIPT_TEMPLATE;

class ScriptsTileModel {
 public:
  explicit ScriptsTileModel(base::Ref<ScriptCenter> center);

  /** A Script* intent of the tile; false for any other intent. */
  bool intent(const PlayerIntent& i);

  /** The tile as the seam's ScriptsTile reads it (`open`: its open part too, else only the closed line). */
  base::Json frame(bool open);

 private:
  struct Draft {
    /** The library entry this was opened from (replaced on save if it is the player's own), or empty for a new one. */
    std::string from;
    bool readOnly = false;
    std::string name, version, description;
    PackageLevel level = PackageLevel::noMovement;
    std::string params;
    /**
     * The opened package's manifest fields the editor has no field for ("keys", "author"): kept, so that a package
     * changed in the editor keeps its key actions and its hash names what it is. The browser dropped them.
     */
    base::Json keys;
    std::string author;
    std::string main;
    base::Record<std::string> files;
    std::string current;
    base::Null<base::Ref<ErrorPlace>> error = base::none;
    std::string status;
    std::string statusKind = "Plain";
    double goToLine = 0;
  };

  void choose(base::Null<std::string> id);
  void newDraft();
  void openDraft(base::Ref<LibraryPackage> p, bool readOnly, base::Null<std::string> from);
  void closeEditor();
  void openFile(const std::string& file);
  /** The package the draft describes, and what is wrong with its parameters text. */
  base::Ref<SavePkg> draftPackage(std::string& paramsError);
  void setStatus(std::string text, const char* kind);
  /** Problems the host's check finds right now, shown under the editor as the player types. */
  void liveCheck();
  void addModule(std::string name);
  void removeModule();
  void save(bool use);
  /** Loads the draft in a script host of its own, as a match start would, and reports what the host says. */
  void check();
  void loadPath(std::string path);

  /**
   * The library's report of a package, kept per package object: the library makes a new object for every change, and
   * its own cache keys on the whole text of the package, which costs too much to build in every frame.
   */
  base::Ref<PackageReport> reportOf(base::Ref<LibraryPackage> p);
  base::Json level(base::Null<protocol::AutomationLevelName> level);
  base::Json chosenBox();
  base::Json lockedBox();
  base::Json row(base::Ref<LibraryPackage> p, std::string group);
  base::Json editor();

  const base::Ref<ScriptCenter> center;
  bool aboutOpen = false;
  base::Null<base::Ref<Draft>> draft = base::none;
  /** The note above the list: what the last action did (bad: it failed). */
  std::string note;
  bool noteBad = false;
  std::uint32_t serial = 0;
  struct KeptReport {
    base::Ref<LibraryPackage> package;
    base::Ref<PackageReport> report;
  };
  base::Map<std::string, base::Ref<KeptReport>> reports{};
};

}  // namespace cl::client

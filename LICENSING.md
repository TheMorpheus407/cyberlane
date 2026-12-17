# Licensing

| Part | Where | Licence |
|---|---|---|
| Cyberlane source code, game data and documentation text | All project files except the items below | GNU Affero General Public License, version 3 (`LICENSE`), with the section 7 terms below |
| Assets | `art/` except fonts, pictures in `packages/` and `docs/`, and other media | See [Assets](#assets) for permission to copy and reuse Higgsfield-generated assets |
| Third-party code and fonts | `native/third_party/`, `art/ui/fonts/`, the embedded script runtime, a few shader functions | Their own licences (`THIRD_PARTY_NOTICES.md`) |
| Cyberlane and Higgsfield names and marks | Wherever they appear | No trademark rights granted. See [Names and marks](#names-and-marks) |

## Code

Copyright (C) 2026 Cedric Mössner

This program, Cyberlane, is free software: you can redistribute it and/or
modify it under the terms of the GNU Affero General Public License as
published by the Free Software Foundation, version 3 of the License, with the
additional permission and the additional terms stated below.

This program is distributed in the hope that it will be useful, but WITHOUT
ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
FOR A PARTICULAR PURPOSE.  See the GNU Affero General Public License for more
details.  The full licence text is in `LICENSE`.

The Program covers Cyberlane's source code, game data (including `content/`) and documentation text.
Assets, third-party code and fonts are covered separately below.

You may use, change and pass on the Program. Whoever passes on a changed version passes on its source under
the same licence, and whoever runs a changed server for others offers them its source (section 13).

### Additional permission and terms

```text
Additional permission under GNU AGPL version 3 section 7 (Unreal Engine)

If you modify this Program, or any covered work, by linking or combining it
with Unreal Engine (or a modified version of Unreal Engine), containing parts
covered by the terms of the Unreal Engine End User License Agreement, the
licensors of this Program grant you additional permission to convey the
resulting work, and to convey the Unreal Engine parts of it under the terms
of the Unreal Engine End User License Agreement.

In this permission, "Unreal Engine" means the software and other technology
that Epic Games, Inc. and its affiliates license under the Unreal Engine End
User License Agreement, in source or object form: the engine, its modules and
plugins, its tools, and the libraries and platform software development kits
that are delivered with the engine or that the engine requires to build or
run a product for a platform.  "Unreal Engine End User License Agreement"
means that agreement in the version under which you hold your licence to
Unreal Engine, or a custom licence agreement with Epic Games for it.

This License does not apply to Unreal Engine.  Nothing in this License, and
nothing in the way this Program is linked or combined with Unreal Engine,
requires Unreal Engine or any part of it to be licensed, disclosed or
conveyed under this License or under any terms other than those of the Unreal
Engine End User License Agreement.  The Corresponding Source of a non-source
form of such a combination need not include source code of Unreal Engine.

This permission reaches no further.  This Program, and every other part of
the resulting work that is not Unreal Engine, remain under this License,
section 13 included, and their Corresponding Source has to be provided as
this License requires.

As section 7 of this License provides, you may remove this permission from a
copy you convey.  Whoever adds code of their own decides whether to grant
this permission for it; a covered work that does not carry this permission
for all of its parts may not be conveyed combined with Unreal Engine.


Additional terms under GNU AGPL version 3 section 7(e) (names and marks)

This License grants no rights under trademark law.  In particular it grants
no right to use the name "Cyberlane" and the Cyberlane logo, or the name
"Higgsfield" and the Higgsfield logo, as a name or mark of your own work, or
in a way that suggests that the makers of Cyberlane or Higgsfield sponsor,
endorse or are responsible for it.  LICENSING.md, "Names and marks", says
what that means for a fork.
```

### What the permission means

The game's client is built with Unreal Engine: the engine's code and the project's code are linked into one
program. The AGPL on its own asks that such a combined program be passed on under the AGPL as a whole. Epic's
licence for the engine does not allow that: it forbids combining the engine with code whose licence would put the
engine, or a part of it, under other terms than Epic's, and names the GPL family as its example. Without a further
permission nobody could pass on a built game.

The additional permission above applies under section 7 of the AGPL. Cedric Mössner, the copyright
holder of Cyberlane's code, grants it; he can, because he holds the rights to all of that code. It says:

- You may link and combine Cyberlane's code with Unreal Engine, which means the engine, its plugins and tools, and
  the libraries and platform SDKs that come with it or that it needs, and pass on the result.
- The engine's part of the result stays under Epic's licence for the engine. The AGPL does not apply to it, and the
  source you have to offer does not include the engine's source.
- Everything else stays under the AGPL: Cyberlane's code in the built game, your changes to it, and the duty to
  offer their source.

The wording follows the notice the Free Software Foundation publishes for exactly this case, a GPLv3 program that
links a library under an incompatible licence ("Additional permission under GNU GPL version 3 section 7", GNU GPL
FAQ, "What legal issues come up if I use GPL-incompatible libraries with GPL software?"), in the form the FAQ
advises when not everybody can pass on the library's source: without the sentence that would require it. Programs
under the GPLv3 that link OpenSSL use the same notice. The clarifications around it (the engine keeps its own
terms, the rest keeps the AGPL) follow the GNU Classpath exception and the GCC Runtime Library Exception, which
state in the same way which part of a combined work is left to its own licence.

Two consequences, as with every such permission:

- It covers the code whose copyright holders granted it. Code under the plain GPL or AGPL from elsewhere cannot be
  added to the part that is linked with the engine unless its holders grant the same permission.
- Whoever changes the code may keep the permission for their changes or drop it. A version without it can still be
  built and run by its author, but it may not be passed on in built form with the engine.

Contributions to this repository are taken under the same terms as the code they join: AGPL version 3 with this
additional permission.

## Assets

**Copyright (C) 2026 Cedric Mössner.**

The assets are the models, textures, images, illustrations, icons, animations, music, sounds and voices of this
repository, and the data files that describe them (animation clips, atlas and model tables): everything under `art/`
except the fonts under `art/ui/fonts/`, the pictures in `packages/` and `docs/`, and every other image, model,
animation or audio file, wherever it lies. They are not part of the program that `LICENSE` licenses, and the AGPL
does not apply to them.

Higgsfield confirmed that Cyberlane may include the assets generated with Higgsfield in its public GitHub
repository so that others can copy or reuse them. You may copy and reuse those assets, including in local
builds, subject to the training and trademark restrictions below. All other rights are reserved.

Higgsfield also confirmed that Cyberlane may ship these assets in free or paid Windows and Linux builds,
including a possible Steam release. Higgsfield did not specify any model-specific restrictions.

The following restriction applies to all assets.

- No permission is granted to use them, or anything made or derived from them, to train, fine-tune or distil a
  machine-learning model or another AI system. This reservation is also made in the sense of the exceptions for
  text and data mining (Article 4(3) of Directive (EU) 2019/790 and the national laws that implement it).

### Credits

Higgsfield approved the following wording for the game, the GitHub README and store pages, subject to the
branding conditions below.

> All art, 3D models, animations, music, sound effects and voices were generated with Higgsfield (higgsfield.ai)

## Names and marks

The section 7(e) term above applies to the code. No licence in this repository grants trademark rights.

**Higgsfield.** Higgsfield retains the rights to its name and logo. Higgsfield authorised their use in
the official Cyberlane game, video and promotional materials and prefers “Powered by Higgsfield”.
Standalone logo files are for official Cyberlane builds only. They must stay
out of the public repository and must never be offered as a separate download.

**Cyberlane’s existing rule for forks.** Before distributing a fork, you must remove Higgsfield branding.

**Cyberlane.** The name Cyberlane and its logo stand for the official game. You may say that your work is based on
Cyberlane or made for it. You may not call your own game, service or product Cyberlane, use the logo for it, or
present it as the official one.

The other brands in the game (`docs/world/brands.md`) are invented for its world.

## Third-party code and fonts

`THIRD_PARTY_NOTICES.md` lists every part that is not Cyberlane's own, with its copyright notice and licence: Lua,
fdlibm in V8's form, musl's math functions, the script runtime of the browser game (wasmoon with Lua and
Emscripten's C runtime), the fonts Inter and JetBrains Mono, and the shader functions taken from published sources.
All of them are under permissive licences that allow their use in an AGPL program and in the Unreal build.

Unreal Engine is not part of this repository. Whoever builds the game needs their own licence from Epic Games, and
a built game is passed on under Epic's terms for the engine's part.

## Not part of this repository

Paid cosmetic content, if it ever exists, lives in a separate private package.

## Open

- Title search for the game name.
- A formal contribution process (Developer Certificate of Origin or contributor agreement).
- A built game package has to carry these files (`LICENSE`, `LICENSING.md`, `THIRD_PARTY_NOTICES.md` and the
  licence files they name) and the notices Epic's licence asks for.

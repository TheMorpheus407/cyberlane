# Settings desk

`desk.json` is the reference client's recording, frozen as of commit `3086bca`.
Each of the 34 steps occupies one line and gives the starting store (when replaced), whether to open a fresh desk,
any change of script package and the intents to apply in order. After each step, `../desk.test.cpp`
checks the settings panel and its row order, the settings and key bindings, and the exact text of
every stored value. The steps cover defaults, slider limits, invalid input, key swaps, both Program
layers, script keys, resets, reloads and damaged stores.

The reference stored `quickCast` before it had a toggle. Replay and recording skip its change request
and omit its panel row. A separate desk test checks the live toggle and its persistence.

## Renewing the recording

When settings or key bindings change intentionally, update the scenarios in `../deskFixture.cc` if needed.
From the repository root, build the C++ writer and replay the result.

```sh
native/build.sh --compiler clang build
out=native/out/clang-RelWithDebInfo
fixture=native/tests/client/fixtures/desk.json
"$out/cl-desk-fixture" --write "$fixture"
git diff -- "$fixture"
"$out/tests/t.client.desk"
```

The writer starts with an empty store and needs no previous recording. On an unchanged tree the diff
should be empty. Review each changed step before committing a new recording with the code change.

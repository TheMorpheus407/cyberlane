# Vectors of native/base

`vectors.json` holds values Node computed once; the tests in `native/tests/base` compare the C++ results with them bit
for bit.

`content/` here is a frozen copy of the 45 game files that `vectors.json` lists under `jsonFiles`, taken byte for byte
from the repository's `content/` together with their digests. Copies and digests belong together and never change.

`generate.mjs` is legacy and not needed to change the game's `content/`. Do not rerun it: it reads the live `content/`
and would record digests that no longer match the copies.

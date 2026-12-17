# Math vectors

`jsmath.txt` holds 1596 arguments of exp, log, log10, sin and cos with the results V8 gives for them, frozen as of
commit `3086bca`. `../jsmath.test.cpp` holds `native/third_party/fdlibm` to them bit for bit.

A line is `<function> <argument> <result>`, both numbers written as JavaScript writes them (the shortest text that
reads back to the same bits, `-0` with its sign). The arguments: special values (zeros, the smallest subnormal,
infinities, NaN, the edges of exp's range), the angles at which eight Operatives are placed, and a sample from a fixed
seed of the ranges the league uses (sigmoid and the search's mutation for exp, price ratios and Box-Muller draws for
log, coefficients for log10, angles for sin and cos).

## What it pins

The algorithms: fdlibm in the form of V8's `src/base/ieee754.cc`, with every operation rounded on its own. A build
that fuses multiply and add (`-ffp-contract=off` in `native/cmake/flags.txt` prevents it) or a math library of the
system in place of fdlibm differs in the last bit on some of these arguments, and the league's results with it.

## Why it is not renewed

The results follow from the algorithms alone, the same bits on every machine and every compiler that keeps the
operations apart; nothing in the game changes them. The table was written once from a JavaScript form of the same
algorithms, which agreed with a standard build of Node on every argument tried.

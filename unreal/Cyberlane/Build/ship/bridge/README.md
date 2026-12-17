# Bridges

A `*.patch` here is a fix a delivery needs before the tree has it. `package.sh` applies it to the delivery's own
checkout only (never to a branch), names it in `ship.json` (`built_from`), reports it as retired once the tree has
the fix, and warns when it applies neither way. None is in force.

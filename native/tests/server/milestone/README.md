# Milestone references

`1v1-backstreet-5.json` and `4v4-district-7.json` are what `native/tests/server/milestone.test.cpp`
(`server.milestone`) expects of two whole bot matches on the C++ match server: the setup, the log's header, the number
of windows and commands, the state hash of every 50th window, a chain over every line of the command log and the end
record. Any change to the rules, the bots or `content/` changes them.

## When to re-record

After a change that is meant to change how a match plays: a rule, a bot, a balance or map value. Re-record in the
same commit as the change, and read the diff of the two files: the end record (winner, tick) and the number of windows
show how much the change moved. When the test fails without such a change, the failure is the finding; do not
re-record.

## How

From the root of the repository, with the build that `native/build.sh` makes:

    CL_MILESTONE_RECORD=1 native/build.sh test server.milestone

The test then plays the same matches and writes both files instead of comparing. On an unchanged tree it writes them
byte for byte as they are. Run `native/build.sh test server.milestone` afterwards to see it pass.

The Node and shell scripts beside them wrote the first references from the TypeScript server and drive the C++ server
over sockets; re-recording does not need them.

// The bot interface. A bot is an ordinary script client: once per command window it receives the filtered view
// of its player and answers with commands. It never touches the world state.
//
// The interface is plain data in both directions so that the Lua host of M4 can serve it one to one:
// `init` and `view` become Lua tables, the returned list becomes a table of command tables.
#include "bots/api.h"

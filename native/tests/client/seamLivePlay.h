// A quick match played live against a match server over a real socket (seamLivePlay.cpp).
#pragma once

#include <string>

namespace cl::client {

/**
 * Connects the client through the seam's socket to the server at `wsUrl`, asks for a quick match of four against four
 * against bots, loads and plays twenty seconds in real time (it walks to the middle of the map and attacks what it
 * meets), serving the event loop between the frames. Reports to the running test what it saw.
 */
void playQuickMatch(std::string wsUrl);

}  // namespace cl::client

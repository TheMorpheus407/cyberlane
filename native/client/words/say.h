// The lookup for the texts the client's logic words itself. A text is written in English where it is needed:
//
//   say("System")                                            a whole text
//   sayIn("shadows", "Off")                                  one that other languages word differently in this place
//   sayFormat("Join {server}", {{"server", name}})           a pattern: whole sentences, never glued from parts
//   sayCount(n, 0, "{n} entry", "{n} entries")               a pattern with a number of things
//
// tools/words-check collects these calls (and those of the widgets, CyberlaneWords.h) by reading the sources, so the
// English stands as a literal in the call, one call for each text: on ? say("On") : say("Off"), never say(on ? "On" : "Off").
// A table of texts marks its literals with WORDS and gives the entry to say later. The names of players, servers and Programs never go through it.
#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "client/view/words.h"

namespace cl::client {

/** The words of this thread's client from now on; null for plain English. The seam's door sets them (seamClient.cpp). */
void useWords(std::shared_ptr<const view::Words> words);

std::string say(std::string_view english);
std::string sayIn(std::string_view context, std::string_view english);
std::string sayFormat(std::string_view pattern, const view::WordArgs& args);
std::string sayCount(double n, int decimals, std::string_view one, std::string_view other, const view::WordArgs& args = {});

/** Marks a literal that is looked up later. */
constexpr const char* WORDS(const char* english) {
  return english;
}

}  // namespace cl::client

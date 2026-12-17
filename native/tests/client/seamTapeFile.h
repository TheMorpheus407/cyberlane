// The tapes of port/client/record.ts as files a test can read (seamTapeFile.cpp).
#pragma once

#include <string>

namespace cl::client {

/**
 * The path of `native/tests/client/tapes/<name>` (`skirmish.tape.jsonl`, `skirmish.frames.jsonl`). The tree holds
 * the tapes packed (`<name>.xz`); a file that is not there yet is unpacked first with `xz -dc`.
 */
std::string tapeFile(std::string name);

}  // namespace cl::client

// The program `cyberlane_server`: the entry point, which hands the command line to runMain (server/main.h).
// Platform code (argc, argv); everything else is main.cpp. The file ends in .cc so that no module takes it as its own.
#include <cstdio>

#include "server/main.h"

int main(int argc, char** argv) {
  // Whoever starts the server reads its lines as they come (a launcher waits for the address), also through a pipe.
#ifdef _WIN32
  // The C library of Windows has no line buffering (_IOLBF is full buffering there, and a size of 0 is an invalid
  // argument that ends the program): unbuffered, so that every line reaches the pipe at once.
  std::setvbuf(stdout, nullptr, _IONBF, 0);
#else
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
  cl::base::Array<std::string> args{};
  for (int i = 1; i < argc; i++) args.push(std::string(argv[i]));
  return static_cast<int>(cl::server::runMain(args));
}

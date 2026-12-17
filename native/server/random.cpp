// Randomness of the operating system (random.h). Platform code.
#include "server/random.h"

#include <cstdint>
#include <random>

namespace cl::server {

namespace {

std::random_device& device() {
  static thread_local std::random_device value;
  return value;
}

}  // namespace

std::string randomToken(double bytes) {
  static constexpr char ALPHABET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string raw;
  for (double i = 0; i < bytes; i++) raw.push_back(static_cast<char>(device()() & 0xff));
  std::string out;
  std::uint32_t value = 0;
  int bits = 0;
  for (const char c : raw) {
    value = (value << 8) | static_cast<unsigned char>(c);
    bits += 8;
    while (bits >= 6) {
      bits -= 6;
      out.push_back(ALPHABET[(value >> bits) & 63]);
    }
  }
  if (bits > 0) out.push_back(ALPHABET[(value << (6 - bits)) & 63]);
  return out;
}

double randomInt(double min, double max) {
  std::uniform_int_distribution<std::int64_t> pick(static_cast<std::int64_t>(min), static_cast<std::int64_t>(max) - 1);
  return static_cast<double>(pick(device()));
}

}  // namespace cl::server

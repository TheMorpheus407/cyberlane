// Paths of the file system from and to the UTF-8 text native/ keeps them in. Platform code, not translated code.
//
// On Linux a path is its bytes, and these are the identity. On Windows the narrow functions of the C++ library
// (std::ifstream of a std::string, std::filesystem::path of a std::string, path::string()) read and write paths in
// the system's code page, so a folder like C:\Users\Jürgen\AppData\Local\Cyberlane was another folder there, and a
// name outside that code page could not be opened at all. Every path native/ opens goes through fsPath.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace cl::base {

/** The file system's path for a path written as UTF-8. */
inline std::filesystem::path fsPath(std::string_view utf8) {
#ifdef _WIN32
  return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
#else
  return std::filesystem::path(utf8);
#endif
}

/** A path of the file system as UTF-8 text. */
inline std::string fsString(const std::filesystem::path& path) {
#ifdef _WIN32
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
#else
  return path.string();
#endif
}

/** The same with forward slashes on every system (path::generic_string). */
inline std::string fsGenericString(const std::filesystem::path& path) {
#ifdef _WIN32
  const std::u8string text = path.generic_u8string();
  return std::string(text.begin(), text.end());
#else
  return path.generic_string();
#endif
}

}  // namespace cl::base

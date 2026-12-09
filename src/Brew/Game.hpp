// Locating a BREW applet's files on disk.
#pragma once
#include <string>

namespace durendal {

struct GameFiles { std::string mod, mif, bar, name, error; bool ok = false; };

// Requires <name>.mif beside a <name>/ folder holding one .mod (and optionally <name>.bar); sets `error` otherwise.
GameFiles FindGame(const std::string& path);
std::string DefaultDataDir(const std::string& gameName);

} // namespace durendal

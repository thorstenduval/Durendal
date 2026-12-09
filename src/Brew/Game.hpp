// Locating a BREW applet's files on disk.
#pragma once
#include <string>

namespace durendal {

struct GameFiles { std::string mod, mif, name; bool ok = false; };

// Accepts a .mif, a .mod, or a folder containing them (one level of nesting allowed:
// "Game/game.mif" + "Game/game/game.mod", as BREW's applet directories are laid out).
GameFiles FindGame(const std::string& path);
std::string DefaultDataDir(const std::string& gameName);

} // namespace durendal

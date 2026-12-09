#include "Brew/Game.hpp"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace durendal {

static std::string Lower(std::string s) { for (auto& c : s) c = (char)tolower(c); return s; }

static fs::path FindByExt(const fs::path& dir, const std::string& ext, bool recurse, const std::string& stem = "") {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return {};
    fs::path any;
    auto consider = [&](const fs::directory_entry& e) {
        if (e.is_regular_file(ec) && Lower(e.path().extension().string()) == ext) {
            if (!stem.empty() && Lower(e.path().stem().string()) == Lower(stem)) return true;
            if (any.empty()) any = e.path();
        }
        return false;
    };
    for (auto& e : fs::directory_iterator(dir, ec)) if (consider(e)) return e.path();
    if (!any.empty() && stem.empty()) return any;
    if (recurse) for (auto& e : fs::directory_iterator(dir, ec)) if (e.is_directory(ec)) {
        fs::path r = FindByExt(e.path(), ext, false, stem);
        if (!r.empty()) return r;
    }
    return stem.empty() ? any : fs::path();
}

// Required layout (BREW applet directory):
//   <dir>/<name>.mif
//   <dir>/<name>/            holds exactly one .mod (preferably <name>.mod) plus the game's data
//   <dir>/<name>/<name>.bar  optional: many games ship their own resource packs instead
// Anything else is an error, and `error` says what to fix.
static fs::path FindCI(const fs::path& dir, const std::string& file) {
    std::error_code ec;
    for (auto& e : fs::directory_iterator(dir, ec)) if (Lower(e.path().filename().string()) == Lower(file)) return e.path();
    return {};
}

GameFiles FindGame(const std::string& input) {
    GameFiles g;
    fs::path p = fs::absolute(input);
    std::error_code ec;
    fs::path mif;
    if (fs::is_directory(p, ec)) {
        for (auto& e : fs::directory_iterator(p, ec)) if (Lower(e.path().extension().string()) == ".mif") { mif = e.path(); break; }
        if (mif.empty()) { g.error = "no .mif file in folder '" + p.string() + "'"; return g; }
    } else if (Lower(p.extension().string()) == ".mif") mif = p;
    else { g.error = "'" + p.string() + "' is not a .mif file or a folder (open the game's .mif)"; return g; }
    if (!fs::exists(mif, ec)) { g.error = "'" + mif.string() + "' does not exist"; return g; }
    std::string stem = mif.stem().string();
    fs::path folder = FindCI(mif.parent_path(), stem);
    if (folder.empty() || !fs::is_directory(folder, ec)) {
        g.error = "missing folder '" + stem + "/' next to " + mif.filename().string();
        if (!FindCI(mif.parent_path(), stem + ".zip").empty()) g.error += " (found " + stem + ".zip: extract it into " + stem + "/)";
        return g;
    }
    fs::path mod = FindCI(folder, stem + ".mod");
    if (mod.empty()) {   // game-specific module name: accept it only if it is unambiguous
        std::vector<fs::path> mods;
        for (auto& e : fs::directory_iterator(folder, ec)) if (e.is_regular_file(ec) && Lower(e.path().extension().string()) == ".mod") mods.push_back(e.path());
        if (mods.empty()) { g.error = "no .mod file in " + stem + "/"; return g; }
        if (mods.size() > 1) { g.error = "several .mod files in " + stem + "/ and none named " + stem + ".mod"; return g; }
        mod = mods[0];
    }
    if (fs::file_size(mod, ec) < 64) { g.error = "'" + mod.filename().string() + "' is too small to be a BREW module"; return g; }
    g.mif = mif.string(); g.mod = mod.string(); g.bar = FindCI(folder, stem + ".bar").string(); g.name = stem; g.ok = true;
    return g;
}

std::string DefaultDataDir(const std::string& name) {
    const char* home = getenv("HOME");
    return std::string(home ? home : ".") + "/Library/Application Support/Durendal/" + name + "/fs";
}

} // namespace durendal

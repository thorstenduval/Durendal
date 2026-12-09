#include "Brew/Game.hpp"
#include <algorithm>
#include <cstdlib>
#include <filesystem>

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
//   <dir>/<name>/<name>.mod
//   <dir>/<name>/<name>.bar
// Missing any of them is an error; `error` says which.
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
    if (folder.empty() || !fs::is_directory(folder, ec)) { g.error = "missing folder '" + stem + "/' next to " + mif.filename().string(); return g; }
    fs::path mod = FindCI(folder, stem + ".mod"), bar = FindCI(folder, stem + ".bar");
    if (mod.empty()) { g.error = "missing " + stem + "/" + stem + ".mod"; return g; }
    if (bar.empty()) { g.error = "missing " + stem + "/" + stem + ".bar"; return g; }
    g.mif = mif.string(); g.mod = mod.string(); g.bar = bar.string(); g.name = stem; g.ok = true;
    return g;
}

std::string DefaultDataDir(const std::string& name) {
    const char* home = getenv("HOME");
    return std::string(home ? home : ".") + "/Library/Application Support/Durendal/" + name + "/fs";
}

} // namespace durendal

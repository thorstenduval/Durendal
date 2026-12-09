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

GameFiles FindGame(const std::string& input) {
    GameFiles g;
    fs::path p = fs::absolute(input);
    std::error_code ec;
    fs::path dir, mif, mod;
    if (fs::is_directory(p, ec)) { dir = p; }
    else {
        std::string ext = Lower(p.extension().string());
        dir = p.parent_path();
        if (ext == ".mif") mif = p; else if (ext == ".mod") mod = p; else return g;
    }
    if (mif.empty()) mif = FindByExt(mod.empty() ? dir : mod.parent_path().parent_path(), ".mif", false);
    if (mif.empty() && !mod.empty()) mif = FindByExt(mod.parent_path(), ".mif", false);
    std::string stem = mif.empty() ? mod.stem().string() : mif.stem().string();
    if (mod.empty()) {
        mod = FindByExt(dir, ".mod", true, stem);
        if (mod.empty()) mod = FindByExt(dir / stem, ".mod", false);
    }
    if (mif.empty() || mod.empty()) return g;
    g.mif = mif.string(); g.mod = mod.string(); g.name = stem; g.ok = true;
    return g;
}

std::string DefaultDataDir(const std::string& name) {
    const char* home = getenv("HOME");
    return std::string(home ? home : ".") + "/Library/Application Support/Durendal/" + name + "/fs";
}

} // namespace durendal

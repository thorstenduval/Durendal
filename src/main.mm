#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "Platform/App.hpp"

using namespace durendal;

static void Usage() {
    std::puts(
"Durendal - BREW 1.1 emulator for macOS\n"
"\n"
"usage: durendal [options] [game.mif | game.mod | game-folder]\n"
"\n"
"  --device WxH[:depth]   screen size reported to the applet (default 120x160)\n"
"  --scale N              initial window zoom (default 3)\n"
"  --data-dir DIR         writable applet storage (default ~/Library/Application Support/Durendal/<game>/fs)\n"
"  --mute                 start with sound muted\n"
"  --verbose              log guest dbgprintf output and loader details\n"
"  --trace-hle            log every BREW API call\n"
"  --trace-cpu            log every guest instruction (very slow)\n"
"  --stats                print per-API call counts on exit\n"
"\n"
"headless mode (no window; for testing and screenshots):\n"
"  --headless             run without UI\n"
"  --run-ms N             emulated milliseconds to run (default 3000)\n"
"  --keys 'ms:KEY,...'    scripted key presses (KEY: up down left right select soft1 soft2 clr end send 0-9 star pound)\n"
"  --screenshot FILE.png  save the final frame\n"
"  --shot-at 'ms:FILE'    save a frame at the given emulated time (repeatable)\n");
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    Options o;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { Usage(); exit(2); } return argv[++i]; };
        if (a == "-h" || a == "--help") { Usage(); return 0; }
        else if (a == "--headless") o.headless = true;
        else if (a == "--verbose") o.verbose = true;
        else if (a == "--trace-hle") o.traceHle = true;
        else if (a == "--trace-cpu") o.traceCpu = true;
        else if (a == "--mute") o.mute = true;
        else if (a == "--stats") o.stats = true;
        else if (a == "--scale") o.scale = atoi(next().c_str());
        else if (a == "--data-dir") o.dataDir = next();
        else if (a == "--run-ms") o.runMs = strtoull(next().c_str(), nullptr, 10);
        else if (a == "--keys") o.keys = next();
        else if (a == "--screenshot") o.screenshot = next();
        else if (a == "--shot-at") o.shotAt.push_back(next());
        else if (a == "--device") {
            int w, h, d = 16; std::string v = next();
            if (sscanf(v.c_str(), "%dx%d:%d", &w, &h, &d) >= 2) { o.device.width = w; o.device.height = h; o.device.depth = d; o.device.name = v; }
            else { Usage(); return 2; }
        }
        else if (a[0] == '-') { fprintf(stderr, "unknown option %s\n", a.c_str()); Usage(); return 2; }
        else o.gamePath = a;
    }
    return o.headless ? RunHeadless(o) : RunGui(o);
}

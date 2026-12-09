#pragma once
#include <string>
#include <vector>
#include "Brew/Runtime.hpp"

namespace durendal {

struct Options {
    std::string gamePath;
    std::string dataDir;
    DeviceProfile device;
    bool headless = false;
    bool verbose = false;
    bool traceHle = false;
    bool traceCpu = false;
    bool mute = false;
    int scale = 3;
    uint64_t runMs = 0;                  // headless: emulated run time
    std::string screenshot;              // headless: PNG written at the end
    std::vector<std::string> shotAt;     // headless: "ms:path" extra screenshots
    std::string keys;                    // headless: "ms:key,ms:key"
    bool stats = false;
};

int RunGui(Options opt);
int RunHeadless(Options opt);
uint32_t KeyFromName(const std::string& name);

} // namespace durendal

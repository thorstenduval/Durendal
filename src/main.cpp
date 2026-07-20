#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <SDL.h>

#include "Cpu/unicorn_cpu.h"
#include "Loader/bar_parser.h"
#include "Loader/mif_parser.h"
#include "Loader/mod_loader.h"
#include "Bridge/hle_bridge.h"

namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
    std::setvbuf(stdout, NULL, _IOLBF, 0);
    std::setvbuf(stderr, NULL, _IOLBF, 0);
    bool selftest_only = false;
    std::string target_path = "";
    std::string log_path = "";

    // Simple CLI arg parsing
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--selftest") {
            selftest_only = true;
        } else if (arg == "--log" && i + 1 < argc) {
            log_path = argv[++i];
        } else {
            target_path = arg;
        }
    }

    if (!log_path.empty()) {
        std::freopen(log_path.c_str(), "w", stdout);
        std::freopen(log_path.c_str(), "a", stderr);
        std::setvbuf(stdout, NULL, _IOLBF, 0);
        std::setvbuf(stderr, NULL, _IOLBF, 0);
    }

    if (selftest_only) {
        bool res = durendal::RunCpuSelfTest();
        return res ? 0 : 1;
    }

    if (target_path.empty()) {
        std::cout << "Durendal BREW 1.1 Emulator" << std::endl;
        std::cout << "Usage: durendal [--selftest] <path_to_game_mif_or_folder>" << std::endl;
        return 1;
    }

    // Resolve paths
    fs::path target(target_path);
    fs::path mif_path;
    fs::path mod_path;
    fs::path bar_path;

    if (fs::is_directory(target)) {
        // Search for .mif, .mod, .bar files in directory
        for (const auto& entry : fs::directory_iterator(target)) {
            if (entry.path().extension() == ".mif") mif_path = entry.path();
            else if (entry.path().extension() == ".mod") mod_path = entry.path();
            else if (entry.path().extension() == ".bar") {
                // If there are multiple bars (e.g. bowling.bar, bowling2.bar), keep the primary one
                if (bar_path.empty() || entry.path().filename().string().find("local") == std::string::npos) {
                    bar_path = entry.path();
                }
            }
        }
    } else if (target.extension() == ".mif") {
        mif_path = target;
        // Search flat folder layout next to MIF
        fs::path dir = target.parent_path();
        std::string name = target.stem().string();
        mod_path = dir / (name + ".mod");
        bar_path = dir / (name + ".bar");
        if (!fs::exists(mod_path)) {
            // Check in bowling/ subdirectory if nested
            mod_path = dir / name / (name + ".mod");
            bar_path = dir / name / (name + ".bar");
        }
    }

    if (!fs::exists(mif_path) || !fs::exists(mod_path)) {
        std::cerr << "Error: Could not locate game files (.mif / .mod)." << std::endl;
        std::cerr << "MIF: " << mif_path << " (Exists: " << fs::exists(mif_path) << ")" << std::endl;
        std::cerr << "MOD: " << mod_path << " (Exists: " << fs::exists(mod_path) << ")" << std::endl;
        return 1;
    }

    std::printf("[durendal] Target Applet: %s\n", mif_path.filename().string().c_str());

    // 1. Parse MIF and extract ClassID
    uint32_t clsid = durendal::ParseMifClassId(mif_path.string());
    if (clsid == 0) {
        std::cerr << "Error: Failed to parse ClassID from MIF: " << mif_path << std::endl;
        return 1;
    }
    std::printf("[loader] Parsed Applet ClassID: 0x%08X\n", clsid);

    // 2. Initialize SDL2 display
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) < 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << std::endl;
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "Durendal BREW 1.1 Emulator",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        240, 320, // 2x scaled portrait phone screen
        SDL_WINDOW_SHOWN
    );

    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << std::endl;
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    SDL_Texture* texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_RGBA8888,
        SDL_TEXTUREACCESS_STREAMING,
        120, 160
    );

    if (!texture) {
        std::cerr << "SDL_CreateTexture failed: " << SDL_GetError() << std::endl;
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // 3. Initialize CPU and HLE Bridge
    durendal::ArmCpu cpu;
    if (!cpu.Init()) {
        std::cerr << "CPU Init failed: " << cpu.last_error() << std::endl;
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    durendal::HleBridge bridge(cpu);
    if (!bridge.Setup()) {
        std::cerr << "HLE Bridge Setup failed." << std::endl;
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    bridge.SetSdl(window, renderer, texture);

    // Load game resources if .bar exists
    if (fs::exists(bar_path)) {
        bridge.LoadBar(bar_path.string());
    }

    // Set up HLE Objects
    uint32_t helper_addr = bridge.SetupHelperTable();
    uint32_t shell_addr = bridge.SetupShell();
    uint32_t display_addr = bridge.SetupDisplay();
    uint32_t module_addr = bridge.SetupModule();

    // 4. Load the guest MOD executable
    constexpr uint32_t kModBase = 0x20000000;
    uint32_t entry_point = durendal::LoadModFile(cpu, mod_path.string(), kModBase, helper_addr);
    if (entry_point == 0) {
        std::cerr << "Failed to load MOD file." << std::endl;
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // 5. Execute AEEMod_Load(IShell *ps, void *ph, IModule **ppMod)
    // Allocate 4 bytes in scratch space to receive the returned IModule pointer
    uint32_t ppMod_guest_addr = kModBase + 0x4000; // safe scratch location inside mapped page
    bridge.WriteU32(ppMod_guest_addr, 0);

    std::printf("[loader] Calling AEEMod_Load...\n");
    cpu.SetReg(UC_ARM_REG_R0, shell_addr); // ps
    cpu.SetReg(UC_ARM_REG_R1, 0);          // ph
    cpu.SetReg(UC_ARM_REG_R2, ppMod_guest_addr); // ppMod
    
    constexpr uint32_t kExitSentinel = 0xFFFFFFF0;
    cpu.SetReg(UC_ARM_REG_LR, kExitSentinel);

    // Start execution at entry point
    if (!cpu.Run(entry_point, kExitSentinel)) {
        std::cerr << "Error during AEEMod_Load execution: " << cpu.last_error() << std::endl;
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    uint32_t ret = cpu.GetReg(UC_ARM_REG_R0);
    uint32_t pMod = bridge.ReadU32(ppMod_guest_addr);
    std::printf("[loader] AEEMod_Load returned: %d (IModule guest ptr: 0x%08X)\n", static_cast<int32_t>(ret), pMod);

    uint32_t pApplet = 0;
    uint32_t pfnHandleEvent = 0;

    if (ret == 0 && pMod != 0) {
        // 6. Call IModule_CreateInstance(pMod, ps, ClsID, ppApplet)
        uint32_t pMod_vtbl = bridge.ReadU32(pMod);
        uint32_t pfnCreateInstance = bridge.ReadU32(pMod_vtbl + 8); // Index 2 (AddRef=0, Release=4, CreateInstance=8)

        uint32_t ppApplet_guest_addr = kModBase + 0x4004;
        bridge.WriteU32(ppApplet_guest_addr, 0);

        std::printf("[loader] Calling IModule_CreateInstance (pfn=0x%08X)...\n", pfnCreateInstance);
        cpu.SetReg(UC_ARM_REG_R0, pMod);
        cpu.SetReg(UC_ARM_REG_R1, shell_addr);
        cpu.SetReg(UC_ARM_REG_R2, clsid);
        cpu.SetReg(UC_ARM_REG_R3, ppApplet_guest_addr);
        cpu.SetReg(UC_ARM_REG_LR, kExitSentinel);

        if (!cpu.Run(pfnCreateInstance, kExitSentinel)) {
            std::cerr << "Error during IModule_CreateInstance execution: " << cpu.last_error() << std::endl;
        } else {
            uint32_t ci_ret = cpu.GetReg(UC_ARM_REG_R0);
            pApplet = bridge.ReadU32(ppApplet_guest_addr);
            std::printf("[loader] IModule_CreateInstance returned: %d (IApplet guest ptr: 0x%08X)\n", static_cast<int32_t>(ci_ret), pApplet);
        }
    }

    if (pApplet != 0) {
        // 7. Boot the applet by calling HandleEvent(pApplet, EVT_APP_START, 0, 0)
        uint32_t pApplet_vtbl = bridge.ReadU32(pApplet);
        pfnHandleEvent = bridge.ReadU32(pApplet_vtbl + 8); // Index 2 (AddRef=0, Release=4, HandleEvent=8)

        std::printf("[loader] Sending EVT_APP_START (pfn=0x%08X)...\n", pfnHandleEvent);
        cpu.SetReg(UC_ARM_REG_R0, pApplet);
        cpu.SetReg(UC_ARM_REG_R1, 0); // EVT_APP_START = 0
        cpu.SetReg(UC_ARM_REG_R2, 0); // wParam = 0
        cpu.SetReg(UC_ARM_REG_R3, 0); // dwParam = 0
        cpu.SetReg(UC_ARM_REG_LR, kExitSentinel);

        if (!cpu.Run(pfnHandleEvent, kExitSentinel)) {
            std::cerr << "Error during EVT_APP_START execution: " << cpu.last_error() << std::endl;
        } else {
            uint32_t he_ret = cpu.GetReg(UC_ARM_REG_R0);
            std::printf("[loader] HandleEvent(EVT_APP_START) returned: %d\n", he_ret);
        }
    }

    auto send_event = [&](uint32_t evt, uint32_t wParam, uint32_t dwParam) {
        if (pApplet != 0 && pfnHandleEvent != 0) {
            cpu.SetReg(UC_ARM_REG_R0, pApplet);
            cpu.SetReg(UC_ARM_REG_R1, evt);
            cpu.SetReg(UC_ARM_REG_R2, wParam);
            cpu.SetReg(UC_ARM_REG_R3, dwParam);
            cpu.SetReg(UC_ARM_REG_LR, kExitSentinel);
            if (!cpu.Run(pfnHandleEvent, kExitSentinel)) {
                std::cerr << "Error sending event " << evt << " to applet: " << cpu.last_error() << std::endl;
            }
        }
    };

    auto map_key = [](SDL_Keycode sym) -> uint32_t {
        switch (sym) {
            case SDLK_UP:        return 0xE031; // AVK_UP
            case SDLK_DOWN:      return 0xE032; // AVK_DOWN
            case SDLK_LEFT:      return 0xE033; // AVK_LEFT
            case SDLK_RIGHT:     return 0xE034; // AVK_RIGHT
            case SDLK_RETURN:
            case SDLK_SPACE:     return 0xE035; // AVK_SELECT
            case SDLK_1:         return 0xE022; // AVK_1
            case SDLK_2:         return 0xE023; // AVK_2
            case SDLK_3:         return 0xE024; // AVK_3
            case SDLK_4:         return 0xE025; // AVK_4
            case SDLK_5:         return 0xE026; // AVK_5
            case SDLK_6:         return 0xE027; // AVK_6
            case SDLK_7:         return 0xE028; // AVK_7
            case SDLK_8:         return 0xE029; // AVK_8
            case SDLK_9:         return 0xE02a; // AVK_9
            case SDLK_0:         return 0xE021; // AVK_0
            case SDLK_q:         return 0xE036; // AVK_SOFT1
            case SDLK_w:         return 0xE037; // AVK_SOFT2
            case SDLK_BACKSPACE: return 0xE030; // AVK_CLR
            default:             return 0;      // Unmapped
        }
    };

    // Main event loop
    bool running = true;
    SDL_Event event;
    while (running) {
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_KEYDOWN) {
                if (event.key.keysym.sym == SDLK_ESCAPE) {
                    running = false;
                    continue;
                }
                if (event.key.repeat == 0) {
                    uint32_t avk = map_key(event.key.keysym.sym);
                    if (avk != 0) {
                        std::printf("[input] Key down: 0x%04X\n", avk);
                        if (bridge.IsPromptActive()) {
                            bridge.HandlePromptKey(avk);
                        } else {
                            send_event(0x101 /* EVT_KEY_PRESS */, avk, 0);
                        }
                    }
                }
            } else if (event.type == SDL_KEYUP) {
                uint32_t avk = map_key(event.key.keysym.sym);
                if (avk != 0) {
                    std::printf("[input] Key up: 0x%04X\n", avk);
                    if (!bridge.IsPromptActive()) {
                        send_event(0x102 /* EVT_KEY_RELEASE */, avk, 0);
                        send_event(0x100 /* EVT_KEY */, avk, 0);
                    }
                }
            }
        }
        
        // Poll active timers
        bridge.PollTimers();

        // Check for pending prompt commands to send to applet
        uint32_t prompt_cmd = 0;
        if (bridge.GetPendingPromptCommand(prompt_cmd)) {
            std::printf("[prompt] Sending selection command %d to applet\n", prompt_cmd);
            send_event(0x200 /* EVT_COMMAND */, prompt_cmd, 0);
        }
 
        SDL_Delay(16); // ~60fps
    }

    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

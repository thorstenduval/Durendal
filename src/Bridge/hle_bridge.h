#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <functional>
#include <memory>
#include <algorithm>

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
struct SDL_Surface;

namespace durendal {

class ArmCpu;

class GuestHeap {
public:
    GuestHeap(uint32_t base, uint32_t size);
    uint32_t Malloc(uint32_t size);
    void Free(uint32_t addr);
    uint32_t Realloc(uint32_t addr, uint32_t size);
    uint32_t GetFreeSize() const;
    uint32_t GetAllocatedSize(uint32_t addr) const;

private:
    struct Block {
        uint32_t addr;
        uint32_t size;
    };
    std::vector<Block> free_blocks_;
    std::unordered_map<uint32_t, uint32_t> allocated_;

    void Merge();
};

class BarParser;

class HleBridge {
public:
    using HleHandler = std::function<uint64_t(const std::vector<uint32_t>& args)>;

    HleBridge(ArmCpu& cpu);
    ~HleBridge();

    // Map segments and install Unicorn hook
    bool Setup();

    // Set up standard library helper functions
    uint32_t SetupHelperTable();

    // Set up IShell object in guest memory
    uint32_t SetupShell();

    // Set up IModule object in guest memory
    uint32_t SetupModule();

    // Set up IDisplay object in guest memory
    uint32_t SetupDisplay();

    // Set up ISound object in guest memory
    uint32_t SetupSound();

    // Set up ISoundPlayer object in guest memory
    uint32_t SetupSoundPlayer();

    // Set up IFileMgr object in guest memory
    uint32_t SetupFileMgr();

    // Set up IFile object in guest memory
    uint32_t SetupFile(std::FILE* f, const std::string& path);

    // Helper to draw a single character
    void DrawChar(char c, int x, int y, uint32_t color);

    // Load a .bar file for resource queries
    bool LoadBar(const std::string& path);

    // Set SDL render targets
    void SetSdl(SDL_Window* win, SDL_Renderer* ren, SDL_Texture* tex);

    // Poll and dispatch timers
    void PollTimers();

    // Helpers to write/read guest memory types
    void WriteU32(uint32_t addr, uint32_t val);
    uint32_t ReadU32(uint32_t addr);
    std::string ReadStr(uint32_t addr);
    void WriteStr(uint32_t addr, const std::string& str);
    std::vector<uint16_t> ReadWStr(uint32_t addr);
    void WriteWStr(uint32_t addr, const std::vector<uint16_t>& wstr);

    // Guest Heap Access
    GuestHeap& heap() { return *heap_; }

    uint32_t helper_table_addr() const { return helper_table_addr_; }
    uint32_t shell_addr() const { return shell_addr_; }
    uint32_t module_addr() const { return module_addr_; }
    uint32_t display_addr() const { return display_addr_; }

    void SetVerbose(bool verbose) { verbose_ = verbose; }

    // Prompt Dialog Interactivity
    bool IsPromptActive() const { return prompt_active_; }
    void HandlePromptKey(uint32_t avk);
    bool GetPendingPromptCommand(uint32_t& cmd);
    void DrawPrompt();
    void DrawString(const std::string& str, int x, int y, uint32_t color);

private:
    // Trap handler called by Unicorn code hook
    static void OnCodeHook(void* uc, uint64_t addr, uint32_t size, void* user);
    void HandleCodeHook(uint64_t addr);

    // Simulate bx lr
    void ForceReturn();

    // Registers a C++ handler to a dynamic sentinel address
    uint32_t Register(const std::string& name, HleHandler handler);

    // Bump allocator for guest Objects/vtables
    uint32_t ScratchAlloc(uint32_t size);

    // Create a virtual IImage object
    uint32_t CreateImageObject(uint16_t res_id, const std::string& res_file);

    ArmCpu& cpu_;
    std::unique_ptr<GuestHeap> heap_;

    struct HleFunction {
        std::string name;
        HleHandler handler;
    };
    std::unordered_map<uint32_t, HleFunction> sentinels_;
    uint32_t next_sentinel_addr_ = 0x10000000;

    // Bump allocator pointer in HLE objects segment
    uint32_t scratch_ptr_ = 0x30000000;

    uint32_t helper_table_addr_ = 0;
    uint32_t shell_addr_ = 0;
    uint32_t module_addr_ = 0;
    uint32_t display_addr_ = 0;

    // Resource manager
    std::string res_folder_;
    std::unordered_map<std::string, std::shared_ptr<BarParser>> bar_cache_;

    // Timer queue
    struct GuestTimer {
        uint32_t ms;
        uint64_t expiration;
        uint32_t pfn;
        uint32_t pUser;
    };
    std::vector<GuestTimer> timers_;

    // SDL renderer context
    SDL_Window* sdl_win_ = nullptr;
    SDL_Renderer* sdl_ren_ = nullptr;
    SDL_Texture* sdl_tex_ = nullptr;

    // Host screen buffer (120 x 160 x 4, RGBA)
    std::vector<uint32_t> fb_;
    uint32_t current_color_ = 0xFFFFFFFF; // Current drawing color

    // Decoded host-side surfaces
    std::vector<SDL_Surface*> images_;

    // Track open files
    std::vector<std::FILE*> files_;

    bool verbose_ = true;

    // Prompt state
    bool prompt_active_ = false;
    std::string prompt_title_;
    std::vector<std::string> prompt_desc_lines_;
    std::vector<uint16_t> prompt_btn_ids_;
    std::string prompt_bar_file_;
    int prompt_selected_idx_ = 0;
    uint16_t prompt_def_btn_ = 0;
    std::vector<uint32_t> fb_backup_;
    bool has_pending_command_ = false;
    uint32_t pending_command_ = 0;
};

} // namespace durendal

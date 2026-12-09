// Host services behind the BREW interfaces: display (CoreGraphics/CoreText/ImageIO),
// sound (AVFoundation/AudioToolbox) and the sandboxed file system.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "Brew/Runtime.hpp"

namespace durendal {

// RGBVAL: R<<8 | G<<16 | B<<24 (AEEDisp.h MAKE_RGB)
constexpr uint32_t RGBV(int r, int g, int b) { return ((uint32_t)r << 8) | ((uint32_t)g << 16) | ((uint32_t)b << 24); }

// ------------------------------------------------------------------ display
struct HostImage;   // decoded bitmap (CGImage inside)

class Display {
public:
    explicit Display(Runtime& rt);
    ~Display();
    void Reset();
    int width() const;
    int height() const;

    std::shared_ptr<HostImage> Decode(const uint8_t* data, size_t n, const std::string& mime);
    static void ImageSize(const HostImage& im, int* w, int* h);
    // Draw part of an image (source rect in image pixels) at dx,dy. rop = AEERasterOp.
    void DrawImage(const HostImage& im, int dx, int dy, int sx, int sy, int sw, int sh, int rop);
    void FillRect(int x, int y, int w, int h, uint32_t rgbval);
    // Raw RGB565 rows (pitch in bytes). keyed: 0xF81F (magenta) is left transparent.
    void BlitRGB565(const uint8_t* src, int pitch, int sw, int sh, int sx, int sy, int cx, int cy, int dx, int dy, bool keyed);
    void FrameRect(int x, int y, int w, int h, uint32_t rgbval);
    void InvertRect(int x, int y, int w, int h);
    void DrawLine(int x0, int y0, int x1, int y1, uint32_t rgbval);
    // Ellipse inscribed in the box; arc/pie use degrees (0 = east, counter-clockwise).
    void DrawEllipse(int x, int y, int w, int h, uint32_t stroke, uint32_t fill, bool doFill, bool doStroke);
    void DrawArc(int cx, int cy, int r, int startDeg, int sweepDeg, bool pie, uint32_t stroke, uint32_t fill, bool doFill, bool doStroke);
    void DrawPoly(const std::vector<std::pair<int,int>>& pts, bool closed, uint32_t stroke, uint32_t fill, bool doFill, bool doStroke);
    // font: AEE_FONT_*. Returns width in pixels.
    int MeasureText(int font, const std::u16string& s, int maxWidth = -1, int* fits = nullptr);
    void FontMetrics(int font, int* ascent, int* descent);
    void DrawText(int font, const std::u16string& s, int x, int y, uint32_t rgbval);

    // Present the back buffer. Returns the frame counter.
    void Present();
    uint64_t frames() const { return frames_; }
    // BGRA8 premultiplied snapshot of the last presented frame.
    const std::vector<uint8_t>& frontBuffer() const { return front_; }
    bool SavePNG(const std::string& path) const;
    std::function<void()> on_present;

    // colors set via IDISPLAY_SetColor
    uint32_t color[20] = {};
    uint32_t guest() const { return guest_; }
    void set_guest(uint32_t g) { guest_ = g; }
    // Native bitmap support for IDISPLAY_BitBlt(pbm): read 8/16bpp device bitmaps from guest memory.
    uint32_t annunciators = 0;
    bool backlight = true;

private:
    struct Impl;
    std::unique_ptr<Impl> p_;
    Runtime& rt_;
    std::vector<uint8_t> front_;
    uint64_t frames_ = 0;
    uint32_t guest_ = 0;
};

// -------------------------------------------------------------------- sound
class SoundEngine {
public:
    explicit SoundEngine(Runtime& rt);
    ~SoundEngine();
    enum Kind { Unknown, Midi, Mp3, Wav, Qcp, Pmd };
    static Kind Sniff(const uint8_t* d, size_t n, const std::string& mime = "");
    // Play encoded audio. Returns a handle (>0) or 0 on failure.
    int Play(const std::vector<uint8_t>& data, Kind kind, float volume, int loops = 0);
    void Stop(int handle);
    void StopAll();
    bool IsPlaying(int handle) const;
    void SetVolume(int handle, float v);
    void SetPaused(bool p);
    void Pause(int handle, bool p);
    // Fire a square/sine tone (ISound_PlayTone). freq in Hz, ms duration.
    int Tone(int freq, int ms, float volume);
    // Poll for finished sounds; fires callbacks on the main thread.
    void Poll();
    std::function<void(int handle, bool ok)> on_finished;
    bool muted = false;
    // Headless runs use a virtual clock: sounds then "finish" after their nominal duration of emulated time.
    bool virtual_time = false;
    float master = 1.0f;
    uint64_t played = 0;
    double Duration(int handle) const;
private:
    struct Impl;
    std::unique_ptr<Impl> p_;
    Runtime& rt_;
};

// ------------------------------------------------------------- file system
class FileSystem {
public:
    explicit FileSystem(Runtime& rt) : rt_(rt) {}
    void SetRoot(const std::string& dir);
    const std::string& root() const { return root_; }
    // BREW path ("fs:/..." optional, '/' or '\\' separators) -> host path. Empty if it escapes the sandbox.
    std::string Resolve(const std::string& brewPath, bool allowAppDir = false) const;
private:
    Runtime& rt_;
    std::string root_;
};

void InstallServices(Runtime& rt);
void InstallShell(Runtime& rt);
void InstallDisplay(Runtime& rt);
void InstallFiles(Runtime& rt);
void InstallSound(Runtime& rt);
void InstallMisc(Runtime& rt);
void InstallGraphics(Runtime& rt);
void InstallControls(Runtime& rt);
void InstallDatabase(Runtime& rt);

} // namespace durendal

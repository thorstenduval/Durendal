// SoundEngine (AVFoundation) + ISoundPlayer / ISound interfaces.
#include "Brew/Services.hpp"
#import <AVFoundation/AVFoundation.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace durendal {

struct SoundEngine::Impl {
    struct Voice {
        AVAudioPlayer* ap = nil;
        AVMIDIPlayer* mp = nil;
        bool paused = false;
        float vol = 1;
        bool midiStarted = false;
        uint64_t startMs = 0, durMs = 0;
    };
    std::map<int, Voice> voices;
    int next = 1;
    bool globalPause = false;
};

SoundEngine::SoundEngine(Runtime& rt) : p_(new Impl), rt_(rt) {}
SoundEngine::~SoundEngine() { StopAll(); }

SoundEngine::Kind SoundEngine::Sniff(const uint8_t* d, size_t n, const std::string& mime) {
    if (mime == "image/mid" || mime == "audio/mid" || mime == "audio/midi") return Midi;
    if (n >= 4 && !memcmp(d, "MThd", 4)) return Midi;
    if (n >= 4 && !memcmp(d, "RIFF", 4)) return Wav;
    if (n >= 3 && !memcmp(d, "ID3", 3)) return Mp3;
    if (n >= 2 && d[0] == 0xFF && (d[1] & 0xE0) == 0xE0) return Mp3;
    return Unknown;
}

int SoundEngine::Play(const std::vector<uint8_t>& data, Kind kind, float volume, int loops) {
    @autoreleasepool {
        if (data.empty()) return 0;
        NSData* nd = [NSData dataWithBytes:data.data() length:data.size()];
        if (const char* dump = getenv("DURENDAL_DUMP_SOUND")) { [nd writeToFile:[NSString stringWithFormat:@"%s.%d", dump, played] atomically:YES]; }
        Impl::Voice v; v.vol = volume;
        float vol = muted ? 0 : volume * master;
        NSError* err = nil;
        if (kind == Midi) {
            v.mp = [[AVMIDIPlayer alloc] initWithData:nd soundBankURL:nil error:&err];
            if (!v.mp) { rt_.Log("[sound] cannot create MIDI player: %s", err.localizedDescription.UTF8String); return 0; }
            [v.mp prepareToPlay];
            if (!p_->globalPause && !muted) { [v.mp play:nil]; v.midiStarted = true; }   // AVMIDIPlayer has no volume: muted means not started
            rt_.Log("[sound] MIDI %zu bytes, %.1fs%s", data.size(), v.mp.duration, muted ? " (muted)" : "");
        } else {
            v.ap = [[AVAudioPlayer alloc] initWithData:nd error:&err];
            if (!v.ap) { rt_.Log("[sound] cannot decode audio: %s", err.localizedDescription.UTF8String); return 0; }
            v.ap.volume = vol; v.ap.numberOfLoops = loops;
            [v.ap prepareToPlay];
            rt_.Log("[sound] audio %zu bytes, %.1fs%s", data.size(), v.ap.duration, muted ? " (muted)" : "");
            if (!p_->globalPause) [v.ap play];
        }
        v.startMs = rt_.NowMs(); v.durMs = (uint64_t)((v.ap ? v.ap.duration : v.mp.duration) * 1000);
        int h = p_->next++;
        p_->voices[h] = v;
        played++;
        return h;
    }
}

void SoundEngine::Stop(int h) {
    auto it = p_->voices.find(h);
    if (it == p_->voices.end()) return;
    @autoreleasepool { if (it->second.ap) [it->second.ap stop]; if (it->second.mp) [it->second.mp stop]; }
    p_->voices.erase(it);
}
void SoundEngine::StopAll() { std::vector<int> ids; for (auto& v : p_->voices) ids.push_back(v.first); for (int h : ids) Stop(h); }

bool SoundEngine::IsPlaying(int h) const {
    auto it = p_->voices.find(h);
    if (it == p_->voices.end()) return false;
    return it->second.paused || (it->second.ap ? it->second.ap.playing : it->second.mp.playing);
}
double SoundEngine::Duration(int h) const {
    auto it = p_->voices.find(h);
    if (it == p_->voices.end()) return 0;
    return it->second.ap ? it->second.ap.duration : it->second.mp.duration;
}
void SoundEngine::SetVolume(int h, float v) {
    auto it = p_->voices.find(h);
    if (it == p_->voices.end()) return;
    it->second.vol = v;
    if (it->second.ap) it->second.ap.volume = muted ? 0 : v * master;
}
void SoundEngine::Pause(int h, bool pause) {
    auto it = p_->voices.find(h);
    if (it == p_->voices.end()) return;
    auto& v = it->second;
    if (pause && !v.paused) { v.paused = true; if (v.ap) [v.ap pause]; if (v.mp) [v.mp stop]; }
    else if (!pause && v.paused) { v.paused = false; if (v.ap) [v.ap play]; if (v.mp) [v.mp play:nil]; }
}
void SoundEngine::SetPaused(bool p) {
    p_->globalPause = p;
    for (auto& kv : p_->voices) {
        auto& v = kv.second;
        if (p) { if (v.ap) [v.ap pause]; if (v.mp) [v.mp stop]; }
        else if (!v.paused) { if (v.ap) [v.ap play]; if (v.mp) [v.mp play:nil]; }
    }
}

int SoundEngine::Tone(int freq, int ms, float volume) {
    // 8 kHz mono 16-bit WAV with a short fade to avoid clicks.
    const int rate = 22050; int n = rate * ms / 1000;
    std::vector<uint8_t> wav(44 + n * 2);
    auto w32 = [&](int o, uint32_t v) { memcpy(&wav[o], &v, 4); };
    auto w16 = [&](int o, uint16_t v) { memcpy(&wav[o], &v, 2); };
    memcpy(&wav[0], "RIFF", 4); w32(4, 36 + n * 2); memcpy(&wav[8], "WAVEfmt ", 8); w32(16, 16); w16(20, 1); w16(22, 1);
    w32(24, rate); w32(28, rate * 2); w16(32, 2); w16(34, 16); memcpy(&wav[36], "data", 4); w32(40, n * 2);
    for (int i = 0; i < n; i++) {
        double env = std::min({1.0, i / 200.0, (n - i) / 200.0});
        int16_t s = (int16_t)(std::sin(2 * M_PI * freq * i / rate) * 12000 * env);
        memcpy(&wav[44 + i * 2], &s, 2);
    }
    return Play(wav, Wav, volume);
}

void SoundEngine::Poll() {
    std::vector<int> done;
    for (auto& kv : p_->voices) {
        auto& v = kv.second;
        if (v.paused || p_->globalPause) continue;
        if (virtual_time) { if (rt_.NowMs() >= v.startMs + v.durMs) done.push_back(kv.first); continue; }
        bool playing = v.ap ? v.ap.playing : v.mp.playing;
        if (v.mp && !v.midiStarted) continue;
        if (!playing) done.push_back(kv.first);
    }
    for (int h : done) { p_->voices.erase(h); if (on_finished) on_finished(h, true); }
}

// =========================================================== guest interfaces
namespace {
enum { PLAYER_STATUS_SUCCESS = 1, PLAYER_PAUSE = 4, PLAYER_RESUME = 5, PLAYER_ABORTED = 12, PLAYER_DONE = 14, PLAYER_FAILURE = 15 };

struct PlayerObj : Object {
    std::vector<uint8_t> data;
    SoundEngine::Kind kind = SoundEngine::Unknown;
    int handle = 0;
    uint32_t pfn = 0, user = 0;
    int vol = 100;
    PlayerObj(Runtime& rt) : Object(rt, "ISoundPlayer") {}
    ~PlayerObj() override { if (handle) rt.sound()->Stop(handle); }
};
}

void InstallSound(Runtime& rt) {
    Runtime* R = &rt;
    auto notify = [R](std::shared_ptr<PlayerObj> p, int cmd, int status) {
        uint32_t g = p->guest;
        R->Post([R, p, g, cmd, status] {
            if (p->pfn && R->FindObject(g)) R->Call(p->pfn, {p->user, (uint32_t)cmd, (uint32_t)status, 0});
        });
    };
    // Players waiting for completion are tracked here so Poll() can route finish events.
    auto active = std::make_shared<std::map<int, std::weak_ptr<PlayerObj>>>();
    rt.sound()->on_finished = [active, notify](int h, bool) {
        auto it = active->find(h);
        if (it == active->end()) return;
        if (auto p = it->second.lock()) { p->handle = 0; notify(p, 1, PLAYER_DONE); }
        active->erase(it);
    };

    rt.RegisterClass(0x01002000 /*AEECLSID_SOUNDPLAYER*/, [R, notify, active] {
        auto p = std::make_shared<PlayerObj>(*R);
        PlayerObj* P = p.get();
        std::weak_ptr<PlayerObj> wp = p;
        p->On("RegisterNotify", [P](Args& a) { P->pfn = a.u(1); P->user = a.u(2); return 0u; });
        p->On("Set", [R, P](Args& a) {
            // (po, eInput, pData): SDT_FILE -> file name; SDT_BUFFER -> raw buffer (size unknown, use SetInfo)
            if (a.u(1) == 1) {
                std::string host = R->fs()->Resolve(R->ReadCStr(a.u(2)), true);
                std::FILE* f = std::fopen(host.c_str(), "rb");
                if (f) { std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET); P->data.resize(n); (void)!std::fread(P->data.data(), 1, n, f); std::fclose(f); }
                else P->data.clear();
            } else if (a.u(1) == 2) {
                // Guess the extent: MIDI header + track chunks.
                std::vector<uint8_t> hdr = R->ReadBytes(a.u(2), 14);
                size_t total = 14;
                if (hdr.size() >= 14 && !memcmp(hdr.data(), "MThd", 4)) {
                    int tracks = (hdr[10] << 8) | hdr[11];
                    uint32_t pos = a.u(2) + 14;
                    for (int t = 0; t < tracks; t++) {
                        auto ch = R->ReadBytes(pos, 8);
                        uint32_t len = (ch[4] << 24) | (ch[5] << 16) | (ch[6] << 8) | ch[7];
                        pos += 8 + len; total += 8 + len;
                    }
                }
                P->data = R->ReadBytes(a.u(2), total);
            }
            P->kind = SoundEngine::Sniff(P->data.data(), P->data.size());
            return 0u; });
        p->On("SetInfo", [R, P](Args& a) {
            uint32_t pi = a.u(1);
            uint32_t input = R->ReadU32(pi), ptr = R->ReadU32(pi + 4), size = R->ReadU32(pi + 8);
            if (input == 2) P->data = R->ReadBytes(ptr, size);
            else if (input == 1) {
                std::FILE* f = std::fopen(R->fs()->Resolve(R->ReadCStr(ptr), true).c_str(), "rb");
                if (!f) { P->data.clear(); return (uint32_t)EFAILED; }
                std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET); P->data.resize(n); (void)!std::fread(P->data.data(), 1, n, f); std::fclose(f);
            }
            P->kind = SoundEngine::Sniff(P->data.data(), P->data.size());
            return (uint32_t)SUCCESS; });
        p->On("GetInfo", [](Args&) { return (uint32_t)EUNSUPPORTED; });
        p->On("Play", [R, P, wp, notify, active](Args&) {
            auto sp = wp.lock(); if (!sp) return 0u;
            if (P->handle) R->sound()->Stop(P->handle);
            P->handle = R->sound()->Play(P->data, P->kind, P->vol / 100.0f);
            if (!P->handle) { notify(sp, 1, PLAYER_FAILURE); return 0u; }
            (*active)[P->handle] = sp;
            notify(sp, 1, PLAYER_STATUS_SUCCESS);
            return 0u; });
        p->On("Stop", [R, P, wp, notify, active](Args&) {
            if (P->handle) { active->erase(P->handle); R->sound()->Stop(P->handle); P->handle = 0; if (auto sp = wp.lock()) notify(sp, 1, PLAYER_ABORTED); }
            return 0u; });
        p->On("Pause", [R, P, wp, notify](Args&) { if (P->handle) { R->sound()->Pause(P->handle, true); if (auto sp = wp.lock()) notify(sp, 0, PLAYER_PAUSE); } return 0u; });
        p->On("Resume", [R, P, wp, notify](Args&) { if (P->handle) { R->sound()->Pause(P->handle, false); if (auto sp = wp.lock()) notify(sp, 0, PLAYER_RESUME); } return 0u; });
        p->On("SetVolume", [R, P](Args& a) { P->vol = std::min<int>(100, a.u(1) & 0xFFFF); if (P->handle) R->sound()->SetVolume(P->handle, P->vol / 100.0f); return 0u; });
        p->On("GetVolume", [R, P, wp, notify](Args&) { return 0u; });
        p->On("GetTotalTime", [](Args&) { return 0u; });
        for (const char* m : {"Rewind", "FastForward", "SetTempo", "SetTune", "SetSoundDevice", "SetStream"})
            p->On(m, [](Args&) { return 0u; });
        return p;
    });

    rt.RegisterClass(0x0100100B /*AEECLSID_SOUND*/, [R] {
        auto o = std::make_shared<Object>(*R, "ISound");
        auto vol = std::make_shared<int>(100);
        o->On("RegisterNotify", [](Args&) { return 0u; });
        o->On("Set", [](Args&) { return 0u; });
        o->On("Get", [](Args&) { return 0u; });
        o->On("SetDevice", [](Args&) { return 0u; });
        o->On("PlayTone", [R, vol](Args& a) {
            // AEESoundToneData {tone(int, midi note or id), wDuration}
            uint32_t td = a.u(1);
            int tone = (int)R->ReadU32(td); int ms = R->ReadU16(td + 4);
            // BREW tone ids: map roughly to a frequency.
            double f = 440.0 * std::pow(2.0, (tone - 69) / 12.0);
            if (tone < 0 || f < 100 || f > 4000) f = 880;
            R->sound()->Tone((int)f, ms > 0 ? ms : 100, *vol / 100.0f); return 0u; });
        o->On("PlayFreqTone", [R, vol](Args& a) { R->sound()->Tone(a.u(1), a.u(2), *vol / 100.0f); return 0u; });
        o->On("StopTone", [R](Args&) { R->sound()->StopAll(); return 0u; });
        o->On("SetVolume", [vol](Args& a) { *vol = std::min<int>(100, a.u(1) & 0xFFFF); return 0u; });
        o->On("GetVolume", [vol](Args&) { return (uint32_t)*vol; });
        o->On("Vibrate", [](Args&) { return 0u; });
        o->On("StopVibrate", [](Args&) { return 0u; });
        o->On("PlayToneList", [](Args&) { return 0u; });
        return o;
    });
}

} // namespace durendal

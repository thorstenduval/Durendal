// Headless runner: deterministic virtual clock, scripted input, screenshots.
#include "Platform/App.hpp"
#include "Brew/Game.hpp"
#include "Brew/Services.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace durendal {

uint32_t KeyFromName(const std::string& n) {
    static const struct { const char* name; uint32_t avk; } k[] = {
        {"up", AVK_UP}, {"down", AVK_DOWN}, {"left", AVK_LEFT}, {"right", AVK_RIGHT}, {"select", AVK_SELECT},
        {"soft1", AVK_SOFT1}, {"soft2", AVK_SOFT2}, {"clr", AVK_CLR}, {"end", AVK_END}, {"send", AVK_SEND},
        {"star", AVK_STAR}, {"pound", AVK_POUND}, {"power", AVK_POWER},
    };
    for (auto& e : k) if (n == e.name) return e.avk;
    if (n.size() == 1 && n[0] >= '0' && n[0] <= '9') return AVK_0 + (n[0] - '0');
    return 0;
}

int RunHeadless(Options o) {
    GameFiles g = FindGame(o.gamePath);
    if (!g.ok) { std::fprintf(stderr, "error: cannot find .mif/.mod for '%s'\n", o.gamePath.c_str()); return 1; }
    Runtime rt(o.device);
    rt.verbose = o.verbose; rt.trace_calls = o.traceHle;
    if (!rt.Init()) { std::fprintf(stderr, "error: runtime init failed\n"); return 1; }
    rt.UseVirtualClock();
    if (o.traceCpu) rt.cpu().SetTrace(true);
    rt.sound()->virtual_time = true;
    if (o.mute) rt.sound()->muted = true;
    std::string data = o.dataDir.empty() ? DefaultDataDir(g.name) : o.dataDir;
    if (!rt.Load(g.mod, g.mif, data) || !rt.Start()) { std::fprintf(stderr, "error: applet failed to start: %s\n", rt.fatal_reason().c_str()); return 1; }

    struct Ev { uint64_t at; uint32_t avk; bool down; };
    std::vector<Ev> evs;
    std::stringstream ss(o.keys); std::string tok;
    while (std::getline(ss, tok, ',')) {
        auto c = tok.find(':'); if (c == std::string::npos) continue;
        uint64_t t = strtoull(tok.substr(0, c).c_str(), nullptr, 10);
        uint32_t k = KeyFromName(tok.substr(c + 1));
        if (!k) { std::fprintf(stderr, "unknown key '%s'\n", tok.c_str()); continue; }
        evs.push_back({t, k, true}); evs.push_back({t + 80, k, false});
    }
    std::stable_sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.at < b.at; });
    struct Shot { uint64_t at; std::string path; };
    std::vector<Shot> shots;
    for (auto& s : o.shotAt) { auto c = s.find(':'); if (c != std::string::npos) shots.push_back({strtoull(s.substr(0, c).c_str(), nullptr, 10), s.substr(c + 1)}); }

    uint64_t end = o.runMs ? o.runMs : 3000;
    size_t ei = 0;
    for (uint64_t t = 0; t <= end && rt.running() && !rt.exit_requested; t += 5) {
        rt.AdvanceClock(5);
        while (ei < evs.size() && evs[ei].at <= t) { if (evs[ei].down) rt.KeyDown(evs[ei].avk); else rt.KeyUp(evs[ei].avk); ei++; }
        rt.Pump();
        for (auto& s : shots) if (s.at <= t && !s.path.empty()) { rt.display()->SavePNG(s.path); std::printf("[shot] %s @%llums\n", s.path.c_str(), (unsigned long long)t); s.path.clear(); }
    }
    if (rt.running()) rt.Stop();   // deliver EVT_APP_STOP so the applet can save its state
    int rc = 0;
    if (!rt.fatal_reason().empty()) { std::printf("[result] FATAL: %s\n", rt.fatal_reason().c_str()); rc = 3; }
    else std::printf("[result] ran %llu ms, %llu frames, %llu guest calls%s\n", (unsigned long long)rt.NowMs(),
        (unsigned long long)rt.display()->frames(), (unsigned long long)rt.guest_calls, rt.exit_requested ? ", applet exited" : "");
    if (!o.screenshot.empty()) { if (rt.display()->SavePNG(o.screenshot)) std::printf("[shot] %s\n", o.screenshot.c_str()); }
    if (o.stats) {
        std::vector<std::pair<uint64_t, std::string>> v;
        for (auto& kv : rt.call_counts) v.push_back({kv.second, kv.first});
        std::sort(v.rbegin(), v.rend());
        for (size_t i = 0; i < v.size() && i < 40; i++) std::printf("  %8llu  %s\n", (unsigned long long)v[i].first, v[i].second.c_str());
    }
    if (!rt.unimplemented.empty()) { std::printf("[unimplemented]"); for (auto& u : rt.unimplemented) std::printf(" %s", u.c_str()); std::printf("\n"); }
    return rc;
}

} // namespace durendal

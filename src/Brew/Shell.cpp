// IShell, IModule glue, ISHELL_Prompt/MessageBox.
#include "Brew/Runtime.hpp"
#include "Brew/Bar.hpp"
#include "Brew/Services.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace fs = std::filesystem;

namespace durendal {

namespace {

void FillDeviceInfo(Runtime& rt, uint32_t p) {
    auto& d = rt.device();
    uint16_t sz = rt.ReadU16(p + 44);
    std::vector<uint8_t> z(64, 0);
    rt.WriteBytes(p, z.data(), std::min<size_t>(64, sz ? std::max<size_t>(sz, 44) : 44));
    rt.WriteU16(p + 0, d.width); rt.WriteU16(p + 2, d.height);
    rt.WriteU16(p + 8, 4);                  // scroll bar width
    rt.WriteU16(p + 10, 1);                 // AEE_ENC_UNICODE
    rt.WriteU16(p + 12, 100);               // menu text scroll
    rt.WriteU16(p + 14, d.depth);
    rt.WriteU32(p + 20, 500);               // menu image delay
    rt.WriteU32(p + 24, d.ram);
    rt.WriteU32(p + 28, (1u << 2) | (1u << 6));  // ext speaker + MIDI
    rt.WriteU16(p + 36, AVK_CLR);           // key to close app
    rt.WriteU16(p + 38, AVK_END);
    rt.WriteU32(p + 40, 1);                 // AEE_LNG_ENGLISH
    if (sz >= 52) { rt.WriteU32(p + 48, 0); }
    if (sz >= 60) { rt.WriteU16(p + 56, 128); }
    if (sz >= 64) { rt.WriteU32(p + 60, 0x0b11); }
}

// Modal prompt rendered on the emulated display (ISHELL_Prompt / MessageBox).
struct Prompt {
    std::u16string title, text;
    std::vector<std::pair<uint16_t, std::u16string>> buttons;
    size_t sel = 0, scroll = 0;
    uint16_t def = 0;
    uint32_t props = 0;
    int fntTitle = 0x8001, fntText = 0x8000;
};

std::vector<std::u16string> Wrap(Display& d, int font, const std::u16string& text, int width) {
    std::vector<std::u16string> lines;
    std::u16string line, word;
    auto flush = [&] { lines.push_back(line); line.clear(); };
    auto addWord = [&] {
        if (word.empty()) return;
        std::u16string t = line.empty() ? word : line + u" " + word;
        if (!line.empty() && d.MeasureText(font, t) > width) { flush(); line = word; } else line = t;
        word.clear();
    };
    for (char16_t c : text) {
        if (c == ' ') addWord();
        else if (c == '\n') { addWord(); flush(); }
        else word.push_back(c);
    }
    addWord();
    if (!line.empty()) flush();
    return lines;
}

void DrawPrompt(Runtime& rt, Prompt& p) {
    Display& d = *rt.display();
    const int W = d.width(), H = d.height();
    const uint32_t kBlue = RGBV(0, 0, 128), kWhite = RGBV(255, 255, 255), kBlack = 0;
    int as, ds; d.FontMetrics(p.fntTitle, &as, &ds);
    int titleH = as + ds + 3;
    d.FillRect(0, 0, W, H, kWhite);
    d.FillRect(0, 0, W, titleH, kBlue);
    int tw = d.MeasureText(p.fntTitle, p.title);
    d.DrawText(p.fntTitle, p.title, (p.props & 0x20000) ? (W - tw) / 2 : 3, 1, kWhite);
    int fa, fd; d.FontMetrics(p.fntText, &fa, &fd);
    int lineH = fa + fd + 1;
    int y = titleH + 3;
    for (auto& l : Wrap(d, p.fntText, p.text, W - 6)) {
        int w = d.MeasureText(p.fntText, l);
        d.DrawText(p.fntText, l, (p.props & 0x10000) ? (W - w) / 2 : 3, y, kBlack);
        y += lineH;
    }
    if (!p.buttons.empty()) {
        y += 2;
        int rowH = lineH + 2;
        size_t visible = std::max(1, (H - y) / rowH);
        if (p.sel < p.scroll) p.scroll = p.sel;
        if (p.sel >= p.scroll + visible) p.scroll = p.sel - visible + 1;
        for (size_t i = p.scroll; i < p.buttons.size() && i < p.scroll + visible; i++) {
            bool on = i == p.sel;
            if (on) d.FillRect(1, y, W - 2, rowH, kBlue);
            d.DrawText(p.fntText, p.buttons[i].second, 5, y + 1, on ? kWhite : kBlack);
            y += rowH;
        }
    }
    d.Present();
}

} // namespace

void InstallShell(Runtime& rt) {
    auto shell = std::make_shared<Object>(rt, "IShell");
    Runtime* R = &rt;
    Object* S = shell.get();
    (void)S;

    shell->On("CreateInstance", [R](Args& a) {
        uint32_t out;
        if (!R->Instantiate(a.u(1), &out)) { R->Log("[shell] CreateInstance: class 0x%08x not supported", a.u(1)); R->WriteU32(a.u(2), 0); return (uint32_t)ECLASSNOTSUPPORT; }
        R->WriteU32(a.u(2), out); return (uint32_t)SUCCESS; });
    shell->On("QueryClass", [R](Args& a) {
        if (a.u(1) != R->applet().clsid) return 0u;
        if (a.u(2)) { std::vector<uint8_t> z(24, 0); R->WriteBytes(a.u(2), z.data(), z.size()); R->WriteU32(a.u(2), a.u(1)); }
        return 1u; });
    shell->On("GetDeviceInfo", [R](Args& a) { FillDeviceInfo(*R, a.u(1)); return 0u; });
    shell->On("StartApplet", [R](Args& a) { return (uint32_t)(a.u(1) == R->applet().clsid ? SUCCESS : EFAILED); });
    shell->On("CloseApplet", [R](Args&) { R->exit_requested = true; return (uint32_t)SUCCESS; });
    shell->On("CanStartApplet", [R](Args& a) { return (uint32_t)(a.u(1) == R->applet().clsid); });
    shell->On("ActiveApplet", [R](Args&) { return R->applet().clsid; });
    shell->On("EnumAppletInit", [](Args&) { return 0u; });
    shell->On("EnumNextApplet", [](Args&) { return 0u; });
    shell->On("SetTimer", [R](Args& a) { return (uint32_t)R->SetTimer(a.s(1), a.u(2), a.u(3)); });
    shell->On("CancelTimer", [R](Args& a) { return (uint32_t)R->CancelTimer(a.u(1), a.u(2)); });
    shell->On("GetTimerExpiration", [R](Args& a) { return R->TimerRemaining(a.u(1), a.u(2)); });
    shell->On("GetActiveDialog", [](Args&) { return 0u; });
    shell->On("EndDialog", [](Args&) { return (uint32_t)EUNSUPPORTED; });
    shell->On("CreateDialog", [](Args&) { return (uint32_t)EUNSUPPORTED; });

    shell->On("LoadResString", [R](Args& a) {
        // (po, file, id, buf, bytes) -> bytes written incl. terminator
        BarFile* b = R->Bar(a.str(1));
        if (!b || !a.u(3) || a.s(4) < 2) return 0u;
        auto s = b->GetWString((uint32_t)(int16_t)a.u(2));
        if (!s) return 0u;
        size_t maxc = a.u(4) / 2 - 1; if (s->size() > maxc) s->resize(maxc);
        R->WriteBytes(a.u(3), s->c_str(), (s->size() + 1) * 2);
        return (uint32_t)((s->size() + 1) * 2); });
    shell->On("LoadResData", [R](Args& a) {
        BarFile* b = R->Bar(a.str(1));
        if (!b) return 0u;
        uint16_t type = (uint16_t)a.u(3);
        auto* d = b->Get(type, (uint32_t)(int16_t)a.u(2));
        if (!d) { R->Log("[shell] LoadResData: no resource type %u id %d in %s", type, (int)(int16_t)a.u(2), a.str(1).c_str()); return 0u; }
        // Images/blobs are returned whole: applets locate the payload with RESBLOB_DATA().
        const uint8_t* data = d->data(); size_t n = d->size();
        uint32_t p = R->Malloc((uint32_t)n + 2);
        if (p) { R->WriteBytes(p, data, n); R->WriteU16(p + (uint32_t)n, 0); }
        return p; });
    shell->On("FreeResData", [R](Args& a) { if (a.u(1)) R->Free(a.u(1)); return 0u; });
    shell->On("LoadResObject", [R](Args& a) {
        BarFile* b = R->Bar(a.str(1));
        if (!b) return 0u;
        uint16_t t = RESTYPE_IMAGE;
        auto* d = b->Get(RESTYPE_IMAGE, (uint32_t)(int16_t)a.u(2));
        if (!d) d = b->GetAny((uint32_t)(int16_t)a.u(2), &t);
        if (!d) { R->Log("[shell] LoadResObject: no resource %d in %s", (int)(int16_t)a.u(2), a.str(1).c_str()); return 0u; }
        if (t != RESTYPE_IMAGE) return 0u;
        const uint8_t* data; size_t n; std::string mime;
        if (!BarFile::Unblob(*d, &data, &n, &mime)) return 0u;
        extern uint32_t CreateImageObject(Runtime&, const uint8_t*, size_t, const std::string&);
        return CreateImageObject(*R, data, n, mime); });
    shell->On("IsValidResource", [R](Args& a) { BarFile* b = R->Bar(a.str(1)); return (uint32_t)(b && b->GetAny((uint32_t)(int16_t)a.u(2))); });

    shell->On("SendEvent", [R](Args& a) {
        if (a.u(2) != R->applet().clsid) return 0u;
        uint32_t evt = a.u(3), w = a.u(4), dw = a.u(5);
        R->Post([R, evt, w, dw] { R->SendEvent(evt, w, dw); });
        return 1u; });
    shell->On("Beep", [R](Args& a) { if (a.u(1)) R->sound()->Tone(a.u(1) == 4 ? 440 : 880, 120, a.u(2) ? 0.6f : 0.3f); return 1u; });
    shell->On("GetPrefs", [R](Args& a) {
        char name[64]; snprintf(name, sizeof name, "prefs/%08x_%u.bin", a.u(1), a.u(2) & 0xFFFF);
        std::string path = R->fs()->root() + "/" + name;
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return (uint32_t)EFAILED;
        std::vector<uint8_t> buf(a.u(4) & 0xFFFF);
        size_t n = std::fread(buf.data(), 1, buf.size(), f); std::fclose(f);
        R->WriteBytes(a.u(3), buf.data(), n);
        return (uint32_t)SUCCESS; });
    shell->On("SetPrefs", [R](Args& a) {
        char name[64]; snprintf(name, sizeof name, "prefs/%08x_%u.bin", a.u(1), a.u(2) & 0xFFFF);
        std::string path = R->fs()->root() + "/" + name;
        std::error_code ec; fs::create_directories(fs::path(path).parent_path(), ec);
        std::FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) return (uint32_t)EFAILED;
        auto buf = R->ReadBytes(a.u(3), a.u(4) & 0xFFFF);
        std::fwrite(buf.data(), 1, buf.size(), f); std::fclose(f);
        return (uint32_t)SUCCESS; });
    shell->On("GetItemStyle", [](Args&) { return 0u; });

    auto showPrompt = [R](Prompt p) {
        auto st = std::make_shared<Prompt>(std::move(p));
        DrawPrompt(*R, *st);
        R->key_filter = [R, st](uint32_t avk, bool down) {
            if (!down) return true;
            if (avk == AVK_UP && st->sel > 0) st->sel--;
            else if (avk == AVK_DOWN && st->sel + 1 < st->buttons.size()) st->sel++;
            else if (avk == AVK_SELECT || avk == AVK_CLR || avk == AVK_SOFT1) {
                uint16_t cmd = avk == AVK_CLR ? st->def : st->buttons[st->sel].first;
                R->key_filter = nullptr;
                R->Post([R, cmd] { R->SendEvent(EVT_COMMAND, cmd, 0); });
                return true;
            }
            DrawPrompt(*R, *st);
            return true; };
    };
    shell->On("Prompt", [R, showPrompt](Args& a) {
        uint32_t pi = a.u(1);
        if (!pi) return 0u;
        Prompt p;
        BarFile* b = R->ReadU32(pi) ? R->Bar(R->ReadCStr(R->ReadU32(pi))) : nullptr;
        auto text = [&](uint32_t ptr, uint16_t id) -> std::u16string {
            if (ptr) return R->ReadWStr(ptr);
            if (b && id) if (auto s = b->GetWString(id)) return *s;
            return {};
        };
        p.title = text(R->ReadU32(pi + 4), R->ReadU16(pi + 12));
        p.text = text(R->ReadU32(pi + 8), R->ReadU16(pi + 14));
        p.def = R->ReadU16(pi + 16);
        p.props = R->ReadU32(pi + 24);
        if (uint32_t f = R->ReadU32(pi + 28)) p.fntTitle = (int)f;
        if (uint32_t f = R->ReadU32(pi + 32)) p.fntText = (int)f;
        for (uint32_t ids = R->ReadU32(pi + 20); ids; ids += 2) {
            uint16_t id = R->ReadU16(ids); if (!id) break;
            std::u16string label = b ? b->GetWString(id).value_or(u"OK") : u"OK";
            p.buttons.push_back({id, label});
        }
        if (p.buttons.empty()) p.buttons.push_back({0, u"OK"});
        if (!p.def) p.def = p.buttons[0].first;
        showPrompt(std::move(p));
        return 1u; });
    shell->On("MessageBoxText", [R, showPrompt](Args& a) {
        Prompt p; p.title = R->ReadWStr(a.u(1)); p.text = R->ReadWStr(a.u(2)); p.buttons.push_back({0, u"OK"});
        showPrompt(std::move(p)); return 1u; });
    shell->On("MessageBox", [R, showPrompt](Args& a) {
        BarFile* b = R->Bar(a.str(1)); Prompt p;
        if (b) { p.title = b->GetWString(a.u(2)).value_or(u""); p.text = b->GetWString(a.u(3)).value_or(u""); }
        p.buttons.push_back({0, u"OK"});
        showPrompt(std::move(p)); return 1u; });
    for (const char* m : {"SetAlarm", "CancelAlarm", "RegisterHandler", "RegisterNotify", "Notify", "Resume", "GetHandler", "CheckPrivLevel", "GetPosition"})
        shell->On(m, [](Args&) { return (uint32_t)SUCCESS; });
    shell->On("AlarmsActive", [](Args&) { return 0u; });
    shell->On("ForceExit", [R](Args&) { R->exit_requested = true; return (uint32_t)SUCCESS; });
    shell->On("LoadResDataEx", [](Args&) { return (uint32_t)EUNSUPPORTED; });

    shell->refs = 1000;
    uint32_t g = rt.NewObject(shell);
    rt.shell_ = g;
}

} // namespace durendal

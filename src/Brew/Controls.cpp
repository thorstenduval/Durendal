// UI controls drawn straight onto the emulated display: IMenuCtl, ISoftKeyCtl, IStatic, ITextCtl.
// They follow BREW's IControl contract: the applet owns the rect, forwards key events to
// HandleEvent, and gets EVT_COMMAND(itemId, controlPtr) back when an item is chosen.
#include "Brew/Runtime.hpp"
#include "Brew/Bar.hpp"
#include "Brew/Services.hpp"
#include <algorithm>

namespace durendal {

namespace {

constexpr uint32_t kBlue = RGBV(0, 0, 128), kWhite = RGBV(255, 255, 255), kBlack = 0, kGrey = RGBV(128, 128, 128);
constexpr int kFontNormal = 0x8000, kFontBold = 0x8001;
constexpr uint32_t MP_WRAPSCROLL = 0x00010000, MP_NO_ARROWS = 0x00020000, MP_UNDERLINE_TITLE = 0x04000000;
constexpr uint32_t ST_CENTERTEXT = 0x10000, ST_CENTERTITLE = 0x20000, ST_NOSCROLL = 0x40000, ST_MIDDLETEXT = 0x200000, ST_ASCII = 0x01000000;
constexpr uint32_t TP_FRAME = 0x10000, TP_MULTILINE = 0x20000;

struct Rect { int x = 0, y = 0, w = 0, h = 0; };

Rect ReadRect(Runtime& R, uint32_t p) {
    return {(int16_t)R.ReadU16(p), (int16_t)R.ReadU16(p + 2), (int16_t)R.ReadU16(p + 4), (int16_t)R.ReadU16(p + 6)};
}
void WriteRect(Runtime& R, uint32_t p, const Rect& r) {
    R.WriteU16(p, (uint16_t)r.x); R.WriteU16(p + 2, (uint16_t)r.y); R.WriteU16(p + 4, (uint16_t)r.w); R.WriteU16(p + 6, (uint16_t)r.h);
}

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

// Text that comes either from the applet directly or from a resource file (BAR/string id).
std::u16string ResText(Runtime& R, uint32_t resFile, uint16_t id, uint32_t pText) {
    if (pText) return R.ReadWStr(pText);
    if (resFile && id) if (BarFile* b = R.Bar(R.ReadCStr(resFile))) if (auto s = b->GetWString(id)) return *s;
    return {};
}

// State shared by every control.
struct Ctl {
    Rect rc;
    bool active = false;
    uint32_t props = 0;
};

void Present(Runtime& R, uint32_t props, uint32_t noUpdateBit) {
    if (!(props & noUpdateBit)) R.display()->Present();
}

// ------------------------------------------------------------------ menus
struct Item { uint16_t id = 0; std::u16string text; uint32_t data = 0, image = 0; uint16_t font = 0; bool enabled = true; };

struct Menu : Ctl {
    bool soft = false;
    std::u16string title;
    std::vector<Item> items;
    size_t sel = 0, top = 0;
    bool cmdEnabled = true;
    uint32_t self = 0;
};

void DrawMenu(Runtime& R, Menu& m) {
    Display& d = *R.display();
    Rect rc = m.rc;
    if (rc.w <= 0 || rc.h <= 0) return;
    if (m.soft) {
        // Row of buttons along the rect; the selected one is inverted, the row scrolls horizontally.
        d.FillRect(rc.x, rc.y, rc.w, rc.h, kWhite);
        d.FillRect(rc.x, rc.y, rc.w, 1, kBlack);
        int ax, dx; d.FontMetrics(kFontNormal, &ax, &dx);
        int x = rc.x + 2;
        // keep the selection visible by dropping items from the left
        auto width = [&](size_t i) { return d.MeasureText(kFontNormal, m.items[i].text) + 8; };
        if (m.sel < m.top) m.top = m.sel;
        for (;;) {
            int need = 0; for (size_t i = m.top; i <= m.sel && i < m.items.size(); i++) need += width(i);
            if (need <= rc.w - 4 || m.top >= m.sel) break;
            m.top++;
        }
        for (size_t i = m.top; i < m.items.size(); i++) {
            int w = width(i);
            if (x + w > rc.x + rc.w) break;
            bool on = i == m.sel && m.active;
            if (on) d.FillRect(x, rc.y + 2, w, rc.h - 3, kBlue);
            d.DrawText(kFontNormal, m.items[i].text, x + 4, rc.y + 2 + (rc.h - 3 - ax - dx) / 2, on ? kWhite : kBlack);
            x += w;
        }
        return;
    }
    d.FillRect(rc.x, rc.y, rc.w, rc.h, kWhite);
    int y = rc.y;
    if (!m.title.empty()) {
        int a, de; d.FontMetrics(kFontBold, &a, &de);
        int th = a + de + 3;
        d.FillRect(rc.x, y, rc.w, th, kBlue);
        d.DrawText(kFontBold, m.title, rc.x + 3, y + 1, kWhite);
        y += th;
        if (m.props & MP_UNDERLINE_TITLE) { d.FillRect(rc.x, y, rc.w, 1, kBlack); y++; }
    }
    int a, de; d.FontMetrics(kFontNormal, &a, &de);
    int rowH = a + de + 3;
    size_t visible = std::max(1, (rc.y + rc.h - y) / rowH);
    if (m.sel < m.top) m.top = m.sel;
    if (m.sel >= m.top + visible) m.top = m.sel - visible + 1;
    for (size_t i = m.top; i < m.items.size() && i < m.top + visible; i++) {
        bool on = i == m.sel;
        if (on) d.FillRect(rc.x, y, rc.w, rowH, kBlue);
        uint32_t fg = !m.items[i].enabled ? kGrey : on ? kWhite : kBlack;
        d.DrawText(kFontNormal, m.items[i].text, rc.x + 4, y + 1, fg);
        y += rowH;
    }
    if (!(m.props & MP_NO_ARROWS)) {   // scroll hints
        int ax = rc.x + rc.w - 7;
        if (m.top > 0) for (int k = 0; k < 3; k++) d.FillRect(ax + 2 - k, rc.y + (m.title.empty() ? 1 : rowH) + k, 1 + 2 * k, 1, kBlack);
        if (m.top + visible < m.items.size()) for (int k = 0; k < 3; k++) d.FillRect(ax + k, rc.y + rc.h - 4 + k, 5 - 2 * k, 1, kBlack);
    }
}

std::shared_ptr<Object> MakeMenu(Runtime& R, bool soft) {
    auto m = std::make_shared<Menu>();
    m->soft = soft;
    Display& D = *R.display();
    m->rc = soft ? Rect{0, D.height() - 16, D.width(), 16} : Rect{0, 0, D.width(), D.height()};
    auto o = std::make_shared<Object>(R, "IMenuCtl");
    Runtime* RT = &R;
    auto find = [m](uint16_t id) -> Item* { for (auto& i : m->items) if (i.id == id) return &i; return nullptr; };
    auto redraw = [RT, m] { DrawMenu(*RT, *m); RT->display()->Present(); };

    o->On("SetTitle", [RT, m, o = o.get()](Args& a) { m->title = ResText(*RT, a.u(1), a.u(2), a.u(3)); return 1u; });
    o->On("AddItem", [RT, m, redraw](Args& a) {   // (po, resFile, resId, itemId, pText, data)
        Item it; it.id = (uint16_t)a.u(3); it.data = a.u(5); it.text = ResText(*RT, a.u(1), (uint16_t)a.u(2), a.u(4));
        m->items.push_back(std::move(it)); return 1u; });
    o->On("AddItemEx", [RT, m](Args& a) {         // CtlAddItem {pText,pImage,pszResImage,pszResText,wText,wFont,wImage,wItemID,dwData}
        uint32_t p = a.u(1); if (!p) return 0u;
        Item it; it.id = RT->ReadU16(p + 22); it.data = RT->ReadU32(p + 24); it.image = RT->ReadU32(p + 4); it.font = RT->ReadU16(p + 18);
        it.text = ResText(*RT, RT->ReadU32(p + 12), RT->ReadU16(p + 16), RT->ReadU32(p));
        m->items.push_back(std::move(it)); return 1u; });
    o->On("GetItemData", [RT, find](Args& a) { Item* i = find((uint16_t)a.u(1)); if (!i) return 0u; if (a.u(2)) RT->WriteU32(a.u(2), i->data); return 1u; });
    o->On("DeleteItem", [m](Args& a) {
        for (size_t i = 0; i < m->items.size(); i++) if (m->items[i].id == (uint16_t)a.u(1)) { m->items.erase(m->items.begin() + i); if (m->sel >= m->items.size() && m->sel) m->sel--; return 1u; }
        return 0u; });
    o->On("DeleteAll", [m](Args&) { m->items.clear(); m->sel = m->top = 0; return 1u; });
    o->On("SetSel", [m](Args& a) { for (size_t i = 0; i < m->items.size(); i++) if (m->items[i].id == (uint16_t)a.u(1)) m->sel = i; return 0u; });
    o->On("GetSel", [m](Args&) { return m->items.empty() ? 0u : (uint32_t)m->items[std::min(m->sel, m->items.size() - 1)].id; });
    o->On("EnableCommand", [m](Args& a) { m->cmdEnabled = a.u(1) & 1; return 0u; });
    o->On("SetItemText", [RT, find](Args& a) { if (Item* i = find((uint16_t)a.u(1))) i->text = ResText(*RT, a.u(2), (uint16_t)a.u(3), a.u(4)); return 0u; });
    o->On("GetItemCount", [m](Args&) { return (uint32_t)m->items.size(); });
    o->On("GetItemID", [m](Args& a) { return a.u(1) < m->items.size() ? (uint32_t)m->items[a.u(1)].id : 0u; });
    o->On("GetItem", [RT, find](Args& a) { Item* i = find((uint16_t)a.u(1)); if (!i || !a.u(2)) return 0u; RT->WriteU16(a.u(2) + 22, i->id); RT->WriteU32(a.u(2) + 24, i->data); return 1u; });
    o->On("SetItem", [RT, find](Args& a) { Item* i = find((uint16_t)a.u(1)); if (!i || !a.u(3)) return 0u; i->data = RT->ReadU32(a.u(3) + 24); return 1u; });
    o->On("MoveItem", [m](Args& a) {
        for (size_t i = 0; i < m->items.size(); i++) if (m->items[i].id == (uint16_t)a.u(1)) {
            long j = (long)i + (int32_t)a.u(2); if (j < 0 || j >= (long)m->items.size()) return 0u;
            std::swap(m->items[i], m->items[j]); return (uint32_t)j; }
        return 0u; });
    for (const char* n : {"SetItemTime", "SetStyle", "SetColors", "Sort"}) o->On(n, [](Args&) { return 0u; });
    o->On("GetItemTime", [](Args&) { return 0u; });

    o->On("Redraw", [m, redraw](Args&) { redraw(); return 1u; });
    o->On("SetActive", [m, redraw](Args& a) { m->active = a.u(1) & 1; if (m->soft) redraw(); return 0u; });
    o->On("IsActive", [m](Args&) { return (uint32_t)m->active; });
    o->On("SetRect", [RT, m](Args& a) { if (a.u(1)) m->rc = ReadRect(*RT, a.u(1)); return 0u; });
    o->On("GetRect", [RT, m](Args& a) { if (a.u(1)) WriteRect(*RT, a.u(1), m->rc); return 0u; });
    o->On("SetProperties", [m](Args& a) { m->props = a.u(1); return 0u; });
    o->On("GetProperties", [m](Args&) { return m->props; });
    o->On("Reset", [m](Args&) { m->items.clear(); m->title.clear(); m->sel = m->top = 0; return 0u; });
    o->On("HandleEvent", [RT, m, o = o.get(), redraw](Args& a) {
        uint32_t evt = a.u(1), key = a.u(2) & 0xFFFF;
        if (evt != EVT_KEY || m->items.empty()) return 0u;
        long n = (long)m->items.size(), cur = (long)m->sel;
        uint32_t prev = AVK_UP, next = AVK_DOWN;
        if (m->soft) { prev = AVK_LEFT; next = AVK_RIGHT; }
        bool wrap = m->soft || (m->props & MP_WRAPSCROLL);
        if (key == prev || key == next) {
            long d = key == next ? 1 : -1, t = cur + d;
            if (t < 0 || t >= n) { if (!wrap) return 1u; t = (t + n) % n; }
            m->sel = (size_t)t; redraw(); return 1u;
        }
        if (key == AVK_SELECT) {
            if (m->cmdEnabled) {
                uint16_t id = m->items[m->sel].id; uint32_t self = o->guest;
                RT->Post([RT, id, self] { RT->SendEvent(EVT_COMMAND, id, self); });
            }
            return 1u;
        }
        // digit keys jump to the Nth item, like numbered menus on handsets
        if (!m->soft && key >= AVK_1 && key <= AVK_9) {
            size_t idx = key - AVK_1;
            if (idx < m->items.size()) { m->sel = idx; redraw(); return 1u; }
        }
        return 0u; });
    // the Menu struct must outlive the lambdas: they own it via shared_ptr captures.
    return o;
}

// ------------------------------------------------------------------ static text
struct Static : Ctl {
    std::u16string title, text;
    int fntTitle = kFontBold, fntText = kFontNormal;
    int line = 0;
};

void DrawStatic(Runtime& R, Static& s, std::vector<std::u16string>* outLines = nullptr, int* outRowsVisible = nullptr) {
    Display& d = *R.display();
    Rect rc = s.rc;
    d.FillRect(rc.x, rc.y, rc.w, rc.h, kWhite);
    int y = rc.y;
    if (!s.title.empty()) {
        int a, de; d.FontMetrics(s.fntTitle, &a, &de);
        int th = a + de + 3;
        d.FillRect(rc.x, y, rc.w, th, kBlue);
        int tw = d.MeasureText(s.fntTitle, s.title);
        d.DrawText(s.fntTitle, s.title, (s.props & ST_CENTERTITLE) ? rc.x + (rc.w - tw) / 2 : rc.x + 3, y + 1, kWhite);
        y += th + 2;
    }
    int a, de; d.FontMetrics(s.fntText, &a, &de);
    int lineH = a + de + 1;
    auto lines = Wrap(d, s.fntText, s.text, rc.w - 6);
    int rows = std::max(1, (rc.y + rc.h - y) / lineH);
    if (s.props & ST_MIDDLETEXT) y += std::max(0, (rc.y + rc.h - y - (int)std::min<size_t>(lines.size(), rows) * lineH) / 2);
    s.line = std::clamp(s.line, 0, std::max(0, (int)lines.size() - rows));
    for (int i = s.line; i < (int)lines.size() && i < s.line + rows; i++) {
        int w = d.MeasureText(s.fntText, lines[i]);
        d.DrawText(s.fntText, lines[i], (s.props & ST_CENTERTEXT) ? rc.x + (rc.w - w) / 2 : rc.x + 3, y, kBlack);
        y += lineH;
    }
    if (!(s.props & ST_NOSCROLL) && (int)lines.size() > rows) {   // scroll bar
        int bh = rc.h - (s.title.empty() ? 0 : 12), top = rc.y + (rc.h - bh);
        d.FillRect(rc.x + rc.w - 2, top, 1, bh, kGrey);
        int th = std::max(3, bh * rows / (int)lines.size()), ty = top + (bh - th) * s.line / std::max(1, (int)lines.size() - rows);
        d.FillRect(rc.x + rc.w - 3, ty, 3, th, kBlack);
    }
    if (outLines) *outLines = std::move(lines);
    if (outRowsVisible) *outRowsVisible = rows;
}

std::shared_ptr<Object> MakeStatic(Runtime& R) {
    auto s = std::make_shared<Static>();
    s->rc = {0, 0, R.display()->width(), R.display()->height()};
    auto o = std::make_shared<Object>(R, "IStatic");
    Runtime* RT = &R;
    o->On("SetText", [RT, s](Args& a) {   // (po, pTitle, pText, fntTitle, fntText)
        s->title = a.u(1) ? RT->ReadWStr(a.u(1)) : u""; s->text = a.u(2) ? RT->ReadWStr(a.u(2)) : u"";
        if (a.u(3)) s->fntTitle = (int)a.u(3); if (a.u(4)) s->fntText = (int)a.u(4);
        s->line = 0; return 1u; });
    o->On("SetFont", [s](Args& a) { if (a.u(1)) s->fntText = (int)a.u(1); if (a.u(2)) s->fntTitle = (int)a.u(2); return 0u; });
    o->On("SetTextEx", [RT, s](Args& a) {  // (po, pbText, pStream, bAppend): only in-memory text is supported
        if (!a.u(1)) return 0u;
        std::u16string t;
        if (s->props & ST_ASCII) { for (char c : RT->ReadCStr(a.u(1))) t.push_back((unsigned char)c); } else t = RT->ReadWStr(a.u(1));
        if (a.u(3) & 1) s->text += t; else { s->text = t; s->line = 0; }
        return 1u; });
    o->On("GoToLine", [s](Args& a) { s->line = std::max(0, a.s(1)); return (uint32_t)s->line; });
    o->On("SizeToFit", [RT, s](Args& a) {
        Display& d = *RT->display();
        int ta = 0, td = 0, th = 0; if (!s->title.empty()) { d.FontMetrics(s->fntTitle, &ta, &td); th = ta + td + 5; }
        int fa, fd; d.FontMetrics(s->fntText, &fa, &fd);
        int rows = (int)Wrap(d, s->fntText, s->text, s->rc.w - 6).size();
        s->rc.h = std::min(d.height() - s->rc.y, th + rows * (fa + fd + 1) + 2);
        if (a.u(1)) WriteRect(*RT, a.u(1), s->rc);
        return 0u; });
    o->On("Redraw", [RT, s](Args&) { DrawStatic(*RT, *s); RT->display()->Present(); return 1u; });
    o->On("SetActive", [s](Args& a) { s->active = a.u(1) & 1; return 0u; });
    o->On("IsActive", [s](Args&) { return (uint32_t)s->active; });
    o->On("SetRect", [RT, s](Args& a) { if (a.u(1)) s->rc = ReadRect(*RT, a.u(1)); return 0u; });
    o->On("GetRect", [RT, s](Args& a) { if (a.u(1)) WriteRect(*RT, a.u(1), s->rc); return 0u; });
    o->On("SetProperties", [s](Args& a) { s->props = a.u(1); return 0u; });
    o->On("GetProperties", [s](Args&) { return s->props; });
    o->On("Reset", [s](Args&) { s->title.clear(); s->text.clear(); s->line = 0; return 0u; });
    o->On("HandleEvent", [RT, s](Args& a) {
        if (a.u(1) != EVT_KEY || (s->props & ST_NOSCROLL)) return 0u;
        uint32_t k = a.u(2) & 0xFFFF;
        if (k != AVK_UP && k != AVK_DOWN) return 0u;
        std::vector<std::u16string> lines; int rows = 1;
        DrawStatic(*RT, *s, &lines, &rows);   // measure (repaints the same content)
        int maxLine = std::max(0, (int)lines.size() - rows), old = s->line;
        s->line = std::clamp(s->line + (k == AVK_DOWN ? 1 : -1), 0, maxLine);
        if (s->line == old) { RT->display()->Present(); return 0u; }
        DrawStatic(*RT, *s); RT->display()->Present(); return 1u; });
    return o;
}

// ------------------------------------------------------------------ text entry
enum Mode { kModeLetters = 3, kModeNumbers = 5, kModeSymbols = 2 };

const char* kMultitap[10] = {" 0", ".,'?!-@1", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9"};

struct TextCtl : Ctl {
    std::u16string title, text;
    size_t cursor = 0, maxSize = 0;
    int mode = kModeLetters;
    bool caps = false;               // '#' makes the next letter a capital
    bool tapUpper = false;
    int tapKey = -1, tapIdx = 0; uint64_t tapAt = 0;
    uint32_t buf = 0, bufCap = 0;    // guest copy returned by GetTextPtr
    uint32_t softMenu = 0;
    uint32_t self = 0;
};

void DrawText(Runtime& R, TextCtl& t) {
    Display& d = *R.display();
    Rect rc = t.rc;
    d.FillRect(rc.x, rc.y, rc.w, rc.h, kWhite);
    int y = rc.y;
    if (!t.title.empty()) {
        int a, de; d.FontMetrics(kFontBold, &a, &de);
        d.FillRect(rc.x, y, rc.w, a + de + 3, kBlue);
        d.DrawText(kFontBold, t.title, rc.x + 3, y + 1, kWhite);
        y += a + de + 4;
    }
    if (t.props & TP_FRAME) d.FrameRect(rc.x, y, rc.w, rc.y + rc.h - y, kBlack);
    int a, de; d.FontMetrics(kFontNormal, &a, &de);
    int lineH = a + de + 1, inner = rc.w - 8;
    // lay out character by character so the cursor position is exact
    std::vector<std::pair<size_t, std::u16string>> lines;   // start offset, content
    if (t.props & TP_MULTILINE) {
        std::u16string cur; size_t start = 0;
        for (size_t i = 0; i < t.text.size(); i++) {
            char16_t c = t.text[i];
            if (c == '\n') { lines.push_back({start, cur}); cur.clear(); start = i + 1; continue; }
            if (d.MeasureText(kFontNormal, cur + c) > inner && !cur.empty()) { lines.push_back({start, cur}); cur.clear(); start = i; }
            cur.push_back(c);
        }
        lines.push_back({start, cur});
    } else {
        // single line: scroll horizontally so the cursor stays visible
        size_t s = 0;
        while (s < t.cursor && d.MeasureText(kFontNormal, t.text.substr(s, t.cursor - s)) > inner - 4) s++;
        lines.push_back({s, t.text.substr(s)});
    }
    int rows = std::max(1, (rc.y + rc.h - y - 2) / lineH);
    size_t firstLine = 0;
    for (size_t i = 0; i < lines.size(); i++) if (lines[i].first <= t.cursor) firstLine = i;
    size_t topLine = firstLine >= (size_t)rows ? firstLine - rows + 1 : 0;
    for (size_t i = topLine; i < lines.size() && i < topLine + rows; i++) {
        int ly = y + 2 + (int)(i - topLine) * lineH;
        d.DrawText(kFontNormal, lines[i].second, rc.x + 4, ly, kBlack);
        if (i == firstLine && t.active) {   // caret
            int cx = rc.x + 4 + d.MeasureText(kFontNormal, lines[i].second.substr(0, t.cursor - lines[i].first));
            d.FillRect(cx, ly, 1, a + de, kBlack);
        }
    }
    // input-mode indicator
    const char16_t* tag = t.mode == kModeNumbers ? u"123" : t.mode == kModeSymbols ? u"#@" : t.caps ? u"Abc" : u"abc";
    int tw = d.MeasureText(kFontNormal, tag);
    d.DrawText(kFontNormal, tag, rc.x + rc.w - tw - 3, rc.y + rc.h - lineH - 1, kGrey);
}

std::shared_ptr<Object> MakeText(Runtime& R) {
    auto t = std::make_shared<TextCtl>();
    t->rc = {0, 0, R.display()->width(), R.display()->height()};
    auto o = std::make_shared<Object>(R, "ITextCtl");
    Runtime* RT = &R;
    auto redraw = [RT, t] { DrawText(*RT, *t); RT->display()->Present(); };
    auto insert = [t](char16_t c) {
        if (t->maxSize && t->text.size() >= t->maxSize) return false;
        t->text.insert(t->text.begin() + t->cursor, c); t->cursor++; return true; };

    o->On("SetTitle", [RT, t](Args& a) { t->title = ResText(*RT, a.u(1), (uint16_t)a.u(2), a.u(3)); return 1u; });
    o->On("SetText", [RT, t, redraw](Args& a) {
        std::u16string s; if (a.u(1)) { s = RT->ReadWStr(a.u(1)); if ((int)a.u(2) >= 0 && a.u(2) < s.size() && a.u(2)) s.resize(a.u(2)); }
        if (t->maxSize && s.size() > t->maxSize) s.resize(t->maxSize);
        t->text = s; t->cursor = s.size(); t->tapKey = -1; return 1u; });
    o->On("GetText", [RT, t](Args& a) {   // (po, pBuffer, nMaxChars)
        if (!a.u(1) || a.s(2) <= 0) return 0u;
        size_t n = std::min<size_t>(t->text.size(), a.u(2) - 1);
        for (size_t i = 0; i < n; i++) RT->WriteU16(a.u(1) + 2 * i, t->text[i]);
        RT->WriteU16(a.u(1) + 2 * n, 0); return 1u; });
    o->On("GetTextPtr", [RT, t](Args&) {
        uint32_t need = (uint32_t)(t->text.size() + 1) * 2;
        if (need > t->bufCap) { if (t->buf) RT->Free(t->buf); t->bufCap = std::max<uint32_t>(need, 128); t->buf = RT->Malloc(t->bufCap); }
        for (size_t i = 0; i < t->text.size(); i++) RT->WriteU16(t->buf + 2 * i, t->text[i]);
        RT->WriteU16(t->buf + 2 * t->text.size(), 0); return t->buf; });
    o->On("EnableCommand", [](Args&) { return 0u; });
    o->On("SetMaxSize", [t](Args& a) { t->maxSize = a.u(1) & 0xFFFF; if (t->maxSize && t->text.size() > t->maxSize) { t->text.resize(t->maxSize); t->cursor = std::min(t->cursor, t->maxSize); } return 0u; });
    o->On("SetSoftKeyMenu", [t](Args& a) { t->softMenu = a.u(1); return 0u; });
    o->On("SetInputMode", [t](Args& a) { int old = t->mode; if (a.u(1) >= 2 && a.u(1) <= 5) t->mode = (int)a.u(1); return (uint32_t)old; });
    o->On("Redraw", [redraw](Args&) { redraw(); return 1u; });
    o->On("SetActive", [t, redraw](Args& a) { t->active = a.u(1) & 1; redraw(); return 0u; });
    o->On("IsActive", [t](Args&) { return (uint32_t)t->active; });
    o->On("SetRect", [RT, t](Args& a) { if (a.u(1)) t->rc = ReadRect(*RT, a.u(1)); return 0u; });
    o->On("GetRect", [RT, t](Args& a) { if (a.u(1)) WriteRect(*RT, a.u(1), t->rc); return 0u; });
    o->On("SetProperties", [t](Args& a) { t->props = a.u(1); return 0u; });
    o->On("GetProperties", [t](Args&) { return t->props; });
    o->On("Reset", [t](Args&) { t->text.clear(); t->cursor = 0; t->tapKey = -1; return 0u; });
    o->On("HandleEvent", [RT, t, insert, redraw](Args& a) {
        if (a.u(1) != EVT_KEY || !t->active) return 0u;
        uint32_t k = a.u(2) & 0xFFFF;
        bool changed = false;
        uint64_t now = RT->NowMs();
        if (k >= AVK_0 && k <= AVK_9) {
            int n = (int)(k - AVK_0);
            if (t->mode == kModeNumbers || t->mode == kModeSymbols) { if (insert((char16_t)('0' + n))) changed = true; }
            else {
                const char* set = kMultitap[n];
                size_t len = strlen(set);
                if (t->tapKey == n && now - t->tapAt < 1200 && t->cursor > 0) {      // cycle the character just typed
                    t->tapIdx = (t->tapIdx + 1) % (int)len;
                    char c = set[t->tapIdx]; if (t->tapUpper && isalpha((unsigned char)c)) c = (char)toupper(c);
                    t->text[t->cursor - 1] = (char16_t)c; changed = true;
                } else {
                    bool sentenceStart = t->cursor == 0 || (t->cursor >= 2 && t->text[t->cursor - 1] == ' ' && strchr(".!?", (int)t->text[t->cursor - 2]));
                    bool up = t->caps || sentenceStart;
                    char c = set[0]; if (up && isalpha((unsigned char)c)) c = (char)toupper(c);
                    if (insert((char16_t)c)) { t->tapKey = n; t->tapIdx = 0; t->tapUpper = up; changed = true; if (isalpha((unsigned char)c)) t->caps = false; }
                }
                t->tapAt = now;
            }
            if (changed) { redraw(); return 1u; }
            return 1u;
        }
        t->tapKey = -1;
        if (k == AVK_CLR) { if (t->cursor > 0) { t->text.erase(t->cursor - 1, 1); t->cursor--; redraw(); return 1u; } return 0u; }
        if (k == AVK_LEFT) { if (t->cursor > 0) t->cursor--; redraw(); return 1u; }
        if (k == AVK_RIGHT) { if (t->cursor < t->text.size()) t->cursor++; redraw(); return 1u; }
        if (k == AVK_UP || k == AVK_DOWN) {
            if (t->props & TP_MULTILINE) { redraw(); return 1u; }
            return 0u;
        }
        if (k == AVK_STAR) { t->mode = t->mode == kModeLetters ? kModeNumbers : kModeLetters; redraw(); return 1u; }   // switch input mode
        if (k == AVK_POUND) { if (t->mode == kModeLetters) t->caps = !t->caps; else if (insert('#')) {} redraw(); return 1u; }
        if (k == AVK_SELECT && (t->props & TP_MULTILINE)) { if (insert('\n')) redraw(); return 1u; }
        return 0u; });
    return o;
}

} // namespace

void InstallControls(Runtime& rt) {
    Runtime* R = &rt;
    for (uint32_t id : {0x01003100u, 0x01003000u}) rt.RegisterClass(id, [R] { return MakeMenu(*R, false); });       // AEECLSID_MENUCTL(_10)
    for (uint32_t id : {0x01003101u, 0x01003001u}) rt.RegisterClass(id, [R] { return MakeMenu(*R, true); });        // AEECLSID_SOFTKEYCTL(_10)
    for (uint32_t id : {0x0100110Au, 0x0100100Au}) rt.RegisterClass(id, [R] { return MakeStatic(*R); });            // AEECLSID_STATIC(_10)
    rt.RegisterClass(0x01003009u, [R] { return MakeText(*R); });                                                    // AEECLSID_TEXTCTL
}

} // namespace durendal

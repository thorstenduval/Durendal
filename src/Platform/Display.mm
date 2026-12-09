// Display, IDisplay, IImage: CoreGraphics (framebuffer, drawing), CoreText (fonts),
// ImageIO (BMP/PNG/GIF/JPEG decoding).
#include "Brew/Services.hpp"
#include "Brew/Bar.hpp"
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#import <Foundation/Foundation.h>
#include <algorithm>
#include <map>
#include <cstring>

namespace durendal {

struct HostImage {
    CGImageRef img = nullptr;     // color-keyed copy
    int w = 0, h = 0;
    int colors = 256;
    ~HostImage() { if (img) CGImageRelease(img); }
};

struct Display::Impl {
    int w, h;
    CGColorSpaceRef cs = nullptr;
    CGContextRef ctx = nullptr;
    CTFontRef fonts[3] = {};
    int ascent[3] = {}, descent[3] = {};
    uint8_t* pixels = nullptr;
};

static inline CGFloat Comp(uint32_t v, int shift) { return ((v >> shift) & 0xFF) / 255.0; }
// RGBVAL layout: R<<8 | G<<16 | B<<24
static CGColorRef MakeColor(CGColorSpaceRef cs, uint32_t rgb) {
    CGFloat c[4] = {Comp(rgb, 8), Comp(rgb, 16), Comp(rgb, 24), 1.0};
    return CGColorCreate(cs, c);
}

Display::Display(Runtime& rt) : p_(new Impl), rt_(rt) {
    p_->w = rt.device().width; p_->h = rt.device().height;
    p_->cs = CGColorSpaceCreateDeviceRGB();
    p_->pixels = (uint8_t*)calloc(p_->w * p_->h, 4);
    p_->ctx = CGBitmapContextCreate(p_->pixels, p_->w, p_->h, 8, p_->w * 4, p_->cs,
                                    kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGContextTranslateCTM(p_->ctx, 0, p_->h);
    CGContextScaleCTM(p_->ctx, 1, -1);
    CGContextSetShouldAntialias(p_->ctx, false);
    CGContextSetInterpolationQuality(p_->ctx, kCGInterpolationNone);
    CGContextSetAllowsFontSmoothing(p_->ctx, false);
    const char* names[3] = {"Helvetica", "Helvetica-Bold", "Helvetica-Bold"};
    CGFloat sizes[3] = {11, 11, 15};
    for (int i = 0; i < 3; i++) {
        CFStringRef n = CFStringCreateWithCString(nullptr, names[i], kCFStringEncodingUTF8);
        p_->fonts[i] = CTFontCreateWithName(n, sizes[i], nullptr);
        CFRelease(n);
        p_->ascent[i] = (int)ceil(CTFontGetAscent(p_->fonts[i]));
        p_->descent[i] = (int)ceil(CTFontGetDescent(p_->fonts[i]));
    }
    front_.assign((size_t)p_->w * p_->h * 4, 0);
    Reset();
}

Display::~Display() {
    for (auto f : p_->fonts) if (f) CFRelease(f);
    if (p_->ctx) CGContextRelease(p_->ctx);
    if (p_->cs) CGColorSpaceRelease(p_->cs);
    free(p_->pixels);
}

void Display::Reset() {
    // Default colors (AEEClrItem): text black, background white, line black, ...
    for (auto& c : color) c = 0;
    color[1] = 0x00000000;                 // CLR_USER_TEXT: black
    color[2] = 0xFFFFFF00;                 // CLR_USER_BACKGROUND: white
    color[3] = 0x00000000;                 // CLR_USER_LINE
    color[4] = 0x80000000 | 0x00008000;    // title bg: dark blue-ish (R=0,G=0x80,B=0x80?) set below
    color[4] = (0u << 8) | (0u << 16) | (0x80u << 24);
    color[5] = 0xFFFFFF00;
    color[6] = 0xFFFFFF00; color[7] = 0x00000000; color[8] = (0u << 8) | (0u << 16) | (0x80u << 24); color[9] = 0xFFFFFF00;
    color[10] = 0xFFFFFF00; color[11] = 0xFFFFFF00; color[12] = 0x00000000; color[13] = 0xC0C0C000; color[14] = 0x80808000;
    color[15] = 0xC0C0C000; color[16] = 0x80808000;
    FillRect(0, 0, p_->w, p_->h, 0xFFFFFF00);
    annunciators = 0;
}

int Display::width() const { return p_->w; }
int Display::height() const { return p_->h; }

void Display::FillRect(int x, int y, int w, int h, uint32_t rgb) {
    CGColorRef c = MakeColor(p_->cs, rgb);
    CGContextSetFillColorWithColor(p_->ctx, c);
    CGContextFillRect(p_->ctx, CGRectMake(x, y, w, h));
    CGColorRelease(c);
}
void Display::BlitRGB565(const uint8_t* src, int pitch, int sw, int sh, int sx, int sy, int cx, int cy, int dx, int dy, bool keyed) {
    for (int y = 0; y < cy; y++) {
        int syy = sy + y, dyy = dy + y;
        if (syy < 0 || syy >= sh || dyy < 0 || dyy >= p_->h) continue;
        const uint8_t* row = src + (size_t)syy * pitch;
        uint32_t* out = (uint32_t*)p_->pixels + (size_t)dyy * p_->w;
        for (int x = 0; x < cx; x++) {
            int sxx = sx + x, dxx = dx + x;
            if (sxx < 0 || sxx >= sw || dxx < 0 || dxx >= p_->w) continue;
            uint16_t v = (uint16_t)(row[2 * sxx] | (row[2 * sxx + 1] << 8));
            if (keyed && v == 0xF81F) continue;
            uint32_t r = ((v >> 11) & 31) * 255 / 31, g = ((v >> 5) & 63) * 255 / 63, b = (v & 31) * 255 / 31;
            out[dxx] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
}
void Display::FrameRect(int x, int y, int w, int h, uint32_t rgb) {
    CGColorRef c = MakeColor(p_->cs, rgb);
    CGContextSetFillColorWithColor(p_->ctx, c);
    CGContextFillRect(p_->ctx, CGRectMake(x, y, w, 1));
    CGContextFillRect(p_->ctx, CGRectMake(x, y + h - 1, w, 1));
    CGContextFillRect(p_->ctx, CGRectMake(x, y, 1, h));
    CGContextFillRect(p_->ctx, CGRectMake(x + w - 1, y, 1, h));
    CGColorRelease(c);
}
void Display::InvertRect(int x, int y, int w, int h) {
    CGContextSaveGState(p_->ctx);
    CGContextSetBlendMode(p_->ctx, kCGBlendModeDifference);
    CGContextSetRGBFillColor(p_->ctx, 1, 1, 1, 1);
    CGContextFillRect(p_->ctx, CGRectMake(x, y, w, h));
    CGContextRestoreGState(p_->ctx);
}
void Display::DrawLine(int x0, int y0, int x1, int y1, uint32_t rgb) {
    CGColorRef c = MakeColor(p_->cs, rgb);
    CGContextSetStrokeColorWithColor(p_->ctx, c);
    CGContextSetLineWidth(p_->ctx, 1);
    CGContextMoveToPoint(p_->ctx, x0 + 0.5, y0 + 0.5);
    CGContextAddLineToPoint(p_->ctx, x1 + 0.5, y1 + 0.5);
    CGContextStrokePath(p_->ctx);
    CGColorRelease(c);
}

static void Paint(CGContextRef c, CGColorSpaceRef cs, bool doFill, uint32_t fill, bool doStroke, uint32_t stroke) {
    CGColorRef f = MakeColor(cs, fill), s = MakeColor(cs, stroke);
    CGContextSetFillColorWithColor(c, f); CGContextSetStrokeColorWithColor(c, s);
    CGContextSetLineWidth(c, 1);
    CGContextDrawPath(c, doFill && doStroke ? kCGPathFillStroke : doFill ? kCGPathFill : kCGPathStroke);
    CGColorRelease(f); CGColorRelease(s);
}
void Display::DrawEllipse(int x, int y, int w, int h, uint32_t stroke, uint32_t fill, bool doFill, bool doStroke) {
    CGContextSetShouldAntialias(p_->ctx, true);
    CGContextAddEllipseInRect(p_->ctx, CGRectMake(x + 0.5, y + 0.5, w - 1, h - 1));
    Paint(p_->ctx, p_->cs, doFill, fill, doStroke, stroke);
    CGContextSetShouldAntialias(p_->ctx, false);
}
void Display::DrawArc(int cx, int cy, int r, int start, int sweep, bool pie, uint32_t stroke, uint32_t fill, bool doFill, bool doStroke) {
    CGContextSetShouldAntialias(p_->ctx, true);
    // y axis points down, so counter-clockwise on screen = clockwise in this flipped context.
    CGFloat a0 = -start * M_PI / 180.0, a1 = -(start + sweep) * M_PI / 180.0;
    if (pie) CGContextMoveToPoint(p_->ctx, cx + 0.5, cy + 0.5);
    CGContextAddArc(p_->ctx, cx + 0.5, cy + 0.5, r, a0, a1, sweep > 0);
    if (pie) CGContextClosePath(p_->ctx);
    Paint(p_->ctx, p_->cs, doFill && pie, fill, doStroke, stroke);
    CGContextSetShouldAntialias(p_->ctx, false);
}
void Display::DrawPoly(const std::vector<std::pair<int,int>>& pts, bool closed, uint32_t stroke, uint32_t fill, bool doFill, bool doStroke) {
    if (pts.size() < 2) return;
    CGContextMoveToPoint(p_->ctx, pts[0].first + 0.5, pts[0].second + 0.5);
    for (size_t i = 1; i < pts.size(); i++) CGContextAddLineToPoint(p_->ctx, pts[i].first + 0.5, pts[i].second + 0.5);
    if (closed) CGContextClosePath(p_->ctx);
    Paint(p_->ctx, p_->cs, doFill && closed, fill, doStroke, stroke);
}

// ---------------------------------------------------------------- text
static CTLineRef MakeLine(CTFontRef font, const std::u16string& s) {
    CFStringRef str = CFStringCreateWithCharacters(nullptr, (const UniChar*)s.data(), s.size());
    CFStringRef keys[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName};
    CFTypeRef vals[] = {font, kCFBooleanTrue};
    CFDictionaryRef attrs = CFDictionaryCreate(nullptr, (const void**)keys, (const void**)vals, 2,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(nullptr, str, attrs);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    CFRelease(as); CFRelease(attrs); CFRelease(str);
    return line;
}
static int FontIndex(int font) { int i = font - 0x8000; return i < 0 || i > 2 ? 0 : i; }

void Display::FontMetrics(int font, int* a, int* d) { int i = FontIndex(font); if (a) *a = p_->ascent[i]; if (d) *d = p_->descent[i]; }

int Display::MeasureText(int font, const std::u16string& s, int maxWidth, int* fits) {
    int i = FontIndex(font);
    if (s.empty()) { if (fits) *fits = 0; return 0; }
    if (maxWidth < 0) {
        CTLineRef line = MakeLine(p_->fonts[i], s);
        double w = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
        CFRelease(line);
        if (fits) *fits = (int)s.size();
        return (int)ceil(w);
    }
    // Largest prefix that fits.
    int n = 0; double width = 0;
    for (size_t k = 1; k <= s.size(); k++) {
        CTLineRef line = MakeLine(p_->fonts[i], s.substr(0, k));
        double w = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
        CFRelease(line);
        if (w > maxWidth) break;
        n = (int)k; width = w;
    }
    if (fits) *fits = n;
    return (int)ceil(width);
}

void Display::DrawText(int font, const std::u16string& s, int x, int y, uint32_t rgb) {
    if (s.empty()) return;
    int i = FontIndex(font);
    CTLineRef line = MakeLine(p_->fonts[i], s);
    CGColorRef c = MakeColor(p_->cs, rgb);
    CGContextSaveGState(p_->ctx);
    CGContextSetShouldAntialias(p_->ctx, true);
    CGContextSetFillColorWithColor(p_->ctx, c);
    CGContextSetTextMatrix(p_->ctx, CGAffineTransformMake(1, 0, 0, -1, 0, 0));
    CGContextSetTextPosition(p_->ctx, x, y + p_->ascent[i]);
    CTLineDraw(line, p_->ctx);
    CGContextRestoreGState(p_->ctx);
    CGColorRelease(c);
    CFRelease(line);
}

// ---------------------------------------------------------------- images
std::shared_ptr<HostImage> Display::Decode(const uint8_t* data, size_t n, const std::string& mime) {
    (void)mime;
    CFDataRef cfd = CFDataCreate(nullptr, data, n);
    CGImageSourceRef src = CGImageSourceCreateWithData(cfd, nullptr);
    CFRelease(cfd);
    if (!src) return nullptr;
    CGImageRef raw = CGImageSourceCreateImageAtIndex(src, 0, nullptr);
    CFRelease(src);
    if (!raw) return nullptr;
    int w = (int)CGImageGetWidth(raw), h = (int)CGImageGetHeight(raw);
    std::vector<uint8_t> px((size_t)w * h * 4);
    CGContextRef c = CGBitmapContextCreate(px.data(), w, h, 8, w * 4, p_->cs, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGContextDrawImage(c, CGRectMake(0, 0, w, h), raw);
    CGContextRelease(c);
    CGImageRelease(raw);
    // BREW bitmaps use magenta (RGB 255,0,255) as the transparent colour.
    static const bool colorkey = getenv("DURENDAL_NO_COLORKEY") == nullptr;
    if (colorkey) {
        const uint32_t key = 0xFFFF00FFu;   // premultiplied BGRA, little-endian
        for (size_t i = 0; i < (size_t)w * h; i++) {
            uint32_t v; memcpy(&v, &px[i * 4], 4);
            if (v == key) memset(&px[i * 4], 0, 4);
        }
    }
    auto im = std::make_shared<HostImage>();
    CGDataProviderRef prov = CGDataProviderCreateWithData(nullptr, nullptr, 0, nullptr);
    CFDataRef pd = CFDataCreate(nullptr, px.data(), px.size());
    CGDataProviderRelease(prov);
    prov = CGDataProviderCreateWithCFData(pd);
    im->img = CGImageCreate(w, h, 8, 32, w * 4, p_->cs, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little,
                            prov, nullptr, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(prov); CFRelease(pd);
    im->w = w; im->h = h;
    return im;
}

void Display::ImageSize(const HostImage& im, int* w, int* h) { *w = im.w; *h = im.h; }

void Display::DrawImage(const HostImage& im, int dx, int dy, int sx, int sy, int sw, int sh, int rop) {
    if (!im.img) return;
    sw = std::min(sw, im.w - sx); sh = std::min(sh, im.h - sy);
    if (sw <= 0 || sh <= 0) return;
    CGContextSaveGState(p_->ctx);
    CGContextClipToRect(p_->ctx, CGRectMake(dx, dy, sw, sh));
    if (rop == 1) CGContextSetBlendMode(p_->ctx, kCGBlendModeXOR);   // AEE_RO_XOR (approximation)
    // image drawn in a flipped space: origin top-left of the full image at (dx - sx, dy - sy)
    CGContextTranslateCTM(p_->ctx, dx - sx, dy - sy + im.h);
    CGContextScaleCTM(p_->ctx, 1, -1);
    CGContextDrawImage(p_->ctx, CGRectMake(0, 0, im.w, im.h), im.img);
    CGContextRestoreGState(p_->ctx);
}

// ---------------------------------------------------------------- present
void Display::Present() {
    std::memcpy(front_.data(), p_->pixels, front_.size());
    frames_++;
    if (on_present) on_present();
}

bool Display::SavePNG(const std::string& path) const {
    CGDataProviderRef prov = CGDataProviderCreateWithData(nullptr, front_.data(), front_.size(), nullptr);
    CGImageRef img = CGImageCreate(p_->w, p_->h, 8, 32, p_->w * 4, p_->cs, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little,
                                   prov, nullptr, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(prov);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8*)path.c_str(), path.size(), false);
    CGImageDestinationRef dst = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, nullptr);
    CGImageDestinationAddImage(dst, img, nullptr);
    bool ok = CGImageDestinationFinalize(dst);
    CFRelease(dst); CFRelease(url); CGImageRelease(img);
    return ok;
}

// ================================================================== IImage
namespace {
struct ImageObj : Object {
    std::shared_ptr<HostImage> im;
    int frameW = 0, nFrames = 1, drawW = 0, drawH = 0, offX = 0, offY = 0, rop = 2;
    uint32_t notifyPfn = 0, notifyUser = 0;
    ImageObj(Runtime& rt) : Object(rt, "IImage") {}
};
}

uint32_t CreateImageObject(Runtime& rt, const uint8_t* data, size_t n, const std::string& mime) {
    auto im = rt.display()->Decode(data, n, mime);
    if (!im) { rt.Log("[image] cannot decode %zu bytes of '%s'", n, mime.c_str()); return 0; }
    auto o = std::make_shared<ImageObj>(rt);
    o->im = im; o->frameW = im->w;
    ImageObj* P = o.get();
    Runtime* R = &rt;
    auto frame = [P, R](int f, int x, int y) {
        int fw = P->frameW > 0 ? P->frameW : P->im->w;
        R->display()->DrawImage(*P->im, x, y, f * fw + P->offX, P->offY, std::min(fw, P->im->w), P->im->h, P->rop);
    };
    o->On("Draw", [frame](Args& a) { frame(0, a.s(1), a.s(2)); return 0u; });
    o->On("DrawFrame", [frame](Args& a) { frame(a.s(1), a.s(2), a.s(3)); return 0u; });
    o->On("GetInfo", [P, R](Args& a) {
        uint32_t p = a.u(1);
        R->WriteU16(p, (uint16_t)(P->frameW > 0 && P->nFrames > 1 ? P->im->w : P->im->w));
        R->WriteU16(p + 2, (uint16_t)P->im->h);
        R->WriteU16(p + 4, (uint16_t)P->im->colors);
        R->WriteU8(p + 6, P->nFrames > 1);
        R->WriteU16(p + 8, (uint16_t)(P->frameW > 0 ? P->frameW : P->im->w));
        return 0u; });
    o->On("SetParm", [P](Args& a) {
        switch (a.s(1)) {
            case 0: P->drawW = a.s(2); P->drawH = a.s(3); break;
            case 1: P->offX = a.s(2); P->offY = a.s(3); break;
            case 2: P->frameW = a.s(2); P->nFrames = P->frameW > 0 ? std::max(1, P->im->w / P->frameW) : 1; break;
            case 3: P->rop = a.s(2); break;
            case 4: P->nFrames = std::max(1, a.s(2)); P->frameW = P->im->w / P->nFrames; break;
        }
        return 0u; });
    o->On("Start", [frame](Args& a) { frame(0, a.s(1), a.s(2)); return 0u; });
    o->On("Stop", [](Args&) { return 0u; });
    o->On("SetStream", [](Args&) { return 0u; });
    o->On("HandleEvent", [](Args&) { return 0u; });
    o->On("Notify", [P, R](Args& a) {
        P->notifyPfn = a.u(1); P->notifyUser = a.u(2);
        uint32_t g = P->guest;
        R->Post([P, R, g] {
            if (!R->FindObject(g) || !P->notifyPfn) return;
            uint32_t info = R->Malloc(16);
            R->WriteU16(info, (uint16_t)P->im->w); R->WriteU16(info + 2, (uint16_t)P->im->h);
            R->WriteU16(info + 4, 256); R->WriteU8(info + 6, 0); R->WriteU16(info + 8, (uint16_t)P->im->w);
            R->Call(P->notifyPfn, {P->notifyUser, g, info, 0});
            R->Free(info);
        });
        return 0u; });
    return rt.NewObject(o);
}

// ================================================================== IDisplay
void InstallDisplay(Runtime& rt) {
    Runtime* R = &rt;
    auto obj = std::make_shared<Object>(rt, "IDisplay");
    Display* D = rt.display();
    rt.RegisterClass(0x01001001 /*AEECLSID_DISPLAY*/, [R, D] {
        auto o = std::make_shared<Object>(*R, "IDisplay");
        extern void BindDisplayMethods(Object&, Runtime&, Display&);
        BindDisplayMethods(*o, *R, *D);
        return o;
    });
    extern void BindDisplayMethods(Object&, Runtime&, Display&);
    BindDisplayMethods(*obj, rt, *D);
    obj->refs = 1000;
    D->set_guest(rt.NewObject(obj));
    // class ids for image decoders (IImage via CreateInstance + IIMAGE_SetStream is unsupported; resources use LoadResObject)
}

void BindDisplayMethods(Object& o, Runtime& rt, Display& D) {
    Runtime* R = &rt; Display* P = &D;
    auto rectAt = [R](uint32_t p, int* x, int* y, int* w, int* h) {
        *x = (int16_t)R->ReadU16(p); *y = (int16_t)R->ReadU16(p + 2); *w = (int16_t)R->ReadU16(p + 4); *h = (int16_t)R->ReadU16(p + 6);
    };
    auto resolve = [P](uint32_t v, int item) { return v == 0xFFFFFFFFu ? P->color[item] : v; };
    o.On("GetFontMetrics", [R, P](Args& a) {
        int as, ds; P->FontMetrics(a.s(1), &as, &ds);
        if (a.u(2)) R->WriteU32(a.u(2), as); if (a.u(3)) R->WriteU32(a.u(3), ds);
        return (uint32_t)SUCCESS; });
    o.On("MeasureTextEx", [R, P](Args& a) {
        // (po, font, text, nChars, nMaxWidth, pnFits)
        auto s = R->ReadWStr(a.u(2)); if (a.s(3) >= 0 && (size_t)a.s(3) < s.size()) s.resize(a.u(3));
        int fits = 0; int w = P->MeasureText(a.s(1), s, a.s(4), &fits);
        if (a.u(5)) R->WriteU32(a.u(5), fits);
        return (uint32_t)w; });
    o.On("DrawText", [R, P, rectAt](Args& a) {
        // (po, font, text, nChars, x, y, prcBackground, flags)
        int font = a.s(1), x = a.s(4), y = a.s(5); uint32_t flags = a.u(7);
        auto s = R->ReadWStr(a.u(2)); if (a.s(3) >= 0 && (size_t)a.s(3) < s.size()) s.resize(a.u(3));
        int as, ds; P->FontMetrics(font, &as, &ds);
        int tw = P->MeasureText(font, s), th = as + ds;
        uint32_t fg = P->color[1], bg = P->color[2];
        if (flags & 0x4000) std::swap(fg, bg);   // IDF_TEXT_INVERTED
        if (a.u(6)) {
            int rx, ry, rw, rh; rectAt(a.u(6), &rx, &ry, &rw, &rh);
            if (!(flags & 0x8000)) P->FillRect(rx, ry, rw, rh, bg);
            if (flags & 0x20) x = rx + (rw - tw) / 2; else if (flags & 0x40) x = rx + rw - tw; else if (flags & 0x10) x = rx;
            if (flags & 0x200) y = ry + (rh - th) / 2; else if (flags & 0x400) y = ry + rh - th; else if (flags & 0x100) y = ry;
        } else if (!(flags & 0x8000) && (flags & 0x4000)) {
            P->FillRect(x, y, tw, th, bg);
        }
        P->DrawText(font, s, x, y, fg);
        if (flags & 0x2000) P->FillRect(x, y + as + 1, tw, 1, fg);
        return (uint32_t)SUCCESS; });
    o.On("DrawRect", [R, P, rectAt, resolve](Args& a) {
        // (po, prc, clrFrame, clrFill, flags)
        int x = 0, y = 0, w = P->width(), h = P->height();
        if (a.u(1)) rectAt(a.u(1), &x, &y, &w, &h);
        uint32_t flags = a.u(4);
        if (flags & 2) P->FillRect(x, y, w, h, resolve(a.u(3), 2));
        if (flags & 1) P->FrameRect(x, y, w, h, resolve(a.u(2), 3));
        if (flags & 4) P->InvertRect(x, y, w, h);
        (void)R; return 0u; });
    o.On("Update", [P](Args&) { P->Present(); return 0u; });
    o.On("SetAnnunciators", [P](Args& a) { P->annunciators = (P->annunciators & ~a.u(2)) | (a.u(1) & a.u(2)); return 0u; });
    o.On("Backlight", [P](Args& a) { P->backlight = a.u(1) != 0; return 0u; });
    o.On("SetColor", [P](Args& a) {
        int item = a.s(1); if (item < 1 || item > 16) return 0u;
        uint32_t old = P->color[item];
        if (a.u(2) != 0xFFFFFFFFu && item <= 3) P->color[item] = a.u(2);
        return old; });
    o.On("GetSymbol", [](Args& a) { return (uint32_t)(a.u(1) == 0 ? 0x2026 : ' '); });
    o.On("DrawFrame", [R, P, rectAt](Args& a) {
        int x, y, w, h; rectAt(a.u(1), &x, &y, &w, &h);
        int ft = a.s(2);
        uint32_t fill = a.u(3);
        auto col = [](int v) { return (uint32_t)(v << 8 | v << 16 | v << 24); };
        int inset = 0;
        switch (ft) {
            case 3: case 4: {   // raised / lowered 2px bevel
                uint32_t hi = col(255), lo = col(0x40), mid = col(0x90);
                uint32_t tl = ft == 3 ? hi : lo, br = ft == 3 ? lo : hi;
                P->FillRect(x, y, w, 1, tl); P->FillRect(x, y, 1, h, tl);
                P->FillRect(x, y + h - 1, w, 1, br); P->FillRect(x + w - 1, y, 1, h, br);
                P->FillRect(x + 1, y + 1, w - 2, 1, ft == 3 ? hi : mid); P->FillRect(x + 1, y + 1, 1, h - 2, ft == 3 ? hi : mid);
                P->FillRect(x + 1, y + h - 2, w - 2, 1, mid); P->FillRect(x + w - 2, y + 1, 1, h - 2, mid);
                inset = 2; break; }
            case 5: P->FrameRect(x, y, w, h, P->color[3]); inset = 1; break;
            case 6: P->FillRect(x, y, w, 1, col(0x40)); P->FillRect(x, y, 1, h, col(0x40));
                    P->FillRect(x, y + h - 1, w, 1, col(255)); P->FillRect(x + w - 1, y, 1, h, col(255)); inset = 1; break;
            case 1: inset = 1; break; case 2: inset = 2; break;
            default: break;
        }
        if (fill != 0xFFFFFFFFu) P->FillRect(x + inset, y + inset, w - 2 * inset, h - 2 * inset, fill);
        // shrink the caller's rect by the frame size
        R->WriteU16(a.u(1), (uint16_t)(x + inset)); R->WriteU16(a.u(1) + 2, (uint16_t)(y + inset));
        R->WriteU16(a.u(1) + 4, (uint16_t)(w - 2 * inset)); R->WriteU16(a.u(1) + 6, (uint16_t)(h - 2 * inset));
        return (uint32_t)inset; });
    // IDISPLAY_BitBlt: pbmSource is raw BMP data starting at BITMAPFILEHEADER (no AEE header).
    // Decoded images are cached by content hash, since games blit the same buffer every frame.
    auto cache = std::make_shared<std::map<uint64_t, std::shared_ptr<HostImage>>>();
    o.On("BitBlt", [R, P, cache](Args& a) {
        uint32_t src = a.u(5);
        if (!src) return 0u;
        if (R->ReadU8(src) != 'B' || R->ReadU8(src + 1) != 'M') {
            // Device bitmap used by some handset builds: {int height; int width; void* pixels}, RGB565, rows packed.
            int bh = (int)R->ReadU32(src), bw = (int)R->ReadU32(src + 4); uint32_t px = R->ReadU32(src + 8);
            if (bh <= 0 || bw <= 0 || bh > 2048 || bw > 2048 || !px) { R->Log("[display] BitBlt: unrecognised source bitmap at 0x%08x", src); return 0u; }
            int cx = a.s(3), cy = a.s(4);
            if (cx < 0 || cx > bw) cx = bw;
            if (cy < 0 || cy > bh) cy = bh;
            auto rows = R->ReadBytes(px, (size_t)bw * bh * 2);
            uint32_t rop = a.u(8);   // AEE_RO_MASK(4)/TRANSPARENT(7) treat magenta as see-through
            P->BlitRGB565(rows.data(), bw * 2, bw, bh, a.s(6), a.s(7), cx, cy, a.s(1), a.s(2), rop == 4 || rop == 7);
            return 0u;
        }
        uint32_t size = R->ReadU32(src + 2);
        if (size < 54 || size > (8u << 20)) { R->Log("[display] BitBlt: bad BMP size %u", size); return 0u; }
        std::vector<uint8_t> bytes = R->ReadBytes(src, size);
        uint64_t h = 1469598103934665603ull;
        for (uint8_t c : bytes) { h ^= c; h *= 1099511628211ull; }
        auto& im = (*cache)[h];
        if (!im) { if (cache->size() > 128) { cache->clear(); } im = P->Decode(bytes.data(), bytes.size(), "image/bmp"); (*cache)[h] = im; }
        if (!im) { R->Log("[display] BitBlt: BMP decode failed"); return 0u; }
        int xs = a.s(6), ys = a.s(7);
        int cx = a.s(3), cy = a.s(4);
        if (cx < 0 || cx > im->w) cx = im->w;
        if (cy < 0 || cy > im->h) cy = im->h;
        P->DrawImage(*im, a.s(1), a.s(2), xs, ys, cx, cy, (int)a.u(8));
        return 0u; });
}

// ================================================================== IGraphics
void InstallGraphics(Runtime& rt) {
    Runtime* R = &rt;
    rt.RegisterClass(0x01002001 /*AEECLSID_GRAPHICS*/, [R] {
        struct St { uint32_t stroke = 0, fill = 0, bg = RGBV(255, 255, 255); bool doFill = false; int pt = 1; int tx = 0, ty = 0; int vx = 0, vy = 0; };
        auto st = std::make_shared<St>();
        auto o = std::make_shared<Object>(*R, "IGraphics");
        Display* D = R->display();
        auto s16 = [R](uint32_t p, int i) { return (int)(int16_t)R->ReadU16(p + 2 * i); };
        auto rgb = [](Args& a) { return RGBV(a.u(1) & 255, a.u(2) & 255, a.u(3) & 255); };
        auto X = [st](int x) { return x + st->vx + st->tx; };
        auto Y = [st](int y) { return y + st->vy + st->ty; };
        o->On("SetBackground", [st, rgb](Args& a) { uint32_t old = st->bg; st->bg = rgb(a); return old; });
        o->On("SetColor", [st, rgb](Args& a) { uint32_t old = st->stroke; st->stroke = rgb(a); return old; });
        o->On("SetFillColor", [st, rgb](Args& a) { uint32_t old = st->fill; st->fill = rgb(a); return old; });
        o->On("SetFillMode", [st](Args& a) { bool old = st->doFill; st->doFill = a.u(1) & 1; return (uint32_t)old; });
        o->On("GetFillMode", [st](Args&) { return (uint32_t)st->doFill; });
        o->On("SetPointSize", [st](Args& a) { int old = st->pt; st->pt = std::max<int>(1, a.u(1) & 255); return (uint32_t)old; });
        o->On("GetPointSize", [st](Args&) { return (uint32_t)st->pt; });
        o->On("GetColorDepth", [R](Args&) { return (uint32_t)R->device().depth; });
        o->On("SetViewport", [R, st](Args& a) { if (a.u(1)) { st->vx = (int16_t)R->ReadU16(a.u(1)); st->vy = (int16_t)R->ReadU16(a.u(1) + 2); } else st->vx = st->vy = 0; return 1u; });
        o->On("ClearViewport", [D, st](Args&) { D->FillRect(0, 0, D->width(), D->height(), st->bg); return 0u; });
        o->On("Translate", [st](Args& a) { st->tx += a.s(1); st->ty += a.s(2); return 0u; });
        o->On("Pan", [st](Args& a) { st->tx += a.s(1); st->ty += a.s(2); return 0u; });
        o->On("Update", [D](Args&) { D->Present(); return 0u; });
        o->On("EnableDoubleBuffer", [](Args&) { return 1u; });
        o->On("DrawPoint", [R, D, st, X, Y, s16](Args& a) { D->FillRect(X(s16(a.u(1), 0)), Y(s16(a.u(1), 1)), st->pt, st->pt, st->stroke); return (uint32_t)SUCCESS; });
        o->On("DrawLine", [D, st, X, Y, s16](Args& a) { uint32_t p = a.u(1); D->DrawLine(X(s16(p, 0)), Y(s16(p, 1)), X(s16(p, 2)), Y(s16(p, 3)), st->stroke); return (uint32_t)SUCCESS; });
        o->On("DrawRect", [D, st, X, Y, s16](Args& a) { uint32_t p = a.u(1); int x = X(s16(p, 0)), y = Y(s16(p, 1)), w = s16(p, 2), h = s16(p, 3);
            if (st->doFill) D->FillRect(x, y, w, h, st->fill); D->FrameRect(x, y, w, h, st->stroke); return (uint32_t)SUCCESS; });
        o->On("ClearRect", [D, st, X, Y, s16](Args& a) { uint32_t p = a.u(1); D->FillRect(X(s16(p, 0)), Y(s16(p, 1)), s16(p, 2), s16(p, 3), st->bg); return 0u; });
        o->On("DrawCircle", [D, st, X, Y, s16](Args& a) { uint32_t p = a.u(1); int r = s16(p, 2); D->DrawEllipse(X(s16(p, 0)) - r, Y(s16(p, 1)) - r, 2 * r, 2 * r, st->stroke, st->fill, st->doFill, true); return (uint32_t)SUCCESS; });
        o->On("DrawEllipse", [D, st, X, Y, s16](Args& a) { uint32_t p = a.u(1); int wx = s16(p, 2), wy = s16(p, 3); D->DrawEllipse(X(s16(p, 0)) - wx, Y(s16(p, 1)) - wy, 2 * wx, 2 * wy, st->stroke, st->fill, st->doFill, true); return (uint32_t)SUCCESS; });
        auto arc = [D, st, X, Y, s16](Args& a, bool pie) { uint32_t p = a.u(1); D->DrawArc(X(s16(p, 0)), Y(s16(p, 1)), s16(p, 2), s16(p, 3), s16(p, 4), pie, st->stroke, st->fill, st->doFill, true); return (uint32_t)SUCCESS; };
        o->On("DrawArc", [arc](Args& a) { return arc(a, false); });
        o->On("DrawPie", [arc](Args& a) { return arc(a, true); });
        o->On("DrawTriangle", [D, st, X, Y, s16](Args& a) { uint32_t p = a.u(1);
            D->DrawPoly({{X(s16(p, 0)), Y(s16(p, 1))}, {X(s16(p, 2)), Y(s16(p, 3))}, {X(s16(p, 4)), Y(s16(p, 5))}}, true, st->stroke, st->fill, st->doFill, true); return (uint32_t)SUCCESS; });
        auto poly = [R, D, st, X, Y, s16](Args& a, bool closed) {
            uint32_t p = a.u(1); int n = s16(p, 0); uint32_t pts = R->ReadU32(p + 4);   // {int16 len; AEEPoint* points}
            std::vector<std::pair<int, int>> v;
            for (int i = 0; i < n; i++) v.push_back({X(s16(pts + 4 * i, 0)), Y(s16(pts + 4 * i, 1))});
            D->DrawPoly(v, closed, st->stroke, st->fill, st->doFill, true); return (uint32_t)SUCCESS; };
        o->On("DrawPolygon", [poly](Args& a) { return poly(a, true); });
        o->On("DrawPolyline", [poly](Args& a) { return poly(a, false); });
        for (const char* m : {"GetBackground", "GetColor", "GetFillColor", "SetClip", "GetClip", "GetViewport", "SetPaintMode", "GetPaintMode", "StretchBlt", "SetAlgorithmHint", "GetAlgorithmHint"})
            o->On(m, [](Args&) { return 0u; });
        return o;
    });
}

} // namespace durendal

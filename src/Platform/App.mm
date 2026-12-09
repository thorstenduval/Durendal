// macOS front end: window with LCD + keypad, menus, log window, drag & drop.
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "Platform/App.hpp"
#include "Brew/Game.hpp"
#include "Brew/Services.hpp"
#include <memory>
#include <sstream>
#include <algorithm>

using namespace durendal;

// ------------------------------------------------------------------ keypad model
namespace {
struct PadKey { const char* label; uint32_t avk; int col, row, span; };
const PadKey kPad[] = {
    {"SOFT1", AVK_SOFT1, 0, 0, 1}, {"▲", AVK_UP, 1, 0, 1}, {"SOFT2", AVK_SOFT2, 2, 0, 1},
    {"◀", AVK_LEFT, 0, 1, 1}, {"OK", AVK_SELECT, 1, 1, 1}, {"▶", AVK_RIGHT, 2, 1, 1},
    {"CLR", AVK_CLR, 0, 2, 1}, {"▼", AVK_DOWN, 1, 2, 1}, {"END", AVK_END, 2, 2, 1},
    {"1", AVK_1, 0, 3, 1}, {"2", AVK_2, 1, 3, 1}, {"3", AVK_3, 2, 3, 1},
    {"4", AVK_4, 0, 4, 1}, {"5", AVK_5, 1, 4, 1}, {"6", AVK_6, 2, 4, 1},
    {"7", AVK_7, 0, 5, 1}, {"8", AVK_8, 1, 5, 1}, {"9", AVK_9, 2, 5, 1},
    {"*", AVK_STAR, 0, 6, 1}, {"0", AVK_0, 1, 6, 1}, {"#", AVK_POUND, 2, 6, 1},
};
const int kPadRows = 7;
const CGFloat kKeyH = 30, kKeyGap = 6, kPadMargin = 18;

uint32_t AvkFromEvent(NSEvent* e) {
    switch (e.keyCode) {
        case 126: return AVK_UP; case 125: return AVK_DOWN; case 123: return AVK_LEFT; case 124: return AVK_RIGHT;
        case 36: case 76: case 49: return AVK_SELECT;
        case 51: case 117: return AVK_CLR;
        case 53: return AVK_END;
    }
    NSString* c = e.charactersIgnoringModifiers;
    if (c.length == 1) {
        unichar ch = [c characterAtIndex:0];
        if (ch >= '0' && ch <= '9') return AVK_0 + (ch - '0');
        switch (ch) {
            case '*': return AVK_STAR; case '#': return AVK_POUND;
            case 'q': case 'Q': return AVK_SOFT1; case 'w': case 'W': return AVK_SOFT2;
            case 'e': case 'E': return AVK_SEND;
            case '-': return AVK_STAR; case '=': return AVK_POUND;
        }
    }
    return 0;
}
}

@class DRController;

// ------------------------------------------------------------------ view
@interface LCDView : NSView
@property (weak) DRController* ctl;
@property (nonatomic) int scale;
@property (nonatomic) BOOL showKeypad;
@property (nonatomic) BOOL smooth;
@property (nonatomic) uint32_t pressedAvk;
@property (nonatomic, copy) NSString* overlay;
- (NSSize)idealSize;
@end

// ------------------------------------------------------------------ controller
@interface DRController : NSObject <NSApplicationDelegate, NSWindowDelegate, NSMenuItemValidation>
{
@public
    Options opt;
    std::unique_ptr<Runtime> rt;
    GameFiles game;
    struct ScriptEv { uint64_t at; uint32_t avk; bool down; };
    std::vector<ScriptEv> script;
    struct ScriptShot { uint64_t at; std::string path; };
    std::vector<ScriptShot> scriptShots;
}
@property (strong) NSWindow* window;
@property (strong) LCDView* view;
@property (strong) NSPanel* logPanel;
@property (strong) NSTextView* logText;
@property (strong) NSTimer* timer;
@property (nonatomic) uint64_t lastFrames;
@property (nonatomic) NSTimeInterval lastStat;
@property (nonatomic) double fps;
@property (nonatomic) BOOL showStats;
@property (nonatomic) NSInteger speedIdx;
@property (copy) NSString* currentPath;
@property (nonatomic) BOOL reopening;
@property (nonatomic) NSTimeInterval scriptStart;
@property (nonatomic) size_t scriptNext;
- (instancetype)initWithOptions:(Options)o;
- (BOOL)openGame:(NSString*)path;
- (void)pressKey:(uint32_t)avk down:(BOOL)down;
@end

// ================================================================== LCDView
@implementation LCDView {
    CGImageRef _frame;
    NSTrackingArea* _ta;
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)isOpaque { return YES; }

- (NSRect)lcdRect {
    Runtime* r = self.ctl->rt.get();
    int w = r ? r->device().width : 120, h = r ? r->device().height : 160;
    NSSize s = [self idealSize];
    return NSMakeRect(floor((s.width - w * self.scale) / 2), 20, w * self.scale, h * self.scale);
}
- (NSSize)idealSize {
    Runtime* r = self.ctl->rt.get();
    int w = r ? r->device().width : 120, h = r ? r->device().height : 160;
    CGFloat padW = 3 * 58 + 2 * kKeyGap + 2 * kPadMargin;
    CGFloat width = MAX(w * self.scale + 40, self.showKeypad ? padW : 0);
    CGFloat height = 20 + h * self.scale + 20 + (self.showKeypad ? kPadRows * (kKeyH + kKeyGap) + 12 : 0);
    return NSMakeSize(width, height);
}
- (NSRect)padRect:(const PadKey&)k {
    NSSize s = [self idealSize];
    CGFloat padW = s.width - 2 * kPadMargin;
    CGFloat kw = (padW - 2 * kKeyGap) / 3;
    NSRect lcd = [self lcdRect];
    CGFloat top = NSMaxY(lcd) + 22;
    return NSMakeRect(kPadMargin + k.col * (kw + kKeyGap), top + k.row * (kKeyH + kKeyGap), kw * k.span + (k.span - 1) * kKeyGap, kKeyH);
}

- (void)setFrameImageFrom:(const std::vector<uint8_t>&)px w:(int)w h:(int)h {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CFDataRef data = CFDataCreate(nullptr, px.data(), px.size());
    CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
    CGImageRef img = CGImageCreate(w, h, 8, 32, w * 4, cs, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little,
                                   prov, nullptr, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(prov); CFRelease(data); CGColorSpaceRelease(cs);
    if (_frame) CGImageRelease(_frame);
    _frame = img;
    [self setNeedsDisplayInRect:[self lcdRect]];
}

- (void)drawRect:(NSRect)dirty {
    CGContextRef c = NSGraphicsContext.currentContext.CGContext;
    // body
    [[NSColor colorWithCalibratedWhite:0.16 alpha:1] setFill];
    NSRectFill(self.bounds);
    NSRect lcd = [self lcdRect];
    [[NSColor colorWithCalibratedWhite:0.05 alpha:1] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(lcd, -8, -8) xRadius:8 yRadius:8] fill];
    if (_frame) {
        CGContextSaveGState(c);
        CGContextSetInterpolationQuality(c, self.smooth ? kCGInterpolationHigh : kCGInterpolationNone);
        CGContextTranslateCTM(c, lcd.origin.x, lcd.origin.y + lcd.size.height);
        CGContextScaleCTM(c, 1, -1);
        CGContextDrawImage(c, CGRectMake(0, 0, lcd.size.width, lcd.size.height), _frame);
        CGContextRestoreGState(c);
    } else {
        [[NSColor blackColor] setFill]; NSRectFill(lcd);
    }
    if (self.overlay.length) {
        [[NSColor colorWithCalibratedWhite:0 alpha:0.65] setFill]; NSRectFillUsingOperation(lcd, NSCompositingOperationSourceOver);
        NSDictionary* a = @{NSFontAttributeName: [NSFont systemFontOfSize:12 weight:NSFontWeightMedium], NSForegroundColorAttributeName: NSColor.whiteColor};
        NSMutableParagraphStyle* ps = [NSMutableParagraphStyle new]; ps.alignment = NSTextAlignmentCenter;
        NSMutableDictionary* a2 = [a mutableCopy]; a2[NSParagraphStyleAttributeName] = ps;
        [self.overlay drawInRect:NSInsetRect(lcd, 10, lcd.size.height / 2 - 28) withAttributes:a2];
    }
    if (self.showKeypad) {
        for (auto& k : kPad) {
            NSRect r = [self padRect:k];
            bool down = self.pressedAvk == k.avk;
            NSBezierPath* p = [NSBezierPath bezierPathWithRoundedRect:r xRadius:7 yRadius:7];
            [(down ? [NSColor colorWithCalibratedWhite:0.55 alpha:1] : [NSColor colorWithCalibratedWhite:0.30 alpha:1]) setFill];
            [p fill];
            NSDictionary* a = @{NSFontAttributeName: [NSFont systemFontOfSize:(strlen(k.label) > 2 ? 10 : 14) weight:NSFontWeightMedium],
                                NSForegroundColorAttributeName: NSColor.whiteColor};
            NSString* s = [NSString stringWithUTF8String:k.label];
            NSSize ts = [s sizeWithAttributes:a];
            [s drawAtPoint:NSMakePoint(NSMidX(r) - ts.width / 2, NSMidY(r) - ts.height / 2) withAttributes:a];
        }
    }
}

- (const PadKey*)keyAt:(NSPoint)p {
    if (!self.showKeypad) return nullptr;
    for (auto& k : kPad) if (NSPointInRect(p, [self padRect:k])) return &k;
    return nullptr;
}
- (void)mouseDown:(NSEvent*)e {
    [self.window makeFirstResponder:self];
    auto* k = [self keyAt:[self convertPoint:e.locationInWindow fromView:nil]];
    if (k) { self.pressedAvk = k->avk; [self.ctl pressKey:k->avk down:YES]; [self setNeedsDisplay:YES]; }
}
- (void)mouseUp:(NSEvent*)e {
    if (self.pressedAvk) { uint32_t a = self.pressedAvk; self.pressedAvk = 0; [self.ctl pressKey:a down:NO]; [self setNeedsDisplay:YES]; }
}
- (void)keyDown:(NSEvent*)e {
    if (e.isARepeat) return;
    uint32_t a = AvkFromEvent(e);
    if (a) { self.pressedAvk = a; [self.ctl pressKey:a down:YES]; [self setNeedsDisplay:YES]; } else [super keyDown:e];
}
- (void)keyUp:(NSEvent*)e {
    uint32_t a = AvkFromEvent(e);
    if (a) { if (self.pressedAvk == a) self.pressedAvk = 0; [self.ctl pressKey:a down:NO]; [self setNeedsDisplay:YES]; }
}
// drag & drop of .mif/.mod/folders
- (void)viewDidMoveToWindow { [self registerForDraggedTypes:@[NSPasteboardTypeFileURL]]; }
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)s { return NSDragOperationCopy; }
- (BOOL)performDragOperation:(id<NSDraggingInfo>)s {
    NSArray<NSURL*>* urls = [s.draggingPasteboard readObjectsForClasses:@[NSURL.class] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
    return urls.count ? [self.ctl openGame:urls[0].path] : NO;
}
@end

// ================================================================== controller
@implementation DRController

- (instancetype)initWithOptions:(Options)o {
    if ((self = [super init])) { opt = o; _speedIdx = 1; }
    return self;
}

- (void)appendLog:(NSString*)s {
    if (!self.logText) return;
    NSAttributedString* a = [[NSAttributedString alloc] initWithString:[s stringByAppendingString:@"\n"]
        attributes:@{NSFontAttributeName: [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular], NSForegroundColorAttributeName: NSColor.textColor}];
    [self.logText.textStorage appendAttributedString:a];
    [self.logText scrollRangeToVisible:NSMakeRange(self.logText.string.length, 0)];
}

- (void)buildRuntime {
    if (rt) { rt->Stop(); }
    rt.reset();
    rt = std::make_unique<Runtime>(opt.device);
    rt->verbose = opt.verbose; rt->trace_calls = opt.traceHle;
    DRController* me = self;
    rt->on_log = [me](const std::string& s) {
        fprintf(stderr, "%s\n", s.c_str());
        [me appendLog:[NSString stringWithUTF8String:s.c_str()]];
    };
    rt->Init();
    if (opt.mute) rt->sound()->muted = true;
    rt->display()->on_present = [me] {
        Runtime* r = me->rt.get();
        [me.view setFrameImageFrom:r->display()->frontBuffer() w:r->device().width h:r->device().height];
    };
}

- (BOOL)openGame:(NSString*)path {
    // Cocoa also reports command-line paths through application:openFile:; ignore the duplicate.
    if (rt && rt->running() && self.currentPath && [self.currentPath isEqualToString:path] && !self.reopening) return YES;
    self.currentPath = path;
    GameFiles g = FindGame(path.UTF8String);
    if (!g.ok) {
        NSAlert* a = [NSAlert new]; a.messageText = @"Not a BREW applet";
        a.informativeText = [NSString stringWithFormat:@"Cannot load %@:\n%s\n\nExpected name.mif next to a name/ folder containing name.mod and name.bar.", path.lastPathComponent, g.error.c_str()];
        [a runModal]; return NO;
    }
    game = g;
    [self buildRuntime];
    self.view.overlay = nil;
    [self resizeToFit];
    std::string data = opt.dataDir.empty() ? DefaultDataDir(g.name) : opt.dataDir;
    if (!rt->Load(g.mod, g.mif, data) || !rt->Start()) {
        [self showFatal];
        return YES;
    }
    NSString* title = [NSString stringWithUTF8String:rt->applet().title.c_str()];
    self.window.title = [NSString stringWithFormat:@"Durendal — %@", title];
    [NSUserDefaults.standardUserDefaults setObject:path forKey:@"lastGame"];
    [NSDocumentController.sharedDocumentController noteNewRecentDocumentURL:[NSURL fileURLWithPath:path]];
    return YES;
}

- (void)showFatal {
    NSString* why = rt->fatal_reason().empty() ? @"The applet failed to start (see Log)." : [NSString stringWithUTF8String:rt->fatal_reason().c_str()];
    self.view.overlay = [@"Applet stopped\n" stringByAppendingString:why];
    [self.view setNeedsDisplay:YES];
}

- (void)resizeToFit {
    NSSize s = [self.view idealSize];
    [self.window setContentSize:s];
    self.view.frame = NSMakeRect(0, 0, s.width, s.height);
    [self.view setNeedsDisplay:YES];
}

- (void)pressKey:(uint32_t)avk down:(BOOL)down {
    if (!rt || !rt->running()) return;
    if (down) rt->KeyDown(avk); else rt->KeyUp(avk);
}

- (void)runScript {
    if (script.empty() && scriptShots.empty()) return;
    uint64_t ms = (uint64_t)((NSDate.timeIntervalSinceReferenceDate - self.scriptStart) * 1000);
    while (self.scriptNext < script.size() && script[self.scriptNext].at <= ms) {
        auto& e = script[self.scriptNext++];
        self.view.pressedAvk = e.down ? e.avk : 0; [self.view setNeedsDisplay:YES];
        [self pressKey:e.avk down:e.down];
    }
    for (auto& sh : scriptShots) if (!sh.path.empty() && sh.at <= ms) {
        NSBitmapImageRep* rep = [self.view bitmapImageRepForCachingDisplayInRect:self.view.bounds];
        [self.view cacheDisplayInRect:self.view.bounds toBitmapImageRep:rep];
        NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        [png writeToFile:[NSString stringWithUTF8String:sh.path.c_str()] atomically:YES];
        fprintf(stderr, "[shot] %s @%llums\n", sh.path.c_str(), (unsigned long long)ms);
        sh.path.clear();
    }
    if (opt.runMs && ms >= opt.runMs) {
        if (opt.stats) [self dumpCalls:nil];
        [NSApp terminate:nil];
    }
}

- (void)tick:(NSTimer*)t {
    if (!rt) return;
    [self runScript];
    rt->Pump();
    if (!rt->fatal_reason().empty() && !self.view.overlay) [self showFatal];
    if (rt->exit_requested && !self.view.overlay) {
        rt->Stop(); self.view.overlay = @"Applet exited\n(Emulation ▸ Restart to run again)"; [self.view setNeedsDisplay:YES];
    }
    NSTimeInterval now = NSDate.timeIntervalSinceReferenceDate;
    if (now - self.lastStat >= 1.0) {
        uint64_t f = rt->display()->frames();
        self.fps = (f - self.lastFrames) / (now - self.lastStat);
        self.lastFrames = f; self.lastStat = now;
        if (self.showStats && rt->running()) {
            self.window.title = [NSString stringWithFormat:@"Durendal — %s — %.0f fps, %llu guest calls, heap %u KB",
                rt->applet().title.c_str(), self.fps, (unsigned long long)rt->guest_calls, rt->heap().used() / 1024];
        }
    }
}

// ---------------------------------------------------------------- menu actions
- (void)openDocument:(id)s {
    NSOpenPanel* p = [NSOpenPanel openPanel];
    p.canChooseFiles = YES; p.canChooseDirectories = YES; p.allowsMultipleSelection = NO;
    p.message = @"Choose a BREW applet (.mif, with its name/ folder holding .mod and .bar)";
    if ([p runModal] == NSModalResponseOK) [self openGame:p.URL.path];
}
- (void)restart:(id)s {
    if (!game.ok) return;
    self.view.overlay = nil; self.reopening = YES;
    [self openGame:[NSString stringWithUTF8String:game.mif.c_str()]];
    self.reopening = NO;
}
- (void)togglePause:(id)s { if (!rt) return; rt->SetPaused(!rt->paused()); self.view.overlay = rt->paused() ? @"Paused" : nil; [self.view setNeedsDisplay:YES]; }
- (void)toggleMute:(id)s { if (!rt) return; rt->sound()->muted = !rt->sound()->muted; opt.mute = rt->sound()->muted; if (rt->sound()->muted) rt->sound()->StopAll(); }
- (void)setSpeed:(NSMenuItem*)i {
    static const double v[] = {0.5, 1, 2, 4};
    self.speedIdx = i.tag; if (rt) rt->SetSpeed(v[i.tag]);
}
- (void)setZoom:(NSMenuItem*)i { self.view.scale = (int)i.tag; opt.scale = (int)i.tag; [self resizeToFit]; }
- (void)toggleKeypad:(id)s { self.view.showKeypad = !self.view.showKeypad; [self resizeToFit]; }
- (void)toggleSmooth:(id)s { self.view.smooth = !self.view.smooth; [self.view setNeedsDisplay:YES]; }
- (void)toggleStats:(id)s { self.showStats = !self.showStats; if (!self.showStats && rt) self.window.title = [NSString stringWithFormat:@"Durendal — %s", rt->applet().title.c_str()]; }
- (void)toggleTrace:(id)s { opt.traceHle = !opt.traceHle; if (rt) rt->trace_calls = opt.traceHle; }
- (void)toggleVerbose:(id)s { opt.verbose = !opt.verbose; if (rt) rt->verbose = opt.verbose; }
- (void)showLog:(id)s { [self.logPanel makeKeyAndOrderFront:nil]; }
- (void)clearLog:(id)s { self.logText.string = @""; }
- (void)dumpCalls:(id)s {
    if (!rt) return;
    std::vector<std::pair<uint64_t, std::string>> v;
    for (auto& kv : rt->call_counts) v.push_back({kv.second, kv.first});
    std::sort(v.rbegin(), v.rend());
    [self appendLog:@"--- HLE call counts ---"];
    for (size_t i = 0; i < v.size() && i < 30; i++) [self appendLog:[NSString stringWithFormat:@"%10llu  %s", (unsigned long long)v[i].first, v[i].second.c_str()]];
    if (!rt->unimplemented.empty()) { NSMutableString* m = [NSMutableString stringWithString:@"unimplemented:"]; for (auto& u : rt->unimplemented) [m appendFormat:@" %s", u.c_str()]; [self appendLog:m]; }
    [self showLog:nil];
}
- (void)saveScreenshot:(id)s {
    if (!rt) return;
    NSSavePanel* p = [NSSavePanel savePanel];
    p.allowedContentTypes = @[[UTType typeWithIdentifier:@"public.png"]];
    p.nameFieldStringValue = [NSString stringWithFormat:@"%s.png", game.name.c_str()];
    if ([p runModal] == NSModalResponseOK) rt->display()->SavePNG(p.URL.path.UTF8String);
}
- (void)copyScreenshot:(id)s {
    if (!rt) return;
    NSString* tmp = [NSTemporaryDirectory() stringByAppendingPathComponent:@"durendal-shot.png"];
    if (rt->display()->SavePNG(tmp.UTF8String)) {
        NSImage* img = [[NSImage alloc] initWithContentsOfFile:tmp];
        [NSPasteboard.generalPasteboard clearContents]; [NSPasteboard.generalPasteboard writeObjects:@[img]];
    }
}
- (void)revealData:(id)s {
    if (!rt) return;
    NSString* d = [NSString stringWithUTF8String:rt->fs()->root().c_str()];
    [NSFileManager.defaultManager createDirectoryAtPath:d withIntermediateDirectories:YES attributes:nil error:nil];
    [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:d]];
}
- (void)setDevice:(NSMenuItem*)i {
    static const struct { int w, h; } d[] = {{120, 160}, {128, 128}, {128, 160}, {176, 208}, {176, 220}, {240, 320}};
    opt.device.width = d[i.tag].w; opt.device.height = d[i.tag].h;
    opt.device.name = [NSString stringWithFormat:@"%dx%d", d[i.tag].w, d[i.tag].h].UTF8String;
    if (game.ok) [self restart:nil]; else [self resizeToFit];
}
- (void)openRecent:(NSMenuItem*)i { [self openGame:i.representedObject]; }

- (BOOL)validateMenuItem:(NSMenuItem*)m {
    SEL a = m.action;
    if (a == @selector(togglePause:)) { m.state = rt && rt->paused(); return rt && rt->running(); }
    if (a == @selector(toggleMute:)) { m.state = rt && rt->sound()->muted; }
    if (a == @selector(toggleKeypad:)) m.state = self.view.showKeypad;
    if (a == @selector(toggleSmooth:)) m.state = self.view.smooth;
    if (a == @selector(toggleStats:)) m.state = self.showStats;
    if (a == @selector(toggleTrace:)) m.state = opt.traceHle;
    if (a == @selector(toggleVerbose:)) m.state = opt.verbose;
    if (a == @selector(setSpeed:)) m.state = (self.speedIdx == m.tag);
    if (a == @selector(setZoom:)) m.state = (self.view.scale == m.tag);
    if (a == @selector(setDevice:)) { static const int w[] = {120, 128, 128, 176, 176, 240}; m.state = opt.device.width == w[m.tag]; }
    if (a == @selector(restart:) || a == @selector(saveScreenshot:) || a == @selector(copyScreenshot:) || a == @selector(revealData:)) return game.ok;
    return YES;
}

- (NSMenuItem*)item:(NSString*)t action:(SEL)a key:(NSString*)k in:(NSMenu*)m {
    NSMenuItem* i = [m addItemWithTitle:t action:a keyEquivalent:k]; i.target = self; return i;
}

- (void)buildMenus {
    NSMenu* bar = [NSMenu new];
    NSString* appName = @"Durendal";
    // App
    NSMenuItem* ai = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""]; NSMenu* am = [[NSMenu alloc] initWithTitle:appName]; ai.submenu = am;
    [am addItemWithTitle:@"About Durendal" action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];
    [am addItem:NSMenuItem.separatorItem];
    [am addItemWithTitle:@"Hide Durendal" action:@selector(hide:) keyEquivalent:@"h"];
    [am addItem:NSMenuItem.separatorItem];
    [am addItemWithTitle:@"Quit Durendal" action:@selector(terminate:) keyEquivalent:@"q"];
    // File
    NSMenu* fm = [[NSMenu alloc] initWithTitle:@"File"]; [bar addItemWithTitle:@"File" action:nil keyEquivalent:@""].submenu = fm;
    [self item:@"Open Applet…" action:@selector(openDocument:) key:@"o" in:fm];
    NSMenu* rm = [[NSMenu alloc] initWithTitle:@"Open Recent"]; [fm addItemWithTitle:@"Open Recent" action:nil keyEquivalent:@""].submenu = rm;
    for (NSURL* u in NSDocumentController.sharedDocumentController.recentDocumentURLs) {
        NSMenuItem* i = [rm addItemWithTitle:u.lastPathComponent action:@selector(openRecent:) keyEquivalent:@""]; i.target = self; i.representedObject = u.path;
    }
    [fm addItem:NSMenuItem.separatorItem];
    [self item:@"Save Screenshot…" action:@selector(saveScreenshot:) key:@"s" in:fm];
    [self item:@"Copy Screenshot" action:@selector(copyScreenshot:) key:@"c" in:fm];
    [self item:@"Show Applet Storage in Finder" action:@selector(revealData:) key:@"" in:fm];
    // Emulation
    NSMenu* em = [[NSMenu alloc] initWithTitle:@"Emulation"]; [bar addItemWithTitle:@"Emulation" action:nil keyEquivalent:@""].submenu = em;
    [self item:@"Pause" action:@selector(togglePause:) key:@"p" in:em];
    [self item:@"Restart Applet" action:@selector(restart:) key:@"r" in:em];
    [self item:@"Mute Sound" action:@selector(toggleMute:) key:@"m" in:em];
    [em addItem:NSMenuItem.separatorItem];
    NSMenu* sm = [[NSMenu alloc] initWithTitle:@"Speed"]; [em addItemWithTitle:@"Speed" action:nil keyEquivalent:@""].submenu = sm;
    NSArray* sp = @[@"0.5×", @"1×", @"2×", @"4×"];
    for (NSInteger i = 0; i < 4; i++) { NSMenuItem* it = [self item:sp[i] action:@selector(setSpeed:) key:@"" in:sm]; it.tag = i; }
    NSMenu* dm = [[NSMenu alloc] initWithTitle:@"Device"]; [em addItemWithTitle:@"Screen Size" action:nil keyEquivalent:@""].submenu = dm;
    NSArray* dv = @[@"120×160  (QCP-3035 class)", @"128×128", @"128×160", @"176×208", @"176×220", @"240×320"];
    for (NSInteger i = 0; i < 6; i++) { NSMenuItem* it = [self item:dv[i] action:@selector(setDevice:) key:@"" in:dm]; it.tag = i; }
    // View
    NSMenu* vm = [[NSMenu alloc] initWithTitle:@"View"]; [bar addItemWithTitle:@"View" action:nil keyEquivalent:@""].submenu = vm;
    for (NSInteger z = 1; z <= 6; z++) { NSMenuItem* it = [self item:[NSString stringWithFormat:@"%ld× Zoom", (long)z] action:@selector(setZoom:) key:[NSString stringWithFormat:@"%ld", (long)z] in:vm]; it.tag = z; }
    [vm addItem:NSMenuItem.separatorItem];
    [self item:@"Show Keypad" action:@selector(toggleKeypad:) key:@"k" in:vm];
    [self item:@"Smooth Scaling" action:@selector(toggleSmooth:) key:@"" in:vm];
    [self item:@"Show Statistics in Title" action:@selector(toggleStats:) key:@"" in:vm];
    // Debug
    NSMenu* gm = [[NSMenu alloc] initWithTitle:@"Debug"]; [bar addItemWithTitle:@"Debug" action:nil keyEquivalent:@""].submenu = gm;
    [self item:@"Show Log" action:@selector(showLog:) key:@"l" in:gm];
    [self item:@"Clear Log" action:@selector(clearLog:) key:@"" in:gm];
    [self item:@"Verbose Logging" action:@selector(toggleVerbose:) key:@"" in:gm];
    [self item:@"Trace BREW API Calls" action:@selector(toggleTrace:) key:@"" in:gm];
    [self item:@"Dump API Call Counts" action:@selector(dumpCalls:) key:@"" in:gm];
    // Window
    NSMenu* wm = [[NSMenu alloc] initWithTitle:@"Window"]; [bar addItemWithTitle:@"Window" action:nil keyEquivalent:@""].submenu = wm;
    [wm addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"].keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagOption;
    NSApp.mainMenu = bar; NSApp.windowsMenu = wm;
}

- (void)applicationDidFinishLaunching:(NSNotification*)n {
    self.view = [[LCDView alloc] initWithFrame:NSMakeRect(0, 0, 400, 400)];
    self.view.ctl = self; self.view.showKeypad = YES;
    {
        // Largest zoom (<= requested) whose window fits on screen.
        CGFloat avail = NSScreen.mainScreen.visibleFrame.size.height - 60;
        int want = opt.scale > 0 ? opt.scale : 3;
        for (int z = want; z >= 1; z--) { self.view.scale = z; if ([self.view idealSize].height <= avail) break; }
    }
    NSSize s = [self.view idealSize];
    self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(200, 200, s.width, s.height)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    self.window.delegate = self; self.window.title = @"Durendal";
    self.window.contentView = self.view; self.window.releasedWhenClosed = NO;
    [self.window center];
    [self.window makeFirstResponder:self.view];
    // log panel
    self.logPanel = [[NSPanel alloc] initWithContentRect:NSMakeRect(80, 80, 640, 300)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable | NSWindowStyleMaskUtilityWindow
        backing:NSBackingStoreBuffered defer:NO];
    self.logPanel.title = @"Durendal Log"; self.logPanel.releasedWhenClosed = NO; self.logPanel.hidesOnDeactivate = NO;
    NSScrollView* sv = [[NSScrollView alloc] initWithFrame:self.logPanel.contentView.bounds];
    sv.hasVerticalScroller = YES; sv.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    self.logText = [[NSTextView alloc] initWithFrame:sv.bounds]; self.logText.editable = NO;
    self.logText.autoresizingMask = NSViewWidthSizable; self.logText.backgroundColor = NSColor.textBackgroundColor;
    sv.documentView = self.logText; self.logPanel.contentView = sv;

    [self buildMenus];
    [self buildRuntime];
    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    self.timer = [NSTimer timerWithTimeInterval:0.004 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:self.timer forMode:NSRunLoopCommonModes];

    // scripted input (testing): same syntax as headless mode
    {
        std::stringstream ss(opt.keys); std::string tok;
        while (std::getline(ss, tok, ',')) {
            auto c = tok.find(':'); if (c == std::string::npos) continue;
            uint64_t t = strtoull(tok.substr(0, c).c_str(), nullptr, 10); uint32_t k = KeyFromName(tok.substr(c + 1));
            if (k) { script.push_back({t, k, true}); script.push_back({t + 80, k, false}); }
        }
        std::stable_sort(script.begin(), script.end(), [](const ScriptEv& a, const ScriptEv& b) { return a.at < b.at; });
        for (auto& sh : opt.shotAt) { auto c = sh.find(':'); if (c != std::string::npos) scriptShots.push_back({strtoull(sh.substr(0, c).c_str(), nullptr, 10), sh.substr(c + 1)}); }
        self.scriptStart = NSDate.timeIntervalSinceReferenceDate;
    }
    NSString* path = opt.gamePath.empty() ? nil : [NSString stringWithUTF8String:opt.gamePath.c_str()];
    if (!path) path = [NSUserDefaults.standardUserDefaults stringForKey:@"lastGame"];
    if (path && [NSFileManager.defaultManager fileExistsAtPath:path]) [self openGame:path];
    else { self.view.overlay = @"Drop a .mif here\nor choose File ▸ Open Applet"; [self.view setNeedsDisplay:YES]; }
}
- (BOOL)application:(NSApplication*)a openFile:(NSString*)f {
    // A path given on the command line is also delivered here by Cocoa; it is opened at launch already.
    if (!opt.gamePath.empty()) {
        NSString* cl = [[NSString stringWithUTF8String:opt.gamePath.c_str()] stringByStandardizingPath];
        if (![cl isAbsolutePath]) cl = [NSFileManager.defaultManager.currentDirectoryPath stringByAppendingPathComponent:cl];
        if ([[cl stringByStandardizingPath] isEqualToString:[f stringByStandardizingPath]]) return YES;
    }
    if (!self.window.isVisible) { opt.gamePath = f.UTF8String; return YES; }
    return [self openGame:f];
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)a { return YES; }
- (void)applicationWillTerminate:(NSNotification*)n { if (rt) rt->Stop(); }
@end

namespace durendal {
int RunGui(Options opt) {
    @autoreleasepool {
        NSApplication* app = NSApplication.sharedApplication;
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        DRController* c = [[DRController alloc] initWithOptions:opt];
        app.delegate = c;
        [app run];
    }
    return 0;
}
}

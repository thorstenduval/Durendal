// Self-test applet: exercises BREW interfaces that Bowling does not use.
// Draws a green bar per passing check and a red bar per failing one.
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8; typedef int i32; typedef short i16;
typedef struct { void* fn[64]; } Vt;
typedef struct { Vt* vt; } Obj;
typedef struct { void* fn[48]; } HelperVt;
extern int AEEMod_Load(Obj* shell, void* res, Obj** pm);
#define HELPER (*(((HelperVt**)AEEMod_Load) - 1))
#define CALL(o, idx, T) ((T)((o)->vt->fn[idx]))
#define MALLOC(n) ((void*(*)(u32))HELPER->fn[26])(n)
#define MEMSET(p,c,n) ((void*(*)(void*,int,u32))HELPER->fn[1])(p,c,n)
#define MEMCMP(a,b,n) ((int(*)(const void*,const void*,u32))HELPER->fn[43])(a,b,n)
#define STRCPY(d,s) ((char*(*)(char*,const char*))HELPER->fn[2])(d,s)
#define CLSID_DISPLAY 0x01001001
#define CLSID_FILEMGR 0x01001003
#define CLSID_DBMGR   0x01001008
#define CLSID_GRAPHICS 0x01002001
#define RGB(r,g,b) ((u32)(r)<<8|(u32)(g)<<16|(u32)(b)<<24)
// IShell: CreateInstance = 2 ; IDisplay: DrawRect=5 Update=7 ; IGraphics: SetColor=4 SetFillColor=8 SetFillMode=6 DrawCircle=23 DrawLine=21 DrawRect=22 DrawPie=25 DrawTriangle=27
static Obj* g_shell; static Obj* g_disp; static int g_slot;
static void mark(int ok) {
    struct { i16 x, y, dx, dy; } r = { 2 + g_slot * 9, 150, 8, 8 };
    CALL(g_disp, 5, void(*)(Obj*, void*, u32, u32, u32))(g_disp, &r, 0xFFFFFFFF, ok ? RGB(0,200,0) : RGB(220,0,0), 2);
    g_slot++;
}
static int handle(Obj* app, u32 evt, u16 w, u32 dw) {
    if (evt != 0) return 0;
    Obj* ds = 0; CALL(g_shell, 2, int(*)(Obj*, u32, Obj**))(g_shell, CLSID_DISPLAY, &ds); g_disp = ds;
    CALL(g_disp, 5, void(*)(Obj*, void*, u32, u32, u32))(g_disp, 0, 0xFFFFFFFF, RGB(255,255,255), 2);
    // --- IGraphics ---
    Obj* g = 0; int rc = CALL(g_shell, 2, int(*)(Obj*, u32, Obj**))(g_shell, CLSID_GRAPHICS, &g); mark(rc == 0 && g);
    if (g) {
        CALL(g, 4, u32(*)(Obj*, u8, u8, u8, u8))(g, 0, 0, 255, 255);
        CALL(g, 8, u32(*)(Obj*, u8, u8, u8, u8))(g, 255, 200, 0, 255);
        CALL(g, 6, int(*)(Obj*, int))(g, 1);
        struct { i16 cx, cy, r; } c = { 30, 30, 20 };
        mark(CALL(g, 23, int(*)(Obj*, void*))(g, &c) == 0);
        struct { i16 x0, y0, x1, y1; } l = { 0, 0, 119, 60 };
        mark(CALL(g, 21, int(*)(Obj*, void*))(g, &l) == 0);
        struct { i16 x0, y0, x1, y1, x2, y2; } t = { 70, 70, 110, 70, 90, 100 };
        mark(CALL(g, 27, int(*)(Obj*, void*))(g, &t) == 0);
        struct { i16 cx, cy, r, s, a; } p = { 85, 35, 20, 0, 270 };
        mark(CALL(g, 25, int(*)(Obj*, void*))(g, &p) == 0);
    }
    // --- IDBMgr ---
    Obj* mgr = 0; rc = CALL(g_shell, 2, int(*)(Obj*, u32, Obj**))(g_shell, CLSID_DBMGR, &mgr); mark(rc == 0 && mgr);
    if (mgr) {
        Obj* db = CALL(mgr, 2, Obj*(*)(Obj*, const char*, int, u32, u16))(mgr, "scores.db", 1, 0, 0);
        mark(db != 0);
        if (db) {
            u32 before = CALL(db, 2, u16(*)(Obj*))(db);
            struct { u32 type, name; u16 len; u16 pad; void* buf; } f[2];
            u32 score = 0xC0FFEE; char name[8]; STRCPY(name, "ABC");
            f[0].type = 3; f[0].name = 1; f[0].len = 4; f[0].buf = &score;
            f[1].type = 4; f[1].name = 2; f[1].len = 4; f[1].buf = name;
            Obj* rec = CALL(db, 6, Obj*(*)(Obj*, void*, int))(db, f, 2);
            mark(rec != 0);
            mark(CALL(db, 2, u16(*)(Obj*))(db) == before + 1);
            CALL(db, 3, void(*)(Obj*))(db);
            Obj* r2 = CALL(db, 4, Obj*(*)(Obj*))(db);
            u32 back = 0; u32 ty = 0, nm = 0; u16 ln = 0;
            u8* data = r2 ? CALL(r2, 7, u8*(*)(Obj*, u32*, u32*, u16*))(r2, &nm, &ty, &ln) : 0;
            mark(data && ln == 4 && MEMCMP(data, &score, 4) == 0 && nm == 1);
        }
    }
    // --- IFileMgr write/read ---
    Obj* fm = 0; CALL(g_shell, 2, int(*)(Obj*, u32, Obj**))(g_shell, CLSID_FILEMGR, &fm);
    if (fm) {
        Obj* f = CALL(fm, 2, Obj*(*)(Obj*, const char*, int))(fm, "test.txt", 4);   // _OFM_CREATE
        mark(f != 0);
        if (f) {
            CALL(f, 5, u32(*)(Obj*, const void*, u32))(f, "hello", 5);               // Write
            CALL(f, 7, int(*)(Obj*, int, i32))(f, 0, 0);                              // Seek start
            char buf[8]; MEMSET(buf, 0, 8);
            u32 n = CALL(f, 3, u32(*)(Obj*, void*, u32))(f, buf, 5);
            mark(n == 5 && MEMCMP(buf, "hello", 5) == 0);
            CALL(f, 1, u32(*)(Obj*))(f);
        }
    }
    // --- IDISPLAY_BitBlt native bitmap (16bpp RGB565, 8x8 solid blue) ---
    static u16 px[64]; for (int i = 0; i < 64; i++) px[i] = 0x001F;
    struct { u16 w, h, bpp, pitch; void* p; } bm = { 8, 8, 16, 16, px };
    CALL(g_disp, 6, void(*)(Obj*, int, int, int, int, void*, int, int, int))(g_disp, 100, 140, 8, 8, &bm, 0, 0, 2);
    CALL(g_disp, 7, void(*)(Obj*, int))(g_disp, 1);   // Update
    return 1;
}
static u32 nop(Obj* o) { return 1; }
static int create(Obj* mod, Obj* shell, u32 cls, Obj** out) {
    static Vt avt; static Obj app; avt.fn[0] = nop; avt.fn[1] = nop; avt.fn[2] = handle; app.vt = &avt; *out = &app; return 0;
}
__attribute__((section(".text.start"))) int AEEMod_Load(Obj* shell, void* res, Obj** pm) {
    static Vt mvt; static Obj mod; g_shell = shell;
    mvt.fn[0] = nop; mvt.fn[1] = nop; mvt.fn[2] = create; mvt.fn[3] = nop; mod.vt = &mvt; *pm = &mod; return 0;
}

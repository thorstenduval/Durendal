// Control test applet: IMenuCtl, IStatic, ITextCtl. Each passing check draws a green square (red = fail).
// Slots (see src/Brew/Vtables.inc): IBase=0,1; IControl HandleEvent=2 Redraw=3 SetActive=4 ... Reset=10;
// IMenuCtl SetTitle=11 AddItem=12 GetItemCount=25 GetSel=18; IStatic SetText=11; ITextCtl SetText=12 GetText=13 SetMaxSize=16
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8; typedef int i32; typedef short i16;
typedef struct { void* fn[64]; } Vt;
typedef struct { Vt* vt; } Obj;
#define CALL(o, idx, T) ((T)((o)->vt->fn[idx]))
#define CLSID_DISPLAY 0x01001001
#define CLSID_MENU 0x01003100
#define CLSID_STATIC 0x0100110A
#define CLSID_TEXT 0x01003009
#define RGB(r,g,b) ((u32)(r)<<8|(u32)(g)<<16|(u32)(b)<<24)
extern int AEEMod_Load(Obj* shell, void* res, Obj** pm);
static Obj* g_shell; static Obj* g_disp; static int g_slot; static Obj* g_menu; static Obj* g_text;
static u16 W_TITLE[] = {'M','e','n','u',0}, W_A[] = {'A','l','p','h','a',0}, W_B[] = {'B','e','t','a',0}, W_C[] = {'G','a','m','m','a',0};
static u16 W_ST[] = {'S','t','a','t','i','c',0}, W_BODY[] = {'H','e','l','l','o',' ','w','o','r','l','d',' ','t','h','i','s',' ','i','s',' ','a',' ','l','o','n','g',' ','l','i','n','e',0};
static void mark(int ok) {
    struct { i16 x, y, dx, dy; } r = { 2 + g_slot * 9, 150, 8, 8 };
    CALL(g_disp, 5, void(*)(Obj*, void*, u32, u32, u32))(g_disp, &r, 0xFFFFFFFF, ok ? RGB(0,200,0) : RGB(220,0,0), 2);
    CALL(g_disp, 7, void(*)(Obj*, int))(g_disp, 1);
    g_slot++;
}
static int u16eq(const u16* a, const char* b) { while (*a && *b) { if (*a != (u16)*b) return 0; a++; b++; } return *a == 0 && *b == 0; }
static Obj* create(u32 cls) { Obj* o = 0; CALL(g_shell, 2, int(*)(Obj*, u32, Obj**))(g_shell, cls, &o); return o; }
static int handle(Obj* app, u32 evt, u16 w, u32 dw) {
    if (evt == 0) {
        g_disp = create(CLSID_DISPLAY);
        g_menu = create(CLSID_MENU); mark(g_menu != 0);
        CALL(g_menu, 11, int(*)(Obj*, const char*, u16, u16*))(g_menu, 0, 0, W_TITLE);
        CALL(g_menu, 12, int(*)(Obj*, const char*, u16, u16, u16*, u32))(g_menu, 0, 0, 101, W_A, 11);
        CALL(g_menu, 12, int(*)(Obj*, const char*, u16, u16, u16*, u32))(g_menu, 0, 0, 102, W_B, 22);
        CALL(g_menu, 12, int(*)(Obj*, const char*, u16, u16, u16*, u32))(g_menu, 0, 0, 103, W_C, 33);
        mark(CALL(g_menu, 25, int(*)(Obj*))(g_menu) == 3);
        CALL(g_menu, 4, void(*)(Obj*, int))(g_menu, 1);
        CALL(g_menu, 3, int(*)(Obj*))(g_menu);
        return 1;
    }
    if (evt == 0x200) {   // EVT_COMMAND from the menu: 102 => static text, 103 => text entry
        mark(dw == (u32)g_menu);
        if (w == 102) {
            Obj* st = create(CLSID_STATIC); mark(st != 0);
            CALL(st, 11, int(*)(Obj*, u16*, u16*, u32, u32))(st, W_ST, W_BODY, 0x8001, 0x8000);
            CALL(st, 3, int(*)(Obj*))(st);
        } else if (w == 103) {
            g_text = create(CLSID_TEXT); mark(g_text != 0);
            CALL(g_text, 16, void(*)(Obj*, u16))(g_text, 8);
            CALL(g_text, 4, void(*)(Obj*, int))(g_text, 1);
        }
        return 1;
    }
    if (evt == 0x100) {   // EVT_KEY
        if (g_text) {
            if (CALL(g_text, 2, int(*)(Obj*, u32, u16, u32))(g_text, evt, w, dw)) return 1;
            if (w == 0xE035) {   // SELECT is not consumed by a single-line text control
                u16 buf[16]; CALL(g_text, 13, int(*)(Obj*, u16*, int))(g_text, buf, 16);
                mark(u16eq(buf, "Ad"));
            }
            return 1;
        }
        return CALL(g_menu, 2, int(*)(Obj*, u32, u16, u32))(g_menu, evt, w, dw);
    }
    return 0;
}
static u32 nop(Obj* o) { return 1; }
static int create_app(Obj* mod, Obj* shell, u32 cls, Obj** out) {
    static Vt avt; static Obj app; avt.fn[0] = nop; avt.fn[1] = nop; avt.fn[2] = handle; app.vt = &avt; *out = &app; return 0;
}
__attribute__((section(".text.start"))) int AEEMod_Load(Obj* shell, void* res, Obj** pm) {
    static Vt mvt; static Obj mod; g_shell = shell;
    mvt.fn[0] = nop; mvt.fn[1] = nop; mvt.fn[2] = create_app; mvt.fn[3] = nop; mod.vt = &mvt; *pm = &mod; return 0;
}

/* DirectInput: the game takes the mouse in exclusive mode, which on Windows 11 freezes the system cursor the game
   reads its position from. We always make it non-exclusive; present.c keeps the cursor inside the picture.
   The keyboard can be remapped: [keys] in BossRallyRevived.ini says which physical keys produce which game key. */
#define CINTERFACE
#define DIRECTINPUT_VERSION 0x0500
#include <windows.h>
#include <dinput.h>
#include <stdlib.h>
#include <string.h>
#include "log.h"
#include "present.h"

static BOOL g_exclusive_mouse;

static HRESULT (WINAPI *real_DirectInputCreateA)(HINSTANCE, DWORD, IDirectInputA **, IUnknown *);
static HRESULT (WINAPI *real_CreateDevice)(IDirectInputA *, REFGUID, IDirectInputDeviceA **, IUnknown *);
static HRESULT (WINAPI *real_SetCooperativeLevel)(IDirectInputDeviceA *, HWND, DWORD);
static HRESULT (WINAPI *real_GetDeviceState)(IDirectInputDeviceA *, DWORD, void *);
static HRESULT (WINAPI *real_GetDeviceData)(IDirectInputDeviceA *, DWORD, DIDEVICEOBJECTDATA *, DWORD *, DWORD);

/* ---- keyboard remapping ---- */

static BYTE g_map[256];                 /* physical scan code -> game scan code, 0 = unchanged */
static BOOL g_remap;
static IDirectInputDeviceA *g_keyboards[4];

static const struct { const char *name; BYTE dik; } key_names[] = {
    { "Esc", DIK_ESCAPE }, { "1", DIK_1 }, { "2", DIK_2 }, { "3", DIK_3 }, { "4", DIK_4 }, { "5", DIK_5 },
    { "6", DIK_6 }, { "7", DIK_7 }, { "8", DIK_8 }, { "9", DIK_9 }, { "0", DIK_0 }, { "Minus", DIK_MINUS },
    { "Equals", DIK_EQUALS }, { "Backspace", DIK_BACK }, { "Tab", DIK_TAB }, { "Q", DIK_Q }, { "W", DIK_W },
    { "E", DIK_E }, { "R", DIK_R }, { "T", DIK_T }, { "Y", DIK_Y }, { "U", DIK_U }, { "I", DIK_I }, { "O", DIK_O },
    { "P", DIK_P }, { "LBracket", DIK_LBRACKET }, { "RBracket", DIK_RBRACKET }, { "Enter", DIK_RETURN },
    { "LCtrl", DIK_LCONTROL }, { "A", DIK_A }, { "S", DIK_S }, { "D", DIK_D }, { "F", DIK_F }, { "G", DIK_G },
    { "H", DIK_H }, { "J", DIK_J }, { "K", DIK_K }, { "L", DIK_L }, { "Semicolon", DIK_SEMICOLON },
    { "Apostrophe", DIK_APOSTROPHE }, { "Grave", DIK_GRAVE }, { "LShift", DIK_LSHIFT }, { "Backslash", DIK_BACKSLASH },
    { "Z", DIK_Z }, { "X", DIK_X }, { "C", DIK_C }, { "V", DIK_V }, { "B", DIK_B }, { "N", DIK_N }, { "M", DIK_M },
    { "Comma", DIK_COMMA }, { "Period", DIK_PERIOD }, { "Slash", DIK_SLASH }, { "RShift", DIK_RSHIFT },
    { "NumpadStar", DIK_MULTIPLY }, { "LAlt", DIK_LMENU }, { "Space", DIK_SPACE }, { "CapsLock", DIK_CAPITAL },
    { "F1", DIK_F1 }, { "F2", DIK_F2 }, { "F3", DIK_F3 }, { "F4", DIK_F4 }, { "F5", DIK_F5 }, { "F6", DIK_F6 },
    { "F7", DIK_F7 }, { "F8", DIK_F8 }, { "F9", DIK_F9 }, { "F10", DIK_F10 }, { "F11", DIK_F11 }, { "F12", DIK_F12 },
    { "Numpad7", DIK_NUMPAD7 }, { "Numpad8", DIK_NUMPAD8 }, { "Numpad9", DIK_NUMPAD9 }, { "NumpadMinus", DIK_SUBTRACT },
    { "Numpad4", DIK_NUMPAD4 }, { "Numpad5", DIK_NUMPAD5 }, { "Numpad6", DIK_NUMPAD6 }, { "NumpadPlus", DIK_ADD },
    { "Numpad1", DIK_NUMPAD1 }, { "Numpad2", DIK_NUMPAD2 }, { "Numpad3", DIK_NUMPAD3 }, { "Numpad0", DIK_NUMPAD0 },
    { "NumpadPeriod", DIK_DECIMAL }, { "OEM102", DIK_OEM_102 }, { "NumpadEnter", DIK_NUMPADENTER },
    { "RCtrl", DIK_RCONTROL }, { "NumpadSlash", DIK_DIVIDE }, { "RAlt", DIK_RMENU }, { "Home", DIK_HOME },
    { "Up", DIK_UP }, { "PageUp", DIK_PRIOR }, { "Left", DIK_LEFT }, { "Right", DIK_RIGHT }, { "End", DIK_END },
    { "Down", DIK_DOWN }, { "PageDown", DIK_NEXT }, { "Insert", DIK_INSERT }, { "Delete", DIK_DELETE },
};

static BYTE key_code(const char *name)
{
    char n[32];
    while (*name == ' ' || *name == '\t') name++;
    lstrcpynA(n, name, sizeof n);
    for (char *e = n + lstrlenA(n); e > n && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = 0;
    if (!n[0]) return 0;
    if (n[0] == '0' && (n[1] == 'x' || n[1] == 'X')) return (BYTE)strtoul(n, NULL, 16);
    for (int i = 0; i < ARRAYSIZE(key_names); i++)
        if (!lstrcmpiA(n, key_names[i].name)) return key_names[i].dik;
    log_line("keys: unknown key name \"%s\"", n);
    return 0;
}

/* Lines "GameKey = YourKey[, YourKey...]". */
static void load_keymap(const char *ini)
{
    static char sec[8192];
    DWORD n = GetPrivateProfileSectionA("keys", sec, sizeof sec, ini);
    for (char *line = sec; n && *line; line += lstrlenA(line) + 1) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        BYTE game = key_code(line);
        if (!game) continue;
        char *ctx = NULL;
        for (char *k = strtok_s(eq + 1, ",", &ctx); k; k = strtok_s(NULL, ",", &ctx)) {
            BYTE phys = key_code(k);
            if (!phys) continue;
            g_map[phys] = game;
            g_remap = TRUE;
        }
    }
    int count = 0;
    for (int i = 0; i < 256; i++) count += g_map[i] != 0;
    log_line("keys: %d physical keys remapped", count);
}

/* ---- tests: scripted keys and mouse ----
   BRW_TEST_KEYS="4:Down 5:Down 7:Enter 30:Up+3000 40:LAlt~F4 50:MouseTo=320,240 51:Click" (seconds since start :
   key names as in [keys], ~ joins keys pressed together, +ms holds them, default 150; MouseTo moves the game's
   pointer to a 640x480 position, pushing it into the top left corner first; Click presses the left button). The
   game then sees only these, never the real keyboard and mouse, so tests send nothing to the other windows and the
   user's typing does not reach the game. */
typedef struct { DWORD at, until; BYTE keys[4]; short x, y; BYTE kind; } TestKey;
enum { TEST_KEY, TEST_MOVE, TEST_CLICK };
static TestKey g_test[128];
static int g_ntest = -1;                /* -1: not read yet; 0: no test keys */
static int g_next_move;                 /* the first MouseTo not done yet */
static int g_move_step;                 /* 0: push into the corner; 1: move by x, y */

static void load_test_keys(void)
{
    char buf[2048], *ctx = NULL;
    g_ntest = 0;
    if (!GetEnvironmentVariableA("BRW_TEST_KEYS", buf, sizeof buf)) return;
    for (char *tok = strtok_s(buf, " ", &ctx); tok && g_ntest < ARRAYSIZE(g_test); tok = strtok_s(NULL, " ", &ctx)) {
        char *colon = strchr(tok, ':');
        if (!colon) continue;
        *colon = 0;
        TestKey *t = &g_test[g_ntest];
        t->at = (DWORD)(atof(tok) * 1000);
        char *what = colon + 1;
        if (!_strnicmp(what, "MouseTo=", 8)) {
            t->kind = TEST_MOVE;
            t->x = (short)atoi(what + 8);
            char *comma = strchr(what, ',');
            t->y = comma ? (short)atoi(comma + 1) : 0;
            g_ntest++;
            continue;
        }
        char *plus = strchr(what, '+');
        t->until = t->at + (plus ? (DWORD)atoi(plus + 1) : 150);
        if (plus) *plus = 0;
        if (!lstrcmpiA(what, "Click")) {
            t->kind = TEST_CLICK;
            g_ntest++;
            continue;
        }
        int n = 0;
        char *kctx = NULL;
        for (char *k = strtok_s(what, "~", &kctx); k && n < 4; k = strtok_s(NULL, "~", &kctx))
            if ((t->keys[n] = key_code(k)) != 0) n++;
        if (n) g_ntest++;
    }
    log_line("tests: %d scripted inputs, the real keyboard and mouse are ignored", g_ntest);
}

/* TRUE in tests; then fills state (if given) with the scripted keys down now */
static BOOL test_keys(BYTE *state)
{
    if (g_ntest < 0) load_test_keys();
    if (!g_ntest) return FALSE;
    if (!state) return TRUE;
    ZeroMemory(state, 256);
    DWORD now = log_ms();
    for (int i = 0; i < g_ntest; i++)
        if (g_test[i].kind == TEST_KEY && now >= g_test[i].at && now < g_test[i].until)
            for (int k = 0; k < 4 && g_test[i].keys[k]; k++) state[g_test[i].keys[k]] = 0x80;
    return TRUE;
}

/* the scripted mouse: relative motion for this read and the left button */
static void test_mouse(DIMOUSESTATE *m)
{
    DWORD now = log_ms();
    while (g_next_move < g_ntest && g_test[g_next_move].kind != TEST_MOVE) g_next_move++;
    if (g_next_move < g_ntest && now >= g_test[g_next_move].at) {
        const TestKey *t = &g_test[g_next_move];
        if (g_move_step == 0) {
            m->lX = m->lY = -4000;
            g_move_step = 1;
        } else {
            m->lX = t->x;
            m->lY = t->y;
            g_move_step = 0;
            g_next_move++;
            log_line("test mouse to %d,%d", t->x, t->y);
        }
    }
    for (int i = 0; i < g_ntest; i++)
        if (g_test[i].kind == TEST_CLICK && now >= g_test[i].at && now < g_test[i].until) m->rgbButtons[0] = 0x80;
}

static BOOL is_keyboard(IDirectInputDeviceA *dev)
{
    for (int i = 0; i < ARRAYSIZE(g_keyboards); i++)
        if (g_keyboards[i] == dev) return TRUE;
    return FALSE;
}

static HRESULT WINAPI my_GetDeviceState(IDirectInputDeviceA *dev, DWORD size, void *data)
{
    HRESULT hr = real_GetDeviceState(dev, size, data);
    if (size == 256 && is_keyboard(dev) && test_keys(data)) hr = DI_OK;
    else if (!is_keyboard(dev) && data && test_keys(NULL)) {  /* tests: the mouse and joysticks stay still */
        ZeroMemory(data, size);             /* no motion, no buttons; joystick axes at 0, the centre */
        if (size == sizeof(DIMOUSESTATE) || size == sizeof(DIMOUSESTATE) + 4) test_mouse(data);  /* DIMOUSESTATE(2) */
        hr = DI_OK;
    }
    if (SUCCEEDED(hr) && size == 256 && g_log_level >= 2 && is_keyboard(dev)) {  /* tests: which keys the game sees */
        static BYTE seen[256];
        for (int i = 0; i < 256; i++) {
            BYTE down = ((BYTE *)data)[i] & 0x80;
            if (down && !seen[i]) log_line("key 0x%02x down", i);
            seen[i] = down;
        }
    }
    if (FAILED(hr) || !g_remap || size != 256 || !is_keyboard(dev)) return hr;
    BYTE in[256], *out = data;
    memcpy(in, out, 256);
    for (int i = 0; i < 256; i++) if (g_map[i]) out[i] = 0;
    for (int i = 0; i < 256; i++) if (g_map[i] && (in[i] & 0x80)) out[g_map[i]] = 0x80;
    return hr;
}

static HRESULT WINAPI my_GetDeviceData(IDirectInputDeviceA *dev, DWORD item_size, DIDEVICEOBJECTDATA *items,
                                       DWORD *count, DWORD flags)
{
    HRESULT hr = real_GetDeviceData(dev, item_size, items, count, flags);
    if (SUCCEEDED(hr) && count && test_keys(NULL)) *count = 0;  /* tests: only the scripted keys */
    if (FAILED(hr) || !g_remap || !items || !count || !is_keyboard(dev)) return hr;
    for (DWORD i = 0; i < *count; i++) {
        DIDEVICEOBJECTDATA *d = (DIDEVICEOBJECTDATA *)((BYTE *)items + i * item_size);
        if (d->dwOfs < 256 && g_map[d->dwOfs]) d->dwOfs = g_map[d->dwOfs];
    }
    return hr;
}

static void patch_slot(void **vtbl, int slot, void *repl, void **orig)
{
    if (vtbl[slot] == repl) return;
    DWORD old;
    VirtualProtect(&vtbl[slot], sizeof(void *), PAGE_READWRITE, &old);
    *orig = vtbl[slot];
    vtbl[slot] = repl;
    VirtualProtect(&vtbl[slot], sizeof(void *), old, &old);
}

static HRESULT WINAPI my_SetCooperativeLevel(IDirectInputDeviceA *dev, HWND hwnd, DWORD flags)
{
    DIDEVICEINSTANCEA di = { sizeof di };
    BOOL mouse = SUCCEEDED(dev->lpVtbl->GetDeviceInfo(dev, &di)) && GET_DIDEVICE_TYPE(di.dwDevType) == DIDEVTYPE_MOUSE;
    DWORD use = flags;
    if (mouse && (flags & DISCL_EXCLUSIVE) && !g_exclusive_mouse)
        use = (flags & ~DISCL_EXCLUSIVE) | DISCL_NONEXCLUSIVE;
    /* tests (tools/run_test.ps1): the window started by a script may not get the focus, keys must still arrive */
    if (!mouse && (use & DISCL_FOREGROUND) && GetEnvironmentVariableA("BRW_BACKGROUND_INPUT", NULL, 0))
        use = (use & ~(DISCL_FOREGROUND | DISCL_EXCLUSIVE)) | DISCL_BACKGROUND | DISCL_NONEXCLUSIVE;
    log_debug("DirectInput %s SetCooperativeLevel 0x%lx -> 0x%lx", mouse ? "mouse" : "device", flags, use);
    return real_SetCooperativeLevel(dev, hwnd, use);
}

static HRESULT WINAPI my_CreateDevice(IDirectInputA *di, REFGUID guid, IDirectInputDeviceA **out, IUnknown *outer)
{
    HRESULT hr = real_CreateDevice(di, guid, out, outer);
    if (SUCCEEDED(hr) && *out) {
        void **vtbl = (void **)(*out)->lpVtbl;
        patch_slot(vtbl, 13, my_SetCooperativeLevel, (void **)&real_SetCooperativeLevel);
        if (IsEqualGUID(guid, &GUID_SysKeyboard)) {
            for (int i = 0; i < ARRAYSIZE(g_keyboards); i++)
                if (!g_keyboards[i]) { g_keyboards[i] = *out; break; }
            patch_slot(vtbl, 9, my_GetDeviceState, (void **)&real_GetDeviceState);
            patch_slot(vtbl, 10, my_GetDeviceData, (void **)&real_GetDeviceData);
        }
    }
    return hr;
}

static HRESULT WINAPI my_DirectInputCreateA(HINSTANCE inst, DWORD version, IDirectInputA **out, IUnknown *outer)
{
    HRESULT hr = real_DirectInputCreateA(inst, version, out, outer);
    if (SUCCEEDED(hr) && *out) patch_slot((void **)(*out)->lpVtbl, 3, my_CreateDevice, (void **)&real_CreateDevice);
    return hr;
}

void input_install_hooks(HMODULE exe, BOOL exclusive_mouse, const char *ini)
{
    g_exclusive_mouse = exclusive_mouse;
    load_keymap(ini);
    hook_iat(exe, "dinput.dll", "DirectInputCreateA", my_DirectInputCreateA, (void **)&real_DirectInputCreateA);
    log_line("mouse: %s", exclusive_mouse ? "exclusive (as the game asks)" : "always shared with Windows");
}

/* Boss Rally: what the port changes in the game (BRD3D.dll), without touching the files on disk.

   - Build: BRD3D.dll of 1999-03-30 (the only release), recognized by the PE time stamp. The DLL can be relocated,
     so addresses here are offsets from its base (Ghidra's addresses minus 0x10000000).
   - Install folder: the game reads HKLM\SOFTWARE\SouthPeak Interactive\Boss Rally\Directory (set by the installer)
     for BossRally.ini and BossRally.cfg; without it, "c:\". Our registry hooks answer the game folder.
   - CD check: at the main menu the game looks for a CD-ROM drive (D: to Z:) whose volume label is "Boss Rally"
     (FUN_10045a00) and otherwise asks for the disc. That function now answers "found".
   - CD audio: cdaudio.c answers the MCI "cdaudio" device with the music files.
   - Saves: c:\RallySeason.dat, c:\RallyGhost.dat and the error log c:\RallyError.txt go to <game>\save\.
   - Window: in front with the keyboard focus. The game's window procedure holds the window at the display mode size
     (640x480) on WM_WINDOWPOSCHANGING and WM_GETMINMAXINFO, which undid the port's full-screen window at the first
     style change: those two messages go to Windows instead (the rest still to the game).
*/
#include "dd.h"
#include "game.h"
#include "present.h"
#include "cdaudio.h"
#include <mmsystem.h>

static char g_dir[MAX_PATH];            /* the game folder */

static LSTATUS (WINAPI *real_RegOpenKeyExA)(HKEY, LPCSTR, DWORD, REGSAM, PHKEY);
static LSTATUS (WINAPI *real_RegQueryValueExA)(HKEY, LPCSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);
static LSTATUS (WINAPI *real_RegCloseKey)(HKEY);
static HANDLE (WINAPI *real_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static void (WINAPI *real_OutputDebugStringA)(LPCSTR);
static HMMIO (WINAPI *real_mmioOpenA)(LPSTR, LPMMIOINFO, DWORD);
static HWND (WINAPI *real_CreateWindowExA)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);

/* ---- registry: the install folder ---- */

static const char GAME_KEY[] = "SOFTWARE\\SouthPeak Interactive\\Boss Rally";
#define FAKE_KEY ((HKEY)(ULONG_PTR)0x42520001)

static LSTATUS WINAPI my_RegOpenKeyExA(HKEY root, LPCSTR sub, DWORD opt, REGSAM sam, PHKEY out)
{
    if (root == HKEY_LOCAL_MACHINE && sub && !lstrcmpiA(sub, GAME_KEY)) {
        *out = FAKE_KEY;
        return ERROR_SUCCESS;
    }
    return real_RegOpenKeyExA(root, sub, opt, sam, out);
}

static LSTATUS WINAPI my_RegQueryValueExA(HKEY key, LPCSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data, LPDWORD size)
{
    if (key != FAKE_KEY) return real_RegQueryValueExA(key, name, reserved, type, data, size);
    if (!name || lstrcmpiA(name, "Directory")) return ERROR_FILE_NOT_FOUND;
    char value[MAX_PATH];
    wsprintfA(value, "%s\\", g_dir);
    DWORD need = lstrlenA(value) + 1;
    if (type) *type = REG_SZ;
    if (data && size && *size < need) {
        *size = need;
        return ERROR_MORE_DATA;
    }
    if (data) lstrcpyA((char *)data, value);
    if (size) *size = need;
    return ERROR_SUCCESS;
}

static LSTATUS WINAPI my_RegCloseKey(HKEY key)
{
    return key == FAKE_KEY ? ERROR_SUCCESS : real_RegCloseKey(key);
}

/* ---- files ---- */

/* "c:\RallyX" (the root of drive C:, where the game keeps its saves) -> <game>\save\RallyX */
static BOOL redirect(const char *path, char *out)
{
    if (!path || (path[0] | 0x20) != 'c' || path[1] != ':' || path[2] != '\\' || strchr(path + 3, '\\')) return FALSE;
    char dir[MAX_PATH];
    wsprintfA(dir, "%s\\save", g_dir);
    CreateDirectoryA(dir, NULL);
    wsprintfA(out, "%s\\%s", dir, path + 3);
    return TRUE;
}

static HANDLE WINAPI my_CreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                    DWORD flags, HANDLE tmpl)
{
    char real[MAX_PATH];
    const char *path = redirect(name, real) ? real : name;
    HANDLE h = real_CreateFileA(path, access, share, sa, disp, flags, tmpl);
    if (h == INVALID_HANDLE_VALUE) log_debug("open %s failed: %lu", path, GetLastError());
    else log_trace("open %s", path);
    return h;
}

/* sound effects (sfx\*.wav): only logged */
static HMMIO WINAPI my_mmioOpenA(LPSTR name, LPMMIOINFO info, DWORD flags)
{
    HMMIO h = real_mmioOpenA(name, info, flags);
    if (!h) log_debug("sound %s: cannot open", name ? name : "(memory)");
    else log_trace("sound %s", name ? name : "(memory)");
    return h;
}

static void WINAPI my_OutputDebugStringA(LPCSTR s)
{
    char buf[512];
    lstrcpynA(buf, s ? s : "", sizeof buf);
    for (char *e = buf + lstrlenA(buf); e > buf && (e[-1] == '\n' || e[-1] == '\r'); ) *--e = 0;
    log_debug("game: %s", buf);
}

/* ---- window ---- */

static void bring_to_front(HWND hwnd)
{
    HWND fg = GetForegroundWindow();
    DWORD fg_thread = fg ? GetWindowThreadProcessId(fg, NULL) : 0, me = GetCurrentThreadId();
    /* Windows lets a process take the foreground only in some cases: sharing the input state of the thread that
       has it lifts the restriction */
    BOOL attached = fg_thread && fg_thread != me && AttachThreadInput(me, fg_thread, TRUE);
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    if (attached) AttachThreadInput(me, fg_thread, FALSE);
}

static WNDPROC g_game_proc;

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_WINDOWPOSCHANGING || msg == WM_GETMINMAXINFO) return DefWindowProcA(hwnd, msg, wp, lp);
    return CallWindowProcA(g_game_proc, hwnd, msg, wp, lp);
}

static HWND WINAPI my_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h,
                                     HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    HWND hwnd = real_CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    log_debug("CreateWindowExA(ex 0x%lx, %s, style 0x%lx, %d,%d %dx%d) = %p, error %lu", ex, HIWORD(cls) ? cls : "#atom",
              style, x, y, w, h, hwnd, hwnd ? 0 : GetLastError());
    if (hwnd && !(style & WS_CHILD)) {
        if (!g_game_proc) g_game_proc = (WNDPROC)SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)window_proc);
        bring_to_front(hwnd);
    }
    return hwnd;
}

/* ---- code patches ---- */

typedef struct {
    DWORD timestamp;
    const char *name;
    DWORD cd_check;                     /* FUN_10045a00: 1 when a "Boss Rally" CD is in a drive */
} Build;

static const Build builds[] = {
    { 0x37011fcc, "BRD3D.dll of 1999-03-30", 0x45a00 },
};

static BOOL patch(BYTE *at, const void *want, const void *put, int n, const char *what)
{
    if (memcmp(at, want, n)) {
        log_line("%s: unexpected code at %p, not patched", what, at);
        return FALSE;
    }
    DWORD old;
    VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy(at, put, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return TRUE;
}

void game_init(HMODULE game, const char *dir, const char *ini)
{
    lstrcpynA(g_dir, dir, sizeof g_dir);
    BYTE *base = (BYTE *)game;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    const Build *b = NULL;
    for (int i = 0; i < ARRAYSIZE(builds); i++)
        if (builds[i].timestamp == nt->FileHeader.TimeDateStamp) b = &builds[i];
    if (b) {
        log_line("Boss Rally, %s", b->name);
        static const BYTE sub_esp[] = { 0x81, 0xec, 0x04, 0x01, 0x00, 0x00 };   /* sub esp, 0x104 */
        static const BYTE ret_1[] = { 0xb8, 0x01, 0x00, 0x00, 0x00, 0xc3 };     /* mov eax, 1; ret */
        if (patch(base + b->cd_check, sub_esp, ret_1, sizeof ret_1, "CD check")) log_line("CD check: disc always found");
    } else {
        log_line("unknown BRD3D.dll (time stamp 0x%08lx): no code patches", nt->FileHeader.TimeDateStamp);
    }

    hook_iat(game, "ADVAPI32.dll", "RegOpenKeyExA", my_RegOpenKeyExA, (void **)&real_RegOpenKeyExA);
    hook_iat(game, "ADVAPI32.dll", "RegQueryValueExA", my_RegQueryValueExA, (void **)&real_RegQueryValueExA);
    hook_iat(game, "ADVAPI32.dll", "RegCloseKey", my_RegCloseKey, (void **)&real_RegCloseKey);
    hook_iat(game, "KERNEL32.dll", "CreateFileA", my_CreateFileA, (void **)&real_CreateFileA);
    hook_iat(game, "USER32.dll", "CreateWindowExA", my_CreateWindowExA, (void **)&real_CreateWindowExA);
    hook_iat(game, "WINMM.dll", "mmioOpenA", my_mmioOpenA, (void **)&real_mmioOpenA);
    if (g_log_level >= 2)
        hook_iat(game, "KERNEL32.dll", "OutputDebugStringA", my_OutputDebugStringA, (void **)&real_OutputDebugStringA);
    cdaudio_install(game, dir, GetPrivateProfileIntA("audio", "music_volume", 100, ini));
    log_line("install folder %s\\, saves in %s\\save", g_dir, g_dir);
}

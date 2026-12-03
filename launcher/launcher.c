/* BossRally.exe: starts Boss Rally from its folder, as the original BRally.exe did, without registry or CD.

   The game is BRD3D.dll (Direct3D build); its entry point RallyMain(hInstance, hPrevInstance, command line) runs
   the whole game. BRD3D.dll imports ddraw.dll, so it loads the port's ddraw.dll from this folder; PortAttach tells
   it the game module, so it can patch it before the game starts.
   BossRally.ini (the game's own settings, written by the original video-card wizard SetVideo.exe) is created with
   the "100% Direct3D compatible" profile and CD-audio music when missing.
   intro.mpg (the disc's brally.avi, converted by tools/build.py) plays first, unless [intro] video=0 in
   BossRallyRevived.ini or BRW_NO_INTRO is set (tests). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

typedef int (__cdecl *RallyMainFn)(HINSTANCE, HINSTANCE, LPSTR);
typedef void (__cdecl *PortAttachFn)(HMODULE);

static const char DEFAULT_INI[] =
    "[Video]\r\n"
    "Driver=D3D\r\n"
    "D3DAlphaCompare=1\r\n"
    "D3DAlwaysSquareTextures=0\r\n"
    "D3DClearZBuffer=0\r\n"
    "D3DDrawCarShadow=1\r\n"
    "D3DWaitCanFlip=0\r\n"
    "D3DWaitFlipDone=0\r\n"
    "D3DInvSrcAlpha=0\r\n"
    "\r\n"
    "; Music: 0 = off, 1 = CD audio (the port plays the music files)\r\n"
    "PlayMusic=1\r\n"
    "; Sound effects: 0 = off, 1 = on\r\n"
    "PlaySFX=1\r\n"
    "; 1 = smooth the display by interpolation, 0 = less input lag\r\n"
    "Interpolate=1\r\n";

static void fail(const char *what, DWORD err)
{
    char msg[512], sys[256] = "";
    FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, err, 0, sys, sizeof sys, NULL);
    wsprintfA(msg, "%s\n\n%s (error %lu)", what, sys, err);
    MessageBoxA(NULL, msg, "Boss Rally", MB_ICONERROR);
}

/* ---- the intro film ---- */

static BOOL g_intro_done;

static LRESULT CALLBACK intro_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case MM_MCINOTIFY:
        g_intro_done = TRUE;
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE || wp == VK_RETURN || wp == VK_SPACE) g_intro_done = TRUE;
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_CLOSE:
        g_intro_done = TRUE;
        return 0;
    case WM_SETCURSOR:
        SetCursor(NULL);
        return TRUE;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

/* Shows intro.mpg on a black window over the screen (or in a window, as the game), 4:3, until it ends or a key or
   click skips it. MCI's mpegvideo device plays it with DirectShow, part of every Windows. */
static void play_intro(HINSTANCE inst, const char *dir)
{
    char ini[MAX_PATH], film[MAX_PATH], mode[32], cmd[MAX_PATH + 64];
    wsprintfA(ini, "%s\\BossRallyRevived.ini", dir);
    wsprintfA(film, "%s\\intro.mpg", dir);
    if (!GetPrivateProfileIntA("intro", "video", 1, ini) || GetEnvironmentVariableA("BRW_NO_INTRO", NULL, 0) ||
        GetFileAttributesA(film) == INVALID_FILE_ATTRIBUTES)
        return;
    GetPrivateProfileStringA("display", "mode", "fullscreen", mode, sizeof mode, ini);
    BOOL windowed = !lstrcmpiA(mode, "window");

    WNDCLASSA wc = { .lpfnWndProc = intro_proc, .hInstance = inst, .hbrBackground = GetStockObject(BLACK_BRUSH),
                     .lpszClassName = "BossRallyIntro", .hIcon = LoadIconA(inst, MAKEINTRESOURCEA(1)) };
    RegisterClassA(&wc);
    MONITORINFO mi = { sizeof mi };
    GetMonitorInfoA(MonitorFromPoint((POINT){ 0, 0 }, MONITOR_DEFAULTTOPRIMARY), &mi);
    RECT r = windowed ? mi.rcWork : mi.rcMonitor;
    int w = r.right - r.left, h = r.bottom - r.top;
    if (windowed) {                     /* 640x480 times the largest whole number that fits, as the game window */
        int k = max(1, min((w - 40) / 640, (h - 80) / 480));
        RECT c = { 0, 0, 640 * k, 480 * k };
        AdjustWindowRect(&c, WS_OVERLAPPEDWINDOW, FALSE);
        r.left += (w - (c.right - c.left)) / 2;
        r.top += (h - (c.bottom - c.top)) / 2;
        w = c.right - c.left;
        h = c.bottom - c.top;
    }
    DWORD ex = GetPrivateProfileIntA("display", "topmost", 1, ini) ? WS_EX_TOPMOST : 0;  /* as the game window */
    HWND hwnd = CreateWindowExA(ex, wc.lpszClassName, "Boss Rally", windowed ? WS_OVERLAPPEDWINDOW : WS_POPUP,
                                r.left, r.top, w, h, NULL, NULL, inst, NULL);
    if (!hwnd) return;
    ShowWindow(hwnd, SW_SHOW);
    /* Windows gives the foreground to a process only in some cases: sharing the input state of the thread that has
       it lifts the restriction, so the keys that skip the film come here */
    HWND fg = GetForegroundWindow();
    DWORD fg_thread = fg ? GetWindowThreadProcessId(fg, NULL) : 0, me = GetCurrentThreadId();
    BOOL attached = fg_thread && fg_thread != me && AttachThreadInput(me, fg_thread, TRUE);
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    if (attached) AttachThreadInput(me, fg_thread, FALSE);
    UpdateWindow(hwnd);

    wsprintfA(cmd, "open \"%s\" type mpegvideo alias intro", film);
    if (mciSendStringA(cmd, NULL, 0, NULL) == 0) {
        RECT c;
        GetClientRect(hwnd, &c);
        int vw = c.right, vh = c.right * 3 / 4;
        if (vh > c.bottom) {
            vh = c.bottom;
            vw = c.bottom * 4 / 3;
        }
        wsprintfA(cmd, "window intro handle %lu", (DWORD)(ULONG_PTR)hwnd);
        mciSendStringA(cmd, NULL, 0, NULL);
        wsprintfA(cmd, "put intro destination at %d %d %d %d", (c.right - vw) / 2, (c.bottom - vh) / 2, vw, vh);
        mciSendStringA(cmd, NULL, 0, NULL);
        if (mciSendStringA("play intro notify", NULL, 0, hwnd) == 0) {
            MSG m;
            while (!g_intro_done && GetMessageA(&m, NULL, 0, 0) > 0) {
                TranslateMessage(&m);
                DispatchMessageA(&m);
            }
        }
        mciSendStringA("close intro", NULL, 0, NULL);
    }
    DestroyWindow(hwnd);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    char dir[MAX_PATH], path[MAX_PATH];
    GetModuleFileNameA(NULL, dir, MAX_PATH);
    char *slash = dir + lstrlenA(dir);
    while (slash > dir && *slash != '\\') slash--;
    *slash = 0;
    SetCurrentDirectoryA(dir);
    /* DLLs come from this folder or the system, never from the current directory of someone else */
    SetDllDirectoryA(dir);

    wsprintfA(path, "%s\\BossRally.ini", dir);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
        HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
        DWORD n;
        if (f != INVALID_HANDLE_VALUE) {
            WriteFile(f, DEFAULT_INI, sizeof DEFAULT_INI - 1, &n, NULL);
            CloseHandle(f);
        }
    }

    play_intro(inst, dir);

    wsprintfA(path, "%s\\BRD3D.dll", dir);
    HMODULE game = LoadLibraryA(path);
    if (!game) {
        fail("Cannot load BRD3D.dll, the game. Is the game folder complete?", GetLastError());
        return 1;
    }
    char ours[MAX_PATH] = "";
    HMODULE dd = GetModuleHandleA("ddraw.dll");
    PortAttachFn attach = dd ? (PortAttachFn)GetProcAddress(dd, "PortAttach") : NULL;
    if (!attach) {
        if (dd) GetModuleFileNameA(dd, ours, MAX_PATH);
        char msg[600];
        wsprintfA(msg, "The port's ddraw.dll is missing from %s (loaded: %s).", dir, ours[0] ? ours : "none");
        MessageBoxA(NULL, msg, "Boss Rally", MB_ICONERROR);
        return 1;
    }
    RallyMainFn rally_main = (RallyMainFn)GetProcAddress(game, "RallyMain");
    if (!rally_main) {
        fail("BRD3D.dll has no RallyMain: not the Boss Rally game DLL.", GetLastError());
        return 1;
    }
    attach(game);
    return rally_main(inst, NULL, cmd);
}

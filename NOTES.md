# Boss Rally: how the game and the port work

## The disc

`Boss Rally.bin/.cue`: a mixed-mode CD. Track 1 is the data track (ISO 9660 in MODE1/2352 sectors, with Joliet
names: the primary volume only has 8.3 upper-case names), tracks 2-13 are the music as CD audio (45:22 in all).
`tools/build.py` reads the image directly: no mounting, no installer.

| File | What it is |
| --- | --- |
| `BRally.exe` | the original launcher: loads `BRD3D.dll` or `BRGlide.dll` (from `BossRally.ini` `[Video] Driver`) and calls `RallyMain` |
| `BRD3D.dll` | the game, Direct3D build (1999-03-30, PE time stamp `0x37011fcc`, base `0x10000000`, relocatable) |
| `BRGlide.dll` | the same game for 3dfx Glide: not used |
| `BRString.dll` | the game's strings (string table resources) |
| `SetVideo.exe` | the video card wizard that writes `BossRally.ini` |
| `BossRally.pod`, `cars\`, `tracks\`, `cargfx\`, `images\`, `paint\`, `sfx\` | the game data |
| `RallyIntro1/2.dat`, `RallyCredits.dat`, `RallyOutro.dat` | in-engine replays (attract mode, credits) |
| `brally.avi` | the intro film, Indeo 5 video 560x420 at 15 fps, 8-bit 11 kHz sound, 35 s: nothing on the disc plays it |
| `Boot.exe` | autorun menu (install, DirectX 6, DirectX Media, display wizard) |

`BossRally.exe` in the root of the disc carries remnants of the CIH virus in the slack of its `.rdata` section (the
entry point is clean, the code is never reached). The port does not use or ship it.

## The game

`RallyMain(hInstance, hPrevInstance, cmdline)` (cdecl) runs everything. The game is a PC version of the N64 code: the
menus read an N64-style controller struct built from DirectInput every frame.

- **Install folder:** `HKLM\SOFTWARE\SouthPeak Interactive\Boss Rally\Directory`, for `BossRally.ini` and
  `BossRally.cfg`. Without it the game uses `c:\`.
- **CD check:** at the main menu `FUN_10045a00` looks for a CD-ROM drive (D: to Z:) labelled "Boss Rally".
- **Saves:** `AutoSave.brf` and `BossRally.cfg` in the install folder; `c:\RallySeason.dat`, `c:\RallyGhost.dat`,
  `c:\RallyError.txt` in the root of C:.
- **Video:** DirectDraw 2 (`DirectDrawCreate`, then `QueryInterface` for `IDirectDraw2`), exclusive full screen at
  640x480x16, a complex flip chain, Direct3D 2 (`IDirect3D2`, `IDirect3DDevice2`, execute-less DrawPrimitive). It
  asks for `IDirectDrawSurface4` only to tell if DirectX 6 is installed.
- **Window:** the window procedure (`LAB_10079ca0`) holds the window at the display mode size on
  `WM_WINDOWPOSCHANGING` (`FUN_1007a590`) and `WM_GETMINMAXINFO` (`FUN_1007a300`).
- **Timing:** `FUN_10075020` is a millisecond clock from `QueryPerformanceCounter`. The simulation runs at 30 Hz;
  with `Interpolate=1` the frames in between are interpolated, so the frame rate is limited only by Flip.
- **Input:** DirectInput 5: keyboard (`GetDeviceState`, 256 bytes, double-buffered for edge detection), mouse
  (`DIMOUSESTATE`, exclusive + foreground), joysticks. `FUN_100773f0` turns them into action bits. The key table
  (`0x100b4098`, 28 actions x 3 DirectInput codes) and the action names (`BRString.dll` strings 202-222) give the
  defaults listed in the README. `F` (VK) and `P` (VK) toggles and F5-F10 are read with `GetAsyncKeyState` / the key
  state directly; F11/F12 change the CD track.
- **Menus:** driven by the mouse pointer (the ReadMe asks for a mouse); the pointer starts in the centre, over
  QUIT. Menu key repeat is counted in frames.
- **Music:** MCI `cdaudio`: opens the device, sets TMSF time format, plays "from track n to track 13" with notify,
  uses `status` for the number of tracks, lengths and position. Taunts and effects are WAV files read with
  `mmioOpenA` and played with DirectSound (`CoCreateInstance(CLSID_DirectSound)`). The 3D sound library of Extreme
  Audio Reality (`earias.dll` / `earpds.dll`) is loaded only if present; it is not, and it is not needed.
- **Multiplayer:** DirectPlay (`dplayx.dll`), an optional Windows feature on Windows 10/11.

## The port

### Launcher (`launcher/launcher.c`, `BossRally.exe`)

Does what `BRally.exe` did, for the Direct3D build only: loads `BRD3D.dll` from its folder, calls the port's
exported `PortAttach(game module)` so the patches are in place before the game starts, then `RallyMain`. It writes
a default `BossRally.ini` (the wizard's "100% Direct3D compatible" profile, music on) when missing, and first plays
`intro.mpg` through MCI `mpegvideo` (DirectShow) in a black full-screen window, 4:3.

### ddraw.dll (`wrapper/src`)

Started from the A Bug's Life port: DirectDraw + Direct3D 5 written from scratch, the 3D drawn by Direct3D 11 (or a
software rasterizer) at `render_scale` times 640x480, the 2D kept at 640x480 and scaled into a borderless
full-screen window.

- `dd_main.c`: exports, `PortAttach`, the watchdog and crash log. Before `PortAttach` DirectDraw calls go to the
  system's `ddraw.dll`: DirectShow's video renderer loads `ddraw.dll` from the game folder too while the intro
  plays, and hung with ours. After it every call gets ours, whatever module passes it on: on the first run from a
  new folder Windows' compatibility engine calls `DirectDrawCreate` for the game (`apphelp.dll`), so telling the
  game apart by return address sent the game to the system DirectDraw and hung it.
- `game.c`: registry answers (the install folder is the game folder), `c:\X` file redirect to `save\X`, the CD check
  patched to `mov eax, 1; ret` (same length, original bytes checked first, per PE time stamp), the window procedure
  subclassed so `WM_WINDOWPOSCHANGING` / `WM_GETMINMAXINFO` go to `DefWindowProc`.
- `cdaudio.c`: the MCI `cdaudio` device emulated over `music\trackNN.ogg` (stb_vorbis, waveOut). Track 1 is the
  data track; positions in CD frames (75 per second). "To track 13" in TMSF means to the end of the disc: taken
  literally it played an empty range and looped on the same notify.
- `surface.c` `pace_frames`: Flip waits for the next frame with a high-resolution waitable timer. `Sleep` at the
  default timer resolution often waited two 15.6 ms ticks, which held the game at about 43 frames a second. Frames
  with 3D run at the monitor refresh rate (or `max_fps`); frames without 3D draws (the menus) at 60 at most, because
  menu key repeat counts frames.
- `input.c`: the mouse made non-exclusive (exclusive freezes the cursor on Windows 11), `[keys]` remapping, and
  for tests `BRW_TEST_KEYS` scripted keys and mouse (the game then ignores the real keyboard and mouse).

## Tests

`tools/run_test.ps1` with `-Keys` (keys, `MouseTo=x,y`, `Click`) and `-FrameShots`. The frames saved by
`BRW_SHOTS` are the game's own picture: check full screen and window placement with a desktop capture as well.

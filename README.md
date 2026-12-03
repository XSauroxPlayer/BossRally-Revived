# Boss Rally Revived

*[Leggi in italiano](README.it.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![A Quick Race on Coastline at 1920x1440](docs/screenshot.png)

**Boss Rally** (Boss Game Studios / SouthPeak Interactive, 1999) running on Windows 10 and 11. The game was made for
DirectDraw and Direct3D 5 on Windows 95/98, with its music played from the CD. This project gives it a new
`ddraw.dll`: DirectDraw and Direct3D 5, written from scratch, that draws the game's 3D with Direct3D 11 at the
resolution of your monitor, and plays the CD music from files.

The original game DLL is unchanged. The fix is a DLL next to it, a small launcher that replaces the original
`BRally.exe`, and a settings file.

## Play

1. Download `BossRally-Revived.zip` from the [Releases](../../releases) page and unzip it.
2. Run `Boss Rally\BossRally.exe`.

You don't need to install anything, mount an image or have the CD. The intro film plays first (Esc, Enter, Space or a
click skips it), then the game runs in a borderless full-screen window, scaled to your monitor with its original 4:3
shape. The menus are used with the mouse, as in the original.

Default race keys (they can be changed in Options > Input Options > Configure):

| Key | Action |
| --- | --- |
| Arrows | steer, accelerate; Down = reverse |
| Ctrl | brake |
| A / Z | shift up / down |
| Space | start the race; put the car back on the track |
| Shift | horn |
| F1..F4 | taunts |
| Numpad `.` / `1` / `3` / `0` (or Del / End / PgDn / Ins) | in-car / rear view / behind the car / trackside camera |
| F11 / F12 | previous / next music track |
| Esc | race menu |

## What it fixes

- **Graphics.** The new `ddraw.dll` implements everything the game uses from DirectDraw 2 and Direct3D 5. The 3D is
  drawn by the graphics card at the size it has on screen (1920x1440 on a 1440p monitor); a software renderer stays
  as a fallback.
- **Smoothness.** The game moves at 30 Hz and interpolates the frames in between: races now run at your monitor's
  refresh rate instead of about 43 frames a second. The menus stay at 60, the speed they were written for.
- **Full screen.** The game held its window at 640x480; it now fills the monitor and stays in front.
- **The CD.** The game reads its data from its folder and no longer asks for the disc. Its CD audio music (tracks
  2-13) is converted to Ogg Vorbis files and played as the CD would, track changes included.
- **The installer.** The install folder the game read from the registry is answered with the game folder; the files
  the game wrote to the root of `C:\` go to `save\` in the game folder.
- **The intro film.** `brally.avi` used the Indeo 5 codec, which Windows no longer has: it is converted to MPEG-1 and
  shown at start.
- **The mouse.** The game took the mouse in exclusive mode, which freezes the cursor on Windows 11.

## Settings

`BossRallyRevived.ini`, next to the game:

| Section | Key | Values (default first) | Effect |
| --- | --- | --- | --- |
| `[display]` | `mode` | `fullscreen`, `window` | fullscreen is a borderless window scaled to the monitor |
| `[display]` | `topmost` | `1`, `0` | keep the game window above other windows |
| `[display]` | `filter` | `sharp`, `smooth` | scaling of the 2D picture |
| `[display]` | `integer_scale` | `1`, `0` | scale the 2D picture by whole numbers only |
| `[display]` | `render_scale` | `0`, `1`..`8` | 3D resolution: 0 = as high as the screen allows, 1 = 640x480, n = n times |
| `[display]` | `renderer` | `gpu`, `cpu` | Direct3D 11, or the software renderer if the graphics card gives trouble |
| `[display]` | `fill_cracks` | `1`, `0` | close the thin gaps between polygons that show at high resolution |
| `[display]` | `max_fps` | `0`, *n* | most frames a second in races: 0 = the monitor's refresh rate |
| `[intro]` | `video` | `1`, `0` | show the intro film at start |
| `[audio]` | `music_volume` | `100`, `0`..`100` | music volume in percent |
| `[mouse]` | `capture` | `auto`, `on`, `off` | keep the cursor in the game (auto = in fullscreen only) |
| `[debug]` | `log` | `1`, `0`, `2` | `ddraw_log.txt`: 0 none, 1 problems, 2 everything |
| `[keys]` | *GameKey* | *YourKey*`, `*YourKey*... | remap keys, e.g. `Space = LCtrl, Enter`; names as in `wrapper\src\input.c` |

The game's own settings (music and sound effects on or off, Direct3D options) are in `BossRally.ini`, written with
working values the first time the launcher runs.

## Building

Needs Python 3 (with `pefile` only for the analysis scripts), ffmpeg, 7-Zip and Visual Studio 2022 with C++. The
disc image is not in this repository: put `Boss Rally.bin` and `Boss Rally.cue` in `BossRally\` (or pass the path of
the `.cue`).

```
powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 [-Cue "path\to\Boss Rally.cue"]
```

It runs `build.bat` (the DLL and the launcher), `tools\build.py` (the game folder, read straight from the BIN/CUE
image: the data track's files, the audio tracks as `music\trackNN.ogg`, the intro as `intro.mpg`), then writes
`dist\Boss Rally\` and `dist\BossRally-Revived.zip`.

| Path | Contents |
| --- | --- |
| `wrapper\src\` | the `ddraw.dll` sources (C); `game.c` holds the game patches, `cdaudio.c` the CD audio |
| `wrapper\BossRallyRevived.ini` | the default settings |
| `launcher\` | `BossRally.exe`: loads the game DLL and shows the intro film |
| `tools\` | `build.py`, `make_dist.ps1`, `run_test.ps1` (automated test runs), `disasm.py`, `fn.py`, `strings.py`, `ghidra\` export script |
| `NOTES.md` | how the game and the port work, and the findings behind each fix |

`wrapper\build\logger\Release\ddraw.dll` is a second DLL with the same name: a diagnostic proxy that logs every
DirectDraw / Direct3D call and passes it to the system's DirectDraw.

## Testing

`tools\run_test.ps1` starts the game, plays scripted keys and mouse moves at given seconds, closes it and prints what
happened. The real keyboard and mouse are ignored during the test. A Quick Race:

```
powershell -File tools/run_test.ps1 -Seconds 40 -FrameShots 3 -Keys "4:MouseTo=225,192 5:Click 8:MouseTo=258,230 9:Click 11:MouseTo=253,232 12:Click 20:Space 22:Up+15000"
```

Environment variables read by `ddraw.dll` and the launcher:

| Variable | Effect |
| --- | --- |
| `BRW_LOG_LEVEL=n` | log level, overrides `[debug] log` (3 also logs every file and sound opened) |
| `BRW_LOG=path` | log file instead of `ddraw_log.txt` |
| `BRW_BACKGROUND_INPUT=1` | keyboard input also when the window is not in front |
| `BRW_TEST_KEYS=...` | scripted keys and mouse (see `wrapper\src\input.c`) |
| `BRW_SHOTS=n` | save the shown frame every n seconds in `shots\` |
| `BRW_DUMP_FRAME=n` / `key` | write every 3D draw of frame n (or of the frame after F12) to `dump_frame.txt` |
| `BRW_NO_INTRO=1` | the launcher skips the intro film |

## License

The code in this repository is under the [MIT License](LICENSE); `wrapper\src\third_party\stb_vorbis.c` is public
domain (Sean Barrett). Boss Rally and its data belong to their rights holders.

## Support

This project is free. If it is useful to you, you can [buy me a coffee on Ko-fi](https://ko-fi.com/xsauroxplayer).

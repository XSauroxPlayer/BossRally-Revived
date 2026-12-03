# Boss Rally Revived

*[Read in English](README.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![Una Quick Race su Coastline a 1920x1440](docs/screenshot.png)

**Boss Rally** (Boss Game Studios / SouthPeak Interactive, 1999) su Windows 10 e 11. Il gioco era fatto per
DirectDraw e Direct3D 5 su Windows 95/98, con la musica suonata dal CD. Questo progetto gli dà un nuovo `ddraw.dll`:
DirectDraw e Direct3D 5 scritti da zero, che disegnano il 3D del gioco con Direct3D 11 alla risoluzione del monitor e
suonano la musica del CD da file.

La DLL originale del gioco non viene modificata. La correzione è una DLL accanto a essa, un piccolo launcher che
sostituisce il `BRally.exe` originale e un file di impostazioni.

## Giocare

1. Scarica `BossRally-Revived.zip` dalla pagina [Releases](../../releases) ed estrailo.
2. Avvia `Boss Rally\BossRally.exe`.

Non serve installare nulla, montare immagini o avere il CD. Prima parte il filmato introduttivo (Esc, Invio, Spazio o
un clic lo saltano), poi il gioco va in una finestra senza bordi a schermo intero, scalata sul monitor con le
proporzioni 4:3 originali. I menu si usano con il mouse, come nell'originale.

Tasti predefiniti in gara (si cambiano in Options > Input Options > Configure):

| Tasto | Azione |
| --- | --- |
| Frecce | sterzo, acceleratore; Giù = retromarcia |
| Ctrl | freno |
| A / Z | marcia su / giù |
| Spazio | partenza; rimette l'auto in pista |
| Shift | clacson |
| F1..F4 | provocazioni |
| Tastierino `.` / `1` / `3` / `0` (o Canc / Fine / PagGiù / Ins) | visuale interna / retrovisore / dietro l'auto / dalla pista |
| F11 / F12 | brano musicale precedente / successivo |
| Esc | menu di gara |

## Cosa corregge

- **Grafica.** Il nuovo `ddraw.dll` implementa tutto ciò che il gioco usa di DirectDraw 2 e Direct3D 5. Il 3D è
  disegnato dalla scheda video alla grandezza che ha sullo schermo (1920x1440 su un monitor 1440p); resta un
  renderer software di riserva.
- **Fluidità.** Il gioco si muove a 30 Hz e interpola i fotogrammi intermedi: le gare ora vanno alla frequenza del
  monitor invece che a circa 43 fotogrammi al secondo. I menu restano a 60, la velocità per cui sono stati scritti.
- **Schermo intero.** Il gioco teneva la sua finestra a 640x480; ora riempie il monitor e resta in primo piano.
- **Il CD.** Il gioco legge i dati dalla sua cartella e non chiede più il disco. La musica audio CD (tracce 2-13) è
  convertita in file Ogg Vorbis e suonata come faceva il CD, cambi di traccia compresi.
- **L'installazione.** La cartella di installazione che il gioco leggeva dal registro è la cartella del gioco; i file
  che il gioco scriveva nella radice di `C:\` vanno in `save\` nella cartella del gioco.
- **Il filmato introduttivo.** `brally.avi` usava il codec Indeo 5, che Windows non ha più: viene convertito in
  MPEG-1 e mostrato all'avvio.
- **Il mouse.** Il gioco prendeva il mouse in modo esclusivo, che su Windows 11 blocca il cursore.

## Impostazioni

`BossRallyRevived.ini`, accanto al gioco:

| Sezione | Chiave | Valori (predefinito per primo) | Effetto |
| --- | --- | --- | --- |
| `[display]` | `mode` | `fullscreen`, `window` | fullscreen è una finestra senza bordi scalata sul monitor |
| `[display]` | `topmost` | `1`, `0` | tiene la finestra del gioco sopra le altre |
| `[display]` | `filter` | `sharp`, `smooth` | scalatura dell'immagine 2D |
| `[display]` | `integer_scale` | `1`, `0` | scala l'immagine 2D solo per numeri interi |
| `[display]` | `render_scale` | `0`, `1`..`8` | risoluzione 3D: 0 = la più alta che lo schermo permette, 1 = 640x480, n = n volte |
| `[display]` | `renderer` | `gpu`, `cpu` | Direct3D 11, o il renderer software se la scheda video dà problemi |
| `[display]` | `fill_cracks` | `1`, `0` | chiude le sottili fessure tra i poligoni che si vedono ad alta risoluzione |
| `[display]` | `max_fps` | `0`, *n* | massimo di fotogrammi al secondo in gara: 0 = la frequenza del monitor |
| `[intro]` | `video` | `1`, `0` | mostra il filmato introduttivo all'avvio |
| `[audio]` | `music_volume` | `100`, `0`..`100` | volume della musica in percentuale |
| `[mouse]` | `capture` | `auto`, `on`, `off` | tiene il cursore nel gioco (auto = solo a schermo intero) |
| `[debug]` | `log` | `1`, `0`, `2` | `ddraw_log.txt`: 0 niente, 1 problemi, 2 tutto |
| `[keys]` | *TastoGioco* | *TuoTasto*`, `*TuoTasto*... | rimappa i tasti, es. `Space = LCtrl, Enter`; nomi come in `wrapper\src\input.c` |

Le impostazioni proprie del gioco (musica ed effetti sonori sì/no, opzioni Direct3D) sono in `BossRally.ini`, scritto
con valori funzionanti al primo avvio del launcher.

## Compilare

Servono Python 3 (`pefile` solo per gli script di analisi), ffmpeg, 7-Zip e Visual Studio 2022 con C++. L'immagine
del disco non è in questo repository: metti `Boss Rally.bin` e `Boss Rally.cue` in `BossRally\` (o passa il percorso
del `.cue`).

```
powershell -ExecutionPolicy Bypass -File tools/make_dist.ps1 [-Cue "percorso\Boss Rally.cue"]
```

Esegue `build.bat` (la DLL e il launcher), `tools\build.py` (la cartella del gioco, letta direttamente dall'immagine
BIN/CUE: i file della traccia dati, le tracce audio come `music\trackNN.ogg`, il filmato come `intro.mpg`), poi
scrive `dist\Boss Rally\` e `dist\BossRally-Revived.zip`. I dettagli su sorgenti, test e variabili d'ambiente sono
nel [README in inglese](README.md#building) e in `NOTES.md`.

## Licenza

Il codice di questo repository è sotto [licenza MIT](LICENSE); `wrapper\src\third_party\stb_vorbis.c` è di pubblico
dominio (Sean Barrett). Boss Rally e i suoi dati appartengono ai rispettivi titolari dei diritti.

## Supporto

Questo progetto è gratuito. Se ti è utile, puoi [offrirmi un caffè su Ko-fi](https://ko-fi.com/xsauroxplayer).

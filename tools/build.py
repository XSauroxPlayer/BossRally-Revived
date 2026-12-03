"""Builds the game folder from the original disc image, reading the BIN/CUE directly (no mounting, no installer).

    python tools/build.py [--cue "BossRally/Boss Rally.cue"] [--out game] [--quality 6]

The disc is a mixed-mode CD: track 1 holds the files (ISO 9660 in MODE1/2352 sectors), tracks 2-13 are the music,
played by the game as CD audio. The installer copies the disc to the hard disk, so the game folder is the disc
minus the installer, DirectX 6 and the start-up programs, plus:
    music/trackNN.ogg   the CD audio tracks (Ogg Vorbis, made with ffmpeg); the port's ddraw.dll plays them
    intro.mpg           brally.avi, the intro film on the disc (Indeo 5, which Windows no longer decodes), as MPEG-1:
                        the port's BossRally.exe shows it before the game
The port's own files (ddraw.dll, BossRally.exe, the ini files) are copied by build.bat / tools/make_dist.ps1.
"""
import argparse
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_CUE = ROOT / "BossRally" / "Boss Rally.cue"
RAW = 2352
SECTOR = 2048

# What the game reads (BRD3D.dll and the paths it opens). Everything else on the disc is the installer, DirectX 6,
# the autorun menu, the Glide build (needs a 3dfx card), the video-card wizard and BossRally.exe (the intro player:
# its file also holds remnants of the CIH virus, inactive, see NOTES.md).
KEEP_DIRS = {"cargfx", "cars", "images", "paint", "sfx", "tracks"}
KEEP_FILES = {
    "brd3d.dll", "brstring.dll", "bossrally.pod", "loading.img", "splash.img", "rallyintro1.dat",
    "rallyintro2.dat", "rallycredits.dat", "rallyoutro.dat", "readme.txt",
}


class Disc:
    """The tracks of a BIN/CUE image and a minimal ISO 9660 reader for the data track."""

    def __init__(self, cue):
        text = cue.read_text(encoding="latin-1")
        self.bin = cue.parent / re.search(r'FILE "([^"]+)"', text).group(1)
        self.f = open(self.bin, "rb")
        total = self.bin.stat().st_size // RAW
        starts = [(int(m) * 60 + int(s)) * 75 + int(f) for m, s, f in re.findall(r"INDEX 01 (\d+):(\d+):(\d+)", text)]
        self.tracks = [(a, b - a) for a, b in zip(starts, starts[1:] + [total])]  # (first sector, sector count)
        self.files = {}
        root = None
        for lba in range(16, 64):  # the Joliet tree has the long names (the ISO 9660 one is 8.3, upper case)
            vd = self.read(lba, SECTOR)
            if vd[0] == 255:
                break
            if vd[1:6] != b"CD001":
                raise ValueError(f"{self.bin}: no ISO 9660 volume in track 1")
            if vd[0] == 1 and root is None:
                root, self.joliet = vd[156:190], False
            elif vd[0] == 2 and vd[88:91] in (b"%/@", b"%/C", b"%/E"):
                root, self.joliet = vd[156:190], True
        if root is None:
            raise ValueError(f"{self.bin}: no volume descriptor")
        self._walk(struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0], "")

    def read(self, lba, size):
        """size bytes of user data from MODE1 sector lba on"""
        out = bytearray()
        while len(out) < size:
            self.f.seek(lba * RAW)
            raw = self.f.read(RAW)
            out += raw[16:16 + SECTOR]
            lba += 1
        return bytes(out[:size])

    def _walk(self, lba, size, prefix):
        data = self.read(lba, size)
        pos = 0
        while pos < len(data):
            n = data[pos]
            if n == 0:  # records do not cross sectors: skip to the next one
                pos = (pos // SECTOR + 1) * SECTOR
                continue
            rec = data[pos:pos + n]
            pos += n
            extent, length, flags, name_len = struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0], rec[25], rec[32]
            raw = rec[33:33 + name_len]
            if raw in (b"\0", b"\1"):
                continue
            name = (raw.decode("utf-16-be") if self.joliet else raw.decode("ascii")).split(";")[0].rstrip(".")
            if flags & 2:
                self._walk(extent, length, prefix + name + "/")
            else:
                self.files[prefix + name] = (extent, length)

    def audio(self, track):
        """raw 44.1 kHz 16-bit stereo PCM of track (1-based, as on the CD)"""
        first, count = self.tracks[track - 1]
        self.f.seek(first * RAW)
        return self.f.read(count * RAW)


def kept(path):
    parts = path.lower().split("/")
    return parts[0] in KEEP_DIRS if len(parts) > 1 else parts[0] in KEEP_FILES


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.stat().st_size != len(data) or path.read_bytes() != data:
        path.write_bytes(data)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--cue", type=Path, default=DEFAULT_CUE)
    ap.add_argument("--out", type=Path, default=ROOT / "game")
    ap.add_argument("--quality", type=int, default=6, help="Ogg Vorbis quality of the music, 0-10 (default 6)")
    args = ap.parse_args()

    disc = Disc(args.cue)
    out = args.out
    n = 0
    for path, (lba, length) in sorted(disc.files.items()):
        if kept(path):
            write(out / path, disc.read(lba, length))
            n += 1
    print(f"{out}: {n} files from the data track")

    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        print("ffmpeg not found: the music (CD audio) was not converted", file=sys.stderr)
        return 1
    intro = out / "intro.mpg"
    if not intro.exists() and "brally.avi" in disc.files:
        avi, part = ROOT / "scratch" / "brally.avi", intro.with_suffix(".part.mpg")
        write(avi, disc.read(*disc.files["brally.avi"]))
        # MPEG-1 has no 15 frames a second: each frame twice
        subprocess.run([ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-i", str(avi), "-r", "30",
                        "-c:v", "mpeg1video", "-q:v", "2", "-c:a", "mp2", "-b:a", "192k", "-ar", "44100", str(part)],
                       check=True)
        part.replace(intro)
        avi.unlink()
        print(f"{intro.name}: {intro.stat().st_size // 1024} KB")
    for track in range(2, len(disc.tracks) + 1):
        dst = out / "music" / f"track{track:02d}.ogg"
        if dst.exists() and dst.stat().st_size > 0:
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        pcm = disc.audio(track)
        subprocess.run([ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-f", "s16le", "-ar", "44100", "-ac", "2",
                        "-i", "-", "-c:a", "libvorbis", "-q:a", str(args.quality), str(dst)], input=pcm, check=True)
        print(f"{dst.name}: {len(pcm) / 176400:.1f} s, {dst.stat().st_size // 1024} KB")
    return 0


if __name__ == "__main__":
    sys.exit(main())

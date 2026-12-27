#!/usr/bin/env python3
"""Pack MAGPIE for the SD card: firmware 1.4, 1.3 and SampleBoot from one zip, and the songs and sounds in another.

    tools/make_package.py <device binary> <packaging dir> <title png> <out dir> <version>

magpie-<version>-sd.zip is all it needs to run, as the top of the card:

    autorun.sh            firmware 1.4: the stock app runs this (Developer Mode, asks first)
    autorun/autorun.sh    the launcher everything ends up in
    autorun/autorun.json  firmware 1.3: what to run, and its "Start MAGPIE?" question
    autorun/autorun.check firmware 1.3: runs autorun.sh only if this matches
    autorun/magpie        the program
    autorun/sampleboot.*  SampleBoot's menu name and picture
    MAGPIE/modules, MAGPIE/tunings   small, and some of the songs play them
    MAGPIE/samples, MAGPIE/projects, MAGPIE/presets, MAGPIE/wavetables   empty, for yours

magpie-<version>-songs-and-sounds.zip is only for those who want it: whole songs, drum loops, blips and
wavetables. It has nothing the program needs, and it's most of the size.

For SampleBoot, the autorun folder goes into autorun/mods/ renamed MAGPIE instead.
"""
import hashlib
import shutil
import stat
import sys
import zipfile
from pathlib import Path

# Firmware 1.3 runs autorun/autorun.sh only when autorun.check is
# sha256(autorun.json + autorun.sh + this salt). A fixed platform value, as
# published by the community (SampleBoot, EPICYCLE, sample-base).
SALT = b"f7bed1c9-7e90-4731-9194-c996666b4331"


def pack_zip(root: Path, zpath: Path, executable: set[Path]) -> None:
    zpath.unlink(missing_ok=True)
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for p in sorted(root.rglob("*")):
            rel = p.relative_to(root).as_posix()
            if p.is_dir():
                info = zipfile.ZipInfo(rel + "/", date_time=(2026, 1, 1, 0, 0, 0))
                info.external_attr = (0o40755 << 16) | 0x10
                z.writestr(info, b"")
                continue
            info = zipfile.ZipInfo(rel, date_time=(2026, 1, 1, 0, 0, 0))
            info.external_attr = ((0o100755 if p in executable else 0o100644) & 0xFFFF) << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, p.read_bytes())
    print(zpath)


def main() -> None:
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    binary, pack, title, out = map(Path, sys.argv[1:5])
    version = sys.argv[5]
    root = out / "MAGPIE-SD"
    if root.exists():
        shutil.rmtree(root)
    auto = root / "autorun"
    auto.mkdir(parents=True)
    js = (pack / "autorun.json").read_bytes()
    sh = (pack / "autorun.sh").read_bytes()
    (auto / "autorun.json").write_bytes(js)
    (auto / "autorun.sh").write_bytes(sh)
    (auto / "autorun.check").write_bytes(hashlib.sha256(js + sh + SALT).hexdigest().encode() + b"\n")
    shutil.copyfile(binary, auto / "magpie")
    shutil.copyfile(title, auto / "sampleboot.png")
    (auto / "sampleboot.txt").write_text(f"MAGPIE {version}\n")
    shutil.copyfile(pack / "card-autorun.sh", root / "autorun.sh")
    shutil.copyfile(pack / "README.txt", root / "MAGPIE-README.txt")
    for d in ("samples", "projects", "modules", "presets", "tunings", "wavetables"):
        (root / "MAGPIE" / d).mkdir(parents=True)
    for f in sorted((pack.parent / "modules").glob("*.*")):  # a few to play, open and change
        shutil.copyfile(f, root / "MAGPIE" / "modules" / f.name)
    extra = out / "SONGS-AND-SOUNDS"
    if extra.exists():
        shutil.rmtree(extra)
    for d in sorted((pack.parent / "projects").iterdir()):  # whole songs, to hear and take apart
        shutil.copytree(d, extra / "MAGPIE" / "projects" / d.name)
    for f in sorted((pack.parent / "card").rglob("*")):  # drum loops, blips, wavetables and tunings: tools/make_sounds.py
        if f.is_file():
            rel = f.relative_to(pack.parent / "card")
            to = (root if rel.parts[0] == "tunings" else extra) / "MAGPIE" / rel
            to.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(f, to)
    shutil.copyfile(pack / "SONGS-AND-SOUNDS.txt", extra / "SONGS-AND-SOUNDS.txt")
    (root / "MAGPIE" / "samples" / "put-wavs-here.txt").write_text("Put .wav files here (or in folders). MAGPIE lists them in Samples.\n")
    executable = {root / "autorun.sh", auto / "autorun.sh", auto / "magpie"}
    pack_zip(root, out / f"magpie-{version}-sd.zip", executable)
    pack_zip(extra, out / f"magpie-{version}-songs-and-sounds.zip", set())
    for p in executable:
        p.chmod(p.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


if __name__ == "__main__":
    main()

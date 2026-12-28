"""Build a bootable PW-SH5 FAT32 image using the binar-y boot components."""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

BOOT_FILES = (
    "loader/gen3_5.bin", "imx28-pwsh5.dtb", "SOURCES.ZIP",
    "licenses/opener.txt", "licenses/lilo.txt", "licenses/gpl-2.txt",
)
APP = ("AppMain.exe", "AppMain_.exe", "AppMain.cfg", "index.din", "BrainLILO.dll", "BrainLILODrv.dll")
LBA, SECTORS = 2048, 131072
SAVE_LBA, SAVE_SECTORS = LBA + SECTORS, 2048


def run(*args):
    subprocess.run(args, check=True, env={**os.environ, "LC_ALL": "C.UTF-8"})


def card_image(boot, output):
    with TemporaryDirectory(dir=output.parent) as directory:
        work = Path(directory)
        root = work / "card"
        with ZipFile(boot) as archive:
            for name in BOOT_FILES:
                target = root / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(archive.read(name))
            for name in APP:
                target = root / "アプリ" / "Picobrain" / name
                target.parent.mkdir(parents=True, exist_ok=True)
                # The PW-SH5 stock app menu rejected a resource-modified AppMain.exe.
                target.write_bytes(archive.read("アプリ/binar-y/" + name))

        shutil.copyfile("build/brain.zImage", root / "brain.zImage")
        shutil.copyfile("assets/Picobrain.ico", root / "Picobrain.ico")
        shutil.copyfile("uEnv.txt", root / "uEnv.txt")
        shutil.copyfile("README.md", root / "PICO.TXT")
        shutil.copyfile("docs/ROM-ADD.TXT", root / "ROM-ADD.TXT")
        shutil.copyfile("build/PICO-SRC.ZIP", root / "PICO-SRC.ZIP")
        pico = root / "ROMS" / "PICO"
        pico.mkdir(parents=True)
        shutil.copyfile("build/DEMO.BIN", pico / "Pico Diagnostic Demo.BIN")
        fat = work / "volume.fat"
        with fat.open("wb") as stream:
            stream.truncate(SECTORS * 512)
        run("mkfs.fat", "--invariant", "-F32", "-h", str(LBA), "-n", "PICOBRAIN", fat)
        run("mcopy", "-s", "-i", fat, *sorted(root.iterdir()), "::/")
        run("fsck.fat", "-n", fat)

        image = work / output.name
        with image.open("wb") as stream:
            mbr = bytearray(512)
            struct.pack_into("<I", mbr, 440, 0x5049434f)
            struct.pack_into("<B3sB3sII", mbr, 446, 0, b"\x20\x21\x00",
                             0x0c, b"\xfe\xff\xff", LBA, SECTORS)
            struct.pack_into("<B3sB3sII", mbr, 462, 0, b"\xfe\xff\xff",
                             0xda, b"\xfe\xff\xff", SAVE_LBA, SAVE_SECTORS)
            mbr[510:] = b"\x55\xaa"
            stream.write(mbr)
            stream.seek(LBA * 512)
            with fat.open("rb") as volume:
                shutil.copyfileobj(volume, stream)
            stream.truncate((SAVE_LBA + SAVE_SECTORS) * 512)
            stream.seek(SAVE_LBA * 512)
            stream.write(b"PBSTORE1")

        readback = work / "readback"
        readback.mkdir()
        run("mcopy", "-s", "-i", f"{image}@@{LBA * 512}", "::/*", readback)
        for source in root.rglob("*"):
            if source.is_file() and source.read_bytes() != (readback / source.relative_to(root)).read_bytes():
                raise ValueError(f"SD image readback mismatch: {source.relative_to(root)}")
        with image.open("rb") as stream:
            stream.seek(SAVE_LBA * 512)
            if stream.read(8) != b"PBSTORE1":
                raise ValueError("SD image is missing the save partition marker")
        digest = hashlib.sha256(image.read_bytes()).hexdigest()
        image.replace(output)
        output.with_suffix(output.suffix + ".sha256").write_text(f"{digest}  {output.name}\n")


if __name__ == "__main__":
    card_image(Path(sys.argv[1]), Path(sys.argv[2]))

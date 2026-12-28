"""Install the PW-SH5 boot components under Picobrain's own SD paths."""
import struct
from io import BytesIO
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

APP_PATH = Path("アプリ/Picobrain")
BOOT_PATH = Path("PICO5X")
CONFIG_PATH = Path("PBC5.txt")
DRIVER = "PBCXXBootDrv.dll"


def replace(data, before, after, count=1, encoding="ascii"):
    source, target = before.encode(encoding), after.encode(encoding)
    if len(source) != len(target) or data.count(source) != count:
        raise ValueError(f"Unexpected BrainLILO/U-Boot layout for {before!r}")
    return data.replace(source, target)


def pe_checksum(data):
    header = struct.unpack_from("<I", data, 0x3c)[0]
    if data[header:header+4] != b"PE\0\0":
        raise ValueError("Expected a Windows CE PE image")
    offset = header + 24 + 64
    cleared = data[:offset] + bytes(4) + data[offset+4:]
    total = sum(value for (value,) in struct.iter_unpack("<H", cleared + bytes(len(data) % 2)))
    total = (total & 0xffff) + (total >> 16)
    total = (total & 0xffff) + (total >> 16)
    return data[:offset] + struct.pack("<I", total + len(data)) + data[offset+4:]


def install_boot_sources(bundle, target):
    guide = Path(__file__).resolve().parents[1] / "docs" / "boot-components.md"
    with ZipFile(BytesIO(bundle)) as original, ZipFile(target, "w", ZIP_DEFLATED) as output:
        for entry in original.infolist():
            if entry.filename != "README.md":
                output.writestr(entry, original.read(entry))
        output.write(guide, "README.md")


def install_boot(boot, root, config, firmware):
    with ZipFile(boot) as archive:
        app, folder = root / APP_PATH, root / BOOT_PATH
        app.mkdir(parents=True)
        folder.mkdir(parents=True)
        vendor_app = "アプリ/binar-y/"

        # Preserve the two executables accepted by the stock application menu.
        for name in ("AppMain.exe", "AppMain_.exe", "AppMain.cfg", "index.din"):
            (app / name).write_bytes(archive.read(vendor_app + name))

        driver = archive.read(vendor_app + "BrainLILODrv.dll")
        driver = replace(driver, "\\Storage Card\\loader\\", "\\Storage Card\\PICO5X\\", encoding="utf-16le")
        driver = replace(driver, "BrainLILODrv.dll", DRIVER)
        driver = replace(driver, "LIN_", "PBC_", count=10)
        (app / DRIVER).write_bytes(pe_checksum(driver))

        loader = archive.read(vendor_app + "BrainLILO.dll")
        loader = replace(loader, "BrainLILODrv.dll", DRIVER, count=3, encoding="utf-16le")
        loader = replace(loader, "LIN0:", "PBC0:", encoding="utf-16le")
        loader = replace(loader, "LIN\0", "PBC\0", encoding="utf-16le")
        (app / "BrainLILO.dll").write_bytes(pe_checksum(loader))

        uboot = archive.read("loader/gen3_5.bin")
        uboot = replace(uboot, "uEnv.txt", str(CONFIG_PATH), count=2)
        uboot = replace(uboot, "bootorder=emmc sd", "bootorder=sd     ")
        uboot = replace(uboot, "imx28-pwsh5.dtb", str(BOOT_PATH / "psh5.dtb"))
        (folder / "gen3_5.bin").write_bytes(uboot)
        (folder / "psh5.dtb").write_bytes(archive.read("imx28-pwsh5.dtb"))
        install_boot_sources(archive.read("SOURCES.ZIP"), folder / "boot-sources.zip")
        for name in ("opener.txt", "lilo.txt", "gpl-2.txt"):
            target = folder / "licenses" / name
            target.parent.mkdir(exist_ok=True)
            target.write_bytes(archive.read("licenses/" + name))

    (folder / "brain.zImage").write_bytes(firmware.read_bytes())
    options = config.read_text()
    options = options.replace("image=brain.zImage", f"image={BOOT_PATH}/brain.zImage")
    options = options.replace(" STORY.BIN ", f" {BOOT_PATH}/STORY.BIN ")
    options = options.replace(" DEMO.BIN ", f" {BOOT_PATH}/DEMO.BIN ")
    (root / CONFIG_PATH).write_text(options)

"""Exercise the firmware menu with a removable SDHC model and a fragmented FAT32 ROM."""
from pathlib import Path
import struct
import sys
from zlib import crc32

from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import (
    UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2,
    UC_ARM_REG_R3, UC_ARM_REG_SP,
)

from arm import PIN, TV_WINDOW, portrait, picture, run

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from pack import HEIGHT, WIDTH, pack_book

SSP = 0x80012000
RUN, PRESENT, EMPTY = 1 << 29, 1 << 29, 1 << 5
DATA, STATUS, R1 = SSP+0x90, SSP+0x100, SSP+0xa0
BOOT, SAVE = 2048, 133120
THUMB_BASE = SAVE+5+6*321
KEYS = {"U": (3, 4), "D": (1, 4), "L": (2, 4), "R": (3, 3),
        "E": (0, 4), "B": (4, 4), "X": (2, 6), "C": (3, 6), "T": (5, 1),
        "H": (0, 5), "+": (4, 6), "-": (5, 6), "A": (6, 6), "M": (2, 3)}
KEYS.update({str(n): (col, 0) for n, col in enumerate((0, 6, 5, 4, 3, 2, 1))})
ZERO = bytes(512)


def store_record(data, filename, cluster):
    data[:11] = filename
    data[11] = 0x20
    struct.pack_into("<H", data, 26, cluster)
    return data


def fat_long_name(name, short_name, bad_checksum=False):
    checksum = 0
    for byte in short_name:
        checksum = (((checksum >> 1) | (checksum << 7)) + byte) & 255
    if bad_checksum:
        checksum ^= 1
    chars = [ord(c) for c in name] + [0]
    chars += [0xffff] * (-len(chars) % 13)
    parts = []
    for start in range(0, len(chars), 13):
        part = bytearray(32)
        part[0] = 1 + start//13 | (0x40 if start+13 == len(chars) else 0)
        part[11], part[13] = 0x0f, checksum
        for offset, char in zip((1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30),
                                chars[start:start+13]):
            struct.pack_into("<H", part, offset, char)
        parts.insert(0, part)
    return parts


def sd_disk(pack, raw=None, nested=False, extra=0, screenshots=False):
    disk = {}

    def sector(lba):
        return disk.setdefault(lba, bytearray(512))

    mbr = sector(0)
    struct.pack_into("<I", mbr, 440, 0x5049434f)
    struct.pack_into("<B3xII", mbr, 450, 0x0c, BOOT, 131072)
    struct.pack_into("<B3xII", mbr, 466, 0xda, SAVE, 2048)
    mbr[510:512] = b"\x55\xaa"
    bpb = sector(BOOT)
    copies = 2 if screenshots else 1
    struct.pack_into("<H B H B", bpb, 11, 512, 1, 32, copies)
    struct.pack_into("<III", bpb, 32, 131072, 1024, 0)
    struct.pack_into("<I", bpb, 44, 2)
    bpb[510:512] = mbr[510:512]
    fat = BOOT+32
    data = fat+1024*copies

    def chain(clusters):
        for cluster, following in zip(clusters, clusters[1:] + [0x0fffffff]):
            for copy in range(copies):
                struct.pack_into("<I", sector(fat + copy*1024 + cluster//128),
                                 cluster%128*4, following)

    root = sector(data)
    root[:11], root[11], root[26] = b"ROMS       ", 16, 3
    chain([2])
    if screenshots:
        root[64:96] = store_record(bytearray(32), b"PICO5X     ", 7)
        root[75] = 0x10
        chain([7])
        struct.pack_into("<HH", bpb, 48, 1, 6)
        for lba in (BOOT+1, BOOT+7):
            info = sector(lba)
            struct.pack_into("<I", info, 0, 0x41615252)
            struct.pack_into("<3I", info, 484, 0x61417272, 120000, 30)
            struct.pack_into("<I", info, 508, 0xaa550000)
    if nested:
        roms = sector(data+1)
        roms[:11], roms[11], roms[26] = b"PICO       ", 16, 4
        chain([3])
        chain([4, 5, 6])
        folders = [sector(data+2), sector(data+3), sector(data+4)]
    else:
        directories = [3, 5, 6] if extra else [3, 5]
        chain(directories)
        folders = [sector(data+cluster-2) for cluster in directories]
    for offset in range(0, 14*32, 32):
        folders[0][offset] = 0xe5

    def long_cart(name):
        return "Pico Storybook Sample with a Long Name " + name

    if raw is None:
        raw = bytearray(pack[48:48+struct.unpack_from("<I", pack, 8)[0]])
        raw[0x120] ^= 1
    files = [
        (b"BOOK    BIN", pack, long_cart("A.BIN") if nested else "Pico Storybook Sample.BIN"),
        (b"RAW     PCO", raw, long_cart("B.PCO") if nested else "Wrong Alias Raw Cart.PCO"),
        (b"BROKEN  BIN", bytes(1024), None),
    ]
    if nested:
        spreads = {n: struct.pack("<H", color) * (WIDTH*HEIGHT)
                   for n, color in enumerate((0xf800, 0x07e0))}
        files += [
            (b"BOOKC~1 PBK", b"invalid", long_cart("C.PBK")),
            (b"BOOKA~1 PBK", pack_book(spreads), long_cart("a.pbk")),
            (b"BOOKB~1 PBK", b"invalid", long_cart("B.PBK")),
        ]
    for n in range(extra):
        files.append((f"EXTRA{n:02d} BIN".encode(), raw, None))
    next_cluster, slot = 16, 14
    for i, (name, payload, title) in enumerate(files):
        stride = 2
        clusters = list(range(next_cluster, next_cluster+stride*((len(payload)+511)//512), stride))
        next_cluster = clusters[-1]+stride
        entry = store_record(bytearray(32), name, clusters[0])
        struct.pack_into("<I", entry, 28, len(payload))
        parts = fat_long_name(title, name, bad_checksum=i == 1 and not nested) if title else []
        for part in [*parts, entry]:
            directory = folders[slot // 16]
            offset = slot % 16 * 32
            directory[offset:offset+32] = part
            slot += 1
        chain(clusters)
        if i == 0:
            demo = bytearray(entry)
            demo[:11] = b"DEMO    BIN"
            root[32:64] = demo
        for j, cluster in enumerate(clusters):
            chunk = payload[512*j:512*(j+1)]
            sector(data+cluster-2)[:len(chunk)] = chunk
    sector(SAVE)[:8] = b"PBSTORE1"
    return disk


class MenuTrial:
    def __init__(self, disk, script, writing=True, expected=None):
        self.disk = disk
        start, size = struct.unpack_from("<II", disk[0], 454)
        self.medium_end = max(start + size, SAVE+2048)
        self.script = iter(script)
        self.writing = writing
        self.expected = expected
        self.step = 0
        self.key, self.touch = None, None
        self.clock = 0
        self.done = False
        self.page = None
        self.loads, self.resets, self.writes, self.restores = 0, 0, 0, []
        self.frames = 0
        self.audio_lengths = set()
        self.tone_tests = []
        self.shared_key_seen = False
        self.saved = None
        self.restore_result = None
        self.tv = None
        self.region = None

    def attach(self, cpu, addresses, get, put, _):
        self.cpu, self.addresses, self.get, self.put = cpu, addresses, get, put
        put(PIN+0x150, 3 << 10)
        put(PIN+0xb20, 1 << 21)
        put(SSP, 1 << 22)
        put(SSP+0x80, 0x273)
        put(STATUS, PRESENT | EMPTY)
        put(R1, 0x800)
        cpu.hook_add(UC_HOOK_MEM_WRITE, self.sd_control, begin=SSP, end=SSP)
        cpu.hook_add(UC_HOOK_MEM_READ, self.sd_read, begin=DATA, end=DATA)
        cpu.hook_add(UC_HOOK_MEM_WRITE, self.sd_write, begin=DATA, end=DATA)
        self.hook("keys_read", self.advance)
        self.hook("game_keys", self.map_keys)
        self.hook("emulator_frame", self.frame)
        self.hook("emulator_load", self.load)
        self.hook("emulator_reset", self.reset)
        self.hook("emulator_save", self.save_state)
        self.hook("emulator_restore", self.load_state)
        self.hook("audio_test", self.test_tone)

    def hook(self, name, callback):
        address = self.addresses[name]
        self.cpu.hook_add(UC_HOOK_CODE, callback, begin=address, end=address)

    def advance(self, cpu, *_):
        self.clock -= 1
        if self.clock > 0:
            return
        event = next(self.script, False)
        if event is False:
            self.done = True
            cpu.emu_stop()
            return
        self.step += 1
        if callable(event):
            event(self)
            event = None
        self.key = event if isinstance(event, str) else None
        self.touch = event if isinstance(event, tuple) else None
        self.clock = 5 if event else 7

    def rows(self):
        if self.key is None:
            return 0
        col, row = KEYS[self.key]
        mask = 0x100 if col == 6 else 1 << (16+col)
        bank = 0x20 if col == 6 else 0
        if self.get(PIN+0x720+bank) & self.get(PIN+0xb20+bank) & mask:
            return 1 << (row + (row >= 5))
        return 0

    def sd_control(self, _cpu, _kind, _addr, _size, value, _):
        assert value & RUN
        assert self.get(PIN+0xb20) & (1 << 21)
        assert not self.get(PIN+0x720) & (1 << 21)
        self.lba = self.get(SSP+0x20)
        self.word = 0
        self.command = self.get(SSP+0x10)
        assert self.command in (17, 24)
        assert self.get(SSP+0x30) == 512 and self.get(SSP+0x40) == 9
        assert self.lba < self.medium_end
        self.transfer = (bytearray(self.disk.get(self.lba, ZERO)) if self.command == 17
                         else bytearray(512))
        self.put(STATUS, PRESENT | 0x0d)

    def sd_read(self, _cpu, _kind, _addr, _size, _value, _):
        assert self.command == 17
        self.put(DATA, struct.unpack_from("<I", self.transfer, 4*self.word)[0])
        self.finish_word()

    def sd_write(self, _cpu, _kind, _addr, _size, value, _):
        assert self.command == 24 and self.writing and self.writable_sector()
        struct.pack_into("<I", self.transfer, 4*self.word, value)
        if self.word == 127:
            self.disk[self.lba] = self.transfer
            self.writes += 1
        self.finish_word()

    def writable_sector(self):
        return SAVE < self.lba < SAVE+2048

    def finish_word(self):
        self.word += 1
        if self.word == 128:
            self.put(SSP, self.get(SSP) & ~RUN)
            self.put(STATUS, PRESENT | EMPTY)

    def core_state(self):
        def memory(name, length):
            return bytes(self.cpu.mem_read(self.addresses[name], length))

        psg = self.get(self.addresses["sn76496_regs"])
        return (memory("PicoMem", 0x22180), memory("PicoCpuCM68k", 0x44),
                memory("xpcm", 0x34), bytes(self.cpu.mem_read(psg, 28*4)))

    def save_state(self, *_):
        if self.saved is None:
            self.saved = self.core_state()

    def load_state(self, cpu, *_):
        if self.restore_result is None:
            self.restore_result = cpu.reg_read(UC_ARM_REG_LR)
            cpu.hook_add(UC_HOOK_CODE, self.state_returned, begin=self.restore_result,
                         end=self.restore_result)

    def state_returned(self, cpu, *_):
        success = cpu.reg_read(UC_ARM_REG_R0) == 1
        self.restores.append(success)
        if success and self.expected:
            assert self.core_state() == self.expected, "restored core differs from saved core"

    def map_keys(self, cpu, *_):
        if cpu.reg_read(UC_ARM_REG_R2) & (1 << 28):
            self.shared_key_seen = True

    def frame(self, cpu, *_):
        self.page = cpu.reg_read(UC_ARM_REG_R1)
        self.frames += 1

    def load(self, *_):
        self.loads += 1

    def reset(self, *_):
        self.resets += 1

    def test_tone(self, cpu, *_):
        self.tone_tests.append((cpu.reg_read(UC_ARM_REG_R0), cpu.reg_read(UC_ARM_REG_R1), self.writes))

    def lcd(self, panel, region):
        if region == TV_WINDOW or self.page is not None:
            self.tv = panel
            self.region = region

    def verify(self):
        assert self.done, f"menu test timed out at action {self.step} (frames {self.frames}, loads {self.loads}, restores {self.restores})"
        assert self.frames > 5, self.frames


class LiveControls(MenuTrial):
    def __init__(self, disk, script):
        super().__init__(disk, script)
        self.stream = False
        self.started = []
        self.gains = []
        self.directions = []
        self.pen = []

    def attach(self, *args):
        super().attach(*args)
        for name in ("audio_start", "audio_stop", "audio_active", "audio_set_level"):
            self.hook(name, getattr(self, name))

    def return_value(self, result):
        self.cpu.reg_write(UC_ARM_REG_R0, result)
        self.cpu.reg_write(UC_ARM_REG_PC, self.cpu.reg_read(UC_ARM_REG_LR))

    def audio_start(self, cpu, *_):
        self.started.append(cpu.reg_read(UC_ARM_REG_R1))
        self.stream = True
        self.return_value(True)

    def audio_stop(self, _cpu, *_):
        self.stream = False
        self.return_value(0)

    def audio_active(self, _cpu, *_):
        self.return_value(self.stream)

    def audio_set_level(self, cpu, *_):
        assert self.stream and not self.writes
        self.gains.append(cpu.reg_read(UC_ARM_REG_R0))
        self.return_value(0)

    def frame(self, cpu, *_):
        super().frame(cpu)
        directions = cpu.reg_read(UC_ARM_REG_R0) & 15
        if directions:
            self.directions.append(directions)
        if self.get(cpu.reg_read(UC_ARM_REG_SP)) & 1:
            self.pen.append(cpu.reg_read(UC_ARM_REG_R3))


class Diagnostics(MenuTrial):
    def __init__(self, disk, script):
        super().__init__(disk, script)
        self.debug_windows = set()

    def lcd(self, panel, region):
        super().lcd(panel, region)
        if region in ((24, 468, 40, 12), (4, 4, 32, 22)):
            self.debug_windows.add(region)


class UvcControls(LiveControls):
    def __init__(self, disk, script):
        super().__init__(disk, script)
        self.external = False
        self.sent_frames = 0

    def attach(self, *args):
        super().attach(*args)
        self.hook("uvc_open", self.open_stream)
        self.hook("uvc_close", self.close_stream)
        self.hook("uvc_frame_due", self.frame_due)
        self.hook("uvc_frame", self.send_frame)

    def open_stream(self, *_):
        self.external = True
        self.return_value(1)

    def close_stream(self, *_):
        self.external = False
        self.return_value(0)

    def frame_due(self, *_):
        self.return_value(self.external)

    def send_frame(self, cpu, *_):
        assert self.external and cpu.reg_read(UC_ARM_REG_R0) == self.addresses["video"]
        self.sent_frames += 1
        self.return_value(0)

    def rows(self):
        if self.key != "UVC":
            return super().rows()
        # Home and Shift are in the same matrix column on the SH5.
        mask = 1 << 16
        if self.get(PIN+0x720) & self.get(PIN+0xb20) & mask:
            return (1 << 6) | (1 << 7)
        return 0


class Screenshots(MenuTrial):
    fat, data = BOOT+32, BOOT+32+2048

    def __init__(self, disk, script):
        super().__init__(disk, script)
        self.images = []
        self.fail_write = False

    def attach(self, *args):
        super().attach(*args)
        self.hook("storage_screenshot", self.record_picture)
        self.cpu.hook_add(UC_HOOK_MEM_READ, self.finish_error, begin=STATUS, end=STATUS)

    def record_picture(self, cpu, *_):
        pointer = cpu.reg_read(UC_ARM_REG_R0)
        native = cpu.reg_read(UC_ARM_REG_R1)
        pixels = bytes(cpu.mem_read(pointer, 854*480*2))
        assert pixels == self.tv, "screenshot does not match the displayed frame"
        self.images.append((pixels, native))

    def writable_sector(self):
        return BOOT < self.lba < SAVE

    def sd_control(self, *args):
        super().sd_control(*args)
        if self.fail_write and self.command == 24:
            self.fail_write = False
            self.put(STATUS, PRESENT | EMPTY | 0x10)

    def finish_error(self, *_):
        if self.get(STATUS) & 0x10:
            self.put(SSP, self.get(SSP) & ~RUN)

    def chain(self, first):
        visited = set()
        while first < 0x0ffffff8:
            assert 2 <= first and first not in visited
            visited.add(first)
            yield self.disk[self.data+first-2]
            page = self.fat+first//128
            assert self.disk[page] == self.disk[page+1024]
            first = struct.unpack_from("<I", self.disk[page], 4*(first%128))[0]

    def directory(self, first):
        raw = b"".join(self.chain(first))
        return [raw[i:i+32] for i in range(0, len(raw), 32) if raw[i] not in (0, 0xe5)]

    def shots(self):
        app = self.directory(7)
        entry = next(item for item in app if item[:11] == b"SHOTS      ")
        return struct.unpack_from("<H", entry, 26)[0]

    def fill_directory(self):
        entries = self.disk[self.data+self.shots()-2]
        for i in range(3, 16):
            name = f"KEEP{i:04d}TXT".encode()
            entries[32*i:32*(i+1)] = store_record(bytearray(32), name, 0)

    def check_images(self):
        entries = [e for e in self.directory(self.shots()) if e[8:11] == b"BMP"]
        names = [entry[:11] for entry in entries]
        assert names == [b"SHOT0001BMP", b"SHOT0002BMP"], names
        assert len(self.images) == 3  # One rejected write between the two saved images.
        for entry, (pixels, native) in zip(entries, (self.images[0], self.images[2])):
            cluster = struct.unpack_from("<H", entry, 26)[0]
            size = struct.unpack_from("<I", entry, 28)[0]
            bmp = b"".join(self.chain(cluster))[:size]
            width, height = (854, 480) if native else (480, 854)
            assert bmp[:2] == b"BM" and size == 66+2*width*height
            assert struct.unpack_from("<I4xIIiiHHI", bmp, 2) == (size, 66, 40, width, -height, 1, 16, 3)
            assert struct.unpack_from("<3I", bmp, 54) == (0xf800, 0x07e0, 0x001f)
            if native:
                assert bmp[66:] == pixels
            else:
                words = memoryview(pixels).cast("H")
                expected = bytearray()
                for y in range(height):
                    expected.extend(struct.pack("<480H", *words[y::854][::-1]))
                assert bmp[66:] == expected
        for lba in (BOOT+1, BOOT+7):
            assert struct.unpack_from("<II", self.disk[lba], 488) == (0xffffffff, 0xffffffff)


def keys(sequence):
    return [event for key in sequence for event in (key, None)]


def volume_after_journal(disk):
    start = SAVE + 2048
    relocated = {start+lba-BOOT if BOOT <= lba < SAVE else lba: sector
                 for lba, sector in disk.items()}
    relocated[0] = bytearray(disk[0])
    struct.pack_into("<I", relocated[0], 454, start)
    return relocated


def page(value):
    def check(trial):
        assert trial.page == value, (trial.step, trial.page, value)
    return check


def cartridge_name(name):
    def check(trial):
        assert trial.cpu.mem_read(trial.addresses["rom_name"], len(name)+1) == name+b"\0"
    return check


def book_pixel(color):
    def check(trial):
        assert portrait(trial.tv, 50, 366) == color, "incorrect companion book page"
    return check


def waiting_for_selection(trial):
    assert not trial.loads and not trial.frames
    assert trial.get(trial.addresses["menu"]) == 1  # MENU_ROMS is the first field.

def scrolled_to(first):
    def check(trial):
        assert trial.get(trial.addresses["menu"]+8) == first
        assert not trial.loads and not trial.frames
    return check


def direction(expected):
    def check(trial):
        assert trial.directions and set(trial.directions) == {expected}, trial.directions
        trial.directions.clear()
    return check


def horizontal(trial):
    assert trial.region == (106, 16, 642, 448), trial.region
    assert portrait(trial.tv, 0, 0) == 0xfe60
    # The video starts at native X=107 and remains centered despite DMA alignment.
    assert portrait(trial.tv, 479-16, 106) == 0xfe60
    assert portrait(trial.tv, 479-16, 107) != 0xfe60


def live_volume(trial):
    assert trial.started == [8] and trial.gains == [9, 8, 9], (trial.started, trial.gains)
    assert trial.stream and not trial.writes


def recorded_pen(low, high):
    def check(trial):
        assert trial.pen and all(low <= y <= high for y in trial.pen), trial.pen
        trial.pen.clear()
    return check


def pen_inactive(trial):
    assert not trial.pen, trial.pen


def uvc_layout(trial):
    assert trial.external and trial.sent_frames
    assert portrait(trial.tv, 14, 14) == 0xf800
    assert portrait(trial.tv, 14, 280) == 0x2954


def portrait_layout(trial):
    assert not trial.external
    assert portrait(trial.tv, 14, 342) == 0xf800


def pen_footnote(color):
    def check(trial):
        assert any(portrait(trial.tv, x, 846) == color for x in range(120, 145))
    return check


def audio_notice(visible, landscape=False):
    def check(trial):
        x, y = (479-420, 758) if landscape else (346, 838)
        assert portrait(trial.tv, x, y) == (0x214f if visible else 0xfe60)
    return check


def fps_overlay(visible, landscape=False):
    def check(trial):
        # The E glyph starts at the top-left of each compact readout.
        x, y = (473, 5) if landscape else (4, 27)
        assert portrait(trial.tv, x, y) == (0x08a8 if visible else 0xfe60)
        if visible:
            # A dash occupies the middle row, while a sampled zero paints its top.
            if landscape:
                assert portrait(trial.tv, 473, 18) == 0x08a8, "FPS was not sampled"
            else:
                assert any(portrait(trial.tv, x, 35) == 0x08a8 for x in range(1, 12)), \
                    "FPS was not sampled"
    return check


def slot_image(bank, saved_page):
    def check(trial):
        raw = b"".join(trial.disk[THUMB_BASE+bank*16+i] for i in range(16))[:8000]
        header = trial.disk[SAVE+5+bank*321]
        assert struct.unpack_from("<4I", header, 72) == (
            0x314d4854, crc32(raw), saved_page, crc32(header[:84]))
        pixels = struct.unpack("<4000H", raw)
        assert len(set(pixels)) > 2, "thumbnail has no gameplay detail"
        assert all(portrait(trial.tv, 38+2*(i%80), 155+2*(i//80)) == pixel
                   for i, pixel in enumerate(pixels))
        picture(Path("build/Picobrain-state.png"), trial.tv)
    return check


def slot_placeholder(trial):
    assert portrait(trial.tv, 112, 204) == 0xb5dc


def screen_in(region):
    def screen(trial):
        assert portrait(trial.tv, 44, 24) == 0x08a8, "native scaling did not leave a border"
        assert portrait(trial.tv, 155, 126) != 0x08a8, "native scaling lost game pixels"
        assert trial.region == region, trial.region
    return screen


native = screen_in((58, 80, 224, 320))
full = screen_in((0, 0, 854, 480))


def main(nm, boot):
    pack = Path("build/DEMO.BIN").read_bytes()
    capture_mode = UvcControls(sd_disk(pack, nested=True), [
        None, *keys("E"), None, *keys(("UVC",)), uvc_layout,
        (120, 100), None, recorded_pen(0x2f8, 0x3f3),
        (160, 400), None, recorded_pen(0x1fc, 0x2f7),
        *keys("H"), portrait_layout,
    ])
    run(nm, boot, mode="empty", scenario=capture_mode, fast_ram=True, autoboot=False)

    direct_pages = [action for number in (6, 0, 1, 3, 2, 4, 5)
                    for action in (*keys(str(number)), page(number))]
    live = LiveControls(sd_disk(pack), [
        None, audio_notice(False), *keys("A"), audio_notice(True),
        *keys("+-+"), live_volume, audio_notice(True),
        *([None]*43), audio_notice(False),
        *direct_pages,
        (124, 576), None, recorded_pen(0x3d8, 0x3f3),
        (160, 649), None, recorded_pen(0x1fc, 0x2f7),
        *keys("R"), direction(8),
        *keys("H"), horizontal, *keys("R"), direction(1),
        (240, 426), None, pen_inactive,
        *keys("B"), (140, 160), None, horizontal,
        *keys("H"), page(5),
        (160, 649), None, recorded_pen(0x1fc, 0x2f7),
        *keys("BB"), page(5),
    ])
    run(nm, boot, scenario=live, fast_ram=True, lcd_pipeline=True)
    assert live.started == [8, 9, 9] and live.stream and live.writes > 0
    diagnostic_disk = sd_disk(pack)
    diagnostics = Diagnostics(diagnostic_disk, [
        None, fps_overlay(False),
        *keys("BDDE" + "DDEDEBB"),  # PEN CHECK and DEBUG INFO.
        (124, 500), pen_footnote(0x052a), None,
        (160, 649), pen_footnote(0xf420), None,
        *([None]*32), fps_overlay(True),
        *keys("H"), audio_notice(False, landscape=True), *keys("+"),
        audio_notice(True, landscape=True), *([None]*43),
        fps_overlay(True, landscape=True), audio_notice(False, landscape=True), *keys("H"),
    ])
    run(nm, boot, scenario=diagnostics, fast_ram=True)
    assert diagnostics.debug_windows == {(24, 468, 40, 12), (4, 4, 32, 22)}
    reboot = MenuTrial(diagnostic_disk, [
        None, (124, 500), pen_footnote(0x052a), None,
        *keys("BDDE" + "DDDEBB"),  # Disable only DEBUG INFO.
        fps_overlay(False), (160, 649), pen_footnote(0xf420), None,
    ])
    run(nm, boot, scenario=reboot, fast_ram=True)
    capture_disk = sd_disk(pack, screenshots=True)
    capture = Screenshots(capture_disk, [
        None, *keys("M"), lambda trial: trial.fill_directory(),
        *keys("H"), lambda trial: setattr(trial, "fail_write", True), *keys("MM"),
    ])
    run(nm, boot, scenario=capture, fast_ram=True, check_alignment=True, lcd_pipeline=True)
    capture.check_images()
    scroll = MenuTrial(sd_disk(pack, extra=16), [
        None, waiting_for_selection,
        (444, 175), (260, 645), scrolled_to(9), None,
        (444, 138), None, scrolled_to(0),
        (444, 655), None, scrolled_to(9),
        (135, 638), None, cartridge_name(b"EXTRA15.BIN"),
    ], writing=False)
    run(nm, boot, mode="empty", scenario=scroll, autoboot=False)
    assert scroll.loads == 1
    library = MenuTrial(sd_disk(pack, nested=True), [
        "E", None, waiting_for_selection, *keys("E"), book_pixel(0xf800),
        *keys("X"), page(1), book_pixel(0x07e0),
        *keys("BDED" + "E"),  # Selecting B fails because its matching book is invalid.
        *keys("BB"), page(1), book_pixel(0x07e0),
    ], writing=False)
    # Emulate the new boot setting against stale packed ROM data from an older loader.
    run(nm, boot, mode="story", scenario=library, autoboot=False, fast_ram=True)
    assert library.loads == 1
    disk = sd_disk(pack)
    first = MenuTrial(disk, [
        None, (315, 323), None, *keys("B"),
        lambda trial: picture(Path("build/Picobrain-menu.png"), trial.tv),
        (140, 235), None, "E", None,
        cartridge_name(b"Pico Storybook Sample.BIN"),
        *keys("BDDEEBB"), native,  # Only the native game area is transferred.
        *keys("BDDEDEBB"), full,
        *keys("BDDDE" + "D"*6 + "ECBB"),  # NEXT PAGE bound to C.
        *keys("TX"), page(0), *keys("C"), page(1),
        *keys("BDDDDEE"),  # Save page 1.
        slot_image(0, 1),
        *keys("BBCC"), page(3),
        *keys("BDDDDEE"),  # Save another generation.
        slot_image(1, 3),
        *keys("BDDDDDDEDE"), page(0),  # Confirm reset.
        *keys("BDDDDD" + "EE"), page(3),
        *keys("BDE" + "DD" + "E"),  # Reject the broken ROM.
        *keys("UE"), page(0), cartridge_name(b"RAW.PCO"),
        *keys("BDDDDD" + "EE"), page(0),  # Reject a state from the other ROM.
    ])
    run(nm, boot, scenario=first)
    assert first.loads == 4 and first.resets == 1, (first.loads, first.resets)
    assert first.restores == [True, False], first.restores
    assert first.saved and first.writes < 500, first.writes
    assert first.shared_key_seen, "could not sample the SD-shared keyboard column"
    # A damaged thumbnail leaves the newest saved state loadable.
    damaged = {**disk, THUMB_BASE+16: bytearray(disk[THUMB_BASE+16])}
    damaged[THUMB_BASE+16][100] ^= 1
    restore_with_no_image = MenuTrial(damaged, [
        None, *keys("BDDDDDE"), slot_placeholder, *keys("E"), page(3),
    ], writing=False)
    run(nm, boot, scenario=restore_with_no_image)
    assert restore_with_no_image.restores == [True]
    # Simulate an older, dense bank alongside a newer sparse bank. Loading
    # falls back to the dense bank after its newer sibling is corrupted.
    legacy = disk[SAVE+5]
    assert struct.unpack_from("<I", legacy)[0] == 0x32534250
    size = struct.unpack_from("<I", legacy, 16)[0]
    for block in range((size+511)//512):
        word = struct.unpack_from("<I", legacy, 28+4*(block//32))[0]
        if word & (1 << (block%32)):
            disk[SAVE+6+block] = bytearray(512)
    struct.pack_into("<I", legacy, 0, 0x31534250)
    struct.pack_into("<I", legacy, 24, crc32(legacy[:24]))
    legacy[28:] = bytes(512-28)
    disk[SAVE+5+321+1][80] ^= 1
    second = MenuTrial(volume_after_journal(disk), [
        None, full, *keys("X"), page(0), *keys("C"), page(1),
        *keys("BDDDDD" + "EE"), page(1),  # Earlier bank after reboot.
    ], writing=False, expected=first.saved)
    run(nm, boot, scenario=second)
    assert second.restores == [True]
    fallback = MenuTrial(sd_disk(pack), [None]*7, writing=False)
    run(nm, boot, mode="invalid", scenario=fallback)
    assert fallback.loads == 1 and fallback.page == 0

    calibrated_card = sd_disk(pack)
    legacy_settings = bytes([1, 0, 0, 0, 1, 2, 3, 4, 5, 14, 7, 8])
    legacy_header = bytearray(512)
    struct.pack_into("<6I", legacy_header, 0, 0x31534250, 1, 0, 0,
                     len(legacy_settings), crc32(legacy_settings))
    struct.pack_into("<I", legacy_header, 24, crc32(legacy_header[:24]))
    calibrated_card[SAVE+1] = legacy_header
    calibrated_card[SAVE+2] = bytearray(legacy_settings.ljust(512, b"\0"))
    calibration = MenuTrial(calibrated_card, [
        None, *keys("C"), page(1),
        *keys("B" + "D"*7 + "E"),
        (56, 128), None, (423, 128), None, (56, 736), None,
        *keys("D"*8 + "EEDRDEBB"), *keys("C"), page(2),
    ])
    run(nm, boot, scenario=calibration)
    settings = calibrated_card[SAVE+4]
    assert settings[0] == 4 and settings[9] == 14 and settings[28] == 0
    assert settings[12] == 1 and settings[13] == 1, settings[:14]
    assert settings[26:28] == bytes([8, 9]), settings[26:28]
    assert calibration.tone_tests == [(1, 9, calibration.writes)], calibration.tone_tests
    print("ARM926 menu, pen/FPS diagnostics, screenshots, thumbnails, ROM fallback, remapping, "
          "calibration, audio test and SD persistence: OK")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)

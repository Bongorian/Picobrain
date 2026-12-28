"""Run the linked ARM926 firmware against synthetic SH5 display/input hardware."""
from pathlib import Path
import struct
import subprocess
import sys
import zlib
from zipfile import ZipFile

from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_MODE_ARM, Uc
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0,
                               UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_SP, UC_CPU_ARM_926)

BASE, PACK, DEMO, DTB = 0x42000000, 0x43000000, 0x43800000, 0x47b65000
LCD, TIMER, PIN, ADC = 0x80030000, 0x8001c0c0, 0x80018000, 0x80050000
W, H = 854, 480
FULL_BYTES = W * H * 2
TV_WINDOW = (20, 40, 300, 400)


def portrait(raw, x, y):
    return struct.unpack_from("<H", raw, 2*((H-1-x)*W+y))[0]


def picture(path, raw):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name+data))

    rgb = bytearray()
    for y in range(W):
        rgb.append(0)
        for x in range(H):
            pixel = portrait(raw, x, y)
            rgb.extend(((pixel >> 11)*255//31, (pixel >> 5 & 63)*255//63, (pixel & 31)*255//31))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" +
                     chunk(b"IHDR", struct.pack(">IIBBBBB", H, W, 8, 2, 0, 0, 0)) +
                     chunk(b"IDAT", zlib.compress(rgb)) + chunk(b"IEND", b""))


def device_tree(model, boot):
    if boot:
        with ZipFile(boot) as archive:
            return archive.read(f"imx28-pwsh{model}.dtb")

    # The test board only needs the root compatible property for model detection.
    compatible = f"sharp,pw-sh{model}".encode() + b"\0"
    names = b"compatible\0"
    reserve = bytes(16)
    tree = struct.pack(">5I", 1, 0, 3, len(compatible), 0)
    tree += compatible + bytes(-len(compatible) % 4) + struct.pack(">2I", 2, 9)
    tree_offset = 40 + len(reserve)
    names_offset = tree_offset + len(tree)
    header = struct.pack(">10I", 0xd00dfeed, names_offset + len(names), tree_offset,
                         names_offset, 40, 17, 16, 0, len(names), len(tree))
    return header + reserve + tree + names


def check_audio_timing(cpu, addresses):
    stack = addresses["stack_top"]
    spans = []

    def record(uc, *_):
        spans.append((uc.reg_read(UC_ARM_REG_R0), uc.reg_read(UC_ARM_REG_R1)))

    for name in ("PicoPicoPCMUpdate", "SN76496Update"):
        address = addresses[name]
        cpu.hook_add(UC_HOOK_CODE, record, begin=address, end=address)

    def call(name, arg=0):
        cpu.reg_write(UC_ARM_REG_SP, stack)
        cpu.reg_write(UC_ARM_REG_LR, stack)
        cpu.reg_write(UC_ARM_REG_R0, arg)
        cpu.emu_start(addresses[name], stack, count=300000)
        assert cpu.reg_read(UC_ARM_REG_PC) == stack, name
        return cpu.reg_read(UC_ARM_REG_R0)

    length = 44100 // call("emulator_fps")
    call("PsndStartFrame")
    for chip in ("PSG", "PCM"):
        call("PsndDo" + chip, 0x7fffffff)
        call("PsndDo" + chip, 1)
    call("PsndGetSamples")
    assert spans == [(addresses["samples"], length)] * 2, spans


def check_live_gain(cpu, addresses):
    state = {}
    writes = []

    def return_value(uc, value):
        uc.reg_write(UC_ARM_REG_R0, value)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))

    def codec_write(uc, *_):
        register, value = uc.reg_read(UC_ARM_REG_R0), uc.reg_read(UC_ARM_REG_R1)
        state[register] = value
        writes.append((register, value))
        return_value(uc, 1)

    def codec_read(uc, *_):
        return_value(uc, state[uc.reg_read(UC_ARM_REG_R0)])

    def feed(uc, *_):
        return_value(uc, 1)

    for name, callback in (("codec_write", codec_write), ("codec_read", codec_read), ("feed_dma", feed)):
        cpu.hook_add(UC_HOOK_CODE, callback, begin=addresses[name], end=addresses[name])

    def level(route, start_level, next_level, expected):
        writes.clear()
        cpu.mem_write(addresses["active_route"], bytes([route]))
        cpu.mem_write(addresses["active_level"], struct.pack("<I", start_level))
        cpu.mem_write(addresses["dma_on"], b"\1")
        stack = addresses["stack_top"]
        cpu.reg_write(UC_ARM_REG_SP, stack)
        cpu.reg_write(UC_ARM_REG_LR, stack)
        cpu.reg_write(UC_ARM_REG_R0, next_level)
        cpu.emu_start(addresses["audio_set_level"], stack, count=5000)
        assert cpu.reg_read(UC_ARM_REG_PC) == stack
        assert writes == expected, writes
        assert cpu.mem_read(addresses["dma_on"], 1) == b"\1"

    level(0, 15, 16, [(0x3e, 0xfe)])
    level(0, 16, 17, [(0x3a, 8)])
    level(0, 17, 18, [(0x3a, 9)])
    level(0, 18, 19, [])
    level(1, 23, 24, [(0x3e, 0xfe)])
    level(1, 24, 25, [])


def run(nm, boot=None, mode="demo", model=5, force_full=False, lcd_fault=False,
        pal=False, scenario=None, slow_input=False, check_alignment=False, fast_ram=False,
        lcd_pipeline=False, autoboot=True):
    image = Path("build/brain.zImage").read_bytes()
    assert struct.unpack_from("<III", image, 36) == (0x016f2818, BASE, BASE+len(image))
    addresses, sizes = {}, {}
    for line in subprocess.check_output([nm, "-S", "build/brain.elf"], text=True).splitlines():
        fields = line.split()
        if len(fields) in (3, 4):
            addresses[fields[-1]] = int(fields[0], 16)
        if len(fields) == 4:
            sizes[fields[-1]] = int(fields[1], 16)
    foreign = {"ym2612", "YM2612Init_", "OPLL_new", "OPLL_setRate", "OPLL_reset",
               "PicoSyncZ80", "PicoPortUpdate", "PicoFrameFull", "PicoFrameMS"}
    assert not foreign.intersection(addresses), foreign.intersection(addresses)
    if fast_ram:
        start = addresses["ram_cache_enable"] - BASE
        transition = image[start:start+sizes["ram_cache_enable"]]
        # Unicorn accepts this CP15 encoding, which is absent on ARM926.
        assert all(op & 0x0fff0fff != 0x0e070f95 for op, in struct.iter_unpack("<I", transition))

    dt = device_tree(model, boot)
    story = Path("build/DEMO.BIN").read_bytes()
    if pal:
        # PCO1 header is 48 bytes; the diagnostic's ROM region is at 0x1f0.
        region = 48 + 0x1f0
        story = story[:region] + b"E" + story[region+1:]
    cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    cpu.ctl_set_cpu_model(UC_CPU_ARM_926)
    if check_alignment:
        # U-Boot hands over with SCTLR.A set. Unicorn can still allow
        # unaligned SDRAM reads with the MMU off, so check the bus addresses.
        control = cpu.cpr_read(15, 0, 1, 0, 0, 0, False)
        cpu.cpr_write(15, 0, 1, 0, 0, 0, False, control | 2)

        def aligned_access(uc, _kind, address, size, _value, _data):
            if size in (2, 4, 8) and address % min(size, 4):
                pc = uc.reg_read(UC_ARM_REG_PC)
                raise AssertionError(f"unaligned {size}-byte access at {address:#x}, PC {pc:#x}")

        cpu.hook_add(UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, aligned_access,
                     begin=BASE, end=DTB+0xffff)
    cpu.mem_map(BASE, 0x3000000 if scenario else 0x2000000)
    cpu.mem_map(DTB, 0x10000)
    cpu.mem_map(0x80000000, 0x100000)
    cpu.mem_write(BASE, image)
    cpu.mem_write(DTB, dt)
    story_data = story if mode == "story" else b"BAD!" if mode in ("fallback", "invalid") else b""
    if story_data:
        cpu.mem_write(PACK, story_data)
    boot_version = 0x50424333 if fast_ram else 0x50424332
    cpu.mem_write(PACK-16, struct.pack("<IIII", len(story_data), boot_version, int(force_full),
                                      0x50424131 if autoboot else 0))
    if mode in ("demo", "fallback"):
        cpu.mem_write(DEMO, story)
        cpu.mem_write(DEMO-16, struct.pack("<I", len(story)))
    cpu.reg_write(UC_ARM_REG_R1, 2531)
    cpu.reg_write(UC_ARM_REG_R2, DTB)

    def reg(addr):
        return struct.unpack("<I", cpu.mem_read(addr, 4))[0]

    def setreg(addr, value):
        cpu.mem_write(addr, struct.pack("<I", value))

    if scenario:
        scenario.attach(cpu, addresses, reg, setreg, story)

    elapsed = 0
    frames = []
    panel = bytearray(FULL_BYTES)
    full_frames = []
    lcd_windows = []
    boot_modes = []
    totals = {"video": 0, "ui": 0}
    video_buffers = {addresses["video_pixels"], addresses["video_pixels"] + TV_WINDOW[2]*TV_WINDOW[3]*2}
    dma = None
    packed_while_busy = False
    window = {}
    command = 0
    params = []
    running = mode in ("demo", "fallback", "story")
    count = 25 if mode == "demo" and not (force_full or lcd_fault) else 3
    if slow_input: count = 6
    guest_keys, frame_exit, started = [], None, 0
    inside_frame = False
    pen_history = []
    page_colors = []
    heard_pcm = {"adpcm": False, "psg": False}

    # The held X key advances exactly once. Then exercise a drag across
    # both independently touch-sensitive surfaces with a release in between.
    def input_state():
        if scenario: return False, False, scenario.touch
        if slow_input:
            tapped = inside_frame and len(guest_keys) == 1 and 7000 <= elapsed-started < 45000
            if slow_input == "pen":
                return False, False, (303, 602) if tapped else None
            return False, tapped, None
        n = len(frames)
        key_x = 4 <= n < 8 or 19 <= n < 22
        red = 9 <= n < 19
        touch = (125, 440) if 8 <= n < 12 else (140, 746) if n >= 16 else None
        return key_x, red, touch

    def read(_cpu, _kind, address, _size, _value, _data):
        nonlocal elapsed, dma
        if address == TIMER:
            elapsed += 37
            setreg(TIMER, elapsed)
            if dma and elapsed >= dma[0]:
                _, base, snapshot = dma
                assert cpu.mem_read(base, len(snapshot)) == snapshot
                setreg(LCD, reg(LCD) & ~1)
                dma = None
        elif address == PIN + 0x920:
            setreg(address, reg(PIN + 0x720) & reg(PIN + 0xb20) & (1 << 21))
        elif address == PIN + 0x940:
            x, red, _ = input_state()
            columns = reg(PIN + 0x720) & reg(PIN + 0xb20)
            rows = 0
            if x and columns & (1 << 18):
                rows |= 1 << 7
            if red and columns & (1 << 16):
                rows |= 1 << 4
            setreg(address, rows | (scenario.rows() if scenario else 0))
        elif address == ADC + 0x40:
            setreg(address, int(input_state()[2] is not None))

    def write(_cpu, _kind, address, _size, value, _data):
        nonlocal command, params, dma
        if PIN <= address < PIN+0xc00 or ADC <= address < ADC+0x150 or LCD <= address < LCD+0x70:
            if address & 15 in (4, 8):
                alias_base = address & ~15
                before = reg(alias_base)
                setreg(alias_base, before | value if address & 15 == 4 else before & ~value)

        if address == LCD + 4 and value & (1 << 31):
            setreg(LCD, (reg(LCD) & ~1) | (1 << 30))
        if address == ADC + 4 and value & 64:
            touch = input_state()[2]
            if touch:
                which = reg(ADC+0x140) >> 24 & 15
                result = touch[1]*4095//(W-1) if which == 3 else touch[0]*4095//(H-1)
                setreg(ADC+0xb0, result)
                setreg(ADC+0x10, reg(ADC+0x10) | 64)

        if address == LCD + 4 and value & 1:
            assert dma is None, "new LCD transfer while the previous DMA owns its buffer"
            setreg(LCD, reg(LCD) & ~1)
            width, height = reg(LCD+0x30) & 0xffff, reg(LCD+0x30) >> 16
            pointer = reg(LCD+0x40)
            if (width, height) == (1, 1):
                value = cpu.mem_read(pointer, 1)[0]
                if not reg(LCD) & (1 << 16):
                    command, params = value, []
                elif command in (0x2a, 0x2b):
                    params.append(value)
                    if len(params) == 4:
                        window[command] = ((params[0] << 8) | params[1], (params[2] << 8) | params[3])
                return

            assert command == 0x2c and width % 2 == 0
            (left, right), (top, bottom) = window[0x2a], window[0x2b]
            assert 0 <= left <= right < W and 0 <= top <= bottom < H, window
            assert (width, height) == (right-left+1, bottom-top+1), window
            region = (left, top, width, height)
            raw = bytes(cpu.mem_read(pointer, width*height*2))
            assert addresses["dma_section_start"] <= pointer
            assert pointer + len(raw) <= addresses["dma_section_end"]
            if region == TV_WINDOW:
                assert pointer in video_buffers
            elif region == (106, 16, 642, 448):
                assert pointer == addresses["video_pixels"]
            if lcd_pipeline and region in (TV_WINDOW, (106, 16, 642, 448)):
                setreg(LCD, reg(LCD) | 1)
                dma = (elapsed + 26000, pointer, raw)
            for y in range(height):
                start = ((top+y)*W+left)*2
                panel[start:start+width*2] = raw[y*width*2:(y+1)*width*2]
            lcd_windows.append(region)
            if scenario:
                scenario.lcd(panel, region)
                return
            if len(full_frames) < 2:
                assert len(raw) == FULL_BYTES
                full_frames.append(bytes(panel))
                if len(full_frames) == 2 and not running:
                    cpu.emu_stop()
                return

            if region != TV_WINDOW and not ((force_full or lcd_fault) and len(raw) == FULL_BYTES):
                totals["ui"] += len(raw)
                return
            if lcd_fault == "stuck" and not frames:
                setreg(LCD, reg(LCD) | 1)
            elif lcd_fault and not frames:
                setreg(LCD+0x10, reg(LCD+0x10) | (1 << 25))
            totals["video"] += len(raw)
            frame = bytes(panel)
            frames.append(frame)
            pen_x, pen_y, page = struct.unpack("<III", cpu.mem_read(addresses["PicoPicohw"], 12))
            pen_history.append((pen_x, pen_y, page))
            page_colors.append(portrait(frame, 176, 459))
            if len(frames) >= count:
                cpu.emu_stop()

    def launch_mode(_cpu, _address, _size, _data):
        boot_modes.append(cpu.reg_read(UC_ARM_REG_R1))

    def receive_pcm(_cpu, _address, _size, _data):
        source = cpu.reg_read(UC_ARM_REG_R0)
        samples = cpu.reg_read(UC_ARM_REG_R1)
        if scenario:
            assert samples in (735, 882)
            scenario.audio_lengths.add(samples)
            return
        assert samples == (882 if pal else 735)
        if any(cpu.mem_read(source, samples * 2)):
            channel = "psg" if input_state()[1] else "adpcm"
            heard_pcm[channel] = True

    def frame_started(uc, *_):
        nonlocal inside_frame, started, frame_exit
        inside_frame = True
        started = elapsed
        guest_keys.append(uc.reg_read(UC_ARM_REG_R0))
        if frame_exit is None:
            frame_exit = uc.reg_read(UC_ARM_REG_LR)
            uc.hook_add(UC_HOOK_CODE, frame_finished, begin=frame_exit, end=frame_exit)

    def scanline_poll(_uc, *_):
        nonlocal elapsed
        elapsed += 4000

    def frame_finished(_uc, *_):
        nonlocal inside_frame, elapsed
        inside_frame = False
        elapsed = max(elapsed, started+84000)

    cpu.hook_add(UC_HOOK_MEM_READ, read, begin=0x80000000, end=0x800fffff)
    cpu.hook_add(UC_HOOK_MEM_WRITE, write, begin=0x80000000, end=0x800fffff)
    if lcd_pipeline:
        def pack_started(_cpu, _kind, address, _size, _value, _data):
            nonlocal packed_while_busy
            if dma:
                assert address != dma[1], "CPU wrote into the current LCD buffer"
                packed_while_busy = True

        for base in video_buffers:
            cpu.hook_add(UC_HOOK_MEM_WRITE, pack_started, begin=base, end=base+3)
    cpu.hook_add(UC_HOOK_CODE, receive_pcm, begin=addresses["audio_push"], end=addresses["audio_push"])
    cpu.hook_add(UC_HOOK_CODE, launch_mode, begin=addresses["view_background"], end=addresses["view_background"])
    if slow_input:
        address = addresses["emulator_frame"]
        cpu.hook_add(UC_HOOK_CODE, frame_started, begin=address, end=address)
        address = addresses["emulator_poll_input"]
        cpu.hook_add(UC_HOOK_CODE, scanline_poll, begin=address, end=address)
    cpu.emu_start(BASE, 0, count=450_000_000 if scenario else
                  190_000_000 if running else 10_000_000)
    if fast_ram:
        assert cpu.cpr_read(15, 0, 1, 0, 0, 0, False) & 5 == 5
        table = cpu.cpr_read(15, 0, 2, 0, 0, 0, False) & ~0x3fff
        for address, cached in ((BASE, True), (0x42800000, True), (PACK, True),
                                (addresses["framebuffer"], False),
                                (addresses["lcd_pixels"], False),
                                *((base, False) for base in video_buffers),
                                (addresses["descriptors"], False),
                                (addresses["playback"], False), (LCD, False)):
            index = address >> 20
            section = reg(table+index*4)
            assert section >> 20 == index and section & 0x13 == 0x12
            assert bool(section & 0xc) == cached
        check_audio_timing(cpu, addresses)
        if check_alignment:
            check_live_gain(cpu, addresses)
    if scenario:
        scenario.verify()
        return
    if model != 5:
        assert not lcd_windows
        return
    expected_modes = [] if mode == "empty" else [
        {"invalid": 1, "demo": 2, "fallback": 3, "story": 4}[mode]]
    assert boot_modes == expected_modes, boot_modes
    assert len(full_frames) == 2, len(full_frames)
    if not running:
        assert not frames
        return
    assert len(frames) == count, len(frames)
    if lcd_pipeline:
        assert packed_while_busy, "no next frame was prepared during an LCD transfer"
    if slow_input:
        # A physical button tap during one slow frame reaches the next
        # frame once. A tap where RED used to be has no game action.
        expected = [1] if slow_input == "key" else []
        assert [i for i, held in enumerate(guest_keys) if held & 16] == expected, guest_keys
        assert totals["video"] == count*240000
        return
    if force_full:
        assert totals["video"] == count * FULL_BYTES
        return
    if lcd_fault:
        assert totals["video"] == (count-1) * FULL_BYTES + 240000
        return
    if mode != "demo":
        return
    assert {page for _, _, page in pen_history} == {0, 1, 2}, pen_history
    assert any(0x2f8 <= y <= 0x3d7 for _, y, _ in pen_history), pen_history
    assert any(0x1fc <= y <= 0x2db for _, y, _ in pen_history), pen_history
    assert any(y & 0x8000 for _, y, _ in pen_history[12:16]), pen_history
    assert any(portrait(frame, 139, 745) == 0xffff for frame in frames[16:]), "tablet cursor absent"
    assert any(portrait(frame, 124, 439) == 0xffff for frame in frames[8:12]), "book cursor absent"
    assert len(set(page_colors[2:])) == 3, page_colors
    assert len({portrait(frame, 222, 132) for frame in frames[4:]}) >= 3, "VDP did not reflect pen regions"
    assert all(heard_pcm.values()), heard_pcm
    assert totals["video"] == count*240000
    # Input motion uses an atomic full-screen redraw on SH5.
    assert lcd_windows.count((0, 0, W, H)) > 2
    assert sum(totals.values()) < count*FULL_BYTES*0.65, totals
    if not pal:
        picture(Path("build/Picobrain-boot.png"), full_frames[0])
        picture(Path("build/Picobrain-preview.png"), frames[-1])
    print(f"LCD video {totals['video']//count:,} bytes/frame (was {FULL_BYTES:,}); "
          f"diagnostic total including input redraws {sum(totals.values()):,} bytes")


if __name__ == "__main__":
    nm = sys.argv[1]
    boot = sys.argv[2] if len(sys.argv) > 2 else None
    run(nm, boot)
    run(nm, boot, pal=True)
    run(nm, boot, mode="empty")
    run(nm, boot, mode="invalid")
    run(nm, boot, mode="fallback")
    run(nm, boot, mode="story", check_alignment=True)
    run(nm, boot, mode="story", check_alignment=True, fast_ram=True)
    run(nm, boot, mode="story", pal=True, fast_ram=True)
    run(nm, boot, mode="story", force_full=True)
    run(nm, boot, mode="story", lcd_fault=True)
    run(nm, boot, mode="story", lcd_fault="stuck")
    run(nm, boot, mode="story", fast_ram=True, lcd_pipeline=True)
    run(nm, boot, mode="story", slow_input="key")
    run(nm, boot, mode="story", slow_input="pen")
    run(nm, boot, mode="empty", model=4)
    print("ARM926 bootstrap, LCD, cartridge recovery, pen, page and Pico-only sound (NTSC/PAL): OK")

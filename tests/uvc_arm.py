"""Exercise the linked UVC device code using a synthetic ChipIdea controller."""
from pathlib import Path
import struct
import subprocess
import sys

from unicorn import UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, Uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2
from unicorn.arm_const import UC_ARM_REG_SP, UC_CPU_ARM_926

from arm import BASE, TIMER


USB = 0x80080000
PLL_STATUS = 0x80040010
CMD, STATUS, LIST, PORT = 0x140, 0x144, 0x158, 0x184
SETUP, PRIME, FLUSH, BUSY, COMPLETE, EP0_CONTROL = range(0x1ac, 0x1c4, 4)
CONTROL_IN, VIDEO_IN = 1 << 16, 1 << 17
STOP = 0x42500000


class Controller:
    def __init__(self, addresses, high_speed):
        self.addresses = addresses
        self.cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        self.cpu.ctl_set_cpu_model(UC_CPU_ARM_926)
        self.cpu.mem_map(BASE, 0x1000000)
        self.cpu.mem_map(0x80000000, 0x100000)
        self.cpu.mem_write(BASE, Path("build/brain.zImage").read_bytes())
        self.cpu.hook_add(UC_HOOK_MEM_READ, self.read, begin=USB, end=USB+0x1dc)
        self.cpu.hook_add(UC_HOOK_MEM_WRITE, self.write, begin=USB, end=USB+0x1dc)
        self.cpu.hook_add(UC_HOOK_MEM_READ, self.clock, begin=TIMER, end=TIMER)
        self.cpu.mem_write(PLL_STATUS, struct.pack("<I", 1 << 31))
        self.regs = {PORT: 2 << 26 if high_speed else 0}
        self.pending = {}
        self.now = 0

    def clock(self, cpu, *_):
        self.now += 37
        cpu.mem_write(TIMER, struct.pack("<I", self.now))

    def word(self, address):
        return struct.unpack("<I", self.cpu.mem_read(address, 4))[0]

    def read(self, cpu, _kind, address, _size, _value, _data):
        cpu.mem_write(address, struct.pack("<I", self.regs.get(address-USB, 0)))

    def write(self, _cpu, _kind, address, _size, value, _data):
        reg = address-USB
        if reg in (STATUS, SETUP, COMPLETE):
            self.regs[reg] = self.regs.get(reg, 0) & ~value
        elif reg == FLUSH:
            for bit in (1, CONTROL_IN, VIDEO_IN):
                if value & bit:
                    self.pending.pop(bit, None)
            self.regs[BUSY] = sum(self.pending)
        elif reg == PRIME:
            for bit, index in ((1, 0), (CONTROL_IN, 1), (VIDEO_IN, 3)):
                if not value & bit:
                    continue
                assert bit not in self.pending
                td = self.word(self.regs[LIST]+64*index+8)
                token = self.word(td+4)
                assert td % 32 == 0 and token & 0x80
                self.pending[bit] = (td, self.word(td+8), token >> 16)
            self.regs[BUSY] = sum(self.pending)
        elif reg == CMD:
            self.regs[reg] = value & ~2
        elif reg != PORT:
            self.regs[reg] = value

    def call(self, function, *values):
        self.cpu.reg_write(UC_ARM_REG_SP, self.addresses["stack_top"])
        self.cpu.reg_write(UC_ARM_REG_LR, STOP)
        for reg, value in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2), values):
            self.cpu.reg_write(reg, value)
        self.cpu.emu_start(self.addresses[function], STOP, count=900000)
        assert self.cpu.reg_read(UC_ARM_REG_PC) == STOP, function
        return self.cpu.reg_read(UC_ARM_REG_R0)

    def complete(self, bit, out=None):
        td, start, size = self.pending.pop(bit)
        if out is not None:
            assert size == len(out)
            self.cpu.mem_write(start, out)
        data = bytes(self.cpu.mem_read(start, size))
        self.cpu.mem_write(td+4, bytes(4))
        self.regs[BUSY] = sum(self.pending)
        self.regs[COMPLETE] = self.regs.get(COMPLETE, 0) | bit
        return data

    def setup(self, typ, req, value, index, length):
        base = self.regs[LIST]
        assert base % 2048 == 0
        self.cpu.mem_write(base+40, struct.pack("<BBHHH", typ, req, value, index, length))
        self.regs[SETUP] = 1
        self.call("uvc_poll")

    def control_get(self, typ, req, value, index, length):
        self.setup(typ, req, value, index, length)
        data = self.complete(CONTROL_IN)
        assert self.complete(1) == b""
        return data

    def control_set(self, value, data):
        self.setup(0x21, 1, value, 1, len(data))
        self.complete(1, data)
        self.call("uvc_poll")
        assert self.complete(CONTROL_IN) == b""

    def video_frame(self, source, expected_size, timing_marker=False):
        assert self.call("uvc_frame_due", self.now)
        self.call("uvc_frame", source, self.now, timing_marker)
        self.call("uvc_poll")
        assert VIDEO_IN in self.pending
        # The frame remains pending if the USB host stops reading.
        _, start, size = self.pending[VIDEO_IN]
        first_packet = bytes(self.cpu.mem_read(start, size))
        self.call("uvc_poll")
        assert bytes(self.cpu.mem_read(start, size)) == first_packet, "overwrote DMA buffer"
        assert not self.call("uvc_frame_due", self.now+1000000)
        chunks = []
        fid = None
        while self.pending:
            data = self.complete(VIDEO_IN)
            assert data[0] == 2 and len(data) <= 4098
            if fid is None:
                fid = data[1] & 1
            assert data[1] & 1 == fid
            chunks.append(data[2:])
            eof = data[1] & 2
            self.call("uvc_poll")
            assert bool(eof) == (not self.pending)
        combined = b"".join(chunks)
        assert len(combined) == expected_size
        return fid, combined


def main(nm):
    addresses = {}
    for line in subprocess.check_output([nm, "build/brain.elf"], text=True).splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1] != "U":
            addresses[parts[2]] = int(parts[0], 16)
    for high_speed, width, height, endpoint_size in ((True, 320, 240, 512), (False, 160, 120, 64)):
        host = Controller(addresses, high_speed)
        assert host.call("uvc_open") == 1
        assert not host.call("uvc_frame_due", host.now)
        device = host.control_get(0x80, 6, 0x0100, 0, 64)
        config = host.control_get(0x80, 6, 0x0200, 0, 255)
        assert len(device) == 18 and len(config) == int.from_bytes(config[2:4], "little")
        assert config[-7:] == bytes((7, 5, 0x81, 2, endpoint_size & 255, endpoint_size >> 8, 0))
        host.setup(0, 9, 1, 0, 0)
        assert host.complete(CONTROL_IN) == b""
        probe = host.control_get(0xa1, 0x87, 0x0100, 1, 26)
        assert struct.unpack_from("<I", probe, 4)[0] == (333333 if high_speed else 1000000)
        size, payload_limit = struct.unpack_from("<II", probe, 18)
        assert size == width*height*2 and payload_limit == 4098
        host.control_set(0x0100, probe)
        assert not host.call("uvc_frame_due", host.now)
        host.control_set(0x0200, probe)

        # Emit a 256x224 red source with nonzero offsets and uninitialized margins.
        # Only the active game rectangle should be visible in the UVC pixels.
        source = 0x42400000
        pixels = struct.pack("<320H", *([0x07e0]*32+[0xf800]*256+[0x07e0]*32))
        host.cpu.mem_write(source, struct.pack("<4I", 32, 8, 256, 224)
                           + bytes(8*640) + pixels*224 + bytes(8*640))
        fid, yuy2 = host.video_frame(source, size)
        assert yuy2[:4] == bytes((16,128,16,128))
        step = 1 if high_speed else 2
        start = (8//step*width+32//step)*2
        assert yuy2[start:start+4] == bytes((82,90,82,240))
        host.now += 100000
        next_fid, other = host.video_frame(source, size)
        assert next_fid != fid and yuy2 == other
        start_time = host.now
        if high_speed:
            # With 20 ms game frames, a deadline advances at 30 Hz rather
            # than waiting two PAL frames after every completed frame.
            for elapsed, due in ((20000, False), (40000, True), (60000, False),
                                 (80000, True), (100000, True)):
                host.now = start_time+elapsed
                assert bool(host.call("uvc_frame_due", host.now)) == due
                if due:
                    host.video_frame(source, size)
        host.now += 100000
        _, annotated = host.video_frame(source, size, timing_marker=True)
        def luma(cell):
            return annotated[(16*cell+8)//step*2]
        assert (luma(1), luma(2), luma(19)) == (235, 16, 235)
        assert sum((luma(i+3) > 128) << i for i in range(16)) == (6 if high_speed else 3)
        rows = 8//step
        assert annotated[rows*width*2:] == yuy2[rows*width*2:]
        host.regs[STATUS] = 1 << 6
        host.call("uvc_poll")
        assert not host.call("uvc_frame_due", host.now)
        host.call("uvc_close")
        assert not host.regs[CMD] & 1
    print("ARM926 UVC bulk video: HS/FS descriptors, probe/commit, framing, YUY2 and reset: OK")


if __name__ == "__main__":
    main(sys.argv[1])

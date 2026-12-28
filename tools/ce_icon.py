"""Append a Windows CE icon resource to the unsigned exeopener PE32 image."""
import struct


def u16(data, offset):
    return struct.unpack_from("<H", data, offset)[0]


def u32(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


def aligned(n, boundary):
    return (n + boundary - 1) & -boundary


def icon_resources(ico, section_rva):
    if len(ico) < 22 or struct.unpack_from("<HHH", ico) != (0, 1, 1):
        raise ValueError("Expected an ICO containing one bitmap")
    size, offset = struct.unpack_from("<II", ico, 14)
    if offset != 22 or size != len(ico) - offset or u32(ico, offset) != 40:
        raise ValueError("Expected a classic ICO bitmap")
    group = ico[:14] + struct.pack("<IH", size, 1)
    data = bytearray()
    leaves = []

    def directory(entries):
        start = len(data)
        data.extend(struct.pack("<IIHHHH", 0, 0, 0, 0, 0, len(entries)))
        table = len(data)
        data.extend(bytes(8 * len(entries)))
        for i, (identifier, child) in enumerate(entries):
            if isinstance(child, bytes):
                dest = len(data)
                data.extend(bytes(16))
                leaves.append((dest, child))
            else:
                dest = directory(child) | 0x80000000
            struct.pack_into("<II", data, table + 8*i, identifier, dest)
        return start

    directory([(3, [(1, [(0, ico[offset:])])]), (14, [(101, [(0, group)])])])
    for entry, payload in leaves:
        data.extend(bytes(-len(data) % 4))
        struct.pack_into("<IIII", data, entry, section_rva+len(data), len(payload), 0, 0)
        data.extend(payload)
    return data


def install_icon(source, ico):
    image = bytearray(source)
    pe = u32(image, 0x3c)
    opt = pe + 24
    if image[:2] != b"MZ" or image[pe:pe+4] != b"PE\0\0" or u16(image, opt) != 0x10b:
        raise ValueError("Expected a Windows CE PE32 launcher")
    if u16(image, pe+4) not in (0x1c0, 0x1c2, 0x1c4) or u16(image, opt+68) != 9:
        raise ValueError("Expected an ARM Windows CE executable")
    if struct.unpack_from("<II", image, opt+128) != (0, 0):
        raise ValueError("The launcher has a certificate table")
    if struct.unpack_from("<II", image, opt+112) != (0, 0):
        raise ValueError("The launcher already has a resource section")

    count, opt_size = u16(image, pe+6), u16(image, pe+20)
    section_align, file_align = struct.unpack_from("<II", image, opt+32)
    table = opt + opt_size
    new = table + 40*count
    if new+40 > u32(image, opt+60) or any(image[new:new+40]):
        raise ValueError("No room for another section header")
    if not all(n and not (n & (n-1)) for n in (section_align, file_align)):
        raise ValueError("Invalid PE alignments")

    rva = aligned(u32(image, opt+56), section_align)
    raw = aligned(len(image), file_align)
    resources = icon_resources(ico, rva)
    raw_size = aligned(len(resources), file_align)
    struct.pack_into("<8sIIIIIIHHI", image, new, b".rsrc\0\0\0", len(resources), rva,
                     raw_size, raw, 0, 0, 0, 0, 0x40000040)
    struct.pack_into("<H", image, pe+6, count+1)
    struct.pack_into("<I", image, opt+8, u32(image, opt+8)+raw_size)
    struct.pack_into("<I", image, opt+56, aligned(rva+len(resources), section_align))
    struct.pack_into("<I", image, opt+64, 0)  # optional PE checksum
    struct.pack_into("<II", image, opt+112, rva, len(resources))
    image.extend(bytes(raw-len(image)))
    image.extend(resources)
    image.extend(bytes(raw_size-len(resources)))
    return bytes(image)

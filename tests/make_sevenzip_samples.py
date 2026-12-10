#!/usr/bin/env python3
"""make_sevenzip_samples.py -- writes tests/sevenzip_samples.h: small synthetic .7z archives (made-up bytes, no game
data) for tests/test_launcher_hdpack.cpp, packed with LZMA2 and LZMA by Python's lzma module (liblzma), the encoders
the port does not carry. Run it again only to change the samples:  python3 tests/make_sevenzip_samples.py

Sample 1 (kSample1): one solid LZMA2 folder (3 MB that spans more than one LZMA2 chunk, a small file of noise, a name
with an accented letter and one outside the BMP), a folder and an empty file, the header packed with LZMA ("encoded").
Sample 2 (kSample2): one LZMA folder, two files, a plain header with Windows attributes.
Also kLzma2Raw: sample 1's LZMA2 stream alone (the test appends stored chunks to it)."""
import lzma
import os
import struct
import sys
import zlib


def num(v):
    """7z's variable-length number"""
    for n in range(9):
        if n == 8 or v < (1 << (7 * (n + 1))):
            break
    if n == 0:
        return bytes([v])
    if n == 8:
        return b"\xff" + struct.pack("<Q", v)
    first = (0xFF << (8 - n)) & 0xFF
    hi = v >> (8 * n)
    return bytes([first | hi]) + (v & ((1 << (8 * n)) - 1)).to_bytes(n, "little")


def bitvec(bits):
    out = bytearray()
    for i in range(0, len(bits), 8):
        b = 0
        for k, x in enumerate(bits[i:i + 8]):
            if x:
                b |= 0x80 >> k
        out.append(b)
    return bytes(out)


def crc(b):
    return zlib.crc32(b) & 0xFFFFFFFF


def lzma2_props(dict_size):
    for p in range(41):
        d = (2 | (p & 1)) << (p // 2 + 11)
        if d >= dict_size:
            return p
    return 40


def pack_lzma2(data, dict_size):
    c = lzma.LZMACompressor(lzma.FORMAT_RAW, filters=[{"id": lzma.FILTER_LZMA2, "dict_size": dict_size, "preset": 6}])
    return c.compress(data) + c.flush(), b"\x21", bytes([lzma2_props(dict_size)])


def pack_lzma(data, dict_size):
    c = lzma.LZMACompressor(lzma.FORMAT_RAW, filters=[{"id": lzma.FILTER_LZMA1, "dict_size": dict_size, "lc": 3, "lp": 0, "pb": 2}])
    props = bytes([(2 * 5 + 0) * 9 + 3]) + struct.pack("<I", dict_size)
    return c.compress(data) + c.flush(), b"\x03\x01\x01", props


def streams_info(pack_pos, packed, method, props, unpack, folder_crc, sub_sizes=None, sub_crcs=None):
    s = b"\x06" + num(pack_pos) + num(1) + b"\x09" + num(len(packed)) + b"\x00"
    s += b"\x07\x0b" + num(1) + b"\x00"
    s += num(1) + bytes([len(method) | 0x20]) + method + num(len(props)) + props
    s += b"\x0c" + num(unpack)
    if folder_crc is not None:
        s += b"\x0a\x01" + struct.pack("<I", folder_crc)
    s += b"\x00"
    if sub_sizes is not None:
        s += b"\x08\x0d" + num(len(sub_sizes))
        if len(sub_sizes) > 1:
            s += b"\x09" + b"".join(num(x) for x in sub_sizes[:-1])
        s += b"\x0a\x01" + b"".join(struct.pack("<I", x) for x in sub_crcs) + b"\x00"
    return s + b"\x00"


def files_info(items, attrs=None):
    """items: (name, data or None for a folder, empty-file flag)"""
    n = len(items)
    empty = [d is None or len(d) == 0 for _, d in items]
    s = num(n)
    if any(empty):
        s += num(0x0E) + num(len(bitvec(empty))) + bitvec(empty)
        ef = [d is not None for (_, d), e in zip(items, empty) if e]
        if any(ef):
            s += num(0x0F) + num(len(bitvec(ef))) + bitvec(ef)
    names = b"\x00" + b"".join(nm.encode("utf-16-le") + b"\x00\x00" for nm, _ in items)
    s += num(0x11) + num(len(names)) + names
    if attrs is not None:
        a = b"\x01\x00" + b"".join(struct.pack("<I", x) for x in attrs)
        s += num(0x15) + num(len(a)) + a
    return s + b"\x00"


def archive(items, pack, dict_size, encode_header, attrs=None):
    files = [d for _, d in items if d]
    data = b"".join(files)
    packed, method, props = pack(data, dict_size)
    header = b"\x01\x04" + streams_info(0, packed, method, props, len(data), None, [len(d) for d in files], [crc(d) for d in files])
    header += b"\x05" + files_info(items, attrs) + b"\x00"
    body = packed
    if encode_header:
        hp, hm, hprops = pack_lzma(header, 1 << 16)
        enc = b"\x17" + streams_info(len(body), hp, hm, hprops, len(header), crc(header))
        body += hp
        header = enc
    start = struct.pack("<QQI", len(body), len(header), crc(header))
    return b"7z\xbc\xaf\x27\x1c\x00\x04" + struct.pack("<I", crc(start)) + start + body + header, packed


def noise(n, seed):
    out = bytearray()
    x = seed
    for _ in range(n):
        x = (x * 1103515245 + 12345) & 0x7FFFFFFF
        out.append((x >> 16) & 0xFF)
    return bytes(out)


def big_file():
    block = bytes(range(256)) * 16   # 4 KB
    out = bytearray()
    for k in range(3 * 1024 * 1024 // len(block)):
        b = bytearray(block)
        b[k % 4096] = k & 0xFF
        out += b
    return bytes(out)


def c_array(name, b):
    lines = [f"inline constexpr unsigned char {name}[] = {{"]
    for i in range(0, len(b), 24):
        lines.append("    " + ", ".join(f"0x{x:02x}" for x in b[i:i + 24]) + ",")
    lines.append("};")
    return "\n".join(lines)


def main():
    s1_items = [
        ("SLUS-21050", None),
        ("SLUS-21050/replacements/0123456789abcdef-00000001.dds", big_file()),
        ("SLUS-21050/replacements/UI/ui-00000002.png", noise(5000, 7)),
        ("SLUS-21050/notes/café \U0001F600.txt", b"made-up text for the test\n" * 3),
        ("SLUS-21050/empty-dir", None),
        ("SLUS-21050/empty.txt", b""),
    ]
    s1, raw = archive(s1_items, pack_lzma2, 1 << 22, True)
    s2_items = [("pack/a.bin", noise(3000, 1) * 4), ("pack/b.txt", b"hello from sample two\n" * 50)]
    s2, _ = archive(s2_items, pack_lzma, 1 << 16, False, attrs=[0x20, 0x20])
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "sevenzip_samples.h")
    with open(out, "w", encoding="utf-8") as f:
        f.write("// sevenzip_samples.h -- made by tests/make_sevenzip_samples.py (see there): synthetic .7z archives, no game data\n")
        f.write("#ifndef TESTS_SEVENZIP_SAMPLES_H\n#define TESTS_SEVENZIP_SAMPLES_H\n\n")
        f.write(f"// kSample1: CRC-32 of the 3 MB file {crc(s1_items[1][1]):#010x}, of the noise file {crc(s1_items[2][1]):#010x}\n")
        f.write(c_array("kSample1", s1) + "\n\n")
        f.write(c_array("kSample2", s2) + "\n\n")
        f.write(c_array("kLzma2Raw", raw) + "\n\n")
        f.write("#endif\n")
    print(f"{out}: sample 1 {len(s1)} bytes, sample 2 {len(s2)} bytes, LZMA2 stream {len(raw)} bytes", file=sys.stderr)


if __name__ == "__main__":
    main()

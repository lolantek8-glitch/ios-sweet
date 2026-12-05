#!/usr/bin/env python3
"""Bisect tool: wrap the shim inside the stock (known-good) Linux Image.
The stock header stays intact; only code0 becomes a branch to the shim,
which is appended at a 64K-aligned offset (the shim is position independent).
usage: merlin-hybrid.py STOCK_BOOT SHIM_IMAGE OUT_IMAGE"""
import struct, sys, zlib

stock, shim, out = sys.argv[1:4]
d = open(stock, 'rb').read()
k_size = struct.unpack_from('<I', d, 8)[0]
lin = bytearray(zlib.decompressobj(16 + 15).decompress(d[2048:2048 + k_size]))
sh = open(shim, 'rb').read()
off = (len(lin) + 0xffff) & ~0xffff
image_size = struct.unpack_from('<Q', lin, 16)[0]
assert off + len(sh) <= image_size, 'shim would overlap the stock bss area: grow image_size'
entry = off + struct.unpack_from('<I', sh, 0)[0] * 0 + 0x800  # shim _start is at +0x800
assert sh[0x800:0x804] == bytes.fromhex('df4f03d5'), 'shim _start not at 0x800 (msr daifset)'
lin += bytes(off - len(lin)) + sh
struct.pack_into('<I', lin, 0, 0x14000000 | (entry >> 2))  # b entry
open(out, 'wb').write(lin)
print(f'{out}: stock {len(lin)-len(sh)-(off-len(lin)+len(sh)) if False else off:#x} shim at {off:#x}, entry {entry:#x}')

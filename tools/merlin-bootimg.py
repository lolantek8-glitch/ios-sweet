#!/usr/bin/env python3
"""Repack a merlin boot.img v2: keep the stock header (load addresses, the
bootopt=64S3 cmdline MTK LK needs, DTB) and swap in our kernel + ramdisk.
usage: merlin-bootimg.py STOCK_BOOT KERNEL RAMDISK OUT"""
import hashlib, struct, sys

stock, kernel, ramdisk, out = sys.argv[1:5]
d = open(stock, 'rb').read()
assert d[:8] == b'ANDROID!', 'not a boot image'
hdr = bytearray(d[:1660])
k_size, _, r_size, _, s_size, _, _, page, hver = struct.unpack_from('<9I', d, 8)
assert hver == 2 and s_size == 0, (hver, s_size)
pad = lambda n: (n + page - 1) // page * page
rdo_size = struct.unpack_from('<I', d, 1632)[0]
dtb_size = struct.unpack_from('<I', d, 1648)[0]
assert rdo_size == 0
dtb_off = page + pad(k_size) + pad(r_size)
dtb = d[dtb_off:dtb_off + dtb_size]
assert dtb[:4] == b'\xd0\x0d\xfe\xed', 'stock dtb not found'

k = open(kernel, 'rb').read()
r = d[page + pad(k_size):page + pad(k_size) + r_size] if ramdisk == 'stock' else open(ramdisk, 'rb').read()
struct.pack_into('<I', hdr, 8, len(k))
struct.pack_into('<I', hdr, 16, len(r))
# id = SHA-1 over each part and its size, as AOSP mkbootimg v2 does
h = hashlib.sha1()
for part in (k, r, b'', b'', dtb):
    h.update(part); h.update(struct.pack('<I', len(part)))
hdr[576:608] = h.digest() + bytes(12)
blob = bytearray(hdr) + bytes(page - len(hdr))
for part in (k, r, dtb):
    blob += part + bytes(pad(len(part)) - len(part))
open(out, 'wb').write(blob)
print(f'{out}: kernel {len(k)} ramdisk {len(r)} dtb {len(dtb)} page {page}')

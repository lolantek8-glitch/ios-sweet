#!/usr/bin/env python3
"""Android sparse image holding only some byte ranges of a raw image (the rest
DONT_CARE), to rewrite part of a partition with fastboot.
  sparse-ranges.py RAW OUT.simg START:END [START:END ...] [--no-tail-skip]
Offsets are hex or decimal, 4 KiB aligned. Total size = RAW's size.
"""
import struct, sys

BLK = 4096


def main():
    raw, out = sys.argv[1], sys.argv[2]
    ranges = sorted(tuple(int(x, 0) for x in a.split(':')) for a in sys.argv[3:] if ':' in a)
    with open(raw, 'rb') as f:
        f.seek(0, 2)
        total = f.tell() // BLK
        chunks, pos = [], 0
        for s, e in ranges:
            assert s % BLK == 0 and e % BLK == 0 and pos <= s < e <= total * BLK, (s, e)
            if s > pos:
                chunks.append((0xCAC3, (s - pos) // BLK, b''))
            f.seek(s)
            chunks.append((0xCAC1, (e - s) // BLK, f.read(e - s)))
            pos = e
        if pos < total * BLK and '--no-tail-skip' not in sys.argv:
            chunks.append((0xCAC3, total - pos // BLK, b''))
    with open(out, 'wb') as o:
        o.write(struct.pack('<IHHHHIIII', 0xED26FF3A, 1, 0, 28, 12, BLK,
                            sum(c[1] for c in chunks), len(chunks), 0))
        for t, n, data in chunks:
            o.write(struct.pack('<HHII', t, 0, n, 12 + len(data)))
            o.write(data)
    print(out, len(chunks), 'chunks,', sum(len(c[2]) for c in chunks) >> 10, 'KiB data')


if __name__ == '__main__':
    main()

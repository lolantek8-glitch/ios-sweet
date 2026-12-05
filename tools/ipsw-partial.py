#!/usr/bin/env python3
"""Fetch single members of a remote IPSW (a ZIP) with HTTP range requests,
without downloading the whole archive.
  ipsw-partial.py URL                 list the members
  ipsw-partial.py URL OUTDIR roots    the OS / SystemOS / AppOS dmgs named in
                                      BuildManifest.plist (first identity)
"""
import os, plistlib, shutil, sys, urllib.request, zipfile


class HTTPRangeFile:
    """Seekable read-only file over HTTP range requests (what zipfile needs)."""

    def __init__(self, url):
        self.url, self.pos = url, 0
        req = urllib.request.Request(url, method='HEAD')
        with urllib.request.urlopen(req) as r:
            self.size = int(r.headers['Content-Length'])

    def seekable(self):
        return True

    def tell(self):
        return self.pos

    def seek(self, off, whence=0):
        self.pos = {0: off, 1: self.pos + off, 2: self.size + off}[whence]
        return self.pos

    def read(self, n=-1):
        if n is None or n < 0:
            n = self.size - self.pos
        n = min(n, self.size - self.pos)
        if n <= 0:
            return b''
        req = urllib.request.Request(self.url, headers={'Range': f'bytes={self.pos}-{self.pos + n - 1}'})
        with urllib.request.urlopen(req) as r:
            data = r.read()
        assert len(data) == n, (len(data), n)
        self.pos += n
        return data


def main():
    url = sys.argv[1]
    z = zipfile.ZipFile(HTTPRangeFile(url))
    if len(sys.argv) == 2:
        for i in z.infolist():
            print(f'{i.file_size >> 20:7} MiB  {i.filename}')
        return
    out = sys.argv[2]
    manifest = plistlib.loads(z.read('BuildManifest.plist'))
    m = manifest['BuildIdentities'][0]['Manifest']
    want = {k: m[k]['Info']['Path'] for k in ('OS', 'Cryptex1,SystemOS', 'Cryptex1,AppOS') if k in m}
    os.makedirs(out, exist_ok=True)
    for key, name in want.items():
        dst = os.path.join(out, name)
        size = z.getinfo(name).file_size
        if os.path.exists(dst) and os.path.getsize(dst) == size:
            print(f'{key}: {name} already there')
            continue
        print(f'{key}: {name} ({size >> 20} MiB)', flush=True)
        # zipfile reads the member in chunks; 8 MiB copies keep range requests large
        with z.open(name) as src, open(dst + '.part', 'wb') as f:
            shutil.copyfileobj(src, f, 8 << 20)
        os.rename(dst + '.part', dst)
    print(' '.join(os.path.join(out, want[k]) for k in ('OS', 'Cryptex1,SystemOS', 'Cryptex1,AppOS') if k in want))


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""Convert frame-trace pass snapshots (<seq>-<rt|ds>-<id>-<W>x<H>-f<fmt>.raw) to PNG.
Depth (f19-22, stored as R32F) is drawn so that near = bright, with the range stretched over the values
present below 1.0. Usage: snap2png.py <snaps-dir> [--stats]"""
import sys, re, pathlib
import struct, zlib
import numpy as np

class Image:
    """Minimal RGB PNG writer (no third-party imaging dependency)."""
    def __init__(self, a):
        self.a = np.ascontiguousarray(a, dtype=np.uint8)
    @staticmethod
    def fromarray(a):
        return Image(a)
    def save(self, path):
        h, w, _ = self.a.shape
        raw = b''.join(b'\x00' + self.a[y].tobytes() for y in range(h))
        def chunk(t, d):
            return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
        with open(path, 'wb') as f:
            f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                    + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))

def half(a):
    return a.view(np.float16).astype(np.float32)

def load(p):
    m = re.search(r'-(\d+)x(\d+)-f(\d+)\.raw$', p.name)
    w, h, f = map(int, m.groups())
    b = np.fromfile(p, dtype=np.uint8)
    if f in (19, 20, 21, 22, 39, 40, 41):
        return 'depth' if f <= 22 else 'r32f', b.view(np.float32).reshape(h, w)
    if f in (27, 28, 29, 30, 31, 32, 87, 88, 90, 91):
        img = b.reshape(h, w, 4).copy()
        if f in (87, 88, 90, 91):
            img = img[..., [2, 1, 0, 3]]
        return 'rgba8', img
    if f in (9, 10, 11, 12, 13, 14):
        return 'rgba16f', half(b).reshape(h, w, 4)
    if f in (2,):
        return 'rgba32f', b.view(np.float32).reshape(h, w, 4)
    if f in (33, 34, 35, 36, 37, 38):
        return 'rg16', b.view(np.uint16).reshape(h, w, 2)
    return None, None

def to_img(kind, a):
    if kind == 'rgba8':
        return Image.fromarray(a[..., :3])
    if kind in ('depth', 'r32f'):
        v = a.copy()
        fin = np.isfinite(v)
        sel = fin & (v < 1.0) if kind == 'depth' else fin
        if sel.any():
            lo, hi = np.percentile(v[sel], 0.5), np.percentile(v[sel], 99.5)
            n = np.clip((v - lo) / max(hi - lo, 1e-9), 0, 1)
            if kind == 'depth':
                n = 1 - n
                n[v >= 1.0] = 0
        else:
            n = np.zeros_like(v)
        out = (n * 255).astype(np.uint8)
        rgb = np.stack([out] * 3, -1)
        rgb[~fin] = [255, 0, 255]
        return Image.fromarray(rgb)
    if kind in ('rgba16f', 'rgba32f'):
        c = a[..., :3]
        bad = ~np.isfinite(c).all(-1)
        c = np.nan_to_num(c, nan=0, posinf=0, neginf=0)
        c = c / (1 + c)
        rgb = (np.clip(c, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8)
        rgb[bad] = [255, 0, 255]
        return Image.fromarray(rgb)
    if kind == 'rg16':
        z = np.zeros(a.shape[:2], np.uint8)
        return Image.fromarray(np.stack([(a[..., 0] >> 8).astype(np.uint8), (a[..., 1] >> 8).astype(np.uint8), z], -1))

def main():
    d = pathlib.Path(sys.argv[1])
    for p in sorted(d.glob('[0-9]*.raw')):
        kind, a = load(p)
        if kind is None:
            print(f'{p.name}: unsupported format'); continue
        if '--stats' in sys.argv:
            fa = a.astype(np.float64)
            nonfin = int((~np.isfinite(fa)).sum())
            print(f'{p.name}: {kind} min {np.nanmin(fa):.6g} max {np.nanmax(fa):.6g} mean {np.nanmean(fa):.6g} nonfinite {nonfin}')
        to_img(kind, a).save(p.with_suffix('.png'))

main()

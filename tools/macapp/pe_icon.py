"""Extract the main icon of a Windows PE (.exe) as a .ico file. Usage: pe_icon.py game.exe out.ico"""
import struct, sys

def main(exe, out):
    d = open(exe, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    nsec = struct.unpack_from('<H', d, pe + 6)[0]
    optsz = struct.unpack_from('<H', d, pe + 20)[0]
    opt = pe + 24
    rva_rsrc, _ = struct.unpack_from('<II', d, opt + 112 + 2 * 8)  # data directory 2 (PE32+)
    secs = [struct.unpack_from('<8sIIII', d, opt + optsz + 40 * i) for i in range(nsec)]
    def off(rva):
        for _, vsz, va, rsz, ptr in secs:
            if va <= rva < va + max(vsz, rsz):
                return rva - va + ptr
        raise ValueError(hex(rva))
    base = off(rva_rsrc)
    def entries(o):
        n1, n2 = struct.unpack_from('<HH', d, base + o + 12)
        for i in range(n1 + n2):
            name, data = struct.unpack_from('<II', d, base + o + 16 + 8 * i)
            yield name, data
    def leaf(o):  # descend first child until a data entry
        while o & 0x80000000:
            o = next(entries(o & 0x7fffffff))[1]
        rva, size = struct.unpack_from('<II', d, base + o)
        return d[off(rva):off(rva) + size]
    types = dict(entries(0))
    icons = {name: leaf(data) for name, data in entries(types[3] & 0x7fffffff)}  # RT_ICON
    group = leaf(next(entries(types[14] & 0x7fffffff))[1])  # first RT_GROUP_ICON
    _, _, count = struct.unpack_from('<HHH', group, 0)
    items = [struct.unpack_from('<BBBBHHIH', group, 6 + 14 * i) for i in range(count)]
    hdr = struct.pack('<HHH', 0, 1, count); body = b''; pos = 6 + 16 * count
    for w, h, c, r, planes, bpp, size, iid in items:
        img = icons[iid]
        hdr += struct.pack('<BBBBHHII', w, h, c, r, planes, bpp, len(img), pos + len(body)); body += img
    open(out, 'wb').write(hdr + body)
    print(f"{count} icon images: " + ", ".join(f"{w or 256}x{h or 256}" for w, h, *_ in items))

main(*sys.argv[1:3])

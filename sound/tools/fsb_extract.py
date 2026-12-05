# SCSND (own tool): extract the xp154 FMOD Master Bank (FSB5 Vorbis) to Ogg. Setup packets come from X-Plane's fmod.dll (read only).
# Usage: fsb_extract.py <out_dir> [bank]   then ogg2wav.ps1 decodes to 16-bit PCM WAV.
import os, struct, sys, zlib

BANK = sys.argv[2] if len(sys.argv) > 2 else os.path.join(r'C:\Program Files (x86)', 'Steam', 'steamapps', 'common', 'X-Plane 12', 'Aircraft', 'xp154', 'fmod', 'Master Bank.bank')
DLL = r'C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Resources\dlls\64\fmod.dll'
FREQ = {1: 8000, 2: 11000, 3: 11025, 4: 16000, 5: 22050, 6: 24000, 7: 32000, 8: 44100, 9: 48000}


def parse_fsb():
    b = open(BANK, 'rb').read()
    i = b.find(b'FSB5')
    ver, n, shsz, nmsz, dsz, mode = struct.unpack_from('<IIIIII', b, i + 4)
    hdr = 60 if ver == 1 else 64
    sh0 = i + hdr; nm0 = sh0 + shsz; d0 = nm0 + nmsz
    offs = struct.unpack_from('<%dI' % n, b, nm0)
    names = [b[nm0 + o: b.index(b'\0', nm0 + o)].decode('latin1') for o in offs]
    p, S = sh0, []
    for k in range(n):
        v = struct.unpack_from('<Q', b, p)[0]; p += 8
        nxt = v & 1; fr = FREQ[(v >> 1) & 0xF]; ch = ((v >> 5) & 1) + 1; off = ((v >> 6) & 0xFFFFFFF) * 16
        ns = (v >> 34) & 0x3FFFFFFF
        crc, seek = None, None
        while nxt:
            e = struct.unpack_from('<I', b, p)[0]; p += 4
            nxt = e & 1; sz = (e >> 1) & 0xFFFFFF; typ = (e >> 25) & 0x7F
            if typ == 11:
                crc = struct.unpack_from('<I', b, p)[0]
            elif typ == 2:
                ch = b[p]
            p += sz
        S.append(dict(name=names[k], rate=fr, ch=ch, off=off, ns=ns, crc=crc))
    offs_sorted = sorted(set(s['off'] for s in S)) + [dsz]
    for s in S:                                           # sample data is not stored in header order
        end = offs_sorted[offs_sorted.index(s['off']) + 1]
        s['data'] = b[d0 + s['off']: d0 + end]
    return S


def _sections(d):
    pe = struct.unpack_from('<I', d, 0x3c)[0]; ns = struct.unpack_from('<H', d, pe + 6)[0]
    opt = struct.unpack_from('<H', d, pe + 20)[0]; base = struct.unpack_from('<Q', d, pe + 48)[0]
    secs = []
    for i in range(ns):
        s = pe + 24 + opt + i * 40
        vs, va, rs, ra = struct.unpack_from('<IIII', d, s + 8)
        secs.append((va, vs, ra))
    return base, secs


def find_setups(crcs):
    """fmod.dll holds a table {u32 key, u64 VA of the setup packet, u32 size}: key = the FSB5 setup CRC field.
    Returns key -> setup packet bytes (validated: starts with b'\\x05vorbis')."""
    d = open(DLL, 'rb').read()
    base, secs = _sections(d)

    def file_off(va):
        rva = va - base
        for sva, svs, sra in secs:
            if sva <= rva < sva + svs:
                return rva - sva + sra
        return None
    found = {}
    for c in set(crcs):
        key = struct.pack('<I', c)
        i = d.find(key)
        while i >= 0 and c not in found:
            # two table layouts seen: {key, VA, size} (older fmod.dll) and {VA, size, key} (XP12 fmod.dll, 2026)
            for va, n in (struct.unpack_from('<QI', d, i + 4), struct.unpack_from('<QI', d, i - 12) if i >= 12 else (0, 0)):
                fo = file_off(va) if base <= va < base + 0x4000000 else None
                if fo is not None and 0 < n < 65536 and d[fo:fo + 7] == b'\x05vorbis':
                    found[c] = d[fo:fo + n]
                    break
            i = d.find(key, i + 1)
    return found


# ---------------------------------------------------------------- Ogg muxing
def _crc_table():
    t = []
    for i in range(256):
        r = i << 24
        for _ in range(8):
            r = ((r << 1) ^ 0x04C11DB7) if r & 0x80000000 else (r << 1)
        t.append(r & 0xFFFFFFFF)
    return t


OGT = _crc_table()


def ogg_crc(data):
    c = 0
    for x in data:
        c = ((c << 8) & 0xFFFFFFFF) ^ OGT[((c >> 24) & 0xFF) ^ x]
    return c


def ogg_page(packets, gpos, serial, seq, flags):
    segs = []
    for pk in packets:
        n = len(pk)
        while n >= 255:
            segs.append(255); n -= 255
        segs.append(n)
    hdr = struct.pack('<4sBBqIIIB', b'OggS', 0, flags, gpos, serial, seq, 0, len(segs)) + bytes(segs)
    page = bytearray(hdr + b''.join(packets))
    struct.pack_into('<I', page, 22, ogg_crc(page))
    return bytes(page)


def ident_header(ch, rate, bs0, bs1):
    return (b'\x01vorbis' + struct.pack('<IBIiii', 0, ch, rate, 0, 0, 0)
            + bytes([(bs1 << 4) | bs0]) + b'\x01')


def comment_header():
    v = b'T154MSFS-SND'
    return b'\x03vorbis' + struct.pack('<I', len(v)) + v + struct.pack('<I', 0) + b'\x01'


def blocksizes(setup):
    # FMOD uses 256 / 2048 for 44.1-48 kHz streams (fsb5 tools do the same); exponent 8 / 11
    return 8, 11


def to_ogg(s, setup, path):
    data, serial = s['data'], 0x5F154
    bs0, bs1 = blocksizes(setup)
    pages = [ogg_page([ident_header(s['ch'], s['rate'], bs0, bs1)], 0, serial, 0, 2),
             ogg_page([comment_header(), setup], 0, serial, 1, 0)]
    # FSB5 Vorbis payload: [u16 size][packet] ...
    p, pk = 0, []
    while p + 2 <= len(data):
        n = struct.unpack_from('<H', data, p)[0]; p += 2
        if n == 0 or p + n > len(data):
            break
        pk.append(data[p:p + n]); p += n
    seq, gpos, buf, nseg, blk = 2, 0, [], 0, s['ns'] / max(1, len(pk))
    for k, x in enumerate(pk):
        ns = len(x) // 255 + 1
        if buf and nseg + ns > 255:                      # an Ogg page holds at most 255 lacing segments
            gpos = min(s['ns'], int(blk * k))
            pages.append(ogg_page(buf, gpos, serial, seq, 0)); seq += 1; buf, nseg = [], 0
        buf.append(x); nseg += ns
    if buf:
        pages.append(ogg_page(buf, s['ns'], serial, seq, 4))
    open(path, 'wb').write(b''.join(pages))
    return len(pk)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    S = parse_fsb()
    crcs = [s['crc'] for s in S if s['crc'] is not None]
    print(len(S), 'samples,', len(set(crcs)), 'distinct setup CRCs')
    setups = find_setups(crcs)
    print('setup headers found in fmod.dll:', len(setups), 'of', len(set(crcs)))
    for s in S:
        su = setups.get(s['crc'])
        if not su:
            print('  no setup for', s['name']); continue
        n = to_ogg(s, su, os.path.join(out, s['name'] + '.ogg'))
        print(f"  {s['name']:22s} {s['rate']} Hz ch{s['ch']} {s['ns'] / s['rate']:6.2f} s  {n} packets")


if __name__ == '__main__':
    main()

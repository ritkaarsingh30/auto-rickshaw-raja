import sys, zlib, struct
def conv(src, dst, scale=3):
    d = open(src, 'rb').read()
    parts = d.split(b'\n', 3)
    w, h = map(int, parts[1].split()); px = parts[3]
    rows = []
    for y in range(h):
        row = px[y*w*3:(y+1)*w*3]
        big = b''.join(row[x*3:x*3+3]*scale for x in range(w))
        rows += [b'\x00' + big] * scale
    raw = b''.join(rows)
    def chunk(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w*scale, h*scale, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b'')
    open(dst, 'wb').write(png)
for f in sys.argv[1:]:
    conv(f, f[:-4] + '.png')

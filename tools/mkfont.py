import gzip, struct, sys
d = gzip.open(sys.argv[1]).read()
assert d[0:2] == b'\x36\x04', "PSF1 expected"
mode, h = d[2], d[3]
n = 512 if mode & 1 else 256
glyphs = d[4:4+n*h]
tab = d[4+n*h:]
umap = {}
if mode & 2:
    i = 0; g = 0
    while g < n and i < len(tab):
        u, = struct.unpack('<H', tab[i:i+2]); i += 2
        if u == 0xFFFF: g += 1; continue
        if u == 0xFFFE: continue
        umap.setdefault(u, g)
out = ["/* 8x8 ASCII font (32..126) extracted from Lat15-VGA8 console font */",
       "static const unsigned char font8x8[95][8] = {"]
for c in range(32, 127):
    g = umap.get(c, c)
    rows = glyphs[g*h:g*h+8]
    out.append("  {" + ",".join("0x%02x" % b for b in rows) + "}, /* %r */" % chr(c))
out.append("};")
open(sys.argv[2], "w").write("\n".join(out) + "\n")

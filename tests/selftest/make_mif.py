import struct, sys
# minimal .mif/.bar container: one RESTYPE_BINARY (0x5000) entry holding the applet class id
cls = 0x01012345
entries = [struct.pack('<I', cls) + b'\0' * 12]
title = b'\xff\xfeS\0e\0l\0f\0t\0e\0s\0t\0'
blobs = [title, entries[0]]
hdr = 32; map_off = hdr; n_map = 2; off_tbl = map_off + n_map * 8; n_off = 2
data_off = off_tbl + n_off * 4
offs = []; pos = data_off; body = b''
for b in blobs: offs.append(pos); body += b; pos += len(b)
mapt = struct.pack('<HHHH', 1, 1000, 0, 0) + struct.pack('<HHHH', 0x5000, 2, 0, 1)
out = struct.pack('<BBHHHIIIIII', 0x11, 0, 1, 1, n_map, map_off, len(mapt), off_tbl, n_off, data_off, len(body))[:32]
out = out.ljust(hdr, b'\0') + mapt + struct.pack('<2I', *offs) + body
open(sys.argv[1], 'wb').write(out)

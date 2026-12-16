#!/usr/bin/env python3
"""Print "mode user group path" for every file in an RPM, read from its header.

The cpio payload of Wazuh's RPMs records everything as root:root; the real
ownership lives only in the header (FILEUSERNAME/FILEGROUPNAME). Arch has no
rpm(8), so parse the header directly.
"""
import struct
import sys

FILEMODES, FILEUSERNAME, FILEGROUPNAME = 1030, 1039, 1040
DIRINDEXES, BASENAMES, DIRNAMES = 1116, 1117, 1118


def read_header(f):
    magic, _, nindex, hsize = struct.unpack(">4s4sII", f.read(16))
    if magic[:3] != b"\x8e\xad\xe8":
        sys.exit("not an RPM header")
    index = [struct.unpack(">iiii", f.read(16)) for _ in range(nindex)]
    store = f.read(hsize)
    tags = {}
    for tag, typ, off, count in index:
        if typ == 3:    # INT16
            tags[tag] = struct.unpack_from(">%dH" % count, store, off)
        elif typ == 4:  # INT32
            tags[tag] = struct.unpack_from(">%dI" % count, store, off)
        elif typ == 8:  # STRING_ARRAY
            tags[tag] = store[off:].split(b"\0")[:count]
    return tags, 16 + nindex * 16 + hsize


with open(sys.argv[1], "rb") as f:
    f.read(96)                      # lead
    _, size = read_header(f)        # signature header, padded to 8 bytes
    f.read((8 - size % 8) % 8)
    h, _ = read_header(f)

dirs = [d.decode() for d in h[DIRNAMES]]
for i, base in enumerate(h[BASENAMES]):
    path = dirs[h[DIRINDEXES][i]] + base.decode()
    print("%o %s %s %s" % (h[FILEMODES][i] & 0o7777,
                           h[FILEUSERNAME][i].decode(),
                           h[FILEGROUPNAME][i].decode(), path))

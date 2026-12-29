"""Unpacks the game's font files (zstd; needs Python 3.14): unpack.py <font folder> <output folder>"""
import os
import sys
from compression import zstd

source, target = sys.argv[1:3]
for folder, _, names in os.walk(source):
    for name in names:
        if name.endswith(".zst"):
            with open(os.path.join(folder, name), "rb") as packed:
                data = zstd.decompress(packed.read())
            with open(os.path.join(target, name[:-4]), "wb") as output:
                output.write(data)

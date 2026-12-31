"""Puts folders into a .nup file, for the tests of the reader (sdk/src/fs/nup_file.cpp). Written from the format's published
description, "NUP - NX Package Format" 1.0-draft.
usage: make_nup.py FILE KIND=FOLDER[@VERSION]... [--raw] [--programs=FOLDER]
KIND is base, update or addon, VERSION its number (65536 is 1.0.1's). FOLDER has the game's files (its RomFS) in it.
--programs: some files that the packages have as their programs, which the reader must leave alone.
Needs Python 3.14 or newer (compression.zstd), unless --raw."""
import hashlib, os, struct, sys

KINDS = {'base': 0, 'update': 1, 'addon': 2}
NONE = 0xffffffff
TITLE = 0x0100000000001000  # made up: the reader doesn't look at it


def make(out, packages, raw=False, programs=None, level=3):
    """packages: (kind, version, folder). programs: a folder that each package gets as its programs."""
    if not raw: from compression import zstd
    names, places = bytearray(), {}
    def name(text):
        text = text.encode()
        if text not in places:
            places[text] = len(names)
            names.extend(text)
        return places[text], len(text)
    folders, files = [], []  # a folder: name, its children as (kind, number); a file: name, path
    def add(title, path):
        number = len(folders)
        folders.append(None)
        children = []
        for entry in sorted(os.scandir(path), key=lambda e: e.name.encode()):
            if entry.is_dir(): children.append((0, add(entry.name, entry.path)))
            else:
                files.append((name(entry.name), entry.path))
                children.append((1, len(files) - 1))
        folders[number] = (name(title), children)
        return number
    records = []
    for kind, version, folder in packages:
        root = len(folders)
        folders.append(None)
        exefs = add('exefs', programs) if programs else NONE
        romfs = add('romfs', folder)
        folders[root] = (name('%s %d' % (kind, version)), ([(0, exefs)] if programs else []) + [(0, romfs)])
        alone = kind == 'update' and not any(p[0] == 'base' for p in packages)
        records.append(struct.pack('<QIIIIBBHIQI20x', TITLE + KINDS[kind], root, exefs, romfs, version, KINDS[kind], alone, 0, 0, 0, 0))
    slots = sum(len(f[1]) for f in folders)
    children_at = 0x30 + 0x40 * len(packages) + 0x18 * len(folders) + 0x50 * len(files)
    names_at = children_at + 4 * slots
    size = names_at + len(names)
    blobs = (0x80 + size + 15) // 16 * 16
    parts, entries = {}, []
    with open(out, 'wb') as f:
        f.seek(blobs)
        for title, path in files:
            with open(path, 'rb') as g: data = g.read()
            digest = hashlib.sha256(data).digest()
            if not data: parts[digest] = (0, 0, 0)
            if digest not in parts:
                packed = data if raw else zstd.compress(data, level)
                codec = len(packed) < len(data)
                f.write(b'\0' * (-f.tell() % 16))
                parts[digest] = (f.tell(), min(len(packed), len(data)), codec)
                f.write(packed if codec else data)
            entries.append(struct.pack('<IIQQQ32sBBH12x', *title, len(data), *parts[digest][:2], digest, parts[digest][2], 0, 0))
        end = f.tell()
        toc = bytearray(struct.pack('<4sIQQQQQ', b'TOC\1', len(packages), len(folders), len(files), names_at, len(names), 0) + b''.join(records))
        slot = 0
        for title, children in folders:
            toc += struct.pack('<IIIIQ', *title, slot, len(children), 0)
            slot += len(children)
        toc += b''.join(entries)
        for _, children in folders:
            for kind, number in children: toc += struct.pack('<I', number + kind * len(folders))
        toc += names
        assert len(toc) == size
        uuid = hashlib.sha256(b''.join(struct.pack('<QIB', TITLE + KINDS[kind], version, KINDS[kind]) for kind, version, _ in packages)).digest()[:16]
        f.seek(0)
        f.write(struct.pack('<4sHHQQ32sQQII16s32x', b'NUP\1', 0x80, 1, 0x80, size, hashlib.sha256(toc).digest(), blobs, end, len(packages), 0, uuid) + toc)
    return len(files), end


if __name__ == '__main__':
    arguments = [a for a in sys.argv[1:] if not a.startswith('--')]
    programs = next((a.split('=', 1)[1] for a in sys.argv if a.startswith('--programs=')), None)
    packages = []
    for text in arguments[1:]:
        kind, folder = text.split('=', 1)
        folder, at, version = folder.partition('@')
        packages.append((kind, int(version or 0), folder))
    if not packages: sys.exit(__doc__)
    count, size = make(arguments[0], packages, '--raw' in sys.argv, programs)
    print('%s: %d files, %d bytes' % (os.path.basename(arguments[0]), count, size))

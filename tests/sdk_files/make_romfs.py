"""Puts the files of a folder into a RomFS image, for the tests of the reader (sdk/src/fs/rom_image.cpp).
usage: make_romfs.py FOLDER IMAGE [--only TEXT..] [--gap BYTES]
--only: files whose place in the folder begins with one of the texts. --gap: as much room before the data of the last file, which
takes no disk where files can have holes. FOLDER is only read."""
import argparse, os, struct, sys

NONE = 0xffffffff


def pad(size, to): return (size + to - 1) // to * to


def tell_sparse(file):
    if os.name != 'nt': return
    import ctypes, msvcrt
    got = ctypes.c_uint32()
    ctypes.windll.kernel32.DeviceIoControl(ctypes.c_void_p(msvcrt.get_osfhandle(file.fileno())), 0x900c4, None, 0, None, 0, ctypes.byref(got), None)


def number(name, parent):
    value = parent ^ 123456789
    for c in name: value = ((value >> 5 | value << 27) & NONE) ^ c
    return value


def table(entries):
    """The hash table of [(name, parent, place)], and for each entry the next one with the same number."""
    count = max(3, len(entries) | 1)
    first, following = [NONE] * count, {}
    for name, parent, place in entries:
        at = number(name, parent) % count
        following[place], first[at] = first[at], place
    return struct.pack('<%dI' % count, *first), following


def make(folder, image, only=(), gap=0):
    folders, files = [['', 0, [], []]], []  # name, parent, folders, files; name, parent, path, size
    known = {'': 0}

    def get_folder(path):
        if path not in known:
            above, _, name = path.rpartition('/')
            parent = get_folder(above)
            known[path] = len(folders)
            folders[parent][2].append(len(folders))
            folders.append([name, parent, [], []])
        return known[path]

    for base, inside, names in os.walk(folder):
        inside.sort()
        place = os.path.relpath(base, folder).replace('\\', '/')
        place = '' if place == '.' else place
        if not only: get_folder(place)
        for name in sorted(names):
            path = place + '/' + name if place else name
            if only and not path.startswith(tuple(only)): continue
            parent = get_folder(place)
            folders[parent][3].append(len(files))
            files.append((name, parent, os.path.join(base, name), os.path.getsize(os.path.join(base, name))))

    def places(names, size):
        at, found = 0, []
        for name in names:
            found.append(at)
            at += pad(size + len(name.encode()), 4)
        return found
    folder_at, file_at = places([f[0] for f in folders], 0x18), places([f[0] for f in files], 0x20)

    def after(which, at, own):
        """The next of the same folder."""
        i = which.index(own)
        return at[which[i + 1]] if i + 1 < len(which) else NONE
    folder_hash, folder_next = table([(f[0].encode(), folder_at[f[1]], folder_at[i]) for i, f in enumerate(folders)])
    file_hash, file_next = table([(f[0].encode(), folder_at[f[1]], file_at[i]) for i, f in enumerate(files)])
    folder_table = b''
    for i, (name, parent, below, own) in enumerate(folders):
        name = name.encode()
        folder_table += struct.pack('<6I', folder_at[parent], after(folders[parent][2], folder_at, i) if i else NONE, folder_at[below[0]] if below else NONE,
                                    file_at[own[0]] if own else NONE, folder_next[folder_at[i]], len(name)) + name.ljust(pad(len(name), 4), b'\0')
    file_table, data, begins = b'', 0, []
    for i, (name, parent, _, size) in enumerate(files):
        name = name.encode()
        data = pad(data, 16) + (gap if i == len(files) - 1 else 0)
        begins.append(data)
        file_table += struct.pack('<IIQQII', folder_at[parent], after(folders[parent][3], file_at, i), data, size, file_next[file_at[i]], len(name)) + name.ljust(pad(len(name), 4), b'\0')
        data += size
    with open(image, 'wb') as out:
        tell_sparse(out)
        for (_, _, path, _), begin in zip(files, begins):
            out.seek(0x200 + begin)
            with open(path, 'rb') as file:
                while True:
                    part = file.read(1 << 20)
                    if not part: break
                    out.write(part)
        at, header = pad(0x200 + data, 4), [0x50]
        for part in (folder_hash, folder_table, file_hash, file_table):
            out.seek(at)
            out.write(part)
            header += [at, len(part)]
            at += len(part)
        out.seek(0)
        out.write(struct.pack('<10Q', *header, 0x200))
    return len(files)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('folder'); ap.add_argument('image'); ap.add_argument('--only', nargs='*', default=()); ap.add_argument('--gap', type=int, default=0)
    o = ap.parse_args()
    print('%s: %d files, %d bytes' % (os.path.basename(o.image), make(o.folder, o.image, o.only, o.gap), os.path.getsize(o.image)))

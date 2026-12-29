"""Compares data the port defines with the same data in the original executable.
usage: check_data.py DECOMP_FOLDER [--include DIR]           the definitions in game/src/encore (compiles them)
       check_data.py DECOMP_FOLDER --tables BUILD [OUT.md]   report only: tables the game's own files define
--include puts DIR before game/include (a copy of headers with local/data/EDITS.md applied).
Addresses come from local/addresses.tsv and local/data/extra_addresses.tsv (names the first list does not have).
Pointers are compared by what they point to: text by its characters, a symbol by its address, a table of the same
object file member by member. Objects a constructor fills at start are listed, not compared."""
import collections, csv, glob, os, struct, subprocess, sys, tempfile
from elftools.elf.elffile import ELFFile

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
decomp = sys.argv[1]
mingw = os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw')

raw = open(decomp + '/orig/v101/main.elf', 'rb').read()
elf = ELFFile(open(decomp + '/orig/v101/main.elf', 'rb'))
segs = [(p['p_vaddr'], p['p_offset'], p['p_filesz'], p['p_memsz']) for p in elf.iter_segments() if p['p_type'] == 'PT_LOAD']
bias = 0x7100000000
pointers = {}
for s in elf.iter_sections():
    if s['sh_type'] == 'SHT_RELA':
        for r in s.iter_relocations():
            if r['r_info_type'] == 1027:
                pointers[r['r_offset'] + bias] = r['r_addend'] + bias


def original(a, n):
    out = bytearray(n)
    for v, o, z, m in segs:
        lo, hi = max(a, v + bias), min(a + n, v + bias + z)
        if lo < hi:
            out[lo - a:hi - a] = raw[o + lo - v - bias:o + hi - v - bias]
    return bytes(out)


def text(a):
    return original(a, 400).split(b'\0')[0]


address, byaddress = {}, collections.defaultdict(set)
for path in (root + '/local/addresses.tsv', root + '/local/data/extra_addresses.tsv'):
    if os.path.exists(path):
        for line in open(path):
            f = line.split('\t')
            address[f[0]] = int(f[1], 16)
for row in csv.reader(l for l in open(decomp + '/data/functions.csv', encoding='utf8') if not l.startswith('#')):
    if row[0].startswith('0x') and row[3]:
        address.setdefault(row[3], int(row[0], 16))


class Obj:
    """The parts of a COFF object file this needs."""

    def __init__(self, path):
        b = open(path, 'rb').read()
        if b[:4] == b'\0\0\xff\xff':  # the big-object form
            nsec, symp, nsym = struct.unpack_from('<III', b, 44)
            head, symsize, fmt = 56, 20, '<8sIiHBB'
        else:
            _, nsec, _, symp, nsym = struct.unpack_from('<HHIII', b, 0)
            head, symsize, fmt = 20, 18, '<8sIhHBB'
        strings = symp + symsize * nsym

        def name(n):
            if n[:4] == b'\0\0\0\0':
                o = strings + struct.unpack('<I', n[4:])[0]
                return b[o:b.index(b'\0', o)].decode()
            return n.rstrip(b'\0').decode()

        self.sections = []
        for i in range(nsec):
            h = struct.unpack_from('<8sIIIIIIHHI', b, head + 40 * i)
            secname, size, ptr, relptr, nrel, flags = h[0], h[3], h[4], h[5], h[7], h[9]
            secname = secname.rstrip(b'\0').decode()
            if secname.startswith('/'):
                o = strings + int(secname[1:])
                secname = b[o:b.index(b'\0', o)].decode()
            if flags & 0x01000000 and nrel == 0xffff:
                nrel, relptr = struct.unpack_from('<I', b, relptr)[0] - 1, relptr + 10
            data = bytes(size) if flags & 0x80 or not ptr else b[ptr:ptr + size]
            rels = [struct.unpack_from('<IIH', b, relptr + 10 * k) for k in range(nrel)]
            self.sections.append({'name': secname, 'data': data, 'rels': rels, 'bss': bool(flags & 0x80)})
        self.symbols, self.byindex, i = [], {}, 0
        while i < nsym:
            n, value, sec, _, cls, aux = struct.unpack_from(fmt, b, symp + symsize * i)
            s = (name(n), value, sec, cls)
            self.byindex[i] = s
            self.symbols.append(s)
            i += 1 + aux
        self.relat = [{off: (self.byindex[si], t) for off, si, t in s['rels']} for s in self.sections]
        self.starts = [set() for _ in self.sections]
        for n, value, sec, cls in self.symbols:
            if sec > 0 and not n.startswith('.'):
                self.starts[sec - 1].add(value)

    def size(self, sec, value):
        later = [v for v in self.starts[sec] if v > value]
        return (min(later) if later else len(self.sections[sec]['data'])) - value

    def constructed(self):
        """Names that the file's start-up code writes."""
        out = set()
        for i, s in enumerate(self.sections):
            if s['name'].startswith('.text'):
                ini = [v for n, v, sec, c in self.symbols if sec == i + 1 and n.startswith('_GLOBAL__sub_I')]
                for v in ini:
                    end = v + self.size(i, v)
                    out |= {sym[0] for off, (sym, t) in self.relat[i].items() if v <= off < end}
        return out


def compare(obj, sec, value, a, n, problems, label, depth=0):
    """Compares n bytes of the object's section at value with the original at a."""
    data = obj.sections[sec]['data'][value:value + n]
    theirs = original(a, len(data))
    rels = obj.relat[sec]
    i = 0
    while i < len(data):
        here = rels.get(value + i)
        if here is not None and here[1] == 1:  # an 8-byte pointer
            addend = struct.unpack_from('<q', data, i)[0]
            sym = here[0]
            target = pointers.get(a + i)
            if sym[0].startswith('.refptr.'):
                sym = (sym[0][8:], 0, 0, 2)
            if target is None:
                problems.append('%s+%#x: a pointer here, none in the original' % (label, i))
            elif sym[2] > 0 and obj.sections[sym[2] - 1]['name'].startswith('.rdata') and sym[0].startswith(('.', '??')):
                s = obj.sections[sym[2] - 1]['data'][sym[1] + addend:].split(b'\0')[0]
                if s != text(target):
                    problems.append('%s+%#x: text %r, original %r' % (label, i, s.decode('utf8', 'replace'), text(target).decode('utf8', 'replace')))
            elif sym[0].startswith('_ZTV'):
                pass  # a vtable: the two builds lay it out apart
            elif sym[0] in address:
                if address[sym[0]] + addend != target:
                    problems.append('%s+%#x: points to %s%+d, which is elsewhere in the original' % (label, i, sym[0], addend))
            elif sym[2] > 0 and depth < 2:
                s2, v2 = sym[2] - 1, sym[1] + addend
                compare(obj, s2, v2, target, obj.size(s2, v2), problems, '%s+%#x -> %s' % (label, i, sym[0]), depth + 1)
            else:
                problems.append('%s+%#x: cannot check the pointer to %s' % (label, i, sym[0]))
            i += 8
            continue
        if a + i in pointers and i % 8 == 0:
            problems.append('%s+%#x: the original has a pointer (to %r), here %s' % (label, i, text(pointers[a + i])[:40].decode('utf8', 'replace'), data[i:i + 8].hex()))
            i += 8
            continue
        if data[i] != theirs[i]:
            j = i - i % 4
            problems.append('%s+%#x: %s, original %s' % (label, j, data[j:j + 4].hex(), theirs[j:j + 4].hex()))
            i = j + 4
            continue
        i += 1


def definitions(obj):
    for n, value, sec, cls in obj.symbols:
        if cls == 2 and sec > 0 and obj.sections[sec - 1]['name'].split('$')[0] in ('.data', '.rdata', '.bss'):
            if n.startswith(('_ZTV', '_ZTI', '_ZTS', '_ZTT', '_ZTC', '_ZGV', '.', '__', '??')):
                continue
            yield n, value, sec - 1


def alias(target, obj, sec, value, a):
    """True when an 8-byte variable is a reference to the object the original keeps at its address a."""
    addend = struct.unpack_from('<q', obj.sections[sec]['data'], value)[0]
    name = target[0][8:] if target[0].startswith('.refptr.') else target[0]
    return address.get(name, -1) + addend == a


def check_encore():
    extra = []
    if '--include' in sys.argv:
        extra = ['-I', sys.argv[sys.argv.index('--include') + 1]]
    flags = ['-std=gnu++17', '-DMATCHING=0', '-DENCORE=1', '-DNDEBUG', '-O2', '-fsigned-char', '-fdata-sections', '-w', '-msse4.2', '-mfma',
             '-mf16c', '-isystem', root + '/sdk/simd', '-isystem', root + '/extern'] + extra + [
             '-I' + root + '/sdk/include', '-I' + root + '/game/include', '-I' + root + '/game/lib/angelscript/include',
             '-include', root + '/sdk/include/pce/prefix.h']
    out = tempfile.mkdtemp()
    total = good = references = 0
    large, spots = [], sorted(set(address.values()))
    bad, filled, unknown = [], [], []
    for src in sorted(glob.glob(root + '/game/src/encore/*.cpp')):
        o = out + '/' + os.path.basename(src) + '.obj'
        r = subprocess.run([mingw + '/bin/x86_64-w64-mingw32-clang++.exe'] + flags + ['-c', src, '-o', o],
                           capture_output=True, text=True, creationflags=0x4000 if os.name == 'nt' else 0)
        if r.returncode:
            sys.exit(r.stderr)
        obj = Obj(o)
        written = obj.constructed()
        for n, value, sec in definitions(obj):
            total += 1
            if n not in address:
                unknown.append(n)
                continue
            if n in written:
                filled.append(n)
                continue
            problems = []
            a, size = address[n], obj.size(sec, value)
            here = obj.relat[sec].get(value)
            if size == 8 and here and alias(here[0], obj, sec, value, a):
                references += 1
            elif n == '_ZN5scene13g_StartupDataE':  # the original's start-up code stores this address
                filled.append(n)
                continue
            else:
                compare(obj, sec, value, a, size, problems, n)
            good += not problems
            room = min((x for x in spots if x > a), default=a + size) - a
            if size > (room + 15) // 16 * 16 and not (size == 8 and here and alias(here[0], obj, sec, value, a)):
                large.append('%s: %#x bytes, the next known object starts %#x later' % (n, size, room))
            bad += problems[:6]
    print('%d symbols: %d match (%d of them references to the shared object), %d differ, %d filled at start, '
          '%d without an address' % (
        total, good, references, total - good - len(filled) - len(unknown), len(filled), len(unknown)))
    for line in bad:
        print('DIFF', line)
    for line in large:
        print('SIZE', line)
    for n in filled:
        print('CONSTRUCTED', n)
    for n in unknown:
        print('NO ADDRESS', n)


def check_tables():
    build = sys.argv[sys.argv.index('--tables') + 1]
    out = sys.argv[sys.argv.index('--tables') + 2] if len(sys.argv) > sys.argv.index('--tables') + 2 else None
    spots = sorted(set(address.values()))
    after = dict(zip(spots, spots[1:]))
    seen, rows = set(), []
    total = good = atstart = 0
    sizes = {}  # object sizes, from the decompilation's own build
    for p in glob.glob(decomp + '/build/lto/*.lto.o') + glob.glob(decomp + '/build/obj/**/*.o', recursive=True):
        for y in ELFFile(open(p, 'rb')).get_section_by_name('.symtab').iter_symbols():
            if y.name and y['st_info']['type'] == 'STT_OBJECT' and y['st_size']:
                sizes[y.name] = y['st_size']
    for path in glob.glob(build + '/CMakeFiles/game.dir/**/*.obj', recursive=True):
        path = path.replace('\\', '/')
        if '/encore/' in path or 'cmake_pch' in path:
            continue
        obj = Obj(path)
        written = obj.constructed()
        for n, value, sec in definitions(obj):
            s = obj.sections[sec]
            if n in seen or s['bss'] or n not in address or n in written:
                continue
            seen.add(n)
            a = address[n]
            if not any(v + bias <= a < v + bias + z for v, o, z, m in segs):
                atstart += 1  # zero in the file: the original fills it when it starts
                continue
            size = min(obj.size(sec, value), sizes.get(n, after.get(a, a + 8) - a))
            total += 1
            problems = []
            compare(obj, sec, value, a, size, problems, n)
            if problems:
                rows.append((path.split('game/src/')[-1][:-4], n, len(problems), problems[:3]))
            else:
                good += 1
    names = [r[1] for r in rows]
    plain = subprocess.run([mingw + '/bin/llvm-cxxfilt.exe'], input='\n'.join(names), capture_output=True, text=True).stdout.split('\n')
    lines = ['# Tables the game defines, against the original', '',
             '%d tables compared (initialised data with a known address): %d match, %d differ.' % (total, good, len(rows)),
             '%d more are filled at start in the original and constant here; they are not compared.' % atstart,
             'A size not known from the decompilation is bounded by the next known address, so a neighbour can show up.', '']
    for (f, n, count, p), d in sorted(zip(rows, plain), key=lambda x: x[0][0]):
        lines.append('- %s, `%s`: %d difference%s' % (f, d, count, '' if count == 1 else 's'))
        lines += ['  - `%s`' % x.replace(n, '') for x in p]
    s = '\n'.join(lines) + '\n'
    if out:
        open(out, 'w', encoding='utf8', newline='\n').write(s)
        print(lines[2])
    else:
        print(s)


check_tables() if '--tables' in sys.argv else check_encore()

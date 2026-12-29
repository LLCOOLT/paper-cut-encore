"""Finds where the original keeps each symbol that the decompilation refers to: its functions match the original byte
for byte, so an instruction that needs a symbol's address has the real address in it at the same place.
usage: addresses.py DECOMP_FOLDER OUT.tsv   Reads the decompilation's objects and the owner's own main.elf."""
import collections, csv, glob, os, struct, sys
from concurrent.futures import ProcessPoolExecutor
from elftools.elf.elffile import ELFFile

root, out = sys.argv[1:3]

def functions():
    r = {}
    for row in csv.DictReader(l for l in open(root + '/data/functions.csv', encoding='utf8') if not l.startswith('#')):
        keys = {k.lower(): v for k, v in row.items() if k}
        name = keys.get('name') or keys.get('symbol') or keys.get('mangled')
        addr = keys.get('address') or keys.get('addr')
        if name and addr:
            r.setdefault(name, []).append(int(addr, 16))
    return {k: v[0] for k, v in r.items() if len(v) == 1}

def relocations(path):
    """(function, offset, type, symbol, addend) of one object."""
    res = []
    e = ELFFile(open(path, 'rb')); st = e.get_section_by_name('.symtab')
    syms = list(st.iter_symbols())
    funcs = collections.defaultdict(list)
    for y in syms:
        if y['st_info']['type'] == 'STT_FUNC' and isinstance(y['st_shndx'], int):
            funcs[y['st_shndx']].append((y['st_value'], y['st_size'], y.name))
    for s in e.iter_sections():
        if s['sh_type'] != 'SHT_RELA' or s['sh_info'] not in funcs:
            continue
        for r in s.iter_relocations():
            y = syms[r['r_info_sym']]
            name = y.name
            if y['st_info']['type'] == 'STT_SECTION':
                # A file-local object: with -fdata-sections its section is named after it.
                name = e.get_section(y['st_shndx']).name
                if not name.startswith(('.bss.', '.data.', '.rodata._')) or '.str' in name:
                    continue
                name = 'local:' + os.path.basename(path) + ':' + name.split('.', 2)[2] if name[1:4] != 'dat' or '.rel.ro' not in name else name
            if not name:
                continue
            for v, z, n in funcs[s['sh_info']]:
                if v <= r['r_offset'] < v + z:
                    res.append((n, r['r_offset'] - v, r['r_info_type'], name, r['r_addend']))
    return res

def main():
    fn = functions(); print(len(fn), 'functions with one address')
    e = ELFFile(open(root + '/orig/v101/main.elf', 'rb'))
    segs = [(p['p_vaddr'], p['p_offset'], p['p_filesz']) for p in e.iter_segments() if p['p_type'] == 'PT_LOAD']
    raw = open(root + '/orig/v101/main.elf', 'rb').read()
    bias = 0x7100000000 if segs[0][0] < 0x7100000000 else 0
    def read(a, n):
        for v, o, z in segs:
            if v + bias <= a < v + bias + z:
                return raw[o + a - v - bias:o + a - v - bias + n]
    got = {}
    for s in e.iter_sections():
        if s['sh_type'] == 'SHT_RELA':
            for r in s.iter_relocations():
                if r['r_info_type'] == 1027:
                    got[r['r_offset'] + bias] = r['r_addend'] + bias
    if not got:  # no section table: use the dynamic one
        for p in e.iter_segments():
            if p['p_type'] == 'PT_DYNAMIC':
                d = {t['d_tag']: t['d_val'] for t in p.iter_tags()}
                b = read(d['DT_RELA'] + bias, d['DT_RELASZ'])
                for i in range(0, len(b), 24):
                    o, inf, a = struct.unpack_from('<QQq', b, i)
                    if inf & 0xffffffff == 1027:
                        got[o + bias] = a + bias
    objs = glob.glob(root + '/build/lto/*.lto.o') + glob.glob(root + '/build/obj/**/*.o', recursive=True)
    votes = collections.defaultdict(collections.Counter)
    with ProcessPoolExecutor(6) as ex:
        for res in ex.map(relocations, objs, chunksize=16):
            by = collections.defaultdict(list)
            for n, off, t, y, add in res:
                if n in fn: by[n].append((off, t, y, add))
            for n, l in by.items():
                pages = {}
                for off, t, y, add in sorted(l):
                    w = read(fn[n] + off, 4)
                    if not w: continue
                    w = struct.unpack('<I', w)[0]; pc = fn[n] + off
                    if t in (275, 311) and w & 0x9f000000 == 0x90000000:
                        imm = (w >> 29 & 3) | (w >> 3 & 0x1ffffc)
                        imm -= (imm & 0x100000) << 1
                        pages[(y, add, t == 311)] = (pc & ~0xfff) + (imm << 12)
                    elif t == 277 and (y, add, False) in pages and w & 0x7f800000 == 0x11000000:
                        votes[y][pages[(y, add, False)] + (w >> 10 & 0xfff) - add] += 1
                    elif t in (278, 284, 285, 286, 299) and (y, add, False) in pages and w & 0x3b000000 == 0x39000000:
                        sh = {278: 0, 284: 1, 285: 2, 286: 3, 299: 4}[t]
                        votes[y][pages[(y, add, False)] + ((w >> 10 & 0xfff) << sh) - add] += 1
                    elif t == 312 and (y, add, True) in pages and w & 0xffc00000 == 0xf9400000:
                        slot = pages[(y, add, True)] + ((w >> 10 & 0xfff) << 3)
                        if slot in got: votes[y][got[slot] - add] += 1
    split = 0
    with open(out, 'w', newline='\n') as o:
        for y, c in sorted(votes.items()):
            a, k = c.most_common(1)[0]; total = sum(c.values()); split += k != total
            o.write(f'{y}\t{a:#x}\t{k}\t{total}\n')
    print(len(votes), 'symbols;', split, 'with disagreeing references')

if __name__ == '__main__':
    main()

"""Lists the game's own symbols that its source refers to but defines nowhere, with the original's bytes.
usage: missing.py DECOMP_FOLDER ADDRESSES.tsv OUT.txt"""
import collections, csv, glob, os, re, struct, subprocess, sys
sys.path.insert(0, __file__.rsplit('missing.py', 1)[0])
from concurrent.futures import ProcessPoolExecutor
from elftools.elf.elffile import ELFFile
root, tsv, out = sys.argv[1:4]
def syms(p):
    d, u = set(), set()
    for y in ELFFile(open(p, 'rb')).get_section_by_name('.symtab').iter_symbols():
        if y.name and y['st_info']['bind'] != 'STB_LOCAL':
            (u if y['st_shndx'] == 'SHN_UNDEF' else d).add(y.name)
    return d, u
if __name__ == '__main__':
    A = {l.split('\t')[0]: int(l.split('\t')[1], 16) for l in open(tsv)}
    D, U = set(), collections.Counter()
    objs = glob.glob(root + '/build/lto/*.lto.o') + glob.glob(root + '/build/obj/**/*.o', recursive=True)
    with ProcessPoolExecutor(6) as ex:
        for d, u in ex.map(syms, objs, chunksize=16):
            D |= d; U.update(u)
    m = [y for y in U if y not in D and y.startswith('_Z') and not re.match(r'_Z(TV|TI|TS|NK?|GV|TT)?(N?K?2nn|NSt|NKSt|St|N9__gnu|Znw|Zdl|n[wa]|d[la])', y)]
    dem = subprocess.run([os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw') + '/bin/llvm-cxxfilt.exe'], input='\n'.join(m), capture_output=True, text=True).stdout.split('\n')
    e = ELFFile(open(root + '/orig/v101/main.elf', 'rb')); raw = open(root + '/orig/v101/main.elf', 'rb').read()
    segs = [(p['p_vaddr'], p['p_offset'], p['p_filesz'], p['p_memsz']) for p in e.iter_segments() if p['p_type'] == 'PT_LOAD']
    bias = 0x7100000000 if segs[0][0] < 0x7100000000 else 0
    rel = {}
    for s in e.iter_sections():
        if s['sh_type'] == 'SHT_RELA':
            for r in s.iter_relocations():
                if r['r_info_type'] == 1027: rel[r['r_offset'] + bias] = r['r_addend'] + bias
    def read(a, n):
        for v, o, z, mem in segs:
            if v + bias <= a < v + bias + z: return raw[o + a - v - bias:o + a - v - bias + n]
            if v + bias <= a < v + bias + mem: return None
    def text(a):
        b = read(a, 80)
        return repr(b.split(b'\0')[0].decode('utf8', 'replace')) if b else '?'
    n = collections.Counter()
    with open(out, 'w', encoding='utf8', newline='\n') as o:
        for y, d in sorted(zip(m, dem), key=lambda x: x[1]):
            a = A.get(y)
            if a is None: k, v = 'no address', ''
            else:
                b = read(a, 32)
                if b is None: k, v = 'zero at start', ''
                elif a in rel: k, v = 'pointer', f'-> {rel[a]:#x} {text(rel[a])}'
                else: k, v = 'values', b.hex(' ', 4)
            n[k] += 1; o.write(f'{k}\t{a or 0:#x}\t{U[y]}\t{d}\t{v}\n')
    print(len(m), dict(n), len(rel), 'relocations')

"""Writes sdk/simd/neon_names.h. SIMDe gives the NEON names as function-like macros, which break on arguments such as
float32x2_t{-1.0f, 0.0f}. For each name the game uses this makes a plain alias of SIMDe's function instead."""
import glob, os, re
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
used = set()
for d in ('game/src', 'game/include', 'sdk/include', 'sdk/src', 'host/src'):
    for f in glob.glob(f'{root}/{d}/**/*.*', recursive=True):
        if f.endswith(('.h', '.cpp')):
            used |= set(re.findall(r'\bv[a-z0-9_]*_[a-z]*(?:8|16|32|64)[a-z0-9_]*\b(?=\s*\()', open(f, encoding='utf8').read()))
functions = set()
for f in glob.glob(f'{root}/extern/simde/arm/neon/*.h'):
    t = open(f, encoding='utf8').read()
    functions |= set(re.findall(r'^simde_(v\w+)\s*\(', t, re.M)) - set(re.findall(r'#\s*define simde_(v\w+)\(', t))
names = sorted(used & functions)
with open(f'{root}/sdk/simd/neon_names.h', 'w', encoding='utf8', newline='\n') as o:
    o.write('#pragma once\n// Written by tools/gen_neon_names.py.\n')
    for n in names:
        o.write(f'#undef {n}\n#define {n} simde_{n}\n')
print(len(names), 'plain;', 'still macros:', ' '.join(sorted(n for n in used - functions)))

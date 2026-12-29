"""Writes stand-ins for everything the linker still can't find: a function prints its own name and stops the program, an
object is zeroed memory. usage: gen_missing.py LINK_LOG OUT.S LIST.txt   (LINK_LOG: ld.lld errors with --no-demangle)"""
import os, re, subprocess, sys
log, out, listing = sys.argv[1:4]
names = sorted(set(re.findall(r'undefined symbol: (\S+)', open(log, encoding='utf8', errors='replace').read())))
filt = os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw') + '/bin/llvm-cxxfilt.exe'
plain = subprocess.run([filt], input='\n'.join(names), capture_output=True, text=True).stdout.split('\n')
arm = '--arm' in sys.argv
code, data, zero, funcs, objs = [], [], [], 0, 0
for i, (m, d) in enumerate(zip(names, plain)):
    is_function = '(' in d.replace('(anonymous namespace)', '') or not m.startswith('_Z')
    if is_function:
        funcs += 1
        jump = f'adrp x0, .Ln{i}\nadd x0, x0, :lo12:.Ln{i}\nb pce_missing' if arm else f'leaq .Ln{i}(%rip), %rcx\njmp pce_missing'
        code.append(f'.globl "{m}"\n"{m}":\n{jump}')
        data.append('.Ln%d: .asciz "%s"' % (i, d.replace('\\', '\\\\').replace('"', '\\"')))
    else:
        objs += 1
        # Larger than any table of the game, since the real size isn't known here.
        zero.append(f'.balign 64\n.globl "{m}"\n"{m}": .zero 0x24000')
open(out, 'w', newline='\n').write('.text\n' + '\n'.join(code) + '\n.data\n' + '\n'.join(data) + '\n.bss\n' + '\n'.join(zero) + '\n')
open(listing, 'w', encoding='utf8', newline='\n').write('\n'.join(sorted(plain[:len(names)])) + '\n')
print(funcs, 'functions,', objs, 'objects')

"""Makes readable text of the game's scripts from what the program writes with PCE_SCRIPT_DUMP=FOLDER
(game/src/encore/script_dump.cpp, which also says what the dump's lines hold).
usage: decompile.py DUMP_FOLDER OUT_FOLDER [part of a path ...]
For each script file it writes FILE.as, close to source, and FILE.lst, the plain instructions with every name resolved.
What it cannot fold stays visible: a jump that fits no if or loop is `goto L123`, an instruction it does not know is asm(...).
"""
import json, os, re, struct, sys
sys.setrecursionlimit(20000)

# ---- the dump -------------------------------------------------------------------------------------------------------

class Tables:
    """The program's own types, enums and functions, and those of one script file on top."""
    def __init__(self, base=None):
        self.enums = dict(base.enums) if base else {}
        self.types = dict(base.types) if base else {}
        self.calls = dict(base.calls) if base else {}
        self.source = {}

    def add(self, row):
        if row[0] == 'enum': self.enums[row[1]] = row[2]
        elif row[0] == 'type': self.types[row[1]] = row
        elif row[0] == 'called':
            self.calls[row[1]['id']] = row[1]
            if row[2]: self.source[row[1]['id']] = row[2]


def read(path):
    with open(path, encoding='utf8', errors='replace') as file:
        for line in file: yield json.loads(line)


def bare(name):
    """A type's name without const, reference and handle marks."""
    return re.sub(r'(&(in|out|inout)?|@|\bconst\b)', '', name or '').strip()

# ---- expressions: tuples, and V for a variable's slot ----------------------------------------------------------------

class V:
    __slots__ = ('slot', 'pos', 'name', 'type', 'web', 'temp')
    def __init__(self, slot, pos): self.slot, self.pos, self.name, self.type, self.web, self.temp = slot, pos, None, None, None, True


class S:
    """A statement: kind '=' (dst, src), 'x' (src), 'return' (src or None), 'asm' (text)."""
    __slots__ = ('pos', 'kind', 'dst', 'src', 'maydefs', 'declares')
    def __init__(self, pos, kind, dst=None, src=None, maydefs=()):
        self.pos, self.kind, self.dst, self.src, self.maydefs, self.declares = pos, kind, dst, src, list(maydefs), None


def walk(e):
    """Every node of an expression."""
    if isinstance(e, V): yield e
    elif isinstance(e, tuple):
        yield e
        for x in e[1:]:
            if isinstance(x, (tuple, V)): yield from walk(x)
            elif isinstance(x, list):
                for y in x: yield from walk(y)


def replace(e, old, new):
    if e is old: return new
    if isinstance(e, tuple): return tuple(replace(x, old, new) if isinstance(x, (tuple, V)) else [replace(y, old, new) for y in x] if isinstance(x, list) else x for x in e)
    return e


NEGATED = {'==': '!=', '!=': '==', '<': '>=', '>=': '<', '>': '<=', '<=': '>'}
def negate(e):
    if isinstance(e, V): return ('u', '!', e)
    if e[0] == 'b' and e[1] in NEGATED: return (e[0], NEGATED[e[1]]) + e[2:]
    if e[0] == 'b' and e[1] in ('&&', '||'): return ('b', '||' if e[1] == '&&' else '&&', negate(truth(e[2])), negate(truth(e[3])), 'bool')
    if e[0] == 'u' and e[1] == '!': return truth(e[2])
    return ('u', '!', e)


def truth(e): return ('u', '', e) if isinstance(e, V) else e


def strip(e):
    """An address or what it points to is written as the thing itself, as in the source."""
    while isinstance(e, tuple) and (e[0] in '&*' or e[0] == 'u' and e[1] == ''): e = e[2] if e[0] == 'u' else e[1]
    return e


def deref(e): return e[1] if isinstance(e, tuple) and e[0] == '&' else ('*', e)


BINARY = {'ADD': '+', 'SUB': '-', 'MUL': '*', 'DIV': '/', 'MOD': '%', 'POW': '**', 'BAND': '&', 'BOR': '|', 'BXOR': '^', 'BSLL': '<<', 'BSRL': '>>>', 'BSRA': '>>'}
OPERATORS = {'opAdd': '+', 'opSub': '-', 'opMul': '*', 'opDiv': '/', 'opMod': '%', 'opEquals': '==', 'opAssign': '=', 'opAddAssign': '+=',
             'opSubAssign': '-=', 'opMulAssign': '*=', 'opDivAssign': '/=', 'opAnd': '&', 'opOr': '|', 'opXor': '^', 'opAndAssign': '&=', 'opOrAssign': '|='}
REVERSED = {'opAdd_r': '+', 'opSub_r': '-', 'opMul_r': '*', 'opDiv_r': '/'}
TESTS = {'TZ': '==', 'TNZ': '!=', 'TS': '<', 'TNS': '>=', 'TP': '>', 'TNP': '<='}
JUMPS = {'JZ': '==', 'JLowZ': '==', 'JNZ': '!=', 'JLowNZ': '!=', 'JS': '<', 'JNS': '>=', 'JP': '>', 'JNP': '<='}
NOTHING = {'SUSPEND', 'JitEntry', 'LINE', 'ObjInfo', 'Block', 'VarDecl', 'TryBlock', 'CHKREF', 'ChkRefS', 'ChkNullV', 'ChkNullS', 'ClrHi'}
CASTS = {'iTOf': 'f', 'uTOf': 'f', 'fTOi': 'int', 'fTOu': 'uint', 'sbTOi': 'int', 'swTOi': 'int', 'ubTOi': 'int', 'uwTOi': 'int', 'iTOb': 'int8', 'iTOw': 'int16',
         'dTOi': 'int', 'dTOu': 'uint', 'dTOf': 'float', 'iTOd': 'double', 'uTOd': 'double', 'fTOd': 'double', 'i64TOi': 'int', 'uTOi64': 'int64', 'iTOi64': 'int64',
         'fTOi64': 'int64', 'dTOi64': 'int64', 'fTOu64': 'uint64', 'dTOu64': 'uint64', 'i64TOf': 'float', 'u64TOf': 'float', 'i64TOd': 'double', 'u64TOd': 'double'}
CASTS['iTOf'] = CASTS['uTOf'] = 'float'

READS_R = {'PshRPtr', 'CpyRtoV4', 'CpyRtoV8'} | set(TESTS) | set(JUMPS) | {a + b for a in ('RDR', 'WRTV') for b in '1248'} | {a + 'C' + b for a in ('IN', 'DE') for b in ('i', 'i8', 'i16', 'i64', 'f', 'd')}
CALLS = {'CALL', 'CALLSYS', 'CALLBND', 'CALLINTF', 'Thiscall1', 'CallPtr'}
WRITES_R = CALLS | {'PopRPtr', 'LDG', 'LDV', 'LdGRdR4', 'LoadThisR', 'LoadRObjR', 'LoadVObjR', 'CpyVtoR4', 'CpyVtoR8', 'CMPi', 'CMPu', 'CMPf', 'CMPd', 'CMPi64', 'CMPu64', 'CmpPtr', 'CMPIi', 'CMPIu', 'CMPIf'}
READS_O, WRITES_O = {'STOREOBJ'}, CALLS | {'LOADOBJ', 'Cast', 'ALLOC'}


class Block:
    def __init__(self, start): self.start, self.code, self.statements, self.end, self.condition, self.targets, self.state, self.leaving = start, [], [], None, None, [], None, None


class Function:
    def __init__(self, head, tables, bodyless=None):
        self.word, self.f, self.variables, self.objects, self.lines = head
        self.tables, self.code, self.temps, self.notes, self.kinds = tables, [], 0, [], {}
        self.flat, self.switches = False, set()

    # ---- names of slots ----

    def layout(self):
        """The parameters' slots, which count down from 0."""
        self.parameters, at = {}, 0
        if self.f['obj']: self.parameters[0] = ('this', [self.f['obj'], 2, 'o']); at = -2
        if self.f['stack']: self.parameters[at] = ('$return', self.f['ret']); at -= 2
        for i, (kind, name, _) in enumerate(self.f['p']):
            self.parameters[at] = (name or 'arg%d' % i, kind); at -= kind[1] + (1 if '?' in kind[0] else 0)
        self.locals = {}
        for name, kind, slot, pos in self.variables:
            if slot > 0 and name: self.locals.setdefault(slot, []).append((pos, name, kind))
        for v in self.locals.values(): v.sort(key=lambda x: x[0])
        self.slot_types = {slot: kind for slot, kind, _ in self.objects}

    def name(self, v):
        if v.slot in self.parameters: v.name, v.type = self.parameters[v.slot]; v.temp = False; return
        for pos, name, kind in reversed(self.locals.get(v.slot, [])):
            if pos <= v.pos + 1: v.name, v.type, v.temp, v.web = name, kind, False, (v.slot, pos); return
        if v.slot in self.slot_types: v.type = [self.slot_types[v.slot], 2, 'o']

    # ---- instructions to statements ----

    def blocks_of(self):
        starts = {0}
        for i, (pos, op, w, d, *m) in enumerate(self.code):
            after = self.code[i + 1][0] if i + 1 < len(self.code) else None
            if op == 'JMP' or op in JUMPS:
                starts.add(pos + 2 + d[0]); starts.add(after)
            elif op in ('RET', 'JMPP'): starts.add(after)
        starts.discard(None)
        out = []
        for row in self.code:
            if row[0] in starts or not out: out.append(Block(row[0]))
            out[-1].code.append(row)
        self.index = {b.start: i for i, b in enumerate(out)}
        for i, b in enumerate(out):
            pos, op, w, d = b.code[-1][:4]
            if op == 'JMP': b.targets = [self.index[pos + 2 + d[0]]]
            elif op in JUMPS: b.targets = [self.index[pos + 2 + d[0]]] + ([i + 1] if i + 1 < len(out) else [])
            elif op == 'JMPP':
                k = i + 1
                while k < len(out) and out[k].code[0][1] == 'JMP': b.targets.append(k); k += 1
            elif op != 'RET' and i + 1 < len(out): b.targets = [i + 1]
        return out

    def run(self):
        self.layout()
        self.blocks = self.blocks_of()
        for i, b in enumerate(self.blocks):
            before = [p for p in self.blocks[:i] if i in p.targets and p.state]
            falls = [p for p in before if p is self.blocks[i - 1]]
            state = (falls or before or [None])[-1]
            self.stack, self.R, self.O = (list(state.state[0]), state.state[1], state.state[2]) if state else ([], None, None)
            self.join(b, before)
            self.b = b
            for row in b.code: self.step(row)
            b.state = (self.stack, self.R, self.O)
        for b in self.blocks:
            for k in range(len(b.statements) - 1, 0, -1):
                one, two = b.statements[k - 1], b.statements[k]; to = two.dst[1] if isinstance(two.dst, tuple) and two.dst[0] == '*' else two.dst
                if one.kind == two.kind == '=' and isinstance(one.dst, V) and isinstance(to, V) and one.dst.slot == to.slot is not None and isinstance(one.src, tuple) and one.src[0] == 'new' and not one.src[2]:
                    two.dst = V(to.slot, two.pos); del b.statements[k - 1]
        self.exits = {i for i, b in enumerate(self.blocks) if b.code[-1][1] == 'RET' and all(s.kind == 'return' for s in b.statements)
                      and not any(row[1] in WRITES_R and row[1] not in CALLS or row[1] in WRITES_O and row[1] not in CALLS for row in b.code)}
        for i, b in enumerate(self.blocks):
            if i not in self.exits and any(t in self.exits for t in b.targets):
                _, self.R, self.O = b.state
                b.leaving = S(b.code[-1][0], 'return', None, self.result())

    def join(self, b, before):
        """Where paths meet that left different things in a register or on the stack, they set a temporary."""
        if len(before) < 2: return
        def meet(values):
            if any(v is None for v in values) or all(v is values[0] or v == values[0] for v in values): return None
            v = self.fresh(None, b.start)
            for p, value in zip(before, values):
                w = V(None, p.code[-1][0]); w.name, w.type, w.web = v.name, v.type, v.web
                p.statements.append(S(p.code[-1][0], '=', w, value))
            return v
        used = {}
        for row in b.code:
            op = row[1]
            for register, reads, writes in (('R', READS_R, WRITES_R), ('O', READS_O, WRITES_O)):
                if register in used: continue
                if op in reads or op == 'RET' and self.f['ret'][0] != 'void' and not self.f['stack']: used[register] = True
                elif op in writes and not (op in CALLS and self.tables.calls.get(row[3][0] if row[3] else 0, {'ret': ['']})['ret'][0] == 'void'): used[register] = False
        if used.get('R') and not all(row[1] in ('RET', 'FREE') or row[1] in NOTHING for row in b.code): self.R = meet([p.state[1] for p in before]) or self.R
        if used.get('O') and not all(row[1] in ('RET', 'FREE') or row[1] in NOTHING for row in b.code): self.O = meet([p.state[2] for p in before]) or self.O
        if len({len(p.state[0]) for p in before}) == 1:
            for k in range(len(self.stack)):
                v = meet([p.state[0][k][0] for p in before])
                if v: self.stack[k] = (v, self.stack[k][1])

    def emit(self, pos, kind, dst=None, src=None, maydefs=()):
        self.b.statements.append(S(pos, kind, dst, src, maydefs))

    def fresh(self, kind, pos):
        self.temps += 1
        v = V(None, pos); v.name, v.type, v.web = 'r%d' % self.temps, kind, ('r', self.temps)
        return v

    def push(self, e, size=2): self.stack.append((e, size))

    def pop(self, size=2):
        if not self.stack: self.notes.append('stack'); return ('raw', '?')
        e, have = self.stack.pop()
        if have > size and size == 1: self.stack.append((('raw', 'high'), 1))
        elif have < size and self.stack and isinstance(e, tuple) and e[0] == 'c':  # 8 bytes pushed as two halves
            low, _ = self.stack.pop(); return ('raw', '%s:%s' % (low, e))
        return e

    def store(self, pos, target, value):
        """target: an address expression."""
        dst = deref(target)
        if isinstance(dst, V): dst = V(dst.slot, pos) if dst.slot is not None else ('*', dst)
        self.emit(pos, '=', dst, value)

    def arguments(self, f):
        out, maydefs = [], []
        for kind, name, _ in f['p']:
            e = self.pop(kind[1] if kind[0] != '?' and '?' not in kind[0] else 2)
            if '?' in kind[0]: e = ('any', e, self.pop(1))
            out.append(e)
            if 'r' in kind[2] and not re.search(r'&in\b', kind[0]) and not kind[0].startswith('const'): maydefs.append(e)
        return out, maydefs

    def call(self, pos, f, op):
        this = self.pop() if f['obj'] and not re.match(r'\$(beh[34]|fact|list)', f['name']) and f['kind'] != 6 else None
        result = self.pop() if f['stack'] else None
        args, maydefs = self.arguments(f)
        name = f['name']
        if op == 'CallPtr': this, name = None, name
        if this is not None and re.match(r'\$beh[01]$', name) or this is not None and name == bare(f['obj']).split('::')[-1].split('<')[0]:
            self.store(pos, this, ('new', f['obj'], args, f)); return
        if this is not None and re.match(r'\$beh2$', name): return
        if this is not None and not f['const'] : maydefs.append(this)
        if this is not None and name == 'opAssign' and len(args) == 1:
            self.store(pos, this, deref(args[0]) if isinstance(args[0], tuple) else args[0]); self.R = this; return
        slots = [V(e[1].slot, pos) for e in maydefs if isinstance(e, tuple) and e[0] == '&' and isinstance(e[1], V) and e[1].slot is not None]
        e = ('call', f, [this] if this is not None else [], args)
        if result is not None:
            self.store(pos, result, e); self.b.statements[-1].maydefs = slots; self.R = None; return
        kind = f['ret']
        if kind[0] == 'void': self.emit(pos, 'x', None, e, slots); return
        v = self.fresh(kind, pos)
        self.emit(pos, '=', v, e, slots)
        if 'r' in kind[2]: self.R = v
        elif 'o' in kind[2]: self.O = v
        else: self.R = v

    def step(self, row):
        pos, op, w, d = row[:4]; m = row[4] if len(row) > 4 else None
        use = lambda i=0: V(w[i], pos)
        def put(value, i=0): self.emit(pos, '=', V(w[i], pos), value)
        const = lambda i=0: ('c', d[i])
        if op in NOTHING: return
        if op == 'PopPtr': self.pop()
        elif op == 'PshC4': self.push(const(), 1)
        elif op == 'PshC8': self.push(('c8', (d[0] & 0xffffffff) | d[1] << 32), 2)
        elif op == 'PshV4': self.push(use(), 1)
        elif op in ('PshV8', 'PshVPtr'): self.push(use(), 2)
        elif op in ('PSF', 'VAR'): self.push(('&', use()), 2)
        elif op == 'PshNull': self.push(('raw', 'null'), 2)
        elif op == 'PGA': self.push(('&', self.glob(m)) if 'g' in (m or {}) else self.glob(m), 2)
        elif op == 'PshGPtr': self.push(self.glob(m), 2)
        elif op == 'PshG4': self.push(self.glob(m), 1)
        elif op == 'OBJTYPE': self.push(('raw', 'type ' + str(m)), 2)
        elif op == 'TYPEID': self.push(('raw', 'type ' + str(m)), 1)
        elif op == 'FuncPtr': self.push(('raw', '@' + self.tables.calls[m]['name'] if m in self.tables.calls else 'null'), 2)
        elif op == 'SwapPtr': a, b = self.pop(), self.pop(); self.push(a); self.push(b)
        elif op == 'RDSPtr': self.push(deref(self.pop()))
        elif op == 'PopRPtr': self.R = self.pop()
        elif op == 'PshRPtr': self.push(self.R if self.R is not None else ('raw', 'R'))
        elif op in ('GETREF',): pass  # VAR pushed the address already
        elif op in ('GETOBJ', 'GETOBJREF'):
            at, left = len(self.stack) - 1, w[0]
            while at >= 0 and left > 0: left -= self.stack[at][1]; at -= 1
            if at >= 0: self.stack[at] = (deref(self.stack[at][0]), 2)
        elif op == 'ADDSi': self.push(self.member(self.pop(), m, w[0]))
        elif op == 'LoadThisR': self.R = self.member(V(0, pos), m, w[0])
        elif op == 'LoadRObjR': self.R = self.member(use(), m, w[1])
        elif op == 'LoadVObjR': self.R = self.member(('&', use()), m, w[1])
        elif op == 'LDG': self.R = ('&', self.glob(m)) if 'g' in (m or {}) else self.glob(m)
        elif op == 'LDV': self.R = ('&', use())
        elif op == 'LdGRdR4': self.R = ('&', self.glob(m)); put(self.glob(m))
        elif op in ('RDR1', 'RDR2', 'RDR4', 'RDR8'): put(deref(self.R) if self.R is not None else ('raw', 'R'))
        elif op in ('WRTV1', 'WRTV2', 'WRTV4', 'WRTV8'): self.store(pos, self.R if self.R is not None else ('raw', 'R'), use())
        elif op in ('INCi', 'INCi8', 'INCi16', 'INCf', 'INCd', 'INCi64', 'DECi', 'DECi8', 'DECi16', 'DECf', 'DECd', 'DECi64'):
            one = ('c', 0x3f800000) if op[3] in 'fd' else ('c', 1)
            self.store(pos, self.R, ('b', '+' if op[0] == 'I' else '-', deref(self.R), one, 'float' if op[3] in 'fd' else 'int'))
        elif op in ('IncVi', 'DecVi'): put(('b', '+' if op[0] == 'I' else '-', use(), ('c', 1), 'int'))
        elif op in ('SetV4', 'SetV2'): put(const())
        elif op == 'SetV1': put(('c', d[0] & 0xff, 1))
        elif op == 'SetV8': put(('c8', (d[0] & 0xffffffff) | d[1] << 32))
        elif op == 'ClrVPtr': put(('raw', 'null'))
        elif op in ('CpyVtoV4', 'CpyVtoV8'): put(use(1))
        elif op in ('CpyVtoR4', 'CpyVtoR8'): self.R = use()
        elif op in ('CpyRtoV4', 'CpyRtoV8'): put(self.R if self.R is not None else ('raw', 'R'))
        elif op == 'CpyVtoG4': self.emit(pos, '=', self.glob(m), use())
        elif op == 'CpyGtoV4': put(self.glob(m))
        elif op == 'SetG4': self.emit(pos, '=', self.glob(m), ('c', d[2]))
        elif op in ('CMPi', 'CMPu', 'CMPf', 'CMPd', 'CMPi64', 'CMPu64', 'CmpPtr'):
            self.R = ('cmp', use(0), use(1), {'f': 'float', 'd': 'double'}.get(op[3:4], 'handle' if op == 'CmpPtr' else 'int'))
        elif op in ('CMPIi', 'CMPIu', 'CMPIf'): self.R = ('cmp', use(), const(), 'float' if op[-1] == 'f' else 'int')
        elif op in TESTS: self.R = self.test(TESTS[op])
        elif op == 'NOT': put(negate(truth(use())))
        elif op[:3] == 'NEG': put(('u', '-', use(), {'f': 'float', 'd': 'double'}.get(op[3], 'int')))
        elif op[:4] == 'BNOT': put(('u', '~', use(), 'int'))
        elif op in CASTS: put(('cast', CASTS[op], use(1) if len(w) > 1 else use()))
        elif (match := re.match(r'(ADD|SUB|MUL|DIV|MOD|POW|BAND|BOR|BXOR|BSLL|BSRL|BSRA)(I?)(i64|u64|di|i|u|f|d|64)?$', op)):
            kind = {'f': 'float', 'd': 'double', 'di': 'double'}.get(match[3], 'int')
            put(('b', BINARY[match[1]], use(1), const() if match[2] else use(2), kind))
        elif op in ('CALL', 'CALLSYS', 'CALLBND', 'CALLINTF', 'Thiscall1'):
            f = self.tables.calls.get(d[0])
            if f is None: self.emit(pos, 'asm', None, ('raw', '%s %d' % (op, d[0]))); return
            self.call(pos, f, op)
        elif op == 'CallPtr':
            v = use(); self.name(v)
            f = next((f for f in self.tables.calls.values() if v.type and f['kind'] == 4 and f['name'] == bare(v.type[0])), None)
            if f is None:  # which arguments it takes is not known here: all that wait on the stack
                f = {'name': '', 'obj': None, 'kind': 4, 'ret': ['?', 1, ''], 'stack': False, 'const': False, 'p': [[self.type_of(e) or ['?', n, ''], '', None] for e, n in reversed(self.stack)]}
            self.call(pos, dict(f, name=v.name or f['name'], obj=None), op)
        elif op == 'ALLOC':
            f = self.tables.calls.get(d[2]); args = self.arguments(f)[0] if f else []
            self.store(pos, self.pop(), ('new', m, args, f))
        elif op == 'FREE': pass
        elif op == 'LOADOBJ': self.O = use()
        elif op == 'STOREOBJ': put(self.O if self.O is not None else ('raw', 'O'))
        elif op == 'REFCPY': target = self.pop(); self.store(pos, target, self.stack[-1][0] if self.stack else ('raw', '?'))
        elif op == 'RefCpyV': put(self.stack[-1][0] if self.stack else ('raw', '?'))
        elif op == 'COPY':
            target = self.pop(); source = self.pop(); self.store(pos, target, deref(source)); self.push(target)
        elif op == 'Cast': self.O = ('cast', m, deref(self.pop()))
        elif op == 'AllocMem': put(('raw', 'list'))
        elif op == 'SetListSize': self.emit(pos, '=', ('item', use(), d[0]), ('raw', 'count %d' % d[1]))
        elif op == 'PshListElmnt': self.push(('&', ('item', use(), d[0])))
        elif op == 'SetListType': self.emit(pos, '=', ('item', use(), d[0]), ('raw', 'type %s' % m))
        elif op == 'JMP': pass
        elif op in JUMPS: self.b.condition = self.test(JUMPS[op])
        elif op == 'JMPP': self.b.condition = use()
        elif op == 'RET': self.emit(pos, 'return', None, self.result())
        else: self.emit(pos, 'asm', None, ('raw', ' '.join([op, str(w), str(d), str(m or '')])))

    def result(self):
        kind = self.f['ret']
        if kind[0] == 'void' or self.f['stack']: return None
        return self.O if 'o' in kind[2] and 'r' not in kind[2] else self.R

    def test(self, sign):
        r = self.R if self.R is not None else ('raw', 'R')
        if isinstance(r, tuple) and r[0] == 'cmp': return ('b', sign, r[1], r[2], r[3])
        if isinstance(r, V) and not (r.slot is None and (r.type or ['', 0, ''])[2] == 'b') and sign not in ('==', '!='): return ('b', sign, r, ('c', 0), 'int')
        return negate(truth(r)) if sign == '==' else truth(r) if sign == '!=' else ('b', sign, r, ('c', 0), 'int')

    def glob(self, m):
        if m is None: return ('raw', 'null')
        if 's' in m: return ('s', m['s'])
        if 'g' in m: return ('g', m['g'], m['t'])
        return ('raw', 'global_%x' % m['unknown'])

    def member(self, base, type_name, offset):
        """The address of the member at `offset` of what base points to."""
        row = self.tables.types.get(bare(type_name)); thing = deref(base)
        for _ in range(8):
            if not row: break
            for at, name, kind, composite, indirect in row[5]:
                if at == offset and not composite: return ('&', ('m', thing, name, kind))
            for at, name, kind, composite, indirect in row[5]:
                if composite and at + (0 if indirect else composite) == offset: return ('&', ('m', thing, name, kind))
            inner = [(at, name, kind) for at, name, kind, composite, indirect in row[5] if at < offset and bare(kind[0]) in self.tables.types and '@' not in kind[0]
                     and offset < at + self.tables.types[bare(kind[0])][3]]
            if not inner: break
            at, name, kind = inner[-1]; thing = ('m', thing, name, kind); offset -= at; row = self.tables.types[bare(kind[0])]
        return ('&', ('m', thing, 'at_0x%x' % offset, None)) if offset else base

    # ---- which value a temporary holds: definitions that reach a common use are one ----

    def webs(self):
        events = {}
        def see(v, order):
            if isinstance(v, V) and v.web is None and v.slot is not None: events.setdefault(v.pos, []).append((order, v))
        self.uses, self.defs = {}, {}
        seen = set()
        for b in self.blocks:
            parts = [e for s in b.statements + ([b.leaving] if b.leaving else []) for e in ((s.src, 0), (s.dst, 2 if isinstance(s.dst, V) else 0)) if e[0] is not None] + ([(b.condition, 0)] if b.condition is not None else [])
            for e, order in parts:
                for v in walk(e):
                    if isinstance(v, V) and id(v) not in seen:
                        seen.add(id(v))
                        if v.slot is not None:
                            self.name(v)
                            if v.temp: see(v, order)
            for s in b.statements:
                for v in s.maydefs:
                    self.name(v)
                    if v.temp: see(v, 1)
        parent = {}
        def find(x):
            while parent.setdefault(x, x) != x: x = parent[x]
            return x
        into, out = [{} for _ in self.blocks], [None] * len(self.blocks)
        work = [0]
        def flow(i, final=False):
            now = {k: set(v) for k, v in into[i].items()}
            for row in self.blocks[i].code:
                for order, v in sorted(events.get(row[0], ()), key=lambda x: x[0]):
                    key = (v.slot, v.pos, order)
                    if order == 2: now[v.slot] = {key}
                    else:
                        reach = now.setdefault(v.slot, set()) or {(v.slot, -1, 2)}
                        if final:
                            for k in reach: parent[find(k)] = find(key)
                        if order == 1: now[v.slot] = set(reach) | {key}
                    if final: self.found.append((key, v))
            return now
        done = set()
        while work:
            i = work.pop(); now = flow(i)
            if i in done and now == out[i]: continue
            done.add(i); out[i] = now
            for t in self.blocks[i].targets:
                merged = into[t]; grew = t not in done
                for slot, keys in now.items():
                    have = merged.setdefault(slot, set())
                    if not keys <= have: have |= keys; grew = True
                if grew: work.append(t)
        self.found = []
        for i in sorted(done): flow(i, True)
        names = {}
        for key, v in self.found:
            v.web = ('t', find(key)); v.name = names.setdefault(v.web, 't%d' % (len(names) + 1))
            if v.type is None and v.slot in self.slot_types: v.type = [self.slot_types[v.slot], 2, 'o']

    # ---- blocks to if, while, switch ----

    def structure(self):
        last = self.blocks[-1]
        self.labels, self.loops = set(), set()
        tree = self.region(0, len(self.blocks), None, None, True)
        if self.agrees(tree): return tree
        # Plain jumps, which are always right.
        self.flat, self.labels, tree = True, set(), []
        for i, b in enumerate(self.blocks):
            if i in self.exits and i > 0 and self.f['ret'][0] != 'void' and not self.f['stack'] and i - 1 not in [j for j, p in enumerate(self.blocks) if i in p.targets and p.code[-1][1] != 'JMP']: continue
            tree += [('label', i)] + b.statements
            if b.code[-1][1] in JUMPS: tree.append(('if', b.condition, self.leave(i, b.targets[0], None, None, False), []))
            elif b.code[-1][1] == 'JMP' and (b.targets[0] != i + 1 or b.targets[0] in self.exits): tree += self.leave(i, b.targets[0], None, None, False)
            elif b.code[-1][1] == 'JMPP': tree.append(('raw', 'switch (%s) goto %s' % (self.text(b.condition), ', '.join('L%d' % self.blocks[t].start for t in b.targets)))); self.labels |= set(b.targets)
        return tree

    def agrees(self, tree):
        """Whether the ifs and loops lead from block to block exactly as the jumps do."""
        found = {}
        def place(i): return 'end' if i in self.exits else i
        def first(nodes, follow, stop, again):
            for n in nodes:
                if isinstance(n, S):
                    if n.kind == 'return': return 'end'
                elif n[0] in ('label', 'goto'): return place(n[1])
                elif n[0] == 'break': return stop
                elif n[0] == 'continue': return again
                elif n[0] == 'loop': return first(n[1], None, None, None)
            return follow
        def go(nodes, follow, stop, again):
            at = None
            for k, n in enumerate(nodes):
                after = lambda: first(nodes[k + 1:], follow, stop, again)
                goal = None
                if isinstance(n, S): goal = {'end'} if n.kind == 'return' else None
                elif n[0] == 'label':
                    if at is not None and at != n[1]: found[at] = {place(n[1])}
                    at = n[1]
                elif n[0] in ('goto', 'break', 'continue'): goal = {first([n], follow, stop, again)}
                elif n[0] == 'if':
                    goal = {first(n[2], after(), stop, again), first(n[3], after(), stop, again)}
                    go(n[2], after(), stop, again); go(n[3], after(), stop, again)
                elif n[0] == 'loop':
                    head = first(n[1], None, None, None)
                    step = first(n[1][n[1].index(('step',)):], None, None, None) if ('step',) in n[1] else head
                    if at is not None and at != head: found[at] = {head}
                    at = None
                    last = n[1][-1]  # (do ... while: a loop that ends with a test falls out of it)
                    ends = isinstance(last, tuple) and last[0] == 'if' and last[2:4] == ([('continue',)], [])
                    go(n[1], after() if ends else head, after(), step)
                elif n[0] == 'switch':
                    for m, arm in enumerate(n[2]): go(arm[2], first(n[2][m + 1][2], after(), after(), again) if m + 1 < len(n[2]) else after(), after(), again)
                    at = None
                if goal is not None and at is not None: found[at] = goal; at = None
            if at is not None: found[at] = {follow}
        go(tree, 'end', None, None)
        for i, goal in found.items():
            if i in self.exits or i in self.switches: continue
            want = {place(t) for t in self.blocks[i].targets} or {'end'}
            if goal != want: return False
        # Every block that can be reached is there.
        seen, work = set(), [0]
        while work:
            i = work.pop()
            if i in seen: continue
            seen.add(i); work += self.blocks[i].targets
        return all(i in found or i in self.exits or i in self.switches for i in seen)

    def leave(self, i, target, follow, loop, tail):
        """What a jump from block i to target is, in the words of the source."""
        if target in self.exits and self.f['ret'][0] != 'void' and not self.f['stack']: return [self.blocks[i].leaving]
        if target == follow: return []
        if loop and target == loop[1]: return [('break',)]
        if loop and target == loop[0]: return [('continue',)]
        if target in self.exits: return [self.blocks[i].leaving]
        self.labels.add(target)
        return [('goto', target)]

    def region(self, i, end, follow, loop, tail=False):
        out = []
        while i < end:
            b = self.blocks[i]
            rotated = self.rotated(i, end)
            if rotated:
                out += [('label', i)] + b.statements + [rotated[0]]; i = rotated[1]; continue
            back = [j for j in range(i, end) if i in self.blocks[j].targets and j >= i]
            if back and i not in self.loops:
                self.loops.add(i); stop = back[-1] + 1
                body = self.region(i, stop, i, (i, stop))
                out.append(('label', i)); out.append(('loop', body)); i = stop
                # (a loop that ends with a test falls out of its last block)
                continue
            out.append(('label', i))
            if i in self.exits and i > 0 and self.blocks[i - 1].code[-1][1] in ('JMP', 'RET') and (self.blocks[i - 1].targets != [i] or self.f['ret'][0] != 'void' and not self.f['stack']): i += 1; continue
            choice = self.switch(i, end, follow, loop)
            if choice: out += choice[0]; i = choice[1]; continue
            out += b.statements if b.code[-1][1] != 'RET' else b.statements
            if b.code[-1][1] in JUMPS:
                target, condition = b.targets[0], b.condition
                if i < target <= end and not (loop and target == loop[1]):
                    j, other = target, []
                    tailing = self.blocks[target - 1]
                    after = tailing.targets[0] if tailing.code[-1][1] == 'JMP' and target - 1 > i else None
                    if after is not None and target < after <= end and not (loop and after == loop[1]) and self.apart(target, after, i + 1) and not any(target in b2.targets for b2 in self.blocks[i + 1:target]):
                        body = self.region(i + 1, target, after, loop); other = self.region(target, after, after, loop); j = after
                    else: body = self.region(i + 1, target, target, loop)
                    out.append(('if', negate(condition), body, other)); i = j; continue
                out.append(('if', condition, self.leave(i, target, None, loop, tail), []))
                i += 1; continue
            if b.code[-1][1] == 'JMP':
                target = b.targets[0]
                if target != i + 1 or i + 1 >= end or target in self.exits and self.f['ret'][0] != 'void' and not self.f['stack']:
                    out += self.leave(i, target, follow if i + 1 >= end else None, loop, tail)
            elif b.code[-1][1] == 'JMPP': out.append(('raw', 'jump table %s' % [self.blocks[t].start for t in b.targets])); self.labels |= set(b.targets)
            elif i + 1 >= end and b.targets and b.targets[0] != follow: out += self.leave(i, b.targets[0], follow, loop, tail)
            i += 1
        return out

    def rotated(self, i, end):
        """for (...; test; step): a jump to the test, which stands behind the body."""
        b = self.blocks[i]
        if b.code[-1][1] != 'JMP': return None
        test, first = b.targets[0], i + 1
        if not first < test < end or first in self.loops: return None
        back = [j for j in range(test, end) if first in self.blocks[j].targets]
        if not back or self.blocks[back[-1]].code[-1][1] not in JUMPS: return None
        stop = back[-1] + 1
        step = test - 1 if test - 1 > first and self.blocks[test - 1].targets == [test] and len(self.blocks[test - 1].statements) == 1 and self.blocks[test - 1].statements[0].kind == '=' else None
        self.loops.add(first)
        head = self.region(test, stop, stop, (first, stop))
        if not head or not isinstance(head[-1], tuple) or head[-1][0] != 'if' or head[-1][2] != [('continue',)]: self.loops.discard(first); return None
        head[-1] = ('if', negate(head[-1][1]), [('break',)], [])
        body = self.region(first, step or test, step or test, (step or test, stop))
        return ('loop', head + body + ([('step',), ('label', step)] + self.blocks[step].statements if step else [])), stop

    def apart(self, start, end, first):
        """Whether nothing outside jumps into the middle of the other arm."""
        return not any(start < t < end for j, b in enumerate(self.blocks) if not start <= j < end for t in b.targets)

    def switch(self, i, end, follow, loop):
        """The compiler's switch: a test against the largest case, then tests or tables, then a jump to the default."""
        b = self.blocks[i]
        if b.code[-1][1] != 'JP' or b.condition[0] != 'b' or not isinstance(b.condition[2], V): return None
        slot, default = b.condition[2].slot, b.targets[0]
        def number(block, v):
            if isinstance(v, tuple): return v[1] if v[0] == 'c' else None
            for s in reversed(block.statements):
                if s.kind == '=' and isinstance(s.dst, V) and s.dst.slot == v.slot: return s.src[1] if isinstance(s.src, tuple) and s.src[0] == 'c' else None
        cases, k = {}, i
        while True:
            c = self.blocks[k]; op = c.code[-1][1]
            if k != i and any(row[1] not in ('SetV4', 'CMPi', 'CMPIi', 'SUBi', 'SUBIi', 'ADDIi', 'CMPu', 'CMPIu', 'CpyVtoV4') and row[1] not in JUMPS and row[1] not in ('JMP', 'JMPP') and row[1] not in NOTHING for row in c.code): return None
            if op in JUMPS:
                if c.condition[0] == 'u' or not isinstance(c.condition[2], V) or c.condition[2].slot != slot: return None
                value = number(c, c.condition[3])
                if value is None: return None
                if op == 'JZ': cases.setdefault(value, c.targets[0])
                elif op == 'JS' : low = value
                elif op != 'JP': return None
                k += 1
            elif op == 'JMPP':
                base = 0
                for s in c.statements:
                    if s.kind == '=' and isinstance(s.src, tuple) and s.src[0] == 'b' and s.src[1] in '+-':
                        base = number(c, s.src[3]); base = -base if s.src[1] == '+' and base is not None else base
                if base is None: return None
                for n, t in enumerate(c.targets):
                    goal = self.blocks[t].targets[0]
                    if goal != default: cases.setdefault(base + n, goal)
                k = c.targets[-1] + 1
            elif op == 'JMP':
                if c.targets[0] != default: return None
                k += 1; break
            else: return None
            if k >= end: return None
            if k in cases.values() or k == default: break
        dispatch = range(i, k)
        targets = sorted(set(cases.values()) | {default})
        if not cases or targets[0] < k: return None
        # The switch ends where its breaks go: the furthest jump out of its cases.
        stop = targets[-1]
        for j in range(k, targets[-1]):
            for t in self.blocks[j].targets:
                if t > stop and t <= end and not (loop and t == loop[1] and t != end) and t not in self.exits: stop = t
        if stop == targets[-1] and default == stop: pass
        if stop > end: return None
        arms = []
        for n, t in enumerate(targets):
            if t == stop: break
            upto = targets[n + 1] if n + 1 < len(targets) else stop
            names = sorted(v for v, goal in cases.items() if goal == t)
            body = self.region(t, upto, upto, (loop[0] if loop else None, stop))
            arms.append((names, t == default, body))
        value = b.condition[2]; self.switches |= set(dispatch)
        return [s for s in b.statements if not (s.kind == '=' and isinstance(s.src, tuple) and s.src[0] == 'c' and isinstance(b.condition[3], V) and s.dst.slot == b.condition[3].slot)] + [('switch', value, arms)], stop

    # ---- folding temporaries back into expressions ----

    def count(self, tree):
        self.uses, self.defs, self.may = {}, {}, {}
        def see(e):
            for v in walk(e):
                if isinstance(v, V) and v.web: self.uses[v.web] = self.uses.get(v.web, 0) + 1
        def go(nodes):
            for n in nodes:
                if isinstance(n, S):
                    if n.src is not None: see(n.src)
                    if isinstance(n.dst, V): self.defs[n.dst.web] = self.defs.get(n.dst.web, 0) + 1
                    elif n.dst is not None: see(n.dst)
                    for v in n.maydefs: self.may[v.web] = self.may.get(v.web, 0) + 1
                elif n[0] == 'if': see(n[1]); go(n[2]); go(n[3])
                elif n[0] == 'loop': go(n[1])
                elif n[0] == 'switch':
                    see(n[1])
                    for arm in n[2]: go(arm[2])
        go(tree)

    def is_bool(self, e):
        e = strip(e); kind = self.type_of(e)
        return isinstance(e, tuple) and e[0] == 'c' and len(e) > 2 or bool(kind) and bare(kind[0]) == 'bool'

    def infer(self):
        """The types of temporaries from what they are set to, compared with and passed as."""
        self.kinds = {}
        def tell(e, kind):
            e = strip(e)
            if isinstance(e, V) and e.web and e.type is None and kind and e.web not in self.kinds: self.kinds[e.web] = [kind[0].replace('&', ''), kind[1], kind[2].replace('r', '')]
        def see(e):
            for x in walk(e):
                if not isinstance(x, tuple): continue
                if x[0] == 'call':
                    for a, p in zip(x[3], x[1]['p']): tell(a, p[0])
                elif x[0] == 'new' and x[3]:
                    for a, p in zip(x[2], x[3]['p']): tell(a, p[0])
                elif x[0] == 'b' and x[1] not in ('&&', '||'):
                    if x[4] == 'float': tell(x[2], ['float', 1, 'f']); tell(x[3], ['float', 1, 'f'])
                    else:
                        for a, b in ((x[2], x[3]), (x[3], x[2])):
                            if (kind := self.type_of(strip(b))) and 'f' not in kind[2]: tell(a, kind)
        def go(nodes):
            for n in nodes:
                if isinstance(n, S):
                    if n.src is not None: see(n.src)
                    if n.dst is not None:
                        if not isinstance(n.dst, V): see(n.dst)
                        src = strip(n.src)
                        if not (isinstance(src, tuple) and src[0] == 'c'): tell(n.dst, self.type_of(src))
                        tell(n.src, self.type_of(n.dst))
                    if n.kind == 'return' and n.src is not None: tell(n.src, self.f['ret'])
                elif n[0] == 'if': see(n[1]); go(n[2]); go(n[3])
                elif n[0] == 'loop': go(n[1])
                elif n[0] == 'switch':
                    for arm in n[2]: go(arm[2])
        for _ in range(2): go(self.tree)

    @staticmethod
    def impure(e): return any(isinstance(x, tuple) and x[0] in ('call', 'new') for x in walk(e))
    @staticmethod
    def memory(e): return any(isinstance(x, tuple) and x[0] in ('g', 'm', '*', 'item') for x in walk(e))
    @staticmethod
    def plain(e): return isinstance(e, tuple) and (e[0] in ('c', 'c8', 's', 'raw') or e[0] == '&' and Function.plain_place(e[1]))
    @staticmethod
    def plain_place(e): return isinstance(e, tuple) and e[0] == 'g' or isinstance(e, V) and not e.temp

    def fold(self, nodes):
        """One pass over a list of statements; true when something changed."""
        changed = False
        for n in nodes:
            if isinstance(n, tuple):
                if n[0] == 'if': changed |= self.fold(n[2]) | self.fold(n[3])
                elif n[0] == 'loop': changed |= self.fold(n[1])
                elif n[0] == 'switch':
                    for arm in n[2]: changed |= self.fold(arm[2])
        for i, n in enumerate(nodes):  # both arms set the same temporary: && || ?:
            if isinstance(n, tuple) and n[0] == 'if':
                arms = [[s for s in arm if not (isinstance(s, tuple) and s[0] == 'label' and s[1] not in self.labels)] for arm in n[2:4]]
                if all(len(a) == 1 and isinstance(a[0], S) and a[0].kind == '=' and isinstance(a[0].dst, V) and a[0].dst.temp for a in arms) and arms[0][0].dst.web == arms[1][0].dst.web:
                    a, b, c = arms[0][0].src, arms[1][0].src, n[1]
                    zero, one = ('c', 0, 1), ('c', 1, 1)
                    if self.is_bool(a) and isinstance(b, tuple) and b[0:2] in (('c', 0), ('c', 1)): b = b[:2] + (1,)
                    if self.is_bool(b) and isinstance(a, tuple) and a[0:2] in (('c', 0), ('c', 1)): a = a[:2] + (1,)
                    if b == zero and a != one: e = ('b', '&&', c, a, 'bool')
                    elif a == one and b != zero: e = ('b', '||', c, b, 'bool')
                    elif a == zero and b != one: e = ('b', '&&', negate(c), b, 'bool')
                    elif b == one and a != zero: e = ('b', '||', negate(c), a, 'bool')
                    elif a == one and b == zero: e = truth(c)
                    elif a == zero and b == one: e = negate(c)
                    else: e = ('sel', c, a, b)
                    nodes[i] = S(arms[0][0].pos, '=', arms[0][0].dst, e, arms[0][0].maydefs + arms[1][0].maydefs); return True
        i = 0
        while i < len(nodes):
            s = nodes[i]
            if not (isinstance(s, S) and s.kind == '=' and isinstance(s.dst, V) and s.dst.temp and self.defs.get(s.dst.web) == 1): i += 1; continue
            web, uses = s.dst.web, self.uses.get(s.dst.web, 0)
            if uses == 0:
                if self.impure(s.src) and not (s.src[0] == 'new' and not any(self.impure(x) for x in s.src[2])): s.kind, s.dst = 'x', None
                else: del nodes[i]
                changed = True; continue
            if self.plain(s.src) and not self.may.get(web):
                if self.everywhere(web, s.src): del nodes[i]; changed = True; continue
            if uses == 1 or (uses == 2 and isinstance(s.src, tuple) and s.src[0] == 'call' and s.src[1]['name'] == 'opIndex' and not any(self.impure(x) for x in s.src[2] + s.src[3])):
                j = i + 1; left = uses
                reads = {v.web if v.temp else v.name for v in walk(s.src) if isinstance(v, V)}
                impure, memory = self.impure(s.src), self.memory(s.src)
                moved = False
                while j < len(nodes):
                    n = nodes[j]
                    if isinstance(n, tuple) and n[0] in ('label',) and n[1] not in self.labels: j += 1; continue
                    here = [n.src, n.dst if not isinstance(n.dst, V) else None] if isinstance(n, S) else [n[1]] if n[0] in ('if', 'switch') else []
                    found = [v for e in here if e is not None for v in walk(e) if isinstance(v, V) and v.web == web]
                    for v in found:
                        new = s.src
                        if isinstance(n, S):
                            if n.src is not None: n.src = replace(n.src, v, new)
                            if n.dst is not None and not isinstance(n.dst, V): n.dst = replace(n.dst, v, new)
                            n.maydefs = [x for x in n.maydefs if x.web != web] + s.maydefs
                        else: nodes[j] = n = (n[0], truth(replace(n[1], v, new)) if n[0] == 'if' else replace(n[1], v, new)) + n[2:]
                        left -= 1; moved = True
                    if left == 0 or not isinstance(n, S) or n.kind != '=' and n.kind != 'x': break
                    if self.impure(n.src) and (impure or memory) or (not isinstance(n.dst, V)) and (impure or memory): break
                    if isinstance(n.dst, V) and (n.dst.web if n.dst.temp else n.dst.name) in reads: break
                    if any((v.web if v.temp else v.name) in reads for v in n.maydefs): break
                    if impure and isinstance(n.dst, V) and not n.dst.temp: break
                    j += 1
                if moved and left == 0: del nodes[i]; return True
                if moved: s.src = s.src; self.uses[web] = left; return True
            i += 1
        return changed

    def everywhere(self, web, new):
        def go(nodes):
            for i, n in enumerate(nodes):
                if isinstance(n, S):
                    for part in ('src', 'dst'):
                        e = getattr(n, part)
                        if e is None or part == 'dst' and isinstance(e, V): continue
                        for v in [v for v in walk(e) if isinstance(v, V) and v.web == web]: e = replace(e, v, new)
                        setattr(n, part, e)
                elif n[0] in ('if', 'switch'):
                    e = n[1]
                    for v in [v for v in walk(e) if isinstance(v, V) and v.web == web]: e = replace(e, v, new)
                    nodes[i] = n = (n[0], e) + n[2:]
                    if n[0] == 'if': go(n[2]); go(n[3])
                    else:
                        for arm in n[2]: go(arm[2])
                elif n[0] == 'loop': go(n[1])
        go(self.tree); return True

    # ---- printing ----

    def type_of(self, e):
        if isinstance(e, V): return e.type or self.kinds.get(e.web)
        if e[0] == 'g': return e[2]
        if e[0] == 's': return ['string', 2, 'o']
        if e[0] == 'new': return [e[1], 2, 'o']
        if e[0] == 'm': return e[3]
        if e[0] == 'call': return e[1]['ret']
        if e[0] in '&*' : return self.type_of(e[1])
        if e[0] == 'b': return ['bool', 1, 'b'] if e[1] in NEGATED or e[1] in ('&&', '||') else [e[4], 1, 'f'] if e[4] == 'float' else self.type_of(e[2]) or self.type_of(e[3])
        if e[0] == 'u': return ['bool', 1, 'b'] if e[1] == '!' else self.type_of(e[2])
        if e[0] == 'cast': return [e[1], 1, 'f' if e[1] == 'float' else 'e' if e[1] in self.tables.enums else '']
        if e[0] == 'sel': return self.type_of(e[2]) or self.type_of(e[3])
        return None

    def number(self, bits, kind):
        name = bare(kind[0]) if kind else ''
        signed = bits - (1 << 32) if bits >= 1 << 31 else bits
        real = struct.unpack('<f', struct.pack('<I', bits & 0xffffffff))[0]
        if kind and ('f' in kind[2] or name in ('float', 'f32')): return '%s' % (('%.7g' % real) + ('.0' if re.fullmatch(r'-?\d+', '%.7g' % real) else ''))
        if name == 'bool' or kind and 'b' in kind[2]: return {0: 'false', 1: 'true'}.get(signed & 0xff, str(signed))
        if name in self.tables.enums:
            rows = self.tables.enums[name]; hits = [n for n, v in rows if v == signed]
            space = name.rsplit('::', 1)[0] + '::' if '::' in name else ''
            if hits: return space + hits[0]
            bitwise = [n for n, v in rows if v and v & (v - 1) == 0 and signed & v == v]
            if signed and bitwise and sum(dict((v, v) for n, v in rows if n in bitwise).values()) == signed: return ' | '.join(space + n for n in bitwise)
            return '%s(%d)' % (name, signed)
        if kind is None and (0x3a000000 < bits & 0x7fffffff < 0x4b000000): return '%d /* or %.7g */' % (signed, real)
        if name.startswith('u') and bits >= 1 << 31: return '0x%x' % (bits & 0xffffffff)
        return str(signed)

    def text(self, e, want=None, level=0):
        """level: how tightly the surroundings bind, for the brackets."""
        e = strip(e)
        if isinstance(e, V): return e.name or 'v%s' % e.slot
        k = e[0]
        if k == 'c': return self.number(e[1] & 0xffffffff, want or (['bool', 1, 'b'] if len(e) > 2 else None))
        if k == 'c8':
            real = struct.unpack('<d', struct.pack('<Q', e[1] & (1 << 64) - 1))[0]
            return '%g' % real if want and 'double' in want[0] else str(e[1])
        if k == 's': return '"' + e[1].replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\r', '\\r').replace('\t', '\\t') + '"'
        if k == 'raw': return e[1]
        if k == 'g': return e[1]
        if k == 'item': return '%s[+%d]' % (self.text(e[1]), e[2])
        if k == 'm': return e[2] if isinstance(strip(e[1]), V) and strip(e[1]).name == 'this' else self.text(e[1], None, 20) + '.' + e[2]
        if k == 'any': return self.text(e[1])
        if k == 'new':
            kind = self.type_of(strip(e[2][0])) if len(e[2]) == 1 else None
            if kind and bare(kind[0]) == bare(e[1]): return self.text(e[2][0], None, level)  # a copy
            return '%s(%s)' % (bare(e[1]) or '?', ', '.join(self.text(a, p[0]) for a, p in zip(e[2], e[3]['p'])) if e[3] else '')
        if k == 'cast':
            inner = strip(e[2]) if not isinstance(e[2], V) else e[2]
            if isinstance(inner, tuple) and inner[0] == 'c': return self.number(inner[1] & 0xffffffff, ['int', 1, ''])
            return '%s(%s)' % (e[1], self.text(e[2]))
        if k == 'sel': return '(%s ? %s : %s)' % (self.text(e[1]), self.text(e[2], want), self.text(e[3], want))
        if k == 'cmp': return 'compare(%s, %s)' % (self.text(e[1]), self.text(e[2]))
        if k == 'u' and e[1] == '!':
            inner = strip(e[2])
            if isinstance(inner, tuple) and inner[0] == 'u' and inner[1] == '!': return self.text(inner[2], ['bool', 1, 'b'], level)
            if isinstance(inner, tuple) and inner[0] == 'b' and (inner[1] in NEGATED or inner[1] in ('&&', '||')): return self.text(negate(inner), want, level)
            if isinstance(inner, tuple) and inner[0] == 'c': return 'false' if inner[1] else 'true'
        if k == 'u': return e[1] + self.text(e[2], [e[3], 1, 'f'] if len(e) > 3 and e[3] == 'float' else want, 15)
        if k == 'b':
            op, a, b, kind = e[1:5]
            own = {'||': 1, '&&': 2, '|': 3, '^': 4, '&': 5, '==': 6, '!=': 6, '<': 7, '>': 7, '<=': 7, '>=': 7, '<<': 8, '>>': 8, '>>>': 8, '+': 9, '-': 9, '*': 10, '/': 10, '%': 10, '**': 11}[op]
            sub = ['float', 1, 'f'] if kind == 'float' else ['bool', 1, 'b'] if kind == 'bool' else None
            if sub is None: sub = self.type_of(a) or self.type_of(b) or (want if op not in NEGATED else None) or ['int', 1, '']
            if kind == 'int' and 'f' in sub[2]: sub = ['int', 1, '']
            one = strip(b)
            called = strip(a)
            if op in NEGATED and isinstance(called, tuple) and called[0] == 'call' and called[1]['name'] == 'opCmp' and one == ('c', 0):
                return self.bracket('%s %s %s' % (self.text(called[2][0], None, own), op, self.text(called[3][0], None, own)), own, level)
            return self.bracket('%s %s %s' % (self.text(a, sub, own), op, self.text(b, sub, own + 1)), own, level)
        if k == 'call':
            f, this, args = e[1:4]
            given = [self.text(a, p[0]) for a, p in zip(args, f['p'])]
            name = f['name']
            while name == 'print' and given and given[-1] == '"0"': given.pop()  # (the arguments that were left out)
            if this and name in OPERATORS and len(args) == 1:
                own = 0 if OPERATORS[name].endswith('=') and name != 'opEquals' else 6 if name == 'opEquals' else 9 if name in ('opAdd', 'opSub') else 10
                return self.bracket('%s %s %s' % (self.text(this[0], None, own), OPERATORS[name], self.text(args[0], f['p'][0][0], own + 1)), own, level)
            if this and name in REVERSED and len(args) == 1: return self.bracket('%s %s %s' % (given[0], REVERSED[name], self.text(this[0], None, 11)), 9, level)
            if this and name == 'opIndex': return '%s[%s]' % (self.text(this[0], None, 20), ', '.join(given))
            if this and name in ('opImplConv', 'opConv', 'opImplCast', 'opCast'): return '%s(%s)' % (bare(f['ret'][0]), self.text(this[0]))
            if re.match(r'\$(beh[34]|fact|list)', name): return '%s(%s)' % (bare(f['ret'][0]), ', '.join(given))
            if this:
                me = strip(this[0])
                return ('' if isinstance(me, V) and me.name == 'this' else self.text(me, None, 20) + '.') + '%s(%s)' % (name, ', '.join(given))
            return '%s(%s)' % (name, ', '.join(given))
        return str(e)

    @staticmethod
    def bracket(text, own, level): return '(%s)' % text if own < level else text

    def lines_of(self, nodes, depth, out):
        pad = '    ' * depth
        nodes = [n for n in nodes if not (isinstance(n, tuple) and n[0] == 'label' and n[1] not in self.labels)]
        for n in nodes:
            if isinstance(n, S):
                if n.kind == 'return':
                    if n.src is None: out.append(pad + 'return;')
                    else: out.append(pad + 'return %s;' % self.text(n.src, self.f['ret']))
                elif n.kind == 'asm': out.append(pad + 'asm(%s);' % self.text(n.src))
                elif n.kind == 'x': out.append(pad + self.text(n.src) + ';')
                else:
                    kind = self.type_of(n.dst); src = n.src
                    prefix = ''
                    if isinstance(n.dst, V) and not n.dst.temp and n.dst.web and n.dst.web not in self.declared:
                        self.declared.add(n.dst.web); prefix = n.dst.type[0] + ' '
                    dst = 'return_value' if isinstance(strip(n.dst), V) and strip(n.dst).name == '$return' else self.text(n.dst)
                    if isinstance(src, tuple) and src[0] == 'b' and not prefix and src[1] not in NEGATED and src[1] not in ('&&', '||', '**') and self.text(src[2]) == dst:
                        out.append(pad + '%s %s= %s;' % (dst, src[1], self.text(src[3], ['float', 1, 'f'] if src[4] == 'float' else kind)))
                    else: out.append(pad + '%s%s = %s;' % (prefix, dst, self.text(src, kind)))
            elif n[0] == 'label': out.append('L%d:' % self.blocks[n[1]].start)
            elif n[0] == 'goto': out.append(pad + 'goto L%d;' % self.blocks[n[1]].start)
            elif n[0] in ('break', 'continue'): out.append(pad + n[0] + ';')
            elif n[0] == 'raw': out.append(pad + n[1] + ';')
            elif n[0] == 'loop':
                body = [x for x in n[1] if not (isinstance(x, tuple) and x[0] == 'label' and x[1] not in self.labels)]
                step = ''
                if ('step',) in body and body.index(('step',)) == len(body) - 2:
                    lines = []; self.lines_of(body[-1:], 0, lines); step = lines[0].rstrip(';'); body = body[:-2]
                body = [x for x in body if x != ('step',) and not (isinstance(x, tuple) and x[0] == 'if' and isinstance(x[1], tuple) and x[1][0] == 'u' and x[1][1] == '!' and isinstance(strip(x[1][2]), tuple) and strip(x[1][2])[0:2] == ('c', 1) and x[2] == [('break',)])]
                if body and isinstance(body[-1], tuple) and body[-1] == ('continue',): body = body[:-1]
                if body and isinstance(body[0], tuple) and body[0][0] == 'if' and body[0][2] == [('break',)] and not body[0][3] and (step or body[-1][2:4] != ([('continue',)], []) if isinstance(body[-1], tuple) else True):
                    test = self.text(negate(body[0][1])); body = body[1:]
                    out.append(pad + ('for (; %s; %s) {' % (test, step) if step else 'while (%s) {' % test))
                elif body and isinstance(body[-1], tuple) and body[-1][0] == 'if' and body[-1][2] == [('continue',)] and not body[-1][3]:
                    out.append(pad + 'do {'); self.lines_of(body[:-1], depth + 1, out); out.append(pad + '} while (%s);' % self.text(body[-1][1])); continue
                else: out.append(pad + ('for (;; %s) {' % step if step else 'while (true) {'))
                self.lines_of(body, depth + 1, out); out.append(pad + '}')
            elif n[0] == 'switch':
                out.append(pad + 'switch (%s) {' % self.text(n[1])); kind = self.type_of(n[1])
                for names, default, body in n[2]:
                    for v in names: out.append(pad + 'case %s:' % self.number(v & 0xffffffff, kind or ['int', 1, '']))
                    if default: out.append(pad + 'default:')
                    self.lines_of(body, depth + 1, out)
                out.append(pad + '}')
            elif n[0] == 'if':
                condition, body, other = n[1:4]
                shown = lambda a: [x for x in a if not (isinstance(x, tuple) and x[0] == 'label' and x[1] not in self.labels)]
                if not shown(body) and shown(other): condition, body, other = negate(condition), other, []
                out.append(pad + 'if (%s) {' % self.text(condition))
                self.lines_of(body, depth + 1, out)
                rest = shown(other); last = shown(body)[-1:]
                if rest and last and (isinstance(last[0], S) and last[0].kind == 'return' or last[0] in [('break',), ('continue',)]):
                    out.append(pad + '}'); self.lines_of(rest, depth, out); continue  # nothing goes on behind it: no else is needed
                while len(rest) == 1 and isinstance(rest[0], tuple) and rest[0][0] == 'if' and shown(rest[0][2]):
                    out.append(pad + '} else if (%s) {' % self.text(rest[0][1])); self.lines_of(rest[0][2], depth + 1, out); rest = shown(rest[0][3])
                if rest: out.append(pad + '} else {'); self.lines_of(rest, depth + 1, out)
                out.append(pad + '}')

    def heading(self):
        f = self.f
        args = ', '.join(('%s %s' % (p[0][0], p[1] or 'arg%d' % i)).strip() + (' = ' + p[2] if p[2] else '') for i, p in enumerate(f['p']))
        return '%s %s%s(%s)%s' % (f['ret'][0], f['obj'] + '::' if f['obj'] else '', f['name'], args, ' const' if f['const'] else '')

    def pseudo(self):
        self.run(); self.webs()
        self.tree = self.structure()
        for _ in range(3000):
            self.count(self.tree)
            if not self.fold(self.tree): break
        self.infer(); self.declared = set(); out = []
        self.lines_of(self.tree, 1, out)
        if out and out[-1] == '    return;': out.pop()
        return out

    def listing(self):
        """The instructions one by one, with the names of what they use."""
        self.layout(); out = []
        goals = {row[0] + 2 + row[3][0] for row in self.code if row[1] == 'JMP' or row[1] in JUMPS}
        for pos, op, w, d, *m in self.code:
            if pos in goals: out.append('L%d:' % pos)
            if op in ('SUSPEND', 'JitEntry'): continue
            m = m[0] if m else None; words = []
            for x in w if op not in ('ADDSi', 'GETREF', 'GETOBJ', 'GETOBJREF', 'RET', 'COPY') else []:
                v = V(x, pos); self.name(v); words.append(v.name if v.name else 'v%d' % x)
            if op in ('ADDSi', 'LoadThisR', 'LoadRObjR', 'LoadVObjR'):
                e = self.member(V(0, -5), m, w[-1]); words = words[:1] if op.endswith('ObjR') else []
                words.append('%s.%s' % (m, e[1][2] if isinstance(e, tuple) and e[1].__class__ is tuple else '+0'))
            elif op == 'JMP' or op in JUMPS: words.append('L%d' % (pos + 2 + d[0]))
            elif op in ('CALL', 'CALLSYS', 'CALLBND', 'CALLINTF', 'Thiscall1', 'FuncPtr') or op == 'ALLOC':
                f = self.tables.calls.get(m if op == 'FuncPtr' else d[-1] if op == 'ALLOC' else d[0])
                words.append(declaration(f) if f else str(m or d)); source = self.tables.source.get(f['id']) if f else None
                if source: words.append(' // in ' + source)
            elif isinstance(m, dict): words.append('"%s"' % m['s'].replace('\n', '\\n') if 's' in m else m.get('g') or str(m)); words += [str(d[2])] if op == 'SetG4' else []
            elif m is not None: words.append(str(m))
            elif d:
                real = struct.unpack('<f', struct.pack('<I', d[-1] & 0xffffffff))[0]
                words += [str(x) for x in d]
                if 1e-4 < abs(real) < 1e7: words.append('(%.7gf)' % real)
            out.append('%6d  %-12s %s' % (pos, op, ' '.join(words)))
        return out


def declaration(f):
    return '%s %s%s(%s)%s' % (f['ret'][0], f['obj'] + '::' if f['obj'] else '', f['name'], ', '.join(('%s %s' % (p[0][0], p[1])).strip() for p in f['p']), ' const' if f['const'] else '')


def convert(path, base, target):
    rows = list(read(path)); tables = Tables(base)
    for row in rows:
        if row[0] in ('enum', 'type', 'called'): tables.add(row)
    functions, globals_, imports, own = [], [], [], []
    for row in rows:
        if row[0] == 'file': imports = row[2]
        elif row[0] in ('function', 'init'): 
            functions.append(Function(row, tables)); functions[-1].variable = globals_[-1][1] if row[0] == 'init' else None
        elif row[0] == 'global': globals_.append(row)
        elif row[0] == 'enum': own.append(row)
        elif isinstance(row[0], int): functions[-1].code.append(row)
    text = ['// %s' % rows[0][1]] + ['#include "%s"' % i for i in imports] + ['']
    plain = list(text); failed = 0
    for row in own: text += ['enum %s { %s };' % (row[1], ', '.join('%s = %d' % (n, v) for n, v in row[2]))]
    texts = []
    for source in sorted({r[2] for r in rows if r[0] == 'called' and r[2] and r[2] != os.path.basename(rows[0][1])}):
        text += ['// from %s: %s' % (source, ', '.join(sorted({r[1]['name'] for r in rows if r[0] == 'called' and r[2] == source})))]
    values, order = {}, []
    for f in functions:
        head = f.heading() if f.word == 'function' else '// first value\n' + f.heading()
        plain += [head, '{'] + f.listing() + ['}', '']
        try: body = f.pseudo()
        except Exception as error:
            if os.environ.get('TRACE'): raise
            failed += 1; body = ['    // could not be folded (%s: %s); the plain instructions:' % (type(error).__name__, error)] + ['    ' + l for l in f.listing()]
        if f.word == 'init': values[f.variable] = body
        elif not (f.f['obj'] or f.f['name']).startswith('__arg_class'): texts += [head + ' {'] + body + ['}', '']
    used = set(re.findall(r'[\w:]+', '\n'.join(texts)))
    listed = [row for row in globals_ if row[1] in used]
    for row in listed:
        body = values.get(row[1], []); start = '    %s = ' % row[1]
        text += ['%s %s = %s' % (row[2][0], row[1], body[0][len(start):])] if len(body) == 1 and body[0].startswith(start) else ['%s %s;' % (row[2][0], row[1])] + ['  //' + l for l in body]
    if len(listed) < len(globals_): text.append('// %d more variables that no function here uses' % (len(globals_) - len(listed)))
    text += [''] + texts
    os.makedirs(os.path.dirname(target), exist_ok=True)
    open(target + '.as', 'w', encoding='utf8', newline='\n').write('\n'.join(text))
    open(target + '.lst', 'w', encoding='utf8', newline='\n').write('\n'.join(plain))
    return len(functions), failed, sum(f.flat for f in functions)


def start(dump):
    global BASE
    BASE = Tables()
    for row in read(dump + '/engine.jsonl'): BASE.add(row)


def work(job): return convert(job[0], BASE, job[1])


def main():
    dump, out, parts = sys.argv[1], sys.argv[2], sys.argv[3:]
    start(dump); base = BASE
    done = bad = files = 0; jobs = []
    for folder, _, names in sorted(os.walk(dump)):
        for name in sorted(names):
            path = os.path.join(folder, name).replace('\\', '/')
            if name == 'engine.jsonl' or parts and not any(p in path for p in parts): continue
            target = out + '/' + os.path.relpath(path, dump).replace('\\', '/')[:-6]
            jobs.append((path, target))
    if len(jobs) < 8 or os.environ.get('JOBS') == '1': results = [convert(p, base, t) for p, t in jobs]
    else:
        import multiprocessing
        with multiprocessing.Pool(int(os.environ.get('JOBS', 4)), start, (dump,)) as pool: results = pool.map(work, jobs, 4)
    flat = 0
    for a, b, c in results: files += 1; done += a; bad += b; flat += c
    print('%d files, %d functions, %d of them with plain jumps, %d only as instructions' % (files, done, flat, bad))


if __name__ == '__main__': main()

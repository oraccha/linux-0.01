#!/usr/bin/env python3
"""
fixasm.py - mechanically port Linux 0.01 inline asm to modern gcc.

gcc 1.x accepted an input operand bound to a register that is also listed
as clobbered ( ::"S"(src) : "si" ).  Modern gcc rejects this ("impossible
constraints" / "can't find a register").  The faithful translation is:

    input "S"(src) + clobber "si"
      ->  dummy output "=S"(__fa0)  +  input "N"((long)(src))   (N = its index)

Because new outputs are appended after the existing ones, every %N in the
template that referred to an input is shifted by the number of new outputs.
Clobbers that merely duplicate an output register are dropped.  Converted
statements become __volatile__ (they now have outputs that nobody reads)
and get a "memory" clobber, since these string/segment helpers touch memory
gcc can't see.  The statement is wrapped in a GNU statement-expression so
the dummies can be declared anywhere an asm statement could appear
(including inside macros).

Usage: fixasm.py FILE...            (rewrites in place, prints what it changed)
       fixasm.py --barrier FILE...  (make every asm volatile + "memory")
"""
import re
import sys

REG = {'a': 'ax', 'b': 'bx', 'c': 'cx', 'd': 'dx', 'S': 'si', 'D': 'di'}


def norm_reg(name):
    n = name.strip().strip('%').lower()
    if len(n) == 3 and n[0] == 'e':
        n = n[1:]
    return n


def skip_string(s, i):
    q = s[i]
    i += 1
    while s[i] != q:
        i += 2 if s[i] == '\\' else 1
    return i + 1


def match_paren(s, i):
    """s[i] == '('; return index just past the matching ')'."""
    depth = 0
    while True:
        c = s[i]
        if c in '"\'':
            i = skip_string(s, i)
            continue
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1


def split_top(s, sep):
    """Split on sep at paren depth 0, outside strings."""
    parts, depth, i, start = [], 0, 0, 0
    while i < len(s):
        c = s[i]
        if c in '"\'':
            i = skip_string(s, i)
            continue
        if c in '([':
            depth += 1
        elif c in ')]':
            depth -= 1
        elif c == sep and depth == 0:
            parts.append(s[start:i])
            start = i + 1
        i += 1
    parts.append(s[start:])
    return parts


OPERAND = re.compile(r'^(\s*(?:\\\n\s*)*)"([^"]*)"(\s*)\((.*)\)(\s*(?:\\\n\s*)*)$', re.S)


def parse_operands(text):
    if not text.strip(' \t\n\\'):
        return []
    ops = []
    for p in split_top(text, ','):
        m = OPERAND.match(p)
        if not m:
            raise ValueError('cannot parse operand: %r' % p)
        ops.append(dict(lead=m.group(1), con=m.group(2), sp=m.group(3),
                        expr=m.group(4), trail=m.group(5)))
    return ops


def fmt_operands(ops):
    return ','.join('%s"%s"%s(%s)%s' % (o['lead'], o['con'], o['sp'], o['expr'], o['trail'])
                    for o in ops)


def renumber(template, nout_old, shift):
    def sub(m):
        if m.group(1) == '%%':
            return m.group(0)
        n = int(m.group(3))
        if n >= nout_old:
            n += shift
        return '%' + m.group(2) + str(n)
    return re.sub(r'(%%)|%([a-zA-Z]?)(\d+)', lambda m: m.group(0) if m.group(1) else sub(m), template)


def fix_asm(stmt):
    """stmt is the full text from '__asm__' through the closing ')'.
    Returns new text or None if nothing to do."""
    m = re.match(r'(__asm__|asm)(\s*(?:__volatile__|__volatile|volatile)?)\s*\(', stmt)
    body = stmt[m.end():-1]
    secs = split_top(body, ':')
    # gcc allows '::' which split_top yields as an empty section; fine.
    if len(secs) < 4:
        return None
    tmpl, outs, ins, clob = secs[0], parse_operands(secs[1]), parse_operands(secs[2]), secs[3]
    clobbers = [c.strip(' \t\n\\') for c in split_top(clob, ',') if c.strip(' \t\n\\')]
    clob_regs = {norm_reg(c.strip('"')): c for c in clobbers if c.strip('"') not in ('memory', 'cc')}

    out_regs = set()
    for o in outs:
        for ch in o['con'].lstrip('=+&'):
            if ch in REG:
                out_regs.add(REG[ch])
    in_conflict = []
    for idx, o in enumerate(ins):
        con = o['con']
        if len(con) == 1 and con in REG and REG[con] in clob_regs:
            in_conflict.append(idx)
    drop = {r for r in clob_regs if r in out_regs}
    drop |= {REG[ins[i]['con']] for i in in_conflict}
    if not drop:
        return None

    nout_old = len(outs)
    shift = len(in_conflict)
    new_outs = list(outs)
    dummies = []
    for k, idx in enumerate(in_conflict):
        d = '__fa%d' % k
        dummies.append(d)
        new_outs.append(dict(lead='', con='=' + ins[idx]['con'], sp=' ', expr=d, trail=''))
    new_ins = []
    for idx, o in enumerate(ins):
        o = dict(o)
        if idx in in_conflict:
            pos = nout_old + in_conflict.index(idx)
            o['con'] = str(pos)
            o['expr'] = '(long)(%s)' % o['expr']
        new_ins.append(o)
    keep = [c for c in clobbers if c.strip('"') in ('memory', 'cc') or norm_reg(c.strip('"')) not in drop]
    if '"memory"' not in keep:
        keep.append('"memory"')

    new_tmpl = renumber(tmpl, nout_old, shift)
    asm = '__asm__ __volatile__(%s:%s:%s:%s)' % (
        new_tmpl, fmt_operands(new_outs), fmt_operands(new_ins), ','.join(keep))
    if dummies:
        asm = '({ long %s; %s; })' % (','.join(dummies), asm)
    return asm, sorted(drop)


def add_barrier(stmt):
    """--barrier mode: make the asm a compiler barrier (volatile + "memory").
    gcc 1.x never moved memory accesses across an asm; port I/O, cli/sti and
    descriptor-writing helpers in 0.01 silently rely on that."""
    m = re.match(r'(__asm__|asm)(\s*(?:__volatile__|__volatile|volatile)?)\s*\(', stmt)
    body = stmt[m.end():-1]
    secs = split_top(body, ':')
    if len(secs) < 2:           # register variable declaration, not a statement
        return None
    if len(secs) == 4 and '"memory"' in secs[3]:
        return None
    while len(secs) < 3:
        secs.append('')
    if len(secs) == 3:
        secs.append('"memory"')
    else:
        secs[3] = secs[3].rstrip() + ',"memory"' if secs[3].strip(' \t\n\\') else '"memory"'
    return '__asm__ __volatile__(' + ':'.join(secs) + ')', ['memory']


def process(path, fixer=None):
    fixer = fixer or fix_asm
    src = open(path).read()
    out, i, changes = [], 0, 0
    pat = re.compile(r'\b(__asm__|asm)\s*(?:__volatile__|__volatile|volatile)?\s*\(')
    while True:
        m = pat.search(src, i)
        if not m:
            break
        end = match_paren(src, m.end() - 1)
        stmt = src[m.start():end]
        res = fixer(stmt)
        out.append(src[i:m.start()])
        if res:
            out.append(res[0])
            changes += 1
            line = src.count('\n', 0, m.start()) + 1
            print('%s:%d: fixed (regs %s)' % (path, line, ','.join(res[1])))
        else:
            out.append(stmt)
        i = end
    out.append(src[i:])
    if changes:
        open(path, 'w').write(''.join(out))


if __name__ == '__main__':
    args = sys.argv[1:]
    fixer = None
    if args and args[0] == '--barrier':
        fixer, args = add_barrier, args[1:]
    for p in args:
        process(p, fixer)

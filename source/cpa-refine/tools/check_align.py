#!/usr/bin/env python3
"""8-byte alignment check (the info15 / info16 lesson: spawn() read its inheritance struct from an odd address -> SIGBUS, the head
unit restarted). Run after ./build.sh; exits 1 on any problem. Used by .github/workflows/check.yml on every push and pull request.

1. Source: every buffer handed to spawn() and its kin (spawn, spawnl, spawnle, ..., the dlsym'd g_spawn, probe's statvfs s64 / s32) is
   declared alignas(8) / __attribute__((aligned(8))) or as an unsigned long long array (8-aligned by the ABI). The declaration is
   looked up in the calling function first, then at file level, then in the other files. A function parameter is followed to every
   call of that function (one level).
2. Binary: in every plugin/*.so, each data symbol (d D b B r R) that src/ declares 8-aligned sits at an address that is a multiple of
   8. A function's static is matched by function and name, a file-level one by name.
"""
import os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'src')
PLUGIN = os.path.join(ROOT, 'plugin')
CALLS = re.compile(r'\b(spawn|spawnl|spawnle|spawnlp|spawnlpe|spawnv|spawnve|spawnvp|spawnvpe|g_spawn|s64|s32)\s*\(')
ALIGNED = re.compile(r'alignas\s*\(\s*8\s*\)|aligned\s*\(\s*8\s*\)|unsigned\s+long\s+long\b')
DECL_START = re.compile(r'^\s*(?:(?:alignas\s*\(\s*\d+\s*\)|static|const|volatile|extern|constexpr|inline)\s+)*'
                        r'(?:unsigned\s+long\s+long|unsigned\s+\w+|signed\s+\w+|struct\s+\w+|[A-Za-z_][\w:]*)'
                        r'(?:\s*<[^>]*>)?[\s\*&]+(?:const\s+)?')
FUNC_DEF = re.compile(r'^(?:[\w:\*&<>,]+\s+)*[\*&]?\s*([A-Za-z_][\w:]*)\s*\(([^;{}]*)\)\s*(?:const\s*)?\{')
KEYWORDS = {'if', 'while', 'for', 'switch', 'return', 'sizeof', 'else', 'do', 'case'}


def strip_comments(text):
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)
    text = re.sub(r'"(?:\\.|[^"\\])*"', lambda m: '"' + 'x' * (len(m.group(0)) - 2) + '"', text)  # strings can't fool the parse
    return re.sub(r'//[^\n]*', '', text)


class Src:
    def __init__(self, name, text):
        self.name = name
        self.lines = strip_comments(text).split('\n')
        self.func = [None] * len(self.lines)   # enclosing function name per line
        self.params = [()] * len(self.lines)   # its parameter names
        depth, cur, curp = 0, None, ()
        for i, line in enumerate(self.lines):
            if depth == 0 or (depth == 1 and cur is None and line.startswith(('namespace', '}'))):
                pass
            m = FUNC_DEF.match(line)
            if m and m.group(1).split('::')[-1] not in KEYWORDS and (depth == 0 or cur is None):
                cur = m.group(1).split('::')[-1]
                curp = tuple(re.findall(r'([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*(?:,|$)', m.group(2)))
                fdepth = depth
            self.func[i], self.params[i] = cur, curp
            depth += line.count('{') - line.count('}')
            if cur is not None and depth <= fdepth:
                cur, curp = None, ()


def load():
    out = []
    for f in sorted(os.listdir(SRC)):
        if f.endswith(('.c', '.cpp', '.h')):
            out.append(Src(f, open(os.path.join(SRC, f), encoding='utf-8', errors='replace').read()))
    return out


def declarators_only(line):
    """The line with initializers taken out (= { ... }, = value, = call(a, b)), so only the declared names are left."""
    out, i, n = '', 0, len(line)
    while i < n:
        ch = line[i]
        if ch == '=' and (i + 1 >= n or line[i + 1] != '=') and (i == 0 or line[i - 1] not in '=!<>'):
            depth, i = 0, i + 1
            while i < n:
                c = line[i]
                if c in '([{':
                    depth += 1
                elif c in ')]}':
                    if depth == 0:
                        break
                    depth -= 1
                elif c in ',;' and depth == 0:
                    break
                i += 1
            continue
        out += ch
        i += 1
    return out


def declares(line, name):
    """True when the line is a declaration that declares `name`."""
    if not DECL_START.match(line):
        return False
    line = declarators_only(line)
    head = line.split('=')[0] if '=' in line else line
    if re.match(r'^\s*(return|if|while|for|else|case)\b', line):
        return False
    # every declarator of the line: name[...] = ..., name2 = ...
    for m in re.finditer(r'(?:^|,|\*|\s)\s*\**\s*([A-Za-z_]\w*)\s*(\[[^\]]*\])?\s*(?:__attribute__\s*\(\((?:[^()]|\([^()]*\))*\)\)\s*)?(=|;|,|$)', line):
        if m.group(1) == name:
            before = line[:m.start(1)]
            if before.count('(') - before.count(')') - len(re.findall(r'alignas\s*\(|aligned\s*\(|__attribute__\s*\(\(', before)) * 1 > 0:
                continue  # inside a call's parentheses
            return True
    return False


def find_decl(srcs, s, i, name):
    fn = s.func[i]
    for j in range(i, -1, -1):  # the calling function, then the file above
        if fn is not None and s.func[j] == fn or s.func[j] is None:
            if declares(s.lines[j], name):
                return s, j
    for t in srcs:  # file level anywhere
        for j, line in enumerate(t.lines):
            if t.func[j] is None and declares(line, name):
                return t, j
    return None, None


def call_args(lines, i, open_pos):
    text, depth = '', 0
    for j in range(i, min(len(lines), i + 12)):
        s = lines[j][open_pos:] if j == i else lines[j]
        for ch in s:
            if ch == '(':
                depth += 1
                if depth == 1:
                    continue
            elif ch == ')':
                depth -= 1
                if depth == 0:
                    return split_args(text)
            if depth >= 1:
                text += ch
        text += ' '
    return None


def split_args(text):
    args, depth, cur = [], 0, ''
    for ch in text:
        if ch in '([{':
            depth += 1
        elif ch in ')]}':
            depth -= 1
        if ch == ',' and depth == 0:
            args.append(cur.strip())
            cur = ''
        else:
            cur += ch
    if cur.strip():
        args.append(cur.strip())
    return args


def arg_name(a):
    a = re.sub(r'^\(\s*[\w\s\*]+\)\s*', '', a)  # a cast
    if not a or re.fullmatch(r'-?\d+[uUlL]*|0x[0-9a-fA-F]+|nullptr|NULL', a):
        return None
    m = re.match(r'&?\s*([A-Za-z_]\w*)', a)
    return m.group(1) if m and m.group(1) not in KEYWORDS else None


def check_name(srcs, s, i, name, who, problems, seen, depth=0):
    key = (s.name, i, name)
    if key in seen:
        return
    seen.add(key)
    if name in s.params[i] and s.func[i]:
        fn = s.func[i]
        idx = s.params[i].index(name)
        callers = 0
        for t in srcs:
            for j, line in enumerate(t.lines):
                for m in re.finditer(r'\b' + re.escape(fn) + r'\s*\(', line):
                    if t.func[j] == fn and FUNC_DEF.match(line):
                        continue
                    if FUNC_DEF.match(line) and t.func[j] is not None and line.lstrip() == line:
                        continue
                    args = call_args(t.lines, j, m.end() - 1)
                    if args is None or idx >= len(args):
                        continue
                    n = arg_name(args[idx])
                    callers += 1
                    if n and depth < 2:
                        check_name(srcs, t, j, n, '%s -> %s()' % (who, fn), problems, seen, depth + 1)
        if not callers:
            problems.append('%s:%d: %s gets parameter "%s" of %s(), and no call of %s() was found' % (s.name, i + 1, who, name, fn, fn))
        return
    d, j = find_decl(srcs, s, i, name)
    if d is None:
        problems.append('%s:%d: %s gets "%s": its declaration was not found' % (s.name, i + 1, who, name))
    elif not ALIGNED.search(d.lines[j]):
        problems.append('%s:%d: %s gets "%s", declared at %s:%d without alignas(8): %s'
                        % (s.name, i + 1, who, name, d.name, j + 1, d.lines[j].strip()[:110]))
    else:
        # an array of pointers (argv, envp, a path list): the strings it points to are handed over too
        m = re.search(r'\b' + re.escape(name) + r'\s*\[[^\]]*\][^=;]*=\s*\{([^}]*)\}', d.lines[j])
        if m and depth < 3 and re.search(r'\*\s*(?:const\s+)?' + re.escape(name) + r'\s*\[', d.lines[j]):
            for el in split_args(m.group(1)):
                n = arg_name(el)
                if n:
                    check_name(srcs, d, j, n, '%s (in %s)' % (who, name), problems, seen, depth + 1)


def source_check(srcs):
    problems, seen, ncalls = [], set(), 0
    for s in srcs:
        for i, line in enumerate(s.lines):
            for m in CALLS.finditer(line):
                before = line[:m.start()]
                if re.search(r'\b(typedef|extern)\b', before) or (re.search(r'\bint\s*\**\s*$', before) and '=' not in before):
                    continue  # a prototype
                args = call_args(s.lines, i, m.end() - 1)
                if not args:
                    continue
                ncalls += 1
                for a in args:
                    n = arg_name(a)
                    if n:
                        check_name(srcs, s, i, n, m.group(1) + '()', problems, seen)
    return problems, ncalls


def aligned_symbols(srcs):
    """(function or None, name) of every 8-aligned declaration."""
    keys = set()
    for s in srcs:
        for i, line in enumerate(s.lines):
            if not ALIGNED.search(line) or not DECL_START.match(line):
                continue
            line = declarators_only(line)
            for m in re.finditer(r'(?:^|,|\*|\s)\s*\**\s*([A-Za-z_]\w*)\s*(\[[^\]]*\])?\s*(?:__attribute__\s*\(\((?:[^()]|\([^()]*\))*\)\)\s*)?(=|;|,|$)', line):
                n = m.group(1)
                before = line[:m.start(1)]
                if n in KEYWORDS or re.search(r'\b(alignas|aligned|static|const|char|int|unsigned|long|bool|void|volatile)\s*$', n):
                    continue
                if before.count('(') > len(re.findall(r'alignas\s*\(|aligned\s*\(|__attribute__\s*\(\(', before)) * 1 + before.count(')'):
                    continue
                keys.add((s.func[i], n))
    return keys


def nm_tool():
    for t in ('llvm-nm', 'llvm-nm-19', 'llvm-nm-18', 'llvm-nm-17', 'llvm-nm-16', 'llvm-nm-15', 'llvm-nm-14'):
        try:
            subprocess.run([t, '--version'], capture_output=True, check=True)
            return t
        except (OSError, subprocess.CalledProcessError):
            pass
    sys.exit('check_align: llvm-nm not found')


def binary_check(keys):
    nm = nm_tool()
    globals_ = {n for f, n in keys if f is None}
    locals_ = {(f, n) for f, n in keys if f is not None}
    problems, checked = [], 0
    libs = sorted(f for f in os.listdir(PLUGIN) if f.endswith('.so'))
    for lib in libs:
        out = subprocess.run([nm, '-C', '--defined-only', os.path.join(PLUGIN, lib)], capture_output=True, text=True).stdout
        for line in out.splitlines():
            parts = line.split(None, 2)
            if len(parts) < 3 or parts[1] not in 'dDbBrR':
                continue
            sym = re.sub(r'\.\d+$', '', parts[2].strip())
            m = re.match(r'^(.*?)([A-Za-z_]\w*)\((.*)\)(?:\s*const)?::([A-Za-z_]\w*)$', sym)
            if m:
                hit = (m.group(2), m.group(4)) in locals_
            else:
                hit = '(' not in sym and sym.split('::')[-1] in globals_
            if not hit:
                continue
            checked += 1
            addr = int(parts[0], 16)
            if addr % 8:
                problems.append('%s: %s at 0x%08x is not 8-byte aligned' % (lib, sym, addr))
    return problems, checked, len(libs)


def main():
    srcs = load()
    sp, ncalls = source_check(srcs)
    bp, checked, nlibs = binary_check(aligned_symbols(srcs))
    print('source: %d spawn / statvfs calls checked' % ncalls)
    print('binary: %d 8-aligned symbols checked in %d libraries' % (checked, nlibs))
    for p in sp + bp:
        print('FAIL ' + p)
    if sp or bp:
        sys.exit(1)
    if ncalls == 0 or checked == 0:
        sys.exit('FAIL: nothing was checked (the check itself is broken)')
    print('OK: every checked buffer is 8-byte aligned')


if __name__ == '__main__':
    main()

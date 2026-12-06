#!/usr/bin/env python3
"""
patchkit - applies the Impact/MRAC ntoskrnl series to an arbitrary Wine source tree
(upstream Wine, Wine-LG, Proton / Proton-GE wine, ...).

Why not one big `patch -p1`?  Context diffs break as soon as the base Wine moves.  Here
  * invasive in-place edits are small, separate patches (`patch` directive),
  * all *new code* is an "overlay": C snippets that are inserted by NAME.  A function that
    the base already implements is skipped, a stub is replaced, `@force` always replaces,
  * spec entries / struct members are edited structurally (`overlay @spec`, `member`),
  * every step prints what it did, and the whole run fails loudly (no `|| true`).

Series file directives (one per line, '#' comments):
  patch   <patch> [required|optional] [fuzz=N]     (strict by default: no fuzz)
  overlay <file-in-tree> <snippet.c> [spec=<spec-in-tree>] [required|optional]
  member  <file-in-tree> <struct tag> <declaration>
  expect  <file-in-tree> <regex> <message>          (fail early with a readable message)

Usage:  patchkit.py apply --tree WINE_DIR [--series patches/adaptive/series] [--report FILE]
        patchkit.py selftest
"""
import argparse, difflib, os, re, shlex, shutil, subprocess, sys, tempfile

# --------------------------------------------------------------------------- C chunker
def strip_code(text):
    """Blank out comments, string and char literals (keeps length and newlines)."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith('/*', i):
            j = text.find('*/', i + 2); j = n if j < 0 else j + 2
            out.append(''.join(ch if ch == '\n' else ' ' for ch in text[i:j])); i = j
        elif text.startswith('//', i):
            j = text.find('\n', i); j = n if j < 0 else j
            out.append(' ' * (j - i)); i = j
        elif c in '"\'':
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            j = min(j + 1, n)
            out.append(c + ' ' * (j - i - 2) + (c if j - i >= 2 else '')); i = j
        else:
            out.append(c); i += 1
    return ''.join(out)

class Chunk:
    def __init__(self, lines, code):
        self.lines, self.code = lines, code          # original lines / stripped text
        self.kind, self.name, self.static = None, None, False
        self.classify()
    @property
    def text(self): return '\n'.join(self.lines)
    def classify(self):
        code = self.code.strip()
        if not code: self.kind = 'blank'; return
        if code.startswith('#'): self.kind = 'pp'; return
        self.static = re.match(r'(?:\w+\s+)*?static\b', code) is not None
        b = code.find('{')
        head = (code[:b] if b >= 0 else code).strip().rstrip(';').strip()
        head_np = re.sub(r'\([^()]*\)', '()', head)       # drop simple parenthesised groups
        if b >= 0:
            if '=' in head_np:
                self.kind = 'var'; self.name = self._last_ident(head_np.split('=')[0])
            elif re.fullmatch(r'(?:typedef\s+)?(struct|union|enum)\s+\w+', head):
                self.kind = 'struct' if not head.startswith('typedef') else 'typedef'
                self.name = ' '.join(head.split()) if self.kind == 'struct' else None
            elif '(' in head:
                m = re.search(r'(\w+)\s*\(', head); self.kind = 'func'; self.name = m.group(1)
            else: self.kind = 'other'
        else:
            m = re.match(r'DECLARE_CRITICAL_SECTION\(\s*(\w+)\s*\)', code)
            if m: self.kind, self.name = 'var', m.group(1)
            elif '=' in head_np: self.kind = 'var'; self.name = self._last_ident(head_np.split('=')[0])
            elif re.fullmatch(r'(struct|union|enum)\s+\w+', head): self.kind = 'tagdecl'
            elif '(' in head: m = re.search(r'(\w+)\s*\(', head); self.kind, self.name = 'proto', m.group(1)
            else: self.kind = 'var'; self.name = self._last_ident(head)
    @staticmethod
    def _last_ident(s):
        s = re.sub(r'\[[^\]]*\]', '', s)
        m = re.findall(r'[A-Za-z_]\w*', s)
        return m[-1] if m else None
    def body(self):
        b, e = self.code.find('{'), self.code.rfind('}')
        return self.code[b + 1:e] if b >= 0 and e > b else ''
    def is_stub(self):
        body = [l for l in self.body().split('\n') if l.strip()]
        return self.kind == 'func' and len(body) <= 10 and re.search(r'\bFIXME\b|STATUS_NOT_IMPLEMENTED', self.body()) is not None
    def prototype(self):
        sig = self.code[:self.code.find('{')]
        # recover original (with comments removed) signature
        sig = ' '.join(sig.split())
        return sig + ';'

def chunk_text(text):
    lines = text.split('\n')
    stripped = strip_code(text).split('\n')
    chunks, start, depth, content, i = [], 0, 0, False, 0
    while i < len(lines):
        s = stripped[i].strip()
        if not content and not s:                    # leading blank / comment lines
            i += 1; continue
        if not content and s.startswith('#'):        # preprocessor chunk (with continuations)
            while lines[i].rstrip().endswith('\\') and i + 1 < len(lines): i += 1
            chunks.append(Chunk(lines[start:i + 1], '\n'.join(stripped[start:i + 1]))); start = i + 1; i += 1; continue
        if not content and re.fullmatch(r'[A-Z][A-Z0-9_]*\s*\(.*\)', s) and s.count('(') == s.count(')'):
            chunks.append(Chunk(lines[start:i + 1], '#macro')); start = i + 1; i += 1; continue
        content = True
        depth += s.count('{') - s.count('}')
        if depth <= 0 and (s.endswith(';') or s.endswith('}')):
            chunks.append(Chunk(lines[start:i + 1], '\n'.join(stripped[start:i + 1])))
            start, depth, content = i + 1, 0, False
        i += 1
    if start < len(lines):
        chunks.append(Chunk(lines[start:], '\n'.join(stripped[start:])))
    return chunks

def join_chunks(chunks):
    return '\n'.join(c.text for c in chunks)

# --------------------------------------------------------------------------- helpers
class Report:
    def __init__(self): self.rows, self.errors = [], 0
    def add(self, step, status, detail=''):
        self.rows.append((step, status, detail))
        icon = {'ok': 'OK  ', 'skip': 'SKIP', 'warn': 'WARN', 'FAIL': 'FAIL'}.get(status, status)
        print(f'[{icon}] {step}' + (f' - {detail}' if detail else ''), flush=True)
        if status == 'FAIL': self.errors += 1
    def markdown(self):
        out = ['| step | result | details |', '|---|---|---|']
        for s, st, d in self.rows: out.append(f'| `{s}` | {st} | {d.replace("|", "/")} |')
        return '\n'.join(out) + '\n'

def read(p):  return open(p, encoding='utf-8', errors='surrogateescape', newline='').read()
def write(p, t): open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='').write(t)

def run(cmd, cwd=None, inp=None):
    return subprocess.run(cmd, cwd=cwd, input=inp, capture_output=True, text=True, errors='replace')

# --------------------------------------------------------------------------- directives
def do_patch(tree, patch, flags, rep):
    name = os.path.basename(patch); req = 'optional' not in flags
    fail = 'FAIL' if req else 'warn'
    fuzz = next((int(x[5:]) for x in flags if x.startswith('fuzz=')), 0)      # strict unless the series asks for it
    if run(['git', 'apply', '--check', '-R', '--whitespace=nowarn', patch], cwd=tree).returncode == 0:
        return rep.add(name, 'skip', 'already applied / present in this Wine')
    r = run(['git', 'apply', '--whitespace=nowarn', patch], cwd=tree)
    if r.returncode == 0: return rep.add(name, 'ok', 'git apply')
    d = run(['patch', '-p1', '--dry-run', f'-F{fuzz}', '--no-backup-if-mismatch', '-i', patch], cwd=tree)
    if d.returncode == 0 and 'FAILED' not in d.stdout:
        r2 = run(['patch', '-p1', f'-F{fuzz}', '--no-backup-if-mismatch', '-i', patch], cwd=tree)
        fz = [l for l in r2.stdout.split('\n') if 'fuzz' in l]
        return rep.add(name, 'warn' if fz else 'ok', f'GNU patch -F{fuzz}' + (f': {len(fz)} hunk(s) applied WITH FUZZ - review the diff' if fz else ''))
    detail = ' ; '.join(l for l in d.stdout.split('\n') if 'FAILED' in l or 'ignored' in l)[:300] or r.stderr.strip()[:300]
    print('---- git apply said:\n' + r.stderr + '---- patch --dry-run said:\n' + d.stdout, flush=True)
    rep.add(name, fail, 'does not apply to this tree: ' + detail)

def do_member(tree, rel, tag, decl, rep):
    p = os.path.join(tree, rel); text = read(p)
    m = re.search(r'struct\s+' + re.escape(tag) + r'\s*\n?\{', text)
    step = f'member {tag}: {decl}'
    if not m: return rep.add(step, 'FAIL', f'struct {tag} not found in {rel}')
    end = text.find('\n};', m.end())
    block = text[m.end():end]
    ident = Chunk._last_ident(decl.rstrip(';'))
    if re.search(r'\b' + re.escape(ident) + r'\b', block): return rep.add(step, 'skip', 'already present')
    write(p, text[:end] + '\n    ' + decl + text[end:])
    rep.add(step, 'ok')

def do_expect(tree, rel, regex, msg, rep):
    ok = re.search(regex, read(os.path.join(tree, rel)), re.M | re.S) is not None
    rep.add(f'expect {rel} ~ {regex[:40]}', 'ok' if ok else 'warn', '' if ok else msg)

def parse_header(text):
    m = re.match(r'\s*/\*(.*?)\*/', text, re.S)
    force, specs = set(), []
    if m:
        for l in m.group(1).split('\n'):
            l = l.strip(' *\t')
            if l.startswith('@force:'): force |= set(l[7:].split())
            elif l.startswith('@spec:'):
                sm = re.match(r'@spec:\s*(\w+)\s+(\w+)\s*(\(.*\))\s*$', l)
                if sm: specs.append((sm.group(2), sm.group(1), sm.group(3)))
        text = text[m.end():]
    return text, force, specs

def header_defines_struct(tree, name):
    tag = name.split()[-1]
    rx = re.compile(r'\bstruct\s+' + re.escape(tag) + r'\s*\n?\{')
    for root, _, fs in os.walk(os.path.join(tree, 'include')):
        for f in fs:
            if f.endswith('.h') and rx.search(read(os.path.join(root, f))): return os.path.join(root, f)
    return None

def count_defs(chunks):
    cnt = {}
    for c in chunks:
        if c.kind in ('func', 'var', 'struct') and c.name: cnt[c.name] = cnt.get(c.name, 0) + 1
    return cnt

def check_duplicates(chunks, before=None):
    """names defined more often than before the overlay (before=None: any name defined twice)"""
    cnt, before = count_defs(chunks), before or {}
    return [n for n, k in cnt.items() if k > max(before.get(n, 0), 1)]

def do_overlay(tree, rel, snippet, spec_rel, flags, rep):
    sname = os.path.basename(snippet); req = 'optional' not in flags
    path = os.path.join(tree, rel); text = read(path)
    body, force, specs = parse_header(read(snippet))
    chunks = chunk_text(text)
    defs = {c.name: i for i, c in enumerate(chunks) if c.kind in ('func', 'var', 'struct') and c.name}
    new_chunks = chunk_text(body.strip('\n') + '\n')
    replace, add, applied = {}, [], []
    for sc in new_chunks:
        if sc.kind in ('blank', 'proto', 'typedef', 'other', 'tagdecl'): continue
        label = f'{sname}:{sc.name or sc.text.strip().splitlines()[0][:40]}'
        if sc.kind == 'pp':
            if sc.text.strip() not in text: add.append(sc)
            continue
        if sc.kind == 'struct':
            hdr = header_defines_struct(tree, sc.name)
            if hdr or sc.name in defs:
                rep.add(label, 'skip', f'{sc.name} already defined ({os.path.relpath(hdr, tree) if hdr else rel})'); continue
        ex = defs.get(sc.name)
        if ex is None: add.append(sc); applied.append(sc); rep.add(label, 'ok', 'added'); continue
        old = chunks[ex]
        if sc.name in force or (sc.kind == 'func' and old.is_stub()):
            replace[ex] = sc; applied.append(sc)
            rep.add(label, 'ok', 'replaced ' + ('(forced)' if sc.name in force else 'upstream stub'))
        else:
            rep.add(label, 'skip', 'base already implements it')
    marker = f'/* ---- impact overlay: {sname} ---- */'
    for i, sc in replace.items():
        first = next(k for k, l in enumerate(sc.lines) if l.strip())
        newlines = [''] + sc.lines[first:]
        # the chunker glues the block marker (plus the blank line before it) onto the
        # first function of an inserted block; force-replacing that function would drop
        # the marker and make a re-apply non-idempotent, so keep it
        if any(l.strip() == marker for l in chunks[i].lines[:2]):
            newlines = ['', marker] + newlines
        chunks[i] = Chunk(newlines, strip_code('\n'.join(newlines)))
    # insertion block (before DllMain, else end of file)
    if add:
        block = ['', f'/* ---- impact overlay: {sname} ---- */'] + sum(([''] + sc.lines[next((k for k, l in enumerate(sc.lines) if l.strip()), 0):] for sc in add), [])
        ins = Chunk(block, '')
        pos = next((i for i, c in enumerate(chunks) if c.kind == 'func' and c.name == 'DllMain'), len(chunks))
        chunks.insert(pos, ins)
    # forward declarations of static functions + struct tags
    protos = [f'struct {sc.name.split()[-1]};' for sc in applied if sc.kind == 'struct']
    protos += [sc.prototype() for sc in applied if sc.kind == 'func' and sc.static]
    protos = [p for p in dict.fromkeys(protos) if ' '.join(p.split()) not in ' '.join(out_text.split())] if (out_text := join_chunks(chunks)) else protos
    if protos:
        last_inc = max((i for i, c in enumerate(chunks) if c.kind == 'pp' and '#include' in c.text), default=-1)
        decl = Chunk(['', f'/* impact overlay ({sname}): forward declarations */'] + protos, '')
        chunks.insert(last_inc + 1, decl)
    out = join_chunks(chunks)
    dups = check_duplicates(chunk_text(out), count_defs(chunk_text(text)))
    if dups:
        return rep.add(f'{sname} duplicate check', 'FAIL' if req else 'warn', 'duplicate definitions after overlay: ' + ', '.join(sorted(set(dups))))
    write(path, out)
    # spec
    if spec_rel and specs:
        sp = os.path.join(tree, spec_rel); lines = read(sp).split('\n')
        done = {sc.name for sc in applied}
        for name, conv, args in specs:
            if name not in done: continue
            entry = f'@ {conv} {name}{args}'
            idx = next((i for i, l in enumerate(lines) if re.match(r'@\s+\w+\s+' + re.escape(name) + r'\b', l)), None)
            if idx is None:
                after = next((i for i, l in enumerate(lines) if (m := re.match(r'@\s+\w+\s+(\w+)', l)) and m.group(1).lower() > name.lower()), len(lines))
                lines.insert(after, entry); rep.add(f'spec {name}', 'ok', 'added')
            elif re.match(r'@\s+stub\b', lines[idx]):
                lines[idx] = entry; rep.add(f'spec {name}', 'ok', 'stub -> ' + conv)
            else:
                rep.add(f'spec {name}', 'skip', 'already exported: ' + lines[idx][:60])
        write(sp, '\n'.join(lines))

def apply_series(tree, series, rep):
    base = os.path.dirname(os.path.abspath(series))
    snap = os.path.join(tempfile.mkdtemp(), 'orig')
    shutil.copytree(os.path.join(tree, 'dlls', 'ntoskrnl.exe'), snap)
    for ln in open(series, encoding='utf-8'):
        ln = ln.split('#')[0].strip()
        if not ln: continue
        t = shlex.split(ln); kind, a = t[0], t[1:]
        flags = [x for x in a if x in ('required', 'optional') or x.startswith('fuzz=')]
        try:
            if kind == 'patch': do_patch(tree, os.path.join(base, a[0]), flags, rep)
            elif kind == 'overlay':
                spec = next((x[5:] for x in a if x.startswith('spec=')), None)
                do_overlay(tree, a[0], os.path.join(base, a[1]), spec, flags, rep)
            elif kind == 'member': do_member(tree, a[0], a[1], a[2], rep)
            elif kind == 'expect': do_expect(tree, a[0], a[1], a[2], rep)
            else: rep.add(ln, 'FAIL', 'unknown directive')
        except Exception as e:                      # never swallow
            rep.add(ln, 'FAIL', f'{type(e).__name__}: {e}')
    d = run(['diff', '-ruN', '--label', 'a/dlls/ntoskrnl.exe', '--label', 'b/dlls/ntoskrnl.exe', snap, os.path.join(tree, 'dlls', 'ntoskrnl.exe')])
    return d.stdout

def main():
    ap = argparse.ArgumentParser(); sub = ap.add_subparsers(dest='cmd', required=True)
    a = sub.add_parser('apply'); a.add_argument('--tree', required=True)
    a.add_argument('--series', default=os.path.join(os.path.dirname(__file__), '..', 'patches', 'adaptive', 'series'))
    a.add_argument('--report'); a.add_argument('--diff-out')
    sub.add_parser('selftest')
    args = ap.parse_args()
    if args.cmd == 'selftest':
        import selftest; return selftest.main()
    rep = Report(); diff = apply_series(os.path.abspath(args.tree), args.series, rep)
    if args.diff_out: write(args.diff_out, diff)
    md = '### Impact ntoskrnl patch series\n\n' + rep.markdown()
    if args.report: write(args.report, md)
    if os.environ.get('GITHUB_STEP_SUMMARY'): open(os.environ['GITHUB_STEP_SUMMARY'], 'a').write(md + '\n')
    if rep.errors:
        print(f'\n{rep.errors} required step(s) failed - see the table above.', file=sys.stderr); return 1
    return 0

if __name__ == '__main__': sys.exit(main())

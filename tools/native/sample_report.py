#!/usr/bin/env python3
"""Summarise a B3_SAMPLE file (src/native/sampler.h): the game's work by host function.

    tools/native/sample_report.py <sample file> [--top N] [--binary MODULE=PATH ...]

The file's leaf section is "<module>\\t<offset hex>\\t<count>" per sampled instruction address. Each module's addresses
are named with addr2line (binutils; for a Windows build the MinGW one: `x86_64-w64-mingw32-addr2line`, or --addr2line
<toolchain>/bin/addr2line.exe, which from WSL gets the module's Windows path) on
the module itself, or on the PATH given with --binary (the same build of it, e.g. the unstripped copy of a reporter's
native_play.exe). Prints the file's own header and guest tables, then the host functions by self time (% of the
running samples). perfwin: a file with a "## host chains" section (B3_SAMPLE_HOSTCHAIN=1, Windows) also gets the
system-DLL leaves by their callers: each chain as its leaf and the first frames in the program. A system DLL's
addresses are named by its exports (the nearest at or below; a DLL from WSL is read at its /mnt/<drive> path).
"""
import argparse
import collections
import os
import shutil
import struct
import subprocess
import sys


def image_base(path):
    """The address addr2line wants added to a module offset: a PE's ImageBase, an ELF executable's first load address
    (0 for a position-independent one)."""
    with open(path, 'rb') as f:
        head = f.read(4096)
    if head[:2] == b'MZ':
        pe = struct.unpack_from('<I', head, 0x3C)[0]
        magic = struct.unpack_from('<H', head, pe + 24)[0]
        return struct.unpack_from('<Q', head, pe + 24 + 24)[0] if magic == 0x20B else struct.unpack_from('<I', head, pe + 24 + 28)[0]
    if head[:4] == b'\x7fELF' and head[4] == 2:
        e_type = struct.unpack_from('<H', head, 16)[0]
        if e_type != 2:   # ET_DYN: offsets as they are
            return 0
        phoff = struct.unpack_from('<Q', head, 32)[0]
        phentsize, phnum = struct.unpack_from('<HH', head, 54)
        for i in range(phnum):
            p_type, _, _, p_vaddr = struct.unpack_from('<IIQQ', head, phoff + i * phentsize)
            if p_type == 1:
                return p_vaddr
    return 0


TOOL = None   # --addr2line


def addr2line_for(path):
    if TOOL:
        return TOOL
    with open(path, 'rb') as f:
        pe = f.read(2) == b'MZ'
    for tool in (['x86_64-w64-mingw32-addr2line', 'addr2line'] if pe else ['addr2line']):
        if shutil.which(tool):
            return tool
    return None


def nm_for(tool):
    """nm beside the addr2line used (the same toolchain), else the system's"""
    if tool:
        d, b = os.path.split(tool)
        cand = os.path.join(d, b.replace('addr2line', 'nm'))
        if cand != tool and (os.path.exists(cand) or shutil.which(cand)):
            return cand
    return shutil.which('nm')


def symbol_names(path, offsets, tool):
    """A build without debug information (a Windows build: no -g): the nearest symbol at or below each address, from
    the symbol table (nm -n -C)"""
    nm = nm_for(tool)
    if not nm:
        return {}
    target = path
    if nm.lower().endswith('.exe') and path.startswith('/') and shutil.which('wslpath'):
        target = subprocess.run(['wslpath', '-w', path], capture_output=True, text=True).stdout.strip() or path
    syms = []
    for line in subprocess.run([nm, '-n', '-C', '--defined-only', target], capture_output=True, text=True).stdout.splitlines():
        parts = line.split(' ', 2)
        if len(parts) == 3 and parts[1].lower() in ('t', 'w') and parts[0]:
            try:
                syms.append((int(parts[0], 16), parts[2]))
            except ValueError:
                pass
    import bisect
    keys = [a for a, _ in syms]
    base = image_base(path)
    res = {}
    for o in offsets:
        i = bisect.bisect_right(keys, base + o) - 1
        if i >= 0:
            res[o] = syms[i][1]
    return res


def pe_export_names(path, offsets):
    """A DLL without symbols (Windows' own): the nearest export at or below each offset"""
    import bisect
    with open(path, 'rb') as f:
        d = f.read()
    if d[:2] != b'MZ':
        return {}
    pe = struct.unpack_from('<I', d, 0x3C)[0]
    nsec, optsz = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
    magic = struct.unpack_from('<H', d, pe + 24)[0]
    exp_rva = struct.unpack_from('<I', d, pe + 24 + (112 if magic == 0x20B else 96))[0]
    secs = []
    for i in range(nsec):
        sh = pe + 24 + optsz + 40 * i
        vsz, va, rsz, raw = struct.unpack_from('<IIII', d, sh + 8)
        secs.append((va, max(vsz, rsz), raw))

    def off(rva):
        for va, sz, raw in secs:
            if va <= rva < va + sz:
                return rva - va + raw
        return None
    e = off(exp_rva) if exp_rva else None
    if e is None:
        return {}
    nfun, nnames, afun, anames, aord = struct.unpack_from('<IIIII', d, e + 20)
    funs = [struct.unpack_from('<I', d, off(afun) + 4 * i)[0] for i in range(nfun)]
    ex = {}
    for i in range(nnames):
        no = off(struct.unpack_from('<I', d, off(anames) + 4 * i)[0])
        ex.setdefault(funs[struct.unpack_from('<H', d, off(aord) + 2 * i)[0]], d[no:d.index(b'\0', no)].decode(errors='replace'))
    syms = sorted(ex.items())
    keys = [a for a, _ in syms]
    res = {}
    for o in offsets:
        i = bisect.bisect_right(keys, o) - 1
        res[o] = syms[i][1] + '?' if i >= 0 else '?'   # '?': nearest export (an internal function may lie between)
    return res


def local_path(mod, subst):
    """A module's path as this system reads it: --binary's, else a Windows path from WSL at /mnt/<drive>"""
    p = subst.get(mod, subst.get(os.path.basename(mod.replace('\\', '/')), mod))
    if not os.path.exists(p) and len(p) > 2 and p[1] == ':':
        p = '/mnt/' + p[0].lower() + p[2:].replace('\\', '/')
    return p


def names(path, offsets):
    if os.path.basename(path).lower().endswith('.dll') and os.path.dirname(path).lower().endswith(('/system32', '/syswow64')):
        return pe_export_names(path, offsets)
    tool = addr2line_for(path)
    if not tool:
        return {o: '?' for o in offsets}
    base = image_base(path)
    addrs = ['%x' % (base + o) for o in offsets]
    target = path
    if tool.lower().endswith('.exe') and path.startswith('/') and shutil.which('wslpath'):   # a Windows tool from WSL
        target = subprocess.run(['wslpath', '-w', path], capture_output=True, text=True).stdout.strip() or path
    out = subprocess.run([tool, '-f', '-C', '-e', target], input='\n'.join(addrs) + '\n', capture_output=True, text=True).stdout.splitlines()
    res = {}
    for i, o in enumerate(offsets):
        fn = out[2 * i] if 2 * i < len(out) else '?'
        res[o] = fn if fn and fn != '??' else '?'
    if all(v == '?' for v in res.values()):   # no debug information: the symbol table
        res.update(symbol_names(path, offsets, tool))
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('file')
    ap.add_argument('--top', type=int, default=40)
    ap.add_argument('--binary', action='append', default=[], help='MODULE=PATH: name MODULE\'s addresses from PATH')
    ap.add_argument('--addr2line', help='the addr2line to use (e.g. the MinGW toolchain\'s addr2line.exe for a Windows build)')
    a = ap.parse_args()
    global TOOL
    TOOL = a.addr2line
    subst = dict(b.split('=', 1) for b in a.binary)
    head, leaf, section, chains = [], collections.defaultdict(dict), None, []
    running = 0
    for line in open(a.file, encoding='utf-8', errors='replace'):
        line = line.rstrip('\n')
        if line.startswith('## leaf'):
            section = 'leaf'
            continue
        if line.startswith('## host chains'):
            section = 'chains'
            continue
        if section == 'chains' and line:
            parts = line.split('\t')
            frames = [tuple(x.rsplit('+', 1)) for x in parts[1:]]
            chains.append((int(parts[0]), [(m, int(o, 16)) for m, o in frames]))
            continue
        if section == 'leaf' and line:
            mod, off, n = line.split('\t')
            leaf[mod][int(off, 16)] = int(n)
            continue
        head.append(line)
        if line.startswith('# samples'):
            running = int(line.split('running ')[1].split()[0])
    print('\n'.join(head))
    total = collections.Counter()
    for mod, offs in leaf.items():
        path = local_path(mod, subst)
        named = names(path, sorted(offs)) if os.path.exists(path) else {o: '?' for o in offs}
        short = os.path.basename(mod.replace('\\', '/'))
        for o, n in offs.items():
            fn = named[o]
            total[(fn if fn != '?' else '?') + '  [' + short + ']'] += n
    print('## host function, self (%% of the running samples, %d)' % running)
    for fn, n in total.most_common(a.top):
        print('%6.2f %8d %s' % (100.0 * n / max(running, 1), n, fn))
    if chains:   # perfwin: the system leaves by caller
        want = collections.defaultdict(set)
        for _, fr in chains:
            for m, o in fr:
                want[m].add(o)
        named = {}
        for m, offs in want.items():
            path = local_path(m, subst)
            got = names(path, sorted(offs)) if os.path.exists(path) else {}
            for o in offs:
                named[(m, o)] = '%s!%s' % (os.path.basename(m.replace('\\', '/')), got.get(o, '?'))
        prog = collections.Counter(m for _, fr in chains for m, _ in fr[1:] if not os.path.basename(m.replace('\\', '/')).lower().endswith('.dll'))
        main_mod = prog.most_common(1)[0][0] if prog else None
        by = collections.Counter()
        for n, fr in chains:
            leaf_fn = named[fr[0]]
            callers = [named[f] for f in fr[1:] if f[0] == main_mod][:3]
            by[leaf_fn + '  <-  ' + ' <- '.join(callers)] += n
        print('## system-DLL leaves by caller (%% of the running samples; the first frames in %s)' % (os.path.basename((main_mod or '?').replace('\\', '/'))))
        for k, n in by.most_common(a.top):
            print('%6.2f %8d %s' % (100.0 * n / max(running, 1), n, k))


if __name__ == '__main__':
    sys.exit(main())

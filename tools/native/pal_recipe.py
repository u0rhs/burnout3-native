#!/usr/bin/env python3
"""pal_recipe: the recipe that rebuilds the US program's image (SLUS_210.50) from a European one (SLES_525.84 /
SLES_525.85), for players who own only a European disc (eudisc, 1.6.0).

A DEV tool, run where both programs are at hand (they never go into git). It writes gen/usprogram/<name>.h: ADDRESSES
AND OPERATIONS ONLY -- runs of "the US word at u is the PAL word at p" (copy), "... is the PAL word at p seen through
the PAL->US address map" (a pointer), "... is the PAL word at p plus d" (a string id the PAL program counts one
further, from 2871 on), the address map itself (PAL ranges -> US ranges), the PAL program's identity (size, FNV-1a 64)
and the FNV-1a 64 of the image the recipe makes. No byte of either program is in it. The few US words no operation
makes from the PAL program are the named constants of include/b3asset/usprogram.h (decided 2026-12-20); this tool
checks that table against the US program.

Which words matter: every word of the US load segment outside a function's code (the generated native code runs;
the release build has no interpreter, so the code bytes are never executed) and outside a switch's jump table (the
native code compiles switches), plus the data the decomp places inside a function's range (libmpeg's clamp constant
at 0x106140). Those are REQUIRED: the tool fails unless the rebuilt image equals the US program in every required byte.
Code words are copied where the PAL code has them as they are and zero elsewhere (never read: the code-poison run).

Operations are local: the PAL word an operation reads is the aligned one or within +-WINDOW words of it, and the
transforms are the three above -- so the recipe cannot spell US bytes by pointing at arbitrary PAL words.

  pal_recipe.py --us <SLUS_210.50 | US disc image> --pal <SLES_525.8x | EU disc image> --functions <functions.tsv>
                --decomp <decomp repo> --constants include/b3asset/usprogram.h --name sles52585 --out gen/usprogram
                [--report <file>]
"""
import argparse
import bisect
import collections
import os
import re
import struct
import sys

US_SIZE, US_FNV = 4073816, 0x790A7666929B62EA     # the retail SLUS_210.50 (as native_play's kElfSize / kElfFnv)
TEXT_END = 0x483F00                               # [C decomp b3_retail.yaml] .data / .rodata start
CTOR_CODE = (0x4D3E00, 0x4DD820)                  # [C] the __sinit functions (code), before the .ctor table
WINDOW = 8
LS = {0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x18, 0x19, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26,
      0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2E, 0x31, 0x35, 0x37, 0x39, 0x3D, 0x3F}
K_COPY, K_PTR, K_ADD = 0, 1, 2


def fnv1a64(b):
    h = 0xCBF29CE484222325
    for x in b:
        h = ((h ^ x) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def iso_file(img, want):
    """A root-level file of an ISO 9660 image (2048-byte sectors), or None."""
    with open(img, 'rb') as f:
        f.seek(16 * 2048)
        pvd = f.read(2048)
        if pvd[1:6] != b'CD001':
            return None
        lba, size = struct.unpack_from('<I', pvd, 156 + 2)[0], struct.unpack_from('<I', pvd, 156 + 10)[0]
        f.seek(lba * 2048)
        d = f.read(size)
        i = 0
        while i < size:
            n = d[i]
            if n == 0:
                i = (i // 2048 + 1) * 2048
                continue
            r = d[i:i + n]
            i += n
            name = r[33:33 + r[32]].decode('ascii', 'replace').split(';')[0].upper()
            if name == want.upper():
                f.seek(struct.unpack_from('<I', r, 2)[0] * 2048)
                return f.read(struct.unpack_from('<I', r, 10)[0])
    return None


def program(path, names):
    with open(path, 'rb') as f:
        head = f.read(4)
    if head == b'\x7fELF':
        return open(path, 'rb').read(), os.path.basename(path)
    for n in names:
        d = iso_file(path, n)
        if d is not None:
            return d, n
    sys.exit('pal_recipe: no program (%s) in %s' % (' / '.join(names), path))


def segment(elf):
    phoff, = struct.unpack_from('<I', elf, 0x1C)
    _t, off, va, _pa, fsz, msz, _fl, _al = struct.unpack_from('<8I', elf, phoff)
    d = elf[off:off + fsz]
    return list(struct.unpack('<%dI' % (len(d) // 4), d[:len(d) // 4 * 4])), va, fsz, msz


def code_mask(w):
    op = w >> 26
    if op in (2, 3):
        return ('J', op)
    if op in LS:
        return ('I', w & 0xFFFF0000)
    return w


def masked(words, va, code_ranges):
    out = []
    for i, w in enumerate(words):
        a = va + 4 * i
        if any(lo <= a < hi for lo, hi in code_ranges):
            out.append(code_mask(w))
        elif 0x100000 <= w < 0x2000000:
            out.append('P')
        else:
            out.append(w)
    return out


def align(um, pm, k=8):
    """US word index -> PAL word index (-1: none): unique k-grams chained by LIS, then extended while equal."""
    def grams(seq):
        cnt, pos = collections.Counter(), {}
        for i in range(len(seq) - k):
            g = hash(tuple(seq[i:i + k]))
            cnt[g] += 1
            pos[g] = i
        return cnt, pos
    cu, pu = grams(um)
    cp, pp = grams(pm)
    pairs = sorted((pu[g], pp[g]) for g in cu if cu[g] == 1 and cp.get(g) == 1)
    tails, tidx, prev = [], [], [-1] * len(pairs)
    for n, (_i, j) in enumerate(pairs):
        x = bisect.bisect_left(tails, j)
        if x == len(tails):
            tails.append(j)
            tidx.append(n)
        else:
            tails[x] = j
            tidx[x] = n
        prev[n] = tidx[x - 1] if x > 0 else -1
    chain, n = [], tidx[-1] if tidx else -1
    while n >= 0:
        chain.append(pairs[n])
        n = prev[n]
    m = [-1] * len(um)
    for i, j in chain:
        for t in range(k):
            if i + t < len(um) and j + t < len(pm):
                m[i + t] = j + t
    for i in range(len(um) - 1):
        if m[i] >= 0 and m[i + 1] < 0 and m[i] + 1 < len(pm) and um[i + 1] == pm[m[i] + 1]:
            m[i + 1] = m[i] + 1
    for i in range(len(um) - 1, 0, -1):
        if m[i] >= 0 and m[i - 1] < 0 and m[i] - 1 >= 0 and um[i - 1] == pm[m[i] - 1]:
            m[i - 1] = m[i] - 1
    return m


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--us', required=True)
    ap.add_argument('--pal', required=True)
    ap.add_argument('--functions', required=True)
    ap.add_argument('--decomp', required=True)
    ap.add_argument('--constants', required=True)
    ap.add_argument('--name', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--report')
    # jpdisc: how far from the US addresses the program's .data start and __sinit block are looked for (the Japanese
    # program's .data starts 0x24500 bytes further on: its fonts are larger)
    ap.add_argument('--search', type=lambda x: int(x, 0), default=0x2000)
    # jpdisc: US ranges only the display reads, which this program does not have and the port fills at run time (the
    # Japanese program's own fonts in place of the US fonts' definitions and dictionaries, 0x488270..0x49A0C8): not
    # required, left zero (code_ranges.h is the code's alone, as before)
    ap.add_argument('--display-only', action='append', default=[],
                    type=lambda x: tuple(int(v, 0) for v in x.split('-')))
    a = ap.parse_args()

    us_elf, _ = program(a.us, ['SLUS_210.50'])
    if len(us_elf) != US_SIZE or fnv1a64(us_elf) != US_FNV:
        sys.exit('pal_recipe: %s is not the retail SLUS_210.50' % a.us)
    pal_elf, pal_name = program(a.pal, ['SLES_525.84', 'SLES_525.85', 'SLKA_252.06', 'SLPM_657.19'])
    U, uva, ufsz, umsz = segment(us_elf)
    P, pva, pfsz, _pmsz = segment(pal_elf)
    uend = uva + 4 * len(U)

    # the US functions (code) and jump tables (not required)
    funcs = []
    for line in open(a.functions):
        if line[0] in '#a':
            continue
        f = line.rstrip('\n').split('\t')
        funcs.append((int(f[0], 16), int(f[1]), f[4]))
    funcs.sort()
    jtbls = []
    data_dir = os.path.join(a.decomp, 'assembly', 'asm', 'data')
    for root, _dirs, files in os.walk(data_dir):
        for fn in files:
            if not fn.endswith('.s'):
                continue
            cur = None
            for line in open(os.path.join(root, fn), errors='replace'):
                mm = re.match(r'\s*dlabel (jtbl_([0-9A-F]{8}))', line)
                if mm:
                    cur = int(mm.group(2), 16)
                    n = 0
                    continue
                if cur is not None:
                    if re.match(r'\s*enddlabel', line):
                        jtbls.append((cur, cur + 4 * n))
                        cur = None
                    elif '.word' in line:
                        n += 1
    in_code = bytearray(len(U))
    for fa, fs, _n in funcs:
        for i in range(max(0, (fa - uva) // 4), min(len(U), (fa + fs - uva) // 4)):
            in_code[i] = 1
    # functions the decomp names (config/symbol_addrs*.txt, type:func) but functions.tsv does not list (a C unit's small
    # members): code from the name to the next function either list knows (never past .text's end)
    starts = sorted(set(f[0] for f in funcs))
    extra = set()
    for fn in ('symbol_addrs.txt', 'symbol_addrs_b3names.txt'):
        for line in open(os.path.join(a.decomp, 'config', fn), errors='replace'):
            mm = re.match(r'\s*(\w+)\s*=\s*0x([0-9A-Fa-f]+);.*type:func', line)
            if mm:
                extra.add(int(mm.group(2), 16))
    allstarts = sorted(set(starts) | extra)
    for fa in sorted(extra - set(starts)):
        if not (uva <= fa < TEXT_END or CTOR_CODE[0] <= fa < CTOR_CODE[1]):
            continue
        if in_code[(fa - uva) // 4]:
            continue
        x = bisect.bisect_right(allstarts, fa)
        end = allstarts[x] if x < len(allstarts) else TEXT_END
        end = min(end, TEXT_END if fa < TEXT_END else CTOR_CODE[1])
        for i in range((fa - uva) // 4, (end - uva) // 4):
            in_code[i] = 1
    # the decomp's non-code pieces in the code's ranges (config/b3_retail.yaml subsegments of another type than asm:
    # the VU microcode blocks, `textbin`, that the renderer's VU1 and the VU0 programs read through DMA): data, required
    segs_yaml = []
    for line in open(os.path.join(a.decomp, 'config', 'b3_retail.yaml'), errors='replace'):
        mm = re.search(r'-\s*\[(0x[0-9A-Fa-f]+),\s*([\w.]+)', line) or re.search(r'start:\s*(0x[0-9A-Fa-f]+),\s*type:\s*([\w.]+)', line)
        if mm:
            segs_yaml.append((int(mm.group(1), 16) + uva, mm.group(2)))
    segs_yaml.sort()
    for k, (start, typ) in enumerate(segs_yaml):
        if typ in ('asm', 'c', 'cpp', 'hasm'):
            continue
        end = segs_yaml[k + 1][0] if k + 1 < len(segs_yaml) else uend
        if not (start < TEXT_END or CTOR_CODE[0] <= start < CTOR_CODE[1]):
            continue
        for i in range((start - uva) // 4, min(len(U), (end - uva) // 4)):
            in_code[i] = 0
    # code the host reads as data: the renderer's capture decodes the stage logics' virtuals from their code
    # (src/b3replay/capture.cpp logic_virtual / decode_props: `jr ra` with `li v0, N` / `move v0, zero` in its delay
    # slot, or func_001342F0's nine words) -- every CB3*Logic vtable (the ones whose slot 0xB8 is 0x38C050 or 0x1343F0)
    # and the first two words of each of its functions that starts with `jr ra`, and func_001342F0: required
    def uword(addr):
        return U[(addr - uva) // 4] if uva <= addr < uend else None
    logic_vts = [uva + 4 * i - 0xB8 for i in range((TEXT_END - uva) // 4, len(U)) if U[i] in (0x38C050, 0x1343F0)]
    for vt in logic_vts:
        for k in range(0x120 // 4):
            fn = uword(vt + 4 * k)
            if fn is not None and uva <= fn < TEXT_END and uword(fn) == 0x03E00008:
                for i in range((fn - uva) // 4, (fn - uva) // 4 + 2):
                    in_code[i] = 0
    for i in range((0x1342F0 - uva) // 4, (0x1342F0 + 0x24 - uva) // 4):
        in_code[i] = 0
    # data the decomp places inside a function's range: libmpeg's 16-byte clamp constant [C libmpeg.s func_001060F8]
    for lo, hi in ((0x106140, 0x106150),):
        for i in range((lo - uva) // 4, (hi - uva) // 4):
            in_code[i] = 0
    in_jtbl = bytearray(len(U))
    for lo, hi in jtbls:
        for i in range(max(0, (lo - uva) // 4), min(len(U), (hi - uva) // 4)):
            in_jtbl[i] = 1
    in_display = bytearray(len(U))
    for lo, hi in a.display_only:
        for i in range(max(0, (lo - uva) // 4), min(len(U), (hi - uva) // 4)):
            in_display[i] = 1
    required = [not in_code[i] and not in_jtbl[i] and not in_display[i] for i in range(len(U))]

    # alignment: code ranges masked as instructions (PAL's code ranges: where the US ones align, by a first pass)
    ucode = [(uva, TEXT_END), CTOR_CODE]
    um = masked(U, uva, ucode)
    # PAL's .data start and __sinit block: where the US ones' first words are
    def find(words, start_i, lo, hi, k=16):
        key = words[start_i:start_i + k]
        for j in range((lo - pva) // 4, (hi - pva) // 4):
            if P[j:j + k] == key:
                return pva + 4 * j
        return None
    p_text_end = find(U, (TEXT_END - uva) // 4, TEXT_END - a.search, TEXT_END + a.search)
    if p_text_end is None:
        sys.exit('pal_recipe: the PAL program\'s .data start not found')
    pm_tmp = masked(P, pva, [(pva, p_text_end)])
    # the __sinit block: the US one's first 24 masked words
    i0 = (CTOR_CODE[0] - uva) // 4
    key = um[i0:i0 + 24]
    p_ctor0 = None
    for j in range((CTOR_CODE[0] - a.search - pva) // 4, (CTOR_CODE[0] + a.search - pva) // 4):
        if [code_mask(w) for w in P[j:j + 24]] == key:
            p_ctor0 = pva + 4 * j
            break
    if p_ctor0 is None:
        sys.exit('pal_recipe: the PAL program\'s __sinit block not found')
    p_ctor1 = p_ctor0 + (CTOR_CODE[1] - CTOR_CODE[0]) + 0x800   # generous: the code mask only steers the alignment
    pm = masked(P, pva, [(pva, p_text_end), (p_ctor0, p_ctor1)])
    del pm_tmp
    m = align(um, pm)

    # the PAL -> US address map: runs of aligned words (contiguous on both sides), then the .bss by the code's own
    # address pairs (lui + the first load / store / addiu on its register in aligned code)
    segs = []
    i = 0
    while i < len(U):
        if m[i] < 0:
            i += 1
            continue
        j = i
        while j + 1 < len(U) and m[j + 1] == m[j] + 1:
            j += 1
        segs.append([pva + 4 * m[i], uva + 4 * i, 4 * (j - i + 1)])
        i = j + 1
    anchors = collections.defaultdict(collections.Counter)   # US address -> PAL address counts
    for i in range(len(U)):
        a_ = uva + 4 * i
        if m[i] < 0 or not (a_ < TEXT_END or CTOR_CODE[0] <= a_ < CTOR_CODE[1]):
            continue
        w, pw = U[i], P[m[i]]
        if w >> 26 != 0x0F or pw >> 26 != 0x0F or (w >> 16) & 31 != (pw >> 16) & 31:
            continue
        r = (w >> 16) & 31
        for kk in range(1, 12):
            if i + kk >= len(U) or m[i + kk] < 0:
                break
            w2, p2 = U[i + kk], P[m[i + kk]]
            op = w2 >> 26
            if op in LS and op != 0x0F and (w2 >> 21) & 31 == r:
                ua = (((w & 0xFFFF) << 16) + ((w2 & 0xFFFF) ^ 0x8000) - 0x8000) & 0xFFFFFFFF
                pa = (((pw & 0xFFFF) << 16) + ((p2 & 0xFFFF) ^ 0x8000) - 0x8000) & 0xFFFFFFFF
                if uend <= ua < 0x2000000:
                    anchors[ua][pa] += 1
                break
            if op in LS and (w2 >> 16) & 31 == r and op not in (0x28, 0x29, 0x2B, 0x39, 0x3F, 0x1F):
                break
    bss = sorted((ua, c.most_common(1)[0][0]) for ua, c in anchors.items())
    # one segment per run of anchors with the same delta; it reaches the next anchor's address (the objects between)
    k = 0
    while k < len(bss):
        d = bss[k][1] - bss[k][0]
        j = k
        while j + 1 < len(bss) and bss[j + 1][1] - bss[j + 1][0] == d:
            j += 1
        lo = bss[k][0]
        hi = bss[j + 1][0] if j + 1 < len(bss) else umsz + uva
        if lo < uend:
            lo = uend
        segs.append([lo + d, lo, hi - lo])
        k = j + 1
    segs.sort()
    # overlapping PAL ranges (an aligned run inside another's span cannot happen; the .bss ones are disjoint): check
    for s0, s1 in zip(segs, segs[1:]):
        if s0[0] + s0[2] > s1[0]:
            s0[2] = s1[0] - s0[0]
    segs = [s for s in segs if s[2] > 0]
    seg_lo = [s[0] for s in segs]

    def to_us(pa):
        x = bisect.bisect_right(seg_lo, pa) - 1
        if x >= 0 and pa < segs[x][0] + segs[x][2]:
            return (pa - segs[x][0] + segs[x][1]) & 0xFFFFFFFF
        return None

    # the named constants (include/b3asset/usprogram.h kUsOnlyWords: {US address, word})
    consts = {}
    for mm in re.finditer(r'\{\s*0x([0-9A-Fa-f]{8})u?\s*,\s*0x([0-9A-Fa-f]{8})u?\s*\}', open(a.constants).read()):
        consts[int(mm.group(1), 16)] = int(mm.group(2), 16)

    # one operation per word
    ops = [None] * len(U)   # (kind, p, delta)
    def near(i):
        x = i
        while x >= 0 and m[x] < 0:
            x -= 1
        y = i
        while y < len(U) and m[y] < 0:
            y += 1
        cands = []
        if x >= 0:
            cands.append(m[x] + (i - x))
        if y < len(U):
            cands.append(m[y] - (y - i))
        return cands
    def try_at(i, p):
        if not (0 <= p < len(P)):
            return None
        u, w = U[i], P[p]
        if w == u:
            return (K_COPY, p, 0)
        if 0x100000 <= w < 0x2000000 and to_us(w) == u:
            return (K_PTR, p, 0)
        for d in (-1, -0x10000):
            if (w + d) & 0xFFFFFFFF == u:
                return (K_ADD, p, d)
        return None
    prev = None
    missing = []
    for i in range(len(U)):
        got = None
        if not required[i]:   # code and jump tables: zero (never read); jpdisc: display-only ranges zero (filled at run time)
            prev = None
            continue
        if prev is not None and prev[1] + 1 < len(P):   # continue the previous run first
            t = try_at(i, prev[1] + 1)
            if t and t[0] == prev[0] and t[2] == prev[2]:
                got = t
        if got is None and m[i] >= 0:
            got = try_at(i, m[i])
        if got is None:
            for c in near(i):
                for dp in sorted(range(-WINDOW, WINDOW + 1), key=abs):
                    got = try_at(i, c + dp)
                    if got:
                        break
                if got:
                    break
        if got is None and required[i]:
            missing.append(i)
        ops[i] = got
        prev = got

    # the constants: exactly the required words no operation makes
    const_words = {}
    errors = []
    zero_ok = [i for i in missing if U[i] == 0 and uva + 4 * i not in consts]   # the image starts zeroed: padding
    missing = [i for i in missing if i not in set(zero_ok)]
    for i in missing:
        ua = uva + 4 * i
        if ua not in consts:
            errors.append('required US word at %08X has no operation and no constant' % ua)
        elif consts[ua] != U[i]:
            errors.append('constant at %08X is %08X, the US program has %08X' % (ua, consts[ua], U[i]))
        else:
            const_words[ua] = consts[ua]
    unneeded = []
    for ua, w in consts.items():   # one table for every European program: the others' words are set too (the US value)
        if ua not in const_words:
            if not (uva <= ua < uend) or U[(ua - uva) // 4] != w:
                errors.append('constant at %08X is not the US program\'s word there' % ua)
            unneeded.append(ua)

    # the image the recipe makes (as usprogram.h does), compared with the US program in every required word
    img = [0] * len(U)
    for i, op in enumerate(ops):
        if op is None:
            continue
        kind, p, d = op
        if kind == K_COPY:
            img[i] = P[p]
        elif kind == K_PTR:
            img[i] = to_us(P[p])
        else:
            img[i] = (P[p] + d) & 0xFFFFFFFF
    for ua, w in consts.items():   # as usprogram.h: every constant, after the runs
        if uva <= ua < uend:
            img[(ua - uva) // 4] = w
    bad = [i for i in range(len(U)) if required[i] and img[i] != U[i]]
    for i in bad[:20]:
        errors.append('rebuilt word at %08X differs from the US program' % (uva + 4 * i))
    image_bytes = struct.pack('<%dI' % len(img), *img)
    img_fnv = fnv1a64(image_bytes)

    # runs
    runs = []
    for i, op in enumerate(ops):
        if op is None:
            continue
        if runs:
            r = runs[-1]
            if r[0] + r[2] == i and r[3] == op[0] and r[4] == op[2] and r[1] + r[2] == op[1]:
                r[2] += 1
                continue
        runs.append([i, op[1], 1, op[0], op[2]])

    nreq = sum(required)
    kinds = collections.Counter()
    for i, op in enumerate(ops):
        if required[i]:
            kinds['const' if op is None else ('copy', 'pointer', 'add')[op[0]]] += 1
    rep = []
    rep.append('%s (%d bytes, FNV %016x) -> SLUS_210.50' % (pal_name, len(pal_elf), fnv1a64(pal_elf)))
    rep.append('US words %d, required %d (data); code / jump-table words %d (copied where equal, else zero)%s' %
               (len(U), nreq, len(U) - nreq - sum(in_display),
                '; display-only words %d (zero)' % sum(in_display) if a.display_only else ''))
    rep.append('required words by operation: %s' % dict(kinds))
    rep.append('code words copied %d of %d' % (sum(1 for i in range(len(U)) if not required[i] and ops[i]), len(U) - nreq - sum(in_display)))
    rep.append('runs %d, address-map segments %d, .bss anchors %d, constants needed %d (of %d), zero words without an operation %d' % (len(runs), len(segs), len(bss), len(const_words), len(consts), len(zero_ok)))
    rep.append('required words equal to the US program: %d of %d' % (nreq - len(bad), nreq))
    rep.append('image FNV-1a 64 %016x' % img_fnv)
    for e in errors:
        rep.append('ERROR ' + e)
    print('\n'.join(rep))
    if a.report:
        with open(a.report, 'w') as f:
            f.write('\n'.join(rep) + '\n')
            for i in missing:
                f.write('const %08X\n' % (uva + 4 * i))
    if errors:
        sys.exit(1)

    os.makedirs(a.out, exist_ok=True)
    out = os.path.join(a.out, a.name + '.h')
    with open(out, 'w') as f:
        f.write('// Generated by tools/native/pal_recipe.py -- do not edit. The US program image (SLUS_210.50) from %s:\n' % pal_name)
        f.write('// addresses and operations only (include/b3asset/usprogram.h). %s\n' % '; '.join(rep[1:3]))
        f.write('#pragma once\n#include "b3asset/usprogram_recipe.h"\n')
        f.write('namespace b3asset::usprogram::gen_%s {\n' % a.name)
        # the pointers and string ids the runs read, in their order: what a fan translation keeps (usprogram.h links_fnv)
        links = fnv1a64(b''.join(struct.pack('<%dI' % r[2], *P[r[1]:r[1] + r[2]]) for r in runs if r[3]))
        f.write('inline constexpr Input kInput{"%s", %du, 0x%016xull, 0x%016xull};\n' % (pal_name, len(pal_elf), fnv1a64(pal_elf), links))
        f.write('inline constexpr std::uint64_t kImageFnv = 0x%016xull;\n' % img_fnv)
        f.write('inline constexpr Run kRuns[] = {\n')
        for r in runs:   # {US word, PAL word, words, kind, delta}
            f.write('{%du,%du,%du,%d,%d},\n' % (r[0], r[1], r[2], r[3], r[4]))
        f.write('};\ninline constexpr Seg kMap[] = {\n')
        for s in segs:   # {PAL address, US address, bytes}
            f.write('{0x%Xu,0x%Xu,0x%Xu},\n' % (s[0], s[1], s[2]))
        f.write('};\n}  // namespace\n')
    print('wrote', out)
    # the words the made image leaves zero (code and jump tables): the same for every European program (the US
    # program's functions and tables), for native_play's B3NATIVE_PROGRAM_CODE checks (the code-poison run)
    rng = []
    for i in range(len(U)):
        if in_code[i] or in_jtbl[i]:
            if rng and rng[-1][1] == i:
                rng[-1][1] = i + 1
            else:
                rng.append([i, i + 1])
    out2 = os.path.join(a.out, 'code_ranges.h')
    with open(out2, 'w') as f:
        f.write('// Generated by tools/native/pal_recipe.py -- do not edit. The US program\'s code and jump tables (the words\n')
        f.write('// a made image leaves zero): {first US address, end}, from the decomp\'s functions and jtbl_ labels.\n')
        f.write('#pragma once\n#include <cstdint>\nnamespace b3asset::usprogram {\nstruct CodeRange { std::uint32_t begin, end; };\n')
        f.write('inline constexpr CodeRange kCodeRanges[] = {\n')
        for lo, hi in rng:
            f.write('{0x%Xu,0x%Xu},\n' % (uva + 4 * lo, uva + 4 * hi))
        f.write('};\n}  // namespace\n')
    print('wrote', out2, len(rng), 'ranges')


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
# vu0_aot.py -- retail's VU0 microprograms as C++ (vu0 lane, 2026-11-07; after mac1's race profile:
# VU0 micro mode was 43% of host time while driving).
#
# Reads the four VU0 images CGtVu0CodeManager uploads (the decomp's assembly/assets/vu/game_<addr>.textbin.bin: VIF0
# DMA chains with MPG) and writes one C++ function per image: every loaded pair as straight code with its decode done
# here, an entry switch, static gotos for the branches. The semantics are b3asset::Vu1::run's with pair_timing = true,
# op for op (src/b3asset/vu1.cpp; src/native/vu0_aot_rt.h has the pending-state runtime and the rules). Pairs whose
# lower or upper op the interpreter would refuse become a fatal at that pair (none in the four images' reachable code).
#
#   python3 -I tools/native/vu0_aot.py <vu dir> <out.cpp>
#   python3 -I tools/native/vu0_aot.py --elf <SLUS_210.50> <out.cpp>   (no decomp: the images from the game's ELF)
# Either way each image must match tools/native/vu0_aot_images.sha256, or nothing is written (exit 1); both sources
# give the same file. Its output is committed, as the rest of the generated game code: gen/native/vu0/vu0_aot_gen.cpp
# (`make vu0-aot` rewrites it; `make native-bundle` too). It holds the translated programs and each image's hash; no
# copy of the microcode words (the image is matched by its SHA-256 at run time, src/native/vu0_unit.cpp).
import os
import re
import struct
import sys

IMAGES = ["004787D0", "00479610", "0047F6D0", "004839E0"]   # [C docs/vu0-micro.md: CGtVu0CodeManager's four images]


def load_textbin(path, data=None):
    """the VIF0 MPG payloads of a textbin image (a file, or `data`: the DMA chain's bytes from its start) -> (lower[512],
    upper[512], loaded pair count from 0); as VuMicroprogram::load_textbin, with VU0's 512-pair mask"""
    d = data if data is not None else open(path, "rb").read()
    lower, upper, loaded = [0] * 512, [0] * 512, set()
    o = 0
    while o + 16 <= len(d):
        tag = struct.unpack_from("<I", d, o)[0]
        end = min(len(d), o + 16 + (tag & 0xFFFF) * 16)
        idd = (tag >> 28) & 7
        v = o + 8
        while v + 4 <= end:
            code = struct.unpack_from("<I", d, v)[0]
            v += 4
            cmd = (code >> 24) & 0x7F
            if cmd == 0x4A:
                num = ((code >> 16) & 0xFF) or 256
                addr = code & 0xFFFF
                v = (v + 7) & ~7
                for k in range(num):
                    a = (addr + k) & 511
                    lower[a], upper[a] = struct.unpack_from("<II", d, v + 8 * k)
                    loaded.add(a)
                v += 8 * num
            elif cmd in (0, 0x10, 0x11, 0x13) or 1 <= cmd <= 7:
                pass
            else:
                sys.exit("vu0_aot: %s: unexpected VIF code %08X" % (path, code))
        o = o + 16 + (tag & 0xFFFF) * 16
        if idd in (6, 7):
            break
    n = len(loaded)
    if loaded != set(range(n)):
        sys.exit("vu0_aot: %s: the loaded pairs are not 0..%d" % (path, n - 1))
    return lower, upper, n


def elf_bytes_at(elf, va, length):
    """`length` bytes of the 32-bit little-endian ELF at virtual address va (from the PT_LOAD segment holding it)"""
    if elf[:4] != b"\x7fELF" or elf[4] != 1 or elf[5] != 1:
        sys.exit("vu0_aot: not a 32-bit little-endian ELF")
    phoff, = struct.unpack_from("<I", elf, 0x1C)
    phentsize, phnum = struct.unpack_from("<HH", elf, 0x2A)
    for k in range(phnum):
        p_type, p_offset, p_vaddr, _, p_filesz = struct.unpack_from("<5I", elf, phoff + k * phentsize)
        if p_type == 1 and p_vaddr <= va < p_vaddr + p_filesz:
            n = min(length, p_vaddr + p_filesz - va)
            return elf[p_offset + va - p_vaddr:p_offset + va - p_vaddr + n]
    sys.exit("vu0_aot: address %08X is in no loaded segment of the ELF" % va)


def check_hash(img, lower, upper, n):
    import hashlib
    known = {}
    for line in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "vu0_aot_images.sha256")):
        f = line.split()
        if f and not f[0].startswith("#"):
            known[f[0]] = (int(f[1]), f[2])
    words = b"".join(lower[p].to_bytes(4, "little") + upper[p].to_bytes(4, "little") for p in range(n))
    got = (n, hashlib.sha256(words).hexdigest())
    if known.get(img) != got:
        sys.exit("vu0_aot: image %s: %d pairs, sha256 %s; expected %s (tools/native/vu0_aot_images.sha256): not "
                 "retail's SLUS-21050 image" % (img, got[0], got[1], known.get(img)))
    return got[1]


def s11(w):
    v = w & 0x7FF
    return v - 0x800 if v & 0x400 else v


def has(dest, lane):
    return (dest >> (3 - lane)) & 1


def sq4(reg, lanes):
    """vu0fast: SQ / SQI / SQD's dest lanes of VF reg into data memory m as one 16-byte store"""
    return "store4<%du>(m, c.vf[%d]);" % (sum(1 << l for l in lanes), reg)


def wb4(dest, lanes, val):
    """vu0fast: a register's dest lanes written as one 16-byte store (vu0_aot_rt.h store4v); val(l): lane l's value"""
    m = sum(1 << l for l in lanes)
    vals = ", ".join(val(l) if l in lanes else "0u" for l in range(4))
    if dest == "c.acc":   # ACC: the function's local A
        return "A = v4_set(%s);" % vals if m == 15 else "A = v4_blend<%du>(A, v4_set(%s));" % (m, vals)
    return "store4v<%du>(%s, %s);" % (m, dest, vals)


# vu0fast (2026-12-10): clamp elision. retail's VCALLMS entries -- every `vcallms` immediate in the decomp's assembly
# (36 sites; the immediate / 8 is the pair; no vcallmsr, no .word forms): the four images are entered only there by
# retail code. For each image a second form of its program is generated, entered at these pairs only, in which a
# four-lane FMAC skips clamp255 on an operand whose dest lanes are proven finite (exponent below 255) on every path from
# such an entry: clamp255 is the identity there, so the results are the same. Every other entry (a code mod, a path
# never seen) runs the first form, which clamps every operand as before. Finite: a result of an FMAC / OPMULA / OPMSUB
# (hw and ref give Fmax for an overflow), ITOF, ABS, and of MAX / MIN of finite inputs, VF0; a MOVE / MR32 copies its
# source lanes' state; a load, FTOI, MFIR, MFP and every register at an entry are unknown.
KNOWN_ENTRIES = (0, 5, 12, 24, 39, 113, 114, 123, 124, 170, 179, 251, 292, 301, 307, 315, 323, 330, 338, 347, 362, 437,
                 442, 447)
_CUR = {}   # the pair being decoded: its clamp operands ("need") and register effects ("eff"), for _finite_states


class Unsupported(Exception):
    pass


def upper_slot(up):
    """-> (compute lines, writeback lines); compute reads the pre-pair state into u0..u3 (and the flags / CLIP)"""
    udest = (up >> 21) & 0xF
    uft, ufs, ufd = (up >> 16) & 31, (up >> 11) & 31, (up >> 6) & 31
    uop = up & 0x3F
    uop2 = (((up >> 6) & 0x1F) << 2) | (up & 3)
    vf = lambda r, l: "c.vf[%d][%d]" % (r, l)
    acc = lambda l: "v4_lane<%d>(A)" % l   # vu0fast: ACC is the function's local A (a register)

    def fmac(kind, lane, a, b):
        return {0: "fr::add(%s, %s)" % (a, b), 1: "fr::sub(%s, %s)" % (a, b),
                2: "fr::madd(%s, %s, %s)" % (acc(lane), a, b), 3: "fr::msub(%s, %s, %s)" % (acc(lane), a, b),
                4: "fr::max(%s, %s)" % (a, b), 5: "fr::min(%s, %s)" % (a, b), 6: "fr::mul(%s, %s)" % (a, b)}[kind]

    comp, wb = [], []
    lanes = [l for l in range(4) if has(udest, l)]

    def arith(kind, scalar, bc, to_acc):
        # ures[l] for the dest lanes; the others are not written (VF) or keep ACC (all lanes written back = same)
        pre = []
        dest = "ACC" if to_acc else ufd
        if dest != 0 and lanes:
            if kind in (4, 5):   # MAX / MIN: one of the inputs
                b_src = None if scalar else (uft, (lambda l: bc) if bc is not None else (lambda l: l))
                _CUR["eff"].append((dest, lanes, "cond", [(ufs, lambda l: l), b_src]))
            else:
                _CUR["eff"].append((dest, lanes, "fin", None))
        if scalar == "Q":
            pre.append("const std::uint32_t us = rt.qread();")
            sb = "us"
        elif scalar == "I":
            sb = "c.I"
        if kind in (0, 1, 2, 3, 6) and len(lanes) >= 2:
            # vu0lanes (1.4.1): the dest lanes at once (b3fp::vufast4, ps2float_hw.h: each lane bit for bit vufast's)
            name = {0: "add", 1: "sub", 2: "madd", 3: "msub", 6: "mul"}[kind]
            if scalar:
                bexpr, shape = sb, "vs"
            elif bc is not None:
                bexpr, shape = vf(uft, bc), "vs"
            else:
                bexpr, shape = "c.vf[%d]" % uft, "vv"
            mask = sum(1 << l for l in lanes)
            # vu0fast: the operands whose clamp255 the fast form may skip, in the template's order (ACC, a, b)
            need = [("ACC", mask)] if kind in (2, 3) else []
            need.append((ufs, mask))
            need.append((None, 0) if scalar else ((uft, 1 << bc) if bc is not None else (uft, mask)))
            _CUR["need"] = need
            pre.append("const V4 uv = fr4::%s_%s_r<@CL@>(%sc.vf[%d], %s, %du);" % (name, shape, "A, " if kind in (2, 3) else "", ufs, bexpr, mask))
            # vu0fast: the result in a register: ACC kept there, a VF register written as one store, the flags from it
            if to_acc:
                w = ["A = uv;" if mask == 15 else "A = v4_blend<%du>(A, uv);" % mask]
            else:
                w = [] if ufd == 0 else ["store4<%du>(c.vf[%d], uv);" % (mask, ufd)]
            if kind not in (4, 5):
                w.append("rt.push_flags(mac4<%du>(uv));" % mask)
            return pre, w
        else:
            for l in lanes:
                b = sb if scalar else (vf(uft, bc) if bc is not None else vf(uft, l))
                pre.append("const std::uint32_t u%d = %s;" % (l, fmac(kind, l, vf(ufs, l), b)))
        w = [wb4("c.acc" if to_acc else "c.vf[%d]" % ufd, lanes, lambda l: "u%d" % l)] if lanes else []
        if not to_acc and ufd == 0:
            w = []   # VF0 is never written (the flags still are)
        if kind not in (4, 5):
            if lanes:
                w.append("rt.push_flags(%s);" % " | ".join("lane_mac(u%d, %d)" % (l, l) for l in lanes))
            else:
                w.append("rt.push_flags(0);")
        return pre, w

    if uop < 0x3C:
        if uop < 0x1C:
            return arith(uop >> 2, None, uop & 3, False)
        tab = {0x1C: (6, "Q"), 0x1D: (4, "I"), 0x1E: (6, "I"), 0x1F: (5, "I"), 0x20: (0, "Q"), 0x21: (2, "Q"),
               0x22: (0, "I"), 0x23: (2, "I"), 0x24: (1, "Q"), 0x25: (3, "Q"), 0x26: (1, "I"), 0x27: (3, "I"),
               0x28: (0, None), 0x29: (2, None), 0x2A: (6, None), 0x2B: (4, None), 0x2C: (1, None), 0x2D: (3, None),
               0x2F: (5, None)}
        if uop in tab:
            k, s = tab[uop]
            return arith(k, s, None, False)
        if uop == 0x2E:   # OPMSUB fd.xyz = ACC - fs.yzx * ft.zxy; flags over every dest lane (w keeps fd.w)
            a1, a2 = [1, 2, 0], [2, 0, 1]
            if ufd:
                _CUR["eff"].append((ufd, [l for l in lanes if l < 3], "fin", None))
            for l in lanes:
                if l < 3:
                    comp.append("const std::uint32_t u%d = fr::msub(%s, %s, %s);" % (l, acc(l), vf(ufs, a1[l]), vf(uft, a2[l])))
                else:
                    comp.append("const std::uint32_t u3 = %s;" % vf(ufd, 3))
            if ufd and lanes:
                wb.append(wb4("c.vf[%d]" % ufd, lanes, lambda l: "u%d" % l))
            wb.append("rt.push_flags(%s);" % (" | ".join("lane_mac(u%d, %d)" % (l, l) for l in lanes) or "0"))
            return comp, wb
        raise Unsupported("upper op %02X" % uop)
    if uop2 == 0x2F:   # NOP
        return [], []
    if uop2 < 0x10:
        return arith(uop2 >> 2, None, uop2 & 3, True)
    if 0x18 <= uop2 <= 0x1B:
        return arith(6, None, uop2 & 3, True)
    if 0x10 <= uop2 <= 0x17:   # ITOF / FTOI
        fb = [0, 4, 12, 15][uop2 & 3]
        fn = "itof" if uop2 < 0x14 else "ftoi"
        if uft:
            _CUR["eff"].append((uft, lanes, "fin" if fn == "itof" else "unk", None))
        for l in lanes:
            comp.append("const std::uint32_t u%d = %s(%s, %d);" % (l, fn, vf(ufs, l), fb))
        if uft and lanes:
            wb.append(wb4("c.vf[%d]" % uft, lanes, lambda l: "u%d" % l))
        return comp, wb
    if uop2 == 0x1D:   # ABS
        if uft:
            _CUR["eff"].append((uft, lanes, "fin", None))
        for l in lanes:
            comp.append("const std::uint32_t u%d = fr::clamp(%s) & 0x7FFFFFFFu;" % (l, vf(ufs, l)))
        if uft and lanes:
            wb.append(wb4("c.vf[%d]" % uft, lanes, lambda l: "u%d" % l))
        return comp, wb
    if uop2 == 0x1F:   # CLIP
        comp.append("std::uint32_t ucl = 0; { const float aw = b3fp::flt(fr::clamp(%s) & 0x7FFFFFFFu);" % vf(uft, 3))
        for l in range(3):
            comp.append("  { const float x = b3fp::flt(fr::clamp(%s)); if (x > aw) ucl |= %du; if (x < -aw) ucl |= %du; }"
                        % (vf(ufs, l), 1 << (2 * l), 2 << (2 * l)))
        comp.append("}")
        wb.append("rt.push_clip(ucl);")
        return comp, wb
    tab2 = {0x1C: (6, "Q"), 0x1E: (6, "I"), 0x20: (0, "Q"), 0x21: (2, "Q"), 0x22: (0, "I"), 0x23: (2, "I"),
            0x24: (1, "Q"), 0x25: (3, "Q"), 0x26: (1, "I"), 0x27: (3, "I"), 0x28: (0, None), 0x29: (2, None),
            0x2A: (6, None), 0x2C: (1, None), 0x2D: (3, None)}
    if uop2 in tab2:
        k, s = tab2[uop2]
        return arith(k, s, None, True)
    if uop2 == 0x2E:   # OPMULA ACC.xyz = fs.yzx * ft.zxy
        a1, a2 = [1, 2, 0], [2, 0, 1]
        _CUR["eff"].append(("ACC", [l for l in lanes if l < 3], "fin", None))
        for l in lanes:
            if l < 3:
                comp.append("const std::uint32_t u%d = fr::mul(%s, %s);" % (l, vf(ufs, a1[l]), vf(uft, a2[l])))
            else:
                comp.append("const std::uint32_t u3 = %s;" % acc(3))
        if lanes:
            wb.append(wb4("c.acc", lanes, lambda l: "u%d" % l))
        wb.append("rt.push_flags(%s);" % (" | ".join("lane_mac(u%d, %d)" % (l, l) for l in lanes) or "0"))
        return comp, wb
    raise Unsupported("upper op2 %02X" % uop2)


def lower_slot(pc, lo, up):
    """-> (lines run in the lower phase, writeback lines, branch: None or ('cond' | 'always', cond expr, target))"""
    ibit = (up >> 31) & 1
    if ibit:
        return ["c.I = 0x%08Xu;" % lo], [], None
    ltype1 = (lo >> 25) == 0x40
    lop = (lo & 0x3F) if ltype1 else (lo >> 25)
    lop2 = (((lo >> 6) & 0x1F) << 2) | (lo & 3)
    ldest = (lo >> 21) & 0xF
    lit, lis, lid = (lo >> 16) & 31, (lo >> 11) & 31, (lo >> 6) & 31
    lfsf, lftf = (lo >> 21) & 3, (lo >> 23) & 3
    lanes = [l for l in range(4) if has(ldest, l)]
    vf = lambda r, l: "c.vf[%d][%d]" % (r, l)
    vis = lambda r: "c.vi[%d]" % (r & 15)
    run, wb = [], []
    vi_writes = []   # (reg, value expr, eligible) in write order (lvi2 first, then lvi)

    def lres(src_of_lane, reg, copy=None):
        if reg and lanes:   # vu0fast: a MOVE / MR32 copies its source lanes' state (copy = (reg, lane map)), others unknown
            _CUR["eff"].append((reg, lanes, "copy" if copy else "unk", copy))
        for l in lanes:
            run.append("const std::uint32_t l%d = %s;" % (l, src_of_lane(l)))
        if reg and lanes:
            wb.append(wb4("c.vf[%d]" % reg, lanes, lambda l: "l%d" % l))

    def lvi(reg, expr, eligible=True):
        run.append("const std::uint16_t lv = static_cast<std::uint16_t>(%s);" % expr)
        vi_writes.append((reg, "lv", eligible))

    def lvi2(reg, expr):
        run.append("const std::uint16_t lv2 = static_cast<std::uint16_t>(%s);" % expr)
        vi_writes.insert(0, (reg, "lv2", True))

    branch = None
    if ltype1:
        if lop < 0x3C:
            if lop == 0x30:
                lvi(lid, "%s + %s" % (vis(lis), vis(lit)))
            elif lop == 0x31:
                lvi(lid, "%s - %s" % (vis(lis), vis(lit)))
            elif lop == 0x32:
                imm = (lo >> 6) & 31
                if imm & 16:
                    imm -= 32
                lvi(lit, "%s + (%d)" % (vis(lis), imm))
            elif lop == 0x34:
                lvi(lid, "%s & %s" % (vis(lis), vis(lit)))
            elif lop == 0x35:
                lvi(lid, "%s | %s" % (vis(lis), vis(lit)))
            else:
                raise Unsupported("lower op1 %02X" % lop)
        else:
            if lop2 == 0x30:     # MOVE (lower NOP: no dest lanes)
                lres(lambda l: vf(lis, l), lit, (lis, lambda l: l))
            elif lop2 == 0x31:   # MR32
                lres(lambda l: vf(lis, (l + 1) & 3), lit, (lis, lambda l: (l + 1) & 3))
            elif lop2 == 0x34:   # LQI
                run.append("const std::uint32_t* m = rt.qw(%s);" % vis(lis))
                lres(lambda l: "m[%d]" % l, lit)
                lvi2(lis, "%s + 1" % vis(lis))
            elif lop2 == 0x36:   # LQD
                run.append("const std::uint16_t la = static_cast<std::uint16_t>(%s - 1);" % vis(lis))
                run.append("const std::uint32_t* m = rt.qw(la);")
                lres(lambda l: "m[%d]" % l, lit)
                lvi2(lis, "la")
            elif lop2 == 0x35:   # SQI
                if lanes:
                    run.append("{ std::uint32_t* m = rt.qw(%s); %s }" % (vis(lit), sq4(lis, lanes)))
                lvi2(lit, "%s + 1" % vis(lit))
            elif lop2 == 0x37:   # SQD
                run.append("const std::uint16_t la = static_cast<std::uint16_t>(%s - 1);" % vis(lit))
                if lanes:
                    run.append("{ std::uint32_t* m = rt.qw(la); %s }" % sq4(lis, lanes))
                lvi2(lit, "la")
            elif lop2 in (0x38, 0x39, 0x3A):   # DIV, SQRT, RSQRT
                run.append("{ const std::uint32_t n = %s, d = %s; std::uint32_t st = 0; if (rt.qp) rt.commit_q();" % (vf(lis, lfsf), vf(lit, lftf)))
                if lop2 == 0x38:
                    run.append("  rt.qn = fr::vu_div(n, d); if ((fr::clamp(d) & 0x7FFFFFFFu) == 0) st = (fr::clamp(n) & 0x7FFFFFFFu) ? 0x20u : 0x10u;")
                elif lop2 == 0x39:
                    run.append("  (void)n; rt.qn = fr::vu_sqrt(d); if ((d & 0x80000000u) && (d & 0x7FFFFFFFu)) st = 0x10u;")
                else:
                    run.append("  rt.qn = fr::vu_rsqrt(n, d); if ((fr::clamp(d) & 0x7FFFFFFFu) == 0) st = 0x20u; else if (d & 0x80000000u) st = 0x10u;")
                run.append("  rt.qs = st; rt.qp = true; rt.qr = rt.now + %d; }" % (13 if lop2 == 0x3A else 7))
            elif lop2 == 0x3B:   # WAITQ
                run.append("if (rt.qp) rt.commit_q();")
            elif lop2 == 0x3C:   # MTIR
                lvi(lit, vf(lis, lfsf))
            elif lop2 == 0x3D:   # MFIR
                lres(lambda l: "static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(%s)))" % vis(lis), lit)
            elif lop2 == 0x3E:   # ILWR: the last dest lane's word
                if lanes:
                    run.append("const std::uint32_t* m = rt.qw(%s);" % vis(lis))
                    lvi(lit, "m[%d]" % lanes[-1])
            elif lop2 == 0x3F:   # ISWR
                if lanes:
                    run.append("{ std::uint32_t* m = rt.qw(%s); %s }" % (vis(lis), " ".join("m[%d] = %s;" % (l, vis(lit)) for l in lanes)))
            elif lop2 == 0x64:   # MFP
                run.append("if (rt.pp) ++c.stats.p_read_pending;")
                lres(lambda l: "c.P", lit)
            elif lop2 == 0x7B:   # WAITP
                pass
            elif lop2 in (0x78, 0x79, 0x7A):   # ESQRT, ERSQRT, ERCPR
                x = vf(lis, lfsf)
                expr, lat = {0x78: ("fr::vu_sqrt(%s)" % x, 12), 0x79: ("fr::vu_rsqrt(0x3F800000u, %s)" % x, 18),
                             0x7A: ("fr::vu_div(0x3F800000u, %s)" % x, 12)}[lop2]
                run.append("rt.pn = %s; rt.pr = rt.now + %d; rt.pp = true;" % (expr, lat))
            else:
                raise Unsupported("lower op2 %02X" % lop2)   # XTOP / XITOP / XGKICK are VU1's
    else:
        if lop == 0x00:   # LQ
            run.append("const std::uint32_t* m = rt.qw(static_cast<std::uint32_t>(%s + (%d)));" % (vis(lis), s11(lo)))
            lres(lambda l: "m[%d]" % l, lit)
        elif lop == 0x01:   # SQ
            if lanes:
                run.append("{ std::uint32_t* m = rt.qw(static_cast<std::uint32_t>(%s + (%d))); %s }" % (
                    vis(lit), s11(lo), sq4(lis, lanes)))
        elif lop == 0x04:   # ILW
            if lanes:
                run.append("const std::uint32_t* m = rt.qw(static_cast<std::uint32_t>(%s + (%d)));" % (vis(lis), s11(lo)))
                lvi(lit, "m[%d]" % lanes[-1])
        elif lop == 0x05:   # ISW
            if lanes:
                run.append("{ std::uint32_t* m = rt.qw(static_cast<std::uint32_t>(%s + (%d))); %s }" % (
                    vis(lis), s11(lo), " ".join("m[%d] = %s;" % (l, vis(lit)) for l in lanes)))
        elif lop in (0x08, 0x09):   # IADDIU, ISUBIU
            imm = ((lo >> 10) & 0x7800) | (lo & 0x7FF)
            lvi(lit, "%s %s %du" % (vis(lis), "+" if lop == 0x08 else "-", imm))
        elif lop == 0x10:
            lvi(1, "c.clip == 0x%06Xu" % (lo & 0xFFFFFF), False)
        elif lop == 0x11:
            run.append("c.clip = 0x%06Xu; rt.clear_clip();" % (lo & 0xFFFFFF))
        elif lop == 0x12:
            lvi(1, "(c.clip & 0x%06Xu) != 0" % (lo & 0xFFFFFF), False)
        elif lop == 0x13:
            lvi(1, "((c.clip | 0x%06Xu) & 0xFFFFFFu) == 0xFFFFFFu" % (lo & 0xFFFFFF), False)
        elif 0x14 <= lop <= 0x17:
            imm = ((lo >> 10) & 0x800) | (lo & 0x7FF)
            if lop == 0x15:
                run.append("c.status = (c.status & 0x3Fu) | 0x%Xu;" % (imm & 0xFC0))
            else:
                run.append("rt.flag_read(fb);")
                e = {0x14: "c.status == 0x%Xu", 0x16: "c.status & 0x%Xu", 0x17: "c.status | 0x%Xu"}[lop] % imm
                lvi(lit, e, False)
        elif lop in (0x18, 0x1A, 0x1B):
            run.append("rt.flag_read(fb);")
            e = {0x18: "c.mac == %s", 0x1A: "c.mac & %s", 0x1B: "c.mac | %s"}[lop] % vis(lis)
            lvi(lit, e, False)
        elif lop == 0x1C:
            lvi(lit, "c.clip & 0xFFFu", False)
        elif lop in (0x20, 0x21):   # B, BAL
            branch = ("always", None, (pc + 1 + s11(lo)) & 511)
            if lop == 0x21:
                lvi(lit, "%du" % ((pc + 2) & 0xFFFF))
        elif lop in (0x28, 0x29):   # IBEQ, IBNE
            run.append("taken = (rt.branch_vi(%d, bp) == rt.branch_vi(%d, bp)) == %s;" % (lit, lis, "true" if lop == 0x28 else "false"))
            branch = ("cond", "lc", (pc + 1 + s11(lo)) & 511)
        elif lop in (0x2C, 0x2D, 0x2E, 0x2F):
            rel = {0x2C: "< 0", 0x2D: "> 0", 0x2E: "<= 0", 0x2F: ">= 0"}[lop]
            run.append("taken = static_cast<std::int16_t>(rt.branch_vi(%d, bp)) %s;" % (lis, rel))
            branch = ("cond", "lc", (pc + 1 + s11(lo)) & 511)
        else:
            raise Unsupported("lower op0 %02X" % lop)   # JR / JALR: none in the four images
    # order: the lower VF result, then the VI writes (lvi2, lvi); the upper result follows in gen_image
    vf_wb = wb
    vi_wb = ["rt.write_vi(%d, %s, %s);" % (reg, val, "true" if el else "false") for reg, val, el in vi_writes]
    return run, vf_wb + vi_wb, branch


# vu0flags (1.4.1, issue #15: VU0 micro mode is ~25% of the game thread on a slow CPU, much of it the flags and the
# per-pair commit): what each pair needs at run time, decided here from the program's control flow, so the generated
# code does only that. The results are the interpreter's: the census of the four images (and of the EE code) found
#   - no STATUS reader: no FSEQ / FSAND / FSOR / FSSET in any image, no EE cfc2 of vi16 (or vi17 / vi18), so STATUS's
#     flag bits (Z S U O and their sticky copies) are not kept up by pushes nobody can observe;
#   - MAC read by FMEQ / FMAND / FMOR at 50 pairs in all (811 pushes): a push is kept when it can be the MAC such a read
#     sees (the newest push at least 4 pairs before it on some path) or the last push before the launch ends (the
#     settled MAC crosses launches: exact);
#   - no CLIP in any image: no CLIP slot check in the commit.
# The commit at a pair checks the flag slot only where a kept push can be exactly 4 pairs back on some path, Q / P only
# in an image that has DIV / SQRT / RSQRT / EFU ops. A VI write keeps its history entry (Rt::branch_vi) only where a
# conditional branch can follow within 4 pairs; elsewhere it is a plain register write.
def _cfg(n, branches, ebits, fatal):
    """successors of each pair as executed, over-approximated (a safe superset): the pair after a branch's delay slot is
    the target, or the next pair (taken not, or this pair reached by a jump / as an entry, when the pending branch is
    not this one's); the pair after an E-bit pair is the launch's last (END = -1); a fatal pair has none"""
    succ = {}
    for p in range(n):
        if p in fatal:
            succ[p] = []
        elif p > 0 and ebits.get(p - 1):
            succ[p] = [-1]
        elif p > 0 and branches.get(p - 1):
            succ[p] = [branches[p - 1][2], p + 1]
        else:
            succ[p] = [p + 1]
        succ[p] = [q if q == -1 or q < n else -1 for q in succ[p]]
    return succ


def _live_pushes(n, succ, push, mac_read):
    """the pushes whose MAC can be observed: as the newest push at least 4 pairs before a MAC read on some path, or as
    the last push before the launch ends (the settled MAC)"""
    live = set()
    for q in range(n):
        if not push.get(q):
            continue
        # a state on arriving at pc (before it runs): s = pairs since q (capped at 4), b = pairs since the first later
        # push (-1: none); q is the MAC a read at pc sees when s >= 4 and b < 4 (a later push is visible from b == 4)
        stack = [(x, 1, -1) for x in succ.get(q, [])]
        seen = set()
        found = False
        while stack and not found:
            pc, s, b = stack.pop()
            if (pc, s, b) in seen:
                continue
            seen.add((pc, s, b))
            if pc == -1:
                found = b == -1
                continue
            if mac_read.get(pc) and s >= 4 and b < 4:
                found = True
                continue
            nb = b + 1 if b >= 0 else (1 if push.get(pc) else -1)
            if nb >= 4:
                continue   # from the next pair on a later push is the visible one: q is gone
            for x in succ.get(pc, []):
                stack.append((x, min(s + 1, 4), nb))
        if found:
            live.add(q)
    return live


def _reach_exact(start, succ, k):
    """the pcs reached from `start` in exactly k pairs"""
    cur = {start}
    for _ in range(k):
        nxt = set()
        for p in cur:
            if p == -1:
                continue
            nxt.update(succ.get(p, []))
        cur = nxt
    return cur


_VF_REF = re.compile(r"c\.vf\[(\d+)\]")
_VI_REF = re.compile(r"c\.vi\[(\d+)\]|rt\.(?:write_vi|set_vi|branch_vi)\((\d+)")
_VF_SET = re.compile(r"store4v?<\d+u>\(c\.vf\[(\d+)\]|c\.vf\[(\d+)\]\[\d\] =(?!=)")
_VI_SET = re.compile(r"rt\.(?:write_vi|set_vi)\((\d+)|c\.vi\[(\d+)\] =(?!=)")


def _reg_masks(n, succ, dec):
    """vu0fast: per entry pair, the VF / VI registers any pair reachable from it names (read or written; the control flow
    over-approximated as for the flags), and of those the ones a pair writes -> [(vf named, vf written, vi named, vi
    written)]. Vu0Unit copies the named ones into the program's core and the written ones back (a register no reachable
    pair names keeps its value in the EE's file, one none writes keeps it too: the same as a copy in and out)."""
    named = {}
    for p in range(n):
        d = dec[p]
        m4 = [0, 0, 0, 0]
        if isinstance(d, tuple):
            for line in d[0] + d[1] + d[2] + d[3]:
                for m in _VF_REF.finditer(line):
                    m4[0] |= 1 << int(m.group(1))
                for m in _VF_SET.finditer(line):
                    m4[1] |= 1 << int(m.group(1) or m.group(2))
                for m in _VI_REF.finditer(line):
                    m4[2] |= 1 << (int(m.group(1) or m.group(2)) & 15)
                for m in _VI_SET.finditer(line):
                    m4[3] |= 1 << (int(m.group(1) or m.group(2)) & 15)
        named[p] = m4
    out = []
    for e in range(n):
        seen, stack = set(), [e]
        acc = [0, 0, 0, 0]
        while stack:
            p = stack.pop()
            if p == -1 or p in seen:
                continue
            seen.add(p)
            acc = [x | y for x, y in zip(acc, named[p])]
            stack.extend(succ.get(p, []))
        if acc[1] & ~acc[0] or acc[3] & ~acc[2]:
            sys.exit("vu0_aot: a written register not named (the register masks' patterns)")
        out.append(tuple(acc))
    return out


_NOW_CALLS = re.compile(r"rt\.(commit_flags|commit_clip|commit_q_due|commit_p_due|finish)\(\)")
_NOW_ARGS = re.compile(r"rt\.(push_flags|push_clip|write_vi|branch_vi)\(")


def nowify(line):
    """vu0fast: the pair count is the function's local `now` (vu0_aot_rt.h), passed to the runtime calls that use it"""
    line = _NOW_CALLS.sub(r"rt.\1(now)", line)
    line = _NOW_ARGS.sub(r"rt.\1(now, ", line)
    return line.replace("rt.now", "now")


def _finite_states(n, succ, effs, entries):
    """vu0fast: per pair, the lanes known finite on arriving there from any of `entries` (a must-analysis over the
    over-approximated control flow): {reg: 4-bit lane mask}, reg a VF number or "ACC"; None for a pair no entry reaches"""
    regs = list(range(32)) + ["ACC"]
    unknown = {r: (0xF if r == 0 else 0) for r in regs}

    def transfer(st, eff):
        out = dict(st)
        for part in eff:   # the lower slot's effects, then the upper's (the upper wins a register both write)
            for dest, lanes, kind, src in part:
                for l in lanes:
                    if kind == "fin":
                        ok = True
                    elif kind == "unk":
                        ok = False
                    elif kind == "copy":
                        ok = bool((st[src[0]] >> src[1](l)) & 1)
                    else:   # cond: every input lane finite (None: Q / I, unknown)
                        ok = all(x is not None and (st[x[0]] >> x[1](l)) & 1 for x in src)
                    out[dest] = (out[dest] | (1 << l)) if ok else (out[dest] & ~(1 << l))
        out[0] = 0xF
        return out

    state = {}
    work = []
    for e in entries:
        state[e] = dict(unknown)
        work.append(e)
    while work:
        p = work.pop()
        out = transfer(state[p], effs[p])
        for q in succ.get(p, []):
            if q == -1:
                continue
            if q not in state:
                state[q] = dict(out)
                if q in entries:
                    state[q] = {r: state[q][r] & unknown[r] for r in regs}
                work.append(q)
            else:
                new = {r: state[q][r] & out[r] for r in regs}
                if new != state[q]:
                    state[q] = new
                    work.append(q)
    return state


def gen_image(name, lower, upper, n):
    out = []
    W = lambda x: out.append(nowify(x))
    # first pass: decode every pair
    dec, branches, ebits = {}, {}, {}
    effs, needs = {}, {}
    for p in range(n):
        lo, up = lower[p], upper[p]
        try:
            _CUR.clear()
            _CUR["eff"] = []
            uc, uw = upper_slot(up)
            up_eff, need = _CUR["eff"], _CUR.get("need")
            _CUR.clear()
            _CUR["eff"] = []
            lr, lw, br = lower_slot(p, lo, up)
            effs[p] = ([] if (up >> 31) & 1 else _CUR["eff"], up_eff)   # (an I-bit pair's lower is the I literal)
            needs[p] = need
        except Unsupported as ex:
            dec[p] = ex
            effs[p] = ([], [])
            needs[p] = None
            branches[p] = None
            ebits[p] = 0
            continue
        dec[p] = (uc, uw, lr, lw, br)
        branches[p] = br
        ebits[p] = (up >> 30) & 1
    succ = _cfg(n, branches, ebits, {p for p, d in dec.items() if not isinstance(d, tuple)})
    push = {p: isinstance(d, tuple) and any("rt.push_flags" in x for x in d[1]) for p, d in dec.items()}
    mac_read = {p: isinstance(d, tuple) and any("c.mac" in x for x in d[2]) for p, d in dec.items()}
    # (Fable) the census as a rule: an image that reads STATUS (FSEQ / FSAND / FSOR / FSSET: its Z S U O bits and their
    # sticky copies come from every push) keeps every push, so STATUS stays the interpreter's there
    status_read = any(isinstance(d, tuple) and any("c.status" in x for x in d[2]) for d in dec.values())
    live = {q for q, v in push.items() if v} if status_read else _live_pushes(n, succ, push, mac_read)
    flag_slot = set()   # pairs whose commit can find a kept push in its slot
    for q in live:
        flag_slot |= _reach_exact(q, succ, 4)
    has_q = any(isinstance(d, tuple) and any("rt.qn" in x for x in d[2]) for d in dec.values())
    has_p = any(isinstance(d, tuple) and any("rt.pn" in x for x in d[2]) for d in dec.values())
    has_clip = any(isinstance(d, tuple) and any("rt.push_clip" in x or "c.clip" in x for x in d[1] + d[2]) for d in dec.values())
    cond = {p for p, b in branches.items() if b and b[0] == "cond"}   # the branch pairs (they read VI at their own pair)
    vi_hist = set()   # pairs whose VI writes keep their history entry: a conditional branch within 4 pairs after
    for p in range(n):
        for k in range(1, 5):
            if _reach_exact(p, succ, k) & cond:
                vi_hist.add(p)
                break
    masks = _reg_masks(n, succ, dec)
    W("const RegMask kMasks_%s[%d] = {%s};" % (name, n, ", ".join("{0x%08Xu, 0x%08Xu, 0x%04Xu, 0x%04Xu}" % m for m in masks)))
    entries = [e for e in KNOWN_ENTRIES if e < n]
    fin = _finite_states(n, succ, effs, set(entries))
    skipped = [0]

    def clamp_args(p):
        """vu0fast: the template arguments of pair p's four-lane FMAC in the fast form (true: clamp that operand)"""
        st = fin.get(p)
        out = []
        for reg, lm in needs[p]:
            ok = st is not None and reg is not None and (st[reg] & lm) == lm
            skipped[0] += ok
            out.append("false" if ok else "true")
        return ", ".join(out)

    def emit(form):   # form "safe": every entry, every clamp; "fast": the known entries, the proven clamps skipped
        fast = form == "fast"
        W("bool run_%s_%s(Core& c, std::uint32_t* data, std::uint32_t entry) {" % (name, form))
        W("    Rt rt(c, data);")
        W("    std::uint64_t now = 0;")
        W("    V4 A = fr4::v4_load(c.acc);   // vu0fast: ACC in a local (a register) for the launch")
        W("    const std::uint64_t fb = rt.flag_commits; (void)fb;")
        W("    bool bp = false, ending = false;")
        W("    (void)bp; (void)ending;")
        W("    switch (entry & 511u) {")
        for p in (entries if fast else range(n)):
            W("    case %d: goto P%d;" % (p, p))
        W("    default: return false;")
        W("    }")
        for p in range(n):
            W(("P%d: __attribute__((unused)); {" if fast else "P%d: {") % p)   # (the fast form: a pair no retail entry reaches is never jumped to)
            d = dec[p]
            if not isinstance(d, tuple):
                W('    b3host::fatal("vu0 aot: %s pair %d: %s (the interpreter refuses it too)");' % (name, p, d))
                W("}")
                continue
            uc, uw, lr, lw, br = d
            uc = [x.replace("<@CL@>", "<%s>" % clamp_args(p) if fast and needs[p] else "") for x in uc]
            if push[p] and p not in live:
                uw = [x for x in uw if "rt.push_flags" not in x]   # a push nobody can observe (see above)
            if p not in vi_hist:
                lw = [x.replace("rt.write_vi(", "rt.set_vi(") for x in lw]
            parts = []
            if p in flag_slot:
                parts.append("rt.commit_flags();")
            if has_clip:
                parts.append("rt.commit_clip();")
            if has_q and (status_read or any("rt.qread()" in x for x in uc)):
                # vu0fast: a due Q is committed where it is read (the Q-form FMACs) instead of at every pair. The same: Q is
                # read only there, a DIV / SQRT / RSQRT and WAITQ commit a pending one themselves, the launch's end commits
                # it, and its STATUS bits (D / I and their sticky copies) are not read inside a launch (no FSxxx: else the
                # per-pair commit stays, status_read)
                parts.append("rt.commit_q_due();")
            if has_p:
                parts.append("rt.commit_p_due();")
            for x in parts:
                W("    " + x)
            if br and br[0] == "cond":
                W("    bool taken = false;")
            for l in uc:
                W("    " + l)
            if lr or lw:
                W("    {")
                for l in lr:
                    W("        " + l)
                for l in lw:
                    W("        " + l)
                W("    }")
            for l in uw:
                W("    " + l)
            W("    ++rt.now;")
            # epilogue (Vu1::run's tail)
            nxt = (p + 1) & 511
            prev = branches.get(p - 1) if p > 0 else None
            if p > 0 and ebits.get(p - 1):
                tgt = ("bp ? %du : %du" % (prev[2], nxt)) if prev else ("%du" % nxt)
                W("    if (ending) { c.tpc = %s; fr4::v4_store(c.acc, A); rt.finish(); return true; }" % tgt)
            if ebits[p]:
                W("    ending = true;")
            if prev:
                W("    if (bp) { bp = false; if (rt.now > kMaxPairs) cycle_limit(); goto P%d; }" % prev[2])
            if br:
                if br[0] == "always":
                    W("    bp = true;")
                else:
                    W("    bp = taken;")
            if nxt >= n:
                W('    b3host::fatal("vu0 aot: %s ran past its last pair");' % name)
            W("}")
        W("}")

    emit("safe")
    emit("fast")
    W("bool run_%s(Core& c, std::uint32_t* data, std::uint32_t entry) {   // vu0fast: retail's entries run the fast form" % name)
    W("    switch (entry & 511u) {")
    for e in entries:
        W("    case %d:" % e)
    W("        return run_%s_fast(c, data, entry);" % name)
    W("    default:")
    W("        return run_%s_safe(c, data, entry);" % name)
    W("    }")
    W("}")
    stats = "// %s: %d pairs, %d flag pushes (%d kept%s), flag-slot commits at %d pairs, VI history at %d pairs; fast form: %d entries, %d operand clamps skipped" % (
        name, n, sum(1 for v in push.values() if v), len(live), ": it reads STATUS, all kept" if status_read else "",
        len(flag_slot), len(vi_hist), len(entries), skipped[0])
    return stats + "\n" + "\n".join(out)


_CFC2_FLAGS = re.compile(r"cfc2(?:\.n?i)?\s+[^,\n]+,\s*\$vi(1[678])\b")


def ee_flag_reads(root):
    """vu0flags (Fable): every EE-side read of VU0's STATUS / MAC / CLIP (cfc2 from $vi16 / $vi17 / $vi18) in the decomp's
    assembly and C sources under `root` -- all functions, not only the ones a run reaches. -> ["file:line: text"]"""
    found = []
    for sub in ("assembly/asm", "src", "include"):
        top = os.path.join(root, sub)
        for d, _, files in os.walk(top):
            for f in files:
                if not f.endswith((".s", ".c", ".cpp", ".h", ".inc")):
                    continue
                path = os.path.join(d, f)
                try:
                    with open(path, encoding="utf-8", errors="replace") as h:
                        for k, line in enumerate(h, 1):
                            if "cfc2" in line and _CFC2_FLAGS.search(line):
                                found.append("%s:%d: %s" % (os.path.relpath(path, root), k, line.strip()))
                except OSError:
                    pass
    return found


def main():
    args = sys.argv[1:]
    elf = None
    if len(args) == 3 and args[0] == "--elf":
        elf = open(args[1], "rb").read()
        args = args[1:]
    if len(args) != 2:
        sys.exit("usage: vu0_aot.py <vu dir> <out.cpp>   |   vu0_aot.py --elf <SLUS_210.50> <out.cpp>")
    vu_dir, out_path = args[0], args[1]
    if elf is None:   # vu0flags: the census the dropped flag pushes rest on (from the decomp's sources: <root>/assembly/assets/vu)
        root = os.path.abspath(os.path.join(vu_dir, "..", "..", ".."))
        reads = ee_flag_reads(root)
        if reads:
            sys.exit("vu0_aot: EE code reads VU0's flags (cfc2 from $vi16 / $vi17 / $vi18), which the generated programs no longer "
                     "keep up; nothing written:\n  " + "\n  ".join(reads[:20]))
    parts = ["// GENERATED by tools/native/vu0_aot.py from retail's four VU0 images (tools/native/vu0_aot_images.sha256);",
             "// do not edit. Regenerate: make vu0-aot (from the decomp snapshot, or VU0_AOT_ELF=<SLUS_210.50>).",
             '#include "vu0_aot_rt.h"', "", "namespace b3native::vu0aot {", "namespace {",
             "constexpr std::uint64_t kMaxPairs = 4096u * 64u;   // Vu0Unit::call's limit",
             '[[noreturn]] void cycle_limit() { b3host::fatal("vu0 aot: cycle limit"); }']
    table = []
    for img in IMAGES:
        if elf is not None:   # the DMA chain at the image's address; load_textbin stops at its END / RET tag
            lower, upper, n = load_textbin(None, elf_bytes_at(elf, int(img, 16), 0x10000))
        else:
            lower, upper, n = load_textbin(os.path.join(vu_dir, "game_%s.textbin.bin" % img))
        digest = check_hash(img, lower, upper, n)
        parts.append(gen_image(img, lower, upper, n))
        table.append('{"%s", %du, "%s", run_%s, kMasks_%s, run_%s_safe}' % (img, n, digest, img, img, img))
    parts.append("const Image kImages[] = {%s};" % ", ".join(table))
    parts.append("}  // namespace")
    parts.append("const Image* images(unsigned* n) { *n = %d; return kImages; }" % len(table))
    parts.append("}  // namespace b3native::vu0aot")
    text = "\n".join(parts) + "\n"
    tmp = out_path + ".tmp"
    with open(tmp, "w") as f:
        f.write(text)
    os.replace(tmp, out_path)


if __name__ == "__main__":
    main()

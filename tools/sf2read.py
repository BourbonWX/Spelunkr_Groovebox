#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A small SoundFont 2 reader (tools/gen_gm_samples.py): the presets, their instruments' zones resolved to what one
note at one velocity plays (sample, key range, root, tuning, loop, attenuation, the volume envelope)."""
import struct
from pathlib import Path

import numpy as np

# generator numbers (SoundFont 2.04, 8.1.2)
G_START_OFS, G_END_OFS, G_LSTART_OFS, G_LEND_OFS = 0, 1, 2, 3
G_START_COARSE, G_END_COARSE = 4, 12
G_PAN = 17
G_ATK, G_HOLD, G_DEC, G_SUS, G_REL = 34, 35, 36, 37, 38
G_INST, G_KEYRANGE, G_VELRANGE = 41, 43, 44
G_LSTART_COARSE, G_LEND_COARSE = 45, 50
G_ATTEN, G_COARSE, G_FINE, G_SAMPLE, G_MODES, G_ROOT = 48, 51, 52, 53, 54, 58
G_FILTER_FC = 8


def _chunks(b, off, end):
    while off + 8 <= end:
        cid, n = b[off:off + 4].decode("latin1"), struct.unpack_from("<I", b, off + 4)[0]
        yield cid, off + 8, n
        off += 8 + n + (n & 1)


class SF2:
    def __init__(self, path):
        b = Path(path).read_bytes()
        assert b[:4] == b"RIFF" and b[8:12] == b"sfbk"
        self.ck = {}
        for cid, o, n in _chunks(b, 12, len(b)):
            if cid == "LIST":
                for c2, o2, n2 in _chunks(b, o + 4, o + n):
                    self.ck[c2] = b[o2:o2 + n2]
        self.smpl = np.frombuffer(self.ck["smpl"], "<i2")
        self.phdr = [struct.unpack_from("<20sHHHIII", self.ck["phdr"], i) for i in range(0, len(self.ck["phdr"]), 38)]
        self.pbag = [struct.unpack_from("<HH", self.ck["pbag"], i) for i in range(0, len(self.ck["pbag"]), 4)]
        self.pgen = [struct.unpack_from("<Hh", self.ck["pgen"], i) for i in range(0, len(self.ck["pgen"]), 4)]
        self.inst = [struct.unpack_from("<20sH", self.ck["inst"], i) for i in range(0, len(self.ck["inst"]), 22)]
        self.ibag = [struct.unpack_from("<HH", self.ck["ibag"], i) for i in range(0, len(self.ck["ibag"]), 4)]
        self.igen = [struct.unpack_from("<Hh", self.ck["igen"], i) for i in range(0, len(self.ck["igen"]), 4)]
        self.shdr = [struct.unpack_from("<20sIIIIIBbHH", self.ck["shdr"], i) for i in range(0, len(self.ck["shdr"]), 46)]
        self.genraw = {}

    @staticmethod
    def name(raw):
        return raw.split(b"\0")[0].decode("latin1").strip()

    def presets(self):
        """(bank, program) -> preset index"""
        return {(h[2], h[1]): i for i, h in enumerate(self.phdr[:-1])}

    def _zones(self, bags, gens, a, b, gen_key):
        """the zones of bags a..b-1: [dict gen -> raw value], a global zone (no gen_key) first if there is one"""
        out, glob = [], {}
        for k in range(a, b):
            g = {}
            for j in range(bags[k][0], bags[k + 1][0]):
                op, v = gens[j]
                g[op] = v
            if gen_key not in g:
                if k == a:
                    glob = g
                continue
            out.append(g)
        return glob, out

    @staticmethod
    def _range(g, op):
        if op not in g:
            return 0, 127
        v = g[op] & 0xFFFF
        return v & 255, v >> 8

    def notes(self, bank, prog, vel=100):
        """what each key 0..127 plays at velocity vel: a list of zone dicts (left or mono samples only), each with
        lo, hi (filled in later by the caller), sample (shdr index), root (MIDI, float: tuning in), ls, le, start,
        end (sample frames into smpl), loop (bool), atten (dB), env (atk, hold, dec, sus dB, rel seconds), rate"""
        pi = self.presets()[(bank, prog)]
        pa, pb = self.phdr[pi][3], self.phdr[pi + 1][3]
        pglob, pz = self._zones(self.pbag, self.pgen, pa, pb, G_INST)
        keymap = [None] * 128
        for pzone in pz:
            plo, phi = self._range(pzone, G_KEYRANGE)
            pvlo, pvhi = self._range(pzone, G_VELRANGE)
            if not pvlo <= vel <= pvhi:
                continue
            ii = pzone[G_INST]
            ia, ib = self.inst[ii][1], self.inst[ii + 1][1]
            iglob, iz = self._zones(self.ibag, self.igen, ia, ib, G_SAMPLE)
            for izone in iz:
                g = dict(iglob)
                g.update(izone)
                lo, hi = self._range(g, G_KEYRANGE)
                vlo, vhi = self._range(g, G_VELRANGE)
                if not vlo <= vel <= vhi:
                    continue
                sh = self.shdr[g[G_SAMPLE]]
                stype = sh[9]
                if stype & 2 and not stype & 1:     # a right channel: its left partner plays
                    continue
                # preset-level generators add to the instrument's (relative ones)
                add = dict(pglob)
                add.update(pzone)
                z = self._resolve(g, add, sh)
                z["sample"] = g[G_SAMPLE]
                z["inst"] = self.name(self.inst[ii][0])
                for k in range(max(lo, plo), min(hi, phi) + 1):
                    if keymap[k] is None:
                        keymap[k] = z
        return keymap

    def _resolve(self, g, add, sh):
        def gv(op, d=0):
            return g.get(op, d) + (add.get(op, 0) if op not in (G_KEYRANGE, G_VELRANGE, G_SAMPLE, G_MODES, G_ROOT, G_INST)
                                   else 0)
        _, start, end, ls, le, rate, opitch, pcorr, _, _ = sh
        start += gv(G_START_OFS) + 32768 * gv(G_START_COARSE)
        end += gv(G_END_OFS) + 32768 * gv(G_END_COARSE)
        ls += gv(G_LSTART_OFS) + 32768 * gv(G_LSTART_COARSE)
        le += gv(G_LEND_OFS) + 32768 * gv(G_LEND_COARSE)
        root = g.get(G_ROOT, -1)
        root = opitch if root < 0 or root > 127 else root
        if root > 127:
            root = 60
        tune = gv(G_COARSE) + gv(G_FINE) / 100.0 + pcorr / 100.0
        tc = lambda op, d: 2.0 ** (gv(op, d) / 1200.0)  # noqa: E731 (timecents -> seconds)
        return dict(start=start, end=end, ls=ls, le=le, rate=rate, root=root - tune,
                    loop=(g.get(G_MODES, 0) & 1) == 1, atten=gv(G_ATTEN) / 10.0 * 0.4,   # (cB; FluidSynth's 0.4)
                    env=(tc(G_ATK, -12000), tc(G_HOLD, -12000), tc(G_DEC, -12000), gv(G_SUS) / 10.0,
                         tc(G_REL, -12000)),
                    fc=g.get(G_FILTER_FC, 13500) + add.get(G_FILTER_FC, 0))

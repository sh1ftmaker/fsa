#!/usr/bin/env python3
"""GameCube-side input streams for harness.py: each is f(frame, state, last_key_word) ->
(record words or None, GBA keys). Record words are GBA-side (JOY_RECV) values."""
import sys

def header(kind, sel=0, b0=0, b1=0, b2=0):
    """word 0 of a record: byte 3 = kind << 4 | sel (word count select: 26/24/16/12 words)"""
    return b0 | b1 << 8 | b2 << 16 | (kind << 28) | (sel << 24)

NWORDS = [26, 24, 16, 12]

def idle(f, st, keys):
    """kind 9 records (nothing to show: menus, loading) every frame"""
    return [header(9)] + [0] * (NWORDS[0] - 1), 0

SCENARIOS = {"idle": idle}

def get(name): return SCENARIOS[name]

if __name__ == "__main__":
    for k, v in SCENARIOS.items(): print(k, "-", v.__doc__.strip().splitlines()[0])

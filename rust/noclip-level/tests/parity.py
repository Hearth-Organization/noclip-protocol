#!/usr/bin/env python3
"""Compares the C++ and Rust map generators' dumps line by line (numbers within 0.002: float printing noise only).
Posts ::error annotations naming the first lines that differ."""
import sys

def main(a, b):
    la, lb = open(a).read().splitlines(), open(b).read().splitlines()
    where, bad = "", []
    for i in range(max(len(la), len(lb))):
        x = la[i] if i < len(la) else "<missing>"
        y = lb[i] if i < len(lb) else "<missing>"
        if x.startswith(("case", "chunk")):
            where = x
        tx, ty = x.split(), y.split()
        same = len(tx) == len(ty)
        if same:
            for p, q in zip(tx, ty):
                if p == q:
                    continue
                try:
                    if abs(float(p) - float(q)) <= 0.002:
                        continue
                except ValueError:
                    pass
                same = False
                break
        if not same:
            bad.append((i + 1, where, x, y))
            if len(bad) >= 8:
                break
    for n, w, x, y in bad:
        print(f"::error title=Map differs at line {n}::{w} | C++: {x} | Rust: {y}")
    print(f"::notice title=Map parity::{len(la)} C++ lines, {len(lb)} Rust lines, {'the same' if not bad else 'different'}")
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2]))

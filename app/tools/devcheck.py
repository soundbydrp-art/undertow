#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The voice's code as the FM-1 runs it, from the device build's disassembly (app/build/undertow.dis): for each
function named (a prefix), its size, its loops (a backward branch: the span and its instructions) and what it calls;
the whole listing of the ones asked for with --list; and the compiler's soft-float helpers linked into the image (a
float operation the FPU does not do in one instruction becomes a call to one of these).
  devcheck.py DIS [--list NAME ...] [NAME ...]"""
import re
import sys

LABEL = re.compile(r"^([A-Za-z_$][\w.$]*):\s*$")
LINE = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*\t?(.*)$")
BRANCH = re.compile(r"\bgoto (-?\d+)(?: <[^>]*: ([0-9a-f]+) >)?")
CALL = re.compile(r"\bcall (-?\d+)(?: <([^>:]*?)\s*: ([0-9a-f]+) >)?|\bcall (r\d+)")


def functions(text):
    fns, name, body = {}, None, []
    for line in text.splitlines():
        m = LABEL.match(line)
        if m:
            if name:
                fns[name] = body
            name, body = m.group(1), []
            continue
        m = LINE.match(line)
        if m and name:
            body.append((int(m.group(1), 16), m.group(3).strip()))
    if name:
        fns[name] = body
    return fns


def main():
    args = sys.argv[1:]
    text = open(args[0]).read()
    want, listing, i = [], [], 1
    while i < len(args):
        if args[i] == "--list":
            listing.append(args[i + 1])
            i += 2
        else:
            want.append(args[i])
            i += 1
    fns = functions(text)
    soft = sorted(n for n in fns if re.match(r"^__\w*(sf|si|di)\w*\d?$", n))
    print(f"functions: {len(fns)}; the compiler's helpers linked: {', '.join(soft) or 'none'}")
    for name in sorted(fns):
        if not any(name == w or name.startswith(w + ".") or name.startswith(w) for w in want):
            continue
        body = fns[name]
        calls = []
        for addr, ins in body:
            for m in CALL.finditer(ins):
                calls.append(m.group(2) or m.group(4) or m.group(1))
        loops = []
        for k, (addr, ins) in enumerate(body):
            m = BRANCH.search(ins)
            if m and m.group(2):
                tgt = int(m.group(2), 16)
                if tgt <= addr and tgt >= body[0][0]:
                    n = sum(1 for a, _ in body if tgt <= a <= addr)
                    loops.append((tgt, addr, n))
        frame = 0                        # the prologue's stack: its pushes (4 B a register) and sp += -N
        for addr, ins in body[:12]:
            m = re.search(r"\[--sp\] = \{([^}]*)\}", ins)
            if m:
                for part in m.group(1).split(","):
                    r = re.findall(r"\d+", part)
                    frame += 4 * (int(r[1]) - int(r[0]) + 1 if len(r) == 2 and "-" in part else 1)
            m = re.search(r"\bsp \+= -(\d+)", ins)
            if m:
                frame += int(m.group(1))
        print(f"\n== {name}: {len(body)} instructions, {frame} B of stack; calls: "
              f"{', '.join(sorted(set(calls))) or 'none'}")
        for tgt, end, n in loops:
            print(f"   loop {tgt:08x}..{end:08x}: {n} instructions")
    for name in listing:
        print(f"\n== {name} (the listing)")
        for addr, ins in fns.get(name, []):
            print(f"{addr:08x}  {ins}")


if __name__ == "__main__":
    main()

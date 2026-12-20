#!/usr/bin/env python3
"""Check every use of the eboot's free areas against caves.map (see the header there).

  python3 check_caves.py            check, exit 1 on any problem
  python3 check_caves.py --report   also print the free gaps of each zone
  python3 check_caves.py --compat   also list historical 01.002.001 overlaps from the legacy map
"""
import os
import re
import sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
ZONES = {"text": (0x8F692DC, 0x8F6C000), "bss": (0xE7C54E8, 0xE7C8000), "own": (0xE800000, 0xE840000)}
TARGET_ZONES = {"text": (0x8EC92CC, 0x8ECC000), "bss": (0xE6E1DA8, 0xE6E4000), "own": ZONES["own"]}
XML_BASE = 0x400000                 # PS Patch System XML addresses are VAs with the eboot at 0x400000
SKIP_DIRS = {"third_party"}
SKIP_FILES = {"ri_icon.h"}          # texture data, no addresses


def zone_of(a, zones=None):
    if zones is None:
        return zone_of(a, TARGET_ZONES) or zone_of(a, ZONES)
    for z, (lo, hi) in zones.items():
        if lo <= a < hi:
            return z
    return None


def load_map(path, zones=ZONES):
    rows, errs = [], []
    for n, line in enumerate(open(path, encoding="utf-8"), 1):
        line = line.split("#", 1)[0] if line.lstrip().startswith("#") else line
        if not line.strip():
            continue
        f = [c.strip() for c in line.rstrip("\n").split("|")]
        if len(f) < 4:
            errs.append(f"caves.map:{n}: expected 'zone | start | end | owner | excl | note'")
            continue
        zone, s, e, owner = f[0], int(f[1], 16), int(f[2], 16), f[3]
        excl = f[4] if len(f) > 4 else ""
        tags = excl.split()
        r = dict(zone=zone, start=s, end=e, owner=owner, where=f"caves.map:{n}",
                 ext="ext" in tags, excl=" ".join(x for x in tags if x != "ext"))
        lo, hi = zones.get(zone, (0, 0))
        if zone not in zones:
            errs.append(f"{r['where']}: unknown zone {zone!r}")
        elif not (lo <= s < e <= hi):
            errs.append(f"{r['where']}: {s:#x}..{e:#x} is not inside the {zone} zone {lo:#x}..{hi:#x}")
        rows.append(r)
    for i, a in enumerate(rows):
        for b in rows[i + 1:]:
            if a["start"] < b["end"] and b["start"] < a["end"]:
                if a["ext"] or b["ext"]:            # another project's range: listed by --compat, never an error
                    continue
                if a["excl"] and a["excl"] == b["excl"] and a["owner"] != b["owner"]:
                    continue
                errs.append(f"{b['where']}: {b['owner']} {b['start']:#x}..{b['end']:#x} overlaps "
                            f"{a['owner']} {a['start']:#x}..{a['end']:#x} ({a['where']})")
    return rows, errs


def src_files():
    for root, dirs, files in os.walk(HERE):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for fn in files:
            if fn in SKIP_FILES or not fn.endswith((".c", ".h", ".asm", ".ld", ".xml")):
                continue
            yield os.path.join(root, fn)


def uses_patches_h(path):
    """(addr, size, owner, where) for every patches.h line in a zone, owner from the GROUPS table."""
    text = open(path, encoding="utf-8").read()
    names = dict(re.findall(r'\{\s*"([^"]+)"\s*,\s*\d+\s*,\s*[^,]+,\s*(\w+)\s*\}', text))
    owner_of = {arr: name for name, arr in names.items()}
    out, arr = [], None
    for n, line in enumerate(text.splitlines(), 1):
        m = re.match(r"\s*static const struct pline (\w+)\[\]", line)
        if m:
            arr = m.group(1)
        for a, ln in re.findall(r"\{\s*(0x[0-9a-fA-F]+)\s*,\s*(\d+)\s*,\s*\"", line):
            a = int(a, 16)
            if zone_of(a):
                out.append((a, int(ln), owner_of.get(arr), f"patches.h:{n}"))
    return out


def uses_xml(path):
    out = []
    lines = open(path, encoding="utf-8").read().splitlines()
    for md in ET.parse(path).getroot().iter("Metadata"):
        name = md.get("Name")
        for ln in md.iter("Line"):
            a = int(ln.get("Address"), 16) - XML_BASE
            if zone_of(a):
                v = ln.get("Value") or ""
                n = next((i for i, l in enumerate(lines, 1) if ln.get("Address") in l and v[:16] in l), 0)
                out.append((a, max(1, len(v) // 2), name, f"{os.path.basename(path)}:{n}"))
    return out


RX_DEF = re.compile(r"^\s*(?:#define|%define)\s+(\w+)\s+(0x[0-9a-fA-F]+)u?\b")
RX_LD = re.compile(r"^\s*\.\s*=\s*(0x[0-9a-fA-F]+)\s*;")
RX_RVA = re.compile(r"(\d+)\s*B at RVA\s*(0x[0-9a-fA-F]+)")


def uses_generic(path):
    out, rel = [], os.path.relpath(path, HERE)
    for n, line in enumerate(open(path, encoding="utf-8", errors="replace"), 1):
        if "caves:ignore" in line:          # an address only compared against (e.g. an old payload's), never used
            continue
        for rx, size_of in ((RX_DEF, None), (RX_LD, None)):
            m = rx.match(line)
            if m:
                a = int(m.groups()[-1], 16)
                if zone_of(a):
                    out.append((a, 1, None, f"{rel}:{n}"))
        for sz, a in RX_RVA.findall(line):
            a = int(a, 16)
            if zone_of(a):
                out.append((a, int(sz), None, f"{rel}:{n}"))
    return out


def check(rows, uses):
    errs = []
    for a, size, owner, where in uses:
        e = a + size
        inside = [r for r in rows if not r["ext"] and r["start"] <= a and e <= r["end"]]
        if not inside:
            errs.append(f"{where}: {a:#x}..{e:#x} ({owner or 'no owner'}) is not inside any caves.map reservation")
        elif owner and not any(r["owner"].lower() == owner.lower() for r in inside):
            errs.append(f"{where}: {owner} writes {a:#x}..{e:#x}, reserved for "
                        + ", ".join(sorted({r['owner'] for r in inside})))
    return errs


def report(rows):
    for z, (lo, hi) in TARGET_ZONES.items():
        iv = sorted((r["start"], r["end"]) for r in rows if r["zone"] == z and not r["ext"])
        used, cur, gaps = 0, lo, []
        for s, e in iv:
            if s > cur:
                gaps.append((cur, s))
            used += max(0, e - max(s, cur))
            cur = max(cur, e)
        if cur < hi:
            gaps.append((cur, hi))
        tot = hi - lo
        print(f"{z}: {lo:#x}..{hi:#x}  {tot} B, reserved {used} B, free {tot - used} B")
        for s, e in sorted(gaps, key=lambda g: g[1] - g[0], reverse=True):
            if e - s >= 16:
                print(f"    free {s:#x}..{e:#x}  {e - s} B")


def compat(rows):
    ours = [r for r in rows if not r["ext"]]
    seen = []
    for x in (r for r in rows if r["ext"]):
        if x["owner"] in seen:
            continue
        seen.append(x["owner"])
        hit = sorted({o["owner"] for o in ours for y in rows if y["ext"] and y["owner"] == x["owner"]
                      and o["start"] < y["end"] and y["start"] < o["end"]})
        print(f"{x['owner']}: " + (", ".join(hit) or "no clash"))


def main():
    # Old XML and unfinished groups still have their original reservations.
    # Never infer compatibility with other mods from the old external rows.
    legacy, errs = load_map(os.path.join(HERE, "caves.map"))
    rows, target_errors = load_map(os.path.join(HERE, "port", "caves.map"), TARGET_ZONES)
    errs += target_errors
    uses = []
    for p in src_files():
        b = os.path.basename(p)
        if b == "patches.h":
            uses += uses_patches_h(p)
            uses += [u for u in uses_generic(p)]
        elif b.endswith(".xml"):
            uses += uses_xml(p)
        else:
            uses += uses_generic(p)
    current = [u for u in uses if zone_of(u[0], TARGET_ZONES)]
    pending = [u for u in uses if not zone_of(u[0], TARGET_ZONES)]
    errs += check(rows, current)
    errs += check(legacy, pending)
    if "--report" in sys.argv:
        report(rows)
    if "--compat" in sys.argv:
        print("01.002.001 reference only. No 01.003.001 external ranges confirmed.")
        compat(legacy)
    for e in errs:
        print("caves:", e, file=sys.stderr)
    print(f"caves: {len(rows)} target reservations, {len(current)} target and {len(pending)} legacy uses checked, {len(errs)} problem(s)",
          file=sys.stderr if errs else sys.stdout)
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())

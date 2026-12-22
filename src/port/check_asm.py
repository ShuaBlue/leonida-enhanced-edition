"""Compare 01.003.001 assembly sources with the embedded bytes."""

import argparse
import re
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

SRC = Path(__file__).resolve().parent.parent
ROW = re.compile(r'\{(0x[\da-f]+),\s*(\d+),\s*"[\da-f]+",\s*"([\da-f]+)"\}')


def check_gyro(tmp, header):
    """Reproduce the three sections with the project's build image toolchain."""
    gyro = SRC / "gyro"
    subprocess.run(["nasm", "-f", "elf64", "-o", "stub.o", gyro / "stub.asm"], cwd=tmp, check=True)
    subprocess.run(["gcc", "-c", "-ffreestanding", "-fPIC", "-mno-red-zone",
                    "-fno-asynchronous-unwind-tables", "-fno-math-errno", "-Os",
                    gyro / "gyro.c", "-o", "gyro.o"], cwd=tmp, check=True)
    subprocess.run(["ld", "-T", gyro / "link.ld", "-o", "gyro.elf", "stub.o", "gyro.o"], cwd=tmp, check=True)
    rows = ROW.findall(header.split("struct pline gGY[] = {", 1)[1].split("};", 1)[0])
    for section, indices in [(".rodata", [0]), (".text", [1, 2, 3]), (".text2", [4])]:
        subprocess.run(["objcopy", "-O", "binary", "-j", section, "gyro.elf", "section.bin"], cwd=tmp, check=True)
        expected = b"".join(bytes.fromhex(rows[i][2]) for i in indices)
        if (tmp / "section.bin").read_bytes() != expected:
            raise SystemExit(f"gyro {section} differs from gGY")
    print("gyro: all three sections match gGY")


def check_undress(tmp, header):
    """No clothing: the linked code and the jumps and calls into it."""
    src = SRC / "undress"
    subprocess.run(["nasm", "-f", "elf64", "-o", "undress_stub.o", src / "stub.asm"], cwd=tmp, check=True)
    subprocess.run(["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Os", "-ffreestanding", "-fpie",
                    "-fvisibility=hidden", "-mno-red-zone", "-fno-asynchronous-unwind-tables", "-fno-stack-protector",
                    "-fno-builtin", "-fno-jump-tables", "-fno-tree-vectorize", "-mno-avx", "-fcf-protection=none",
                    "-c", src / "undress.c", "-o", "undress.o"], cwd=tmp, check=True)
    link = tmp / "undress.ld"
    link.write_text((src / "link.ld").read_text(encoding="utf-8").replace("stub.o", "undress_stub.o"), encoding="utf-8")
    subprocess.run(["ld", "-T", link, "-o", "undress.elf", "undress_stub.o", "undress.o"], cwd=tmp, check=True)
    subprocess.run(["objcopy", "-O", "binary", "-j", ".text", "undress.elf", "undress.bin"], cwd=tmp, check=True)
    names = subprocess.run(["nm", "undress.elf"], cwd=tmp, check=True, capture_output=True, text=True).stdout
    at = {f[2]: int(f[0], 16) for f in map(str.split, names.splitlines()) if len(f) == 3}
    rows = ROW.findall(header.split("struct pline gNC[] = {", 1)[1].split("};", 1)[0])
    entries = ("guard_entry", "pad_entry", "tick", "script_capture", "script_capture")
    if (tmp / "undress.bin").read_bytes() != b"".join(bytes.fromhex(r[2]) for r in rows[:-len(entries)]):
        raise SystemExit("undress.c differs from gNC")
    for (site, _, code), name in zip(rows[-len(entries):], entries):
        if int(site, 16) + 5 + int.from_bytes(bytes.fromhex(code)[1:5], "little", signed=True) != at[name]:
            raise SystemExit(f"gNC: the site {site} does not lead to {name}")
    print("undress: code and jumps match gNC")


def check_asm(compiled=False):
    header = (SRC / "patches.h").read_text(encoding="utf-8")
    # Store and station code use several ranges. Padding between them is
    # compared here but is never part of the individual patch lines.
    specs = [
        ("gV", [0], "asm/fov"),
        ("gV", [1], "asm/fov_fp"),
        ("gFC", [0], "asm/freecam"),
        ("gWR", [0], "asm/weather_req"),
        ("gNCP", [0], "asm/profile_clamp_set"),
        ("gNCP", [1], "asm/profile_clamp_load"),
        ("gNCP", [2], "asm/profile_lock"),
        ("gHZ", [0], "hz120/hzopen"),
        ("gSN", [0, 1, 2], "asm/store_notice"),
        ("gCRG", [0, 2, 3, 6, 8, 10], "asm/radio_station"),
        ("gSS", [0], "asm/smooth_steer"),
        ("gCA", [0], "asm/cash_pad"),
        ("gCAL", [0], "asm/cash_alloc"),
        ("gCAK", [0], "asm/cash_keypad"),
        ("gCFS", [0], "asm/cf_apply_own"),
        ("gDM", [0], "asm/gore_cut"),
        ("gMR", [0], "asm/menu_radio"),
        ("gW21", [0], "asm/uw_fov"),
        ("gW32", [0], "asm/uw_fov"),
    ]
    aspects = {"gW21": "0x40155555", "gW32": "0x40638e39"}
    with TemporaryDirectory() as tmp:
        for group, indices, name in specs:
            body = header.split(f"struct pline {group}[] = {{", 1)[1].split("};", 1)[0]
            rows = ROW.findall(body)
            base = int(rows[indices[0]][0], 16)
            expected = bytearray()
            for i in indices:
                address, length, data = rows[i]
                offset = int(address, 16) - base
                if len(data) != 2 * int(length) or not len(expected) <= offset < 0x40000:
                    raise SystemExit(f"{group}[{i}]: invalid length or offset")
                expected.extend(bytes(offset - len(expected)))
                expected.extend(bytes.fromhex(data))
            flags = []
            if group in aspects:
                flags = ["-DMODE=1", "-DASP_LO=0x3fdf0123", "-DASP_RANGE=0x91a2c", "-DTARGET=" + aspects[group]]
            out = Path(tmp) / f"{group}-{indices[0]}.bin"
            subprocess.run(["nasm", "-f", "bin", *flags, "-o", out, SRC / (name + ".asm")], check=True)
            if out.read_bytes() != expected:
                raise SystemExit(f"{name}.asm differs from {group} at {base:#x}")
        source = (SRC / "vipatch.c").read_text(encoding="utf-8")
        profile = Path(tmp) / "profile.bin"
        subprocess.run(["nasm", "-f", "bin", "-o", profile, SRC / "asm/ownload.asm"], check=True)
        expected = bytes.fromhex(source.split('char OL_HEX[] = "', 1)[1].split('"', 1)[0])
        if profile.read_bytes() != expected or len(expected) > 128:
            raise SystemExit("Game layout differs from the embedded version or exceeds its reservation")
        arrays = [("blank2", "RI_BLANK_CODE"), ("ri_stay", "RI_STAY_CODE")]
        for name, symbol in arrays:
            body = source.split(f"uint8_t {symbol}[", 1)[1].split("};", 1)[0]
            expected = bytes(int(b, 16) for b in re.findall(r"0x[\da-fA-F]+", body))
            out = Path(tmp) / f"{name}.bin"
            subprocess.run(["nasm", "-f", "bin", "-o", out, SRC / "asm" / (name + ".asm")], check=True)
            if out.read_bytes() != expected:
                raise SystemExit(f"{name}.asm differs from {symbol}")
        if compiled:
            check_gyro(Path(tmp), header)
            check_undress(Path(tmp), header)
    print(f"assembly: {len(specs) + len(arrays) + 1} outputs match embedded bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiled", action="store_true", help="also compare the C parts (gyro, undress), which depend on the compiler")
    check_asm(parser.parse_args().compiled)

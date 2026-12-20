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


def check_asm(gyro=False):
    header = (SRC / "patches.h").read_text(encoding="utf-8")
    # Store and station code use several ranges. Padding between them is
    # compared here but is never part of the individual patch lines.
    specs = [
        ("gV", [0], "asm/fov"),
        ("gV", [1], "asm/fov_fp"),
        ("gFC", [0], "asm/freecam"),
        ("gNCP", [0], "asm/profile_clamp_set"),
        ("gNCP", [1], "asm/profile_clamp_load"),
        ("gNCP", [2], "asm/profile_lock"),
        ("gHZ", [0], "hz120/hzopen"),
        ("gSN", [0, 1, 2], "asm/store_notice"),
        ("gCRG", [0, 2, 3, 6, 8, 10], "asm/radio_station"),
        ("gSS", [0], "asm/smooth_steer"),
        ("gCA", [0], "asm/cash_pad"),
        ("gCFS", [0], "asm/cf_apply_own"),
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
        if gyro:
            check_gyro(Path(tmp), header)
    print(f"assembly: {len(specs) + len(arrays) + 1} outputs match embedded bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gyro", action="store_true", help="also compare compiler-dependent gyro sections")
    check_asm(parser.parse_args().gyro)

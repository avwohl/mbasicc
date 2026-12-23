"""Compare both MBASICC entry points with MBASIC 5.21 for the specification examples."""

import argparse
import math
from pathlib import Path
import re
import struct
import subprocess
import tempfile


def examples(docs):
    for page in sorted(docs.glob("*.md")):
        # These pages show saved files. The token example loops forever.
        if page.name in {"tokens.md", "protected.md"}:
            continue
        blocks = re.findall(r"^```basic\n(.*?)^```", page.read_text(encoding="utf-8"), re.M | re.S)
        for number, source in enumerate(blocks, 1):
            yield f"{page.name} #{number}", source.encode("ascii")


def mbf_single(word):
    """Decode a four-byte Microsoft Binary Format value from MKS$."""
    exponent = word >> 24
    if not exponent:
        return 0.0
    fraction = 1 + (word & 0x7fffff) / 2**23
    return math.ldexp(-fraction if word & 0x800000 else fraction, exponent - 129)


def read_samples(work, reference, count, output):
    data = (work / ("res.dat" if reference else "RES.DAT")).read_bytes()
    lines = output.splitlines(keepends=True)
    # CP/M pads the last record to a multiple of 128 bytes.
    size = count * 4
    if reference:
        size = (size + 127) // 128 * 128
    if len(lines) != count or len(data) != size:
        raise RuntimeError(f"Expected {count} samples, got {len(lines)} lines and {len(data)} bytes")
    if reference:
        values = (mbf_single(word) for word, in struct.iter_unpack("<I", data[:count * 4]))
    else:
        values = (value for value, in struct.iter_unpack("=f", data))
    return list(zip(values, lines))


def run_example(command, source, reference=False, prompt=False, samples=0):
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        # CP/M uses lowercase host names. MBASICC adds .bas to the original name.
        target = "part2.bas" if reference else "PART2.bas"
        (work / target).write_bytes(b"100 PRINT A(1);N\r\n")
        if reference:
            # Console polling can consume characters after RUN.
            stdin = source + b"RUN\n" + b"\n" * (128 + 6 * samples) + b"SYSTEM\nSYSTEM\n"
        elif prompt:
            stdin = source + b"RUN\nSYSTEM\n"
        else:
            (work / "example.bas").write_bytes(source)
            stdin = b""
        result = subprocess.run(command, cwd=work, input=stdin, capture_output=True, timeout=30 if samples else 5)
        output = result.stdout.replace(b"\r\n", b"\n")
        if result.returncode or (result.stderr and not reference):
            raise RuntimeError(f"exit {result.returncode}, {output[:400]!r} {result.stderr[:400]!r}")
        if reference:
            _, start, body = output.partition(b"\nRUN\n")
            output, end, _ = body.partition(b"Ok\n")
            if not start or not end:
                raise RuntimeError(f"Unexpected 5.21 transcript {result.stdout[:400]!r}")
        if prompt:
            _, banner, output = output.partition(b"\n\n")
            if not banner:
                raise RuntimeError(f"Unexpected MBASICC transcript {result.stdout[:400]!r}")
            output = output.replace(b"Ok\n", b"")
        if samples:
            return read_samples(work, reference, samples, output)
        return output


def compare_math(reference, candidate):
    count = 10000
    success = True
    for expression in ("RND", "LOG(I%)"):
        source = ('10 OPEN "O",1,"RES.DAT"\n'
                  f'20 FOR I%=1 TO {count}:X={expression}:PRINT #1,MKS$(X);:PRINT X:NEXT I%\n'
                  '30 CLOSE:END\n').encode("ascii")
        try:
            expected = run_example(reference, source, reference=True, samples=count)
            for mode, command in (("file", candidate), ("prompt", candidate[:1])):
                actual = run_example(command, source, prompt=mode == "prompt", samples=count)
                for index, (a, b) in enumerate(zip(expected, actual), 1):
                    if a != b:
                        print(f"DIFF  {expression} ({mode}) at sample {index}. 5.21 {a!r}, MBASICC {b!r}")
                        success = False
                        break
                else:
                    print(f"MATCH {expression} ({mode}), {count} values and printed lines")
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
            print(f"ERROR {expression}  {error}")
            success = False
    return success


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mbasicc", type=Path, help="MBASICC executable")
    parser.add_argument("mbasic2025", type=Path, help="Root of the mbasic2025 checkout")
    parser.add_argument("cpmemu", type=Path, help="CP/M emulator executable")
    parser.add_argument("--math", action="store_true", help="Also compare RND and LOG results")
    args = parser.parse_args()
    root = args.mbasic2025.resolve()
    reference = [args.cpmemu.resolve(), root / "mbasic_521/com/mbasic.com"]
    candidate = [args.mbasicc.resolve(), "example.bas"]
    cases = list(examples(root / "docs"))
    if not cases:
        parser.error(f"No BASIC examples in {root / 'docs'}")

    matches = 0
    for name, source in cases:
        try:
            expected = run_example(reference, source, reference=True)
            actual = run_example(candidate, source)
            direct = run_example(candidate[:1], source, prompt=True)
        except (RuntimeError, subprocess.TimeoutExpired) as error:
            print(f"ERROR {name}  {error}")
            continue
        if actual == expected and direct == expected:
            matches += 1
            print(f"MATCH {name}")
        else:
            print(f"DIFF  {name}\n  5.21    {expected!r}\n  File    {actual!r}\n  Prompt  {direct!r}")
    print(f"{matches} of {len(cases)} examples matched.")
    math_ok = not args.math or compare_math(reference, candidate)
    return int(matches != len(cases) or not math_ok)


if __name__ == "__main__":
    raise SystemExit(main())

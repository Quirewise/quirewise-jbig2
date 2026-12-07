#!/usr/bin/env python3
"""End-to-end checks for the jbig2 command line tool.

Drives the real binary: probe, decode to PBM, re-encode, decode again, and
compare the two rasters byte for byte.
"""

from __future__ import annotations

import subprocess
import sys
import tempfile
from pathlib import Path

failures = 0


def check(condition: bool, message: str) -> None:
    global failures
    if not condition:
        print(f"FAIL: {message}", file=sys.stderr)
        failures += 1


def run(tool: Path, *args: str) -> subprocess.CompletedProcess[bytes]:
    return subprocess.run(
        [str(tool), *args], capture_output=True, check=False
    )


def pbm_raster(payload: bytes) -> tuple[int, int, bytes]:
    tokens: list[bytes] = []
    index = 0
    while len(tokens) < 3 and index < len(payload):
        while index < len(payload) and payload[index : index + 1].isspace():
            index += 1
        if payload[index : index + 1] == b"#":
            while index < len(payload) and payload[index : index + 1] != b"\n":
                index += 1
            continue
        start = index
        while index < len(payload) and not payload[index : index + 1].isspace():
            index += 1
        tokens.append(payload[start:index])
    check(tokens[:1] == [b"P4"], "PBM magic is P4")
    width = int(tokens[1])
    height = int(tokens[2])
    # Exactly one whitespace byte follows the header.
    index += 1
    return width, height, payload[index:]


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: jbig2_tool_test.py <jbig2> <data-dir>", file=sys.stderr)
        return 2
    tool = Path(sys.argv[1])
    data_dir = Path(sys.argv[2])

    version = run(tool, "--version")
    check(version.returncode == 0, "version exits 0")
    check(b"jbig2" in version.stdout, "version mentions the tool name")
    check(run(tool).returncode == 2, "no arguments exit 2")
    check(run(tool, "bogus").returncode == 2, "unknown command exits 2")

    with tempfile.TemporaryDirectory(prefix="jbig2-tool-") as temp:
        work = Path(temp)
        for fixture in ("symbol-dict.jb2", "file-header.jb2", "bench-baseline.jb2"):
            source = data_dir / fixture
            if not source.is_file():
                check(False, f"fixture present: {fixture}")
                continue
            info = run(tool, "info", str(source))
            check(info.returncode == 0, f"info exits 0: {fixture}")
            expected = source.with_suffix(".pbm")
            if expected.is_file():
                width, height, _ = pbm_raster(expected.read_bytes())
                check(
                    info.stdout.strip() == f"{width} {height}".encode(),
                    f"info dimensions match the reference PBM: {fixture}",
                )

            decoded = work / f"{fixture}.pbm"
            result = run(tool, "decode", str(source), str(decoded))
            check(result.returncode == 0, f"decode exits 0: {fixture}")
            if result.returncode != 0:
                continue
            payload = decoded.read_bytes()
            width, height, raster = pbm_raster(payload)
            check(width > 0 and height > 0, f"decoded dimensions: {fixture}")
            check(
                len(raster) == ((width + 7) // 8) * height,
                f"decoded raster length: {fixture}",
            )
            if expected.is_file():
                _, _, reference = pbm_raster(expected.read_bytes())
                check(
                    raster == reference,
                    f"decoded pixels match the reference: {fixture}",
                )

            reencoded = work / f"{fixture}.re.jb2"
            result = run(tool, "encode", str(decoded), str(reencoded))
            check(result.returncode == 0, f"encode exits 0: {fixture}")
            if result.returncode != 0:
                continue
            again = work / f"{fixture}.again.pbm"
            result = run(tool, "decode", str(reencoded), str(again))
            check(result.returncode == 0, f"round-trip decode exits 0: {fixture}")
            if result.returncode == 0:
                _, _, roundtrip = pbm_raster(again.read_bytes())
                check(
                    roundtrip == raster,
                    f"encode/decode round trip is pixel exact: {fixture}",
                )

        # A non-JBIG2 input must fail cleanly with the format exit code.
        bogus = work / "bogus.jb2"
        bogus.write_bytes(b"not a jbig2 stream")
        check(
            run(tool, "info", str(bogus)).returncode == 4,
            "malformed input exits 4",
        )

    if failures:
        print(f"{failures} jbig2 tool check(s) failed", file=sys.stderr)
        return 1
    print("jbig2 tool checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

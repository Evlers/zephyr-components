# Copyright (c) 2026 Evlers
# SPDX-License-Identifier: Apache-2.0
"""Host checks for the same portable decoder units used by Zephyr."""

import os
from pathlib import Path
import random
import subprocess

ROOT = Path(__file__).resolve().parents[1]
UPSTREAM = ROOT / "vendor/libFLAC"
CORE = UPSTREAM / "src/libFLAC"
SOURCES = "bitmath bitreader cpu crc fixed format lpc md5 memory stream_decoder".split()


def compile_decoder(tmp, sanitize):
    flags = [os.getenv("CC", "cc"), "-std=gnu11", "-O1", "-g", "-DNDEBUG",
             "-DFLAC__NO_ASM", "-DFLAC__NO_DLL", "-DFLAC__HAS_OGG=0",
             "-DENABLE_64_BIT_WORDS=0", "-DHAVE_STDINT_H", "-DHAVE_INTTYPES_H",
             "-DHAVE_LROUND=1", "-DHAVE_BSWAP16", "-DHAVE_BSWAP32",
             '-DPACKAGE_VERSION="1.5.0"', "-I", ROOT.parents[4] / "include",
             "-I", UPSTREAM / "include", "-I", CORE / "include"]
    if sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                  "-fno-omit-frame-pointer", "-no-pie"]
    program = tmp / "flac-reader"
    subprocess.run([*flags, *(CORE / (name + ".c") for name in SOURCES),
                    ROOT / "flac_reader.c", ROOT / "tests/reader.c", "-lm",
                    "-o", program], check=True)
    return program


def run(tmp, ffmpeg, sanitize):
    program = compile_decoder(tmp, sanitize)
    rng = random.Random(913)
    for bits, channels in ((16, 1), (16, 2), (24, 2), (24, 6)):
        src = tmp / "reference.raw"
        dst = tmp / "check.flac"
        src.write_bytes(bytes(rng.getrandbits(8) for _ in range(16891 * channels * (bits // 8))))
        subprocess.run([ffmpeg, "-nostdin", "-v", "error", "-f", f"s{bits}le",
                        "-ar", "48000", "-ac", str(channels), "-i", src,
                        "-c:a", "flac", "-y", dst], check=True)
        subprocess.run([program, dst, src, str(bits), str(channels)], check=True)
    print("FLAC exact PCM, errors and cleanup passed")

#!/usr/bin/env python3
# Copyright (c) 2026 Evlers
# SPDX-License-Identifier: Apache-2.0
"""Build and run host media checks with generated, disposable fixtures."""

import argparse
import errno
import os
import runpy
from pathlib import Path
import struct
import subprocess
import tempfile

MEDIA = Path(__file__).resolve().parents[1]
AUDIO = MEDIA / "audio"
CODECS = AUDIO / "codecs"
AAC = CODECS / "aac"
MP4 = MEDIA / "container/mp4"
BACKSPIN = AAC / "vendor/backspin"


def compile_tests(tmp, sanitize):
    flags = [os.getenv("CC", "cc"), "-std=gnu11", "-O1", "-g", "-UNDEBUG",
             "-I", MEDIA.parents[1] / "include"]
    if sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                  "-fno-omit-frame-pointer", "-no-pie"]
    subprocess.run([*flags, "-Wall", "-Wextra", "-Werror",
                    "-I", BACKSPIN / "include", "-I", BACKSPIN / "src",
                    AAC / "aac_decoder.c", BACKSPIN / "src/aac.c",
                    BACKSPIN / "src/mpeg_pow43.c", AAC / "tests/decoder.c",
                    "-o", tmp / "decoder"], check=True)
    pcm = AUDIO / "pcm"
    wav = CODECS / "wav"
    opts = ["-Wall", "-Wextra", "-Werror", "-Wdouble-promotion"]
    for variant in ([], ["-DCONFIG_PCM_CONVERT_FLOAT=1"]):
        subprocess.run([*flags, *opts, *variant, pcm / "pcm_format.c",
                        pcm / "pcm_convert.c", pcm / "pcm_gain.c",
                        pcm / "tests/options.c", "-o", tmp / "options"], check=True)
        subprocess.run([tmp / "options"], check=True)
    subprocess.run([*flags, *opts, pcm / "pcm_format.c", wav / "wav.c",
                    wav / "tests/parser.c", "-o", tmp / "wav"], check=True)
    subprocess.run([tmp / "wav"], check=True)
    reader = AUDIO / "reader"
    player = AUDIO / "player"
    reader_args = [*flags, *opts, "-DCONFIG_AUDIO_READER_WAV=1", "-I", reader,
                   pcm / "pcm_format.c", wav / "wav.c", reader / "reader.c",
                   reader / "formats/wav.c"]
    subprocess.run([*reader_args, reader / "tests/reader.c", "-o", tmp / "reader"], check=True)
    subprocess.run([tmp / "reader"], check=True)
    subprocess.run([*reader_args, "-DCONFIG_PCM_CHANNEL_CONVERT=1", pcm / "pcm_convert.c",
                    player / "src/render.c", player / "tests/player.c",
                    "-o", tmp / "player"], check=True)
    subprocess.run([tmp / "player"], check=True)
    for option in ("CONVERT_FLOAT", "CONVERT_FLOAT64", "CHANNEL_CONVERT", "DITHER"):
        opts.append("-DCONFIG_PCM_" + option + "=1")
    subprocess.run([*flags, *opts, pcm / "pcm_format.c", pcm / "pcm_convert.c",
                    pcm / "pcm_gain.c", pcm / "tests/convert.c", "-o", tmp / "pcm"], check=True)
    subprocess.run([tmp / "pcm"], check=True)
    for name in ("edits", "compare"):
        subprocess.run([*flags, "-I", MP4 / "vendor/minimp4",
                        MP4 / "mp4_open.c", MP4 / "mp4_index.c",
                        MP4 / f"tests/{name}.c", "-o", tmp / name], check=True)


def fixtures(tmp, ffmpeg):
    cmd = [ffmpeg, "-nostdin", "-v", "error"]
    args = []
    for channels, hz in ((1, 44100), (2, 48000)):
        adts = tmp / f"{channels}.aac"
        pcm = adts.with_suffix(".pcm")
        tones = "0.3*sin(2*PI*440*t)"
        if channels == 2:
            tones += "|0.2*sin(2*PI*997*t)"
        subprocess.run([*cmd, "-f", "lavfi", "-i", f"aevalsrc={tones}:s={hz}:d=0.4",
                        "-c:a", "aac", "-profile:a", "aac_low", "-b:a", "128k",
                        "-f", "adts", adts], check=True)
        subprocess.run([*cmd, "-i", adts, "-f", "s16le", pcm], check=True)
        args.extend([adts, pcm])
    subprocess.run([tmp / "decoder", *args], check=True)
    # Keep mdat before moov so replacing edts never shifts sample offsets.
    clip = tmp / "source.mp4"
    subprocess.run([*cmd, "-i", tmp / "2.aac", "-c:a", "copy", "-movie_timescale",
                    "1000", "-use_editlist", "0", clip], check=True)
    subprocess.run([tmp / "compare", clip], check=True)
    return clip.read_bytes()


def box(kind, data):
    return struct.pack(">I4s", 8 + len(data), kind) + data


def children(data):
    pos = 0
    while pos < len(data):
        size, kind = struct.unpack_from(">I4s", data, pos)
        if not 8 <= size <= len(data) - pos:
            raise ValueError(f"Bad generated box {kind!r}")
        yield kind, data[pos + 8:pos + size]
        pos += size


def with_edits(data, edits):
    def rebuild(kind, payload):
        if kind == b"moov":
            payload = with_edits(payload, edits)
        elif kind == b"trak":
            payload = b"".join(box(k, v) for k, v in children(payload) if k != b"edts")
            payload += edits
        return box(kind, payload)

    return b"".join(rebuild(k, v) for k, v in children(data))


def elst(entries, version=0, rate=0x10000):
    fmt = ">QqI" if version == 1 else ">IiI"
    body = struct.pack(">II", version << 24, len(entries))
    return box(b"elst", body + b"".join(struct.pack(fmt, d, t, rate) for d, t in entries))


def check_edits(tmp, source):
    def check(name, body, result=1, expected=(0, 0, 0), *, duplicate=False, fail=False):
        edts = box(b"edts", body) if body is not None else b""
        data = with_edits(source, edts * (2 if duplicate else 1))
        path = tmp / f"{name}.mp4"
        path.write_bytes(data)
        offset = data.rindex(b"elst") if fail else (1 << 64) - 1
        print(name, end=" ", flush=True)
        subprocess.run([tmp / "edits", path, str(result), str(offset),
                        *map(str, expected)], check=True)

    bad, unsupported = -errno.EBADMSG, -errno.ENOTSUP
    large = 1 << 33
    valid = elst([(7, -1), (12, -1), (300, 1024)])
    check("no-edits", None)
    check("v0", valid, expected=(19, 1024, 300))
    check("v1", elst([(large, -1), (large + 1, large + 2)], 1),
          expected=(large, large + 2, large + 1))
    check("extended-size", struct.pack(">I4sQ", 1, b"elst", len(valid) + 8) + valid[8:],
          expected=(19, 1024, 300))
    check("empty-only", elst([(50, -1), (100, -1)]), unsupported)
    check("zero-count", elst([]), unsupported)
    check("trailing-gap", elst([(50, 0), (50, -1)]), unsupported)
    check("multi-segment", elst([(50, 0), (50, 3000)]), unsupported)
    check("negative", elst([(20, -2)]), unsupported)
    check("non-unit", elst([(20, 0)], rate=0x18000), unsupported)
    check("gap-overflow", elst([((1 << 64) - 1, -1), (2, -1), (1, 0)], 1), unsupported)
    check("oversized", elst([(1, -1)] * 10 + [(1, 0)]), unsupported)
    check("duplicate-edts", valid, bad, duplicate=True)
    check("duplicate-elst", valid * 2, bad)
    check("missing-list", box(b"free", b""), bad)
    check("short-header", box(b"elst", bytes(7)), bad)
    check("truncated", valid[:-1], bad)
    check("extra-payload", box(b"elst", valid[8:] + b"x"), bad)
    check("extra-byte", valid + b"x", bad)
    check("bad-count", box(b"elst", struct.pack(">II", 0, 0xffffffff)), bad)
    # Force a fresh page read inside record_edit_list, beyond the cached edts header.
    check("edit-read-error", box(b"free", bytes(4096)) + valid, -errno.EIO, fail=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true", help="enable ASan and UBSan")
    parser.add_argument("--ffmpeg", default="ffmpeg")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="media-tests-") as directory:
        tmp = Path(directory)
        compile_tests(tmp, args.sanitize)
        check_edits(tmp, fixtures(tmp, args.ffmpeg))
        flac = runpy.run_path(str(CODECS / "flac/tests/check.py"))
        flac["run"](tmp, args.ffmpeg, args.sanitize)
        mp3 = runpy.run_path(str(CODECS / "mp3/tests/check.py"))
        mp3["run"](tmp, args.ffmpeg, args.sanitize)
    print("Media host regressions passed")


if __name__ == "__main__":
    main()

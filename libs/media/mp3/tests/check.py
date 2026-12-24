# Copyright (c) 2026 Evlers
# SPDX-License-Identifier: Apache-2.0
"""Generate frame-aligned and tagged MP3 streams and check PCM against FFmpeg."""

from array import array
import errno
import math
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/micro-mp3"


def run(tmp, ffmpeg, sanitize):
    flags = ["-O1", "-g", "-UNDEBUG", "-I", ROOT.parents[2] / "include"]
    if sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                  "-fno-omit-frame-pointer", "-no-pie"]
    obj = tmp / "stream.o"
    exe = tmp / "stream"
    subprocess.run([os.getenv("CC", "cc"), "-std=c11", *flags, "-Wall", "-Wextra",
                    "-Werror", "-c", ROOT / "tests/stream.c", "-o", obj], check=True)
    sources = [ROOT / "mp3_decoder.cpp", VENDOR / "src/mp3_decoder.cpp",
               *sorted((VENDOR / "src/opencore-mp3dec").glob("*.cpp"))]
    subprocess.run([os.getenv("CXX", "c++"), "-std=c++17", *flags, "-fwrapv",
                    "-DMICRO_MP3_NO_ASM", "-fno-exceptions", "-fno-rtti",
                    *sources, obj, "-o", exe], check=True)

    def check(name, data, rate, channels, expected=-errno.ENODATA):
        path = tmp / f"{name}.mp3"
        path.write_bytes(data)
        out = path.with_suffix(".raw")
        subprocess.run([exe, path, out, str(rate), str(channels), str(expected)],
                       check=True, timeout=30)
        if expected != -errno.ENODATA:
            pcm = out.read_bytes()
            print(f"MP3 {name} expected={expected} PCM bytes={len(pcm)}")
            return pcm
        ref = subprocess.check_output([ffmpeg, "-nostdin", "-v", "error", "-i", path,
                                       "-f", "s16le", "pipe:1"])
        actual = array("h", out.read_bytes())
        target = array("h", ref)
        assert len(actual) == len(target), (name, len(actual), len(target))
        energy = sum(x*x for x in target)
        diff = sum((x-y)**2 for x, y in zip(actual, target))
        snr = 10*math.log10(energy / max(1, diff))
        assert snr > 65, (name, snr)
        print(f"MP3 {name} samples={len(actual)} SNR={snr:.2f} dB")
        return out.read_bytes()

    streams = []
    for rate, channels in [(44100, 2), (48000, 2), (16000, 1), (8000, 1)]:
        cmd = [ffmpeg, "-nostdin", "-v", "error", "-f", "lavfi", "-i",
               f"sine=frequency=443:sample_rate={rate}:duration=0.65", "-ac", str(channels),
               "-c:a", "libmp3lame", "-b:a", "128k" if channels == 2 else "32k"]
        raw = subprocess.check_output([*cmd, "-id3v2_version", "0", "-write_xing", "0",
                                       "-f", "mp3", "pipe:1"])
        check(f"raw-{rate}", raw, rate, channels)
        streams.append(raw)
    vbr = tmp / "vbr-tagged.mp3"
    subprocess.run([ffmpeg, "-nostdin", "-v", "error", "-f", "lavfi", "-i",
                    "sine=frequency=541:sample_rate=44100:duration=1.1", "-ac", "2",
                    "-c:a", "libmp3lame", "-q:a", "3", "-metadata", "title=demo", vbr],
                   check=True)
    tagged = vbr.read_bytes()
    reference = check("gapless", tagged, 44100, 2)
    # This fixture is MPEG-1 stereo without CRC. Walk whole frame boundaries
    # so a missing final frame cannot be caught by the partial-frame check.
    xing = tagged.index(b"Xing")
    assert int.from_bytes(tagged[xing+4:xing+8], "big") & 1
    count = int.from_bytes(tagged[xing+8:xing+12], "big")
    pos = xing - 36
    rates = (0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320)
    starts = []
    for _ in range(count + 1):
        assert tagged[pos:pos+2] == bytes.fromhex("ff fb")
        starts.append(pos)
        header = tagged[pos+2]
        pos += 144000 * rates[header >> 4] // 44100 + ((header >> 1) & 1)
    assert pos == len(tagged)
    partial = check("missing-frame", tagged[:starts[-1]], 44100, 2, -errno.EBADMSG)
    assert partial and reference.startswith(partial)

    def with_count(magic, frames):
        return (tagged[:xing] + magic + tagged[xing+4:xing+8] +
                frames.to_bytes(4, "big") + tagged[xing+12:])

    # Info has the same frame-count semantics as Xing.
    info = check("info", with_count(b"Info", count), 44100, 2)
    assert info == reference
    check("info-short", with_count(b"Info", count + 1), 44100, 2, -errno.EBADMSG)
    # Missing an entire padding frame still violates the declared frame count.
    padded = bytearray(tagged[:starts[-1]])
    assert int.from_bytes(padded[xing+4:xing+8], "big") == 15
    padding = xing + 8 + 4 + 4 + 100 + 4 + 21
    padded[padding+1] |= 0x0f
    padded[padding+2] = 0xff
    check("missing-padding", padded, 44100, 2, -errno.EBADMSG)
    # A long declaration with a short input must play the whole prefix before
    # failing at EOF. Narrowing the trim budget to 32 bits would mute it early.
    for frames in ((1 << 32) // 1152 + 8, 0xffffffff):
        prefix = check(f"long-{frames}", with_count(b"Xing", frames),
                       44100, 2, -errno.EBADMSG)
        assert prefix.startswith(reference)
    # 48 kHz at 128 kb/s has fixed 384-byte frames and no declared count.
    check("raw-whole-frame", streams[1][:-384], 48000, 2)
    raw = streams[0]
    check("tags", b"ID3\x04\0\0\0\0\x40\0" + bytes(8192) + raw + b"TAG" + bytes(125),
          44100, 2)
    check("garbage", bytes(2048), 0, 0, -errno.EBADMSG)
    check("short-tag", b"ID3\x04\0\0\0\0\x40\0", 0, 0, -errno.EBADMSG)
    check("cut", raw[:-70], 44100, 2, -errno.EBADMSG)
    check("change", raw + streams[2], 44100, 2, -errno.ENOTSUP)

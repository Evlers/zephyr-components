# Media libraries

Reusable media libraries matching the public headers under
`include/zephyr/media/`. Each library is independent of any SoC or board,
uses caller-owned fixed storage with no heap allocation, and is opt-in through
its own Kconfig and CMake entry.

| Library | Kconfig | Public header | Documentation |
| --- | --- | --- | --- |
| `mp4/` | `CONFIG_MP4_DEMUX` | `<zephyr/media/mp4.h>` | [Paged MP4 demultiplexer](mp4/README.md) |
| `aac/` | `CONFIG_AAC_DECODER` | `<zephyr/media/aac.h>` | [AAC-LC decoder](aac/README.md) |
| `mp3/` | `CONFIG_MP3_DECODER` | `<zephyr/media/mp3.h>` | [Streaming MP3 decoder](mp3/README.md) |

`mp4/` provides MP4 metadata, sample tables, simple edit-list fields and
seeking; `aac/` decodes raw MP4 AAC-LC access units to interleaved 16-bit PCM.
Vendored code and its provenance are documented under each library's `vendor/`
directory.

## Host regression

Run `python3 libs/media/tests/run.py` from the module root with C11 and C++17 host
compilers and FFmpeg with libmp3lame on PATH. Use `--ffmpeg PATH` for a local binary. On Linux,
add `--sanitize` for AddressSanitizer and UndefinedBehaviorSanitizer.

The runner generates temporary AAC, MP3 and MP4 fixtures. It checks indexed and
explicit sampling rates, interleaved mono/stereo decoding against FFmpeg
(SNR above 40 dB), independent decoder histories and recovery after bad
packets. MP3 coverage includes fragmented input, limited PCM capacity, VBR,
tags, gapless trimming, large Xing/Info counts, partial and whole-frame\ntruncation, invalid streams, format changes and decoder reuse. MP4 checks\ncover sample tables, edit-list timing, malformed boxes
and a read failure on a separate page. No media files are required.

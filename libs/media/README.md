# Media libraries

[简体中文](README.zh-CN.md) | English

Enable each library independently. See its documentation for dependencies, memory requirements and usage.

| Library | Kconfig | Public header | Documentation |
| --- | --- | --- | --- |
| `pcm/` | `CONFIG_PCM_CONVERT` | `<zephyr/media/pcm.h>` | [PCM formats and conversion](pcm/README.md) |
| `wav/` | `CONFIG_WAV_PARSER` | `<zephyr/media/wav.h>` | [WAV reader](wav/README.md) |
| `mp4/` | `CONFIG_MP4_DEMUX` | `<zephyr/media/mp4.h>` | [Paged MP4 demultiplexer](mp4/README.md) |
| `aac/` | `CONFIG_AAC_DECODER` | `<zephyr/media/aac.h>` | [AAC-LC decoder](aac/README.md) |
| `mp3/` | `CONFIG_MP3_DECODER` | `<zephyr/media/mp3.h>` | [Streaming MP3 decoder](mp3/README.md) |
| `flac/` | `CONFIG_FLAC_DECODER` | `<zephyr/media/flac.h>` | [FLAC decoder](flac/README.md) |
| `ogg/` | `CONFIG_OGG` | `<ogg/ogg.h>` | [libogg](ogg/README.md) |
| `vorbis/` | `CONFIG_VORBIS_DECODER` | `<tremor/ivorbisfile.h>` | [Tremor](vorbis/README.md) |
| `opus/` | `CONFIG_OPUS` | `<opus.h>` | [libopus](opus/README.md) |
| `opusfile/` | `CONFIG_OPUSFILE` | `<opusfile.h>` | [libopusfile](opusfile/README.md) |

`pcm/` provides PCM format descriptions, sample/channel conversion and optional
gain ramps (`CONFIG_PCM_GAIN`); `CONFIG_PCM_FORMAT` suffices for the description
helpers alone.
`wav/` parses RIFF/WAVE metadata, `mp4/` provides MP4 metadata, sample tables,
simple edit-list fields and seeking, `aac/` decodes raw MP4 AAC-LC access units
to PCM16, packed PCM24 or planar float, and `mp3/` decodes raw MPEG Layer III
streams to PCM16. Vendored code and its provenance are documented under each
library's `vendor/` directory.

## Host regression

Run `python3 libs/media/tests/run.py` from the module root with C11 and C++17
host compilers and FFmpeg with libmp3lame on PATH. Use `--ffmpeg PATH` for a
local binary. On Linux, add `--sanitize` for AddressSanitizer and
UndefinedBehaviorSanitizer.

The runner checks PCM conversions, channel mapping, gain, WAV metadata and AAC
output precision. It generates temporary AAC, MP3 and MP4 fixtures. It checks
indexed and explicit sampling rates, interleaved mono/stereo decoding against
FFmpeg (SNR above 40 dB), independent decoder histories and recovery after bad
packets. MP3 coverage includes fragmented input, limited PCM capacity, VBR,
tags, gapless trimming, large Xing/Info counts, partial and whole-frame
truncation, invalid streams, format changes and decoder reuse. MP4 checks cover
sample tables, edit-list timing, malformed boxes and a read failure on a
separate page. No media files are required.

FLAC tests compare mono, stereo and six-channel PCM sample by sample and
exercise read errors, truncation, CRC and optional MD5 verification.

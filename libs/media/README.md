# Media libraries

[简体中文](README.zh-CN.md) | English

Enable each library independently. See its documentation for dependencies, memory requirements and usage.

## Audio

| Library | Kconfig | Public header | Documentation |
| --- | --- | --- | --- |
| `audio/player/` | `CONFIG_AUDIO_PLAYER` / `CONFIG_AUDIO_PLAYER_FILE` | `<zephyr/media/audio/player.h>` | [Audio player](audio/player/README.md) |
| `audio/reader/` | `CONFIG_AUDIO_READER` | `<zephyr/media/audio/reader.h>` | [Audio reader](audio/reader/README.md) |
| `audio/pcm/` | `CONFIG_PCM_CONVERT` | `<zephyr/media/audio/pcm.h>` | [PCM formats and conversion](audio/pcm/README.md) |
| `audio/codecs/wav/` | `CONFIG_WAV_PARSER` | `<zephyr/media/audio/codecs/wav.h>` | [WAV reader](audio/codecs/wav/README.md) |
| `audio/codecs/aac/` | `CONFIG_AAC_DECODER` | `<zephyr/media/audio/codecs/aac.h>` | [AAC-LC decoder](audio/codecs/aac/README.md) |
| `audio/codecs/mp3/` | `CONFIG_MP3_DECODER` | `<zephyr/media/audio/codecs/mp3.h>` | [Streaming MP3 decoder](audio/codecs/mp3/README.md) |
| `audio/codecs/flac/` | `CONFIG_FLAC_DECODER` | `<zephyr/media/audio/codecs/flac.h>` | [FLAC decoder](audio/codecs/flac/README.md) |
| `audio/codecs/vorbis/` | `CONFIG_VORBIS_DECODER` | `<tremor/ivorbisfile.h>` | [Tremor](audio/codecs/vorbis/README.md) |
| `audio/codecs/opus/` | `CONFIG_OPUS` | `<opus.h>` | [libopus](audio/codecs/opus/README.md) |
| `audio/codecs/opusfile/` | `CONFIG_OPUSFILE` | `<opusfile.h>` | [libopusfile](audio/codecs/opusfile/README.md) |

Enable `CONFIG_PCM_FORMAT` for format descriptions alone. Use `CONFIG_PCM_CONVERT`
for sample and channel conversion and `CONFIG_PCM_GAIN` for gain ramps.

## Containers

| Library | Kconfig | Public header | Documentation |
| --- | --- | --- | --- |
| `container/mp4/` | `CONFIG_MP4_DEMUX` | `<zephyr/media/container/mp4.h>` | [Paged MP4 demultiplexer](container/mp4/README.md) |
| `container/ogg/` | `CONFIG_OGG` | `<ogg/ogg.h>` | [libogg](container/ogg/README.md) |

Use `<zephyr/media/container/mp4_timeline.h>` for MP4 time conversion and audio
trimming. Source and provenance for third-party libraries are in their respective
`vendor/` directories.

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

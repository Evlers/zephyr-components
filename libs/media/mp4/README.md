# Paged MP4 demultiplexer

Enable `CONFIG_MP4_DEMUX=y` and include `<zephyr/media/mp4.h>`. The parser
uses a private, patched copy of minimp4 in `vendor/minimp4/`; its provenance
and local changes are documented there. The source must be seekable and remain
unchanged. Supply a callback that copies the
requested range and returns 0, or a negative errno on a short read or failure.
The module has no filesystem, decoder, display or thread dependencies.

Each session owns one stationary 24 KiB `union mp4_workspace`, including
twelve 1 KiB LRU pages and a 6 KiB decoder configuration pool. No heap is
required. Serialize calls on one workspace. Opening another file on it
invalidates all previous pointers. The caller closes the underlying source.

1. Call `mp4_open` to read track descriptions and register table extents.
2. Enumerate tracks with `mp4_track_get`. AVC exposes the SPS, PPS and
   length-prefix width. AAC exposes the decoder-specific AudioSpecificConfig.
   The audio sample entry can contain placeholder channel counts. Use the
   decoder configuration to initialize an audio decoder.
3. Call `mp4_sample_get` in decode order. Read the indicated file range with
   the source callback. DTS, PTS and duration use the track timescale. Media
   time is not adjusted for movie edits or inter-track synchronization.
4. Use `mp4_seek_sync` for the preceding sync sample by DTS. Missing `stss`
   means every sample is a sync sample. Use `mp4_page_reads` to count fills.

The adapter pages `stsz`, `stco/co64`, `stsc`, `stts`, `ctts` (including
signed v1 offsets) and `stss`. It validates sample ranges against `mdat`
when requested. A first distant seek can scan intervening run-length records.
Later seeks can reuse sparse timing checkpoints. Sequential reads reuse the
current chunk, timestamp run and sync interval. I/O errors propagate without
advancing the sample cursor.

Supported input is classic unencrypted MP4 with up to four tracks, eight
media ranges and one sample description per track. AVC requires `avc1` with
one SPS and PPS. Fragmented files, compact sample sizes (`stz2`), multiple
descriptions and encrypted entries are unsupported. Filesystem offset limits
are the responsibility of the callback.

## Host regression

From the module root, use a C11 compiler with POSIX extensions and assertions
enabled. Only pass trusted reference fixtures to the eager implementation.

```sh
cc -std=gnu11 -O2 -Iinclude -Ilibs/media/mp4/vendor/minimp4 libs/media/mp4/*.c \
    libs/media/mp4/tests/compare.c -o /tmp/mp4-compare
/tmp/mp4-compare clip.mp4 long.mp4
```

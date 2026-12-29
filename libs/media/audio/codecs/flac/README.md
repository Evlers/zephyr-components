# Native FLAC decoder

[简体中文](README.zh-CN.md) | English

Enable `CONFIG_FLAC_DECODER=y` with a full C library and a working C heap.
The [unmodified Xiph decoder sources](vendor/README.md) support native FLAC
without an Ogg dependency. Encoding and Ogg FLAC are outside this build.

## Choosing an interface

- Use `<FLAC/stream_decoder.h>` for libFLAC's stream callbacks, planar
  samples, metadata selection or seeking. Supply the callbacks required for
  your input. File-based entry points require libc file support.
- Use `<zephyr/media/audio/codecs/flac.h>` for sequential playback of a fixed-format
  stream. Pass the exact byte length starting at the `fLaC` marker. The
  read callback must fill the requested range or return a negative errno.
  Keep its context alive until close.

After `flac_reader_open()` succeeds, call `flac_reader_next()` until it
returns an error or zero frames. Consume each borrowed block before the
next call. Each frame has one signed, right-justified native-endian
`int32_t` per channel in stream order. Use `bits_per_sample` for scaling.
A zero `total_frames` means unknown duration. Always call
`flac_reader_close()` after a successful open, including on cancellation.

The reader rejects frame errors, discontinuities and format changes.
Reaching EOF checks the consumed length, any declared frame count and,
if enabled, a nonzero STREAMINFO MD5. Stopping early skips the final
check. A digest failure can occur after PCM has already been consumed.

## Memory

Budget for each live decoder's working buffers and metadata, plus one
interleaved block for the reader, sized by the largest decoded block
in frames × channels × 4 bytes. At 4096 frames in stereo this adds
32 KiB. Large or multichannel streams may require substantially more.
Allow headroom for resizing, or use the upstream planar callback to
avoid the interleaved copy. See [host regressions](../../../README.md#host-regression).

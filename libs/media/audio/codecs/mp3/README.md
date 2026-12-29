# Streaming MP3 decoder

[简体中文](README.zh-CN.md) | English

Enable `CONFIG_CPP=y`, `CONFIG_STD_CPP17=y` and `CONFIG_MP3_DECODER=y`.
C applications include `<zephyr/media/audio/codecs/mp3.h>`. The private implementation uses
micro-mp3 with the fixed-point OpenCORE Layer III decoder. It works with the
minimal C++ runtime, without heap allocation, exceptions or RTTI.

## Input and ownership

- Supply raw MPEG-1, MPEG-2 or MPEG-2.5 Layer III bytes in arbitrary chunks.
  The parser handles frame synchronization, bit reservoirs, ID3 tags and
  Xing/Info gapless metadata when present. Free-format bitrates, Layer I/II,
  container demuxing, sample-rate conversion and seeking are outside this API.
- Reserve one stable `struct mp3_decoder` (24 KiB) per stream. It includes
  compressed input carry, synthesis history and stream metadata. No global
  stream state is shared. Reinitialize to replay or recover from an error.
- Provide an aligned PCM16 buffer. `MP3_PCM_CAPACITY` elements (4608 bytes)
  hold a full stereo frame. Smaller buffers work down to two elements.
  Counts include both channels. The decoder retains pending synthesis steps.
- Input and output must not overlap. Feed each unconsumed suffix again, even
  after the first format indication. A call may emit PCM without taking input.
  Supply zero input only to drain at EOF. A format change returns `-ENOTSUP`.
  A nonzero Xing/Info frame count excludes the metadata frame. Draining
  returns `-EBADMSG` if fewer audio frames were decoded, even at a frame
  boundary. Without this count an EOF between complete frames is valid.
  Frame counts that overstate the actual length also trigger this error.

## Calling sequence

```c
static struct mp3_decoder decoder;
static int16_t pcm[MP3_PCM_CAPACITY];

/* Before the first input chunk or after rewinding the source. */
mp3_decoder_init(&decoder);

/* Repeat for every chunk. For the final drain set data = NULL, size = 0. */
bool draining = size == 0;
while (size || draining) {
	struct mp3_result result;
	int rc = mp3_decoder_decode(&decoder, data, size, pcm,
				    MP3_PCM_CAPACITY, &result);

	if (rc == -ENODATA) {
		break;
	}
	if (rc < 0) {
		return rc;
	}
	if (result.consumed) {
		data += result.consumed;
		size -= result.consumed;
	}
	if (result.samples) {
		/* Consume result.samples PCM16 values before reusing pcm. */
	}
}
```

See the [vendor notes](vendor/micro-mp3/README.md) for the version and changes.

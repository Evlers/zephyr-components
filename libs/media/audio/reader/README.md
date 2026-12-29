# Audio reader

[简体中文](README.zh-CN.md) | English

`CONFIG_AUDIO_READER` enables a synchronous, frame-oriented reader. Include
`<zephyr/media/audio/reader.h>`. WAV is enabled by default. Enable additional
formats individually. The corresponding libraries are selected automatically.

| CONFIG_AUDIO_READER_ suffix | Input | Interleaved PCM | Positioning |
| --- | --- | --- | --- |
| WAV | RIFF/WAVE | Source integer or float encoding | Frame seek |
| MP3 | MPEG Layer III | Signed 16-bit | Rewind |
| ADTS, M4A | AAC-LC in ADTS or the first AAC track in classic MP4 | Packed 24-bit LE or signed 16-bit | Rewind |
| FLAC | Native FLAC | Signed 32-bit, valid bits at LSB | Rewind |
| VORBIS, OPUS | Ogg | Signed 16-bit, Opus at 48 kHz | Frame seek |

MP3 requires C++14 or newer. Enable `CONFIG_AUDIO_READER_AAC_PCM16` to decode
directly to 16 bits. FLAC verifies a supplied MD5 on a complete pass by default.
Ogg links must keep the same PCM format. Multichannel PCM follows decoder channel
order. Check the channel layout before routing to a device.

Opus seeks land at the requested 48 kHz frame. Decoder history can make the
first samples differ from a continuous decode, even on a repeated seek. For a
bit-exact slice of the original decode, read sequentially from the beginning.

## Reading

```c
#include <zephyr/media/audio/reader.h>

/* After a successful open, keep the input available until close. */
int read_first_block(const void *data, size_t bytes, void *dst, size_t capacity,
                     size_t *frames)
{
    struct audio_reader *r;
    int rc = audio_reader_open_memory(&r, data, bytes);

    if (rc) {
        return rc;
    }
    const struct audio_reader_info *info = audio_reader_get_info(r);
    size_t stride = pcm_frame_bytes(&info->pcm);

    rc = audio_reader_read(r, dst, capacity / stride, frames);
    audio_reader_close(r);
    return rc;
}
```

For files, use `audio_reader_open(&r, read_at, ctx, size)`. The callback must
fill an exact byte range or return a negative errno. The caller owns the file
and handles short reads and cancellation. A frame contains one sample per channel.
Consume only the returned frames. Check `audio_reader_eof()` even after a full
read. Use `audio_reader_tell()` for position and `audio_reader_seek(r, 0)` to rewind.
A zero total frame count means unknown. Discard output on read failure and close
the handle. Serialize calls on each handle.

The reader allocates one codec-specific state on the libc heap. Some codecs
allocate additional buffers. Budget heap per active reader and caller stack for
the largest packets. PCM conversion, scheduling, looping and device output are
consumer responsibilities. Run `python3 libs/media/tests/run.py --sanitize` from
the repository root with FFmpeg installed to exercise the reader contract.

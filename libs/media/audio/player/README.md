# Audio player

[简体中文](README.zh-CN.md) | English

## Supported audio formats

Detection uses file headers and track metadata. Add the prefix `CONFIG_AUDIO_READER_`
to the options below. Only WAV is enabled by default. File playback accepts mono and
stereo without resampling. The device must support the decoded sample rate.
See the [reader](../reader/README.md) for PCM formats and seeking.

| Common extensions | Container | Audio coding | Playback support and limits | Option suffix |
| --- | --- | --- | --- | --- |
| `.wav` | RIFF/WAVE | PCM / IEEE Float | Yes. 8/16/24/32-bit integer, 32/64-bit float | `WAV` |
| `.mp3` | MPEG | MPEG-1/2/2.5 Layer III | Yes. CBR and VBR. Requires C++14 or later | `MP3` |
| `.aac` | ADTS | AAC-LC | Yes. One raw data block per frame | `ADTS` |
| `.m4a`, `.mp4` | MPEG-4 | AAC-LC | Yes. First AAC track only | `M4A` |
| `.flac` | FLAC | FLAC | Yes. Native FLAC. Checks MD5 when supplied on a full pass by default | `FLAC` |
| `.ogg`, `.oga` | Ogg | Vorbis | Yes. Original sample rate | `VORBIS` |
| `.opus`, `.ogg`, `.oga` | Ogg | Opus | Yes. Decodes at 48 kHz | `OPUS` |
| `.wav` | RIFF/WAVE | ADPCM, A-law, μ-law | Unsupported | — |
| `.aac`, `.m4a` | ADTS, MPEG-4 | HE-AAC | Unsupported | — |
| `.m4a` | MPEG-4 | ALAC | Unsupported | — |
| `.ogg`, `.oga` | Ogg | FLAC, Speex | Unsupported | — |
| `.webm`, `.mka` | WebM, Matroska | Opus, Vorbis | Unsupported | — |
| `.wma` | ASF | WMA | Unsupported | — |
| `.ape` | Monkey’s Audio | APE | Unsupported | — |
| `.aif`, `.aiff` | AIFF | PCM | Unsupported | — |

- Float WAV conversion requires `CONFIG_PCM_CONVERT_FLOAT` and, for 64-bit input,
  `CONFIG_PCM_CONVERT_FLOAT64`. WAVE_FORMAT_EXTENSIBLE integers must be left-aligned.
  The channel mask can be absent, front center for mono or front left and right for stereo.
- MP3 and ADTS can skip leading ID3v2 tags. ADTS skips optional CRC fields without
  verifying them. Both AAC formats require 1024 samples per frame. ADTS retains encoder padding.
- MP4 must start with `ftyp` and be unfragmented and unencrypted. The AAC sample limit
  is 8 KiB. Simple single edits and leading silence are supported.
- Chained Ogg links must keep the same output rate and channel count.

## File playback

Enable `CONFIG_AUDIO_READER`, the required formats and `CONFIG_AUDIO_PLAYER`.
`CONFIG_AUDIO_PLAYER_FILE` defaults on with `CONFIG_FILE_SYSTEM`, `CONFIG_AUDIO`,
`CONFIG_AUDIO_CODEC`, `CONFIG_MULTITHREADING` and at least one preemptive priority.
The reader requires a full C library and uses its heap. If you restrict
`ZEPHYR_MODULES`, include any architecture and C library modules required by
your target, such as CMSIS and Picolibc.
One worker handles one file at a time. Disable the file service for rendering alone.

Mount a filesystem and bind a Zephyr codec supporting `AUDIO_DAI_TYPE_PCM`,
configuration, start, stop and nonblocking writes. Each accepted block needs one
ordered TX completion. Devices with only I²C control and a separate I²S data path
need a different output backend. Missing playback operations cause
`audio_player_init()` to return `-ENOTSUP` without binding the device.

```c
#include <zephyr/media/audio/player.h>

int start_first_track(const struct device *codec, const char *path)
{
    int ret = audio_player_init(codec);

    return ret ? ret : audio_player_play(path, false);
}
```

Bind once in application thread context, then call `audio_player_play()` with an
absolute path. Zero means queued. A second request while busy returns `-EBUSY`.
`audio_player_status()` reports the last completed result in `last_result`,
including open, read, output and close errors. Wait for `busy` to clear before
reading the current request's result.

`audio_player_stop()` waits up to three seconds for cleanup. On the system workqueue
it only requests cancellation. On `-EAGAIN` wait for idle from another thread.
Do not call stop from the playback worker or codec callbacks. Wait for idle before
unmounting, removing or exporting storage.

Enable `CONFIG_SHELL` and `CONFIG_AUDIO_PLAYER_SHELL` (off by default) for these
commands. If `aplay stop` returns `-EAGAIN`, use `aplay status` to check for idle.

```text
aplay <path> [loop]
aplay status
aplay volume [level]
aplay stop
```

## Output and memory budget

- PCM storage uses `(CONFIG_AUDIO_PLAYER_PCM_BLOCKS + 2) × CONFIG_AUDIO_PLAYER_BLOCK_BYTES`
  bytes for PCM, silence and conversion, plus one queue index byte per block. Eight 4 KiB
  blocks use 40 KiB total and sixteen use 72 KiB. Use multiples of 32 bytes.
  Only the last partial block is padded. Short tracks send no extra silent block.
- `CONFIG_AUDIO_PLAYER_STACK_SIZE` defaults to 8 KiB, 32 KiB with Vorbis or 64 KiB with
  Opus. Budget reader and decoder heap, filesystem and device buffers separately.
  Test the longest packets before shrinking the stack. `CONFIG_AUDIO_PLAYER_PRIORITY`
  uses Zephyr priority numbers. The upper endpoint `CONFIG_NUM_PREEMPT_PRIORITIES`
  selects the lowest application priority.
- `audio_player_set_volume()` uses the codec's native range on all channels,
  preserving mute. The level is reapplied after each configuration.
  Without both `set_property` and `apply_properties`, setting volume returns
  `-ENOTSUP` before any write. Playback remains available.
  `audio_player_get_volume()` returns the last successful player setting or
  `-ENODATA` before the first setting. It cannot detect external changes.
- By default buffers remain borrowed through TX completion. Enable `CONFIG_AUDIO_PLAYER_CODEC_COPIES`
  only if the driver copies each block synchronously. Set `CONFIG_AUDIO_PLAYER_CODEC_SLOTS`
  to the number of writes accepted before completion, one by default. Borrowing
  requires one spare block for decoding, so two slots need at least three blocks.
- A successful stop must release borrowed buffers. Successful callback removal must
  quiesce the old callbacks. Cleanup errors fail the request. The next playback
  retries cleanup before reusing PCM storage and fails if cleanup still fails.
- `CONFIG_AUDIO_PLAYER_DRAIN_MS` defaults to zero. Prefer a driver that drains
  its FIFO on stop. Add a device-specific delay only for devices that report DMA
  completion and cut off the tail on stop. It applies only at natural end of stream.
- S16 uses 16-bit words, S24 uses the upper 24 bits of 32-bit words and S32 uses
  full 32-bit words. `CONFIG_AUDIO_PLAYER_PCM_BIG_ENDIAN` defaults to CPU byte
  order. Match the device's byte order, sample rate, word width and block size.

## Minimal file playback configuration

Start with WAV on a system with preemptive threads. Select the filesystem backend
and PCM device driver for your hardware separately.

```conf
CONFIG_FILE_SYSTEM=y
CONFIG_AUDIO=y
CONFIG_AUDIO_CODEC=y
CONFIG_AUDIO_READER=y
CONFIG_AUDIO_READER_WAV=y
CONFIG_AUDIO_PLAYER=y
CONFIG_AUDIO_PLAYER_FILE=y
```

## Code layout

`src/service.c` owns requests and the worker. `src/io/source.c` manages files and
readers, `src/render.c` handles conversion and looping, and `src/io/pcm_output.c`
handles priming, completion events and draining. `src/shell.c` is optional.
`tests/zephyr` tests file playback with the shell disabled and command
handling with the dummy shell backend.

## Rendering a block

`reader` is an open reader. Keep the session and optional conversion storage
alive across calls. This example preserves the input channel count.

```c
#include <zephyr/media/audio/player.h>

struct audio_player player;
uint8_t scratch[1024];
struct audio_player_config config = {
    .output = audio_reader_get_info(reader)->pcm,
    .scratch = scratch,
    .scratch_size = sizeof(scratch),
};

config.output.format = PCM_S16_LE;
config.output.valid_bits = 16;
int rc = audio_player_render_init(&player, reader, &config);
```

On success call `audio_player_render(&player, dst, capacity, &frames, &last)`
from a worker. Capacity and valid length are in frames. Reserve
`capacity * player.frame_bytes` bytes. A fixed-block sink can submit the full
block when `frames` is positive. The final partial block includes silence.
Drain on `last`, even when the block is full. Never submit an empty or failed block.

## Lifecycle

- Set `config.loop` before initialization for gapless block filling across passes.
  Codec padding within a recording is preserved.
- Direct playback needs no scratch. For conversion, provide a separate buffer
  large enough for at least one input frame. Larger buffers reduce reader calls.
- Suspend by stopping pulls and holding the output queue. On resume request the
  next block. Before seeking, discard queued output. Use `audio_player_seek()`
  for absolute frame positions or zero to rewind. `player.rendered` counts valid
  frames returned across passes and seeks. Device latency is not deducted.
- Serialize calls. To stop during rendering, supply a cancellation callback and
  handle cancellation in blocking input operations. After a stream error or
  cancellation, discard the block and close the reader. No player destructor
  or dedicated thread is needed.
